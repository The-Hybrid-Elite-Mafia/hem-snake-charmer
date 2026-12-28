// The 3D screen shows the truth: the tapped engine sounds exactly like the engine alone, peaks stand
// where the sound is, and the orange is the reduction the engine really applied, when it applied it.
// usage: landscape_tests [voice.wav (48 kHz, 16 bit, mono)]
#include "Harness.hpp"
#include "Landscape.hpp"
#include "Tap.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <numbers>
#include <vector>

using namespace hsc;
using namespace test;

namespace {

constexpr double kTau = 2 * std::numbers::pi;
struct Noise {
    std::uint32_t s = 77;
    double operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s / 2147483648.0 - 1.0; }
};

// Two channels of tone, ess and silence.
template <class T>
std::vector<std::vector<T>> sound(double fs, std::size_t n) {
    std::vector<std::vector<T>> v(2, std::vector<T>(n));
    Noise z;
    double last = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / fs, r = z();
        const double x = std::fmod(t, 0.31) > 0.25 ? 0 : 0.25 * std::sin(1300 * t) + (std::fmod(t, 0.2) > 0.12 ? 0.3 * (r - last) : 0);
        last = r;
        v[0][i] = static_cast<T>(x);
        v[1][i] = static_cast<T>(0.7 * x + 0.01 * r);
    }
    return v;
}

template <class T>
std::size_t same(double fs, int channels, int block, std::uint64_t* memory) {
    const std::size_t n = static_cast<std::size_t>(fs * 0.6);
    auto a = sound<T>(fs, n), b = a;
    auto plain = std::make_unique<Telemetry>();
    auto three = std::make_unique<Telemetry3D>();
    Engine e;
    TappedEngine t;
    e.setTelemetry(plain.get());
    t.setTelemetry(three.get());
    e.prepare(fs, channels);
    t.prepare(fs, channels);
    Noise z;
    std::size_t bad = 0;
    MeterPacket p, q, all, all3;
    for (std::size_t pos = 0; pos < n;) {
        const std::size_t m = std::min<std::size_t>(static_cast<std::size_t>(block), n - pos);
        for (const ParamInfo& i : kParams)
            if (z() > 0.9) { const double v = toPlain(i, 0.5 + 0.5 * z()); e.setParam(i.id, v); t.setParam(i.id, v); }
        T* x[2] = {&a[0][pos], &a[1][pos]};
        T* y[2] = {&b[0][pos], &b[1][pos]};
        e.process<T>(x, x, static_cast<int>(m));
        { MemoryWatch w; t.process<T>(y, y, static_cast<int>(m)); *memory += MemoryWatch::calls(); }
        if (plain->meters.take(p)) all.fold(p);
        if (three->meters.take(q)) all3.fold(q);
        pos += m;
    }
    for (std::size_t c = 0; c < 2; ++c) for (std::size_t i = 0; i < n; ++i) bad += std::memcmp(&a[c][i], &b[c][i], sizeof(T)) != 0;
    bad += all.inPeak != all3.inPeak || all.outPeak != all3.outPeak || all.gain != all3.gain || all.samples != all3.samples;
    return bad;
}

// One run: the engine, its record, and the screen fed 60 times a second.
struct Run {
    std::unique_ptr<Telemetry3D> t = std::make_unique<Telemetry3D>();
    TappedEngine e;
    Landscape land;
    double fs;
    std::vector<float> gains;     // what the original engine alone used for every sample (after Mix)
    Engine alone;
    std::int64_t from = 0;

