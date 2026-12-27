#pragma once
// =============================================================================
//  Carries microphone audio from the Windows capture thread to the playback thread.
//  Their two clocks are never quite the same: when too much piles up the extra is skipped, when it
//  runs dry it waits until there is enough again. Both joins are faded, never clicked. No locks.
// =============================================================================
#include "hybrid/core/SpscRing.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace hsc {

class InputBridge {
public:
    struct Frame { float l = 0, r = 0; };
    static constexpr std::size_t kCushion = 480, kSlack = 4800;   // 10 ms kept ready; more than 100 ms extra is skipped
    static constexpr float kFade = 1.0f / 240.0f;                 // 5 ms

    void push(Frame f) noexcept { (void)ring_.tryPush(f); }       // capture thread; full = playback has stopped

    void pull(float* l, float* r, std::size_t n) noexcept {       // playback thread
        std::size_t have = ring_.sizeApprox();
        if (!running_ && have >= n + kCushion) running_ = true;
        if (running_ && have > n + kCushion + kSlack) skip_ = true;
        for (std::size_t i = 0; i < n; ++i) {
            if (running_ && !skip_) {
                Frame f;
                if (ring_.tryPop(f)) {
                    gain_ = std::min(1.0f, gain_ + kFade);
                    last_ = f;
                } else {
                    running_ = false;
                }
            }
            if (!running_ || skip_) {                              // fade the last sound out
                gain_ = std::max(0.0f, gain_ - kFade);
                if (skip_ && gain_ == 0.0f) {
                    Frame f;
                    have = ring_.sizeApprox();
                    while (have > n + kCushion && ring_.tryPop(f)) --have;
                    skip_ = false;
                }
            }
            l[i] = last_.l * gain_;
            r[i] = last_.r * gain_;
        }
    }
    void clear() noexcept {                                        // both threads stopped
        Frame f;
        while (ring_.tryPop(f)) {}
        running_ = skip_ = false;
        gain_ = 0;
        last_ = {};
    }

private:
    hc::core::SpscRing<Frame, 32768> ring_;
    bool  running_ = false, skip_ = false;
    float gain_ = 0;
    Frame last_;
};

} // namespace hsc
