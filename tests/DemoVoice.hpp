#pragma once
// A made-up singing voice with esses, for pictures of the running panel. Not a recording.
#include "Engine.hpp"
#include "Panel.hpp"

#include <cmath>
#include <vector>

namespace demo {

struct Host final : hsc::PanelHost {
    hsc::ParamValues v;
    hsc::Telemetry*  t = nullptr;
    bool             alone = false;
    double normalized(hsc::ParamId i) const override { return hsc::toNormalized(hsc::info(i), v.get(i)); }
    void beginEdit(hsc::ParamId) override {}
    void setNormalized(hsc::ParamId i, double n) override { v.set(i, hsc::toPlain(hsc::info(i), n)); }
    void endEdit(hsc::ParamId) override {}
    hsc::Telemetry* telemetry() override { return t; }
    bool standalone() const override { return alone; }
    std::string audioStatus() const override { return "ASIO: Example driver, 48 kHz"; }
};

inline void sing(hsc::Engine& e, hsc::Panel& p, double seconds = 2.933) {
    constexpr int kBlock = 800;
    std::vector<float> l(kBlock), r(kBlock);
    unsigned s = 77;
    double last = 0, hp = 0;
    for (int b = 0; b < static_cast<int>(seconds * 60); ++b) {
        for (int i = 0; i < kBlock; ++i) {
            const double t = (b * kBlock + i) / 48000.0, f0 = 175 + 6 * std::sin(t * 30);
            double v = 0;
            for (int k = 1; k < 50; ++k)
                v += std::sin(6.28318530718 * f0 * k * t + k) * std::pow(k, -1.1) * (1 + 3 * std::exp(-std::pow((k * f0 - 650) / 200, 2)) + 2 * std::exp(-std::pow((k * f0 - 2300) / 300, 2)));
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            const double n = s / 2147483648.0 - 1;
            hp = 0.5 * (hp + n - last);
            last = n;
            const bool ess = std::fmod(t + 0.02, 0.6) > 0.42;
            const double x = 0.07 * (ess ? 0.25 : 1) * v + (ess ? 0.42 : 0.012) * hp;
            l[static_cast<std::size_t>(i)] = static_cast<float>(x);
            r[static_cast<std::size_t>(i)] = static_cast<float>(x * 0.85 + 0.01 * n);
        }
        float* io[2] = {l.data(), r.data()};
        e.process<float>(io, io, kBlock);
        p.update(kBlock / 48000.0);
    }
}

} // namespace demo
