#pragma once
#include "Types.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <random>

namespace dm {

struct TriggerEvent {
    int lane = 0;
    float velocity = 1.0f;
    float decayMul = 1.0f; // humanize decay
    int sampleOffset = 0;  // samples into current block
    bool isRatchet = false;
};

class Sequencer {
public:
    void prepare(double sampleRate);
    // Call every block. Returns triggers to fire in this block.
    void process(const juce::AudioPlayHead::PositionInfo& pos, int numSamples,
                 const GlobalState& g, const std::array<LaneState, kNumLanes>& lanes,
                 std::vector<TriggerEvent>& outTriggers);

    void reset();
    int getCurrentStep(int lane) const { return currentStep[lane]; }
    bool isLaneOnB(int lane) const { return laneOnB[lane]; }
    double getPlayheadPpq() const { return lastPpq; }

    // For UI
    void setPendingSwitch(bool toB) { pendingSwitch = true; pendingSwitchToB = toB; pendingSwitchIsGlobal = true; }
    void toggleABNow(GlobalState& g); // immediate or quantized handled externally
    void requestSwitch(bool toB) { pendingSwitch = true; pendingSwitchToB = toB; pendingSwitchIsGlobal = true; }

    // cycle counters per lane (for conditions)
    int getCycleCount(int lane) const { return cycleCount[lane]; }

    // force immediate switch state
    void setLaneOnB(int lane, bool b) { laneOnB[lane] = b; }
    void setAllOnB(bool b) { for (auto &v: laneOnB) v=b; }

    uint32_t rngState = 1;
    float rand01();
    
    // momentary roll
    void setRollHeld(int lane, bool held) { rollHeld[lane] = held; }
    bool isRollHeld(int lane) const { return rollHeld[lane]; }

private:
    double sampleRate = 44100.0;
    double lastPpq = -1.0;
    bool wasPlaying = false;
    std::array<int, kNumLanes> currentStep{};
    std::array<double, kNumLanes> nextStepPpq{}; // absolute PPQ of next step boundary
    std::array<bool, kNumLanes> laneOnB{};
    std::array<int, kNumLanes> cycleCount{}; // increments when pattern wraps
    std::array<int, kNumLanes> stepInCycle{}; // steps fired in current cycle
    std::array<bool, kNumLanes> rollHeld{};
    std::array<double, kNumLanes> nextRollPpq{};
    bool pendingSwitch = false;
    bool pendingSwitchToB = false;
    bool pendingSwitchIsGlobal = true;
    long long lastBarIndex = -1;
    int barsSinceSwitch = 0;

    bool shouldTrigger(const Step& s, int cycle, bool fillHeld, float& outVel, float humanize, float humVel, float humDec, float& outDecayMul);
    double swingOffsetForStep(int stepIndex, const GlobalState& g) const;
    void scheduleStep(int lane, int stepIndex, double stepPpq, double bpm, const GlobalState& g,
                      const LaneState& laneState, int numSamples, double blockStartPpq, double blockEndPpq,
                      double sr, std::vector<TriggerEvent>& out);
};
} // namespace dm
