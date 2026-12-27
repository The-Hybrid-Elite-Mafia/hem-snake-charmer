// =============================================================================
//  HEM Snake Charmer, standalone. One window, the same panel as the plugin, ASIO.
//  Test options (used by the build robots only):  --exit-after <seconds>  --picture <file.png>
// =============================================================================
#include "AudioHost.hpp"
#include "PanelWindow.hpp"
#include "Sizing.hpp"

#include "asiosys.h"
#include "asio.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace hsc;

namespace {

constexpr wchar_t kClass[] = L"HEMSnakeCharmerWindow", kTitle[] = L"HEM Snake Charmer";
constexpr UINT_PTR kServiceTimer = 1;

struct App {
    std::unique_ptr<AudioHost> audio;
    PanelWindow panel;
    HWND frame = nullptr;
    double exitAfter = 0;
    std::filesystem::path picture;
    ULONGLONG started = 0;
    bool menuOpen = false;
};
App* gApp = nullptr;

std::filesystem::path exeFolder() {
    std::wstring p(32768, L'\0');
    p.resize(::GetModuleFileNameW(nullptr, p.data(), static_cast<DWORD>(p.size())));
    return std::filesystem::path(p).parent_path();
}
std::filesystem::path settingsFile() {
    PWSTR p = nullptr;
    std::filesystem::path out;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p))) out = p;
    ::CoTaskMemFree(p);
    return out / L"HEM Snake Charmer" / L"settings.txt";
}

