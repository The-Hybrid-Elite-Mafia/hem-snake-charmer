// =============================================================================
//  A small VST3 host that tests the plugin: first the same code linked in (so every memory call on
//  the audio path is counted), then the finished .vst3 file, window included.
//  usage: plugin_tests [<HEM Snake Charmer.vst3 bundle> [picture.png]]
// =============================================================================
#include "Engine.hpp"
#include "Harness.hpp"
#include "Panel.hpp"
#include "Plugin.hpp"

#include "hybrid/ui/Image.hpp"

#include <windowsx.h>

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <vector>

using namespace Steinberg;
using namespace hsc;
using namespace test;

extern "C" { IPluginFactory* PLUGIN_API GetPluginFactory(); }

namespace {

Vst::HostApplication gHost;

struct Handler final : Vst::IComponentHandler {
    std::map<Vst::ParamID, double> moved;
    int begins = 0, ends = 0;
    tresult PLUGIN_API beginEdit(Vst::ParamID) override { ++begins; return kResultOk; }
    tresult PLUGIN_API performEdit(Vst::ParamID id, Vst::ParamValue v) override { moved[id] = v; return kResultOk; }
    tresult PLUGIN_API endEdit(Vst::ParamID) override { ++ends; return kResultOk; }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
    tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

// One plugin instance, both halves, connected as a DAW would.
struct Copy {
    IPtr<Vst::IComponent> component;
    IPtr<Vst::IAudioProcessor> processor;
    IPtr<Vst::IEditController> controller;
    IPtr<Vst::IConnectionPoint> a, b;
    Handler handler;
    bool active = false;

