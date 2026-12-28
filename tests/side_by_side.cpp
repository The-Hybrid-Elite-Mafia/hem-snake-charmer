// HEM Snake Charmer 0.9.0 and HEM Snake Charmer 3D, the two finished files, loaded together like in one song.
//   side_by_side twins  <0.9.0 .vst3> <3D .vst3>                 same sound, separate identities, CPU
//   side_by_side screen <fonts folder> <picture folder> <voice.wav>   the 3D screen: pixels, zooms, speed, fallback
#include "Harness.hpp"
#include "PanelWindow.hpp"
#include "Sizing.hpp"
#include "Tap.hpp"

#include "hybrid/ui/Image.hpp"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

using namespace hsc;
using namespace test;
using namespace Steinberg;

namespace {

Vst::HostApplication gHost;
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }
double cpuSeconds() {
    FILETIME a, b, k, u;
    ::GetProcessTimes(::GetCurrentProcess(), &a, &b, &k, &u);
    const auto s = [](FILETIME f) { return static_cast<double>((static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime) * 1e-7; };
    return s(k) + s(u);
}
void pump() { MSG m; for (int k = 0; k < 50 && ::PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE); ++k) { ::TranslateMessage(&m); ::DispatchMessageW(&m); } }

struct File {
    HMODULE module = nullptr;
    IPluginFactory* factory = nullptr;
    PClassInfo effect{};
    explicit File(const std::filesystem::path& bundle) {
        module = ::LoadLibraryW((bundle / "Contents" / "x86_64-win" / bundle.filename()).c_str());
        if (!module) return;
        if (auto init = reinterpret_cast<bool(PLUGIN_API*)()>(::GetProcAddress(module, "InitDll"))) init();
        if (auto get = reinterpret_cast<IPluginFactory*(PLUGIN_API*)()>(::GetProcAddress(module, "GetPluginFactory"))) factory = get();
        for (int32 i = 0; factory && i < factory->countClasses(); ++i) { PClassInfo c; factory->getClassInfo(i, &c); if (std::strcmp(c.category, kVstAudioEffectClass) == 0) effect = c; }
    }
};

struct Copy {
    IPtr<Vst::IComponent> component;
    IPtr<Vst::IAudioProcessor> processor;
    IPtr<Vst::IEditController> controller;
    IPtr<Vst::IConnectionPoint> a, b;
    IPtr<IPlugView> view;
    HWND frame = nullptr;
    TUID controllerId{};
    bool wide = false;

    explicit Copy(File& f) {
        Vst::IComponent* c = nullptr;
        f.factory->createInstance(f.effect.cid, Vst::IComponent::iid, reinterpret_cast<void**>(&c));
        component = owned(c);
        component->initialize(&gHost);
        processor = FUnknownPtr<Vst::IAudioProcessor>(component);
        component->getControllerClassId(controllerId);
        Vst::IEditController* e = nullptr;
        f.factory->createInstance(controllerId, Vst::IEditController::iid, reinterpret_cast<void**>(&e));
        controller = owned(e);
        controller->initialize(&gHost);
        a = FUnknownPtr<Vst::IConnectionPoint>(component);
        b = FUnknownPtr<Vst::IConnectionPoint>(controller);
        a->connect(b);
        b->connect(a);
    }
    void start(double fs, int channels, bool sixtyFour) {
        wide = sixtyFour;
        Vst::SpeakerArrangement arr = channels == 1 ? Vst::SpeakerArr::kMono : Vst::SpeakerArr::kStereo;
        processor->setBusArrangements(&arr, 1, &arr, 1);
        Vst::ProcessSetup s{Vst::kRealtime, wide ? Vst::kSample64 : Vst::kSample32, 4096, fs};
        processor->setupProcessing(s);
        component->activateBus(Vst::kAudio, Vst::kInput, 0, true);
        component->activateBus(Vst::kAudio, Vst::kOutput, 0, true);
        component->setActive(true);
        processor->setProcessing(true);
    }
    template <class T>
    void run(T** io, int channels, int n, Vst::IParameterChanges* ch = nullptr) {
        Vst::AudioBusBuffers i, o;
        i.numChannels = o.numChannels = channels;
        if constexpr (sizeof(T) == 8) i.channelBuffers64 = o.channelBuffers64 = io; else i.channelBuffers32 = o.channelBuffers32 = io;
        Vst::ProcessData d;
        d.processMode = Vst::kRealtime;
        d.symbolicSampleSize = sizeof(T) == 8 ? Vst::kSample64 : Vst::kSample32;
        d.numSamples = n;
        d.numInputs = d.numOutputs = 1;
        d.inputs = &i;
        d.outputs = &o;
        d.inputParameterChanges = ch;
        processor->process(d);
    }
    void set(ParamId id, double plain) {
        Vst::ParameterChanges c(1);
        int32 q = 0, p = 0;
        const auto pid = static_cast<Vst::ParamID>(id);
        c.addParameterData(pid, q)->addPoint(0, toNormalized(info(id), plain), p);
        controller->setParamNormalized(pid, toNormalized(info(id), plain));
        Vst::ProcessData d;
        d.inputParameterChanges = &c;
        processor->process(d);
    }
    bool open() {
        view = owned(controller->createView(Vst::ViewType::kEditor));
        ViewRect r;
        view->getSize(&r);
        frame = ::CreateWindowExW(0, L"STATIC", L"host", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, r.getWidth(), r.getHeight(), nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
        return view->attached(frame, kPlatformTypeHWND) == kResultOk;
    }
    ~Copy() {
        if (view) { view->removed(); view = nullptr; }
        if (frame) ::DestroyWindow(frame);
        processor->setProcessing(false);
        component->setActive(false);
        a->disconnect(b);
        b->disconnect(a);
        controller->terminate();
        component->terminate();
    }
};

struct Noise { std::uint32_t s = 77; double operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s / 2147483648.0 - 1.0; } };

