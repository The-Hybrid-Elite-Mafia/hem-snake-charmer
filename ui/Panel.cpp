#include "Panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace hsc {

using hc::ui::Align;
using hc::ui::Blend;
using hc::ui::Renderer;
using hc::ui::Rgba;
using hc::ui::TextFx;
using hc::ui::TextStyle;
using hc::ui::rgb8;

namespace {

// ---- the two lights, and the metals ---------------------------------------------------------
constexpr Rgba kCyan = rgb8(0x19CDF2), kAmber = rgb8(0xFF9F1C);
constexpr Rgba kOff = rgb8(0x1B2024), kText = rgb8(0xE6EAED), kDim = rgb8(0xA3ABB2), kInk = rgb8(0x07090B);
constexpr float kPi = std::numbers::pi_v<float>;

// ---- layout -----------------------------------------------------------------------------------
constexpr Rect kHeader{44, 40, 2112, 112};
constexpr Rect kInPanel{44, 172, 292, 968}, kOutPanel{1864, 172, 292, 968};
constexpr Rect kScreen{356, 172, 1488, 476};
constexpr Rect kPlot{434, 218, 1384, 372};
constexpr Rect kStrip{356, 666, 1488, 122};
constexpr Rect kDeck{356, 806, 1488, 334};
constexpr Rect kSnake{690, 690, 910, 50};
constexpr Rect kReductionBox{1640, 690, 178, 74};
constexpr float kKnobY = 968, kReadoutY = 1080, kReadoutH = 44;
constexpr float kMeterTop = 262, kMeterH = 490;
constexpr int   kMeterSegments = 52, kSnakeSegments = 40;
constexpr double kSnakeDb = 20.0;
constexpr float kSweep = 0.75f * kPi;     // knobs turn from -135 to +135 degrees
constexpr int   kRingSegments = 41;

enum class Ring { FromMin, FromMax, FromCenter };
struct Knob { ParamId id; float cx, r; Rgba light; Ring ring; };
constexpr std::array<Knob, 7> kKnobs{{
    {ParamId::Input,     190,  60, kAmber, Ring::FromMin},
    {ParamId::Cutoff,    528,  76, kCyan,  Ring::FromMin},
    {ParamId::Threshold, 832,  76, kAmber, Ring::FromMax},     // dark at 0 dB, where it does nothing
    {ParamId::Mix,       1316, 60, kAmber, Ring::FromMin},
    {ParamId::Width,     1524, 60, kCyan,  Ring::FromCenter},
    {ParamId::Pan,       1732, 60, kCyan,  Ring::FromCenter},
    {ParamId::Output,    2010, 60, kAmber, Ring::FromMin},
}};
struct Button { ParamId id; Rect box; Rgba light; };
constexpr std::array<Button, 3> kButtons{{
    {ParamId::Listen, {978, 922, 196, 92}, kCyan},
    {ParamId::Match,  {1712, 60, 200, 72}, kCyan},
    {ParamId::Bypass, {1932, 60, 200, 72}, kAmber},
}};
constexpr Rect kAudio{1492, 60, 200, 72};

const Knob* knob(ParamId id) { for (const Knob& k : kKnobs) if (k.id == id) return &k; return nullptr; }

std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); return s; }

