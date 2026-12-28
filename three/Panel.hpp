#pragma once
// =============================================================================
//  The Snake Charmer 3D panel: the original panel with the live 3D screen in its glass.
//  Layout, drawing and mouse. The metal, glass and lights are
//  Steven's HEM art (Art.hpp); every value, number, name and meter is drawn live on top.
//  Uses the Hybrid Core renderer. Screen thread only.
// =============================================================================
#include "Displays.hpp"
#include "Landscape.hpp"
#include "Scene.hpp"
#include "Params.hpp"

#include "hybrid/ui/Renderer.hpp"

#include <optional>
#include <string>
#include <vector>

namespace hsc {

using hc::ui::Rect;

class PanelHost {
public:
    virtual ~PanelHost() = default;
    virtual double     normalized(ParamId id) const = 0;
    virtual void       beginEdit(ParamId id) = 0;
    virtual void       setNormalized(ParamId id, double n) = 0;
    virtual void       endEdit(ParamId id) = 0;
    virtual Telemetry3D* telemetry() = 0;            // null while nothing is running
    virtual bool       standalone() const { return false; }
    virtual std::string audioStatus() const { return {}; }
};

class Panel {
public:
    static constexpr float kW = 2576.0f, kH = 1449.0f;   // the shape of the HEM board picture; design units; 0.5 pixel each at 100 % zoom
    static constexpr float kScale100 = 0.5f;

    explicit Panel(PanelHost& host) : host_(host) {}

    void update(double seconds);                    // take new meter and spectrum data
    void drawStatic(hc::ui::Renderer& r) const;     // everything that never moves
    void drawScene(Scene& scene) const { scene.draw(land_, clock_); }   // the 3D picture, before the panel's own frame begins
    void draw(hc::ui::Renderer& r, const Scene& scene) const;           // screen, knobs, lights, meters, numbers

    void mouseDown(float x, float y, bool doubleClick);
    void mouseMove(float x, float y, bool fine);
    void mouseUp();
    void wheel(float x, float y, float notches, bool fine);

    struct TypeRequest { ParamId id; Rect box; std::string text; };
    [[nodiscard]] std::optional<TypeRequest> takeTypeRequest();   // a number was double-clicked
    void typed(ParamId id, const std::string& text);              // and this was entered
    [[nodiscard]] bool takeAudioClick();                          // the AUDIO button (standalone)
    [[nodiscard]] static Rect audioButton();
    [[nodiscard]] static Rect powerButton();
    [[nodiscard]] static Rect readoutBox(ParamId id);
    [[nodiscard]] static Rect controlBox(ParamId id);             // where to click it (used by tests)

    [[nodiscard]] const MeterBoard& meters() const noexcept { return meters_; }
    [[nodiscard]] const Landscape& landscape() const noexcept { return land_; }
    [[nodiscard]] bool busy() const noexcept { return drag_.has_value(); }   // a knob is being turned

private:
    [[nodiscard]] bool   available(ParamId id) const noexcept { return meters_.channels == 2 || (id != ParamId::Pan && id != ParamId::Width); }
    [[nodiscard]] double plain(ParamId id) const { return toPlain(info(id), host_.normalized(id)); }
    void setOnce(ParamId id, double n);

    PanelHost&   host_;
    MeterBoard   meters_;
    Landscape    land_;
    double       clock_ = 0;                          // moves the dust
    std::optional<ParamId> drag_;
    double dragValue_ = 0;
    float  lastY_ = 0;
    std::optional<TypeRequest> type_;
    bool   audioClick_ = false;
};

} // namespace hsc
