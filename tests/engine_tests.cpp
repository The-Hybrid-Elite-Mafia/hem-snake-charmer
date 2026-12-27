// Every control's test from the build sheet, and the list of tests that prove it works.
// Test signals are made here; no recordings are used.
#include "Displays.hpp"
#include "Engine.hpp"
#include "Harness.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <vector>

using namespace hsc;
using namespace test;
using P = ParamId;

namespace {

constexpr double kFs = 48000.0;
using Buf = std::vector<float>;
struct Audio {
    std::vector<Buf> ch;
    explicit Audio(int channels = 2, std::size_t n = 0) : ch(static_cast<std::size_t>(channels), Buf(n)) {}
    [[nodiscard]] std::size_t size() const { return ch[0].size(); }
};
struct Rng {
    std::uint32_t s = 0x1234567u;
    double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<double>(s) / 2147483648.0 - 1.0; }
};
double dB(double g) { return 20.0 * std::log10(std::max(g, 1e-15)); }
double dbToGainTest(double db) { return std::pow(10.0, db / 20.0); }

Audio sine(double hz, double amp, double secs, double fs = kFs, int channels = 2) {
    Audio a(channels, static_cast<std::size_t>(secs * fs));
    for (auto& c : a.ch)
        for (std::size_t i = 0; i < c.size(); ++i)
            c[i] = static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / fs));
    return a;
}
// A stand-in for a sung line: a buzzy 180 Hz vowel with formant-ish roll-off, and bright noise bursts for the esses.
Audio voice(double secs, double fs = kFs, int channels = 2, double amp = 0.35) {
    Audio a(channels, static_cast<std::size_t>(secs * fs));
    Rng r;
    double hp = 0, last = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const double t = static_cast<double>(i) / fs, beat = std::fmod(t, 0.5);
        double v = 0;
        for (int h = 1; h <= 24; ++h) if (180.0 * h < fs * 0.45) v += std::sin(2 * std::numbers::pi * 180.0 * h * t) / std::pow(h, 1.4);
        const double ess = beat > 0.34 && beat < 0.45 ? 1.0 : 0.0;
        const double n = r.next();
        hp = 0.35 * (hp + n - last);
        last = n;
        const double s = amp * ((1.0 - ess) * 0.6 * v + ess * 2.2 * hp);
        for (std::size_t c = 0; c < a.ch.size(); ++c) a.ch[c][i] = static_cast<float>(c == 0 ? s : 0.8 * s);
    }
    return a;
}
Audio noise(double amp, double secs, double fs = kFs) {
    Audio a(2, static_cast<std::size_t>(secs * fs));
    Rng r;
    for (auto& c : a.ch) for (float& v : c) v = static_cast<float>(amp * r.next());
    return a;
}

using At = std::function<void(Engine&, std::size_t)>;   // called at the start of each block
Audio run(Engine& e, const Audio& in, int block = 256, const At& at = {}) {
    Audio out(static_cast<int>(in.ch.size()), in.size());
    for (std::size_t p = 0; p < in.size();) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), in.size() - p));
        if (at) at(e, p);
        const float* i[2] = {in.ch[0].data() + p, in.ch.back().data() + p};
        float*       o[2] = {out.ch[0].data() + p, out.ch.back().data() + p};
        e.process(i, o, n);
        p += static_cast<std::size_t>(n);
    }
    return out;
}
struct Set { P id; double v; };
Engine make(std::initializer_list<Set> sets = {}, double fs = kFs, int channels = 2) {
    Engine e;
    for (const Set& s : sets) e.setParam(s.id, s.v);
    e.prepare(fs, channels);
    return e;
}
Audio render(const Audio& in, std::initializer_list<Set> sets, double fs = kFs) {
    Engine e = make(sets, fs, static_cast<int>(in.ch.size()));
    return run(e, in);
}
double rms(const Buf& b, std::size_t from = 0) {
    double s = 0;
    for (std::size_t i = from; i < b.size(); ++i) s += static_cast<double>(b[i]) * b[i];
    return std::sqrt(s / static_cast<double>(b.size() - from));
}
double peak(const Buf& b, std::size_t from = 0) {
    double p = 0;
    for (std::size_t i = from; i < b.size(); ++i) p = std::max(p, std::fabs(static_cast<double>(b[i])));
    return p;
}
std::size_t different(const Audio& a, const Audio& b, std::size_t from = 0) {
    std::size_t n = 0;
    for (std::size_t c = 0; c < a.ch.size(); ++c)
        for (std::size_t i = from; i < a.size(); ++i) n += std::memcmp(&a.ch[c][i], &b.ch[c][i], sizeof(float)) != 0;
    return n;
}
double worst(const Audio& a, const Audio& b, std::size_t from = 0) {
    double w = 0;
    for (std::size_t c = 0; c < a.ch.size(); ++c)
        for (std::size_t i = from; i < a.size(); ++i) w = std::max(w, std::fabs(static_cast<double>(a.ch[c][i]) - b.ch[c][i]));
    return w;
}
double step(const Buf& b, std::size_t from = 1) {   // largest jump between neighbouring samples
    double w = 0;
    for (std::size_t i = std::max<std::size_t>(1, from); i < b.size(); ++i) w = std::max(w, std::fabs(static_cast<double>(b[i]) - b[i - 1]));
    return w;
}
double sineStep(double hz, double amp, double fs = kFs) { return 2.0 * amp * std::sin(std::numbers::pi * hz / fs); }
std::size_t at(double secs, double fs = kFs) { return static_cast<std::size_t>(secs * fs); }

// Meters fed the way the screen feeds them: one look every `every` samples.
MeterBoard watch(Engine& e, Telemetry& t, const Audio& in, std::size_t every = 800, Audio* out = nullptr) {
    e.setTelemetry(&t);
    MeterBoard m;
    Audio o = run(e, in, static_cast<int>(every), [&](Engine&, std::size_t p) { if (p) m.update(static_cast<double>(every) / kFs, &t); });
    m.update(static_cast<double>(every) / kFs, &t);
    if (out) *out = std::move(o);
    return m;
}

// ---- one section per control ---------------------------------------------------------------------

