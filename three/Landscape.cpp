#include "Landscape.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hsc {
namespace {

constexpr double kNothing = -200.0;
constexpr int    kLongWindow = 4096, kShortWindow = 1024;    // OUR CHOICE  at 44.1/48 kHz; longer at higher rates
constexpr double kBlendLow = 1500.0, kBlendHigh = 3500.0;     // OUR CHOICE  Hz, from the long window over to the short one
constexpr double kQuietAfterS = 0.15;                        // OUR CHOICE  no audio for this long: silence rolls in

double db(double power) noexcept { return 10.0 * std::log10(power + 1e-20); }

// Highest level between two frequencies; between two bins a smooth curve, so a bass note stands where it is.
double range(const std::vector<double>& p, double b0, double b1) noexcept {
    const int last = static_cast<int>(p.size()) - 1;
    if (b1 >= last) return kNothing;
    const auto at = [&](double b) {
        const int k = static_cast<int>(b);
        const double f = b - k;
        const auto y = [&](int i) { return std::max(-140.0, db(p[static_cast<std::size_t>(std::clamp(i, 0, last))])); };
        const double m = y(k), n = y(k + 1), top = std::max(m, n), a = std::max(y(k - 1), top - 20), z = std::max(y(k + 2), top - 20);
        return std::min(top + 1.42, m + 0.5 * f * (n - a + f * (2 * a - 5 * m + 4 * n - z + f * (3 * (m - n) + z - a))));   // 1.42 dB: the most this window can lose between two steps
    };
    double v = std::max(at(b0), at(b1));
    if (b1 - b0 < 3) for (double f : {0.25, 0.5, 0.75}) v = std::max(v, at(b0 + (b1 - b0) * f));
    for (int k = static_cast<int>(std::ceil(b0)); k <= static_cast<int>(b1); ++k) v = std::max(v, db(p[static_cast<std::size_t>(k)]));
    return v;
}

} // namespace

double Landscape::columnHz(double c) noexcept { return 20.0 * std::pow(1000.0, c / (kCols - 1)); }
double Landscape::hzColumn(double hz) noexcept { return std::log(hz / 20.0) / std::log(1000.0) * (kCols - 1); }
double Landscape::height(double d) noexcept { return std::pow(std::clamp((d - kFloorDb) / (kTopDb - kFloorDb), 0.0, 1.0), kCurve); }

void Landscape::Spectrum::prepare(int size) {
    n = size;
    fft.prepare(n);
    const auto s = static_cast<std::size_t>(n);
    window.resize(s);
    z.resize(s);
    double sum = 0;
    for (std::size_t i = 0; i < s; ++i) sum += window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / n));
    scale = 2.0 / sum;                                       // a full-scale sine reads 0 dB
    for (auto* v : {&in, &kept, &out}) v->assign(s / 2 + 1, 0.0);
}

void Landscape::Spectrum::run(const float* a, const float* b, const float* c) {
    const auto s = static_cast<std::size_t>(n);
    const double k2 = scale * scale;
    const auto pair = [&](const float* p, const float* q, std::vector<double>& P, std::vector<double>& Q) {
        for (std::size_t i = 0; i < s; ++i) z[i] = {p[i] * window[i], q[i] * window[i]};
        fft.forward(z.data());
        for (std::size_t k = 0; k <= s / 2; ++k) {
            const std::complex<double> u = z[k], v = std::conj(std::complex<double>(z[(s - k) & (s - 1)]));
            P[k] = std::norm((u + v) * 0.5) * k2;
            Q[k] = std::norm((u - v) * 0.5) * k2;
        }
    };
    pair(a, b, in, kept);
    pair(c, c, out, out);
}

Landscape::Landscape()
    : height_(static_cast<std::size_t>(2 * kCols * kRows)), keptDb_(static_cast<std::size_t>(kCols * kRows), static_cast<float>(kNothing)),
      cutDb_(static_cast<std::size_t>(kCols * kRows)), centre_(static_cast<std::size_t>(kRows)) {}

double Landscape::secondsOf(std::int64_t r) const noexcept { return centre_[index(r)]; }

void Landscape::configure(double fs) {
    fs_ = fs;
    const int k = fs > 100000.0 ? 4 : fs > 50000.0 ? 2 : 1;
    low_.prepare(kLongWindow * k);
    high_.prepare(kShortWindow * k);
    for (auto* v : {&x_, &y_, &k_}) v->resize(static_cast<std::size_t>(low_.n));
    hop_ = std::max(1, static_cast<int>(std::lround(fs / kRowsPerS)));
    next_ = 0;
}

void Landscape::silence() {
    ++newest_;
    std::fill_n(&height_[index(newest_) * 2 * kCols], 2 * kCols, 0.0f);
    std::fill_n(&keptDb_[index(newest_) * kCols], kCols, static_cast<float>(kNothing));
    std::fill_n(&cutDb_[index(newest_) * kCols], kCols, 0.0f);
}