    explicit Copy(IPluginFactory* f) {
        Vst::IComponent* c = nullptr;
        f->createInstance(vst::kProcessorUid, Vst::IComponent::iid, reinterpret_cast<void**>(&c));
        component = owned(c);
        component->initialize(&gHost);
        processor = FUnknownPtr<Vst::IAudioProcessor>(component);
        TUID cid;
        component->getControllerClassId(cid);
        Vst::IEditController* e = nullptr;
        f->createInstance(cid, Vst::IEditController::iid, reinterpret_cast<void**>(&e));
        controller = owned(e);
        controller->initialize(&gHost);
        controller->setComponentHandler(&handler);
        a = FUnknownPtr<Vst::IConnectionPoint>(component);
        b = FUnknownPtr<Vst::IConnectionPoint>(controller);
        a->connect(b);
        b->connect(a);
    }
    ~Copy() {
        stop();
        a->disconnect(b);
        b->disconnect(a);
        controller->setComponentHandler(nullptr);
        controller->terminate();
        component->terminate();
    }
    bool start(double fs, int channels, int maxBlock, bool wide = false) {
        Vst::SpeakerArrangement arr = channels == 1 ? Vst::SpeakerArr::kMono : Vst::SpeakerArr::kStereo;
        if (processor->setBusArrangements(&arr, 1, &arr, 1) != kResultTrue) return false;
        Vst::ProcessSetup s{Vst::kRealtime, wide ? Vst::kSample64 : Vst::kSample32, maxBlock, fs};
        if (processor->setupProcessing(s) != kResultOk) return false;
        component->activateBus(Vst::kAudio, Vst::kInput, 0, true);
        component->activateBus(Vst::kAudio, Vst::kOutput, 0, true);
        if (component->setActive(true) != kResultOk) return false;
        processor->setProcessing(true);
        active = true;
        return true;
    }
    void stop() {
        if (!active) return;
        processor->setProcessing(false);
        component->setActive(false);
        active = false;
    }
    template <class T>
    void process(T** in, T** out, int channels, int frames, Vst::IParameterChanges* changes = nullptr) {
        Vst::AudioBusBuffers i, o;
        i.numChannels = o.numChannels = channels;
        if constexpr (sizeof(T) == 8) { i.channelBuffers64 = in; o.channelBuffers64 = out; }
        else { i.channelBuffers32 = in; o.channelBuffers32 = out; }
        Vst::ProcessData d;
        d.processMode = Vst::kRealtime;
        d.symbolicSampleSize = sizeof(T) == 8 ? Vst::kSample64 : Vst::kSample32;
        d.numSamples = frames;
        d.numInputs = d.numOutputs = 1;
        d.inputs = &i;
        d.outputs = &o;
        d.inputParameterChanges = changes;
        processor->process(d);
    }
    void move(ParamId id, double plain) {   // as a knob move from the DAW, outside audio blocks
        const double n = toNormalized(info(id), plain);
        controller->setParamNormalized(static_cast<Vst::ParamID>(id), n);
        Vst::ParameterChanges c(1);
        int32 q = 0, p = 0;
        const Vst::ParamID pid = static_cast<Vst::ParamID>(id);
        c.addParameterData(pid, q)->addPoint(0, n, p);
        Vst::ProcessData d;
        d.inputParameterChanges = &c;
        processor->process(d);
    }
    double shown(ParamId id) const { return toPlain(info(id), controller->getParamNormalized(static_cast<Vst::ParamID>(id))); }
};

template <class T>
std::vector<std::vector<T>> signal(int channels, std::size_t n, double fs) {
    std::vector<std::vector<T>> s(static_cast<std::size_t>(channels), std::vector<T>(n));
    std::uint32_t r = 77;
    double last = 0;
    for (std::size_t i = 0; i < n; ++i) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        const double z = r / 2147483648.0 - 1.0, t = static_cast<double>(i) / fs;
        const double v = 0.25 * std::sin(1300 * t) + (std::fmod(t, 0.2) > 0.12 ? 0.3 * (z - last) : 0);
        last = z;
        for (std::size_t c = 0; c < s.size(); ++c) s[c][i] = static_cast<T>(c ? 0.7 * v : v);
    }
    return s;
}

template <class T>
std::size_t compare(IPluginFactory* f, double fs, int channels, int block, bool automate) {
    constexpr std::size_t n = 24000;
    const auto in = signal<T>(channels, n, fs);
    auto a = in, b = in;
    Copy host(f);
    host.move(ParamId::Threshold, -11);
    host.move(ParamId::Input, 2.5);
    host.move(ParamId::Width, 40);
    if (!host.start(fs, channels, block, sizeof(T) == 8)) return n;
    Engine e;
    e.setParam(ParamId::Threshold, -11);
    e.setParam(ParamId::Input, 2.5);
    e.setParam(ParamId::Width, 40);
    e.prepare(fs, channels);
    const std::map<std::size_t, std::pair<ParamId, double>> moves{{3000, {ParamId::Cutoff, 5000}}, {7777, {ParamId::Threshold, -18}}, {7801, {ParamId::Mix, 40}}, {15001, {ParamId::Bypass, 1}}, {20000, {ParamId::Bypass, 0}}};
    for (std::size_t p = 0; p < n;) {
        const std::size_t m = std::min<std::size_t>(static_cast<std::size_t>(block), n - p);
        Vst::ParameterChanges changes(4);
        if (automate)
            for (const auto& [at, what] : moves)
                if (at >= p && at < p + m) {
                    int32 q = 0, x = 0;
                    const auto id = static_cast<Vst::ParamID>(what.first);
                    changes.addParameterData(id, q)->addPoint(static_cast<int32>(at - p), toNormalized(info(what.first), what.second), x);
                }
        T* i[2] = {a[0].data() + p, a.back().data() + p};
        host.process<T>(i, i, channels, static_cast<int>(m), &changes);   // in place, as most DAWs do
        p += m;
    }
    for (std::size_t p = 0; p < n; ++p) {
        if (automate) if (const auto it = moves.find(p); it != moves.end()) e.setParam(it->second.first, it->second.second);
        T* i[2] = {b[0].data() + p, b.back().data() + p};
        e.process<T>(i, i, 1);
    }
    std::size_t bad = 0;
    for (std::size_t c = 0; c < a.size(); ++c) for (std::size_t i = 0; i < n; ++i) bad += std::memcmp(&a[c][i], &b[c][i], sizeof(T)) != 0;
    return bad;
}

void audio(IPluginFactory* f) {
    section("Audio through the plugin equals the engine, sample for sample");
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0}) {
        const std::size_t s = compare<float>(f, fs, 2, 512, true), m = compare<float>(f, fs, 1, 512, true), w = compare<double>(f, fs, 2, 512, true);
        check(s == 0 && m == 0 && w == 0, "%.1f kHz with automation: stereo %zu, mono %zu, 64-bit %zu samples differ", fs / 1000, s, m, w);
    }
    for (int b : {1, 37, 64, 333, 2048}) { const std::size_t s = compare<float>(f, 48000, 2, b, true); check(s == 0, "blocks of %d with automation: %zu samples differ", b, s); }
}

