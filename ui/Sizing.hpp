#pragma once
// How big the panel opens, in screen pixels per design unit.
#include <algorithm>

namespace hsc {

inline constexpr float kMinPanelScale = 0.30f, kMaxPanelScale = 2.0f;

// The largest scale that leaves room for the title bar and the host's own buttons.
[[nodiscard]] constexpr float fitScale(float panelW, float panelH, float workW, float workH) noexcept {
    return std::max(kMinPanelScale, std::min({kMaxPanelScale, 0.90f * workW / panelW, 0.85f * workH / panelH}));
}
// `zoom` is the Windows display zoom: 1.0 = 100 %.
[[nodiscard]] constexpr float openingScale(float panelW, float panelH, float at100, float zoom, float workW, float workH) noexcept {
    return std::max(kMinPanelScale, std::min(at100 * zoom, fitScale(panelW, panelH, workW, workH)));
}

} // namespace hsc