void c1() {
    section("C1 Cutoff");
    for (double fc : {800.0, 2500.0, 8000.0}) {
        double got[4]{};
        const double at4[4] = {fc / 8, fc / 4, fc, std::min(20000.0, fc * 8)};
        for (int k = 0; k < 4; ++k) {
            Engine e = make({{P::Cutoff, fc}});
            const Audio in = sine(at4[k], 0.5, 1.0);
            Buf tap(in.size());
            e.setListeningTap(tap.data());
            run(e, in);
            got[k] = dB(rms(tap, at(0.5)) / rms(in.ch[0], at(0.5)));
        }
        // what the filter's own formula predicts: (s^2/(s^2+s/Q+1))^stages with the frequency warp of the design
        auto predict = [&](double f) {
            const double w = std::tan(std::numbers::pi * f / kFs) / std::tan(std::numbers::pi * fc / kFs);
            const double re = 1 - w * w, im = w / tuning::kFilterQ;
            return tuning::kFilterStages * dB(w * w / std::sqrt(re * re + im * im));
        };
        check(std::fabs(got[2] - predict(fc)) < 0.02, "at %.0f Hz the listening copy is %.2f dB (chosen Q and %d stages predict %.2f)", fc, got[2], tuning::kFilterStages, predict(fc));
        check(std::fabs(got[3]) < 0.25 && std::fabs(got[3] - predict(at4[3])) < 0.02, "far above (%.0f Hz): %.3f dB", at4[3], got[3]);
        check(std::fabs(got[0] - predict(at4[0])) < 0.3 && got[1] - got[0] > 22.0, "%.0f Hz: %.1f dB, %.0f Hz: %.1f dB, slope %.1f dB per octave", at4[0], got[0], at4[1], got[1], got[1] - got[0]);
    }
    {
        Engine e = make({{P::Threshold, -10}, {P::Cutoff, 800}});
        const Audio in = sine(2500, 0.5, 3.0);
        double below = 0;
        run(e, in, 64, [&](Engine& en, std::size_t p) {
            if (p >= at(1.0) && below == 0) below = en.reductionDb();
            if (p >= at(1.0)) en.setParam(P::Cutoff, 800.0 * std::pow(10.0, std::min(1.0, (static_cast<double>(p) / kFs - 1.0))));
        });
        check(below > 9.0 && e.reductionDb() == 0.0, "2.5 kHz tone, Cutoff 800 Hz -> 8 kHz: reduction %.2f dB -> %.2f dB", below, e.reductionDb());
    }
    {
        Engine e = make({{P::Threshold, -10}});
        const Audio in = sine(1000, 0.5, 2.0);
        const Audio out = run(e, in, 32, [](Engine& en, std::size_t p) { en.setParam(P::Cutoff, (p / 480) % 2 ? 8000.0 : 800.0); });
        const double lim = sineStep(1000, 0.5) * 1.05;
        check(step(out.ch[0]) <= lim, "Cutoff thrown end to end every 10 ms: biggest jump %.5f, limit %.5f", step(out.ch[0]), lim);
    }
}

void c2c4() {
    section("C2 Cutoff readout, C4 Threshold readout");
    const char* wantC[3] = {"800 Hz", "2.50 kHz", "8.00 kHz"};
    const double setC[3] = {800, 2500, 8000};
    const char* wantT[3] = {"-20.0 dB", "-10.0 dB", "0.0 dB"};
    const double setT[3] = {-20, -10, 0};
    for (int i = 0; i < 3; ++i) {
        ParamValues v;
        // by drag: the panel and the host work in 0..1
        v.set(P::Cutoff, toPlain(info(P::Cutoff), toNormalized(info(P::Cutoff), setC[i])));
        v.set(P::Threshold, toPlain(info(P::Threshold), toNormalized(info(P::Threshold), setT[i])));
        for (int saved = 0; saved < 2; ++saved) {
            if (saved) v = *loadState(saveState(v));
            Engine e;
            e.prepare(kFs, 2);
            e.setParams(v);
            run(e, sine(500, 0.1, 0.5));
            const std::string c = formatValue(info(P::Cutoff), v.get(P::Cutoff)), t = formatValue(info(P::Threshold), v.get(P::Threshold));
            check(c == wantC[i] && std::fabs(e.cutoffInUse() - setC[i]) < 0.002, "%s: readout \"%s\", filter settles on %.3f Hz", saved ? "from a saved song" : "by drag", c.c_str(), e.cutoffInUse());
            check(t == wantT[i] && e.thresholdInUse() == setT[i], "%s: readout \"%s\", detector settles on %.4f dB", saved ? "from a saved song" : "by drag", t.c_str(), e.thresholdInUse());
        }
    }
}

void c3() {
    section("C3 Threshold");
    for (const auto& [name, in] : {std::pair<const char*, Audio>{"voice with esses", voice(3)}, {"9 kHz tone", sine(9000, 0.99, 1)}, {"full noise", noise(0.99, 1)}}) {
        Engine e = make();
        Telemetry t;
        Audio out;
        const MeterBoard m = watch(e, t, in, 800, &out);
        check(different(in, out) == 0 && m.reductionDb == 0.0, "0 dB, %s: %zu of %zu samples changed, meter %.2f dB", name, different(in, out), in.size() * 2, m.reductionDb);
    }
    for (double thr : {-5.0, -10.0, -20.0}) {
        double got[2], bal = 0;
        for (int k = 0; k < 2; ++k) {
            Engine e = make({{P::Threshold, thr}});
            run(e, sine(10000, k ? 0.02 : 0.7, 1));
            got[k] = e.reductionDb();
            bal = e.balanceDb(0);
        }
        const double want = std::min(tuning::kMaxReduction, tuning::kSlope * (bal - thr));
        check(std::fabs(got[0] - want) < 0.05 && std::fabs(got[0] - got[1]) < 0.01, "%.0f dB, 10 kHz tone: turned down %.3f dB (formula %.3f), 31 dB quieter tone: %.3f dB", thr, got[0], want, got[1]);
    }
    {
        Engine e = make({{P::Threshold, -20}});
        Audio in(2, at(1));
        run(e, in);
        check(e.reductionDb() == 0.0, "silence at -20 dB: reduction %.2f dB", e.reductionDb());
    }
    {
        Engine e = make({{P::Threshold, -20}});
        const Audio in = noise(0.5, 1.0);
        double before = 0, landed = -1, atLanding = -1;
        run(e, in, 1, [&](Engine& en, std::size_t p) {
            if (p == at(0.5)) { before = en.reductionDb(); en.setParam(P::Threshold, 0); }
            if (p > at(0.5) && landed < 0 && en.thresholdInUse() == 0.0) { landed = (static_cast<double>(p) - 0.5 * kFs) / kFs * 1000; atLanding = en.reductionDb(); }
        });
        check(before > 5 && atLanding == 0.0, "jump to 0 dB in an ess: %.1f dB -> exactly %.1f dB when the knob lands (%.0f ms), no tail", before, atLanding, landed);
    }
}

