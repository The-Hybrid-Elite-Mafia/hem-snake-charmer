#pragma once
// =============================================================================
//  Every number that nobody publishes, in one place. Each one is OUR CHOICE.
//  None of them was measured on, or copied from, another product.
//  Change a value here and nowhere else.
// =============================================================================
namespace hsc::tuning {

// ---- detector ---------------------------------------------------------------
inline constexpr double kFilterQ       = 0.70710678118654752;  // OUR CHOICE  no peak near the cutoff
inline constexpr int    kFilterStages  = 2;                    // OUR CHOICE  24 dB per octave (-6.02 dB at the cutoff)
inline constexpr double kRmsMs         = 4.0;                  // OUR CHOICE  averaging of highs and whole vocal
inline constexpr double kSlope         = 1.0;                  // OUR CHOICE  dB of reduction per dB over Threshold
inline constexpr double kMaxReduction  = 20.0;                 // OUR CHOICE  dB, the most it can turn down
inline constexpr double kAttackMs      = 1.5;                  // OUR CHOICE  how fast it grabs an ess
inline constexpr double kReleaseMs     = 50.0;                 // OUR CHOICE  how fast it lets go
inline constexpr double kSilenceFloor  = 1.0e-8;               // OUR CHOICE  mean square, -80 dBFS: quieter than this is left alone

// ---- knobs and switches -------------------------------------------------------
inline constexpr double kKnobSmoothMs  = 10.0;                 // OUR CHOICE  glide of every knob
inline constexpr double kSwitchFadeMs  = 10.0;                 // OUR CHOICE  Listen and Bypass crossfade
inline constexpr double kWidthLow      = 0.0;                  // OUR CHOICE  sides at Width -100 (mono)
inline constexpr double kWidthHigh     = 2.0;                  // OUR CHOICE  sides at Width +100 (doubled)
inline constexpr double kPanFloor      = 0.0;                  // OUR CHOICE  level left on the far side (silent); straight-line curve

// ---- Match --------------------------------------------------------------------
inline constexpr double kMatchAverageMs = 400.0;               // OUR CHOICE  how slowly the two levels are averaged
inline constexpr double kMatchGateMs    = 10.0;                // OUR CHOICE  how fast silence is noticed
inline constexpr double kMatchSmoothMs  = 50.0;                // OUR CHOICE  glide of the correction
inline constexpr double kMatchFloor     = 1.0e-12;             // OUR CHOICE  mean square, -120 dBFS (lower than the detector's, so a turned-down Output still matches)

// ---- meters ---------------------------------------------------------------------
inline constexpr double kMeterBottomDb  = -72.0;               // OUR CHOICE  bottom of the scale; silence sits here
inline constexpr double kMeterTopDb     = 6.0;                 // OUR CHOICE
inline constexpr double kPeakFallDbPerS = 24.0;                // OUR CHOICE
inline constexpr double kRmsAverageMs   = 300.0;               // OUR CHOICE
inline constexpr double kPeakHoldS      = 1.5;                 // OUR CHOICE  hold line and peak number
inline constexpr double kClipLevel      = 1.0;                 // OUR CHOICE  0 dBFS
inline constexpr double kClipHoldS      = 3.0;                 // OUR CHOICE
inline constexpr double kReductionFallDbPerS = 40.0;           // OUR CHOICE

// ---- spectrum --------------------------------------------------------------------
inline constexpr int    kFftSize48k     = 4096;                // OUR CHOICE  doubled at 88.2/96 kHz, again at 176.4/192 kHz
inline constexpr int    kFftOverlap     = 4;                   // OUR CHOICE  a new frame every quarter window
inline constexpr double kSpectrumFallMs = 180.0;               // OUR CHOICE
inline constexpr double kSpectrumTopDb  = 0.0;                 // OUR CHOICE  full-scale sine = 0 dB, no tilt
inline constexpr double kSpectrumBottomDb = -90.0;             // OUR CHOICE

} // namespace hsc::tuning
