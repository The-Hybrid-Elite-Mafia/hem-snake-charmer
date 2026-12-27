#pragma once
// Knob values shared between the screen thread and the audio thread. No locks.
#include "Params.hpp"

#include <array>
#include <atomic>

namespace hsc {

class SharedParams {
public:
    SharedParams() noexcept { storeAll(ParamValues{}); }

    // Screen / host thread: change values, the audio thread picks them up at its next block.
    void store(ParamId id, double plain) noexcept {
        publish(id, plain);
        changed_.store(true, std::memory_order_release);
    }
    void storeAll(const ParamValues& p) noexcept {
        for (std::size_t i = 0; i < kParamCount; ++i) v_[i].store(clampToGrid(kParams[i], p.v[i]), std::memory_order_relaxed);
        changed_.store(true, std::memory_order_release);
    }
    // Any thread.
    [[nodiscard]] ParamValues load() const noexcept {
        ParamValues p;
        for (std::size_t i = 0; i < kParamCount; ++i) p.v[i] = v_[i].load(std::memory_order_relaxed);
        return p;
    }
    [[nodiscard]] double get(ParamId id) const noexcept { return v_[static_cast<std::size_t>(indexOf(id))].load(std::memory_order_relaxed); }

    // Audio thread.
    [[nodiscard]] bool takeChanges(ParamValues& out) noexcept {
        if (!changed_.exchange(false, std::memory_order_acq_rel)) return false;
        out = load();
        return true;
    }
    void publish(ParamId id, double plain) noexcept {   // the engine already has it (automation); keep the copy current
        v_[static_cast<std::size_t>(indexOf(id))].store(clampToGrid(info(id), plain), std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<double>, kParamCount> v_{};
    std::atomic<bool>                            changed_{true};
};

} // namespace hsc
