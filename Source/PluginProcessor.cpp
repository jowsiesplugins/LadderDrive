#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FittedParams.h"  // generated: the fitted v0.6.2 globals and knob tables

namespace ld
{
juce::NormalisableRange<float> pieceRange (float lo, float hi, float zeroPos)
{
    juce::NormalisableRange<float> r (lo, hi,
        [=] (float, float, float p) { return p <= zeroPos ? lo * (1.0f - p / zeroPos) : hi * (p - zeroPos) / (1.0f - zeroPos); },
        [=] (float, float, float db) { return db <= 0.0f ? zeroPos * (1.0f - db / lo) : zeroPos + (1.0f - zeroPos) * db / hi; },
        [] (float, float, float v) { return v; });
    return r;
}
juce::String clockName (float v)
{
    static const char* h[] = { "7", "8", "9", "10", "11", "12", "1", "2", "3", "4", "5" };
    const float x = juce::jlimit (0.0f, 1.0f, v) * 10.0f; const int i = juce::roundToInt (x);
    return juce::String (std::abs (x - (float) i) > 0.06f ? "~" : "") + h[i] + " o'clock";
}
// typed values (right-click > Type a value): clock positions like "12", "3:30" or "2 o'clock"
static float clockFromText (const juce::String& t)
{
    const auto c = t.trim().toLowerCase();
    if (c.startsWith ("neutral")) return toneNeutral;
    float h = c.upToFirstOccurrenceOf (":", false, false).getFloatValue();
    if (c.contains (":")) h += c.fromFirstOccurrenceOf (":", false, false).getFloatValue() / 60.0f;
    if (h >= 13.0f) h -= 12.0f;
    return juce::jlimit (0.0f, 1.0f, (h >= 7.0f ? h - 7.0f : h + 5.0f) / 10.0f);
}
static juce::String dbText (float v) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }
// v0.6.5: Gain, Filter and Tone read in percent (typed values: a percentage, or a clock position as before)
static bool isClockText (const juce::String& t) { const auto c = t.toLowerCase(); return c.contains ("clock") || c.contains (":"); }
static juce::String pctText (float v) { return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * 100.0f)) + " %"; }
static float pctFromText (const juce::String& t)
{
    if (isClockText (t)) return clockFromText (t);
    return juce::jlimit (0.0f, 1.0f, t.retainCharacters ("0123456789.").getFloatValue() / 100.0f);
}
static juce::String toneText (float x)   // LP 100 % .. 0 % (neutral) .. HP 100 %
{
    if (std::abs (x - toneNeutral) < 0.012f) return "0 % (neutral)";
    return x < toneNeutral ? "LP " + juce::String (juce::roundToInt ((toneNeutral - x) / toneNeutral * 100.0f)) + " %"
                           : "HP " + juce::String (juce::roundToInt ((x - toneNeutral) / (1.0f - toneNeutral) * 100.0f)) + " %";
}
static float toneFromText (const juce::String& t)   // "LP 30", "HP 50", "-30" (LP side), "+50" / "50" (HP side), "0", "neutral", or a clock position
{
    const auto c = t.trim().toLowerCase();
    if (c.startsWith ("neutral") || c == "0" || c == "0 %" || c == "0%") return toneNeutral;
    if (isClockText (c)) return clockFromText (c);
    const float p = juce::jlimit (0.0f, 100.0f, c.retainCharacters ("0123456789.").getFloatValue()) / 100.0f;
    const bool lp = c.contains ("lp") || c.startsWith ("-");
    return lp ? toneNeutral * (1.0f - p) : toneNeutral + (1.0f - toneNeutral) * p;
}
static juce::String trimText (float v)
{
    return dbText (v) + (std::abs (v) < 0.05f ? " (DI level)" : std::abs (v - (float) linePadDb) < 0.15f ? " (LINE level)" : "");
}
static juce::String hzText (double f)
{
    if (f <= 0) return "0 Hz (off)";
    if (f < 1) return juce::String (f, 2) + " Hz";
    if (f < 100) return juce::String (f, 1) + " Hz";
    if (f < 1000) return juce::String (juce::roundToInt (f)) + " Hz";
    return juce::String (f / 1000.0, f < 10000 ? 2 : 1) + " kHz";
}
}

