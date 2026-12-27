// Draws the panel off-screen at every Windows zoom on typical laptop screens, checks it fits, saves pictures.
// usage: snapshot <fonts folder> <output folder>
#include "DemoVoice.hpp"
#include "Harness.hpp"
#include "PanelWindow.hpp"
#include "Sizing.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>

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
        if (check(win.openHidden(host, fonts, 1650, 885, &err), "panel open %s", err.c_str())) {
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
    return summary("PICTURES");
}
