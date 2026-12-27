#include "Engine.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hsc {
namespace {

double onePole(double ms, double fs) noexcept { return 1.0 - std::exp(-1.0 / (ms * 0.001 * fs)); }
double dbToGain(double db) noexcept { return std::pow(10.0, db / 20.0); }   // exactly 1 at 0 dB
constexpr double kTwoR = 1.0 / tuning::kFilterQ;                             // 2R = 1/Q
void killTiny(double& v) noexcept { if (v < 1e-40) v = 0.0; }

double widthGain(double w) noexcept {
    return w < 0 ? 1.0 + (1.0 - tuning::kWidthLow) * (w / 100.0) : 1.0 + (tuning::kWidthHigh - 1.0) * (w / 100.0);
}
double panGain(double p, bool left) noexcept {   // the side turned towards stays at exactly 1
    const double away = left ? std::max(0.0, p) : std::max(0.0, -p);
    return 1.0 - (1.0 - tuning::kPanFloor) * (away / 100.0);
}

} // namespace

void Glide::setTime(double ms, double fs) noexcept { a_ = onePole(ms, fs); }

void Engine::prepare(double sampleRate, int channels) {
    fs_       = sampleRate > 1.0 ? sampleRate : 48000.0;
    channels_ = std::clamp(channels, 1, 2);
    for (Glide* g : {&input_, &output_, &cutoff_, &threshold_, &mix_, &width_, &pan_[0], &pan_[1]}) g->setTime(tuning::kKnobSmoothMs, fs_);
    match_.setTime(tuning::kMatchSmoothMs, fs_);
    cutoff_.setSnap(1.0e-3);      // Hz
    threshold_.setSnap(1.0e-4);   // dB
    listen_.setTime(tuning::kSwitchFadeMs, fs_);
    bypass_.setTime(tuning::kSwitchFadeMs, fs_);
    aRms_     = onePole(tuning::kRmsMs, fs_);
    aAttack_  = onePole(tuning::kAttackMs, fs_);
    aRelease_ = onePole(tuning::kReleaseMs, fs_);
    aGate_    = onePole(tuning::kMatchGateMs, fs_);
    aMatch_   = onePole(tuning::kMatchAverageMs, fs_);
    setTelemetry(telemetry_);
    reset();
}

void Engine::setTelemetry(Telemetry* t) noexcept {
    telemetry_ = t;
    if (!t) return;
    t->sampleRate.store(fs_, std::memory_order_relaxed);
    t->channels.store(channels_, std::memory_order_relaxed);
}

void Engine::reset() noexcept {
    setParams(values_);
    for (Glide* g : {&input_, &output_, &cutoff_, &threshold_, &mix_, &width_, &pan_[0], &pan_[1]}) g->jump();
    match_.target(1.0);
    match_.jump();
    listen_.jump();
    bypass_.jump();
    hp_ = {};
    pf_ = {};
    ph_ = {};
    balance_ = {-200.0, -200.0};
    rs_ = 0.0;
    coefFc_ = -1.0;
    shortIn_ = shortOut_ = slowIn_ = slowOut_ = 0.0;
}

void Engine::setParams(const ParamValues& v) noexcept {
    for (std::size_t i = 0; i < kParamCount; ++i) setParam(kParams[i].id, v.v[i]);
}

void Engine::setParam(ParamId id, double plain) noexcept {
    values_.set(id, plain);
    const double v = values_.get(id);
    switch (id) {
    case ParamId::Cutoff:    cutoff_.target(v); break;
    case ParamId::Threshold: threshold_.target(v); break;
    case ParamId::Listen:    listen_.target(v >= 0.5); break;
    case ParamId::Input:     input_.target(dbToGain(v)); break;
    case ParamId::Output:    output_.target(dbToGain(v)); break;
    case ParamId::Bypass:    bypass_.target(v >= 0.5); break;
    case ParamId::Match:     break;   // read in process()
    case ParamId::Pan:       pan_[0].target(panGain(v, true)); pan_[1].target(panGain(v, false)); break;
    case ParamId::Width:     width_.target(widthGain(v)); break;
    case ParamId::Mix:       mix_.target(v / 100.0); break;
    }
}

double Engine::wantedReduction(std::size_t c, double x, double t) noexcept {
    const double h = hp_[c].process(x, g_, kTwoR, d_);
    if (c == 0 && tap_) *tap_++ = static_cast<float>(h);
    pf_[c] += aRms_ * (x * x - pf_[c]);
    ph_[c] += aRms_ * (h * h - ph_[c]);
    killTiny(pf_[c]);
    killTiny(ph_[c]);
    if (pf_[c] <= tuning::kSilenceFloor || ph_[c] <= 0.0) { balance_[c] = -200.0; return 0.0; }
    const double d = std::min(0.0, 10.0 * std::log10(ph_[c] / pf_[c]));
    balance_[c] = d;
    return std::min(tuning::kMaxReduction, tuning::kSlope * std::max(0.0, d - t));
}