void fresh(IPluginFactory* f) {
    section("A fresh copy");
    Copy c(f);
    bool ok = c.controller->getParameterCount() == static_cast<int32>(kParamCount);
    std::string list;
    for (int32 i = 0; i < c.controller->getParameterCount(); ++i) {
        Vst::ParameterInfo p{};
        c.controller->getParameterInfo(i, p);
        const ParamInfo& want = kParams[static_cast<std::size_t>(i)];
        ok = ok && p.id == static_cast<Vst::ParamID>(want.id) && c.shown(want.id) == want.start;
        Vst::String128 text{};
        c.controller->getParamStringByValue(p.id, p.defaultNormalizedValue, text);
        list += std::string(want.name) + " ";
        for (const auto* t = text; *t; ++t) list.push_back(static_cast<char>(*t));
        list += ", ";
    }
    check(ok, "all ten controls at their starts: %s", list.c_str());
    if (!c.start(48000, 2, 512)) { check(false, "would not start"); return; }
    auto in = signal<float>(2, 48000, 48000), out = in;
    for (std::size_t p = 0; p + 512 <= 48000; p += 512) { float* i[2] = {&in[0][p], &in[1][p]}; float* o[2] = {&out[0][p], &out[1][p]}; c.process<float>(i, o, 2, 512); }
    check(in == out, "untouched knobs: output equals input");
    c.move(ParamId::Threshold, -12);
    double ei = 0, eo = 0;
    for (std::size_t p = 0; p + 512 <= 48000; p += 512) { float* i[2] = {&in[0][p], &in[1][p]}; float* o[2] = {&out[0][p], &out[1][p]}; c.process<float>(i, o, 2, 512); }
    for (std::size_t i = 24000; i < 47616; ++i) { ei += in[0][i] * in[0][i]; eo += out[0][i] * out[0][i]; }
    check(10 * std::log10(eo / ei) < -1, "only Threshold moved to -12 dB: level drops %.2f dB", 10 * std::log10(eo / ei));
    Vst::SpeakerArrangement q = Vst::SpeakerArr::k51, st = Vst::SpeakerArr::kStereo, mo = Vst::SpeakerArr::kMono;
    c.stop();
    check(c.processor->setBusArrangements(&q, 1, &q, 1) != kResultTrue && c.processor->setBusArrangements(&mo, 1, &st, 1) != kResultTrue, "surround and mono-to-stereo are refused");
}

void latency(IPluginFactory* f) {
    section("Latency, measured through the plugin");
    for (int mode = 0; mode < 4; ++mode) {
        Copy c(f);
        c.move(ParamId::Threshold, -10);
        if (mode == 1) c.move(ParamId::Bypass, 1);
        if (mode == 2) { c.move(ParamId::Bypass, 1); c.move(ParamId::Match, 1); }
        if (mode == 3) c.move(ParamId::Mix, 50);
        c.start(48000, 2, 1024);
        std::vector<float> l(1024), r(1024);
        l[500] = r[500] = 0.9f;
        float* io[2] = {l.data(), r.data()};
        c.process<float>(io, io, 2, 1024);
        int at = 0;
        while (at < 1024 && l[static_cast<std::size_t>(at)] == 0) ++at;
        const char* names[4] = {"normal", "Bypass", "Bypass + Match", "Mix 50"};
        check(at - 500 == static_cast<int>(c.processor->getLatencySamples()), "%s: measured %d samples, reported %u", names[mode], at - 500, c.processor->getLatencySamples());
    }
}

