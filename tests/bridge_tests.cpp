// The Windows-input bridge: two clocks that disagree must never click, run away or stop.
#include "Harness.hpp"
#include "InputBridge.hpp"

#include <cmath>
#include <memory>
#include <vector>

using namespace test;

static void run(const char* name, double ratio, std::size_t inBlock, std::size_t outBlock, double seconds) {
    auto b = std::make_unique<hsc::InputBridge>();
    const double w = 2 * 3.14159265358979 * 440 / 48000;
    double made = 0, phase = 0, biggest = 0, prev = 0, loud = 0;
    std::size_t sent = 0, silent = 0, total = 0;
    std::vector<float> l(outBlock), r(outBlock);
    for (std::size_t t = 0; t < static_cast<std::size_t>(seconds * 48000); t += outBlock) {
        made += static_cast<double>(outBlock) * ratio;
        while (static_cast<double>(sent + inBlock) <= made) {
            for (std::size_t i = 0; i < inBlock; ++i, phase += w) { const auto s = static_cast<float>(0.5 * std::sin(phase)); b->push({s, s}); }
            sent += inBlock;
        }
        b->pull(l.data(), r.data(), outBlock);
        for (float s : l) {
            biggest = std::max(biggest, std::fabs(s - prev));
            prev = s;
            loud = std::max(loud, static_cast<double>(std::fabs(s)));
            if (++total > 9600 && s == 0.0f) ++silent;
        }
    }
    const double clean = 2 * 0.5 * std::sin(w / 2);
    check(biggest < clean * 1.35 && loud > 0.49 && loud < 0.51 && silent < total / 200, "%s: biggest jump %.4f (clean tone %.4f), %.3f %% silent after start", name, biggest, clean, 100.0 * static_cast<double>(silent) / static_cast<double>(total));
}

int main() {
    section("Windows input bridge");
    run("same clock", 1.0, 480, 480, 20);
    run("uneven blocks", 1.0, 480, 441, 20);
    run("microphone 0.1 % fast", 1.001, 480, 480, 120);
    run("microphone 0.1 % slow", 0.999, 480, 480, 120);
    return summary("BRIDGE");
}
