#pragma once
// =============================================================================
//  The live panel in a real window (Windows). Sits inside a host's window for the plugin and
//  inside our own frame for the standalone. Also draws off-screen for pictures.
//  One thread: the one that owns the window.
// =============================================================================
#include "Art.hpp"
#include "Panel.hpp"

#include "hybrid/ui/FontAtlas.hpp"
#include "hybrid/ui/GlWindow.hpp"
#include "hybrid/ui/Image.hpp"
#include "hybrid/ui/Renderer.hpp"

#include <windows.h>

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace hsc {

class PanelWindow {
public:
    PanelWindow() = default;
    ~PanelWindow() { close(); }
    PanelWindow(const PanelWindow&)            = delete;
    PanelWindow& operator=(const PanelWindow&) = delete;

    bool openChild(HWND parent, PanelHost& host, const std::filesystem::path& fontDir, int w, int h, std::string* error);
    bool openHidden(PanelHost& host, const std::filesystem::path& fontDir, int w, int h, std::string* error);
    void resize(int w, int h);
    void close() noexcept;

    [[nodiscard]] bool  isOpen() const noexcept { return open_; }
    [[nodiscard]] HWND  handle() const noexcept { return static_cast<HWND>(window_.nativeHandle()); }
    [[nodiscard]] Panel* panel() noexcept { return panel_.get(); }
    [[nodiscard]] hc::ui::Image snapshot();
    [[nodiscard]] RECT  toPixels(const Rect& design) const noexcept;   // client pixels
    std::function<void()> onAudioButton;                              // standalone

private:
    bool setUp(PanelHost& host, const std::filesystem::path& fontDir, int w, int h, std::string* error);
    bool layout(std::string* error);
    void frame();
    void input();
    void openEdit(const Panel::TypeRequest& request);
    void closeEdit(bool keep);
    static LRESULT CALLBACK editProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR self);
    static LRESULT CALLBACK viewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR self);

    hc::ui::GlWindow  window_;
    hc::ui::Renderer  renderer_;
    hc::ui::FontAtlas font_;
    std::optional<hc::ui::FontSet> fonts_;
    hc::ui::Canvas    canvas_;
    std::unique_ptr<Panel> panel_;
    std::chrono::steady_clock::time_point last_{}, next_{};
    int   w_ = 0, h_ = 0;
    std::shared_ptr<const Art> art_;
    int   plateW_ = 0;
    float fontScale_ = 0;
    bool  open_ = false, child_ = false, busy_ = false;

    HWND    edit_ = nullptr;
    HFONT   editFont_ = nullptr;
    HBRUSH  editBrush_ = nullptr;
    ParamId editId_ = ParamId::Cutoff;
    enum class EditEnd { None, Keep, Cancel } editEnd_ = EditEnd::None;
};

} // namespace hsc