void songs(IPluginFactory* f) {
    section("Save a song with two copies, open it again");
    IPtr<MemoryStream> saved[2] = {owned(new MemoryStream), owned(new MemoryStream)};
    ParamValues want[2];
    for (int k = 0; k < 2; ++k) {
        Copy c(f);
        c.start(48000, 2, 512);
        for (std::size_t i = 0; i < kParamCount; ++i) {
            const ParamInfo& p = kParams[i];
            const double v = p.taper == Taper::Switch ? (k ? 1 - p.start : static_cast<double>(i % 2)) : toPlain(p, k ? 0.137 + 0.07 * static_cast<double>(i) : 0.911 - 0.08 * static_cast<double>(i));
            want[k].set(p.id, v);
            c.move(p.id, want[k].get(p.id));
        }
        check(c.component->getState(saved[k]) == kResultOk, "copy %d saved", k + 1);
    }   // both copies are gone now: the DAW is closed
    for (int k = 0; k < 2; ++k) {
        Copy c(f);
        int64 at = 0;
        saved[k]->seek(0, IBStream::kIBSeekSet, &at);
        const bool a = c.component->setState(saved[k]) == kResultOk;
        saved[k]->seek(0, IBStream::kIBSeekSet, &at);
        const bool b = c.controller->setComponentState(saved[k]) == kResultOk;
        IPtr<MemoryStream> again = owned(new MemoryStream);
        c.component->getState(again);
        int right = 0;
        for (const ParamInfo& p : kParams) right += c.shown(p.id) == want[k].get(p.id);
        const bool same = again->getSize() == saved[k]->getSize() && std::memcmp(again->getData(), saved[k]->getData(), static_cast<std::size_t>(again->getSize())) == 0;
        check(a && b && right == 10 && same, "copy %d opened again: %d of 10 controls exactly where they were (Threshold %.4f, Pan %.4f)", k + 1, right, c.shown(ParamId::Threshold), c.shown(ParamId::Pan));
        Copy other(f);   // and does the sound use them? compare with the engine
        saved[k]->seek(0, IBStream::kIBSeekSet, &at);
        other.component->setState(saved[k]);
        other.start(48000, 2, 512);
        Engine e;
        e.setParams(want[k]);
        e.prepare(48000, 2);
        auto s = signal<float>(2, 24064, 48000), t = s;
        for (std::size_t p = 0; p < 24064; p += 512) { float* i[2] = {&s[0][p], &s[1][p]}; float* j[2] = {&t[0][p], &t[1][p]}; other.process<float>(i, i, 2, 512); e.process<float>(j, j, 512); }
        check(s == t, "copy %d sounds the same as before", k + 1);
    }
    Copy c(f);
    IPtr<MemoryStream> junk = owned(new MemoryStream);
    int32 w = 0;
    char bad[] = "not a song";
    junk->write(bad, 10, &w);
    int64 at = 0;
    junk->seek(0, IBStream::kIBSeekSet, &at);
    check(c.component->setState(junk) != kResultOk && c.shown(ParamId::Mix) == 100, "broken data is refused, knobs stay");
}

void memory(IPluginFactory* f) {
    section("No memory grabbed on the audio thread (whole plugin)");
    Copy c(f);
    c.start(48000, 2, 512);
    auto in = signal<float>(2, 512, 48000);
    float* i[2] = {in[0].data(), in[1].data()};
    std::uint64_t calls = 0;
    for (const ParamInfo& p : kParams)
        for (double n : {0.0, 0.5, 1.0, toNormalized(p, p.start)}) {
            Vst::ParameterChanges ch(4);   // the host's own memory, prepared before the count starts
            int32 q = 0, x = 0;
            const auto id = static_cast<Vst::ParamID>(p.id);
            ch.addParameterData(id, q)->addPoint(100, n, x);
            MemoryWatch w;
            c.process<float>(i, i, 2, 512, &ch);
            for (int k = 0; k < 20; ++k) c.process<float>(i, i, 2, 512);
            calls += MemoryWatch::calls();
        }
    check(calls == 0, "every control moved while audio runs: %llu memory calls", static_cast<unsigned long long>(calls));
}

