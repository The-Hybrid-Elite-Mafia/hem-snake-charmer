#include "AudioHost.hpp"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace hsc {
namespace {

std::string narrow(const std::wstring& w) {
    std::string s(static_cast<std::size_t>(::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    return s;
}
std::wstring widen(const std::string& s) {
    std::wstring w(static_cast<std::size_t>(::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}
std::string why(const hc::io::BackendError& e) { return std::string(e.stage) + ", code " + std::to_string(e.code); }

} // namespace

AudioHost::AudioHost(std::filesystem::path settingsFile) : file_(std::move(settingsFile)) {
    load();
    engine_.setTelemetry(telemetry_.get());
}

// ---- remembered positions -------------------------------------------------------------------------
void AudioHost::load() {
    std::ifstream f(file_, std::ios::binary);
    std::stringstream all;
    all << f.rdbuf();
    const std::string text = all.str();
    if (const auto v = loadState(text)) params_.storeAll(*v);
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        const auto number = [&] { int n = 0; for (char c : v) if (c >= '0' && c <= '9' && n < 1000) n = n * 10 + (c - '0'); return n; };
        if (k == "audio.kind") choice_.kind = v == "asio" ? AudioChoice::Kind::Asio : v == "windows" ? AudioChoice::Kind::Windows : AudioChoice::Kind::None;
        else if (k == "audio.device") choice_.device = widen(v);
        else if (k == "audio.input") choice_.input = widen(v);
        else if (k == "audio.in_first") choice_.inFirst = number();
        else if (k == "audio.in_stereo") choice_.inStereo = number() != 0;
        else if (k == "audio.out_first") choice_.outFirst = number();
        else if (k == "audio.live") choice_.live = number() != 0;
    }
}

void AudioHost::save() {
    std::string t = saveState(params_.load());
    const AudioChoice& c = wanted_ ? *wanted_ : choice_;
    t += std::string("audio.kind=") + (c.kind == AudioChoice::Kind::Asio ? "asio" : c.kind == AudioChoice::Kind::Windows ? "windows" : "none") + "\n";
    t += "audio.device=" + narrow(c.device) + "\naudio.input=" + narrow(c.input) + "\n";
    t += "audio.in_first=" + std::to_string(c.inFirst) + "\naudio.in_stereo=" + (c.inStereo ? "1" : "0") + "\n";
    t += "audio.out_first=" + std::to_string(c.outFirst) + "\naudio.live=" + (c.live ? "1" : "0") + "\n";
    if (t == saved_) return;
    std::error_code ec;
    std::filesystem::create_directories(file_.parent_path(), ec);
    const std::filesystem::path temp = file_.wstring() + L".new";   // a crash half way never damages the old file
    {
        std::ofstream f(temp, std::ios::binary | std::ios::trunc);
        f << t;
        if (!f.flush()) return;
    }
    if (::MoveFileExW(temp.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING)) saved_ = t;
}

// ---- opening and closing -----------------------------------------------------------------------------
void AudioHost::start() {
    if (choice_.kind != AudioChoice::Kind::None) {
        const AudioChoice mine = choice_;
        if (select(mine)) return;
        wanted_ = mine;
    }
    for (const auto& d : hc::io::enumerateAsioDrivers()) {
        if (d.dllPath.empty()) continue;
        AudioChoice c;
        c.kind = AudioChoice::Kind::Asio;
        c.device = d.name;
        if (select(c)) return;
    }
    AudioChoice c;
    c.kind = AudioChoice::Kind::Windows;
    c.live = false;   // laptop mic into laptop speakers would howl: the input waits for a yes
    (void)select(c);
}

void AudioHost::stop() noexcept {
    asio_.close();
    windowsOut_.close();
    windowsIn_.close();
    bridge_.clear();
    running_ = false;
    inputs_ = outputs_ = 0;
}

void AudioHost::setRouting(int inFirst, bool inStereo, int outFirst, bool live) {
    choice_.inFirst = inFirst;
    choice_.inStereo = inStereo;
    choice_.outFirst = outFirst;
    choice_.live = live;
    inFirst_ = inFirst;
    inStereo_ = inStereo;
    outFirst_ = outFirst;
    live_ = live;
}

bool AudioHost::select(const AudioChoice& c) {
    stop();
    choice_ = c;
    setRouting(c.inFirst, c.inStereo, c.outFirst, c.live);
    ParamValues v = params_.load();
    engine_.setParams(v);
    std::string inputNote;

    if (c.kind == AudioChoice::Kind::Asio) {
        useBridge_ = false;
        hc::io::AsioDuplex::Options o;
        o.driverName = c.device;
        const auto cfg = asio_.open(o, *this);
        if (!cfg) { status_ = "ASIO: " + narrow(c.device) + " did not open (" + why(cfg.error()) + ")"; return false; }
        inputs_ = static_cast<int>(cfg->numInputs);
        outputs_ = static_cast<int>(cfg->numOutputs);
        if (const auto ok = asio_.start(); !ok) { status_ = "ASIO: " + narrow(c.device) + " did not start (" + why(ok.error()) + ")"; stop(); return false; }
        status_ = "ASIO: " + narrow(c.device) + ", 48 kHz";
    } else if (c.kind == AudioChoice::Kind::Windows) {
        useBridge_ = true;
        std::string err;
        const bool in = windowsIn_.open(c.input, &err) && windowsIn_.start(bridge_, &err);
        if (!in) inputNote = ", " + err;
        hc::io::WasapiSharedOutput::Options o;
        o.deviceId = c.device;
        const auto cfg = windowsOut_.open(o, *this);
        if (!cfg) { status_ = "No audio device found"; stop(); return false; }
        inputs_ = in ? 2 : 0;
        outputs_ = static_cast<int>(cfg->numOutputs);
        if (const auto ok = windowsOut_.start(); !ok) { status_ = "Windows audio did not start (" + why(ok.error()) + ")"; stop(); return false; }
        status_ = "Windows audio, 48 kHz" + inputNote;
    } else {
        return false;
    }
    running_ = true;
    return true;
}

void AudioHost::service() {
    using namespace hc::io;
    save();
    if (running_) {
        const std::uint32_t e = choice_.kind == AudioChoice::Kind::Asio ? asio_.takeEvents() : windowsOut_.takeEvents();
        if ((e & (StreamEvent::DeviceLost | StreamEvent::ResetRequest | StreamEvent::ThreadFault | StreamEvent::SampleRateMoved)) != 0 || windowsIn_.lost()) {
            const AudioChoice again = choice_;
            if (!select(again)) retry_ = 0;
        }
    } else if (choice_.kind != AudioChoice::Kind::None && ++retry_ >= 6) {   // every 3 seconds: is it back?
        retry_ = 0;
        const AudioChoice again = choice_;
        (void)select(again);
    }
}

// ---- the audio thread ------------------------------------------------------------------------------------
void AudioHost::prepare(const hc::io::StreamConfig& config) {
    engine_.prepare(config.sampleRate, 2);
    liveFade_.setTime(tuning::kSwitchFadeMs, config.sampleRate);
    liveFade_.target(live_);
    liveFade_.jump();
}

void AudioHost::process(const float* const* in, std::uint32_t nIn, float* const* out, std::uint32_t nOut, std::uint32_t frames) noexcept {
    ParamValues v;
    if (params_.takeChanges(v)) engine_.setParams(v);
    liveFade_.target(live_.load(std::memory_order_relaxed));
    const auto a = static_cast<std::uint32_t>(inFirst_.load(std::memory_order_relaxed));
    const std::uint32_t b = inStereo_.load(std::memory_order_relaxed) ? a + 1 : a;
    const auto ol = static_cast<std::uint32_t>(outFirst_.load(std::memory_order_relaxed)), orr = ol + 1;

    for (std::uint32_t pos = 0; pos < frames;) {
        const std::uint32_t n = std::min(kChunk, frames - pos);
        if (useBridge_) {
            bridge_.pull(l_.data(), r_.data(), n);
            if (a == b) for (std::uint32_t i = 0; i < n; ++i) (a == 0 ? r_ : l_)[i] = (a == 0 ? l_ : r_)[i];
        } else {
            if (a < nIn) std::copy_n(in[a] + pos, n, l_.data()); else std::fill_n(l_.data(), n, 0.0f);
            if (b < nIn) std::copy_n(in[b] + pos, n, r_.data()); else std::fill_n(r_.data(), n, 0.0f);
        }
        for (std::uint32_t i = 0; i < n; ++i) {
            const auto g = static_cast<float>(liveFade_.next());
            l_[i] *= g;
            r_[i] *= g;
        }
        float* io[2] = {l_.data(), r_.data()};
        engine_.process<float>(io, io, static_cast<int>(n));
        for (std::uint32_t c = 0; c < nOut; ++c) {
            if (c == ol) std::copy_n(l_.data(), n, out[c] + pos);
            else if (c == orr) std::copy_n(r_.data(), n, out[c] + pos);
            else std::fill_n(out[c] + pos, n, 0.0f);
        }
        pos += n;
    }
}

} // namespace hsc
