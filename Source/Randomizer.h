#pragma once
#include "Types.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <random>
#include <vector>

namespace dm {

struct UndoSnapshot {
    juce::String name;
    std::array<LaneState, kNumLanes> lanes;
    GlobalState global;
};

class Randomizer {
public:
    void setSeed(uint32_t seed);
    uint32_t getSeed() const { return seed; }
    uint32_t nextSeed(); // advances and returns

    void randomizePattern(LaneState& lane, int laneIndex, const GlobalState& g, bool allLanes);
    void randomizeSound(LaneState& lane, const RandomSettings& s);
    void randomizeAll(std::array<LaneState, kNumLanes>& lanes, GlobalState& g, bool perLaneOnly, int laneIndex);

    // undo
    void pushUndo(const juce::String& name, const std::array<LaneState, kNumLanes>& lanes, const GlobalState& g);
    bool canUndo() const { return !undoStack.empty(); }
    bool undo(std::array<LaneState, kNumLanes>& lanes, GlobalState& g, juce::String& name);

    // helper for sample selection
    void setSamplePool(const std::vector<juce::File>& files) { samplePool = files; }
    const std::vector<juce::File>& getSamplePool() const { return samplePool; }
    bool randomizeSampleSelection(LaneState& lane);

private:
    uint32_t seed = 12345;
    std::mt19937 rng{12345};
    std::vector<UndoSnapshot> undoStack;
    std::vector<juce::File> samplePool;
    float rnd(); // 0..1
    int rndi(int lo, int hi);
    bool chance(float p);

    void applyEuclidean(Pattern& p, int steps, int hits, int rotation);
};
} // namespace dm