// ---- the window ----------------------------------------------------------------------------------------
struct Frame final : IPlugFrame {
    HWND window = nullptr;
    int asked = 0;
    tresult PLUGIN_API resizeView(IPlugView* v, ViewRect* r) override { ++asked; ::SetWindowPos(window, nullptr, 0, 0, r->getWidth(), r->getHeight(), SWP_NOMOVE | SWP_NOZORDER); return v->onSize(r); }
    tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

void window(IPluginFactory* f, const std::filesystem::path& picture) {
    section("The plugin's window");
    Copy c(f);
    c.start(48000, 2, 512);
    IPtr<IPlugView> view = owned(c.controller->createView(Vst::ViewType::kEditor));
    if (!check(view != nullptr, "the plugin offers a window")) return;
    ViewRect size;
    view->getSize(&size);
    Frame frame;
    frame.window = ::CreateWindowExW(0, L"STATIC", L"host", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, size.getWidth(), size.getHeight(), nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
    view->setFrame(&frame);
    const bool attached = view->attached(frame.window, kPlatformTypeHWND) == kResultOk;
    HWND child = ::GetWindow(frame.window, GW_CHILD);
    if (!check(attached && child, "opens inside a host window at %d x %d", size.getWidth(), size.getHeight())) return;

    auto sound = signal<float>(2, 48000, 48000);
    std::size_t pos = 0;
    auto live = [&](int ms) {   // audio keeps running while the window works
        const auto until = ::GetTickCount64() + static_cast<ULONGLONG>(ms);
        while (::GetTickCount64() < until) {
            Vst::ParameterChanges ch(10);
            for (const auto& [id, v] : c.handler.moved) { int32 q = 0, x = 0; ch.addParameterData(id, q)->addPoint(0, v, x); }
            c.handler.moved.clear();
            float l[512], r[512];
            for (int i = 0; i < 512; ++i) { l[i] = sound[0][pos]; r[i] = sound[1][pos]; pos = (pos + 1) % 48000; }
            float* io[2] = {l, r};
            c.process<float>(io, io, 2, 512, &ch);
            MSG m;
            for (int k = 0; k < 20 && ::PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE); ++k) { ::TranslateMessage(&m); ::DispatchMessageW(&m); }
            ::Sleep(8);
        }
    };
    auto spot = [&](const Rect& d) {   // panel units to pixels
        RECT r{};
        ::GetClientRect(child, &r);
        const float s = std::min(static_cast<float>(r.right) / Panel::kW, static_cast<float>(r.bottom) / Panel::kH);
        return MAKELPARAM(std::lround((static_cast<float>(r.right) - Panel::kW * s) * 0.5f + d.cx() * s), std::lround((static_cast<float>(r.bottom) - Panel::kH * s) * 0.5f + d.cy() * s));
    };
    auto click = [&](const Rect& d) { ::SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, spot(d)); ::SendMessageW(child, WM_LBUTTONUP, 0, spot(d)); live(120); };
    auto twice = [&](const Rect& d) { ::SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, spot(d)); ::SendMessageW(child, WM_LBUTTONUP, 0, spot(d)); ::SendMessageW(child, WM_LBUTTONDBLCLK, MK_LBUTTON, spot(d)); ::SendMessageW(child, WM_LBUTTONUP, 0, spot(d)); live(120); };
    live(400);

    for (ParamId id : {ParamId::Cutoff, ParamId::Threshold, ParamId::Input, ParamId::Output, ParamId::Mix, ParamId::Width, ParamId::Pan}) {
        const double before = c.shown(id);
        const int up = id == ParamId::Cutoff || id == ParamId::Width || id == ParamId::Pan ? -1 : 1;
        const LPARAM p = spot(Panel::controlBox(id));
        ::SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, p);
        for (int k = 1; k <= 6; ++k) { ::SendMessageW(child, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(GET_X_LPARAM(p), GET_Y_LPARAM(p) + up * 6 * k)); live(35); }
        ::SendMessageW(child, WM_LBUTTONUP, 0, MAKELPARAM(GET_X_LPARAM(p), GET_Y_LPARAM(p) + up * 36));
        live(80);
        const double after = c.shown(id);
        twice(Panel::controlBox(id));
        check(after != before && c.shown(id) == info(id).start, "%s: dragged from %s to %s, double-click brings it back to %s", info(id).name, formatValue(info(id), before).c_str(), formatValue(info(id), after).c_str(), formatValue(info(id), c.shown(id)).c_str());
        twice(Panel::readoutBox(id));
        for (int k = 0; k < 40 && !::GetWindow(child, GW_CHILD); ++k) live(25);   // software graphics here: up to a second
        HWND box = ::GetWindow(child, GW_CHILD);
        const char* typed = id == ParamId::Cutoff ? "4.2k" : id == ParamId::Pan ? "25 L" : id == ParamId::Mix ? "80" : "-9";
        if (box) { ::SetWindowTextA(box, typed); ::SendMessageW(box, WM_KEYDOWN, VK_RETURN, 0); }
        for (int k = 0; k < 40 && ::GetWindow(child, GW_CHILD); ++k) live(25);
        live(60);
        const double want = *parseValue(info(id), typed);
        check(box && c.shown(id) == want && !::GetWindow(child, GW_CHILD), "%s: double-click the number, type \"%s\", get %s", info(id).name, typed, formatValue(info(id), c.shown(id)).c_str());
    }
    for (ParamId id : {ParamId::Listen, ParamId::Match, ParamId::Bypass}) {
        click(Panel::controlBox(id));
        const bool on = c.shown(id) == 1;
        click(Panel::controlBox(id));
        check(on && c.shown(id) == 0, "%s: click turns it on, click again turns it off", info(id).name);
    }
    check(c.handler.begins == c.handler.ends && c.handler.begins > 0, "every knob move is opened and closed for automation (%d and %d)", c.handler.begins, c.handler.ends);
    click(Panel::powerButton());
    const bool off = c.shown(ParamId::Bypass) == 1;
    click(Panel::powerButton());
    check(off && c.shown(ParamId::Bypass) == 0, "power button: click bypasses, click again brings the plug-in back");
    while (!c.handler.moved.empty()) live(20);   // the host hands over the last move with its next block
    live(20);
    IPtr<MemoryStream> st = owned(new MemoryStream);
    c.component->getState(st);
    const auto now = loadState(std::string_view(st->getData(), static_cast<std::size_t>(st->getSize())));
    int same = 0;
    if (now) for (const ParamInfo& p : kParams) {
        same += now->get(p.id) == c.shown(p.id);
        if (now->get(p.id) != c.shown(p.id)) std::printf("        %s: window %.6f, audio %.6f\n", p.name, c.shown(p.id), now->get(p.id));
    }
    check(same == 10, "the audio half has the same values as the window: %d of 10", same);

    if (FUnknownPtr<IPlugViewContentScaleSupport> zoom(view); check(zoom.getInterface() != nullptr, "follows the host's display zoom")) {
        for (float z : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f}) {
            zoom->setContentScaleFactor(z);
            live(150);
            view->getSize(&size);
            RECT r{}, work{};
            ::GetClientRect(child, &r);
            ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const bool fits = size.getWidth() <= work.right - work.left && size.getHeight() <= work.bottom - work.top;
            check(fits && r.right == size.getWidth() && r.bottom == size.getHeight() && std::fabs(static_cast<float>(size.getWidth()) / Panel::kW - static_cast<float>(size.getHeight()) / Panel::kH) * Panel::kW < 2, "zoom %.0f %%: %d x %d on a %ld x %ld desktop", static_cast<double>(z) * 100, size.getWidth(), size.getHeight(), work.right - work.left, work.bottom - work.top);
        }
        zoom->setContentScaleFactor(1.0f);
    }
    ViewRect odd(0, 0, 1000, 900);
    view->checkSizeConstraint(&odd);
    check(std::fabs(static_cast<float>(odd.getWidth()) / Panel::kW - static_cast<float>(odd.getHeight()) / Panel::kH) * Panel::kW < 2, "dragging the window keeps its shape: 1000 x 900 becomes %d x %d", odd.getWidth(), odd.getHeight());
    ::SetWindowPos(frame.window, nullptr, 0, 0, odd.getWidth(), odd.getHeight(), SWP_NOMOVE | SWP_NOZORDER);   // the host grows its own window first
    view->onSize(&odd);
    live(1500);

    if (!picture.empty()) {   // what is really on the screen
        // The driver draws straight to the desktop, so the desktop itself is read, and Windows is asked for the window's own content.
        RECT r{};
        ::GetClientRect(child, &r);
        POINT at{0, 0};
        ::ClientToScreen(child, &at);
        std::size_t best = 0;
        for (const char* way : {"desktop", "window"}) {
            HDC screen = ::GetDC(nullptr), mem = ::CreateCompatibleDC(screen);
            BITMAPINFO bi{};
            bi.bmiHeader = {sizeof(BITMAPINFOHEADER), r.right, -r.bottom, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            void* bits = nullptr;
            HBITMAP bmp = ::CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            HGDIOBJ old = ::SelectObject(mem, bmp);
            if (way[0] == 'd') ::BitBlt(mem, 0, 0, r.right, r.bottom, screen, at.x, at.y, SRCCOPY);
            else ::PrintWindow(child, mem, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
            ::GdiFlush();
            hc::ui::Image img;
            img.width = static_cast<std::uint32_t>(r.right);
            img.height = static_cast<std::uint32_t>(r.bottom);
            img.rgba.resize(static_cast<std::size_t>(r.right) * static_cast<std::size_t>(r.bottom) * 4);
            const auto* s = static_cast<const std::uint8_t*>(bits);
            std::size_t lit = 0;
            for (std::size_t i = 0; i < img.rgba.size(); i += 4) {
                img.rgba[i] = s[i + 2]; img.rgba[i + 1] = s[i + 1]; img.rgba[i + 2] = s[i]; img.rgba[i + 3] = 255;
                lit += s[i] > 180 && s[i + 1] > 150 && s[i + 2] < 90;   // lit cyan
            }
            ::SelectObject(mem, old);
            ::DeleteObject(bmp);
            ::DeleteDC(mem);
            ::ReleaseDC(nullptr, screen);
            std::printf("        read from the %s: %zu lit cyan pixels\n", way, lit);
            if (lit >= best) { hc::ui::writePng(picture, img); best = lit; }
        }
        check(best > 2000, "the live window really shows the panel, %zu lit cyan pixels", best);
    }
    view->removed();
    for (int k = 0; k < 5; ++k) { view->attached(frame.window, kPlatformTypeHWND); live(80); view->removed(); }
    check(::GetWindow(frame.window, GW_CHILD) == nullptr, "opened and closed five more times, nothing left behind");
    view->setFrame(nullptr);
    view = nullptr;
    ::DestroyWindow(frame.window);
}

void all(IPluginFactory* f) { fresh(f); audio(f); latency(f); songs(f); }

} // namespace

int main(int argc, char** argv) {
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::printf("HEM Snake Charmer plugin tests\n");
    IPluginFactory* f = GetPluginFactory();
    all(f);
    memory(f);
    if (argc > 1) {
        const std::filesystem::path bundle = argv[1];
        const auto file = bundle / "Contents" / "x86_64-win" / bundle.filename();
        std::printf("\n#### now the finished file: %s\n", file.string().c_str());
        HMODULE m = ::LoadLibraryW(file.c_str());
        if (check(m != nullptr, "the .vst3 loads")) {
            using Init = bool(PLUGIN_API*)();
            using Get = IPluginFactory*(PLUGIN_API*)();
            if (auto init = reinterpret_cast<Init>(::GetProcAddress(m, "InitDll"))) init();
            const auto get = reinterpret_cast<Get>(::GetProcAddress(m, "GetPluginFactory"));
            IPluginFactory* real = get();
            all(real);
            window(real, argc > 2 ? argv[2] : "");
            real->release();
            if (auto exit = reinterpret_cast<Init>(::GetProcAddress(m, "ExitDll"))) exit();
            ::FreeLibrary(m);
        }
    }
    f->release();
    return summary("PLUGIN");
}