template <class T>
std::size_t twins(File& f, File& g, double fs, int channels, int block) {
    Copy one(f), two(g);
    one.start(fs, channels, sizeof(T) == 8);
    two.start(fs, channels, sizeof(T) == 8);
    Noise z, knobs;
    double last = 0;
    std::size_t bad = 0;
    std::vector<T> l(static_cast<std::size_t>(block)), r(l.size()), l2, r2;
    for (std::size_t at = 0; at < static_cast<std::size_t>(fs * 0.7); at += l.size()) {
        for (std::size_t i = 0; i < l.size(); ++i) {
            const double t = static_cast<double>(at + i) / fs, n = z();
            const double x = 0.25 * std::sin(1300 * t) + (std::fmod(t, 0.2) > 0.12 ? 0.3 * (n - last) : 0);
            last = n;
            l[i] = static_cast<T>(x);
            r[i] = static_cast<T>(0.7 * x + 0.01 * n);
        }
        l2 = l;
        r2 = r;
        Vst::ParameterChanges ch(10);
        for (const ParamInfo& p : kParams) if (knobs() > 0.8) { int32 q = 0, x = 0; ch.addParameterData(static_cast<Vst::ParamID>(p.id), q)->addPoint(block / 2, 0.5 + 0.5 * knobs(), x); }
        T* a[2] = {l.data(), r.data()};
        T* b[2] = {l2.data(), r2.data()};
        one.run<T>(a, channels, block, &ch);
        two.run<T>(b, channels, block, &ch);
        bad += std::memcmp(l.data(), l2.data(), l.size() * sizeof(T)) != 0 || std::memcmp(r.data(), r2.data(), r.size() * sizeof(T)) != 0;
    }
    return bad;
}

double audioLoad(File& f, int copies, double seconds) {   // % of one processor core while playing
    std::vector<std::unique_ptr<Copy>> c;
    for (int i = 0; i < copies; ++i) { c.push_back(std::make_unique<Copy>(f)); c.back()->set(ParamId::Threshold, -10); c.back()->start(48000, 2, false); }
    Noise z;
    std::vector<float> l(512), r(512);
    double spent = 0;
    const int blocks = static_cast<int>(seconds * 48000 / 512);
    for (int k = 0; k < blocks; ++k) {
        for (std::size_t i = 0; i < 512; ++i) l[i] = r[i] = static_cast<float>(0.2 * z());
        const auto t = Clock::now();
        for (auto& x : c) { float* io[2] = {l.data(), r.data()}; x->run<float>(io, 2, 512); }
        spent += since(t);
    }
    return 100 * spent / (blocks * 512 / 48000.0);
}