// ---- the AUDIO menu --------------------------------------------------------------------------------
void audioMenu(App& app) {
    if (app.menuOpen) return;
    app.menuOpen = true;
    AudioHost& host = *app.audio;
    const AudioChoice now = host.choice();
    std::vector<AudioChoice> picks;   // command id - 1 -> what it selects
    enum : UINT { kLive = 9001, kDriverPanel = 9002 };
    auto add = [&](HMENU m, const std::wstring& text, const AudioChoice& c, bool on) {
        picks.push_back(c);
        std::wstring t;
        for (wchar_t ch : text) { t.push_back(ch); if (ch == L'&') t.push_back(L'&'); }
        ::AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), picks.size(), t.c_str());
    };
    auto label = [](HMENU m, const wchar_t* t) { ::AppendMenuW(m, MF_STRING | MF_DISABLED, 0, t); };

    HMENU menu = ::CreatePopupMenu(), inMenu = ::CreatePopupMenu(), outMenu = ::CreatePopupMenu();
    label(menu, L"ASIO");
    int found = 0;
    for (const auto& d : hc::io::enumerateAsioDrivers()) {
        if (d.dllPath.empty()) continue;
        AudioChoice c;
        c.kind = AudioChoice::Kind::Asio;
        c.device = d.name;
        const bool on = now.kind == c.kind && now.device == d.name;
        if (on) c = now;
        add(menu, d.name, c, on);
        ++found;
    }
    if (!found) label(menu, L"(no ASIO driver on this PC)");
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    label(menu, L"Windows audio (more delay)");
    const auto ends = hc::io::enumerateWasapi();
    const bool win = now.kind == AudioChoice::Kind::Windows;
    auto windowsPick = [&](bool output, const std::wstring& id) {
        AudioChoice c = win ? now : AudioChoice{};
        c.kind = AudioChoice::Kind::Windows;
        if (!win) c.live = false;
        (output ? c.device : c.input) = id;
        return c;
    };
    add(menu, L"Windows default output", windowsPick(true, L""), win && now.device.empty());
    if (ends) for (const auto& e : *ends) if (e.flow == hc::io::Flow::Render) add(menu, e.name, windowsPick(true, e.id), win && now.device == e.id);
    ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    if (win) {
        add(inMenu, L"Windows default input", windowsPick(false, L""), now.input.empty());
        if (ends) for (const auto& e : *ends) if (e.flow == hc::io::Flow::Capture) add(inMenu, e.name, windowsPick(false, e.id), now.input == e.id);
        ::AppendMenuW(inMenu, MF_SEPARATOR, 0, nullptr);
    }
    const int nIn = host.inputs(), nOut = host.outputs();
    for (int i = 0; i < nIn; ++i) {
        AudioChoice c = now;
        c.inFirst = i;
        c.inStereo = false;
        add(inMenu, L"Input " + std::to_wstring(i + 1), c, !now.inStereo && now.inFirst == i);
    }
    for (int i = 0; i + 1 < nIn; i += 2) {
        AudioChoice c = now;
        c.inFirst = i;
        c.inStereo = true;
        add(inMenu, L"Inputs " + std::to_wstring(i + 1) + L" + " + std::to_wstring(i + 2) + L" (stereo)", c, now.inStereo && now.inFirst == i);
    }
    for (int i = 0; i + 1 < nOut; i += 2) {
        AudioChoice c = now;
        c.outFirst = i;
        add(outMenu, L"Outputs " + std::to_wstring(i + 1) + L" + " + std::to_wstring(i + 2), c, now.outFirst == i);
    }
    ::AppendMenuW(menu, MF_POPUP | (::GetMenuItemCount(inMenu) ? 0 : MF_GRAYED), reinterpret_cast<UINT_PTR>(inMenu), L"Input");
    ::AppendMenuW(menu, MF_POPUP | (::GetMenuItemCount(outMenu) ? 0 : MF_GRAYED), reinterpret_cast<UINT_PTR>(outMenu), L"Output");
    ::AppendMenuW(menu, MF_STRING | (now.live ? MF_CHECKED : 0), kLive, L"Let the input through");
    if (now.kind == AudioChoice::Kind::Asio && host.running()) ::AppendMenuW(menu, MF_STRING, kDriverPanel, L"ASIO driver settings...");

    RECT r = app.panel.toPixels(Panel::audioButton());
    ::MapWindowPoints(app.panel.handle(), nullptr, reinterpret_cast<POINT*>(&r), 2);
    const UINT cmd = static_cast<UINT>(::TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTALIGN | TPM_TOPALIGN, r.right, r.bottom, 0, app.frame, nullptr));
    ::DestroyMenu(menu);   // takes the two sub-menus with it
    app.menuOpen = false;

    if (cmd == kLive) host.setRouting(now.inFirst, now.inStereo, now.outFirst, !now.live);
    else if (cmd == kDriverPanel) (void)ASIOControlPanel();
    else if (cmd >= 1 && cmd <= picks.size()) {
        const AudioChoice& c = picks[cmd - 1];
        if (host.running() && c.kind == now.kind && c.device == now.device && c.input == now.input) host.setRouting(c.inFirst, c.inStereo, c.outFirst, c.live);
        else (void)host.select(c);
    }
    host.save();
}

