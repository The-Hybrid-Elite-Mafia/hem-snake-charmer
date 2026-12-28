#pragma once
// =============================================================================
//  HEM Snake Charmer 3D: the same engine, untouched, plus an exact record of how much
//  it turned the sound down at every moment, for the 3D screen.
//  The engine is run in pieces of at most 32 samples and its own meter message is read
//  after each piece. The sound is bit for bit what the engine alone would give.
//  Audio thread: no allocation, no lock, no waiting.
// =============================================================================
#include "Engine.hpp"
#include "Telemetry.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace hsc {

// The gain really applied (after Mix), smallest one in each 32 samples, by position in the sound.
class GainRing {
public:
    static constexpr std::uint64_t kStep = 32, kSize = SpectrumRing::kSize / kStep;
    void put(std::uint64_t step, float g) noexcept { v_[step & (kSize - 1)].store(g, std::memory_order_relaxed); }
    [[nodiscard]] float get(std::uint64_t step) const noexcept { return v_[step & (kSize - 1)].load(std::memory_order_relaxed); }

private:
    std::array<std::atomic<float>, kSize> v_{};
};

struct Telemetry3D : Telemetry {   // `meters` is for the level meters, as in the original
    Telemetry tap;                 // what the engine writes: both signals, and the message read after each piece
    GainRing  gains;
};

class TappedEngine {
public:
    void prepare(double sampleRate, int channels) {
        engine_.prepare(sampleRate, channels);
        setTelemetry(t_);
    }
    void reset() noexcept { engine_.reset(); }
    void setParam(ParamId id, double plain) noexcept { engine_.setParam(id, plain); }
    void setParams(const ParamValues& v) noexcept { engine_.setParams(v); }
    [[nodiscard]] const ParamValues& params() const noexcept { return engine_.params(); }
    [[nodiscard]] int channels() const noexcept { return engine_.channels(); }
    [[nodiscard]] static constexpr int latencySamples() noexcept { return Engine::latencySamples(); }
    void setTelemetry(Telemetry3D* t) noexcept {
        t_ = t;
        engine_.setTelemetry(t ? &t->tap : nullptr);
        if (!t) return;
        t->sampleRate.store(t->tap.sampleRate.load(std::memory_order_relaxed), std::memory_order_relaxed);
        t->channels.store(t->tap.channels.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    template <class T>
    void process(const T* const* in, T* const* out, int frames) noexcept {
        if (!t_) { engine_.process(in, out, frames); return; }
        MeterPacket all;
        const int nch = engine_.channels();
        for (int pos = 0; pos < frames;) {
            const std::uint64_t at = t_->tap.spectrum.written();
            const int room = static_cast<int>(GainRing::kStep - at % GainRing::kStep), n = std::min(room, frames - pos);
            const T* i[2]{};
            T*       o[2]{};
            for (int c = 0; c < nch; ++c) { i[c] = in[c] + pos; o[c] = out[c] + pos; }
            engine_.process(i, o, n);
            MeterPacket p;
            if (t_->tap.meters.take(p)) {
                lowest_ = at % GainRing::kStep ? std::min(lowest_, p.gain) : p.gain;
                t_->gains.put(at / GainRing::kStep, static_cast<float>(lowest_));
                all.fold(p);
            }
            pos += n;
        }
        if (frames > 0) t_->meters.push(all);
    }

private:
    Engine       engine_;
    Telemetry3D* t_      = nullptr;
    double       lowest_ = 1.0;
};

} // namespace hsc
