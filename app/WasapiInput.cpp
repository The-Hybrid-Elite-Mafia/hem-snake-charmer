#include "WasapiInput.hpp"

#include "hybrid/core/RealtimeThread.hpp"
#include "hybrid/io/DeviceProbe.hpp"

#include <cstdio>

namespace hsc {
namespace {
constexpr DWORD kAutoConvert = 0x80000000u, kGoodConverter = 0x08000000u;   // AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, ..._SRC_DEFAULT_QUALITY
bool fail(std::string* error, const char* what, HRESULT hr) {
    char b[96];
    std::snprintf(b, sizeof b, "%s (0x%08lX)", what, static_cast<unsigned long>(hr));
    if (error) *error = b;
    return false;
}
} // namespace

bool WasapiInput::open(const std::wstring& id, std::string* error) {
    close();
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> list;
    Microsoft::WRL::ComPtr<IMMDevice> device;
    HRESULT hr = ::CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&list));
    if (FAILED(hr)) return fail(error, "no Windows audio", hr);
    hr = id.empty() ? list->GetDefaultAudioEndpoint(eCapture, eConsole, &device) : list->GetDevice(id.c_str(), &device);
    if (FAILED(hr)) return fail(error, "input not found", hr);
    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client_.ReleaseAndGetAddressOf()));
    if (FAILED(hr)) return fail(error, "input would not open", hr);
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    f.nChannels = 2;
    f.nSamplesPerSec = 48000;
    f.wBitsPerSample = 32;
    f.nBlockAlign = 8;
    f.nAvgBytesPerSec = 48000 * 8;
    hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | kAutoConvert | kGoodConverter, 200000, 0, &f, nullptr);
    if (FAILED(hr)) { close(); return fail(error, "input would not start (is the microphone allowed in Windows?)", hr); }
    event_ = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_ || FAILED(hr = client_->SetEventHandle(event_)) || FAILED(hr = client_->GetService(IID_PPV_ARGS(&capture_)))) {
        close();
        return fail(error, "input would not start", hr);
    }
    return true;
}

bool WasapiInput::start(InputBridge& bridge, std::string* error) {
    if (!capture_) return false;
    stop_ = false;
    lost_ = false;
    if (const HRESULT hr = client_->Start(); FAILED(hr)) { close(); return fail(error, "input would not start", hr); }
    thread_ = std::thread([this, &bridge] { run(bridge); });
    return true;
}

void WasapiInput::run(InputBridge& bridge) noexcept {
    hc::io::ComApartment com(hc::io::Apartment::MultiThreaded);
    hc::rt::RealtimeThreadScope rt;
    while (!stop_.load(std::memory_order_acquire)) {
        if (::WaitForSingleObject(event_, 200) != WAIT_OBJECT_0) continue;   // some inputs send nothing while silent
        for (;;) {
            UINT32 frames = 0;
            BYTE* data = nullptr;
            DWORD flags = 0;
            HRESULT hr = capture_->GetNextPacketSize(&frames);
            if (SUCCEEDED(hr) && frames == 0) break;
            if (SUCCEEDED(hr)) hr = capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(hr)) { lost_ = true; return; }
            const auto* f = reinterpret_cast<const float*>(data);
            const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
            for (UINT32 i = 0; i < frames; ++i) bridge.push(silent ? InputBridge::Frame{} : InputBridge::Frame{f[2 * i], f[2 * i + 1]});
            if (FAILED(capture_->ReleaseBuffer(frames))) { lost_ = true; return; }
        }
    }
}

void WasapiInput::close() noexcept {
    stop_ = true;
    if (event_) ::SetEvent(event_);
    if (thread_.joinable()) thread_.join();
    if (client_) client_->Stop();
    capture_.Reset();
    client_.Reset();
    if (event_) { ::CloseHandle(event_); event_ = nullptr; }
}

} // namespace hsc
