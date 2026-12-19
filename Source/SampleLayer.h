#pragma once
#include "Types.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

namespace dm {

class SampleLayer {
public:
    void prepare(double sampleRate, int samplesPerBlock);
    void loadFile(const juce::File& file);
    void clear();
    void trigger(float velocity);
    void choke();
    void render(juce::AudioBuffer<float>& out, int startSample, int numSamples, const SampleSettings& settings);
    bool isLoaded() const { return buffer.getNumSamples() > 0; }
    const juce::String& getName() const { return name; }
    double getSourceSampleRate() const { return sourceSampleRate; }

    // for state
    juce::File getFile() const { return loadedFile; }

private:
    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> buffer; // interleaved into stereo-like internal (we store as original channels)
    double sourceSampleRate = 44100.0;
    double currentSampleRate = 44100.0;
    juce::File loadedFile;
    juce::String name;

    bool active = false;
    double position = 0.0; // in source samples (fractional)
    float velocity = 1.0f;
    bool playingReverse = false;

    // simple filter state for render
    float lpStateL = 0.0f, lpStateR = 0.0f;
    float hpStateL = 0.0f, hpStateR = 0.0f;

    float sampleAt(double pos, int channel) const;
};
} // namespace dm
