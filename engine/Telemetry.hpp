#pragma once
// =============================================================================
//  What the audio thread tells the screen. Fixed size, no locks, no waiting.
//    MeterMailbox  peaks, energy, largest reduction: folded together until the screen
//                  takes them, so nothing short is ever missed.
//    SpectrumRing  the last 65536 samples of both signals; old ones are overwritten.
//  One audio thread writes, one screen thread reads.
// =============================================================================
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace hsc {

struct MeterPacket {
    std::array<double, 2> inPeak{}, outPeak{};      // largest absolute sample
    std::array<double, 2> inEnergy{}, outEnergy{};  // sum of squares
    double        gain    = 1.0;                    // smallest applied gain after Mix (1 = nothing reduced)
    std::uint64_t samples = 0;

    void fold(const MeterPacket& o) noexcept {
        for (std::size_t c = 0; c < 2; ++c) {
            inPeak[c]  = std::max(inPeak[c], o.inPeak[c]);
            outPeak[c] = std::max(outPeak[c], o.outPeak[c]);
            inEnergy[c] += o.inEnergy[c];
            outEnergy[c] += o.outEnergy[c];
        }
        gain = std::min(gain, o.gain);
        samples += o.samples;
    }
};

class MeterMailbox {
public:
    void push(const MeterPacket& p) noexcept {          // audio thread
        if (drop_.exchange(false, std::memory_order_acq_rel)) pending_ = {};
        pending_.fold(p);
        if (full_.load(std::memory_order_acquire)) return;
        slot_ = pending_;
        pending_ = {};
        full_.store(true, std::memory_order_release);
    }
    [[nodiscard]] bool take(MeterPacket& out) noexcept {   // screen thread
        if (!full_.load(std::memory_order_acquire)) return false;
        out = slot_;
        full_.store(false, std::memory_order_release);
        return true;
    }

    // The screen has just opened: forget what piled up while nobody was looking.
    void forget() noexcept {                             // screen thread
        MeterPacket old;
        drop_.store(true, std::memory_order_release);
        (void)take(old);
    }

private:
    MeterPacket       pending_;
    MeterPacket       slot_;
    std::atomic<bool> full_{false}, drop_{false};
};

class SpectrumRing {
public:
    static constexpr std::size_t kSize = 65536;

    void push(float in, float out) noexcept {           // audio thread
        const std::uint64_t w = write_.load(std::memory_order_relaxed);
        in_[w & (kSize - 1)].store(in, std::memory_order_relaxed);
        out_[w & (kSize - 1)].store(out, std::memory_order_relaxed);
        write_.store(w + 1, std::memory_order_release);
    }
    [[nodiscard]] std::uint64_t written() const noexcept { return write_.load(std::memory_order_acquire); }
    // Copies `n` samples ending at absolute position `end`. False if they were overwritten meanwhile.
    [[nodiscard]] bool read(std::uint64_t end, std::size_t n, float* in, float* out) const noexcept {
        if (end < n || n > kSize) return false;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t k = (end - n + i) & (kSize - 1);
            in[i]  = in_[k].load(std::memory_order_relaxed);
            out[i] = out_[k].load(std::memory_order_relaxed);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        return write_.load(std::memory_order_relaxed) + 1 <= end - n + kSize;
    }

private:
    std::array<std::atomic<float>, kSize> in_{}, out_{};
    std::atomic<std::uint64_t>            write_{0};
};

struct Telemetry {
    MeterMailbox        meters;
    SpectrumRing        spectrum;
    std::atomic<double> sampleRate{48000.0};
    std::atomic<int>    channels{2};
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<double>::is_always_lock_free);
};

} // namespace hsc
