#pragma once
// =============================================================================
//  The ten controls you can set. IDs never change: old songs and automation depend on them.
//  (The other eleven items on the panel are displays; see Telemetry.hpp.)
// =============================================================================
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace hsc {

enum class ParamId : unsigned {
    Cutoff = 1, Threshold = 3, Listen = 5, Input = 18, Output = 19,
    Bypass = 26, Match = 27, Pan = 28, Width = 29, Mix = 30,
};

enum class Taper : unsigned char { Linear, Log, Switch };

struct ParamInfo {
    ParamId     id;
    const char* key;      // in saved songs: never change
    const char* name;     // on screen and in the host
    const char* unit;
    double      min, max, start;
    double      step;     // values are kept on this grid, so 0 dB is exactly 0 dB
    Taper       taper;
};

inline constexpr std::size_t kParamCount = 10;
inline constexpr std::array<ParamInfo, kParamCount> kParams{{
    {ParamId::Cutoff,    "cutoff",    "Cutoff",    "Hz", 800.0, 8000.0, 2500.0, 1e-3, Taper::Log},
    {ParamId::Threshold, "threshold", "Threshold", "dB", -20.0, 0.0,    0.0,    1e-4, Taper::Linear},
    {ParamId::Listen,    "listen",    "Listen",    "",   0.0,   1.0,    0.0,    1.0,  Taper::Switch},
    {ParamId::Input,     "input",     "Input",     "dB", -60.0, 10.0,   0.0,    1e-4, Taper::Linear},
    {ParamId::Output,    "output",    "Output",    "dB", -60.0, 10.0,   0.0,    1e-4, Taper::Linear},
    {ParamId::Bypass,    "bypass",    "Bypass",    "",   0.0,   1.0,    0.0,    1.0,  Taper::Switch},
    {ParamId::Match,     "match",     "Match",     "",   0.0,   1.0,    0.0,    1.0,  Taper::Switch},
    {ParamId::Pan,       "pan",       "Pan",       "",   -100.0, 100.0, 0.0,    1e-4, Taper::Linear},
    {ParamId::Width,     "width",     "Width",     "",   -100.0, 100.0, 0.0,    1e-4, Taper::Linear},
    {ParamId::Mix,       "mix",       "Mix",       "%",  0.0,   100.0,  100.0,  1e-4, Taper::Linear},
}};

[[nodiscard]] constexpr int indexOf(ParamId id) noexcept {
    for (std::size_t i = 0; i < kParamCount; ++i)
        if (kParams[i].id == id) return static_cast<int>(i);
    return -1;
}
[[nodiscard]] constexpr const ParamInfo& info(ParamId id) noexcept { return kParams[static_cast<std::size_t>(indexOf(id))]; }

[[nodiscard]] double clampToGrid(const ParamInfo& p, double plain) noexcept;   // NaN gives the start value
[[nodiscard]] double toPlain(const ParamInfo& p, double normalized) noexcept;
[[nodiscard]] double toNormalized(const ParamInfo& p, double plain) noexcept;
[[nodiscard]] std::string formatValue(const ParamInfo& p, double plain);
// Understands "2.5k", "2500", "-6 dB", "30 L", "C", "on" ... Values outside the range go to its end.
[[nodiscard]] std::optional<double> parseValue(const ParamInfo& p, std::string_view text);

// All ten values, in kParams order.
struct ParamValues {
    std::array<double, kParamCount> v{};
    ParamValues() noexcept { for (std::size_t i = 0; i < kParamCount; ++i) v[i] = kParams[i].start; }
    [[nodiscard]] double get(ParamId id) const noexcept { return v[static_cast<std::size_t>(indexOf(id))]; }
    void set(ParamId id, double plain) noexcept { v[static_cast<std::size_t>(indexOf(id))] = clampToGrid(info(id), plain); }
    bool operator==(const ParamValues&) const = default;
};

// Saved form (inside the song, and the standalone's settings file). Text, versioned, exact.
inline constexpr int kStateVersion = 1;
[[nodiscard]] std::string saveState(const ParamValues& values);
// nullopt if it isn't ours. A control missing from an older save gets its start value; unknown lines are skipped.
[[nodiscard]] std::optional<ParamValues> loadState(std::string_view text);

} // namespace hsc