void c5() {
    section("C5 Listen");
    const Audio in = voice(3);
    const Audio dry = render(in, {});
    const Audio off = render(in, {{P::Threshold, -12}}), on = render(in, {{P::Threshold, -12}, {P::Listen, 1}});
    Audio sum = off;
    for (std::size_t c = 0; c < 2; ++c) for (std::size_t i = 0; i < in.size(); ++i) sum.ch[c][i] += on.ch[c][i];
    check(worst(sum, dry) < 2e-7 && peak(on.ch[0]) > 0.05, "Listen off + Listen on = untouched, worst error %.1e (removed part peaks at %.2f)", worst(sum, dry), peak(on.ch[0]));
    check(peak(render(in, {{P::Listen, 1}}).ch[0]) == 0.0, "Threshold 0 dB, Listen on: exact silence");
    check(peak(render(in, {{P::Listen, 1}, {P::Threshold, -12}, {P::Mix, 0}}).ch[0]) == 0.0, "Mix 0 %%, Listen on: exact silence");
    Engine e = make({{P::Threshold, -10}});
    const Audio out = run(e, sine(3000, 0.5, 2), 32, [](Engine& en, std::size_t p) { en.setParam(P::Listen, (p / 9600) % 2 ? 1 : 0); });
    check(step(out.ch[0], at(0.1)) <= sineStep(3000, 0.5) * 1.02, "clicked every 0.2 s on a sine: biggest jump %.4f, a clean sine has %.4f", step(out.ch[0], at(0.1)), sineStep(3000, 0.5));
}

void c6() {
    section("C6 Spectrum analyzer");
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0})
        for (double hz : {100.0, 1000.0, 6300.0, 15000.0}) {
            Engine e = make({}, fs);
            auto t = std::make_unique<Telemetry>();
            e.setTelemetry(t.get());
            SpectrumView v;
            run(e, sine(hz, 0.5, 0.6, fs), 512, [&](Engine&, std::size_t) { v.update(512 / fs, t.get()); });
            int best = 0;
            for (int k = 1; k <= v.size() / 2; ++k) if (v.incomingDb(k) > v.incomingDb(best)) best = k;
            double gap = 0;
            for (int k = 0; k <= v.size() / 2; ++k) if (v.incomingDb(k) > -90) gap = std::max(gap, std::fabs(v.incomingDb(k) - v.processedDb(k)));
            check(std::fabs(best * v.binHz() - hz) <= v.binHz() && gap < 0.01, "%.0f kHz rate, %.0f Hz tone: peak drawn at %.1f Hz (one step is %.1f Hz), %.2f dB; the two traces differ by %.4f dB", fs / 1000, hz, best * v.binHz(), v.binHz(), v.incomingDb(best), gap);
        }
    {
        Engine e = make({{P::Output, -12}});
        auto t = std::make_unique<Telemetry>();
        e.setTelemetry(t.get());
        SpectrumView v;
        run(e, sine(1500, 0.5, 1), 512, [&](Engine&, std::size_t) { v.update(512 / kFs, t.get()); });
        const double a = v.incomingDb(1400.0, 1600.0), b = v.processedDb(1400.0, 1600.0);
        check(std::fabs(b - a + 12.0) < 0.01, "Output -12 dB: incoming %.2f dB, processed %.2f dB (%.3f)", a, b, b - a);
    }
    {
        const Audio in = voice(4);
        const Audio want = render(in, {{P::Threshold, -10}});
        Engine e = make({{P::Threshold, -10}});
        auto t = std::make_unique<Telemetry>();
        e.setTelemetry(t.get());
        double slow = 0;
        Audio out(2, in.size());
        for (std::size_t p = 0; p + 256 <= in.size(); p += 256) {   // nobody reads the screen data
            const float* i[2] = {&in.ch[0][p], &in.ch[1][p]};
            float* o[2] = {&out.ch[0][p], &out.ch[1][p]};
            const auto a = std::chrono::steady_clock::now();
            e.process(i, o, 256);
            slow = std::max(slow, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
        }
        for (auto& c : out.ch) for (std::size_t i = in.size() / 256 * 256; i < in.size(); ++i) c[i] = want.ch[static_cast<std::size_t>(&c - out.ch.data())][i];
        check(different(out, want) == 0 && slow < 256 / kFs * 1000, "screen frozen for 4 s: %zu samples differ, slowest block %.3f ms of the %.2f ms allowed", different(out, want), slow, 256 / kFs * 1000);
        SpectrumView v;
        v.update(0.1, t.get());
        check(v.incomingDb(100.0, 400.0) > -40, "and it draws again right away (%.1f dB)", v.incomingDb(100.0, 400.0));
    }
}