    explicit Run(double rate, const ParamValues& v = {}) : fs(rate) {
        for (auto* x : {&alone}) { x->setParams(v); x->prepare(fs, 2); }
        e.setParams(v);
        e.setTelemetry(t.get());
        e.prepare(fs, 2);
    }
    template <class F>
    void play(const std::vector<float>& x, F&& each) {
        const auto block = static_cast<std::size_t>(fs / 60);
        const double mix = alone.params().get(ParamId::Mix) / 100;
        const bool bypass = alone.params().get(ParamId::Bypass) >= 0.5;
        for (std::size_t pos = 0; pos + block <= x.size(); pos += block) {
            std::vector<float> l(x.begin() + static_cast<std::ptrdiff_t>(pos), x.begin() + static_cast<std::ptrdiff_t>(pos + block)), r = l;
            for (std::size_t i = 0; i < block; ++i) {
                float a[1] = {l[i]}, b[1] = {l[i]};
                float* io[2] = {a, b};
                alone.process<float>(io, io, 1);
                gains.push_back(bypass ? 1.0f : static_cast<float>(1 - mix * (1 - std::pow(10.0, -alone.reductionDb() / 20))));
            }
            float* io[2] = {l.data(), r.data()};
            e.process<float>(io, io, static_cast<int>(block));
            const std::int64_t before = land.newest();
            land.update(1.0 / 60, t.get());
            for (std::int64_t k = before + 1; k <= land.newest(); ++k) each(k);
        }
    }
    void play(const std::vector<float>& x) { play(x, [](std::int64_t) {}); }
    // largest reduction the engine used within half a short window around a row, in dB
    [[nodiscard]] double real(std::int64_t row, double seconds, bool largest) const {
        const auto c = static_cast<std::int64_t>(land.secondsOf(row) * fs), h = static_cast<std::int64_t>(seconds * fs);
        double g = largest ? 1 : 0;
        for (std::int64_t i = std::max<std::int64_t>(0, c - h); i < std::min<std::int64_t>(static_cast<std::int64_t>(gains.size()), c + h); ++i) g = largest ? std::min<double>(g, gains[static_cast<std::size_t>(i)]) : std::max<double>(g, gains[static_cast<std::size_t>(i)]);
        return -20 * std::log10(std::max(g, 1e-6));
    }
    [[nodiscard]] double mostCut(std::int64_t row) const { double m = 0; for (int c = 0; c < Landscape::kCols; ++c) m = std::max(m, land.cutDb(row, c)); return m; }
};

ParamValues with(std::initializer_list<std::pair<ParamId, double>> l) { ParamValues v; for (const auto& [id, x] : l) v.set(id, x); return v; }
std::vector<float> tone(double fs, double hz, double amp, double seconds) {
    std::vector<float> x(static_cast<std::size_t>(fs * seconds));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(amp * std::sin(kTau * hz * static_cast<double>(i) / fs));
    return x;
}

void sameSound() {
    section("The 3D version's sound is the 0.9.0 engine's, bit for bit");
    std::uint64_t memory = 0;
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0})
        for (int ch : {1, 2}) {
            std::size_t f = 0, d = 0;
            for (int block : {1, 7, 32, 64, 333, 512, 2048}) { f += same<float>(fs, ch, block, &memory); d += same<double>(fs, ch, block, &memory); }
            check(f + d == 0, "%.1f kHz, %d channel%s, seven block sizes, all ten controls moving at random: %zu differences in the sound or the meters", fs / 1000, ch, ch > 1 ? "s" : "", f + d);
        }
    check(memory == 0, "no memory grabbed on the audio thread: %llu calls", static_cast<unsigned long long>(memory));
}

void tones() {
    section("Peaks stand at the right frequency and height");
    for (double fs : {44100.0, 48000.0, 96000.0, 192000.0})
        for (double hz : {60.0, 250.0, 1000.0, 2500.0, 6000.0, 12000.0}) {
            Run r(fs);
            r.play(tone(fs, hz, 0.25, 0.6));
            const std::int64_t row = r.land.newest();
            int best = 0;
            for (int c = 0; c < Landscape::kCols; ++c) if (r.land.keptDb(row, c) > r.land.keptDb(row, best)) best = c;
            const double at = Landscape::columnHz(best), level = r.land.keptDb(row, best), want = 20 * std::log10(0.25);
            double elsewhere = -200;
            for (int c = 0; c < Landscape::kCols; ++c) { const double f = Landscape::columnHz(c); if (f < hz / 2 || f > hz * 2) elsewhere = std::max(elsewhere, r.land.keptDb(row, c)); }
            const bool ok = std::fabs(std::log2(at / hz)) < 1.0 / 12 && std::fabs(level - want) < 1.6 && (hz < 100 || elsewhere < -60) && r.mostCut(row) == 0;
            if (fs == 48000.0 || !ok) check(ok, "%.0f Hz at %.1f dB: peak at %.0f Hz, %.1f dB, no orange, an octave away %.0f dB", hz, want, at, level, elsewhere);
            else check(ok, "%.1f kHz: %.0f Hz shows at %.0f Hz, %.1f dB", fs / 1000, hz, at, level);
        }
}