LRESULT CALLBACK frameProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    App* app = gApp;
    if (!app) return ::DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) app->panel.resize(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_SIZING: {   // the panel keeps its shape while the edge is dragged
        auto* r = reinterpret_cast<RECT*>(lp);
        RECT border{};
        ::AdjustWindowRectExForDpi(&border, WS_OVERLAPPEDWINDOW, FALSE, 0, ::GetDpiForWindow(h));
        const float bw = static_cast<float>(border.right - border.left), bh = static_cast<float>(border.bottom - border.top);
        const float w = static_cast<float>(r->right - r->left) - bw, ht = static_cast<float>(r->bottom - r->top) - bh;
        float s = wp == WMSZ_TOP || wp == WMSZ_BOTTOM ? ht / Panel::kH : w / Panel::kW;
        s = std::clamp(s, kMinPanelScale, kMaxPanelScale);
        const LONG nw = std::lround(Panel::kW * s + bw), nh = std::lround(Panel::kH * s + bh);
        if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r->left = r->right - nw; else r->right = r->left + nw;
        if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - nh; else r->bottom = r->top + nh;
        return TRUE;
    }
    case WM_DPICHANGED: {
        const auto* r = reinterpret_cast<const RECT*>(lp);
        ::SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEWHEEL: return app->panel.handle() ? ::SendMessageW(app->panel.handle(), msg, wp, lp) : 0;
    case WM_TIMER:
        app->audio->service();
        if (app->exitAfter > 0 && static_cast<double>(::GetTickCount64() - app->started) > app->exitAfter * 1000.0) {
            if (!app->picture.empty()) (void)hc::ui::writePng(app->picture, app->panel.snapshot());
            ::PostMessageW(h, WM_CLOSE, 0, 0);
        }
        return 0;
    case WM_CLOSE:
        ::KillTimer(h, kServiceTimer);
        app->audio->save();
        app->audio->stop();
        app->panel.close();
        ::DestroyWindow(h);
        return 0;
    case WM_ENDSESSION:
        if (wp) app->audio->save();
        return 0;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    default: return ::DefWindowProcW(h, msg, wp, lp);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    const HANDLE one = ::CreateMutexW(nullptr, TRUE, L"HEM Snake Charmer is running");
    if (one && ::GetLastError() == ERROR_ALREADY_EXISTS) {   // already open: bring it to the front
        if (HWND w = ::FindWindowW(kClass, nullptr)) {
            if (::IsIconic(w)) ::ShowWindow(w, SW_RESTORE);
            ::SetForegroundWindow(w);
        }
        ::CloseHandle(one);
        return 0;
    }
    hc::io::ComApartment com(hc::io::Apartment::SingleThreaded);   // ASIO drivers live on this thread

    App app;
    int argc = 0;
    if (LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc)) {
        for (int i = 1; i + 1 < argc; ++i) {
            if (std::wstring(argv[i]) == L"--exit-after") app.exitAfter = ::_wtof(argv[i + 1]);
            if (std::wstring(argv[i]) == L"--picture") app.picture = argv[i + 1];
        }
        ::LocalFree(argv);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = frameProc;
    wc.hInstance = inst;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = ::LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClass;
    ::RegisterClassExW(&wc);

    RECT work{0, 0, 1920, 1080};
    ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const UINT dpi = ::GetDpiForSystem();
    const float s = openingScale(Panel::kW, Panel::kH, Panel::kScale100, static_cast<float>(dpi) / 96.0f, static_cast<float>(work.right - work.left), static_cast<float>(work.bottom - work.top));
    RECT r{0, 0, std::lround(Panel::kW * s), std::lround(Panel::kH * s)};
    ::AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    const int w = r.right - r.left, h = r.bottom - r.top;
    app.frame = ::CreateWindowExW(0, kClass, kTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, work.left + (work.right - work.left - w) / 2, work.top + (work.bottom - work.top - h) / 2,
                                  w, h, nullptr, nullptr, inst, nullptr);
    if (!app.frame) return 1;

    app.audio = std::make_unique<AudioHost>(settingsFile());
    RECT c{};
    ::GetClientRect(app.frame, &c);
    std::string err;
    if (!app.panel.openChild(app.frame, *app.audio, exeFolder() / "fonts", c.right, c.bottom, &err)) {
        if (app.exitAfter <= 0) ::MessageBoxA(app.frame, ("The window could not be drawn: " + err).c_str(), "HEM Snake Charmer", MB_ICONERROR);
        return 2;
    }
    app.panel.onAudioButton = [&app] { audioMenu(app); };
    gApp = &app;
    ::ShowWindow(app.frame, show);
    app.audio->start();
    app.started = ::GetTickCount64();
    ::SetTimer(app.frame, kServiceTimer, 500, nullptr);

    MSG msg;
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    gApp = nullptr;
    if (one) ::CloseHandle(one);
    return static_cast<int>(msg.wParam);
}