// ---- shapes ---------------------------------------------------------------------------------------
struct Rng {
    std::uint32_t s;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float>(s & 0xFFFFFF) / 16777216.0f; }
};
Rgba mix(Rgba a, Rgba b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
Rgba grey(float v, float a = 1) { return {v * 0.96f, v * 0.99f, v * 1.03f, a}; }

void quad(Renderer& r, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Rgba a, Rgba b, Rgba c, Rgba d) {
    const float xs[4] = {x0, x1, x2, x3}, ys[4] = {y0, y1, y2, y3};
    const Rgba cs[4] = {a, b, c, d};
    r.colorQuad(xs, ys, cs);
}
void vertical(Renderer& r, Rect b, Rgba top, Rgba bottom) {
    quad(r, b.x, b.y, b.right(), b.y, b.right(), b.bottom(), b.x, b.bottom(), top, top, bottom, bottom);
}
void flat(Renderer& r, Rect b, Rgba c) { vertical(r, b, c, c); }
void tri(Renderer& r, float x0, float y0, float x1, float y1, float x2, float y2, Rgba c) { quad(r, x0, y0, x1, y1, x2, y2, x2, y2, c, c, c, c); }

// Brushed metal: a soft vertical sheen, then a hair-line per screen pixel, each with its own length and tone.
void brushed(Renderer& r, Rect b, Rgba top, Rgba bottom, std::uint32_t seed, float strength = 1.0f) {
    vertical(r, b, top, bottom);
    Rng g{seed};
    const float px = std::max(r.pixelSize(), 0.7f);
    for (float y = b.y; y < b.bottom(); y += px) {
        const float h = std::min(px, b.bottom() - y);
        for (int k = 0; k < 2; ++k) {
            const float len = b.w * (0.25f + 0.75f * g.next()), x0 = b.x + (b.w - len) * g.next(), mid = x0 + len * (0.3f + 0.4f * g.next());
            const float v = g.next();
            const Rgba c = v > 0.5f ? Rgba{1, 1, 1, (v - 0.5f) * 0.16f * strength} : Rgba{0, 0, 0, (0.5f - v) * 0.34f * strength};
            const Rgba e = c.withAlpha(0);
            quad(r, x0, y, mid, y, mid, y + h, x0, y + h, e, c, c, e);
            quad(r, mid, y, x0 + len, y, x0 + len, y + h, mid, y + h, c, e, e, c);
        }
    }
}

// A plate with cut corners.
void cut(Renderer& r, Rect b, float c, Rgba top, Rgba bottom) {
    const Rgba t2 = mix(top, bottom, c / b.h), b2 = mix(bottom, top, c / b.h);
    quad(r, b.x + c, b.y, b.right() - c, b.y, b.right(), b.y + c, b.x, b.y + c, top, top, t2, t2);
    quad(r, b.x, b.y + c, b.right(), b.y + c, b.right(), b.bottom() - c, b.x, b.bottom() - c, t2, t2, b2, b2);
    quad(r, b.x, b.bottom() - c, b.right(), b.bottom() - c, b.right() - c, b.bottom(), b.x + c, b.bottom(), b2, b2, bottom, bottom);
}

// Sunk panel of black glass with a thin machined edge: dark at the top, light at the bottom.
void sunk(Renderer& r, Rect b, float c, Rgba top, Rgba bottom) {
    cut(r, b.inset(-3), c + 1.5f, grey(0.03f), grey(0.42f));
    cut(r, b, c, top, bottom);
}

void screw(Renderer& r, float x, float y, float turn) {
    r.fillRound({x - 13, y - 13, 26, 26}, 13, grey(0.03f), Blend::Over);
    r.fillRound({x - 11, y - 11, 22, 22}, 11, grey(0.55f), Blend::Over);
    r.fillRound({x - 9.5f, y - 8.5f, 19, 18}, 9, grey(0.30f), Blend::Over);
    const float c = std::cos(turn) * 7, s = std::sin(turn) * 7;
    const float xs[2] = {x - c, x + c}, ys[2] = {y - s, y + s};
    r.polyline(xs, ys, 2, 3.2f, grey(0.04f));
}

void crown(Renderer& r, float cx, float cy, float w) {
    const Rgba lite = rgb8(0xFFE08A), gold = rgb8(0xE2AC35), deep = rgb8(0x8F5F12), dark = rgb8(0x3A2506);
    const float u = w / 100.0f;
    auto X = [&](float x) { return cx + x * u; };
    auto Y = [&](float y) { return cy + y * u; };
    // five points; each has a lit and a shaded facet
    constexpr std::array<std::array<float, 3>, 5> tips{{{-50, -20, 13}, {-26, -34, 12}, {0, -44, 14}, {26, -34, 12}, {50, -20, 13}}};
    constexpr std::array<float, 6> feet{-41, -25.5f, -9, 9, 25.5f, 41};
    for (std::size_t i = 0; i < 5; ++i) {
        const float tx = tips[i][0] * 0.94f, ty = tips[i][1];
        const float a = feet[i], b = feet[i + 1], m = 0.5f * (a + b);
        quad(r, X(tx), Y(ty), X(m), Y(20), X(a - 1), Y(20), X(a - 2), Y(4), lite, gold, gold, lite);
        quad(r, X(tx), Y(ty), X(b + 2), Y(4), X(b + 1), Y(20), X(m), Y(20), gold, deep, deep, gold);
    }
    quad(r, X(-42), Y(18), X(42), Y(18), X(39), Y(36), X(-39), Y(36), lite, gold, deep, gold);
    quad(r, X(-41), Y(20), X(41), Y(20), X(40.6f), Y(22), X(-40.6f), Y(22), dark, dark, dark, dark);
    quad(r, X(-39.6f), Y(32), X(39.6f), Y(32), X(39.2f), Y(34), X(-39.2f), Y(34), dark, dark, dark, dark);
    for (const auto& t : tips) {
        const float x = X(t[0] * 0.94f), y = Y(t[1] - 3), s = 5.6f * u;
        r.fillRound({x - s, y - s, 2 * s, 2 * s}, s, deep, Blend::Over);
        r.fillRound({x - s * 0.85f, y - s * 0.95f, 1.6f * s, 1.6f * s}, s, gold, Blend::Over);
        r.fillRound({x - s * 0.6f, y - s * 0.7f, 0.7f * s, 0.7f * s}, s, lite, Blend::Over);
    }
    for (int i = -2; i <= 2; ++i) {   // studs on the band
        const float x = X(static_cast<float>(i) * 15), y = Y(27), s = 3.6f * u;
        quad(r, x, y - s, x + s, y, x, y + s, x - s, y, lite, deep, dark, gold);
    }
}

// ---- controls -----------------------------------------------------------------------------------------
void knobBody(Renderer& r, float cx, float cy, float R, std::uint32_t seed) {
    auto disc = [&](float rad, Rgba c, float dy = 0) { r.fillRound({cx - rad, cy - rad + dy, 2 * rad, 2 * rad}, rad, c, Blend::Over); };
    disc(R * 1.40f, grey(0.42f), 2);          // machined edge of the well
    disc(R * 1.40f, grey(0.012f));
    for (int i = 0; i < kRingSegments; ++i) {
        const float a = -kSweep + 2 * kSweep * static_cast<float>(i) / (kRingSegments - 1);
        r.arc(cx, cy, R * 1.25f, R * 0.13f, a - 0.040f, a + 0.040f, kOff, false);
    }
    disc(R * 1.11f, {0, 0, 0, 0.8f}, 3);
    disc(R * 1.09f, grey(0.10f));
    // skirt with grip cuts
    constexpr int kCuts = 60;
    for (int i = 0; i < kCuts; ++i) {
        const float a0 = 2 * kPi * static_cast<float>(i) / kCuts, a1 = a0 + kPi / kCuts;
        const float lit = 0.20f + 0.26f * std::max(0.0f, -std::cos(a0 + 0.7f) * -1.0f);
        const float s0 = std::sin(a0), c0 = -std::cos(a0), s1 = std::sin(a1), c1 = -std::cos(a1);
        const Rgba o = grey(lit), n = grey(lit * 0.45f);
        quad(r, cx + s0 * R * 1.08f, cy + c0 * R * 1.08f, cx + s1 * R * 1.08f, cy + c1 * R * 1.08f, cx + s1 * R * 0.93f, cy + c1 * R * 0.93f,
             cx + s0 * R * 0.93f, cy + c0 * R * 0.93f, o, o, n, n);
    }
    disc(R * 0.95f, grey(0.02f));
    disc(R * 0.925f, grey(0.62f));
    // turned cap: the light falls in two opposite fans, as on real lathe-cut metal
    constexpr int kWedges = 128;
    auto shade = [](float a) {
        const float f = std::pow(std::fabs(std::cos(a + 0.55f)), 5.0f), f2 = std::pow(std::fabs(std::cos(a - 0.75f)), 14.0f);
        return 0.13f + 0.42f * f + 0.12f * f2;
    };
    const float cap = R * 0.90f;
    for (int i = 0; i < kWedges; ++i) {
        const float a0 = 2 * kPi * static_cast<float>(i) / kWedges, a1 = 2 * kPi * static_cast<float>(i + 1) / kWedges;
        const Rgba c0 = grey(shade(a0)), c1 = grey(shade(a1)), m = grey(0.25f);
        quad(r, cx, cy, cx + std::sin(a0) * cap, cy - std::cos(a0) * cap, cx + std::sin(a1) * cap, cy - std::cos(a1) * cap, cx, cy, m, c0, c1, m);
    }
    Rng g{seed};
    const float px = std::max(r.pixelSize(), 0.9f);
    for (float q = cap * 0.10f; q < cap; q += px * 1.4f) {
        const float v = g.next();
        r.arc(cx, cy, q, px, -kPi, kPi, v > 0.5f ? Rgba{1, 1, 1, (v - 0.5f) * 0.10f} : Rgba{0, 0, 0, (0.5f - v) * 0.30f}, false);
    }
}

void readout(Renderer& r, Rect b) { sunk(r, b, 8, grey(0.008f), grey(0.03f)); }

float meterX(bool output, int ch) { return (output ? kOutPanel.x : kInPanel.x) + (ch ? 186.0f : 44.0f); }
constexpr float kMeterW = 62;
float meterY(double db) {
    const double t = (std::clamp(db, tuning::kMeterBottomDb, tuning::kMeterTopDb) - tuning::kMeterBottomDb) / (tuning::kMeterTopDb - tuning::kMeterBottomDb);
    return kMeterTop + kMeterH * (1.0f - static_cast<float>(t));
}
Rect meterSegment(bool output, int ch, int i) {
    const float h = kMeterH / kMeterSegments;
    return {meterX(output, ch), kMeterTop + kMeterH - static_cast<float>(i + 1) * h + 1.1f, kMeterW, h - 2.2f};
}
Rect clipLight(bool output, int ch) { return {meterX(output, ch), 228, kMeterW, 22}; }
Rect levelBox(bool output, bool rmsRow) { return {(output ? kOutPanel.x : kInPanel.x) + 112, rmsRow ? 820.0f : 772.0f, 156, 40}; }

float freqX(double f) { return kPlot.x + kPlot.w * static_cast<float>(std::log(f / 20.0) / std::log(1000.0)); }
float specY(double db) {
    const double t = (std::clamp(db, tuning::kSpectrumBottomDb, tuning::kSpectrumTopDb) - tuning::kSpectrumBottomDb) / (tuning::kSpectrumTopDb - tuning::kSpectrumBottomDb);
    return kPlot.bottom() - kPlot.h * static_cast<float>(t);
}

// The reduction meter is the snake: 40 scales, half a dB each, thinner towards the tail.
void snakeScale(Renderer& r, int i, Rgba c) {
    const float w = kSnake.w / kSnakeSegments, x = kSnake.x + w * static_cast<float>(i), y = kSnake.cy();
    const float h = kSnake.h * 0.5f * (1.0f - 0.62f * static_cast<float>(i) / kSnakeSegments), g = 2.0f, tip = w * 0.62f;
    quad(r, x + g, y - h, x + w - g, y - h, x + w - g + tip, y, x + g + tip, y, c, c, c, c);
    quad(r, x + g + tip, y, x + w - g + tip, y, x + w - g, y + h, x + g, y + h, c, c, c, c);
}

void snakeHead(Renderer& r) {
    const float x = kSnake.x - 6, y = kSnake.cy();
    const Rgba lite = grey(0.60f), mid = grey(0.34f), low = grey(0.16f), ink = grey(0.02f);
    quad(r, x, y, x + 8, y - 27, x - 34, y - 34, x - 60, y - 20, mid, lite, lite, mid);
    quad(r, x, y, x - 60, y - 20, x - 88, y - 8, x - 92, y, mid, mid, lite, mid);
    quad(r, x, y, x + 8, y + 27, x - 34, y + 34, x - 60, y + 20, mid, low, low, low);
    quad(r, x, y, x - 60, y + 20, x - 88, y + 8, x - 92, y, mid, low, low, mid);
    tri(r, x - 52, y - 17, x - 34, y - 21, x - 38, y - 10, ink);
    tri(r, x - 52, y + 17, x - 34, y + 21, x - 38, y + 10, ink);
    const float tx[3] = {x - 92, x - 112, x - 122}, up[3] = {y, y, y - 7}, dn[3] = {y, y, y + 7};
    r.polyline(tx, up, 3, 3, mid);
    r.polyline(tx, dn, 3, 3, mid);
}

void buttonFrame(Renderer& r, Rect b) {
    cut(r, b.inset(-5), 14, grey(0.02f), grey(0.10f));
    cut(r, b, 12, grey(0.58f), grey(0.16f));
    cut(r, b.inset(6), 9, grey(0.02f), grey(0.02f));
}
void buttonFace(Renderer& r, Rect b, const std::string& name, bool on, Rgba light) {
    const Rect f = b.inset(9);
    if (on) cut(r, f, 8, light, light);
    else    cut(r, f, 8, grey(0.15f), grey(0.07f));
    r.text(TextStyle::Label, name, f.cx(), f.cy() + r.capHeight(TextStyle::Label) * 0.5f, on ? kInk : kText, Align::Center);
}

} // namespace

