#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DriveModel.h"
#include "LevelConstants.h"   // v0.7.1: level/range constants (shared with tests/)

// LadderDrive v0.7: the v0.6.2 drive model + Input trim (DI and LINE marked on it), unity-referenced Output and an LFO
// (free 0.05 .. 20 Hz or tempo-synced) on the ladder cutoff and the Tone. Same maths as lab/dsp5.js.
namespace ld
{
// dB slider with 0 dB at a chosen position (piecewise linear on both sides, like the dots in the design)
juce::NormalisableRange<float> pieceRange (float lo, float hi, float zeroPos);
juce::String clockName (float v);
}

class LadderDriveProcessor : public juce::AudioProcessor
{
public:
    LadderDriveProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    juce::AudioProcessorParameter* getBypassParameter() const override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;
    std::atomic<double> hostBpm { 120.0 };   // read by the editor's value texts

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateDsp (bool force);

    std::array<ldm::Processor, 2> dsp;   // one per channel (the pedal is mono; stereo runs two)
    juce::SmoothedValue<float> gainS, filterS, toneS, lfoFS, lfoTS;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inS { 1.0f }, outS { 1.0f };
    std::atomic<float>* gainP = nullptr; std::atomic<float>* filterP = nullptr; std::atomic<float>* toneP = nullptr;
    std::atomic<float>* trimP = nullptr; std::atomic<float>* outP = nullptr; std::atomic<float>* lineP = nullptr;   // v0.6.5: unused (Input Type removed)
    std::atomic<float>* driveP = nullptr; std::atomic<float>* peakP = nullptr; std::atomic<float>* brightP = nullptr; std::atomic<float>* bypassP = nullptr;
    std::atomic<float>* rateP = nullptr; std::atomic<float>* syncP = nullptr; std::atomic<float>* waveP = nullptr;
    std::atomic<float>* lfoFP = nullptr; std::atomic<float>* lfoTP = nullptr;
    ldm::Knobs lastK {};
    bool haveLast = false;
    juce::SmoothedValue<float> wet { 1.0f };
    std::array<std::array<float, 64>, 2> dryRing {};
    int ringPos = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LadderDriveProcessor)
};