void Landscape::measure(const Telemetry3D& t, std::uint64_t centre) {
    const auto n = static_cast<std::size_t>(low_.n);
    const std::uint64_t end = centre + n / 2, begin = end - n;
    if (!t.tap.spectrum.read(end, n, x_.data(), y_.data())) { silence(); return; }
    ++newest_;
    centre_[index(newest_)] = static_cast<double>(centre) / fs_;

    // What the engine kept of the sound coming in: the same samples times the gain it really used.
    float loudest = 0, lowest = 1, lowestShort = 1;
    constexpr auto kStep = GainRing::kStep;
    const std::uint64_t written = t.tap.spectrum.written();
    const auto s = static_cast<std::size_t>(high_.n), at = (n - s) / 2;
    for (std::size_t i = 0; i < n;) {
        const std::uint64_t pos = begin + i, step = pos / kStep;
        const float g0 = t.gains.get(step), g1 = (step + 1) * kStep < written ? t.gains.get(step + 1) : g0;
        lowest = std::min({lowest, g0, g1});
        if (i + kStep > at && i < at + s) lowestShort = std::min({lowestShort, g0, g1});
        for (std::uint64_t j = pos % kStep; j < kStep && i < n; ++j, ++i) {
            k_[i] = x_[i] * (g0 + (g1 - g0) * static_cast<float>(j) / static_cast<float>(kStep));
            loudest = std::max({loudest, std::fabs(x_[i]), std::fabs(y_[i])});
        }
    }
    float* h = &height_[index(newest_) * 2 * kCols];
    float* K = &keptDb_[index(newest_) * kCols];
    float* C = &cutDb_[index(newest_) * kCols];
    if (loudest < 1e-7f) {
        std::fill_n(h, 2 * kCols, 0.0f);
        std::fill_n(K, kCols, static_cast<float>(kNothing));
        std::fill_n(C, kCols, 0.0f);
        return;
    }
    lastSound_ = newest_;

    low_.run(x_.data(), k_.data(), y_.data());
    high_.run(&x_[at], &k_[at], &y_[at]);
    const auto most = [](float g) { return g < 1 ? -20.0 * std::log10(std::max(static_cast<double>(g), 1e-6)) : 0.0; };
    const double mostLow = most(lowest), mostHigh = most(lowestShort);
    for (int c = 0; c < kCols; ++c) {
        const double f0 = columnHz(c - 0.5), f1 = columnHz(c + 0.5), f = columnHz(c);
        const double w = std::clamp(std::log(f / kBlendLow) / std::log(kBlendHigh / kBlendLow), 0.0, 1.0);
        double kept = 0, cut = 0;
        const auto add = [&](const Spectrum& sp, double weight, double limit) {
            if (weight <= 0) return;
            const double b0 = f0 * sp.n / fs_, b1 = f1 * sp.n / fs_;
            kept += weight * std::max(kNothing, range(sp.out, b0, b1));
            // nothing taken off anywhere in the window: exactly 0; never more than the engine's own largest reduction
            if (limit > 0) cut += weight * std::clamp(range(sp.in, b0, b1) - range(sp.kept, b0, b1), 0.0, limit);
        };
        add(low_, 1 - w, mostLow);
        add(high_, w, mostHigh);
        K[c] = static_cast<float>(kept);
        C[c] = static_cast<float>(cut);
        h[2 * c] = static_cast<float>(height(kept));
        h[2 * c + 1] = static_cast<float>(height(kept + cut));
    }
}

void Landscape::update(double dt, const Telemetry3D* t) {
    bool any = false;
    if (t) {
        const double fs = t->tap.sampleRate.load(std::memory_order_relaxed);
        if (fs != fs_ || t != last_) { configure(fs); last_ = t; }
        const auto hop = static_cast<std::uint64_t>(hop_), half = static_cast<std::uint64_t>(low_.n / 2);
        const std::uint64_t w = t->tap.spectrum.written();
        if (w >= half) {
            const std::uint64_t ready = w - half;            // the latest moment that can be measured
            if (next_ < half) next_ = (half / hop + 1) * hop;
            if (ready > next_ + 12 * hop) next_ = ready - ready % hop;   // the screen was closed or fell behind: go on from now
            while (next_ <= ready) { measure(*t, next_); next_ += hop; any = true; }
        }
    }
    quiet_ = any ? 0.0 : quiet_ + dt;
    if (quiet_ > kQuietAfterS) {                             // nothing plays: the ground rolls in at the same speed
        owed_ += dt * kRowsPerS;
        while (owed_ >= 1.0) { silence(); owed_ -= 1.0; }
    } else owed_ = 0;

    // The sharp line moves evenly although the audio arrives in blocks.
    now_ += dt * kRowsPerS;
    const auto target = static_cast<double>(newest_);
    if (now_ > target || now_ < target - 16) now_ = target;
    else if (now_ < target - 2) now_ += (target - 2 - now_) * std::min(1.0, dt * 8);
}

} // namespace hsc
