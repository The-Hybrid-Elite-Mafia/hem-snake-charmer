#pragma once
// =============================================================================
//  The de-esser. One engine for the plugin and the standalone, mono or stereo.
//
//    in -> Input -> [listening copy -> high-pass -> highs vs whole vocal -> Threshold]
//                -> gain, Mix, Listen -> Output -> Width -> Pan -> Bypass / Match -> out
//
//  No delay anywhere: latency is 0 samples.
//  prepare() and reset(): not while audio runs. setParam() and process(): audio thread;
//  they never allocate, lock or touch a file.
// =============================================================================
#include "Params.hpp"
#include "Telemetry.hpp"
#include "Tuning.hpp"

#include <array>
#include <algorithm>

namespace hsc {

// One-pole glide that lands exactly on its target.
class Glide {
public:
    void setTime(double ms, double sampleRate) noexcept;
    void setSnap(double distance) noexcept { snap_ = distance; }
    void target(double t) noexcept { target_ = t; }
    void jump() noexcept { value_ = target_; }
    double next() noexcept {
        if (value_ == target_) return value_;
        value_ += a_ * (target_ - value_);
        const double d = target_ - value_;
        if (d < snap_ && d > -snap_) value_ = target_;
        return value_;
    }
    [[nodiscard]] double value() const noexcept { return value_; }

private:
    double a_ = 1.0, snap_ = 1.0e-6, value_ = 0.0, target_ = 0.0;
};

// Straight 0..1 fade for switches; ends are exact.
class Fade {
public:
    void setTime(double ms, double sampleRate) noexcept { step_ = 1.0 / std::max(1.0, ms * 0.001 * sampleRate); }
    void target(bool on) noexcept { target_ = on ? 1.0 : 0.0; }
    void jump() noexcept { value_ = target_; }
    double next() noexcept {
        if (value_ < target_) value_ = std::min(target_, value_ + step_);
        else if (value_ > target_) value_ = std::max(target_, value_ - step_);
        return value_;
    }

private:
    double step_ = 1.0, value_ = 0.0, target_ = 0.0;
};

// Zero-delay state variable high-pass, kFilterStages in a row, for one channel.
struct HighPass {
    std::array<double, tuning::kFilterStages> s1{}, s2{};
    double process(double x, double g, double twoR, double d) noexcept {
        for (std::size_t i = 0; i < s1.size(); ++i) {
            const double hp = (x - (twoR + g) * s1[i] - s2[i]) * d;
            const double v1 = g * hp, bp = v1 + s1[i];
            s1[i] = bp + v1;
            const double v2 = g * bp, lp = v2 + s2[i];
            s2[i] = lp + v2;
            if (s1[i] < 1e-30 && s1[i] > -1e-30) s1[i] = 0.0;   // quiet tails never slow the CPU down
            if (s2[i] < 1e-30 && s2[i] > -1e-30) s2[i] = 0.0;
            x = hp;
        }
        return x;
    }
};

class Engine {
public:
    void prepare(double sampleRate, int channels);
    void reset() noexcept;                              // clears memory, knobs land on their values
    void setParam(ParamId id, double plain) noexcept;
    void setParams(const ParamValues& v) noexcept;
    [[nodiscard]] const ParamValues& params() const noexcept { return values_; }
    void setTelemetry(Telemetry* t) noexcept;           // may be null

    // `channels` must be what prepare() was given. in and out may be the same buffers.
    template <class T>
    void process(const T* const* in, T* const* out, int frames) noexcept;

    [[nodiscard]] static constexpr int latencySamples() noexcept { return 0; }
    [[nodiscard]] int channels() const noexcept { return channels_; }

    // ---- test taps (what the engine really uses right now) ----
    [[nodiscard]] double cutoffInUse() const noexcept { return cutoff_.value(); }
    [[nodiscard]] double thresholdInUse() const noexcept { return threshold_.value(); }
    [[nodiscard]] double balanceDb(int ch) const noexcept { return balance_[static_cast<std::size_t>(ch)]; }   // d, highs vs whole
    [[nodiscard]] double reductionDb() const noexcept { return rs_; }
    [[nodiscard]] double matchGain() const noexcept { return match_.value(); }
    void setListeningTap(float* tap) noexcept { tap_ = tap; }   // channel 0 of the listening copy, one float per frame

private:
    double wantedReduction(std::size_t c, double x, double t) noexcept;

    ParamValues values_;
    Telemetry*  telemetry_ = nullptr;
    float*      tap_       = nullptr;
    double      fs_        = 48000.0;
    int         channels_  = 2;

    Glide input_, output_, cutoff_, threshold_, mix_, width_, match_;
    std::array<Glide, 2> pan_;
    Fade  listen_, bypass_;

    // detector
    std::array<HighPass, 2> hp_;
    std::array<double, 2>   pf_{}, ph_{}, balance_{-200.0, -200.0};
    double coefFc_ = -1.0, g_ = 0.0, d_ = 1.0;
    double aRms_ = 1.0, aAttack_ = 1.0, aRelease_ = 1.0;
    double rs_ = 0.0;

    // match
    double aGate_ = 1.0, aMatch_ = 1.0;
    double shortIn_ = 0.0, shortOut_ = 0.0, slowIn_ = 0.0, slowOut_ = 0.0;
};

} // namespace hsc