// ---- where things are ---------------------------------------------------------------------------------------
Rect Panel::audioButton() { return kAudio; }
Rect Panel::readoutBox(ParamId id) {
    const Knob* k = knob(id);
    return k ? Rect{k->cx - 84, kReadoutY, 168, kReadoutH} : Rect{};
}
Rect Panel::controlBox(ParamId id) {
    if (const Knob* k = knob(id)) return {k->cx - k->r * 1.4f, kKnobY - k->r * 1.4f, k->r * 2.8f, k->r * 2.8f};
    for (const Button& b : kButtons) if (b.id == id) return b.box;
    return {};
}

// ---- what never moves -----------------------------------------------------------------------------------------
void Panel::drawStatic(Renderer& r) const {
    // brushed frame around a plate of obsidian
    brushed(r, {0, 0, kW, kH}, grey(0.44f), grey(0.20f), 11);
    flat(r, {0, 0, kW, 3}, grey(0.72f));
    flat(r, {0, kH - 3, kW, 3}, grey(0.05f));
    const Rect plate{22, 22, kW - 44, kH - 44};
    cut(r, plate.inset(-4), 40, grey(0.02f), grey(0.55f));
    cut(r, plate, 38, grey(0.075f), grey(0.022f));
    {   // broken-glass facets in the obsidian
        struct F { float x0, y0, x1, y1, x2, y2, a; };
        for (const F& f : {F{22, 160, 700, 22, 300, 1158, 0.030f}, F{700, 22, 1300, 22, 560, 1158, 0.018f}, F{1300, 22, 2178, 300, 1500, 1158, 0.026f},
                           F{2178, 300, 2178, 1100, 1500, 1158, 0.012f}, F{560, 1158, 1300, 22, 1500, 1158, 0.010f}}) {
            const Rgba c{0.75f, 0.85f, 1, f.a}, e{0.75f, 0.85f, 1, 0};
            quad(r, f.x0, f.y0, f.x1, f.y1, f.x2, f.y2, f.x2, f.y2, c, c, e, e);
        }
    }
    screw(r, 21, 21, 0.6f);
    screw(r, kW - 21, 21, 2.1f);
    screw(r, 21, kH - 21, 1.2f);
    screw(r, kW - 21, kH - 21, 0.2f);

    // header
    cut(r, kHeader.inset(-3), 17, grey(0.02f), grey(0.02f));
    brushed(r, {kHeader.x + 16, kHeader.y, kHeader.w - 32, kHeader.h}, grey(0.40f), grey(0.17f), 23);
    quad(r, kHeader.x, kHeader.y + 16, kHeader.x + 16, kHeader.y, kHeader.x + 16, kHeader.bottom(), kHeader.x, kHeader.bottom() - 16, grey(0.36f), grey(0.40f), grey(0.17f), grey(0.20f));
    quad(r, kHeader.right() - 16, kHeader.y, kHeader.right(), kHeader.y + 16, kHeader.right(), kHeader.bottom() - 16, kHeader.right() - 16, kHeader.bottom(), grey(0.40f), grey(0.36f), grey(0.20f), grey(0.17f));
    flat(r, {kHeader.x + 16, kHeader.y, kHeader.w - 32, 2}, grey(0.75f));
    crown(r, 122, 100, 100);
    r.text(TextStyle::Heading, "SNAKE CHARMER", 200, 102, kText, Align::Left, TextFx::Shadowed);
    r.text(TextStyle::Caption, "HYBRID ELITE MAFIA", 203, 136, rgb8(0xE8B84A), Align::Left, TextFx::Shadowed);
    r.text(TextStyle::Caption, "DE-ESSER", 203 + r.textWidth(TextStyle::Caption, "HYBRID ELITE MAFIA") + 26, 136, kText, Align::Left, TextFx::Shadowed);
    for (const Button& b : kButtons) if (b.id != ParamId::Listen) buttonFrame(r, b.box);
    if (host_.standalone()) buttonFrame(r, kAudio);

    // level panels
    for (const bool out : {false, true}) {
        const Rect p = out ? kOutPanel : kInPanel;
        sunk(r, p, 18, grey(0.030f), grey(0.052f));
        r.text(TextStyle::Label, out ? "OUTPUT" : "INPUT", p.cx(), 212, kText, Align::Center);
        for (int ch = 0; ch < 2; ++ch) {
            const Rect well{meterX(out, ch) - 7, 221, kMeterW + 14, kMeterTop + kMeterH - 221 + 7};
            sunk(r, well, 6, grey(0.005f), grey(0.012f));
            flat(r, clipLight(out, ch), kOff);
            for (int i = 0; i < kMeterSegments; ++i) flat(r, meterSegment(out, ch, i), kOff);
        }
        for (int db : {6, 0, -12, -24, -36, -48, -60, -72}) {
            const float y = meterY(db), x = p.x + 146;
            r.text(TextStyle::Caption, std::to_string(db), x, y + 8, kDim, Align::Center, TextFx::Plain, 46);
        }
        r.text(TextStyle::Caption, "PEAK", p.x + 26, 801, kAmber);
        r.text(TextStyle::Caption, "RMS", p.x + 26, 849, kCyan);
        readout(r, levelBox(out, false));
        readout(r, levelBox(out, true));
    }

    // spectrum screen
    sunk(r, kScreen, 18, grey(0.010f), grey(0.028f));
    const Rgba grid = grey(0.13f);
    const float hair = std::max(1.0f, r.pixelSize());
    for (int db = 0; db >= -80; db -= 20) {
        const float y = specY(db);
        flat(r, {kPlot.x, y, kPlot.w, hair}, grid);
        r.text(TextStyle::Caption, std::to_string(db), kPlot.x - 12, y + 9, kDim, Align::Right);
    }
    struct L { double f; const char* t; };
    for (const L& l : {L{50, "50"}, L{100, "100"}, L{200, "200"}, L{500, "500"}, L{1000, "1k"}, L{2000, "2k"}, L{5000, "5k"}, L{10000, "10k"}}) {
        const float x = freqX(l.f);
        flat(r, {x, kPlot.y, hair, kPlot.h}, grid);
        r.text(TextStyle::Caption, l.t, x, 626, kDim, Align::Center);
    }
    r.text(TextStyle::Caption, "20", freqX(20), 626, kDim, Align::Left);
    r.text(TextStyle::Caption, "20k", freqX(20000), 626, kDim, Align::Right);

    // reduction strip
    sunk(r, kStrip, 14, grey(0.030f), grey(0.052f));
    r.text(TextStyle::Label, "GAIN", 388, 720, kText);
    r.text(TextStyle::Label, "REDUCTION", 388, 756, kText);
    snakeHead(r);
    for (int i = 0; i < kSnakeSegments; ++i) snakeScale(r, i, kOff);
    for (int db : {0, 3, 6, 9, 12, 15, 18}) {
        const float x = kSnake.x + kSnake.w * static_cast<float>(db / kSnakeDb);
        r.text(TextStyle::Caption, std::to_string(db), x + 6, 774, kDim, Align::Center);
    }
    readout(r, kReductionBox);

    // knobs and Listen
    sunk(r, kDeck, 18, grey(0.030f), grey(0.052f));
    for (const Knob& k : kKnobs) {
        knobBody(r, k.cx, kKnobY, k.r, 100u + static_cast<unsigned>(k.id));
        readout(r, readoutBox(k.id));
        if (k.id != ParamId::Input && k.id != ParamId::Output) r.text(TextStyle::Label, upper(info(k.id).name), k.cx, 848, kText, Align::Center);
    }
    buttonFrame(r, kButtons[0].box);
}