void c7c8() {
    section("C7 Gain reduction meter, C8 Gain reduction readout");
    for (double mix : {100.0, 50.0, 25.0}) {
        Engine e = make({{P::Threshold, -10}, {P::Mix, mix}});
        Telemetry t;
        const Audio in = sine(9000, 0.5, 2);
        Audio out;
        const MeterBoard m = watch(e, t, in, 800, &out);
        const double real = dB(rms(in.ch[0], at(1))) - dB(rms(out.ch[0], at(1)));
        check(std::fabs(m.reductionDb - real) < 0.03 && real > 1, "Mix %.0f %%: meter %.3f dB, number \"%s\", measured drop %.3f dB", mix, m.reductionDb, meterText(m.reductionDb).c_str(), real);
    }
    struct Zero { const char* name; std::initializer_list<Set> s; };
    for (const Zero& z : {Zero{"Threshold 0 dB", {}}, Zero{"Mix 0 %", {{P::Threshold, -20}, {P::Mix, 0}}}, Zero{"Bypass on", {{P::Threshold, -20}, {P::Bypass, 1}}}}) {
        Engine e = make(z.s);
        Telemetry t;
        const MeterBoard m = watch(e, t, sine(9000, 0.5, 1));
        check(m.reductionDb == 0.0 && meterText(m.reductionDb) == "0.0", "%s: %.2f dB", z.name, m.reductionDb);
    }
    {
        Engine e = make({{P::Threshold, -20}});
        Telemetry t;
        const MeterBoard m = watch(e, t, Audio(2, at(1)));
        check(m.reductionDb == 0.0, "silence: %.2f dB", m.reductionDb);
    }
    {
        Engine e = make({{P::Threshold, -20}});
        Telemetry t;
        e.setTelemetry(&t);
        Audio in = sine(150, 0.3, 1);
        Rng r;
        for (auto& c : in.ch) for (std::size_t i = at(0.501); i < at(0.507); ++i) c[i] = static_cast<float>(0.5 * r.next());
        double top = 0;
        MeterBoard m;
        std::size_t looks = 0;
        run(e, in, 64, [&](Engine&, std::size_t p) { if (p / 4800 > looks) { looks = p / 4800; m.update(0.1, &t); top = std::max(top, m.reductionDb); } });
        check(top > 3, "a 6 ms ess, screen looking only 10 times a second: meter still shows %.1f dB", top);
    }
}

void gainKnob(P id, const char* name) {
    section(name);
    const Audio in = sine(1000, 0.25, 1);
    const double base = dB(rms(in.ch[0], at(0.5)));
    for (double v : {-60.0, -25.0, -6.0, 0.0, 3.3, 10.0}) {
        const double got = dB(rms(render(in, {{id, v}}).ch[0], at(0.5))) - base;
        check(std::fabs(got - v) < 0.001, "%+.1f dB -> level changes by %+.4f dB", v, got);
    }
    const Audio v = voice(2);
    check(different(v, render(v, {{id, 0}})) == 0, "0 dB: output equals input sample for sample");
    Engine e = make();
    const Audio out = run(e, sine(1000, 0.25, 2), 32, [&](Engine& en, std::size_t p) { en.setParam(id, (p / 9600) % 2 ? 10 : -60); });
    const double lim = sineStep(1000, 0.25 * dbToGainTest(10)) * 1.10;
    check(step(out.ch[0]) <= lim, "thrown from -60 to +10 dB on a sine: biggest jump %.4f, the loud sine alone has %.4f", step(out.ch[0]), lim / 1.10);
}

void c18() {
    gainKnob(P::Input, "C18 Input");
    double r[3];
    int k = 0;
    for (double v : {-20.0, 0.0, 10.0}) {
        Engine e = make({{P::Threshold, -10}, {P::Input, v}});
        run(e, sine(8000, 0.2, 1));
        r[k++] = e.reductionDb();
    }
    check(std::fabs(r[0] - r[1]) < 0.001 && std::fabs(r[2] - r[1]) < 0.001, "Threshold -10 dB, Input -20 / 0 / +10: reduction %.4f / %.4f / %.4f dB", r[0], r[1], r[2]);
    struct T { P id; const char* text; double want; };
    for (const T& t : {T{P::Input, "-12.5", -12.5}, T{P::Input, " +4 dB", 4}, T{P::Input, "99", 10}, T{P::Input, "-6,5", -6.5}, T{P::Cutoff, "3.2k", 3200}, T{P::Cutoff, "950 Hz", 950}, T{P::Pan, "30 L", -30}, T{P::Pan, "C", 0}, T{P::Mix, "55%", 55}}) {
        const auto got = parseValue(info(t.id), t.text);
        check(got && *got == t.want, "typed \"%s\" into %s -> %g", t.text, info(t.id).name, got ? *got : std::nan(""));
    }
    check(!parseValue(info(P::Input), "loud") && !parseValue(info(P::Input), ""), "nonsense typed in is ignored");
}

void c19() {
    gainKnob(P::Output, "C19 Output");
    double in[2], gr[2];
    for (int k = 0; k < 2; ++k) {
        Engine e = make({{P::Threshold, -10}, {P::Output, k ? -20.0 : 0.0}});
        Telemetry t;
        const MeterBoard m = watch(e, t, sine(9000, 0.5, 2));
        in[k] = m.inRms();
        gr[k] = m.reductionDb;
    }
    check(in[0] == in[1] && gr[0] == gr[1], "Output 0 -> -20 dB: input meter stays %.2f dB, reduction stays %.2f dB", in[1], gr[1]);
}