LadderDriveProcessor::LadderDriveProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "LadderDrive", createLayout())
{
    gainP = state.getRawParameterValue ("gain");     filterP = state.getRawParameterValue ("filter");
    toneP = state.getRawParameterValue ("tone");     trimP = state.getRawParameterValue ("trim");
    outP = state.getRawParameterValue ("outdb");
    driveP = state.getRawParameterValue ("drive");   peakP = state.getRawParameterValue ("peak");
    brightP = state.getRawParameterValue ("bright"); bypassP = state.getRawParameterValue ("bypass");
    rateP = state.getRawParameterValue ("lfo_rate"); syncP = state.getRawParameterValue ("lfo_sync");
    waveP = state.getRawParameterValue ("lfo_wave"); lfoFP = state.getRawParameterValue ("lfo_filter");
    lfoTP = state.getRawParameterValue ("lfo_tone");
}

juce::AudioProcessorValueTreeState::ParameterLayout LadderDriveProcessor::createLayout()
{
    // Gain, Filter and Tone are 0..1 = 7 o'clock .. 5 o'clock, exactly like the clock positions we recorded.
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using A = juce::AudioParameterFloatAttributes;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
    auto pct = A().withStringFromValueFunction ([] (float x, int) { return ld::pctText (x); })
                  .withValueFromStringFunction ([] (const juce::String& t) { return ld::pctFromText (t); });
    auto db = A().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return ld::dbText (x); });
    v.push_back (std::make_unique<F> (juce::ParameterID { "gain", 1 }, "Gain", juce::NormalisableRange<float> (0, 1), 0.5f, pct));
    v.push_back (std::make_unique<F> (juce::ParameterID { "filter", 1 }, "Ladder Filter", juce::NormalisableRange<float> (0, 1), 1.0f, pct));
    v.push_back (std::make_unique<F> (juce::ParameterID { "tone", 1 }, "Tone", juce::NormalisableRange<float> (0, 1), ld::toneNeutral,
        A().withStringFromValueFunction ([] (float x, int) { return ld::toneText (x); })
           .withValueFromStringFunction ([] (const juce::String& t) { return ld::toneFromText (t); })));
    v.push_back (std::make_unique<F> (juce::ParameterID { "trim", 1 }, "Input Trim", ld::pieceRange (ld::trimLo, ld::trimHi, ld::trimZeroPos), ld::trimDefaultDb,
        A().withLabel ("dB").withStringFromValueFunction ([] (float x, int) { return ld::trimText (x); })
           .withValueFromStringFunction ([] (const juce::String& t)   // "LINE", "DI" or a dB value
            {
                const auto c = t.trim().toLowerCase();
                if (c.startsWith ("line")) return (float) ld::linePadDb;
                if (c.startsWith ("di")) return 0.0f;
                return juce::jlimit (ld::trimLo, ld::trimHi, c.retainCharacters ("-+0123456789.").getFloatValue());
            })));
    v.push_back (std::make_unique<F> (juce::ParameterID { "outdb", 1 }, "Output", ld::pieceRange (ld::outLo, ld::outHi, ld::outZeroPos), 0.0f, db));
    v.push_back (std::make_unique<B> (juce::ParameterID { "drive", 1 }, "More Drive", false));
    v.push_back (std::make_unique<B> (juce::ParameterID { "peak", 1 }, "Peak", false));
    v.push_back (std::make_unique<B> (juce::ParameterID { "bright", 1 }, "Bright", false));   // open top end from 3 o'clock on the Filter
    v.push_back (std::make_unique<F> (juce::ParameterID { "lfo_rate", 1 }, "LFO Freq", juce::NormalisableRange<float> (0, 1), ld::lfoRateDefault,
        A().withStringFromValueFunction ([this] (float x, int) {
            const bool sync = syncP != nullptr && syncP->load() > 0.5f;
            return sync ? juce::String (ldm::lfoDivName (ldm::lfoDiv (x))) : ld::hzText (ldm::lfoHz (x, false, 120.0)); })
           .withValueFromStringFunction ([] (const juce::String& t)   // a division name ("1/8T") or a frequency ("440", "1.2 kHz")
            {
                const auto c = t.trim().toLowerCase().removeCharacters (" ");
                for (int i = 0; i < ldm::lfoNumDivs; ++i)
                    if (c == juce::String (ldm::lfoDivName (i)).toLowerCase().removeCharacters (" ")) return (float) i / (float) (ldm::lfoNumDivs - 1);
                double f = c.getDoubleValue(); if (c.contains ("k")) f *= 1000.0;
                return f <= 0.0 ? 0.0f : (float) juce::jlimit (0.0, 1.0, std::log (f / ldm::lfoFreeMin) / std::log (ldm::lfoFreeMax / ldm::lfoFreeMin));
            })));
    v.push_back (std::make_unique<B> (juce::ParameterID { "lfo_sync", 1 }, "LFO Tempo Sync", false));
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "lfo_wave", 1 }, "LFO Wave", juce::StringArray { "Sine", "Triangle", "Random", "Square" }, 0));
    v.push_back (std::make_unique<F> (juce::ParameterID { "lfo_filter", 1 }, "LFO Filter Amount", juce::NormalisableRange<float> (0, 1), 0.0f,
        A().withStringFromValueFunction ([] (float x, int)   // v0.7: the LFO turns the Filter slider; Amount 100 % = the whole slider (+-50 %)
            { return x < 0.001f ? juce::String ("off") : juce::String::fromUTF8 ("\xc2\xb1") + juce::String (juce::roundToInt (50.0f * x)) + "% of the slider"; })
           .withValueFromStringFunction ([] (const juce::String& t) { return juce::jlimit (0.0f, 1.0f, t.retainCharacters ("0123456789.").getFloatValue() / 50.0f); })));
    v.push_back (std::make_unique<F> (juce::ParameterID { "lfo_tone", 1 }, "LFO Tone Amount", juce::NormalisableRange<float> (0, 1), 0.0f,
        A().withStringFromValueFunction ([] (float x, int) { return x < 0.001f ? juce::String ("off") : juce::String::fromUTF8 ("\xc2\xb1") + juce::String (juce::roundToInt (50.0f * x)) + "% of the slider"; })
           .withValueFromStringFunction ([] (const juce::String& t) { return juce::jlimit (0.0f, 1.0f, t.retainCharacters ("0123456789.").getFloatValue() / 50.0f); })));   // % of the slider
    v.push_back (std::make_unique<B> (juce::ParameterID { "bypass", 1 }, "Bypass", false));   // the panel's PLUG-IN ACTIVE is its inverse
    return { v.begin(), v.end() };
}

