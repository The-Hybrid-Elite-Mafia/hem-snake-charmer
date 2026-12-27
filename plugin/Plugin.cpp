#include "Plugin.hpp"

#include "Sizing.hpp"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>

namespace hsc::vst {
namespace {

// ---- so a window can find the audio half it belongs to (same process) ------------------------
struct Registry {
    std::mutex mutex;                                        // never touched by the audio thread
    std::map<std::int64_t, std::weak_ptr<Telemetry>> map;
    std::int64_t next = 1;
};
Registry& registry() {
    static Registry r;
    return r;
}
constexpr const char* kTokenMessage = "hem.snakecharmer.telemetry";

bool writeText(IBStream* s, const std::string& t) {
    int32 done = 0;
    return s && s->write(const_cast<char*>(t.data()), static_cast<int32>(t.size()), &done) == kResultOk && done == static_cast<int32>(t.size());
}
std::optional<ParamValues> readState(IBStream* s) {
    if (!s) return std::nullopt;
    std::string text;
    char buf[1024];
    for (;;) {
        int32 got = 0;
        if (s->read(buf, sizeof buf, &got) != kResultOk || got <= 0) break;
        text.append(buf, static_cast<std::size_t>(got));
        if (text.size() > 65536) return std::nullopt;   // ours is under 1 KB
    }
    return loadState(text);
}

// <bundle>/Contents/x86_64-win/<file> -> <bundle>/Contents/Resources/fonts
std::filesystem::path fontFolder() {
    HMODULE m = nullptr;
    ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&fontFolder), &m);
    std::wstring path(32768, L'\0');
    path.resize(::GetModuleFileNameW(m, path.data(), static_cast<DWORD>(path.size())));
    const std::filesystem::path here = std::filesystem::path(path).parent_path();
    std::error_code ec;
    const auto inBundle = here.parent_path() / "Resources" / "fonts";
    return std::filesystem::exists(inBundle, ec) ? inBundle : here / "fonts";
}

const ParamInfo* find(Vst::ParamID id) {
    for (const ParamInfo& p : kParams) if (static_cast<Vst::ParamID>(p.id) == id) return &p;
    return nullptr;
}

class Knob final : public Vst::Parameter {
public:
    explicit Knob(const ParamInfo& p)
        : Vst::Parameter(wide(p.name).c_str(), static_cast<Vst::ParamID>(p.id), nullptr, hsc::toNormalized(p, p.start),
                         p.taper == Taper::Switch ? 1 : 0,
                         Vst::ParameterInfo::kCanAutomate | (p.id == ParamId::Bypass ? Vst::ParameterInfo::kIsBypass : 0)),
          p_(p) {}
    void toString(Vst::ParamValue n, Vst::String128 out) const SMTG_OVERRIDE {
        const std::string s = formatValue(p_, hsc::toPlain(p_, n));
        std::size_t i = 0;
        for (; i < s.size() && i < 127; ++i) out[i] = static_cast<Vst::TChar>(s[i]);
        out[i] = 0;
    }
    bool fromString(const Vst::TChar* text, Vst::ParamValue& n) const SMTG_OVERRIDE {
        std::string s;
        for (; text && *text && s.size() < 64; ++text) s.push_back(*text < 128 ? static_cast<char>(*text) : '?');
        const auto v = parseValue(p_, s);
        if (v) n = hsc::toNormalized(p_, *v);
        return v.has_value();
    }
    Vst::ParamValue toPlain(Vst::ParamValue n) const SMTG_OVERRIDE { return hsc::toPlain(p_, n); }
    Vst::ParamValue toNormalized(Vst::ParamValue v) const SMTG_OVERRIDE { return hsc::toNormalized(p_, v); }

private:
    static std::u16string wide(const std::string& s) { return {s.begin(), s.end()}; }
    const ParamInfo& p_;
};

float systemZoom() {
    const UINT dpi = ::GetDpiForSystem();
    return dpi ? static_cast<float>(dpi) / 96.0f : 1.0f;
}
void workArea(float& w, float& h) {
    RECT r{};
    if (!::SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0) || r.right <= r.left) r = {0, 0, 1920, 1080};
    w = static_cast<float>(r.right - r.left);
    h = static_cast<float>(r.bottom - r.top);
}
ViewRect rectFor(float s) {
    return {0, 0, static_cast<int32>(std::lround(Panel::kW * s)), static_cast<int32>(std::lround(Panel::kH * s))};
}
float scaleFor(const ViewRect& r) {
    return std::clamp(std::min(static_cast<float>(r.getWidth()) / Panel::kW, static_cast<float>(r.getHeight()) / Panel::kH), kMinPanelScale, kMaxPanelScale);
}

} // namespace

// ---- the audio half ---------------------------------------------------------------------------------

