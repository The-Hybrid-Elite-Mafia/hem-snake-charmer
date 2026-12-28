#pragma once
// =============================================================================
//  Draws the Landscape on the graphics card: thin glowing lines with dots, real perspective,
//  near ridges hide far ones, soft focus up close and far away, never on the newest sound.
//  Cyan: what is kept. Orange, standing on the cyan: what is being cut. No cut, no orange.
//  The result is a texture that the panel lays into its glass. Screen thread, GL 3.3.
// =============================================================================
#include "Landscape.hpp"

#include "hybrid/ui/Renderer.hpp"

#include <string>

namespace hsc {

class Scene {
public:
    using Rect = hc::ui::Rect;
    static constexpr Rect kArea{546, 422, 1484, 292};          // on the panel, design units
    // The sharp line (the newest sound): its frequency marks and its heights are exact.
    static constexpr float kLeft = 622, kRight = 2000, kGround = 638, kFull = 436;
    [[nodiscard]] static float freqX(double hz) noexcept;
    [[nodiscard]] static float levelY(double db) noexcept;

    ~Scene() { shutdown(); }
    // How much is drawn. Slow graphics get fewer lines and no soft light, never made-up ones.
    enum Quality { Light = 0, Medium = 1, Full = 2 };

    bool init(std::string* error);
    bool resize(float pixelsPerUnit, Quality q, std::string* error);
    void draw(const Landscape& land, double clock);            // leaves its own framebuffer bound; call before Renderer::beginFrame
    void place(hc::ui::Renderer& r) const;                     // between beginFrame and endFrame
    // For graphics cards that cannot do the above: the same real levels as plain lines in perspective.
    static void drawPlain(hc::ui::Renderer& r, const Landscape& land);
    void shutdown() noexcept;
    [[nodiscard]] bool ready() const noexcept { return scene_.tex != 0; }
    [[nodiscard]] Quality quality() const noexcept { return quality_; }

private:
    struct Target { unsigned fbo = 0, tex = 0; int w = 0, h = 0; };
    bool target(Target& t, int w, int h);
    static void drop(Target& t) noexcept;
    void upload(const Landscape& land);

    unsigned lines_ = 0, post_ = 0, vao_ = 0, data_ = 0;
    int uNow_ = -1, uNewest_ = -1, uView_ = -1, uMode_ = -1, uStep_ = -1, uClock_ = -1, uPostMode_ = -1, uTexel_ = -1;
    Target scene_, half_, halfB_, small_, smallB_, final_;
    Quality quality_ = Full;
    float scale_ = 0;
    std::int64_t uploaded_ = 0;
    const Landscape* last_ = nullptr;
};

} // namespace hsc