void meters() {
    section("C20-C25 Input and output meters and their numbers");
    for (double amp : {1.0, 0.5, 0.1, 0.01}) {
        Engine e = make();
        Telemetry t;
        const Audio in = sine(1000, amp * 0.99999, 3);
        const MeterBoard m = watch(e, t, in);
        const double p = dB(peak(in.ch[0]));
        check(std::fabs(m.inPeak() - p) < 0.01 && std::fabs(m.outPeak() - p) < 0.01, "%.1f dB tone: peak in %s, out %s", p, meterText(m.inPeak()).c_str(), meterText(m.outPeak()).c_str());
        check(std::fabs(m.inRms() - (p - 3.0103)) < 0.02 && std::fabs(m.outRms() - (p - 3.0103)) < 0.02, "RMS in %.3f, out %.3f (3.01 dB lower is %.3f)", m.inRms(), m.outRms(), p - 3.0103);
    }
    auto read = [](std::initializer_list<Set> s) { Engine e = make(s); Telemetry t; return watch(e, t, sine(1000, 0.1, 3)); };
    const MeterBoard z = read({}), i = read({{P::Input, 6}}), o = read({{P::Output, -9}}), pr = read({{P::Pan, 100}});
    check(std::fabs(i.inPeak() - z.inPeak() - 6) < 0.01 && std::fabs(i.inRms() - z.inRms() - 6) < 0.01, "Input +6 dB moves input peak %+.2f, RMS %+.2f", i.inPeak() - z.inPeak(), i.inRms() - z.inRms());
    check(o.inPeak() == z.inPeak() && std::fabs(o.outPeak() - z.outPeak() + 9) < 0.01 && std::fabs(o.outRms() - z.outRms() + 9) < 0.01, "Output -9 dB moves output peak %+.2f, RMS %+.2f, input meter by %.2f", o.outPeak() - z.outPeak(), o.outRms() - z.outRms(), o.inPeak() - z.inPeak());
    check(pr.out[0].rmsDb == tuning::kMeterBottomDb && std::fabs(pr.out[1].rmsDb - z.out[1].rmsDb) < 1e-9, "Pan hard right: left %s, right stays %.2f", meterText(pr.out[0].rmsDb).c_str(), pr.out[1].rmsDb);
    {
        const Audio in = sine(1000, 0.1, 3);
        const MeterBoard b = read({{P::Bypass, 1}, {P::Input, -30}, {P::Output, -30}});
        check(std::fabs(b.outPeak() - dB(peak(in.ch[0]))) < 0.01, "Bypass on with both gains at -30: output meter follows the untouched input, %.2f dB", b.outPeak());
    }
    {
        Engine e = make({{P::Threshold, -8}});
        Telemetry t;
        const Audio in = voice(4);
        Audio out;
        const MeterBoard m = watch(e, t, in, 800, &out);
        double ms = 0;   // the same averaging, worked out offline from the rendered output
        const double k = 1 - std::exp(-1.0 / (tuning::kRmsAverageMs * 0.001 * kFs));
        for (float s : out.ch[0]) ms += k * (static_cast<double>(s) * s - ms);
        check(std::fabs(m.out[0].rmsDb - 10 * std::log10(ms)) < 0.15, "voice: output RMS number %.2f dB, worked out offline %.2f dB", m.out[0].rmsDb, 10 * std::log10(ms));
    }
    {   // hold, clip, silence, timing
        LevelMeter m;
        m.update(0.02, 1.2, 1.2 * 1.2, 960, kFs);
        const double held = m.holdDb;
        double holdFor = 0, clipFor = 0;
        for (int n = 0; n < 500; ++n) {
            m.update(0.01, 0, 0, 480, kFs);
            if (m.holdDb == held) holdFor += 0.01;
            if (m.clip) clipFor += 0.01;
        }
        check(std::fabs(held - 1.5836) < 0.001 && std::fabs(holdFor - tuning::kPeakHoldS) < 0.021, "one burst at +1.58 dB: hold line shows %.2f for %.2f s", held, holdFor);
        check(std::fabs(clipFor - tuning::kClipHoldS) < 0.021 && !m.clip, "clip light stays on %.2f s, then off", clipFor);
        check(m.peakDb == tuning::kMeterBottomDb && m.rmsDb == tuning::kMeterBottomDb && meterText(m.rmsDb) == "<-72", "silence: bars at the bottom, numbers \"%s\"", meterText(m.rmsDb).c_str());
        LevelMeter q;
        q.update(0.02, 0.9999, 1, 960, kFs);
        check(!q.clip, "just under 0 dB: no clip light");
    }
}

void c26() {
    section("C26 Bypass");
    const Audio in = voice(3);
    const Audio out = render(in, {{P::Input, 7}, {P::Output, -13}, {P::Width, 60}, {P::Pan, 20}, {P::Threshold, -15}, {P::Bypass, 1}});
    check(different(in, out) == 0, "every other knob moved, Bypass on: %zu samples differ from the input", different(in, out));
    Engine e = make({{P::Input, 7}, {P::Threshold, -15}});
    const Audio sw = run(e, in, 256, [](Engine& en, std::size_t p) { if (p >= at(1)) en.setParam(P::Bypass, 1); });
    check(different(in, sw, at(1.0) + 256 + at(0.011)) == 0, "switched on in the middle: exact right after the %.0f ms fade", tuning::kSwitchFadeMs);
    Engine s = make({{P::Input, 6}, {P::Threshold, -10}});
    const Audio clicky = run(s, sine(500, 0.4, 2), 32, [](Engine& en, std::size_t p) { en.setParam(P::Bypass, (p / 9600) % 2 ? 1 : 0); });
    const double lim = sineStep(500, 0.4 * dbToGainTest(6)) * 1.05;
    check(step(clicky.ch[0]) <= lim, "clicked every 0.2 s on a sine: biggest jump %.4f, limit %.4f", step(clicky.ch[0]), lim);
}

void c27() {
    section("C27 Match");
    const Audio in = noise(0.3, 6);
    for (double o : {-18.0, -6.0, 6.0}) {
        const Audio wet = render(in, {{P::Output, o}, {P::Threshold, -8}});
        const Audio m = render(in, {{P::Output, o}, {P::Threshold, -8}, {P::Bypass, 1}, {P::Match, 1}});
        const double a = dB(rms(wet.ch[0], at(3))), b = dB(rms(m.ch[0], at(3)));
        check(std::fabs(a - b) < 0.1, "Output %+.0f dB: processed %.2f dB, bypassed with Match %.2f dB", o, a, b);
    }
    {
        Engine e = make({{P::Output, -18}, {P::Bypass, 1}, {P::Match, 1}});
        const Audio out = run(e, in, 256, [](Engine& en, std::size_t p) { if (p >= at(3)) en.setParam(P::Match, 0); });
        check(different(in, out, at(4.5)) == 0, "Match off again: output equals input exactly");
        const Audio a = render(in, {{P::Threshold, -8}}), b = render(in, {{P::Threshold, -8}, {P::Match, 1}});
        check(different(a, b) == 0, "Bypass off: Match changes nothing");
    }
    {
        Audio gap = in;
        for (auto& c : gap.ch) for (std::size_t i = at(3); i < at(5); ++i) c[i] = 0;
        Engine e = make({{P::Output, -12}, {P::Threshold, 0}, {P::Bypass, 1}, {P::Match, 1}});
        double before = 0, lo = 9, hi = 0;
        run(e, gap, 64, [&](Engine& en, std::size_t p) {
            if (p < at(3)) before = en.matchGain();
            else { lo = std::min(lo, en.matchGain()); hi = std::max(hi, en.matchGain()); }
        });
        check(dB(hi / before) < 0.1 && dB(lo / before) > -0.1, "2 s of silence then sound: correction %.2f dB stays between %.2f and %.2f dB", dB(before), dB(lo), dB(hi));
    }
}

