#include "Params.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace hsc {
namespace {

constexpr std::string_view kMagic = "HEM-SNAKE-CHARMER";

// Locale-proof number text: a host that switches Windows to decimal commas can't break a saved song.
std::string exact(double v) {
    char b[64];
    const auto r = std::to_chars(b, b + sizeof b, v);
    return std::string(b, r.ptr);
}
std::string fixed(double v, int decimals) {
    char b[64];
    if (std::fabs(v) < 0.5 * std::pow(10.0, -decimals)) v = 0.0;   // no "-0.0"
    const auto r = std::to_chars(b, b + sizeof b, v, std::chars_format::fixed, decimals);
    return std::string(b, r.ptr);
}
std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

} // namespace

double clampToGrid(const ParamInfo& p, double v) noexcept {
    if (std::isnan(v)) return p.start;
    if (p.taper == Taper::Switch) return v >= 0.5 ? 1.0 : 0.0;
    v = std::clamp(v, p.min, p.max);
    const double grid = std::round(1.0 / p.step);
    return std::clamp(std::round(v * grid) / grid, p.min, p.max);
}

double toPlain(const ParamInfo& p, double n) noexcept {
    if (std::isnan(n)) return p.start;
    n = std::clamp(n, 0.0, 1.0);
    if (p.taper == Taper::Log) return clampToGrid(p, p.min * std::pow(p.max / p.min, n));
    return clampToGrid(p, p.min + (p.max - p.min) * n);
}

double toNormalized(const ParamInfo& p, double v) noexcept {
    v = clampToGrid(p, v);
    if (p.taper == Taper::Log) return std::clamp(std::log(v / p.min) / std::log(p.max / p.min), 0.0, 1.0);
    return std::clamp((v - p.min) / (p.max - p.min), 0.0, 1.0);
}

std::string formatValue(const ParamInfo& p, double v) {
    if (p.taper == Taper::Switch) return v >= 0.5 ? "On" : "Off";
    switch (p.id) {
    case ParamId::Cutoff:
        return v < 999.5 ? fixed(v, 0) + " Hz" : fixed(v / 1000.0, 2) + " kHz";
    case ParamId::Pan: {
        const std::string n = fixed(std::fabs(v), 0);
        if (n == "0") return "C";
        return n + (v < 0 ? " L" : " R");
    }
    case ParamId::Width: {
        const std::string n = fixed(v, 0);
        return v > 0 && n != "0" ? "+" + n : n;
    }
    case ParamId::Mix:
        return fixed(v, 0) + " %";
    default: {
        const std::string n = fixed(v, 1);
        return (v > 0 && n != "0.0" ? "+" + n : n) + " dB";
    }
    }
}

std::optional<double> parseValue(const ParamInfo& p, std::string_view text) {
    std::string s;
    for (char c : trim(text)) s.push_back(c == ',' ? '.' : (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c);
    if (s.empty()) return std::nullopt;
    if (p.taper == Taper::Switch) {
        if (s == "on" || s == "1") return 1.0;
        if (s == "off" || s == "0") return 0.0;
        return std::nullopt;
    }
    if (p.id == ParamId::Pan && (s == "c" || s == "center")) return 0.0;
    std::string_view t = s;
    bool left = false;
    if (p.id == ParamId::Pan && (t.front() == 'l' || t.front() == 'r')) { left = t.front() == 'l'; t = trim(t.substr(1)); }
    if (!t.empty() && t.front() == '+') t.remove_prefix(1);
    double v = 0;
    const auto r = std::from_chars(t.data(), t.data() + t.size(), v);
    if (r.ec != std::errc{} || !std::isfinite(v)) return std::nullopt;
    const std::string_view rest = trim(t.substr(static_cast<std::size_t>(r.ptr - t.data())));
    if (p.id == ParamId::Cutoff) {
        if (rest == "k" || rest == "khz") v *= 1000.0;
        else if (rest.empty() && v < 20.0) v *= 1000.0;   // "2.5" means 2.5 kHz
        else if (!rest.empty() && rest != "hz") return std::nullopt;
    } else if (p.id == ParamId::Pan) {
        if (rest == "l" || rest == "left") left = true;
        else if (!rest.empty() && rest != "r" && rest != "right" && rest != "%") return std::nullopt;
        if (left) v = -std::fabs(v);
    } else if (!rest.empty() && rest != "db" && rest != "%") {
        return std::nullopt;
    }
    return clampToGrid(p, v);
}

std::string saveState(const ParamValues& values) {
    std::string out(kMagic);
    out += "\nversion=" + std::to_string(kStateVersion) + "\n";
    for (std::size_t i = 0; i < kParamCount; ++i) out += std::string(kParams[i].key) + "=" + exact(values.v[i]) + "\n";
    return out;
}

std::optional<ParamValues> loadState(std::string_view text) {
    if (text.substr(0, kMagic.size()) != kMagic) return std::nullopt;
    text.remove_prefix(kMagic.size());
    if (text.empty() || (text.front() != '\n' && text.front() != '\r')) return std::nullopt;
    ParamValues out;
    bool version = false;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        const std::string_view line = trim(text.substr(0, nl));
        text.remove_prefix(nl == std::string_view::npos ? text.size() : nl + 1);
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = line.substr(0, eq), val = line.substr(eq + 1);
        double v = 0;
        if (std::from_chars(val.data(), val.data() + val.size(), v).ec != std::errc{}) continue;
        if (key == "version") { version = v >= 1.0; continue; }
        for (std::size_t i = 0; i < kParamCount; ++i)
            if (key == kParams[i].key) out.v[i] = clampToGrid(kParams[i], v);
    }
    if (!version) return std::nullopt;
    return out;
}

} // namespace hsc