bool LadderDriveProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && l.getMainInputChannelSet() == out;
}

static float trimGain (float trimDb) { return juce::Decibels::decibelsToGain (trimDb); }   // v0.6.5: LINE = the -20 dB mark on the trim
static float outGain (float outDb) { return juce::Decibels::decibelsToGain (outDb + (float) ld::makeupDb); }   // v0.7.1: line-level reference; Output stays independent of the trim

void LadderDriveProcessor::prepareToPlay (double sampleRate, int)
{
    for (auto* s : { &gainS, &filterS, &toneS, &lfoFS, &lfoTS }) s->reset (sampleRate, 0.03);
    gainS.setCurrentAndTargetValue (*gainP); filterS.setCurrentAndTargetValue (*filterP); toneS.setCurrentAndTargetValue (*toneP);
    lfoFS.setCurrentAndTargetValue (*lfoFP); lfoTS.setCurrentAndTargetValue (*lfoTP);
    inS.reset (sampleRate, 0.03); outS.reset (sampleRate, 0.03);
    inS.setCurrentAndTargetValue (trimGain (*trimP)); outS.setCurrentAndTargetValue (outGain (*outP));
    for (auto& d : dsp) d.prepare (sampleRate);
    wet.reset (sampleRate, 0.01);
    wet.setCurrentAndTargetValue (*bypassP > 0.5f ? 0.0f : 1.0f);
    for (auto& r : dryRing) r.fill (0.0f);
    ringPos = 0; haveLast = false;
    updateDsp (true);
    setLatencySamples (dsp[0].latency());
}

