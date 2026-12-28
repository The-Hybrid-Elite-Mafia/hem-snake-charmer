#pragma once
// =============================================================================
//  The last seconds of the real sound as a landscape: frequency across, time in depth.
//    kept  level of the output at that frequency and moment
//    cut   dB the plugin took off there; kept + cut is the top of the orange
//  Every value comes from the audio thread's own record. Silence is flat.
//  Screen thread only.
// =============================================================================
#include "Tap.hpp"

#include "hybrid/fx/Fft.hpp"

#include <complex>
#include <cstdint>
#include <vector>

namespace hsc {

class Landscape {
public:
    static constexpr int    kCols = 384, kRows = 256;        // columns from 20 Hz to 20 kHz; rows remembered (a power of two)
    static constexpr double kRowsPerS = 48.0;                // OUR CHOICE  one row of the landscape every 1/48 s
    static constexpr double kFloorDb = -66.0, kTopDb = 0.0;  // OUR CHOICE  flat ground, full height (a full-scale sine)
    static constexpr double kCurve = 1.9;                    // OUR CHOICE  lifts loud peaks out of the ground

    Landscape();
    void update(double seconds, const Telemetry3D* t);

    [[nodiscard]] std::int64_t newest() const noexcept { return newest_; }        // number of the newest row
    [[nodiscard]] double       now() const noexcept { return now_; }              // the moment at the sharp line, in rows
    [[nodiscard]] bool         flat() const noexcept { return newest_ - lastSound_ > 130; }
    [[nodiscard]] const float* row(std::int64_t r) const noexcept { return &height_[index(r) * 2 * kCols]; }   // heights 0..1: kept, top, kept, top...
    [[nodiscard]] double keptDb(std::int64_t r, int col) const noexcept { return keptDb_[index(r) * kCols + static_cast<std::size_t>(col)]; }
    [[nodiscard]] double cutDb(std::int64_t r, int col) const noexcept { return cutDb_[index(r) * kCols + static_cast<std::size_t>(col)]; }
    [[nodiscard]] double secondsOf(std::int64_t r) const noexcept;               // where in the sound that row was measured

    [[nodiscard]] static double columnHz(double col) noexcept;
    [[nodiscard]] static double hzColumn(double hz) noexcept;
    [[nodiscard]] static double height(double db) noexcept;                       // 0..1

private:
    struct Spectrum {   // one window length; three real signals through two transforms
        int n = 0;
        double scale = 1;
        hc::fx::Fft fft;
        std::vector<float> window;
        std::vector<std::complex<float>> z;
        std::vector<double> in, kept, out;    // power per bin
        void prepare(int size);
        void run(const float* in, const float* kept, const float* out);
    };
    static std::size_t index(std::int64_t r) noexcept { return static_cast<std::size_t>(r & (kRows - 1)); }
    void configure(double sampleRate);
    void measure(const Telemetry3D& t, std::uint64_t centre);
    void silence();

    double fs_ = 0;
    const Telemetry3D* last_ = nullptr;
    int    hop_ = 1000;
    Spectrum low_, high_;                                     // long window for the lows, short one for the esses
    std::vector<float> x_, y_, k_;
    std::uint64_t next_ = 0;                                  // centre of the next row, in samples
    std::int64_t  newest_ = 0, lastSound_ = -kRows * 4;
    double now_ = 0, quiet_ = 0, owed_ = 0;
    std::vector<float>  height_, keptDb_, cutDb_;
    std::vector<double> centre_;
};

} // namespace hsc
