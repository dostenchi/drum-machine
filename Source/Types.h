#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include <cstdint>
#include <algorithm>

namespace dm {

constexpr int kNumLanes = 8;
constexpr int kMaxSteps = 64;
constexpr int kDefaultSteps = 16;
constexpr int kMinSteps = 1;

enum class EngineMode { Kick = 0, Snare, Clap, HatMetal, TomPerc, FMPerc, NumModes };
inline const char* engineModeName(EngineMode m) {
    switch (m) { case EngineMode::Kick: return "Kick"; case EngineMode::Snare: return "Snare";
        case EngineMode::Clap: return "Clap"; case EngineMode::HatMetal: return "Hat/Metal";
        case EngineMode::TomPerc: return "Tom/Perc"; case EngineMode::FMPerc: return "FM Perc"; default: return "Kick"; }
}
inline juce::Colour engineModeColour(EngineMode m) {
    switch (m) { case EngineMode::Kick: return juce::Colour(0xffe05a47); case EngineMode::Snare: return juce::Colour(0xfff0a34a);
        case EngineMode::Clap: return juce::Colour(0xfff2d06b); case EngineMode::HatMetal: return juce::Colour(0xff6fd3e8);
        case EngineMode::TomPerc: return juce::Colour(0xff7ddc8a); case EngineMode::FMPerc: return juce::Colour(0xffb48af0); default: return juce::Colours::white; }
}

enum class GridResolution { Step16 = 0, Step32, Triplet8, Triplet16 };
inline double gridStepBeats(GridResolution r) {
    switch (r) { case GridResolution::Step16: return 0.25; case GridResolution::Step32: return 0.125;
        case GridResolution::Triplet8: return 1.0/3.0; case GridResolution::Triplet16: return 1.0/6.0; default: return 0.25; }
}

enum class TrigCondition { Always = 0, R1_2, R2_2, R1_4, R2_4, R3_4, R4_4, Fill, NotFill, NumConditions };
inline const char* trigConditionName(TrigCondition c) {
    static const char* names[] = {"1/1","1/2","2/2","1/4","2/4","3/4","4/4","Fill","!Fill"};
    int i = (int)c; return (i>=0 && i < (int)TrigCondition::NumConditions) ? names[i] : "1/1";
}

enum class RatchetRate { Off = 1, R2 = 2, R3 = 3, R4 = 4, R6 = 6, R8 = 8 };
enum class RampDir { None = 0, Up, Down };

struct Step {
    bool on = false;
    float velocity = 0.85f;      // 0..1
    float probability = 1.0f;    // 0..1
    int ratchet = 1;             // 1,2,3,4,6,8
    float nudge = 0.0f;          // -0.5..+0.5 of a grid step (microtiming)
    TrigCondition condition = TrigCondition::Always;
    RampDir ramp = RampDir::None;
};

struct Pattern {
    std::array<Step, kMaxSteps> steps{};
    int length = kDefaultSteps; // shared by A/B at lane level, but stored for clarity
};

struct LanePattern {
    Pattern a;
    Pattern b;
    int length = kDefaultSteps; // authoritative shared length for A/B
    // helpers
    Pattern& active(bool isB) { return isB ? b : a; }
    const Pattern& active(bool isB) const { return isB ? b : a; }
};

enum class RandomMode { Free = 0, Euclidean, Syncopated, Sparse, Busy };
inline const char* randomModeName(RandomMode m) {
    switch(m){case RandomMode::Free:return "Free";case RandomMode::Euclidean:return "Euclidean";
        case RandomMode::Syncopated:return "Syncopated";case RandomMode::Sparse:return "Sparse";case RandomMode::Busy:return "Busy";default:return "Free";}
}

struct RandomSettings {
    RandomMode mode = RandomMode::Free;
    float density = 0.35f;        // 0..1
    float grooveBias = 0.5f;      // 0=on-beat, 1=off-beat/syncopated
    float amount = 0.5f;          // for sound randomization / variation depth
    uint32_t seed = 12345;
    // pattern targets
    bool tTriggers = true, tVelocity = true, tProbability = false, tRatchets = false, tTiming = false, tPitch = false, tDecay = false, tMutes = false;
};

struct MacroState {
    float pitch = 0.5f;   // 0..1 normalized, engine interprets
    float decay = 0.5f;
    float tone = 0.5f;
    float drive = 0.2f;
    float snap = 0.5f;
};

struct MacroLocks {
    bool pitch=false, decay=false, tone=false, drive=false, snap=false;
};

struct SampleSettings {
    juce::File file;
    juce::String name;
    double startNorm = 0.0; // 0..1
    double endNorm = 1.0;
    float tuneSemis = 0.0f; // -24..+24
    float gainDb = 0.0f;
    float hpHz = 20.0f;
    float lpHz = 20000.0f;
    bool reverse = false;
};

struct LaneState {
    EngineMode engine = EngineMode::Kick;
    bool mute = false;
    bool solo = false;
    float volume = 0.85f;     // 0..1
    float pan = 0.0f;         // -1..1
    float synthLevel = 0.9f;
    float sampleLevel = 0.0f;
    int chokeGroup = 0;       // 0 = none, 1..4 groups
    MacroState macros;
    MacroLocks locks;
    SampleSettings sample;
    LanePattern pattern;
};

struct GlobalState {
    GridResolution grid = GridResolution::Step16;
    float swing = 0.0f;           // 0..1 (0-100%)
    bool swingOn = false;
    float swingPreset = 0.58f;
    bool swing8th = false;        // false=16th swing, true=8th
    float humanize = 0.0f;        // 0..1 macro
    float humanizeTiming = 0.5f;  // depth when expanded
    float humanizeVelocity = 0.5f;
    float humanizeDecay = 0.2f;
    float masterVolume = 0.9f;
    bool limiterOn = true;
    bool isB = false;             // global A/B selection (per spec "A/B switch")
    bool barQuantizeSwitch = true;
    bool autoAlternate = false;
    int autoAlternateBars = 2;
    bool fillHeld = false;
    RandomSettings random;
};

inline int clampStepCount(int n) { return std::clamp(n, kMinSteps, kMaxSteps); }

inline juce::String laneParamId(int lane, const juce::String& suffix) {
    return "lane" + juce::String(lane) + "_" + suffix;
}

} // namespace dm
