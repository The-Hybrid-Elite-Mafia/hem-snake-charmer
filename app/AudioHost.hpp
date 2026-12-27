#pragma once
// =============================================================================
//  The standalone's audio: ASIO first, Windows audio (WASAPI) as the fallback, always 48 kHz.
//  Everything here is message-thread only except process().
// =============================================================================
#include "Engine.hpp"
#include "InputBridge.hpp"
#include "Panel.hpp"
#include "SharedParams.hpp"
#include "WasapiInput.hpp"

#include "hybrid/io/AsioDuplex.hpp"
#include "hybrid/io/AudioCallback.hpp"
#include "hybrid/io/DeviceProbe.hpp"
#include "hybrid/io/WasapiSharedOutput.hpp"

#include <atomic>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace hsc {

struct AudioChoice {
    enum class Kind { None, Asio, Windows } kind = Kind::None;
    std::wstring device;              // ASIO driver name, or Windows output id ("" = default)
    std::wstring input;               // Windows input id ("" = default)
    int  inFirst  = 0;                // first input channel
    bool inStereo = false;            // false: one microphone, sent to both sides
    int  outFirst = 0;
    bool live     = true;             // let the input through
};

class AudioHost final : public hc::io::AudioCallback, public PanelHost {
public:
    explicit AudioHost(std::filesystem::path settingsFile);
    ~AudioHost() override { stop(); }

    void start();                                   // saved device, else the first ASIO driver that opens, else Windows
    bool select(const AudioChoice& choice);         // false: could not open; the status says why
    bool pick(const AudioChoice& choice) { wanted_.reset(); return select(choice); }   // chosen in the menu: this one is remembered
    void setRouting(int inFirst, bool inStereo, int outFirst, bool live);
    void service();                                 // twice a second: lost devices, driver resets, saving
    void stop() noexcept;
    void save();

    [[nodiscard]] const AudioChoice& choice() const noexcept { return choice_; }
    [[nodiscard]] int  inputs() const noexcept { return inputs_; }
    [[nodiscard]] int  outputs() const noexcept { return outputs_; }
    [[nodiscard]] bool running() const noexcept { return running_; }

    // PanelHost
    double      normalized(ParamId id) const override { return toNormalized(info(id), params_.get(id)); }
    void        beginEdit(ParamId) override {}
    void        setNormalized(ParamId id, double n) override { params_.store(id, toPlain(info(id), n)); }
    void        endEdit(ParamId) override {}
    Telemetry*  telemetry() override { return running_ ? telemetry_.get() : nullptr; }
    bool        standalone() const override { return true; }
    std::string audioStatus() const override { return status_; }

    // AudioCallback
    void prepare(const hc::io::StreamConfig& config) override;
    void process(const float* const* in, std::uint32_t nIn, float* const* out, std::uint32_t nOut, std::uint32_t frames) noexcept override;

private:
    void load();
    static constexpr std::uint32_t kChunk = 512;

    std::filesystem::path      file_;
    std::string                saved_;
    AudioChoice                choice_;
    std::optional<AudioChoice> wanted_;             // his device, while it is unplugged and another one stands in
    std::string                status_ = "Starting audio";
    int                        inputs_ = 0, outputs_ = 0, retry_ = 0;
    bool                       running_ = false;

    Engine                     engine_;
    SharedParams               params_;
    std::unique_ptr<Telemetry> telemetry_ = std::make_unique<Telemetry>();
    InputBridge                bridge_;
    hc::io::AsioDuplex         asio_;
    hc::io::WasapiSharedOutput windowsOut_;
    WasapiInput                windowsIn_;
    bool                       useBridge_ = false;       // fixed while audio runs
    std::atomic<int>           inFirst_{0}, outFirst_{0};
    std::atomic<bool>          inStereo_{false}, live_{true};
    Fade                       liveFade_;
    std::array<float, kChunk>  l_{}, r_{};
};

} // namespace hsc
