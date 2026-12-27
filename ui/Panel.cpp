#include "Panel.hpp"
#include "Art.hpp"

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

// ---- the two lights ----------------------------------------------------------------------------
constexpr Rgba kCyan = rgb8(0x22D3F5), kAmber = rgb8(0xFF9F1C), kRed = rgb8(0xFF4A1C);
constexpr Rgba kOff = rgb8(0x14191D), kText = rgb8(0xF4F7FA), kDim = rgb8(0xC3CBD2), kInk = rgb8(0x05080A);
constexpr float kPi = std::numbers::pi_v<float>;

// ---- layout: the windows in assets/panel.jpg (tools/art/make_sheet.py) are at the same places ---------
constexpr Rect kInPanel{232, 290, 292, 968}, kOutPanel{2052, 290, 292, 968};
constexpr Rect kPlot{622, 432, 1378, 274};
constexpr Rect kSnake{878, 808, 910, 50};
constexpr Rect kReductionBox{1824, 804, 186, 82};
constexpr float kKnobY = 1086, kReadoutY = 1196, kReadoutH = 50;
constexpr float kMeterTop = 404, kMeterH = 462, kMeterW = 80;
constexpr int   kMeterSegments = 42, kSnakeSegments = 40;
constexpr double kSnakeDb = 20.0;
constexpr float kSweep = 0.75f * kPi;     // knobs turn from -135 to +135 degrees
constexpr int   kRingSegments = 41;

enum class Ring { FromMin, FromMax, FromCenter };
struct Knob { ParamId id; float cx, r; Rgba light; Ring ring; };
constexpr std::array<Knob, 7> kKnobs{{
    {ParamId::Input,     378,  60, kAmber, Ring::FromMin},
    {ParamId::Cutoff,    716,  76, kCyan,  Ring::FromMin},
    {ParamId::Threshold, 1020,  76, kAmber, Ring::FromMax},     // dark at 0 dB, where it does nothing
    {ParamId::Mix,       1504, 60, kAmber, Ring::FromMin},
    {ParamId::Width,     1712, 60, kCyan,  Ring::FromCenter},
    {ParamId::Pan,       1920, 60, kCyan,  Ring::FromCenter},
    {ParamId::Output,    2198, 60, kAmber, Ring::FromMin},
}};
struct Button { ParamId id; Rect box; };
constexpr std::array<Button, 3> kButtons{{
    {ParamId::Listen, {1156, 1034, 216, 104}},
    {ParamId::Match,  {1838, 183, 196, 80}},
    {ParamId::Bypass, {2042, 183, 196, 80}},
}};
constexpr Rect kAudio{1642, 183, 188, 80};
constexpr Rect kPower{2248, 177, 92, 92};      // lit while the plug-in works, dark while bypassed; also a Bypass switch

const Knob* knob(ParamId id) { for (const Knob& k : kKnobs) if (k.id == id) return &k; return nullptr; }

std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); return s; }

// ---- pieces ---------------------------------------------------------------------------------------
void quad(Renderer& r, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Rgba a, Rgba b, Rgba c, Rgba d) {
    const float xs[4] = {x0, x1, x2, x3}, ys[4] = {y0, y1, y2, y3};
    const Rgba cs[4] = {a, b, c, d};
    r.colorQuad(xs, ys, cs);
}
void flat(Renderer& r, Rect b, Rgba c) { quad(r, b.x, b.y, b.right(), b.y, b.right(), b.bottom(), b.x, b.bottom(), c, c, c, c); }

void ringLight(Renderer& r, const Knob& k, int i, Rgba c, bool lit) {
    const float R = k.r * 1.4f, a = -kSweep + 2 * kSweep * static_cast<float>(i) / (kRingSegments - 1);
    r.arc(k.cx, kKnobY, R * 0.815f, R * 0.085f, a - 0.042f, a + 0.042f, c, lit);
}
void knobPicture(Renderer& r, hc::ui::Sprite s, const Knob& k, float angle) { r.spriteRotated(s, k.cx, kKnobY, k.r * 2.8f, k.r * 2.8f, angle); }