double openLoad(File& f, int copies, double seconds) {    // whole process, windows and drawing included
    std::vector<std::unique_ptr<Copy>> c;
    bool ok = true;
    for (int i = 0; i < copies; ++i) { c.push_back(std::make_unique<Copy>(f)); c.back()->set(ParamId::Threshold, -10); c.back()->start(48000, 2, false); ok = c.back()->open() && ok; }
    if (!ok) return -1;
    Noise z;
    std::vector<float> l(512), r(512);
    const auto t0 = Clock::now();
    double c0 = 0, from = 0;
    std::uint64_t done = 0;
    int rounds = 0;
    while (from == 0 || since(t0) - from < seconds) {        // always the full time after settling, however slow the drawing is
        ++rounds;
        if (c0 == 0 && since(t0) > 4) { c0 = cpuSeconds(); from = since(t0); }   // settled
        while (static_cast<double>(done) * 512 / 48000 < since(t0)) {
            for (std::size_t i = 0; i < 512; ++i) l[i] = r[i] = static_cast<float>(0.2 * z());
            for (auto& x : c) { float* io[2] = {l.data(), r.data()}; x->run<float>(io, 2, 512); }
            ++done;
        }
        pump();
        ::Sleep(1);
    }
    const double used = cpuSeconds() - c0, time = since(t0) - from;
    std::printf("        (%d copies: %.1f s of processor time in %.1f s, %d rounds, %lu cores here)\n", copies, used, time, rounds, ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    return 100 * used / time;
}

std::string hex(const TUID id) { std::string s; char b[3]; for (int i = 0; i < 16; ++i) { std::snprintf(b, sizeof b, "%02X", static_cast<unsigned char>(id[i])); s += b; } return s; }

int runTwins(const char* a, const char* b) {
    section("The two finished files, loaded together");
    File f{std::filesystem::path(a)}, g{std::filesystem::path(b)};
    if (!check(f.factory && g.factory, "both load in one host")) return summary("TWINS");
    {
        Copy x(f), y(g);
        check(std::strcmp(f.effect.name, "HEM Snake Charmer") == 0 && std::strcmp(g.effect.name, "HEM Snake Charmer 3D") == 0, "names: \"%s\" and \"%s\"", f.effect.name, g.effect.name);
        check(hex(f.effect.cid) != hex(g.effect.cid) && hex(x.controllerId) != hex(y.controllerId), "own ids: %s and %s", hex(f.effect.cid).c_str(), hex(g.effect.cid).c_str());
        bool same = x.controller->getParameterCount() == y.controller->getParameterCount();
        for (int32 i = 0; same && i < x.controller->getParameterCount(); ++i) {
            Vst::ParameterInfo p{}, q{};
            x.controller->getParameterInfo(i, p);
            y.controller->getParameterInfo(i, q);
            same = p.id == q.id && std::memcmp(p.title, q.title, sizeof p.title) == 0 && p.defaultNormalizedValue == q.defaultNormalizedValue && p.stepCount == q.stepCount && p.flags == q.flags;
        }
        check(same, "the same %d controls with the same starts", x.controller->getParameterCount());
        check(x.processor->getLatencySamples() == 0 && y.processor->getLatencySamples() == 0, "no delay in either");
    }
    std::size_t total = 0;
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0})
        for (int ch : {1, 2})
            for (int block : {64, 480, 1023}) total += twins<float>(f, g, fs, ch, block) + twins<double>(f, g, fs, ch, block);
    check(total == 0, "same sound in, same knob moves: %zu blocks differ, bit for bit, over 48 runs (44.1 to 192 kHz, mono and stereo, 32 and 64 bit)", total);

    section("CPU (this robot PC; percent of one core)");
    const double a1 = audioLoad(f, 1, 20), b1 = audioLoad(g, 1, 20), a10 = audioLoad(f, 10, 8), b10 = audioLoad(g, 10, 8);
    check(b1 < 5 && b10 < 50, "windows closed: 0.9.0 %.2f %% and %.2f %% (1 and 10 copies), 3D %.2f %% and %.2f %%", a1, a10, b1, b10);
    std::printf("        windows open, drawn by the processor because this PC has no graphics card (a real card takes nearly all of this away):\n");
    std::printf("        0.9.0: 1 copy %.0f %%, 10 copies %.0f %%\n", openLoad(f, 1, 8), openLoad(f, 10, 12));
    const double o1 = openLoad(g, 1, 8), o10 = openLoad(g, 10, 12);
    std::printf("        3D:    1 copy %.0f %%, 10 copies %.0f %%\n", o1, o10);
    check(o1 >= 0 && o10 >= 0, "ten 3D windows open at once, playing");
    return summary("TWINS");
}