Processor::Processor() : telemetry_(std::make_shared<Telemetry>()) {
    setControllerClass(kControllerUid);
    engine_.setTelemetry(telemetry_.get());
    std::lock_guard lock(registry().mutex);
    token_ = registry().next++;
    registry().map[token_] = telemetry_;
}

Processor::~Processor() {
    std::lock_guard lock(registry().mutex);
    registry().map.erase(token_);
}

tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("In"), Vst::SpeakerArr::kStereo);
    addAudioOutput(STR16("Out"), Vst::SpeakerArr::kStereo);
    return kResultOk;
}

tresult PLUGIN_API Processor::terminate() { return AudioEffect::terminate(); }

tresult PLUGIN_API Processor::connect(Vst::IConnectionPoint* other) {
    const tresult r = AudioEffect::connect(other);
    if (r == kResultOk)
        if (IPtr<Vst::IMessage> msg = owned(allocateMessage())) {
            msg->setMessageID(kTokenMessage);
            msg->getAttributes()->setInt("token", token_);
            sendMessage(msg);
        }
    return r;
}

tresult PLUGIN_API Processor::setBusArrangements(Vst::SpeakerArrangement* in, int32 numIn, Vst::SpeakerArrangement* out, int32 numOut) {
    if (numIn != 1 || numOut != 1 || in[0] != out[0]) return kResultFalse;
    if (in[0] != Vst::SpeakerArr::kMono && in[0] != Vst::SpeakerArr::kStereo) return kResultFalse;
    return AudioEffect::setBusArrangements(in, numIn, out, numOut);
}