template <class T>
void Engine::process(const T* const* in, T* const* out, int frames) noexcept {
    const auto   nch      = static_cast<std::size_t>(channels_);
    const bool   bypassOn = values_.get(ParamId::Bypass) >= 0.5;
    const bool   matchOn  = values_.get(ParamId::Match) >= 0.5;
    const double maxFc    = 0.49 * fs_;
    MeterPacket  meter;

    for (int i = 0; i < frames; ++i) {
        T      raw[2]{};
        double dry[2]{}, x[2]{}, y[2]{};
        const double inGain = input_.next();
        for (std::size_t c = 0; c < nch; ++c) {
            raw[c] = in[c][i];
            if (!std::isfinite(raw[c]) || std::fabs(static_cast<double>(raw[c])) > 1.0e30) raw[c] = T(0);   // broken samples never get in
            dry[c] = static_cast<double>(raw[c]);
            x[c]   = dry[c] * inGain;
        }

        // ---- listen to the highs, decide how far to turn down ----
        const double fc = std::min(cutoff_.next(), maxFc);
        if (fc != coefFc_) {
            coefFc_ = fc;
            g_ = std::tan(std::numbers::pi * fc / fs_);
            d_ = 1.0 / (1.0 + kTwoR * g_ + g_ * g_);
        }
        const double t = threshold_.next();
        double r = 0.0;
        for (std::size_t c = 0; c < nch; ++c) r = std::max(r, wantedReduction(c, x[c], t));   // stereo: the larger one, for both
        rs_ += (r > rs_ ? aAttack_ : aRelease_) * (r - rs_);
        rs_ = std::min(rs_, std::min(tuning::kMaxReduction, tuning::kSlope * std::max(0.0, -t)));   // no tail once Threshold is 0 dB
        if (r == 0.0 && rs_ < 1.0e-4) rs_ = 0.0;
        const double gain = rs_ == 0.0 ? 1.0 : std::pow(10.0, -rs_ / 20.0);

        // ---- turn the whole vocal down; Mix; Listen ----
        const double cut = mix_.next() * (1.0 - gain);
        const double lf  = listen_.next();
        const double outGain = output_.next();
        for (std::size_t c = 0; c < nch; ++c) {
            const double removed = cut * x[c];
            const double kept    = x[c] - removed;
            y[c] = (lf == 0.0 ? kept : lf == 1.0 ? removed : kept + lf * (removed - kept)) * outGain;
        }

        // ---- Width, Pan (stereo only) ----
        if (nch == 2) {
            if (const double k = width_.next(); k != 1.0) {
                const double m = 0.5 * (y[0] + y[1]), s = 0.5 * (y[0] - y[1]);
                y[0] = m + k * s;
                y[1] = m - k * s;
            }
            y[0] *= pan_[0].next();
            y[1] *= pan_[1].next();
        }

        // ---- Match: slow levels of processed and untouched, held during silence ----
        double pu = 0.0, pp = 0.0;
        for (std::size_t c = 0; c < nch; ++c) { pu += dry[c] * dry[c]; pp += y[c] * y[c]; }
        shortIn_ += aGate_ * (pu - shortIn_);
        shortOut_ += aGate_ * (pp - shortOut_);
        killTiny(shortIn_);
        killTiny(shortOut_);
        if (shortIn_ > tuning::kMatchFloor && shortOut_ > tuning::kMatchFloor) {
            slowIn_ += aMatch_ * (pu - slowIn_);
            slowOut_ += aMatch_ * (pp - slowOut_);
        }
        match_.target(matchOn && slowIn_ > 0.0 && slowOut_ > 0.0 ? std::sqrt(slowOut_ / slowIn_) : 1.0);
        const double corr = match_.next();

        // ---- Bypass crossfade to the untouched input ----
        const double bf = bypass_.next();
        double sumIn = 0.0, sumOut = 0.0;
        for (std::size_t c = 0; c < nch; ++c) {
            T o;
            if (bf == 0.0)                       o = static_cast<T>(y[c]);
            else if (bf == 1.0 && corr == 1.0)   o = raw[c];              // bit for bit
            else                                 o = static_cast<T>(y[c] + bf * (dry[c] * corr - y[c]));
            out[c][i] = o;
            const double od = static_cast<double>(o);
            meter.inPeak[c]  = std::max(meter.inPeak[c], std::fabs(x[c]));
            meter.outPeak[c] = std::max(meter.outPeak[c], std::fabs(od));
            meter.inEnergy[c] += x[c] * x[c];
            meter.outEnergy[c] += od * od;
            sumIn += x[c];
            sumOut += od;
        }
        if (!bypassOn) meter.gain = std::min(meter.gain, 1.0 - cut);
        if (telemetry_) {
            const double k = nch == 2 ? 0.5 : 1.0;
            telemetry_->spectrum.push(static_cast<float>(sumIn * k), static_cast<float>(sumOut * k));
        }
    }
    if (telemetry_ && frames > 0) {
        meter.samples = static_cast<std::uint64_t>(frames);
        telemetry_->meters.push(meter);
    }
}

template void Engine::process<float>(const float* const*, float* const*, int) noexcept;
template void Engine::process<double>(const double* const*, double* const*, int) noexcept;

} // namespace hsc
