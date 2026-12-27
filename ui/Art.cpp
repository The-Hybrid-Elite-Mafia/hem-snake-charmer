#include "Art.hpp"

#include <algorithm>
#include <mutex>

namespace hsc {

using namespace hc::ui;

std::shared_ptr<const Art> Art::load(const std::filesystem::path& dir, bool standalone, std::string* error) {
    static std::mutex guard;
    static std::weak_ptr<const Art> both[2];
    std::weak_ptr<const Art>& shared = both[standalone ? 1 : 0];
    const std::lock_guard lock(guard);
    if (auto a = shared.lock()) return a;
    auto plate = loadImageFile(dir / (standalone ? "panel-standalone.jpg" : "panel.jpg"), error);
    if (!plate) return nullptr;
    auto sheet = loadImageFile(dir / "sheet.png", error);
    if (!sheet) return nullptr;
    auto a = std::make_shared<Art>();
    a->plate_ = std::move(*plate);
    const float w = static_cast<float>(sheet->width), h = static_cast<float>(sheet->height);
    a->parts_.texture = buildMips(premultiply(*sheet));
    auto cut = [&](Sprite s, float x, float y, float cw, float ch, float slice = 0) {
        SpriteInfo& i = a->parts_.sprites[static_cast<std::size_t>(s)];
        i = {x / w, y / h, (x + cw) / w, (y + ch) / h, cw, ch, {slice, slice, slice, slice}};
    };
    // where make_sheet.py puts them
    cut(art::kCrown, 8, 8, 512, 512);
    cut(art::kKnobCyan, 540, 8, 256, 256);
    cut(art::kCapCyan, 804, 8, 256, 256);
    cut(art::kKnobAmber, 1068, 8, 256, 256);
    cut(art::kCapAmber, 1332, 8, 256, 256);
    cut(art::kPowerOn, 540, 272, 192, 192);
    cut(art::kPowerOff, 740, 272, 192, 192);
    cut(art::kSquareCyan, 940, 272, 128, 128, 40);
    cut(art::kSquareOff, 1076, 272, 128, 128, 40);
    cut(art::kSquareAmber, 1212, 272, 128, 128, 40);
    cut(art::kLedOff, 1348, 272, 96, 236);
    cut(art::kLedAmber, 1452, 272, 96, 236);
    cut(art::kLedCyan, 1556, 272, 96, 236);
    cut(art::kSnakeOff, 8, 536, 2014, 174);
    cut(art::kSnakeOn, 8, 726, 2014, 174);
    shared = a;
    return a;
}

bool Art::upload(Renderer& r, std::string* error) const { return r.setParts(parts_, error); }

bool Art::uploadPlate(Renderer& r, int width, int height, std::string* error) const {
    // no bigger than the graphics-memory budget allows; above that the card enlarges it a little
    const auto w = static_cast<std::uint32_t>(std::clamp(width, 1, 3072)), h = static_cast<std::uint32_t>(std::clamp(height, 1, 1728));
    return r.setPanel(buildMips(w < plate_.width ? resizeSrgb(plate_, w, h) : plate_), error);
}

} // namespace hsc
