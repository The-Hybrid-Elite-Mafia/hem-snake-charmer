#pragma once
// =============================================================================
//  HEM Snake Charmer as a VST3: the audio half (Processor), the knob half (Controller)
//  and the window (Editor). Steinberg VST3 SDK.
// =============================================================================
#include "Engine.hpp"
#include "PanelWindow.hpp"
#include "SharedParams.hpp"

#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "public.sdk/source/common/pluginview.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <cstdint>
#include <memory>

namespace hsc::vst {

using namespace Steinberg;

// Permanent. Changing either one would orphan every saved song.
inline const FUID kProcessorUid(0x77D0A239, 0x88562C4A, 0x1F8152F2, 0x0FECA427);
inline const FUID kControllerUid(0xD99999A5, 0xA994DEDC, 0x1BD5BB3E, 0x310E7028);

class Processor final : public Vst::AudioEffect {
public:
    Processor();
    ~Processor() override;
    static FUnknown* create(void*) { return static_cast<Vst::IAudioProcessor*>(new Processor); }

    tresult PLUGIN_API initialize(FUnknown* context) SMTG_OVERRIDE;
    tresult PLUGIN_API terminate() SMTG_OVERRIDE;
    tresult PLUGIN_API connect(Vst::IConnectionPoint* other) SMTG_OVERRIDE;
    tresult PLUGIN_API setBusArrangements(Vst::SpeakerArrangement* in, int32 numIn, Vst::SpeakerArrangement* out, int32 numOut) SMTG_OVERRIDE;
    tresult PLUGIN_API canProcessSampleSize(int32 size) SMTG_OVERRIDE;
    tresult PLUGIN_API setupProcessing(Vst::ProcessSetup& setup) SMTG_OVERRIDE;
    tresult PLUGIN_API setActive(TBool state) SMTG_OVERRIDE;
    uint32 PLUGIN_API getLatencySamples() SMTG_OVERRIDE { return static_cast<uint32>(Engine::latencySamples()); }
    uint32 PLUGIN_API getTailSamples() SMTG_OVERRIDE { return Vst::kNoTail; }
    tresult PLUGIN_API process(Vst::ProcessData& data) SMTG_OVERRIDE;
    tresult PLUGIN_API setState(IBStream* state) SMTG_OVERRIDE;
    tresult PLUGIN_API getState(IBStream* state) SMTG_OVERRIDE;

private:
    template <class T> void render(Vst::ProcessData& data, T** in, T** out) noexcept;
    int32 applyChanges(Vst::IParameterChanges* changes, int32 from) noexcept;

    Engine                     engine_;
    SharedParams               params_;
    std::shared_ptr<Telemetry> telemetry_;
    std::int64_t               token_ = 0;
    double                     sampleRate_ = 48000.0;
};

class Controller final : public Vst::EditController, public PanelHost {
public:
    static FUnknown* create(void*) { return static_cast<Vst::IEditController*>(new Controller); }

    tresult PLUGIN_API initialize(FUnknown* context) SMTG_OVERRIDE;
    tresult PLUGIN_API setComponentState(IBStream* state) SMTG_OVERRIDE;
    tresult PLUGIN_API notify(Vst::IMessage* message) SMTG_OVERRIDE;
    IPlugView* PLUGIN_API createView(FIDString name) SMTG_OVERRIDE;

    // PanelHost
    double     normalized(ParamId id) const override;
    void       beginEdit(ParamId id) override { (void)EditController::beginEdit(static_cast<Vst::ParamID>(id)); }
    void       setNormalized(ParamId id, double n) override;
    void       endEdit(ParamId id) override { (void)EditController::endEdit(static_cast<Vst::ParamID>(id)); }
    Telemetry* telemetry() override { return telemetry_.get(); }

private:
    std::shared_ptr<Telemetry> telemetry_;   // keeps it alive even if the host removes the audio half first
};

// The window. Follows the host's display zoom, can be dragged to any size, always keeps its shape.
class Editor final : public CPluginView, public IPlugViewContentScaleSupport {
public:
    explicit Editor(Controller& controller);
    ~Editor() override;

    OBJ_METHODS(Editor, CPluginView)
    DEFINE_INTERFACES
        DEF_INTERFACE(IPlugViewContentScaleSupport)
    END_DEFINE_INTERFACES(CPluginView)
    REFCOUNT_METHODS(CPluginView)

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) SMTG_OVERRIDE;
    tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) SMTG_OVERRIDE;
    tresult PLUGIN_API canResize() SMTG_OVERRIDE { return kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) SMTG_OVERRIDE;
    tresult PLUGIN_API onSize(ViewRect* r) SMTG_OVERRIDE;
    void attachedToParent() SMTG_OVERRIDE;
    void removedFromParent() SMTG_OVERRIDE;

private:
    IPtr<Controller> controller_;
    PanelWindow      window_;
    float            zoom_ = 1.0f;      // 1 = 100 %
    float            size_ = Panel::kScale100;   // scale at 100 % zoom; changes when the user drags the window
    float            scale_ = Panel::kScale100;  // pixels per design unit right now
    bool             asking_ = false;
};

} // namespace hsc::vst
