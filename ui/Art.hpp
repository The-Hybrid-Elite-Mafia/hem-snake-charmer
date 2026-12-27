#pragma once
// =============================================================================
//  The panel's pictures: Steven's HEM art, arranged for this panel by tools/art/make_sheet.py.
//    panel.jpg  the empty plate (frame, chrome, glass, circuit board)
//    panel-standalone.jpg  the same with room for the AUDIO button
//    sheet.png  the moving parts, and the crown and snake
//  There are no numbers, names or settings in them: those are always drawn live.
// =============================================================================
#include "hybrid/ui/Renderer.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace hsc {

namespace art {
using hc::ui::Sprite;
// This panel fills The Hybrid Core's sprite table with its own sheet.
inline constexpr Sprite kKnobCyan = Sprite::Socket, kCapCyan = Sprite::HemKnobCyan, kKnobAmber = Sprite::KnobBody, kCapAmber = Sprite::HemKnobAmber;
inline constexpr Sprite kPowerOn = Sprite::HemPowerOn, kPowerOff = Sprite::HemPowerOff;
inline constexpr Sprite kSquareCyan = Sprite::HemSquareOn, kSquareOff = Sprite::HemSquareOff, kSquareAmber = Sprite::ButtonLens;
inline constexpr Sprite kLedOff = Sprite::HemLedOff, kLedAmber = Sprite::HemLedOn, kLedCyan = Sprite::LedSegment;
inline constexpr Sprite kCrown = Sprite::IconSine, kSnakeOff = Sprite::IconWave, kSnakeOn = Sprite::IconInput;
}

class Art {
public:
    // Shared by every open window of this process, freed with the last one.
    [[nodiscard]] static std::shared_ptr<const Art> load(const std::filesystem::path& dir, bool standalone, std::string* error);
    bool upload(hc::ui::Renderer& r, std::string* error) const;                       // the parts, once
    bool uploadPlate(hc::ui::Renderer& r, int width, int height, std::string* error) const;   // the plate, made for this window size

private:
    hc::ui::Image      plate_;
    hc::ui::PartsAtlas parts_;
};

} // namespace hsc
