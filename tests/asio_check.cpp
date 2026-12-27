// Compares what the standalone sent to the test ASIO driver with the same engine run offline on the same input.
// usage: asio_check <folder with in.raw, out.raw> <settings.txt the app used>
#include "Engine.hpp"
#include "Harness.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

using namespace test;

static std::vector<std::int32_t> raw(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return {};
    std::vector<std::int32_t> v(static_cast<std::size_t>(f.tellg()) / 4);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(v.size() * 4));
    return v;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    section("The standalone plays through ASIO");
    const auto in = raw(std::filesystem::path(argv[1]) / "in.raw"), out = raw(std::filesystem::path(argv[1]) / "out.raw");
    std::ifstream f(argv[2], std::ios::binary);
    std::stringstream text;
    text << f.rdbuf();
    const auto knobs = hsc::loadState(text.str());
    if (!check(in.size() == out.size() && in.size() > 48000 * 2 * 2 && knobs, "recorded %.1f s in and out, knob settings read", static_cast<double>(in.size()) / 96000)) return summary("ASIO");
    hsc::Engine e;
    e.setParams(*knobs);
    e.prepare(48000, 2);
    double worst = 0, energyIn = 0, energyOut = 0;
    for (std::size_t i = 0; i < in.size(); i += 2) {
        float l = static_cast<float>(in[i] / 2147483648.0), r = static_cast<float>(in[i + 1] / 2147483648.0);
        float* io[2] = {&l, &r};
        e.process<float>(io, io, 1);
        worst = std::max({worst, std::fabs(l - out[i] / 2147483648.0), std::fabs(r - out[i + 1] / 2147483648.0)});
        energyIn += std::pow(in[i] / 2147483648.0, 2);
        energyOut += std::pow(out[i] / 2147483648.0, 2);
    }
    check(worst < 1e-6, "every sample the driver received equals the engine run offline, worst difference %.1e", worst);
    check(energyOut > 0.05 * energyIn && energyOut < 0.95 * energyIn, "and it really was processed: level changed by %.2f dB", 10 * std::log10(energyOut / energyIn));
    return summary("ASIO");
}