// ---- the screen ----------------------------------------------------------------------------------------------
struct Host final : PanelHost {
    ParamValues v;
    std::unique_ptr<Telemetry3D> t = std::make_unique<Telemetry3D>();
    TappedEngine e;
    double normalized(ParamId i) const override { return toNormalized(info(i), v.get(i)); }
    void beginEdit(ParamId) override {}
    void setNormalized(ParamId i, double n) override { v.set(i, toPlain(info(i), n)); e.setParams(v); }
    void endEdit(ParamId) override {}
    Telemetry3D* telemetry() override { return t.get(); }
    void start() { e.setParams(v); e.setTelemetry(t.get()); e.prepare(48000, 2); }
    void play(const float* x, int n) { std::vector<float> l(x, x + n), r = l; float* io[2] = {l.data(), r.data()}; e.process<float>(io, io, n); }
};

std::vector<float> wav(const char* file) {
    std::ifstream f(file, std::ios::binary);
    std::vector<char> b((std::istreambuf_iterator<char>(f)), {});
    std::vector<float> x;
    if (b.size() < 1000) return x;
    std::size_t at = 12;
    while (at + 8 < b.size() && std::memcmp(&b[at], "data", 4) != 0) { std::uint32_t n = 0; std::memcpy(&n, &b[at + 4], 4); at += 8 + n; }
    for (at += 8; at + 1 < b.size(); at += 2) { std::int16_t v = 0; std::memcpy(&v, &b[at], 2); x.push_back(v / 32768.0f); }
    return x;
}

struct Seen { std::size_t orange = 0, cyan = 0; double top = 1e9, x = 0; };   // inside the 3D picture, design units
Seen look(const hc::ui::Image& img, float x0 = 700, float x1 = 1780) {
    const float k = static_cast<float>(img.width) / Panel::kW;
    Seen s;
    for (int y = static_cast<int>(470 * k); y < static_cast<int>(705 * k); ++y)
        for (int x = static_cast<int>(x0 * k); x < static_cast<int>(x1 * k); ++x) {
            const auto* c = img.at(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y));
            if (c[0] > 120 && c[0] > c[2] + 60) ++s.orange;
            if (c[2] > 150 && c[2] > c[0] + 60) { ++s.cyan; if (static_cast<double>(y) / k < s.top) { s.top = y / k; s.x = x / k; } }
        }
    return s;
}