void c28() {
    section("C28 Pan");
    const Audio in = sine(1000, 0.25, 1);
    const Audio v = voice(2);
    check(different(v, render(v, {{P::Pan, 0}})) == 0, "center: both channels unchanged sample for sample");
    for (double p : {-100.0, -50.0, -25.0, 25.0, 50.0, 100.0}) {
        const Audio o = render(in, {{P::Pan, p}});
        const std::size_t near = p < 0 ? 0 : 1, far = 1 - near;
        bool same = std::equal(o.ch[near].begin(), o.ch[near].end(), in.ch[near].begin());
        const double g = rms(o.ch[far], at(0.5)) / rms(in.ch[far], at(0.5)), want = 1 - std::fabs(p) / 100;
        check(same && std::fabs(g - want) < 1e-6, "%s: near side untouched, far side at %.4f (straight line says %.2f)", formatValue(info(P::Pan), p).c_str(), g, want);
    }
    Engine e = make();
    const Audio out = run(e, in, 32, [](Engine& en, std::size_t p) { en.setParam(P::Pan, (p / 4800) % 2 ? 100 : -100); });
    check(std::max(step(out.ch[0]), step(out.ch[1])) <= sineStep(1000, 0.25) * 1.05, "thrown side to side: biggest jump %.4f, clean sine %.4f", std::max(step(out.ch[0]), step(out.ch[1])), sineStep(1000, 0.25));
    const Audio mono = voice(1, kFs, 1);
    check(different(mono, render(mono, {{P::Pan, 100}})) == 0, "mono: the sound does not change");
}

void c29() {
    section("C29 Width");
    const Audio v = voice(2), n = noise(0.9, 1);
    check(different(v, render(v, {{P::Width, 0}})) == 0 && different(n, render(n, {{P::Width, 0}})) == 0, "0: output equals input sample for sample");
    Audio same = v;
    same.ch[1] = same.ch[0];
    for (double w : {-100.0, 37.0, 100.0}) check(different(same, render(same, {{P::Width, w}})) == 0, "%+.0f, left = right: nothing changes", w);
    Audio sides = sine(700, 0.2, 1);
    for (float& s : sides.ch[1]) s = -s;
    for (double w : {-100.0, -50.0, 50.0, 100.0}) {
        const double k = 1 + w / 100, got = rms(render(sides, {{P::Width, w}}).ch[0], at(0.5)) / rms(sides.ch[0], at(0.5));
        if (k == 0) check(got == 0.0, "%+.0f, sides only: silent", w);
        else check(std::fabs(dB(got) - dB(k)) < 0.001, "%+.0f, sides only: level %+.3f dB (%.2f times)", w, dB(got), k);
    }
    Engine e = make();
    const Audio out = run(e, sides, 32, [](Engine& en, std::size_t p) { en.setParam(P::Width, (p / 4800) % 2 ? 100 : -100); });
    check(step(out.ch[0]) <= sineStep(700, 0.4) * 1.1, "thrown end to end: biggest jump %.4f, limit %.4f", step(out.ch[0]), sineStep(700, 0.4) * 1.1);
    const Audio mono = voice(1, kFs, 1);
    check(different(mono, render(mono, {{P::Width, 100}})) == 0, "mono: the sound does not change");
}

void c30() {
    section("C30 Mix");
    const Audio in = voice(3);
    const Audio m0 = render(in, {{P::Threshold, -12}, {P::Mix, 0}}), m50 = render(in, {{P::Threshold, -12}, {P::Mix, 50}}), m100 = render(in, {{P::Threshold, -12}});
    check(different(in, m0) == 0, "0 %%: the signal sample for sample");
    check(worst(in, m100) > 0.05, "100 %%: fully reduced (largest change %.3f)", worst(in, m100));
    double err = 0;
    for (std::size_t i = 0; i < in.size(); ++i) err = std::max(err, std::fabs((static_cast<double>(in.ch[0][i]) - m50.ch[0][i]) - 0.5 * (static_cast<double>(in.ch[0][i]) - m100.ch[0][i])));
    check(err < 1e-7, "50 %%: exactly half the change, worst error %.1e", err);
    Engine e = make({{P::Threshold, -12}});
    const Audio out = run(e, sine(9000, 0.4, 1), 32, [](Engine& en, std::size_t p) { en.setParam(P::Mix, (p / 4800) % 2 ? 0 : 100); });
    check(step(out.ch[0]) <= sineStep(9000, 0.4) * 1.05, "thrown 0 to 100 %% on a 9 kHz sine: biggest jump %.4f, clean sine %.4f", step(out.ch[0]), sineStep(9000, 0.4));
}

// ---- the list ------------------------------------------------------------------------------------

void freshCopy() {
    section("A fresh copy works");
    const ParamValues v;
    check(v.get(P::Bypass) == 0 && v.get(P::Listen) == 0 && v.get(P::Match) == 0 && v.get(P::Mix) == 100 && v.get(P::Cutoff) == 2500 && v.get(P::Threshold) == 0 && v.get(P::Input) == 0 && v.get(P::Output) == 0 && v.get(P::Pan) == 0 && v.get(P::Width) == 0,
          "starts: bypass off, Listen off, Match off, Mix 100 %%, Cutoff 2.5 kHz, Threshold 0 dB, gains 0 dB, Pan C, Width 0");
    const Audio in = voice(3);
    Engine e = make();
    e.setParam(P::Threshold, -12);
    const Audio out = run(e, in);
    double ess = 0, vowel = 0, essIn = 0, vowelIn = 0;
    for (std::size_t i = at(1); i < in.size(); ++i) {
        const double b = std::fmod(static_cast<double>(i) / kFs, 0.5), x = in.ch[0][i], y = out.ch[0][i];
        if (b > 0.37 && b < 0.44) { ess += y * y; essIn += x * x; }
        if (b > 0.10 && b < 0.32) { vowel += y * y; vowelIn += x * x; }
    }
    check(10 * std::log10(essIn / ess) > 4 && 10 * std::log10(vowelIn / vowel) < 0.5, "only Threshold moved to -12 dB: esses drop %.1f dB, vowels %.2f dB", 10 * std::log10(essIn / ess), 10 * std::log10(vowelIn / vowel));
}

