// Draws the panel off-screen at every Windows zoom on typical laptop screens, checks it fits, saves pictures.
// usage: snapshot <fonts folder> <output folder>
#include "DemoVoice.hpp"
#include "Harness.hpp"
#include "PanelWindow.hpp"
#include "Sizing.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <vector>

using namespace hsc;
using namespace test;

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::filesystem::path fonts = argv[1], out = argv[2];
    std::filesystem::create_directories(out);
    section("The panel at every Windows zoom");
    struct Screen { int w, h; };
    for (const Screen& s : {Screen{1920, 1080}, Screen{1920, 1200}, Screen{2560, 1600}})
        for (int zoom : {100, 125, 150, 175, 200}) {
            const float z = static_cast<float>(zoom) / 100.0f, workW = static_cast<float>(s.w), workH = static_cast<float>(s.h) - 48.0f * z;   // taskbar
            const float scale = openingScale(Panel::kW, Panel::kH, Panel::kScale100, z, workW, workH);
            const int w = static_cast<int>(std::lround(Panel::kW * scale)), h = static_cast<int>(std::lround(Panel::kH * scale));
            demo::Host host;
            for (const auto& [id, v] : {std::pair{ParamId::Threshold, -11.5}, {ParamId::Cutoff, 3400.0}, {ParamId::Width, 20.0}, {ParamId::Input, -3.0}, {ParamId::Output, 1.5}}) host.v.set(id, v);
            Engine e;
            auto t = std::make_unique<Telemetry>();
            e.setParams(host.v);
            e.setTelemetry(t.get());
            e.prepare(48000, 2);
            host.t = t.get();
            host.alone = zoom == 125;
            PanelWindow win;
            std::string err;
            const auto t0 = std::chrono::steady_clock::now();
            const bool ok = win.openHidden(host, fonts, w, h, &err);
            const double openMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (!check(ok, "%d x %d at %d %%: drawn, opened in %.0f ms %s", s.w, s.h, zoom, openMs, err.c_str())) continue;
            demo::sing(e, *win.panel());
            const hc::ui::Image img = win.snapshot();
            char name[64];
            std::snprintf(name, sizeof name, "panel_%dx%d_%d.png", s.w, s.h, zoom);
            hc::ui::writePng(out / name, img);
            std::size_t cyan = 0;
            for (std::size_t i = 0; i < img.rgba.size(); i += 4) cyan += img.rgba[i] < 60 && img.rgba[i + 1] > 180 && img.rgba[i + 2] > 220;
            const float title = 31.0f * z;
            check(static_cast<float>(w) <= workW && static_cast<float>(h) + title <= workH && cyan > 1000, "  opens at %d x %d, fits; smallest letters %.0f pixels high (%.1f at 100 %% zoom)", w, h, 24.0 * scale, 24.0 * scale / z);
        }

    // Every control changes its own part of the picture, and nothing outside it.
    section("The picture follows the real values");
    {
        demo::Host host;
        host.v.set(ParamId::Threshold, -10);
        PanelWindow win;
        std::string err;
        if (check(win.openHidden(host, fonts, 1650, 928, &err), "panel open %s", err.c_str())) {
            const float k = 1650 / Panel::kW;
            const auto changed = [&](const hc::ui::Image& a, const hc::ui::Image& b, const Rect& d, bool inside) {
                std::size_t n = 0;
                for (std::uint32_t y = 0; y < a.height; ++y)
                    for (std::uint32_t x = 0; x < a.width; ++x) {
                        const float dx = static_cast<float>(x) / k, dy = static_cast<float>(y) / k;
                        if ((dx >= d.x - 60 && dx <= d.right() + 60 && dy >= d.y - 60 && dy <= d.bottom() + 60) != inside) continue;
                        int worst = 0;
                        for (int c = 0; c < 3; ++c) worst = std::max(worst, std::abs(a.at(x, y)[c] - b.at(x, y)[c]));
                        n += worst > 24;
                    }
                return n;
            };
            struct Move { ParamId id; double to; };
            for (const Move& m : {Move{ParamId::Input, -20}, Move{ParamId::Cutoff, 5000}, Move{ParamId::Threshold, -16}, Move{ParamId::Mix, 40}, Move{ParamId::Width, 60},
                                  Move{ParamId::Pan, -50}, Move{ParamId::Output, -20}, Move{ParamId::Listen, 1}, Move{ParamId::Match, 1}, Move{ParamId::Bypass, 1}}) {
                const double was = host.v.get(m.id);
                const hc::ui::Image a = win.snapshot();
                host.v.set(m.id, m.to);
                const hc::ui::Image b = win.snapshot();
                host.v.set(m.id, was);
                Rect box = Panel::controlBox(m.id);
                const Rect number = Panel::readoutBox(m.id);
                if (number.w > 0) box.h = number.bottom() - box.y;
                if (m.id == ParamId::Bypass) box.w = Panel::powerButton().right() - box.x;
                const std::size_t in = changed(a, b, box, true), elsewhere = changed(a, b, box, false);
                // Cutoff also moves the lit bar over the spectrum
                check(in > 300 && (elsewhere == 0 || m.id == ParamId::Cutoff), "%s: %zu pixels change on it, %zu elsewhere%s", info(m.id).name, in, elsewhere, m.id == ParamId::Cutoff ? " (the listening bar)" : "");
            }
        }
    }

    section("Steven's frame stays whole: badge and light bars");
    for (const bool alone : {false, true}) {
        const auto art = hc::ui::loadImageFile(fonts.parent_path() / "art" / (alone ? "panel-standalone.jpg" : "panel.jpg"));
        demo::Host host;
        host.v.set(ParamId::Threshold, -14);
        host.alone = alone;
        for (ParamId id : {ParamId::Listen, ParamId::Match, ParamId::Bypass}) host.v.set(id, 1);   // everything lit
        PanelWindow win;
        std::string err;
        const int w = 1932, h = 1087;
        if (check(art && win.openHidden(host, fonts, w, h, &err), "panel open %s", err.c_str())) {
            const hc::ui::Image want = hc::ui::resizeSrgb(*art, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)), got = win.snapshot();
            hc::ui::writePng(out / (alone ? "buttons_lit_standalone.png" : "buttons_lit.png"), got);
            struct Part { const char* name; int x0, y0, x1, y1; };   // in the 3840 x 2160 picture
            for (const Part& p : {Part{"crown badge", 1720, 0, 2120, 545}, Part{"top cyan bar", 650, 175, 1640, 235}, Part{"top orange bar", 2220, 175, 3200, 235}, Part{"left bars", 40, 540, 215, 1620},
                                  Part{"right bars", 3625, 540, 3800, 1620}, Part{"bottom cyan bar", 440, 2020, 1225, 2130}, Part{"bottom orange bar", 2620, 2020, 3400, 2130}}) {
                int worst = 0;
                for (int y = p.y0 * h / 2160 + 1; y < p.y1 * h / 2160 - 1; ++y)
                    for (int x = p.x0 * w / 3840 + 1; x < p.x1 * w / 3840 - 1; ++x)
                        for (int c = 0; c < 3; ++c) {
                            const auto X = static_cast<std::uint32_t>(x), Y = static_cast<std::uint32_t>(y);
                            worst = std::max(worst, std::abs(want.at(X, Y)[c] - got.at(X, Y)[c]));
                        }
                check(worst <= 12, "%s, %s: nothing on it, biggest difference from the art %d of 255", alone ? "standalone" : "plugin", p.name, worst);
            }
        }
    }

    section("Button words against their face (7 : 1 is the strictest reading standard)");
    for (const int w : {922, 1288}) {
        demo::Host host;
        PanelWindow win;
        std::string err;
        if (!check(win.openHidden(host, fonts, w, w * 1449 / 2576, &err), "panel open at %d wide %s", w, err.c_str())) continue;
        for (ParamId id : {ParamId::Listen, ParamId::Match, ParamId::Bypass})
            for (const bool on : {false, true}) {
                host.v.set(id, on ? 1 : 0);
                const hc::ui::Image img = win.snapshot();
                const float k = static_cast<float>(w) / Panel::kW;
                const Rect b = Panel::controlBox(id).inset(30);
                std::vector<double> lum;
                for (int y = static_cast<int>(b.y * k); y < static_cast<int>(b.bottom() * k); ++y)
                    for (int x = static_cast<int>(b.x * k); x < static_cast<int>(b.right() * k); ++x) {
                        const auto* c = img.at(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y));
                        lum.push_back(0.2126 * hc::ui::srgb8ToLinear(c[0]) + 0.7152 * hc::ui::srgb8ToLinear(c[1]) + 0.0722 * hc::ui::srgb8ToLinear(c[2]));
                    }
                std::sort(lum.begin(), lum.end());
                const double dark = lum[lum.size() / 20], light = lum[lum.size() - 1 - lum.size() / 20], ratio = (light + 0.05) / (dark + 0.05);
                check(ratio >= 7, "%d wide, %s %s: %.1f : 1", w, info(id).name, on ? "lit" : "off", ratio);
                host.v.set(id, 0);
            }
    }
    return summary("PICTURES");
}
