#include "PanelWindow.hpp"

#include <commctrl.h>

#include <algorithm>
#include <cmath>

namespace hsc {
namespace {
constexpr UINT kFrameMs = 15;                     // Windows rounds this to 15.6 ms: 60 pictures a second and a bit
constexpr double kBusyMs = 7.0, kEasyMs = 2.5;    // OUR CHOICE  a picture slower than this gets fewer lines; faster than this may get more
std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }   // our own ASCII text
}

bool PanelWindow::layout(std::string* error) {
    canvas_ = hc::ui::Canvas{};
    canvas_.scale = std::min(static_cast<float>(w_) / Panel::kW, static_cast<float>(h_) / Panel::kH);
    canvas_.offsetX = std::round((static_cast<float>(w_) - Panel::kW * canvas_.scale) * 0.5f);
    canvas_.offsetY = std::round((static_cast<float>(h_) - Panel::kH * canvas_.scale) * 0.5f);
    canvas_.pixelW = static_cast<float>(w_);
    canvas_.pixelH = static_cast<float>(h_);
    if (std::fabs(canvas_.scale - fontScale_) > 0.002f) {   // letters are always made for this exact size
        if (!font_.bake(*fonts_, canvas_.scale)) { if (error) *error = "could not prepare the letters"; return false; }
        if (!renderer_.setFont(font_, error)) return false;
        fontScale_ = canvas_.scale;
    }
    const int plateW = std::lround(Panel::kW * canvas_.scale), plateH = std::lround(Panel::kH * canvas_.scale);
    if (plateW != plateW_) {
        if (!art_->uploadPlate(renderer_, plateW, plateH, error)) return false;
        plateW_ = plateW;
    }
    if (!renderer_.setTargetSize(w_, h_, error)) return false;
    renderer_.beginStatic(canvas_);
    panel_->drawStatic(renderer_);
    renderer_.endStatic();
    setScene();
    return true;
}

// Finest picture first; what the graphics card refuses becomes plain lines from the same levels.
void PanelWindow::setScene() {
    if (plain_) { scene_.shutdown(); return; }
    std::string why;
    if (scene_.resize(canvas_.scale, quality_, &why)) return;
    if ((scene_.init(&why) && scene_.resize(canvas_.scale, quality_, &why))) return;
    scene_.shutdown();
    ::OutputDebugStringA(("HEM Snake Charmer 3D: " + why + "\n").c_str());
}

void PanelWindow::drawPlain(bool on) {
    window_.makeCurrent();
    plain_ = on;
    setScene();
    window_.restoreContext();
}

// Slow graphics: fewer lines, then no soft light. The levels shown stay the same real ones.
void PanelWindow::pace(double seconds) {
    const double ms = seconds * 1000;
    spent_ = settled_ == 0 ? ms : spent_ + 0.08 * (ms - spent_);
    ++settled_;
    if (!scene_.ready()) return;
    Scene::Quality to = quality_;
    if (settled_ > (spent_ > 4 * kBusyMs ? 4 : 30) && spent_ > kBusyMs && quality_ != Scene::Light) { to = static_cast<Scene::Quality>(quality_ - 1); patience_ *= 2; }
    else if (settled_ > static_cast<int>(patience_ * 60) && spent_ < kEasyMs && quality_ != Scene::Full) to = static_cast<Scene::Quality>(quality_ + 1);
    if (to == quality_) return;
    quality_ = to;
    settled_ = 0;
    window_.makeCurrent();
    setScene();
    window_.restoreContext();
}

void PanelWindow::paint(bool toWindow) {
    panel_->drawScene(scene_);
    renderer_.beginFrame(canvas_);
    panel_->draw(renderer_, scene_);
    if (toWindow) renderer_.endFrame(0);
    else renderer_.endFrameToCapture();
}

