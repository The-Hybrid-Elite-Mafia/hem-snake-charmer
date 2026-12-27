#pragma once
// =============================================================================
//  Screen side of the meters and the spectrum: fall, averaging, holds, FFT.
//  Runs on the screen thread only.
// =============================================================================
#include "Telemetry.hpp"
#include "Tuning.hpp"

#include "hybrid/fx/Fft.hpp"

#include <array>
#include <complex>
#include <string>
#include <vector>

namespace hsc {

[[nodiscard]] double gainToDb(double g) noexcept;                 // never below kMeterBottomDb
[[nodiscard]] std::string meterText(double db);                    // "-12.3", or "<-72" at the bottom of the scale

struct LevelMeter {
    double peakDb = tuning::kMeterBottomDb;   // falling peak (the bar)
    double holdDb = tuning::kMeterBottomDb;   // hold line, and the peak number
    double rmsDb  = tuning::kMeterBottomDb;
    bool   clip   = false;

    void update(double dt, double peak, double energy, double samples, double sampleRate) noexcept;

private:
    double meanSquare_ = 0.0, holdLeft_ = 0.0, clipLeft_ = 0.0;
};

class MeterBoard {
public:
    std::array<LevelMeter, 2> in, out;
    double reductionDb = 0.0;                 // both the reduction meter and its number
    int    channels    = 2;

    void update(double dt, Telemetry* t) noexcept;   // t may be null: everything falls to the bottom

    // Numbers under the meters: the louder channel.
    [[nodiscard]] double inPeak() const noexcept { return loudest(in, &LevelMeter::holdDb); }
    [[nodiscard]] double inRms() const noexcept { return loudest(in, &LevelMeter::rmsDb); }
    [[nodiscard]] double outPeak() const noexcept { return loudest(out, &LevelMeter::holdDb); }
    [[nodiscard]] double outRms() const noexcept { return loudest(out, &LevelMeter::rmsDb); }

private:
    [[nodiscard]] double loudest(const std::array<LevelMeter, 2>& m, double LevelMeter::* f) const noexcept {
        return channels == 2 ? std::max(m[0].*f, m[1].*f) : m[0].*f;
    }
    Telemetry* last_ = nullptr;
    double quiet_ = 0.0;   // seconds since the audio thread last sent anything
};

class SpectrumView {
public:
    void update(double dt, const Telemetry* t);
    [[nodiscard]] int    size() const noexcept { return n_; }
    [[nodiscard]] double binHz() const noexcept { return fs_ / n_; }
    [[nodiscard]] double incomingDb(int bin) const noexcept { return db(in_, bin); }
    [[nodiscard]] double processedDb(int bin) const noexcept { return db(out_, bin); }
    // Highest level between two frequencies (between two bins: a straight line), for drawing.
    [[nodiscard]] double incomingDb(double f0, double f1) const noexcept { return range(in_, f0, f1); }
    [[nodiscard]] double processedDb(double f0, double f1) const noexcept { return range(out_, f0, f1); }

private:
    void configure(double sampleRate);
    void frame(const Telemetry& t, std::uint64_t end);
    [[nodiscard]] double db(const std::vector<double>& p, int bin) const noexcept;
    [[nodiscard]] double range(const std::vector<double>& p, double f0, double f1) const noexcept;

    double fs_ = 0.0;
    int    n_  = tuning::kFftSize48k;
    double fall_ = 1.0, windowSum_ = 1.0, quiet_ = 0.0;
    std::uint64_t next_ = 0;
    const Telemetry* last_ = nullptr;
    hc::fx::Fft fft_;
    std::vector<float> window_, a_, b_;
    std::vector<std::complex<float>> z_;
    std::vector<double> in_, out_;   // smoothed power per bin
};

} // namespace hsc