void levelsMatch() {
    section("Levels match at 44.1, 48, 96 and 192 kHz; Bypass is exact");
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0}) {
        const Audio in = voice(1, fs);
        const Audio a = render(in, {}, fs), b = render(in, {{P::Bypass, 1}, {P::Input, 5}, {P::Threshold, -20}}, fs);
        check(std::fabs(dB(rms(a.ch[0]) / rms(in.ch[0]))) < 0.1 && different(in, b) == 0, "%.1f kHz: level difference %.6f dB, bypass differs in %zu samples", fs / 1000, dB(rms(a.ch[0]) / rms(in.ch[0])), different(in, b));
    }
}

void noClicks() {
    section("No clicks: every control thrown end to end while a tone plays");
    for (const ParamInfo& p : kParams) {
        double worstStep = 0, lim = 0;
        for (double hz : {220.0, 3000.0}) {
            Engine e = make({{P::Threshold, p.id == P::Threshold ? 0.0 : -6.0}, {P::Bypass, p.id == P::Match ? 1.0 : 0.0}, {P::Output, p.id == P::Match ? -10.0 : 0.0}});
            const double top = dbToGainTest(p.id == P::Input || p.id == P::Output ? 10 : 0);
            Audio in = sine(hz, 0.25, 2);
            if (p.id == P::Width) for (float& s : in.ch[1]) s = -s;
            const double t2 = p.id == P::Width ? 2 : top;
            const Audio out = run(e, in, 16, [&](Engine& en, std::size_t q) { en.setParam(p.id, (q / 4800) % 2 ? p.max : p.min); });
            const double extra = 0.25 * t2 * 1.0 / (tuning::kKnobSmoothMs * 0.001 * kFs);   // what a 10 ms glide may add per sample
            const double s = std::max(step(out.ch[0]), step(out.ch[1])) / (sineStep(hz, 0.25 * t2) + extra);
            if (s > worstStep) { worstStep = s; lim = hz; }
        }
        check(worstStep <= 1.0, "%-9s biggest jump is %.0f %% of the click limit (at %.0f Hz)", p.name, worstStep * 100, lim);
    }
}

void noMemory() {
    section("No memory grabbed on the audio thread");
    Engine e = make();
    auto t = std::make_unique<Telemetry>();
    e.setTelemetry(t.get());
    const Audio in = voice(1);
    Audio out(2, in.size());
    std::uint64_t calls = 0;
    {
        MemoryWatch w;
        for (const ParamInfo& p : kParams)
            for (double v : {p.min, 0.5 * (p.min + p.max), p.max, p.start}) {
                e.setParam(p.id, v);
                for (std::size_t q = 0; q + 480 <= in.size(); q += 480) {
                    const float* i[2] = {&in.ch[0][q], &in.ch[1][q]};
                    float* o[2] = {&out.ch[0][q], &out.ch[1][q]};
                    e.process(i, o, 480);
                }
            }
        e.reset();
        calls = MemoryWatch::calls();
    }
    check(calls == 0, "every control at 4 settings, 40 s of audio: %llu memory calls", static_cast<unsigned long long>(calls));
    { MemoryWatch w; void* volatile p = ::operator new(16); ::operator delete(p); calls = MemoryWatch::calls(); }
    check(calls == 2, "(the counter itself works: it saw %llu)", static_cast<unsigned long long>(calls));
}

void latency() {
    section("Latency");
    struct M { const char* n; std::initializer_list<Set> s; };
    for (const M& m : {M{"normal", {{P::Threshold, -10}}}, M{"Mix 50", {{P::Threshold, -10}, {P::Mix, 50}}}, M{"Bypass", {{P::Bypass, 1}}}, M{"Bypass + Match", {{P::Bypass, 1}, {P::Match, 1}}}, M{"Width and Pan", {{P::Width, 50}, {P::Pan, 30}}}}) {
        Audio in(2, 4800);
        in.ch[0][1000] = in.ch[1][1000] = 0.8f;
        const Audio o = render(in, m.s);
        std::size_t first = 0;
        while (first < o.size() && o.ch[0][first] == 0) ++first;
        check(static_cast<int>(first) - 1000 == Engine::latencySamples(), "%s: click comes out %d samples late, reported %d", m.n, static_cast<int>(first) - 1000, Engine::latencySamples());
    }
}

void monoStereo() {
    section("Mono and stereo");
    const Audio mono = voice(2, kFs, 1);
    Audio two(2);
    two.ch[0] = two.ch[1] = mono.ch[0];
    const Audio a = render(mono, {{P::Threshold, -12}, {P::Input, 3}}), b = render(two, {{P::Threshold, -12}, {P::Input, 3}});
    check(b.ch[0] == b.ch[1], "same sound left and right comes out the same on both");
    check(a.ch[0] == b.ch[0], "and is identical to the mono plugin");
    Audio one = sine(300, 0.3, 1);   // steady tone right, ess left
    Rng r;
    for (float& s : one.ch[0]) s = static_cast<float>(0.3 * r.next());
    const Audio o = render(one, {{P::Threshold, -12}});
    const double dl = dB(rms(o.ch[0], at(0.5)) / rms(one.ch[0], at(0.5))), dr = dB(rms(o.ch[1], at(0.5)) / rms(one.ch[1], at(0.5)));
    check(dl < -5 && std::fabs(dl - dr) < 0.2, "ess on the left only: left %.2f dB, right %.2f dB (linked, the picture stays put)", dl, dr);
}