void steadyCut() {
    section("The orange is as thick as the real reduction");
    for (double fs : {48000.0, 96000.0})
        for (double thr : {-3.0, -6.0, -12.0})
            for (double mix : {100.0, 50.0})
                for (double out : {0.0, 6.0}) {
                    Run r(fs, with({{ParamId::Threshold, thr}, {ParamId::Mix, mix}, {ParamId::Output, out}}));
                    r.play(tone(fs, 7000, 0.2, 0.7));
                    const std::int64_t row = r.land.newest();
                    const int c = static_cast<int>(std::lround(Landscape::hzColumn(7000)));
                    const double shown = r.land.cutDb(row, c), real = -20 * std::log10(static_cast<double>(r.gains.back()));
                    const double top = r.land.keptDb(row, c) + shown, in = 20 * std::log10(0.2) + out;
                    check(std::fabs(shown - real) < 0.05 && std::fabs(top - in) < 1.6, "%.0f kHz, Threshold %.0f, Mix %.0f, Output %+.0f: engine cuts %.2f dB, orange is %.2f dB thick, its top at %.1f dB (in %.1f)", fs / 1000, thr, mix, out, real, shown, top, in);
                }
}

void burst() {
    section("One S in a hum: the orange is there when, and only when, the engine cuts");
    const double fs = 48000;
    std::vector<float> x = tone(fs, 200, 0.2, 2.0);
    Noise z;
    double last = 0;
    for (std::size_t i = 0; i < x.size(); ++i) { const double n = z(), t = static_cast<double>(i) / fs; if (t >= 0.8 && t < 1.0) x[i] = static_cast<float>(0.1 * x[i] + 0.25 * (n - last)); last = n; }
    Run r(fs, with({{ParamId::Threshold, -10}}));
    const int highs = static_cast<int>(Landscape::hzColumn(4000));
    double first = 0, lastRow = 0, peak = 0, peakReal = 0;
    int falseOrange = 0, missed = 0, rows = 0;
    r.play(x, [&](std::int64_t k) {
        const double shown = r.mostCut(k), near = r.real(k, 0.0441, true), at = r.land.secondsOf(k), steady = r.real(k, 0.012, false);
        ++rows;
        if (shown > near + 0.01) ++falseOrange;
        if (steady > 1 && shown < steady - 0.5) ++missed;
        double s = 0;
        for (int c = highs; c < Landscape::kCols; ++c) s = std::max(s, r.land.cutDb(k, c));
        if (s > 1) { if (first == 0) first = at; lastRow = at; }
        if (shown > peak) { peak = shown; peakReal = near; }
    });
    double on = 0, off = 0;
    for (std::size_t i = 0; i < r.gains.size(); ++i) if (r.gains[i] < 0.89) { if (on == 0) on = static_cast<double>(i) / fs; off = static_cast<double>(i) / fs; }
    check(falseOrange == 0 && missed == 0, "%d moments: %d show more than the engine cut there, %d miss a cut", rows, falseOrange, missed);
    check(std::fabs(first - on) < 0.021 && std::fabs(lastRow - off) < 0.021, "engine cuts from %.3f to %.3f s, orange in the highs from %.3f to %.3f s", on, off, first, lastRow);
    check(std::fabs(peak - peakReal) < 1.0, "deepest: engine %.1f dB, orange %.1f dB", peakReal, peak);
}

void none() {
    section("No cut, no orange; no sound, flat ground");
    for (const auto& [name, v] : {std::pair{"Threshold at 0", with({})}, std::pair{"Bypass on", with({{ParamId::Threshold, -15}, {ParamId::Bypass, 1}})}, std::pair{"Mix at 0", with({{ParamId::Threshold, -15}, {ParamId::Mix, 0}})}}) {
        Run r(48000, v);
        double most = 0;
        r.play(tone(48000, 6000, 0.3, 0.8), [&](std::int64_t k) { most = std::max(most, r.mostCut(k)); });
        check(most == 0, "%s: most orange anywhere %.6f dB", name, most);
    }
    Run r(48000, with({{ParamId::Threshold, -10}}));
    r.play(tone(48000, 6000, 0.3, 0.5));
    double high = 0;
    for (int c = 0; c < Landscape::kCols; ++c) high = std::max<double>(high, r.land.row(r.land.newest())[2 * c + 1]);
    check(high > 0.3, "with sound: %.2f of full height", high);
    r.play(std::vector<float>(48000, 0.0f));
    high = 0;
    for (std::int64_t k = r.land.newest() - 30; k <= r.land.newest(); ++k) for (int c = 0; c < 2 * Landscape::kCols; ++c) high = std::max<double>(high, r.land.row(k)[c]);
    check(high == 0, "silence plays: ground %.6f", high);
    r.play(tone(48000, 6000, 0.3, 0.5));
    const std::int64_t was = r.land.newest();
    for (int i = 0; i < 60 * 4; ++i) r.land.update(1.0 / 60, r.t.get());       // the song is stopped: no more audio at all
    high = 0;
    for (std::int64_t k = r.land.newest() - 120; k <= r.land.newest(); ++k) for (int c = 0; c < 2 * Landscape::kCols; ++c) high = std::max<double>(high, r.land.row(k)[c]);
    check(high == 0 && r.land.flat() && r.land.newest() - was > 170, "audio stops: the old sound rolled away in %.1f s and the ground is flat", static_cast<double>(r.land.newest() - was) / Landscape::kRowsPerS);
}