bool PanelWindow::setUp(PanelHost& host, const std::filesystem::path& fontDir, int w, int h, std::string* error) {
    fonts_ = hc::ui::FontSet::load(fontDir, error);
    if (!fonts_) return false;
    art_ = Art::load(fontDir.parent_path() / "art", host.standalone(), error);   // next to the fonts folder
    if (!art_) return false;
    if (!renderer_.init(8, error) || !art_->upload(renderer_, error)) return false;
    panel_ = std::make_unique<Panel>(host);
    w_ = w;
    h_ = h;
    fontScale_ = 0;
    plateW_ = 0;
    quality_ = Scene::Full;
    settled_ = 0;
    patience_ = 10;
    frames_ = 0;
    if (!layout(error)) return false;
    last_ = std::chrono::steady_clock::now();
    open_ = true;
    return true;
}

bool PanelWindow::openChild(HWND parent, PanelHost& host, const std::filesystem::path& fontDir, int w, int h, std::string* error) {
    close();
    if (!window_.createChild(parent, w, h, error)) return false;
    child_ = true;
    const bool ok = setUp(host, fontDir, w, h, error);
    window_.restoreContext();
    if (!ok) { close(); return false; }
    ::SetWindowSubclass(handle(), &PanelWindow::viewProc, 1, reinterpret_cast<DWORD_PTR>(this));
    window_.setTimer(kFrameMs, [this] { frame(); });
    return true;
}

bool PanelWindow::openHidden(PanelHost& host, const std::filesystem::path& fontDir, int w, int h, std::string* error) {
    close();
    if (!window_.create(L"HEM Snake Charmer 3D picture", 64, 64, false, error)) return false;
    child_ = false;
    if (!setUp(host, fontDir, w, h, error)) { close(); return false; }
    return true;
}

void PanelWindow::resize(int w, int h) {
    w = std::max(64, w);
    h = std::max(36, h);
    if (!open_ || (w == w_ && h == h_)) return;
    closeEdit(false);
    window_.makeCurrent();
    if (child_) window_.resizeChild(w, h);
    w_ = w;
    h_ = h;
    std::string err;
    if (!layout(&err)) ::OutputDebugStringA(("HEM Snake Charmer 3D: " + err + "\n").c_str());
    window_.restoreContext();
}

void PanelWindow::close() noexcept {
    closeEdit(false);
    if (window_.nativeHandle()) {
        if (panel_) panel_->mouseUp();   // a knob still held: tell the host it was let go
        if (child_) ::RemoveWindowSubclass(handle(), &PanelWindow::viewProc, 1);
        window_.makeCurrent();
        scene_.shutdown();
        renderer_.shutdown();
        window_.restoreContext();
        window_.destroy();
    }
    panel_.reset();
    art_.reset();
    open_ = false;
}

void PanelWindow::input() {
    using E = hc::ui::InputEvent;
    for (const E& e : window_.takeEvents()) {
        const float x = canvas_.toDesignX(e.x), y = canvas_.toDesignY(e.y);
        switch (e.type) {
        case E::Type::MouseDown: closeEdit(true); panel_->mouseDown(x, y, e.doubleClick); break;
        case E::Type::MouseMove: panel_->mouseMove(x, y, e.fine); break;
        case E::Type::MouseUp:   panel_->mouseUp(); break;
        case E::Type::Wheel:     panel_->wheel(x, y, e.wheel, e.fine); break;
        default: break;
        }
    }
}

void PanelWindow::frame() {
    if (!open_ || busy_) return;
    busy_ = true;
    if (editEnd_ != EditEnd::None) closeEdit(editEnd_ == EditEnd::Keep);
    input();
    const auto now = std::chrono::steady_clock::now();
    const bool due = now >= next_;   // slow graphics: clicks are always taken at once, only drawing waits, so the host keeps at least half the time
    panel_->update(std::clamp(std::chrono::duration<double>(now - last_).count(), 0.0, 0.5));
    last_ = now;
    if (due && ::IsWindowVisible(handle())) {
        window_.makeCurrent();
        paint(true);
        window_.swap();
        window_.restoreContext();
        ++frames_;
        pace(std::chrono::duration<double>(std::chrono::steady_clock::now() - now).count());
    }
    if (const auto request = panel_->takeTypeRequest()) openEdit(*request);
    const bool audio = panel_->takeAudioClick();
    busy_ = false;
    if (due) {
        const auto done = std::chrono::steady_clock::now();
        next_ = done + (done - now);
        if (panel_->landscape().flat() && !panel_->busy()) next_ = std::max(next_, now + std::chrono::milliseconds(60));   // silence: only dust moves
    }
    if (audio && onAudioButton) onAudioButton();
}