void Panel::drawIcon(Renderer& r) {
    cut(r, {2, 2, 96, 96}, 18, grey(0.62f), grey(0.20f));
    cut(r, {7, 7, 86, 86}, 15, grey(0.09f), grey(0.025f));
    crown(r, 50, 53, 74);
    flat(r, {22, 86, 27, 3.4f}, kCyan);
    flat(r, {51, 86, 27, 3.4f}, kAmber);
}

// ---- what moves -------------------------------------------------------------------------------------------------
void Panel::draw(Renderer& r) const {
    // spectrum: incoming behind (cyan), processed in front (amber)
    {
        const float px = std::max(r.pixelSize() * 2.0f, 2.0f);
        const int n = static_cast<int>(kPlot.w / px) + 1;
        std::vector<float> xs(static_cast<std::size_t>(n)), a(xs.size()), b(xs.size());
        for (int i = 0; i < n; ++i) {
            const auto k = static_cast<std::size_t>(i);
            const double t0 = (static_cast<double>(i) - 0.5) / (n - 1), t1 = (static_cast<double>(i) + 0.5) / (n - 1);
            const double f0 = 20.0 * std::pow(1000.0, t0), f1 = 20.0 * std::pow(1000.0, t1);
            xs[k] = kPlot.x + kPlot.w * static_cast<float>(i) / static_cast<float>(n - 1);
            a[k] = specY(spectrum_.incomingDb(f0, f1));
            b[k] = specY(spectrum_.processedDb(f0, f1));
        }
        const Rgba fill = rgb8(0x0C4A5A), front = rgb8(0x3B2507);
        for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
            quad(r, xs[i], a[i], xs[i + 1], a[i + 1], xs[i + 1], kPlot.bottom(), xs[i], kPlot.bottom(), fill, fill, fill, fill);
            quad(r, xs[i], b[i], xs[i + 1], b[i + 1], xs[i + 1], kPlot.bottom(), xs[i], kPlot.bottom(), front, front, front, front);
        }
        r.polyline(xs.data(), a.data(), n, 3.0f, kCyan);
        r.polyline(xs.data(), b.data(), n, 3.0f, kAmber);
    }
    // what the detector listens to: lit from the cutoff up
    {
        const float x = freqX(plain(ParamId::Cutoff));
        flat(r, {kPlot.x, 194, kPlot.w, 10}, kOff);
        flat(r, {x, 194, kPlot.right() - x, 10}, kCyan);
        flat(r, {x, 204, 3, 14}, kCyan);
    }
    {   // legend
        float x = kPlot.x + 18;
        flat(r, {x, 236, 18, 18}, kCyan);
        r.text(TextStyle::Caption, "INCOMING", x + 28, 254, kText);
        x += 28 + r.textWidth(TextStyle::Caption, "INCOMING") + 30;
        flat(r, {x, 236, 18, 18}, kAmber);
        r.text(TextStyle::Caption, "PROCESSED", x + 28, 254, kText);
    }

    // level meters
    for (const bool out : {false, true}) {
        const auto& m = out ? meters_.out : meters_.in;
        for (int ch = 0; ch < meters_.channels; ++ch) {
            const LevelMeter& l = m[static_cast<std::size_t>(ch)];
            const double per = (tuning::kMeterTopDb - tuning::kMeterBottomDb) / kMeterSegments;
            for (int i = 0; i < kMeterSegments; ++i) {
                const double at = tuning::kMeterBottomDb + per * i;
                if (l.rmsDb > at) flat(r, meterSegment(out, ch, i), kCyan);
                else if (l.peakDb > at) flat(r, meterSegment(out, ch, i), kAmber);
            }
            if (l.holdDb > tuning::kMeterBottomDb) flat(r, {meterX(out, ch), meterY(l.holdDb) - 2.5f, kMeterW, 5}, kAmber);
            if (l.clip) flat(r, clipLight(out, ch), kAmber);
            r.text(TextStyle::Caption, "CLIP", clipLight(out, ch).cx(), 248, l.clip ? kInk : kDim, Align::Center, TextFx::Plain, 54);
        }
        const Rect p = levelBox(out, false), q = levelBox(out, true);
        r.text(TextStyle::Value, meterText(out ? meters_.outPeak() : meters_.inPeak()), p.right() - 16, p.bottom() - 10, kAmber, Align::Right);
        r.text(TextStyle::Value, meterText(out ? meters_.outRms() : meters_.inRms()), q.right() - 16, q.bottom() - 10, kCyan, Align::Right);
    }

    // reduction
    for (int i = 0; i < kSnakeSegments; ++i)
        if (meters_.reductionDb > kSnakeDb * i / kSnakeSegments + 0.05) snakeScale(r, i, kAmber);
    r.text(TextStyle::Title, meterText(meters_.reductionDb) + " dB", kReductionBox.cx(), kReductionBox.cy() + r.capHeight(TextStyle::Title) * 0.5f, kAmber, Align::Center);

    // knobs
    for (const Knob& k : kKnobs) {
        const Rect box = readoutBox(k.id);
        const float base = box.cy() + r.capHeight(TextStyle::Value) * 0.5f;
        if (!available(k.id)) {
            const float R = k.r * 1.10f;
            r.fillRound({k.cx - R, kKnobY - R, 2 * R, 2 * R}, R, {0.02f, 0.025f, 0.03f, 0.78f}, Blend::Over);
            r.text(TextStyle::Caption, "N/A MONO", box.cx(), box.cy() + 8, kDim, Align::Center);
            continue;
        }
        const double n = host_.normalized(k.id);
        constexpr double kSeg = 1.0 / (kRingSegments - 1);
        for (int i = 0; i < kRingSegments; ++i) {
            const double at = i * kSeg;
            bool lit = false;
            if (k.ring == Ring::FromMin) lit = n > 0 && at <= n + 0.5 * kSeg;
            else if (k.ring == Ring::FromMax) lit = n < 1 && at >= n - 0.5 * kSeg;
            else lit = at >= std::min(n, 0.5) - 0.5 * kSeg && at <= std::max(n, 0.5) + 0.5 * kSeg;
            if (!lit) continue;
            const float a = -kSweep + 2 * kSweep * static_cast<float>(at);
            r.arc(k.cx, kKnobY, k.r * 1.25f, k.r * 0.13f, a - 0.040f, a + 0.040f, k.light, false);
        }
        const float a = -kSweep + 2 * kSweep * static_cast<float>(n), s = std::sin(a), c = -std::cos(a);
        const float xs[2] = {k.cx + s * k.r * 0.42f, k.cx + s * k.r * 0.84f}, ys[2] = {kKnobY + c * k.r * 0.42f, kKnobY + c * k.r * 0.84f};
        const float xo[2] = {k.cx + s * k.r * 0.39f, k.cx + s * k.r * 0.87f}, yo[2] = {kKnobY + c * k.r * 0.39f, kKnobY + c * k.r * 0.87f};
        r.polyline(xo, yo, 2, 13, kInk);
        r.polyline(xs, ys, 2, 7, k.light);
        r.text(TextStyle::Value, formatValue(info(k.id), plain(k.id)), box.cx(), base, kText, Align::Center);
    }

    for (const Button& b : kButtons) buttonFace(r, b.box, upper(info(b.id).name), host_.normalized(b.id) >= 0.5, b.light);
    if (host_.standalone()) {
        buttonFace(r, kAudio, "AUDIO", false, kCyan);
        r.text(TextStyle::Caption, host_.audioStatus(), kAudio.x - 26, 104, kText, Align::Right, TextFx::Shadowed, 640);
    }
}

