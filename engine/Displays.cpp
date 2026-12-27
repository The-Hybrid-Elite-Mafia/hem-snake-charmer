#include "Displays.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>

namespace hsc {
using namespace tuning;

namespace { constexpr double kQuietAfterS = 0.15; }   // no audio blocks for this long: the host has stopped

double gainToDb(double g) noexcept { return g > 0.0 ? std::max(kMeterBottomDb, 20.0 * std::log10(g)) : kMeterBottomDb; }

std::string meterText(double db) {
    char b[32];
    if (db <= kMeterBottomDb) {
        const auto r = std::to_chars(b, b + sizeof b, static_cast<int>(kMeterBottomDb));
        return "<" + std::string(b, r.ptr);
    }
    if (std::fabs(db) < 0.05) db = 0.0;
    const auto r = std::to_chars(b, b + sizeof b, db, std::chars_format::fixed, 1);
    return std::string(b, r.ptr);
}

void LevelMeter::update(double dt, double peak, double energy, double samples, double fs) noexcept {
    const double now = gainToDb(peak);
    peakDb = std::max(now, std::max(kMeterBottomDb, peakDb - kPeakFallDbPerS * dt));

    if (now >= holdDb && now > kMeterBottomDb) { holdDb = now; holdLeft_ = kPeakHoldS; }
    else if ((holdLeft_ -= dt) <= 0.0) { holdLeft_ = 0.0; holdDb = peakDb; }

    if (samples > 0.0) {
        const double k = 1.0 - std::exp(-samples / (kRmsAverageMs * 0.001 * fs));
        meanSquare_ += k * (energy / samples - meanSquare_);
    }
    if (meanSquare_ < 1e-20) meanSquare_ = 0.0;
    rmsDb = gainToDb(std::sqrt(meanSquare_));

    if (peak >= kClipLevel) { clip = true; clipLeft_ = kClipHoldS; }
    else if (clip && (clipLeft_ -= dt) <= 0.0) clip = false;
}

void MeterBoard::update(double dt, Telemetry* t) noexcept {
    MeterPacket p;
    double fs = 48000.0;
    if (t != last_) {
        last_ = t;
        if (t) t->meters.forget();
    }
    const bool fresh = t && t->meters.take(p);
    if (t) { channels = t->channels.load(std::memory_order_relaxed); fs = t->sampleRate.load(std::memory_order_relaxed); }
    quiet_ = fresh ? 0.0 : quiet_ + dt;
    if (!fresh && quiet_ > kQuietAfterS) p.samples = static_cast<std::uint64_t>(dt * fs);   // stopped: read as silence
    const auto n = static_cast<double>(p.samples);
    for (std::size_t c = 0; c < 2; ++c) {
        in[c].update(dt, p.inPeak[c], p.inEnergy[c], n, fs);
        out[c].update(dt, p.outPeak[c], p.outEnergy[c], n, fs);
    }
    const double now = p.gain < 1.0 ? -20.0 * std::log10(std::max(p.gain, 1e-9)) : 0.0;
    reductionDb = std::max(now, std::max(0.0, reductionDb - kReductionFallDbPerS * dt));
}

void SpectrumView::configure(double fs) {
    fs_ = fs;
    n_  = kFftSize48k * (fs > 100000.0 ? 4 : fs > 50000.0 ? 2 : 1);
    const auto n = static_cast<std::size_t>(n_);
    fft_.prepare(n_);
    window_.resize(n);
    windowSum_ = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / n_));
        windowSum_ += window_[i];
    }
    a_.resize(n);
    b_.resize(n);
    z_.resize(n);
    in_.assign(n / 2 + 1, 0.0);
    out_.assign(n / 2 + 1, 0.0);
    fall_ = std::exp(-(static_cast<double>(n_) / kFftOverlap) / (kSpectrumFallMs * 0.001 * fs));
    next_ = 0;
}

void SpectrumView::update(double dt, const Telemetry* t) {
    if (t) {
        const double fs = t->sampleRate.load(std::memory_order_relaxed);
        if (fs != fs_ || t != last_) { configure(fs); last_ = t; }
        const auto hop = static_cast<std::uint64_t>(n_ / kFftOverlap);
        const std::uint64_t w = t->spectrum.written();
        if (next_ < static_cast<std::uint64_t>(n_)) next_ = static_cast<std::uint64_t>(n_);
        if (w > next_ + 4 * hop) next_ = w - (w % hop);   // the screen fell behind: drop the old frames
        bool any = false;
        while (next_ <= w) { frame(*t, next_); next_ += hop; any = true; }
        if (any) { quiet_ = 0.0; return; }
    }
    if ((quiet_ += dt) > kQuietAfterS) {
        const double k = std::exp(-dt / (kSpectrumFallMs * 0.001));
        for (double& v : in_) v *= k;
        for (double& v : out_) v *= k;
    }
}

void SpectrumView::frame(const Telemetry& t, std::uint64_t end) {
    const auto n = static_cast<std::size_t>(n_);
    if (!t.spectrum.read(end, n, a_.data(), b_.data())) return;
    // Both signals are real, so one FFT carries the two of them.
    for (std::size_t i = 0; i < n; ++i) z_[i] = {a_[i] * window_[i], b_[i] * window_[i]};
    fft_.forward(z_.data());
    const double scale = 2.0 / windowSum_;   // full-scale sine reads 0 dB
    for (std::size_t k = 0; k <= n / 2; ++k) {
        const std::complex<double> p = z_[k], q = std::conj(std::complex<double>(z_[(n - k) & (n - 1)]));
        const double pi = std::norm((p + q) * 0.5) * scale * scale, po = std::norm((p - q) * 0.5) * scale * scale;
        in_[k]  = pi > in_[k] ? pi : pi + fall_ * (in_[k] - pi);
        out_[k] = po > out_[k] ? po : po + fall_ * (out_[k] - po);
    }
}

double SpectrumView::db(const std::vector<double>& p, int bin) const noexcept {
    if (bin < 0 || static_cast<std::size_t>(bin) >= p.size()) return -200.0;
    return 10.0 * std::log10(p[static_cast<std::size_t>(bin)] + 1e-20);
}

double SpectrumView::range(const std::vector<double>& p, double f0, double f1) const noexcept {
    if (p.empty()) return -200.0;
    const double b0 = f0 / binHz(), b1 = f1 / binHz();
    if (b1 >= n_ / 2.0) return -200.0;
    const int lo = static_cast<int>(std::ceil(b0)), hi = static_cast<int>(std::floor(b1));
    auto between = [&](double b) {
        const int k = static_cast<int>(b);
        const double f = b - k;
        return db(p, k) * (1.0 - f) + db(p, k + 1) * f;
    };
    double v = std::max(between(b0), between(b1));
    for (int k = lo; k <= hi; ++k) v = std::max(v, db(p, k));
    return v;
}

} // namespace hsc