void voice(const char* file) {
    section("A speaking voice with S sounds");
    std::ifstream f(file, std::ios::binary);
    std::vector<char> b((std::istreambuf_iterator<char>(f)), {});
    if (!check(b.size() > 1000, "voice file read")) return;
    std::size_t at = 12;
    while (at + 8 < b.size() && std::memcmp(&b[at], "data", 4) != 0) { std::uint32_t n = 0; std::memcpy(&n, &b[at + 4], 4); at += 8 + n; }
    std::vector<float> x;
    for (at += 8; at + 1 < b.size(); at += 2) { std::int16_t v = 0; std::memcpy(&v, &b[at], 2); x.push_back(v / 32768.0f); }
    Run r(48000, with({{ParamId::Threshold, -10}, {ParamId::Cutoff, 3400}}));
    int over = 0, orange = 0, rows = 0, high = 0, cuts = 0;
    double sum = 0, a = 0, aa = 0, c0 = 0, cc = 0, ac = 0;
    r.play(x, [&](std::int64_t k) {
        ++rows;
        const double near = r.real(k, 0.0441, true), shown = r.mostCut(k);
        over += shown > near + 0.01;
        orange += shown > 1;
        // where most of the sound is: level-weighted reduction against the engine's own, over time
        double e0 = 0, e1 = 0;
        int top = 0;
        for (int c = Landscape::kCols * 3 / 4; c < Landscape::kCols; ++c) { const double p = std::pow(10, (r.land.keptDb(k, c) + r.land.cutDb(k, c)) / 10); e0 += p; e1 += std::pow(10, r.land.keptDb(k, c) / 10); }
        for (int c = 0; c < Landscape::kCols; ++c) if (r.land.keptDb(k, c) + r.land.cutDb(k, c) > r.land.keptDb(k, top) + r.land.cutDb(k, top)) top = c;
        const double shownDb = e1 > 1e-7 ? 10 * std::log10(e0 / e1) : 0;
        double g = 0, w = 0;
        const auto mid = static_cast<std::int64_t>(r.land.secondsOf(k) * 48000);
        for (std::int64_t i = std::max<std::int64_t>(0, mid - 256); i < std::min<std::int64_t>(static_cast<std::int64_t>(r.gains.size()), mid + 256); ++i) { const double s = static_cast<double>(x[static_cast<std::size_t>(i)]) * x[static_cast<std::size_t>(i)]; g += s * r.gains[static_cast<std::size_t>(i)] * r.gains[static_cast<std::size_t>(i)]; w += s; }
        if (e1 > 1e-7 && w > 1e-6) { const double real = -10 * std::log10(g / w); sum += 1; a += shownDb; aa += shownDb * shownDb; c0 += real; cc += real * real; ac += shownDb * real; }
        if (Landscape::columnHz(top) > 2000 && r.land.keptDb(k, top) + r.land.cutDb(k, top) > -50) { ++cuts; high += r.land.cutDb(k, top) > 1; }
    });
    const double corr = (sum * ac - a * c0) / std::sqrt((sum * aa - a * a) * (sum * cc - c0 * c0));
    check(over == 0, "%d moments, %d with orange; %d show more than the engine cut", rows, orange, over);
    check(orange > 3 && orange < rows, "there are S sounds, and there is time without orange");
    check(corr > 0.9, "orange over time follows the engine's own reduction: correlation %.3f (1 = the same)", corr);
    check(cuts > 0 && high * 5 >= cuts * 4, "%d of %d moments where an S is the tallest peak have orange on that peak", high, cuts);
}

} // namespace

int main(int argc, char** argv) {
    sameSound();
    tones();
    steadyCut();
    burst();
    none();
    if (argc > 1) voice(argv[1]);
    return summary("LANDSCAPE");
}
