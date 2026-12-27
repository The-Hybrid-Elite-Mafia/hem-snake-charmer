#include "Plugin.hpp"

#include "public.sdk/source/main/pluginfactory.h"

BEGIN_FACTORY_DEF("Hybrid Elite Mafia", "https://github.com/The-Hybrid-Elite-Mafia/hem-snake-charmer", "")
    // No kDistributable flag: the window reads the meters straight from the audio half, so a host must keep both together.
    DEF_CLASS2(INLINE_UID_FROM_FUID(hsc::vst::kProcessorUid), PClassInfo::kManyInstances, kVstAudioEffectClass, "HEM Snake Charmer", 0,
               "Fx|Dynamics", HSC_VERSION, kVstVersionString, hsc::vst::Processor::create)
    DEF_CLASS2(INLINE_UID_FROM_FUID(hsc::vst::kControllerUid), PClassInfo::kManyInstances, kVstComponentControllerClass, "HEM Snake Charmer Controller",
               0, "", HSC_VERSION, kVstVersionString, hsc::vst::Controller::create)
END_FACTORY