hc::ui::Image PanelWindow::snapshot() {
    if (!open_) return {};
    window_.makeCurrent();
    paint(false);
    hc::ui::Image img = renderer_.capture();
    window_.restoreContext();
    return img;
}

RECT PanelWindow::toPixels(const Rect& d) const noexcept {
    return {std::lround(canvas_.offsetX + d.x * canvas_.scale), std::lround(canvas_.offsetY + d.y * canvas_.scale),
            std::lround(canvas_.offsetX + d.right() * canvas_.scale), std::lround(canvas_.offsetY + d.bottom() * canvas_.scale)};
}

// ---- typing a number: a real Windows text box over the readout ------------------------------------
void PanelWindow::openEdit(const Panel::TypeRequest& q) {
    closeEdit(false);
    const RECT r = toPixels(q.box);
    const int hBox = r.bottom - r.top;
    editFont_ = ::CreateFontW(-std::max(11, static_cast<int>(std::lround(28.0f * canvas_.scale))), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    const int inset = std::max(1, hBox / 14);
    edit_ = ::CreateWindowExW(0, L"EDIT", widen(q.text).c_str(), WS_CHILD | WS_VISIBLE | ES_CENTER | ES_AUTOHSCROLL, r.left + 2 * inset, r.top + inset,
                              r.right - r.left - 4 * inset, hBox - 2 * inset, handle(), nullptr, nullptr, nullptr);
    if (!edit_) return;
    editId_ = q.id;
    editEnd_ = EditEnd::None;
    ::SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), TRUE);
    ::SendMessageW(edit_, EM_SETLIMITTEXT, 24, 0);
    ::SetWindowSubclass(edit_, &PanelWindow::editProc, 2, reinterpret_cast<DWORD_PTR>(this));
    ::SetFocus(edit_);
    ::SendMessageW(edit_, EM_SETSEL, 0, -1);
}

void PanelWindow::closeEdit(bool keep) {
    if (!edit_) return;
    HWND e = std::exchange(edit_, nullptr);
    wchar_t text[64]{};
    ::GetWindowTextW(e, text, 63);
    ::RemoveWindowSubclass(e, &PanelWindow::editProc, 2);
    ::DestroyWindow(e);
    if (editFont_) { ::DeleteObject(editFont_); editFont_ = nullptr; }
    if (editBrush_) { ::DeleteObject(editBrush_); editBrush_ = nullptr; }
    editEnd_ = EditEnd::None;
    if (!keep || !panel_) return;
    std::string s;
    for (const wchar_t* c = text; *c; ++c) s.push_back(*c < 128 ? static_cast<char>(*c) : '?');
    panel_->typed(editId_, s);
}

LRESULT CALLBACK PanelWindow::editProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    auto* self = reinterpret_cast<PanelWindow*>(ref);
    switch (msg) {
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_KEYDOWN:
        if (wp == VK_RETURN) { self->editEnd_ = EditEnd::Keep; return 0; }
        if (wp == VK_ESCAPE) { self->editEnd_ = EditEnd::Cancel; return 0; }
        break;
    case WM_CHAR:
        if (wp == VK_RETURN || wp == VK_ESCAPE) return 0;   // no beep
        break;
    case WM_KILLFOCUS:
        if (self->editEnd_ == EditEnd::None) self->editEnd_ = EditEnd::Keep;
        break;
    default: break;
    }
    return ::DefSubclassProc(h, msg, wp, lp);
}

LRESULT CALLBACK PanelWindow::viewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    auto* self = reinterpret_cast<PanelWindow*>(ref);
    if (msg == WM_CTLCOLOREDIT) {
        const HDC dc = reinterpret_cast<HDC>(wp);
        ::SetTextColor(dc, RGB(255, 255, 255));
        ::SetBkColor(dc, RGB(12, 14, 16));
        if (!self->editBrush_) self->editBrush_ = ::CreateSolidBrush(RGB(12, 14, 16));
        return reinterpret_cast<LRESULT>(self->editBrush_);
    }
    return ::DefSubclassProc(h, msg, wp, lp);
}

} // namespace hsc