void blocks() {
    section("Block sizes 1 to 2048 give the same output");
    const Audio in = voice(2);
    auto go = [&](int b, bool wide) {
        Engine e = make({{P::Threshold, -12}, {P::Input, 2}, {P::Width, 30}, {P::Pan, -20}, {P::Mix, 80}});
        if (!wide) return run(e, in, b);
        std::vector<std::vector<double>> i(2), o(2, std::vector<double>(in.size()));
        for (std::size_t c = 0; c < 2; ++c) i[c].assign(in.ch[c].begin(), in.ch[c].end());
        for (std::size_t p = 0; p < in.size(); p += static_cast<std::size_t>(b)) {
            const double* ip[2] = {&i[0][p], &i[1][p]};
            double* op[2] = {&o[0][p], &o[1][p]};
            e.process(ip, op, static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(b), in.size() - p)));
        }
        Audio a(2, in.size());
        for (std::size_t c = 0; c < 2; ++c) for (std::size_t k = 0; k < in.size(); ++k) a.ch[c][k] = static_cast<float>(o[c][k]);
        return a;
    };
    const Audio ref = go(512, false);
    for (int b : {1, 2, 16, 37, 64, 333, 1024, 2048}) check(different(ref, go(b, false)) == 0, "%d samples: identical", b);
    check(different(ref, go(37, true)) == 0, "64-bit audio, 37 samples: identical");
}

void silence() {
    section("Silence, quiet tails, broken input");
    Engine e = make({{P::Threshold, -20}, {P::Input, 10}, {P::Output, 10}, {P::Width, 100}});
    run(e, voice(1));
    const Audio z = run(e, Audio(2, at(2)));
    check(peak(z.ch[0]) == 0 && peak(z.ch[1]) == 0, "silence in, silence out (after sound, too)");
    auto cost = [&](double amp, double decay) {
        Audio a = noise(1.0, 4);
        double g = amp;
        for (std::size_t i = 0; i < a.size(); ++i, g *= decay) for (auto& c : a.ch) c[i] = static_cast<float>(c[i] * g);
        double best = 1e9;
        for (int k = 0; k < 5; ++k) {
            Engine en = make({{P::Threshold, -20}});
            const auto s = std::chrono::steady_clock::now();
            run(en, a);
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - s).count());
        }
        return best / 4 * 100;
    };
    const double loud = cost(0.3, 1), tail = cost(0.3, 0.999), tiny = cost(1e-39, 1);
    check(tail < loud * 1.5 && tiny < loud * 1.5, "processor load: normal %.2f %%, long fading tail %.2f %%, almost-nothing signal %.2f %% of one core", loud, tail, tiny);
    Audio bad = voice(1);
    bad.ch[0][1000] = std::numeric_limits<float>::quiet_NaN();
    bad.ch[1][2000] = std::numeric_limits<float>::infinity();
    bad.ch[0][3000] = -3e38f;
    const Audio o = render(bad, {{P::Threshold, -15}, {P::Width, 50}});
    std::size_t broken = 0;
    for (auto& c : o.ch) for (float s : c) broken += !std::isfinite(s);
    const Audio good = render(voice(1), {{P::Threshold, -15}, {P::Width, 50}});
    check(broken == 0 && worst(o, good, at(0.8)) < 1e-4, "broken numbers fed in: %zu broken numbers out, back to normal after (%.0e)", broken, worst(o, good, at(0.8)));
}

void savedSong() {
    section("Saved song");
    Rng r;
    bool all = true;
    for (int k = 0; k < 2000; ++k) {
        ParamValues v;
        for (const ParamInfo& p : kParams) v.set(p.id, toPlain(p, 0.5 + 0.5 * r.next()));
        const auto back = loadState(saveState(v));
        all = all && back && *back == v;
        for (const ParamInfo& p : kParams) all = all && toPlain(p, toNormalized(p, v.get(p.id))) == v.get(p.id);   // through the host's 0..1 and back
    }
    check(all, "2000 random knob sets: every control comes back exactly");
    check(!loadState("junk") && !loadState("") && !loadState("HEM-SNAKE-CHARMER"), "foreign or broken data is refused");
    const auto part = loadState("HEM-SNAKE-CHARMER\nversion=1\nthreshold=-7\nfuture=3\ncutoff=999999\n");
    check(part && part->get(P::Threshold) == -7 && part->get(P::Mix) == 100 && part->get(P::Cutoff) == 8000, "missing lines get the start value, unknown ones are skipped, wild ones are limited");
    for (const ParamInfo& p : kParams) {
        const float f = static_cast<float>(toNormalized(p, p.start));   // hosts that only keep 32-bit automation
        if (toPlain(p, f) != p.start && p.taper != Taper::Log) check(false, "%s start value is lost through 32-bit automation", p.name);
    }
    check(toPlain(info(P::Input), static_cast<float>(60.0 / 70.0)) == 0.0, "0 dB stays exactly 0 dB through a host's 32-bit automation");
}

void timing() {
    section("How the detector behaves (OUR CHOICE numbers, measured)");
    // sheet recipe: steady low tone, switch on a high noise burst, look at the level drop
    Audio in = sine(200, 0.25, 1.5);
    Rng r;
    double last = 0;
    for (std::size_t i = at(0.5); i < at(0.8); ++i) { const double n = r.next(); for (auto& c : in.ch) c[i] += static_cast<float>(0.5 * (n - last)); last = n; }
    Engine e = make({{P::Threshold, -10}});
    std::vector<double> gr;
    run(e, in, 1, [&](Engine& en, std::size_t) { gr.push_back(en.reductionDb()); });
    const double full = gr[at(0.7)];
    std::size_t up = at(0.5), down = at(0.8);
    while (gr[up] < 0.9 * full) ++up;
    while (gr[down] > 0.1 * full) ++down;
    std::printf("  NOTE  burst over a low tone, Threshold -10: turns down %.1f dB, 90 %% there after %.1f ms, 90 %% back after %.0f ms\n", full, (static_cast<double>(up) / kFs - 0.5) * 1000, (static_cast<double>(down) / kFs - 0.8) * 1000);
    check(full > 4 && up < at(0.52) && down < at(1.1), "grabs in under 20 ms and lets go in under 300 ms");
    Engine n = make({{P::Threshold, -20}});
    run(n, sine(12000, 0.5, 1));
    check(std::fabs(n.reductionDb() - tuning::kMaxReduction) < 0.05, "most it can turn down: %.2f dB", n.reductionDb());
}

} // namespace

int main() {
    std::printf("HEM Snake Charmer engine tests\n");
    c1(); c2c4(); c3(); c5(); c6(); c7c8(); c18(); c19(); meters(); c26(); c27(); c28(); c29(); c30();
    freshCopy(); levelsMatch(); noClicks(); noMemory(); latency(); monoStereo(); blocks(); silence(); savedSong(); timing();
    return summary("ENGINE");
}