tresult PLUGIN_API Processor::canProcessSampleSize(int32 size) {
    return size == Vst::kSample32 || size == Vst::kSample64 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API Processor::setupProcessing(Vst::ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API Processor::setActive(TBool state) {
    if (state) {
        Vst::SpeakerArrangement arr = Vst::SpeakerArr::kStereo;
        getBusArrangement(Vst::kOutput, 0, arr);
        ParamValues v;
        if (params_.takeChanges(v)) engine_.setParams(v);
        engine_.prepare(sampleRate_, arr == Vst::SpeakerArr::kMono ? 1 : 2);
    }
    return AudioEffect::setActive(state);
}

// Applies every change that lands at sample `from` or earlier; returns where the next one is.
int32 Processor::applyChanges(Vst::IParameterChanges* changes, int32 from) noexcept {
    int32 next = kMaxInt32;
    if (!changes) return next;
    const int32 queues = changes->getParameterCount();
    for (int32 q = 0; q < queues; ++q) {
        Vst::IParamValueQueue* queue = changes->getParameterData(q);
        const ParamInfo* p = queue ? find(queue->getParameterId()) : nullptr;
        if (!p) continue;
        const int32 points = queue->getPointCount();
        Vst::ParamValue latest = 0;
        bool any = false;
        for (int32 i = 0; i < points; ++i) {
            int32 offset = 0;
            Vst::ParamValue v = 0;
            if (queue->getPoint(i, offset, v) != kResultTrue) continue;
            if (offset > from) { next = std::min(next, offset); break; }
            latest = v;
            any = true;
        }
        if (any) {
            const double plain = toPlain(*p, latest);
            if (engine_.params().get(p->id) != plain) engine_.setParam(p->id, plain);
            params_.publish(p->id, plain);
        }
    }
    return next;
}

template <class T>
void Processor::render(Vst::ProcessData& data, T** in, T** out) noexcept {
    const int nch = engine_.channels();
    for (int32 pos = 0; pos < data.numSamples;) {
        const int32 stop = std::min(applyChanges(data.inputParameterChanges, pos), data.numSamples);
        const T* i[2]{};
        T*       o[2]{};
        for (int c = 0; c < nch; ++c) { i[c] = in[c] + pos; o[c] = out[c] + pos; }
        engine_.process(i, o, stop - pos);
        pos = stop;
    }
}

tresult PLUGIN_API Processor::process(Vst::ProcessData& data) {
    ParamValues v;
    if (params_.takeChanges(v)) engine_.setParams(v);
    if (data.numSamples <= 0) {   // the host only delivers knob moves
        (void)applyChanges(data.inputParameterChanges, kMaxInt32 - 1);
        return kResultOk;
    }
    const int nch = engine_.channels();
    const bool ready = data.numInputs >= 1 && data.numOutputs >= 1 && data.inputs[0].numChannels >= nch && data.outputs[0].numChannels >= nch;
    if (!ready) {
        (void)applyChanges(data.inputParameterChanges, kMaxInt32 - 1);
        return kResultOk;
    }
    if (data.symbolicSampleSize == Vst::kSample64) render<Vst::Sample64>(data, data.inputs[0].channelBuffers64, data.outputs[0].channelBuffers64);
    else render<Vst::Sample32>(data, data.inputs[0].channelBuffers32, data.outputs[0].channelBuffers32);
    data.outputs[0].silenceFlags = 0;
    return kResultOk;
}

tresult PLUGIN_API Processor::setState(IBStream* state) {
    const auto v = readState(state);
    if (!v) return kResultFalse;
    params_.storeAll(*v);
    return kResultOk;
}
tresult PLUGIN_API Processor::getState(IBStream* state) { return writeText(state, saveState(params_.load())) ? kResultOk : kResultFalse; }

// ---- the knob half --------------------------------------------------------------------------------------

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    const tresult r = EditController::initialize(context);
    if (r != kResultOk) return r;
    for (const ParamInfo& p : kParams) parameters.addParameter(new Knob(p));
    return kResultOk;
}

tresult PLUGIN_API Controller::setComponentState(IBStream* state) {
    const auto v = readState(state);
    if (!v) return kResultFalse;
    for (const ParamInfo& p : kParams) setParamNormalized(static_cast<Vst::ParamID>(p.id), hsc::toNormalized(p, v->get(p.id)));
    return kResultOk;
}

tresult PLUGIN_API Controller::notify(Vst::IMessage* message) {
    if (message && message->getMessageID() && std::strcmp(message->getMessageID(), kTokenMessage) == 0) {
        int64 token = 0;
        if (message->getAttributes() && message->getAttributes()->getInt("token", token) == kResultOk) {
            std::lock_guard lock(registry().mutex);
            const auto it = registry().map.find(token);
            telemetry_ = it != registry().map.end() ? it->second.lock() : nullptr;
        }
        return kResultOk;
    }
    return EditController::notify(message);
}

IPlugView* PLUGIN_API Controller::createView(FIDString name) {
    if (name && std::strcmp(name, Vst::ViewType::kEditor) == 0) return new Editor(*this);
    return nullptr;
}

double Controller::normalized(ParamId id) const {
    return const_cast<Controller*>(this)->getParamNormalized(static_cast<Vst::ParamID>(id));
}
void Controller::setNormalized(ParamId id, double n) {
    setParamNormalized(static_cast<Vst::ParamID>(id), n);
    performEdit(static_cast<Vst::ParamID>(id), n);
}

// ---- the window ---------------------------------------------------------------------------------------------

Editor::Editor(Controller& controller) : controller_(&controller) {
    float w = 0, h = 0;
    workArea(w, h);
    zoom_  = systemZoom();
    scale_ = openingScale(Panel::kW, Panel::kH, Panel::kScale100, zoom_, w, h);
    ViewRect r = rectFor(scale_);
    setRect(r);
}
Editor::~Editor() = default;

tresult PLUGIN_API Editor::isPlatformTypeSupported(FIDString type) {
    return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) {
    if (!(factor > 0.0f) || !std::isfinite(factor)) return kInvalidArgument;
    zoom_ = factor;
    float w = 0, h = 0;
    workArea(w, h);
    scale_ = openingScale(Panel::kW, Panel::kH, size_, zoom_, w, h);
    ViewRect r = rectFor(scale_);
    if (r.getWidth() == rect.getWidth() && r.getHeight() == rect.getHeight()) return kResultOk;
    rect = r;
    if (!systemWindow) return kResultOk;   // the host asks for the size when it opens the window
    window_.resize(r.getWidth(), r.getHeight());
    if (plugFrame && !asking_) {
        asking_ = true;
        plugFrame->resizeView(this, &r);
        asking_ = false;
    }
    return kResultOk;
}

tresult PLUGIN_API Editor::checkSizeConstraint(ViewRect* r) {
    if (!r) return kInvalidArgument;
    const ViewRect fit = rectFor(scaleFor(*r));
    r->right  = r->left + fit.getWidth();
    r->bottom = r->top + fit.getHeight();
    return kResultTrue;
}

tresult PLUGIN_API Editor::onSize(ViewRect* r) {
    if (!r) return kInvalidArgument;
    const bool changed = r->getWidth() != rect.getWidth() || r->getHeight() != rect.getHeight();
    rect = *r;
    if (changed) {
        scale_ = scaleFor(*r);
        size_  = scale_ / zoom_;   // remember what the user chose if the zoom changes later
    }
    if (systemWindow) window_.resize(r->getWidth(), r->getHeight());
    return kResultTrue;
}

void Editor::attachedToParent() {
    std::string err;
    if (!window_.openChild(static_cast<HWND>(systemWindow), *controller_, fontFolder(), rect.getWidth(), rect.getHeight(), &err))
        ::OutputDebugStringA(("HEM Snake Charmer: the window could not open: " + err + "\n").c_str());
}
void Editor::removedFromParent() { window_.close(); }

} // namespace hsc::vst