void LadderDriveProcessor::updateDsp (bool force)
{
    ldm::Knobs k { gainS.getCurrentValue(), filterS.getCurrentValue(), toneS.getCurrentValue(), ld::modelOutputKnob,
                    *driveP > 0.5f, *peakP > 0.5f, *brightP > 0.5f };
    k.lfoHz = ldm::lfoHz (*rateP, *syncP > 0.5f, hostBpm.load());
    k.lfoWave = juce::jlimit (0, 3, (int) std::lround (waveP->load()));
    k.lfoFilter = lfoFS.getCurrentValue(); k.lfoTone = lfoTS.getCurrentValue();
    k.lfoKnob = true;   // v0.7: knob sweep (the v0.6.6 NEW SWEEP) is the only LFO behaviour
    const bool same = haveLast && k.gain == lastK.gain && k.filter == lastK.filter && k.tone == lastK.tone && k.drive == lastK.drive
                      && k.peak == lastK.peak && k.bright == lastK.bright && k.lfoHz == lastK.lfoHz && k.lfoWave == lastK.lfoWave
                      && k.lfoFilter == lastK.lfoFilter && k.lfoTone == lastK.lfoTone && k.lfoKnob == lastK.lfoKnob;
    if (same && ! force) return;   // set() re-derives coefficients and the resonance limit: only when something moved
    for (auto& d : dsp) d.set (fittedGlobals, k);
    lastK = k; haveLast = true;
}

void LadderDriveProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    gainS.setTargetValue (*gainP); filterS.setTargetValue (*filterP); toneS.setTargetValue (*toneP);
    lfoFS.setTargetValue (*lfoFP); lfoTS.setTargetValue (*lfoTP);
    inS.setTargetValue (trimGain (*trimP)); outS.setTargetValue (outGain (*outP));

    // tempo sync: host tempo, and while the transport runs the LFO phase follows the song position
    bool playing = false; double ppq = 0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) hostBpm.store (*b);
            if (auto p = pos->getPpqPosition()) { ppq = *p; playing = pos->getIsPlaying(); }
        }
    if (*syncP > 0.5f && playing)
    {
        const double beats = ldm::lfoDivBeats (ldm::lfoDiv (*rateP));
        for (auto& d : dsp) d.setLfoPhase (ppq / beats);
    }

    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
    wet.setTargetValue (*bypassP > 0.5f ? 0.0f : 1.0f);
    const int lat = dsp[0].latency();
    constexpr int sub = 32;   // re-derive filter coefficients every 32 samples while knobs move
    for (int start = 0; start < n; start += sub)
    {
        const int len = std::min (sub, n - start);
        for (auto* s : { &gainS, &filterS, &toneS, &lfoFS, &lfoTS }) s->skip (len);
        updateDsp (false);
        for (int i = 0; i < len; ++i)
        {
            const float w = wet.getNextValue(), gi = inS.getNextValue(), go = outS.getNextValue();
            for (int c = 0; c < chans; ++c)
            {
                auto* d = buffer.getWritePointer (c, start);
                auto& ring = dryRing[(size_t) std::min (c, 1)];
                // dry path delayed by the model's latency so bypass switching stays time-aligned
                const float dry = ring[(size_t) ((ringPos - lat + (int) ring.size()) % (int) ring.size())];
                ring[(size_t) ringPos] = d[i];
                const float proc = go * dsp[(size_t) std::min (c, 1)].processSample (gi * d[i]);
                d[i] = w * proc + (1.0f - w) * dry;
            }
            ringPos = (ringPos + 1) % (int) dryRing[0].size();
        }
    }
}

juce::AudioProcessorParameter* LadderDriveProcessor::getBypassParameter() const { return state.getParameter ("bypass"); }

juce::AudioProcessorEditor* LadderDriveProcessor::createEditor() { return new LadderDriveEditor (*this); }

void LadderDriveProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void LadderDriveProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LadderDriveProcessor(); }
