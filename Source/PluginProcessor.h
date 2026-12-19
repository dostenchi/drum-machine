#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Types.h"
#include "Sequencer.h"
#include "SynthEngine.h"
#include "SampleLayer.h"
#include "Randomizer.h"
#include <array>
#include <vector>
#include <atomic>

namespace dm {

class DrumMachineProcessor : public juce::AudioProcessor,
                             public juce::AudioProcessorValueTreeState::Listener {
public:
    DrumMachineProcessor();
    ~DrumMachineProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Drum Machine"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void parameterChanged(const juce::String& parameterID, float newValue) override;

    // access for editor
    std::array<LaneState, kNumLanes> lanes;
    GlobalState global;
    Sequencer sequencer;
    Randomizer randomizer;

    // per-lane engines/samplers
    std::array<SynthEngine, kNumLanes> synths;
    std::array<SampleLayer, kNumLanes> samplers;

    juce::CriticalSection stateLock;

    // UI actions (called from editor)
    void triggerLane(int lane, float velocity);
    void loadSample(int lane, const juce::File& file);
    void clearSample(int lane);
    void randomizePatternLane(int lane);
    void randomizeSoundLane(int lane);
    void randomizeAllLanes();
    void randomizePatternAll();
    void undoLast();
    void copyPattern(int lane, bool fromAtoB);
    void clearLanePattern(int lane);
    void clearAllPatterns();
    void requestABSwitch(bool toB);
    void applyABSwitchImmediate(bool toB);
    void setRoll(int lane, bool held);

    // helper to sync certain global params from APVTS
    void syncFromParams();

    std::atomic<double> lastHostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<int> playheadStep[kNumLanes];

    // safe sample load on message thread result
    void pushSamplePoolFromFile(const juce::File& file);

private:
    juce::dsp::Gain<float> masterGain;
    std::vector<TriggerEvent> triggerBuffer;
    juce::AudioBuffer<float> tempBuffer;

    void initDefaultLanes();
    void applyChokes(int triggeredLane);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DrumMachineProcessor)
};

} // namespace dm
