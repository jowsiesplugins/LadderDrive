#pragma once
// LadderDrive level and range constants. No JUCE here, so the unit tests (tests/) can use them too.
namespace ld
{
// Output 0 dB = unity (K-weighted loudness of the dry input) at the default sound (Gain 12, Filter open, Tone neutral),
// measured on the guitar DI (DI) and on mixed drums / vocals / cymbals (LINE, -20 dB in). The model's own Output stays at 9 o'clock.
constexpr double makeupDb = 34.0, unityDiDb = 10.3, unityLineDb = 32.7, linePadDb = -20.0, modelOutputKnob = 0.2;   // v0.6.5: LINE is now the -20 dB mark on Input Trim
// v0.7.1: makeupDb = gain after the model at Output 0 dB (was unityDiDb 10.3, the guitar-DI reference from the analysis).
// The model (Output knob at 9 o'clock) saturates at about -40.4 dBFS peak. With +34 dB a driven line-level signal (synth, drums)
// peaks at about -6.4 dBFS at default settings, and the worst case of all switches/knobs (Gain 100, Tone HP, Drive+Peak+Bright,
// noise at -3 dBFS) stays at -0.2 dBFS: never above 0 dBFS at Output 0 dB.
constexpr float trimLo = -44.0f, trimHi = 12.0f, trimZeroPos = 0.75f;   // v0.6.5: -44 .. +12 dB; DI (0 dB) at 0.75, LINE (-20 dB) at 0.41
constexpr float trimDefaultDb = -20.0f;   // v0.7.2: default Input Trim = the LINE mark (DAW line-level sources; 0 dB drove them hard)
constexpr float outLo = -35.0f, outHi = 28.0f, outZeroPos = 0.28f;
constexpr float toneNeutral = 0.8f, lfoRateDefault = 0.5f;               // tone 0 = neutral (3 o'clock); LFO 1 Hz (centre of 0.05 .. 20 Hz)
constexpr float linePos = trimZeroPos * (1.0f - (float) linePadDb / trimLo);   // slider position of the LINE mark
}