int runScreen(const std::filesystem::path& fonts, const std::filesystem::path& out, const char* voice) {
    std::filesystem::create_directories(out);
    const std::vector<float> x = wav(voice);
    if (!check(x.size() > 48000, "a speaking voice of %.1f s", static_cast<double>(x.size()) / 48000)) return summary("SCREEN");
    std::string err;

    for (const bool plain : {false, true}) {
        section(plain ? "Fallback, for a graphics card that refuses the 3D screen: the same truth in plain lines" : "What the pixels say");
        const auto tone = [](double hz, double amp, double s) { std::vector<float> v(static_cast<std::size_t>(48000 * s)); for (std::size_t i = 0; i < v.size(); ++i) v[i] = static_cast<float>(amp * std::sin(2 * std::numbers::pi * hz * static_cast<double>(i) / 48000)); return v; };
        const auto show = [&](double thr, const std::vector<float>& sound, const char* name) {
            Host h;
            h.v.set(ParamId::Threshold, thr);
            h.start();
            PanelWindow w;
            if (!w.openHidden(h, fonts, 1932, 1087, &err)) return Seen{};
            w.drawPlain(plain);
            for (std::size_t p = 0; p + 800 <= sound.size(); p += 800) { h.play(&sound[p], 800); w.panel()->update(1 / 60.0); }
            const auto img = w.snapshot();
            if (name) hc::ui::writePng(out / (std::string(plain ? "plain_" : "3d_") + name), img);
            check(w.drawing().plain == plain, "drawn %s", plain ? "with plain lines" : "in full 3D");
            return look(img);
        };
        for (double hz : {300.0, 1000.0, 4000.0}) {
            const Seen s = show(0, tone(hz, 0.5, 0.35), nullptr);
            check(std::fabs(s.x - Scene::freqX(hz)) < 14 && std::fabs(s.top - Scene::levelY(-6)) < 9 && s.orange == 0, "%.0f Hz at -6 dB, no cut: tip at %.0f, %.0f (its mark is %.0f, %.0f), %zu orange pixels", hz, s.x, s.top, Scene::freqX(hz), Scene::levelY(-6), s.orange);
        }
        const Seen cut = show(-10, tone(4000, 0.5, 0.35), "cut.png");
        check(cut.orange > 100 && std::fabs(cut.top - Scene::levelY(-16)) < 12, "4000 Hz cut by 10 dB: %zu orange pixels, cyan tip at %.0f (-16 dB is %.0f)", cut.orange, cut.top, Scene::levelY(-16));
        std::vector<float> quiet = tone(1000, 0.5, 0.3);
        quiet.resize(quiet.size() + 48000 * 4, 0.0f);
        const Seen none = show(-10, quiet, "silence.png");
        check(none.orange == 0 && none.cyan == 0, "four seconds of silence: %zu orange, %zu bright pixels: flat", none.orange, none.cyan);
    }

    section("The 3D screen on the voice, at every Windows zoom");
    for (int zoom : {100, 125, 150, 175, 200}) {
        const float s = Panel::kScale100 * static_cast<float>(zoom) / 100;
        Host h;
        for (const auto& [id, v] : {std::pair{ParamId::Threshold, -10.0}, {ParamId::Cutoff, 3400.0}}) h.v.set(id, v);
        h.start();
        PanelWindow w;
        if (!check(w.openHidden(h, fonts, std::lround(Panel::kW * s), std::lround(Panel::kH * s), &err), "%d %%: open %s", zoom, err.c_str())) continue;
        hc::ui::Image best;
        std::size_t most = 0;
        for (std::size_t p = 0; p + 800 <= x.size() && p < 48000 * 4; p += 800) {
            h.play(&x[p], 800);
            w.panel()->update(1 / 60.0);
            if (p > 48000 && w.panel()->meters().reductionDb > 4 && p % 4000 == 0) { auto img = w.snapshot(); const Seen q = look(img); if (std::min(q.orange, q.cyan) >= most) { most = std::min(q.orange, q.cyan); best = std::move(img); } }
        }
        check(most > 50 && hc::ui::writePng(out / ("voice_" + std::to_string(zoom) + ".png"), best), "%d %%: %u x %u, both colours there (%zu)", zoom, best.width, best.height, most);
    }

    section("A live window: speed, and what happens on slow graphics");
    HWND frame = ::CreateWindowExW(0, L"STATIC", L"host", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 1288, 725, nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
    for (const bool plain : {false, true}) {
        Host h;
        h.v.set(ParamId::Threshold, -10);
        h.start();
        PanelWindow w;
        if (!check(w.openChild(frame, h, fonts, 1288, 725, &err), "open %s", err.c_str())) break;
        w.drawPlain(plain);
        const auto t0 = Clock::now();
        std::size_t pos = 0;
        std::uint64_t f0 = 0;
        double from = 0;
        while (since(t0) < 12) {
            while (static_cast<double>(pos) < since(t0) * 48000) { h.play(&x[pos % (x.size() - 512)], 512); pos += 512; }
            pump();
            ::Sleep(1);
            if (from == 0 && since(t0) > 7) { from = since(t0); f0 = w.drawing().frames; }
        }
        const auto d = w.drawing();
        const double fps = static_cast<double>(d.frames - f0) / (since(t0) - from);
        check(d.frames > 10 && (plain || d.quality == Scene::Light), "%s: %.0f pictures a second, %.1f ms each, detail %s (no graphics card here, the processor draws)", plain ? "plain lines" : "3D", fps, d.ms, d.quality == Scene::Full ? "full" : d.quality == Scene::Medium ? "medium" : "light");
        if (!plain) hc::ui::writePng(out / "live_slow_graphics.png", w.snapshot());
        // hidden: nothing is drawn
        ::ShowWindow(frame, SW_HIDE);
        pump();
        const auto was = w.drawing().frames;
        const auto t1 = Clock::now();
        while (since(t1) < 1) { pump(); ::Sleep(5); }
        check(w.drawing().frames == was, "hidden for a second: %llu pictures drawn", static_cast<unsigned long long>(w.drawing().frames - was));
        ::ShowWindow(frame, SW_SHOW);
    }
    ::DestroyWindow(frame);
    return summary("SCREEN");
}

} // namespace

int main(int argc, char** argv) {
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc == 4 && std::string(argv[1]) == "twins") return runTwins(argv[2], argv[3]);
    if (argc == 5 && std::string(argv[1]) == "screen") return runScreen(argv[2], argv[3], argv[4]);
    return 2;
}