// ---- meters and mouse ------------------------------------------------------------------------------------------------
void Panel::update(double seconds) {
    Telemetry* t = host_.telemetry();
    meters_.update(seconds, t);
    spectrum_.update(seconds, t);
}

void Panel::setOnce(ParamId id, double n) {
    host_.beginEdit(id);
    host_.setNormalized(id, n);
    host_.endEdit(id);
}

void Panel::mouseDown(float x, float y, bool doubleClick) {
    mouseUp();
    for (const Button& b : kButtons)
        if (b.box.contains(x, y)) { setOnce(b.id, host_.normalized(b.id) >= 0.5 ? 0.0 : 1.0); return; }
    if (host_.standalone() && kAudio.contains(x, y)) { audioClick_ = true; return; }
    for (const Knob& k : kKnobs) {
        if (!available(k.id)) continue;
        if (readoutBox(k.id).contains(x, y)) {
            if (doubleClick) type_ = TypeRequest{k.id, readoutBox(k.id), formatValue(info(k.id), plain(k.id))};
            return;
        }
        if (std::hypot(x - k.cx, y - kKnobY) <= k.r * 1.4f) {
            if (doubleClick) { setOnce(k.id, toNormalized(info(k.id), info(k.id).start)); return; }   // back to its start
            drag_ = k.id;
            dragValue_ = host_.normalized(k.id);
            lastY_ = y;
            host_.beginEdit(k.id);
            return;
        }
    }
}