float meterX(bool output, int ch) { return (output ? kOutPanel.x : kInPanel.x) + (ch ? 177.0f : 35.0f); }
float meterY(double db) {
    const double t = (std::clamp(db, tuning::kMeterBottomDb, tuning::kMeterTopDb) - tuning::kMeterBottomDb) / (tuning::kMeterTopDb - tuning::kMeterBottomDb);
    return kMeterTop + kMeterH * (1.0f - static_cast<float>(t));
}
// Steven's LED column, longer: his top and bottom caps, and one of his LEDs per 1.86 dB in between.
constexpr float kCapTop = 38.5f / 236, kCapBottom = 201.5f / 236;
Rect meterSegment(bool output, int ch, int i) {
    const float h = kMeterH / kMeterSegments;
    return {meterX(output, ch), kMeterTop + kMeterH - static_cast<float>(i + 1) * h, kMeterW, h};
}
void led(Renderer& r, hc::ui::Sprite s, Rect b, int i) {
    const int j = 11 - i * 12 / kMeterSegments;      // his column goes from yellow at the bottom to red at the top
    const float u = (kCapBottom - kCapTop) / 12;
    constexpr float kL = 0.20f, kR = 0.84f;          // inside the metal: only the light changes, never the frame
    if (s != art::kLedOff) b = {b.x + b.w * kL, b.y, b.w * (kR - kL), b.h};
    const bool all = s == art::kLedOff;
    r.spritePart(s, all ? 0 : kL, kCapTop + u * static_cast<float>(j), all ? 1 : kR, kCapTop + u * static_cast<float>(j + 1), b);
}
Rect clipLight(bool output, int ch) { return {meterX(output, ch) + 7, 342, kMeterW - 14, 26}; }
Rect levelBox(bool output, bool rmsRow) { return {(output ? kOutPanel.x : kInPanel.x) + 104, rmsRow ? 944.0f : 898.0f, 170, 42}; }

float freqX(double f) { return kPlot.x + kPlot.w * static_cast<float>(std::log(f / 20.0) / std::log(1000.0)); }
float specY(double db) {
    const double t = (std::clamp(db, tuning::kSpectrumBottomDb, tuning::kSpectrumTopDb) - tuning::kSpectrumBottomDb) / (tuning::kSpectrumTopDb - tuning::kSpectrumBottomDb);
    return kPlot.bottom() - kPlot.h * static_cast<float>(t);
}

// The reduction meter is the snake: 40 scales, half a dB each. The lit picture lies over the dark one and is
// cut exactly in the gap behind the last lit scale (the scales are arrow-shaped, so row by row).
constexpr float kSnakeLeft = 132, kSnakeHalf = 45.8f, kSnakeLong = 1060, kScaleTip = 0.62f;
void snake(Renderer& r, int lit) {
    const Rect all{kSnake.x - kSnakeLeft, kSnake.cy() - kSnakeHalf, kSnakeLong, 2 * kSnakeHalf};
    if (lit <= 0) { r.sprite(art::kSnakeOff, all); return; }
    const float step = kSnake.w / kSnakeSegments, edge = step * static_cast<float>(lit);
    const float half = kSnake.h * 0.5f * (1 - 0.62f * edge / kSnake.w);
    r.glow({kSnake.x, kSnake.cy() - half * 0.7f, edge, half * 1.4f}, half * 0.5f, 13, kAmber.withAlpha(0.30f));
    constexpr int kRows = 64;
    for (int i = 0; i < kRows; ++i) {
        const float f0 = static_cast<float>(i) / kRows, f1 = static_cast<float>(i + 1) / kRows, y = (f0 + f1 - 1) * kSnakeHalf;
        const float cutX = kSnakeLeft + edge + step * kScaleTip * (1 - std::min(1.0f, std::fabs(y) / half)), fx = std::min(1.0f, cutX / kSnakeLong);
        const float y0 = all.y + all.h * f0, h = all.h / kRows;
        r.spritePart(art::kSnakeOn, 0, f0, fx, f1, {all.x, y0, all.w * fx, h});
        if (fx < 1) r.spritePart(art::kSnakeOff, fx, f0, 1, f1, {all.x + all.w * fx, y0, all.w * (1 - fx), h});
    }
}

