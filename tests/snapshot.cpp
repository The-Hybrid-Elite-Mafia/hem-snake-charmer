// Draws the panel off-screen at every Windows zoom on typical laptop screens, checks it fits, saves pictures.
// usage: snapshot <fonts folder> <output folder>
#include "DemoVoice.hpp"
#include "Harness.hpp"
#include "PanelWindow.hpp"
#include "Sizing.hpp"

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
            const bool ok = win.openHidden(host, fonts, w, h, &err);
            if (!check(ok, "%d x %d at %d %%: drawn %s", s.w, s.h, zoom, err.c_str())) continue;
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
    return summary("PICTURES");
}