void Panel::mouseMove(float, float y, bool fine) {
    if (!drag_) return;
    dragValue_ = std::clamp(dragValue_ + static_cast<double>(lastY_ - y) / (fine ? 5000.0 : 500.0), 0.0, 1.0);
    lastY_ = y;
    const ParamInfo& p = info(*drag_);
    host_.setNormalized(*drag_, toNormalized(p, toPlain(p, dragValue_)));
}

void Panel::mouseUp() {
    if (drag_) host_.endEdit(*drag_);
    drag_.reset();
}

void Panel::wheel(float x, float y, float notches, bool fine) {
    if (drag_) return;
    for (const Knob& k : kKnobs)
        if (available(k.id) && controlBox(k.id).contains(x, y)) {
            const ParamInfo& p = info(k.id);
            setOnce(k.id, toNormalized(p, toPlain(p, host_.normalized(k.id) + notches * (fine ? 0.001 : 0.01))));
        }
}

std::optional<Panel::TypeRequest> Panel::takeTypeRequest() {
    auto t = std::move(type_);
    type_.reset();
    return t;
}
void Panel::typed(ParamId id, const std::string& text) {
    if (const auto v = parseValue(info(id), text)) setOnce(id, toNormalized(info(id), *v));
}
bool Panel::takeAudioClick() { return std::exchange(audioClick_, false); }

} // namespace hsc
