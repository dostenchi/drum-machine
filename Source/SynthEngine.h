#pragma once
#include "Types.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <vector>

namespace dm {

struct Voice {
    bool active = false;
    EngineMode mode = EngineMode::Kick;
    float velocity = 1.0f;
    double phase = 0.0;
    double phase2 = 0.0; // FM/mod
    double sampleRate = 44100.0;
    float env = 0.0f;
    float pitchEnv = 0.0f;
    float noiseEnv = 0.0f;
    float age = 0.0f;
    float decayMul = 1.0f;
    // params snapshot
    float pPitch=0.5f, pDecay=0.5f, pTone=0.5f, pDrive=0.2f, pSnap=0.5f;
    // filter state
    float lpState = 0.0f;
    float hpState = 0.0f;
    float hpPrevIn = 0.0f;
    // clap burst
    int clapStage = 0;
    float clapTimer = 0.0f;
    float clapGain = 0.0f;
    // noise seed
    uint32_t rng = 1;

    void trigger(EngineMode m, float vel, const MacroState& macros, double sr, float decayMulIn);
    float render();
    float nextNoise();
};

class SynthEngine {
public:
    void prepare(double sampleRate, int maxBlock);
    void trigger(const LaneState& lane, float velocity, float decayMul);
    void render(juce::AudioBuffer<float>& buffer, int startSample, int numSamples);
    void choke();
    bool isActive() const;
private:
    double sampleRate = 44100.0;
    std::array<Voice, 8> voices; // limited polyphony per lane
    int nextVoice = 0;
};

} // namespace dm