void buttonFace(Renderer& r, Rect b, const std::string& name, bool on, bool amber) {
    if (on) r.glow(b.inset(16), 8, 14, (amber ? kAmber : kCyan).withAlpha(0.45f), false);   // no bloom: the name on the lit face stays crisp
    r.nineSlice(!on ? art::kSquareOff : amber ? art::kSquareAmber : art::kSquareCyan, b, b.h / 128);
    // big bold letters: near-black on the bright lit face, pure white on the dark one
    const TextStyle big = TextStyle::Button;
    r.text(big, name, b.cx(), b.cy() + r.capHeight(big) * 0.5f, on ? rgb8(0x000000) : rgb8(0xFFFFFF), Align::Center, on ? TextFx::Plain : TextFx::Shadowed, b.w - 44);
}

} // namespace

// ---- where things are ---------------------------------------------------------------------------------------
Rect Panel::audioButton() { return kAudio; }
Rect Panel::powerButton() { return kPower; }
Rect Panel::readoutBox(ParamId id) {
    const Knob* k = knob(id);
    return k ? Rect{k->cx - 88, kReadoutY, 176, kReadoutH} : Rect{};
}
Rect Panel::controlBox(ParamId id) {
    if (const Knob* k = knob(id)) return {k->cx - k->r * 1.4f, kKnobY - k->r * 1.4f, k->r * 2.8f, k->r * 2.8f};
    for (const Button& b : kButtons) if (b.id == id) return b.box;
    return {};
}

