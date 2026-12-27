#pragma once
// =============================================================================
//  Windows microphone / line input (WASAPI shared mode, 48 kHz stereo). Hybrid Core has Windows
//  output but no Windows input, so this part lives here.
//  open/start/close: message thread. A thread of its own feeds the bridge.
// =============================================================================
#include "InputBridge.hpp"

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <atomic>
#include <string>
#include <thread>

namespace hsc {

class WasapiInput {
public:
    ~WasapiInput() { close(); }
    bool open(const std::wstring& deviceId, std::string* error);   // "" = the Windows default
    bool start(InputBridge& bridge, std::string* error);
    void close() noexcept;
    [[nodiscard]] bool lost() const noexcept { return lost_.load(std::memory_order_relaxed); }

private:
    void run(InputBridge& bridge) noexcept;

    Microsoft::WRL::ComPtr<IAudioClient>        client_;
    Microsoft::WRL::ComPtr<IAudioCaptureClient> capture_;
    HANDLE            event_ = nullptr;
    std::thread       thread_;
    std::atomic<bool> stop_{false}, lost_{false};
};

} // namespace hsc