// ---- what never moves -----------------------------------------------------------------------------------------
void Panel::drawStatic(Renderer& r) const {
    const float px = r.pixelSize();      // whole pixels, the size the plate was made for: his picture is never resampled twice
    r.panel({0, 0, std::round(kW / px) * px, std::round(kH / px) * px});

    // name plate
    r.sprite(art::kCrown, {254, 172, 102, 102});
    r.text(TextStyle::Heading, "SNAKE CHARMER", 378, 232, kText, Align::Left, TextFx::Shadowed);
    r.text(TextStyle::Caption, "HYBRID ELITE MAFIA", 381, 259, rgb8(0xF2BE4A), Align::Left, TextFx::Shadowed);
    r.text(TextStyle::Caption, "DE-ESSER", 381 + r.textWidth(TextStyle::Caption, "HYBRID ELITE MAFIA") + 26, 259, kText, Align::Left, TextFx::Shadowed);

    // level panels
    for (const bool out : {false, true}) {
        const Rect p = out ? kOutPanel : kInPanel;
        r.text(TextStyle::Label, out ? "OUTPUT" : "INPUT", p.cx(), 332, kText, Align::Center, TextFx::Shadowed);
        for (int ch = 0; ch < 2; ++ch) {
            const float x = meterX(out, ch), k = kMeterW / 96;
            r.spritePart(art::kLedOff, 0, 0, 1, kCapTop, {x, kMeterTop - 38.5f * k, kMeterW, 38.5f * k});
            r.spritePart(art::kLedOff, 0, kCapBottom, 1, 1, {x, kMeterTop + kMeterH, kMeterW, 34.5f * k});
            for (int i = 0; i < kMeterSegments; ++i) led(r, art::kLedOff, meterSegment(out, ch, i), 0);
        }
        for (int db : {6, 0, -12, -24, -36, -48, -60, -72})
            r.text(TextStyle::Caption, std::to_string(db), p.x + 146, meterY(db) + 8, kText, Align::Center, TextFx::Shadowed, 52);
        r.text(TextStyle::Caption, "PEAK", p.x + 24, 927, kAmber, Align::Left, TextFx::Shadowed);
        r.text(TextStyle::Caption, "RMS", p.x + 24, 973, kCyan, Align::Left, TextFx::Shadowed);
    }

    // spectrum screen
    const Rgba grid{0.75f, 0.85f, 1.0f, 0.13f};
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
        r.text(TextStyle::Caption, l.t, x, 736, kDim, Align::Center);
    }
    r.text(TextStyle::Caption, "20", freqX(20), 736, kDim, Align::Left);
    r.text(TextStyle::Caption, "20k", freqX(20000), 736, kDim, Align::Right);

    // reduction strip
    r.text(TextStyle::Label, "GAIN", 572, 838, kText, Align::Left, TextFx::Shadowed);
    r.text(TextStyle::Label, "REDUCTION", 572, 874, kText, Align::Left, TextFx::Shadowed);
    for (int db : {0, 3, 6, 9, 12, 15, 18}) {
        const float x = kSnake.x + kSnake.w * static_cast<float>(db / kSnakeDb);
        r.text(TextStyle::Caption, std::to_string(db), x + 6, 888, kText, Align::Center, TextFx::Shadowed);
    }

    // the fixed part of each knob
    for (const Knob& k : kKnobs) {
        const float R = k.r * 1.4f;
        for (int i = 6; i > 0; --i) {   // soft shadow on the board, down and to the right: the light is top-left
            const float q = R * (0.96f + 0.035f * static_cast<float>(i));
            r.fillRound({k.cx - q + R * 0.04f, kKnobY - q + R * 0.07f, 2 * q, 2 * q}, q, {0, 0, 0, 0.16f}, Blend::Over);
        }
        knobPicture(r, k.light.b > 0.5f ? art::kKnobCyan : art::kKnobAmber, k, 0);
        for (int i = 0; i < kRingSegments; ++i) ringLight(r, k, i, kOff, false);
        if (k.id != ParamId::Input && k.id != ParamId::Output)
            r.text(TextStyle::Label, upper(info(k.id).name), k.cx, 968, kText, Align::Center, TextFx::Shadowed);
    }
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
        r.polyline(xs.data(), a.data(), n, 3.0f, kCyan, Blend::Over, true);
        r.polyline(xs.data(), b.data(), n, 3.0f, kAmber, Blend::Over, true);
    }
    // what the detector listens to: lit from the cutoff up
    {
        const float x = freqX(plain(ParamId::Cutoff));
        r.fillRound({kPlot.x, 408, kPlot.w, 10}, 5, rgb8(0x1D242A), Blend::Over);
        r.glow({x, 410, kPlot.right() - x, 6}, 3, 7, kCyan.withAlpha(0.45f));
        r.fillRound({x, 408, kPlot.right() - x, 10}, 5, kCyan, Blend::Over);
        flat(r, {x, 414, 3, 18}, kCyan);
    }
    {   // legend
        float x = kPlot.x + 18;
        flat(r, {x, 446, 18, 18}, kCyan);
        r.text(TextStyle::Caption, "INCOMING", x + 28, 464, kText, Align::Left, TextFx::Shadowed);
        x += 28 + r.textWidth(TextStyle::Caption, "INCOMING") + 30;
        flat(r, {x, 446, 18, 18}, kAmber);
        r.text(TextStyle::Caption, "PROCESSED", x + 28, 464, kText, Align::Left, TextFx::Shadowed);
    }

    // level meters
    for (const bool out : {false, true}) {
        const auto& m = out ? meters_.out : meters_.in;
        for (int ch = 0; ch < meters_.channels; ++ch) {
            const LevelMeter& l = m[static_cast<std::size_t>(ch)];
            const double per = (tuning::kMeterTopDb - tuning::kMeterBottomDb) / kMeterSegments;
            const auto count = [&](double db) { return std::clamp(static_cast<int>(std::ceil((db - tuning::kMeterBottomDb) / per)), 0, kMeterSegments); };
            const int rms = count(l.rmsDb), peak = count(l.peakDb), hold = count(l.holdDb) - 1;
            for (int i = 0; i < kMeterSegments; ++i)
                if (i < rms) led(r, art::kLedCyan, meterSegment(out, ch, i), i);
                else if (i < peak || i == hold) led(r, art::kLedAmber, meterSegment(out, ch, i), i);
            if (rms > 0) {
                const float h = kMeterH * static_cast<float>(rms) / kMeterSegments;
                r.glow({meterX(out, ch) + 30, kMeterTop + kMeterH - h, kMeterW - 60, h}, 4, 9, kCyan.withAlpha(0.16f));
            }
            const Rect c = clipLight(out, ch);
            if (l.clip) r.glow(c.inset(4), 5, 9, kRed.withAlpha(0.5f));
            r.fillRound(c.inset(-2), 7, rgb8(0x5A6168), Blend::Over);
            r.fillRound(c, 5, l.clip ? kRed : rgb8(0x0B0E11), Blend::Over);
            r.text(TextStyle::Caption, "CLIP", c.cx(), c.cy() + r.capHeight(TextStyle::Caption) * 0.5f, l.clip ? kInk : kDim, Align::Center, TextFx::Plain, 54);
        }
        const Rect p = levelBox(out, false), q = levelBox(out, true);
        r.text(TextStyle::Value, meterText(out ? meters_.outPeak() : meters_.inPeak()), p.right() - 20, p.cy() + r.capHeight(TextStyle::Value) * 0.5f, kAmber, Align::Right);
        r.text(TextStyle::Value, meterText(out ? meters_.outRms() : meters_.inRms()), q.right() - 20, q.cy() + r.capHeight(TextStyle::Value) * 0.5f, kCyan, Align::Right);
    }

    // reduction
    int scales = 0;
    while (scales < kSnakeSegments && meters_.reductionDb > kSnakeDb * scales / kSnakeSegments + 0.05) ++scales;
    snake(r, scales);
    r.text(TextStyle::Title, meterText(meters_.reductionDb) + " dB", kReductionBox.cx(), kReductionBox.cy() + r.capHeight(TextStyle::Title) * 0.5f, kAmber, Align::Center);

    // knobs
    for (const Knob& k : kKnobs) {
        const Rect box = readoutBox(k.id);
        const float base = box.cy() + r.capHeight(TextStyle::Value) * 0.5f;
        if (!available(k.id)) {
            const float R = k.r * 1.4f;
            knobPicture(r, art::kCapCyan, k, 0);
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
            ringLight(r, k, i, k.light, true);
        }
        knobPicture(r, k.light.b > 0.5f ? art::kCapCyan : art::kCapAmber, k, -kSweep + 2 * kSweep * static_cast<float>(n));
        r.text(TextStyle::Value, formatValue(info(k.id), plain(k.id)), box.cx(), base, kText, Align::Center);
    }

    for (const Button& b : kButtons) buttonFace(r, b.box, upper(info(b.id).name), host_.normalized(b.id) >= 0.5, b.id == ParamId::Bypass);
    r.sprite(host_.normalized(ParamId::Bypass) >= 0.5 ? art::kPowerOff : art::kPowerOn, kPower);
    if (host_.standalone()) {
        buttonFace(r, kAudio, "AUDIO", false, false);
        r.text(TextStyle::Value, host_.audioStatus(), kOutPanel.x - 24, 340, kText, Align::Right, TextFx::Shadowed, 560);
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
    if (std::hypot(x - kPower.cx(), y - kPower.cy()) <= kPower.w * 0.5f) { setOnce(ParamId::Bypass, host_.normalized(ParamId::Bypass) >= 0.5 ? 0.0 : 1.0); return; }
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
