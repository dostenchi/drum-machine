#include "Sequencer.h"
#include <cmath>

namespace dm {

void Sequencer::prepare(double sr) {
    sampleRate = sr > 0 ? sr : 44100.0;
    reset();
}

void Sequencer::reset() {
    lastPpq = -1.0;
    wasPlaying = false;
    currentStep.fill(0);
    nextStepPpq.fill(0.0);
    cycleCount.fill(0);
    stepInCycle.fill(0);
    nextRollPpq.fill(-1.0);
    pendingSwitch = false;
    lastBarIndex = -1;
    barsSinceSwitch = 0;
}

float Sequencer::rand01() {
    // xorshift32
    uint32_t x = rngState;
    if (x == 0) x = 1;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rngState = x;
    return (x & 0xFFFFFF) / float(0x1000000); // [0,1)
}

static bool conditionPass(TrigCondition c, int cycle, bool fillHeld) {
    switch (c) {
        case TrigCondition::Always: return true;
        case TrigCondition::R1_2: return (cycle % 2) == 0;
        case TrigCondition::R2_2: return (cycle % 2) == 1;
        case TrigCondition::R1_4: return (cycle % 4) == 0;
        case TrigCondition::R2_4: return (cycle % 4) == 1;
        case TrigCondition::R3_4: return (cycle % 4) == 2;
        case TrigCondition::R4_4: return (cycle % 4) == 3;
        case TrigCondition::Fill: return fillHeld;
        case TrigCondition::NotFill: return !fillHeld;
        default: return true;
    }
}

double Sequencer::swingOffsetForStep(int stepIndex, const GlobalState& g) const {
    if (!g.swingOn || g.swing <= 0.0001f) return 0.0;
    // Apply swing to off steps (odd 16th steps in 16th grid; odd 8th steps in 8th swing mode)
    bool isOff = false;
    if (g.swing8th) {
        // 8th-note swing: in 16th grid, steps 2,6,10... (every 4th starting at 2) are the "off 8ths" in 16th terms
        // Better: treat pairs of 8th notes. For 16th grid, an 8th = 2 steps. Off 8th starts at step index 2,6,...
        isOff = ((stepIndex % 4) == 2);
    } else {
        // 16th-note swing: odd steps are swung
        isOff = (stepIndex % 2) == 1;
    }
    if (!isOff) return 0.0;
    // Offset in beats: positive delays the off step. Max ~ half a grid step.
    // Use a musical curve; 58% is classic.
    double amt = (double)g.swing; // 0..1
    // scale: at 1.0 delay by ~0.45 of a 16th step (0.1125 beats) for 16th swing
    double base = g.swing8th ? (gridStepBeats(g.grid) * 1.0) : gridStepBeats(g.grid);
    return amt * 0.45 * base;
}

bool Sequencer::shouldTrigger(const Step& s, int cycle, bool fillHeld, float& outVel,
                              float humanize, float humVel, float humDec, float& outDecayMul) {
    if (!s.on) return false;
    if (!conditionPass(s.condition, cycle, fillHeld)) return false;
    // probability
    float prob = std::clamp(s.probability, 0.0f, 1.0f);
    if (prob < 1.0f) {
        if (rand01() > prob) return false;
    }
    outVel = std::clamp(s.velocity, 0.0f, 1.0f);
    outDecayMul = 1.0f;
    if (humanize > 0.0001f) {
        float vAmt = humanize * std::clamp(humVel, 0.0f, 1.0f);
        float dAmt = humanize * std::clamp(humDec, 0.0f, 1.0f);
        // +/- variation
        outVel = std::clamp(outVel + (rand01() * 2.0f - 1.0f) * 0.25f * vAmt, 0.05f, 1.0f);
        outDecayMul = std::clamp(1.0f + (rand01() * 2.0f - 1.0f) * 0.4f * dAmt, 0.4f, 1.8f);
    }
    return true;
}

void Sequencer::process(const juce::AudioPlayHead::PositionInfo& pos, int numSamples,
                        const GlobalState& g, const std::array<LaneState, kNumLanes>& lanes,
                        std::vector<TriggerEvent>& outTriggers) {
    outTriggers.clear();
    auto bpmOpt = pos.getBpm();
    auto ppqOpt = pos.getPpqPosition();
    auto playingOpt = pos.getIsPlaying();
    if (!bpmOpt.hasValue() || !ppqOpt.hasValue() || !playingOpt.hasValue()) return;

    double bpm = *bpmOpt;
    double ppq = *ppqOpt;
    bool playing = *playingOpt;
    if (bpm <= 0.0) bpm = 120.0;

    // handle transport start/stop/loop
    if (playing && !wasPlaying) {
        // reset on play start
        for (int i=0;i<kNumLanes;++i) { currentStep[i]=0; cycleCount[i]=0; nextStepPpq[i]=ppq; nextRollPpq[i]=-1.0; }
        lastBarIndex = -1;
        barsSinceSwitch = 0;
    }
    if (!playing) {
        wasPlaying = false;
        lastPpq = ppq;
        return;
    }

    // detect loop/rewind: ppq jumped backwards
    if (wasPlaying && ppq < lastPpq - 0.001) {
        for (int i=0;i<kNumLanes;++i) { currentStep[i]=0; cycleCount[i]=0; nextStepPpq[i]=ppq; nextRollPpq[i]=-1.0; }
        lastBarIndex = -1;
        barsSinceSwitch = 0;
    }

    // bar-quantized A/B switch handling
    double tsNum = 4.0; double tsDen = 4.0;
    if (auto ts = pos.getTimeSignature()) { tsNum = ts->numerator; tsDen = ts->denominator; }
    double barBeats = tsNum * (4.0 / tsDen);
    if (barBeats <= 0.0) barBeats = 4.0;
    long long barIndex = (long long)std::floor(ppq / barBeats + 1e-9);
    if (lastBarIndex >= 0 && barIndex != lastBarIndex) {
        // crossed bar boundary
        barsSinceSwitch++;
        if (pendingSwitch && g.barQuantizeSwitch) {
            // apply at bar boundary
            // (actual switch is applied by setting laneOnB; caller syncs GlobalState.isB)
            for (auto &v : laneOnB) v = pendingSwitchToB;
            pendingSwitch = false;
            barsSinceSwitch = 0;
        } else if (g.autoAlternate && barsSinceSwitch >= std::max(1, g.autoAlternateBars)) {
            bool newB = !laneOnB[0];
            for (auto &v : laneOnB) v = newB;
            barsSinceSwitch = 0;
        }
    } else if (lastBarIndex < 0) {
        lastBarIndex = barIndex;
    }
    // apply immediate pending switch (no quantize)
    if (pendingSwitch && !g.barQuantizeSwitch) {
        for (auto &v : laneOnB) v = pendingSwitchToB;
        pendingSwitch = false;
        barsSinceSwitch = 0;
    }
    lastBarIndex = barIndex;

    double sr = sampleRate;
    double beatsPerSample = bpm / (60.0 * sr);
    double blockStartPpq = ppq;
    double blockEndPpq = ppq + beatsPerSample * (double)numSamples;

    for (int lane = 0; lane < kNumLanes; ++lane) {
        const auto& ls = lanes[(size_t)lane];
        const auto& lp = ls.pattern;
        int len = clampStepCount(lp.length);
        if (len <= 0) continue;
        double stepBeats = gridStepBeats(g.grid);
        double patternBeats = stepBeats * (double)len;

        // normalize nextStepPpq into a reasonable window
        // If uninitialized or far behind, snap to current bar/grid aligned position
        if (!wasPlaying || nextStepPpq[lane] < blockStartPpq - patternBeats * 2.0) {
            // compute current step index from ppq
            double rel = ppq;
            // align to pattern start relative to 0
            double patPos = std::fmod(rel, patternBeats);
            if (patPos < 0) patPos += patternBeats;
            int idx = (int)std::floor(patPos / stepBeats + 1e-9);
            idx = std::clamp(idx, 0, len-1);
            currentStep[lane] = idx;
            nextStepPpq[lane] = ppq - std::fmod(patPos, stepBeats); // start of current step
            if (nextStepPpq[lane] < blockStartPpq - stepBeats) nextStepPpq[lane] = blockStartPpq;
        }

        // iterate steps that fall within [blockStartPpq, blockEndPpq)
        // safety cap
        int guard = 0;
        double stepPpq = nextStepPpq[lane];
        // back up if somehow ahead in weird ways: ensure we don't miss
        // but don't go too far back
        while (stepPpq < blockStartPpq - stepBeats * 0.5 && guard < kMaxSteps*4) { stepPpq += stepBeats; currentStep[lane] = (currentStep[lane]+1)%len; guard++; }
        guard = 0;
        while (stepPpq < blockEndPpq + stepBeats * 0.001 && guard < kMaxSteps * 8) {
            int si = currentStep[lane];
            if (si < 0 || si >= len) { si = 0; currentStep[lane] = 0; }
            const Pattern& pat = lp.active(laneOnB[lane]);
            // clamp to pattern length (A/B share length, but keep safe)
            const Step& s = (si < kMaxSteps) ? pat.steps[(size_t)si] : pat.steps[0];

            // compute swung/nudged trigger time
            double swungPpq = stepPpq + swingOffsetForStep(si, g);
            // per-step nudge: -0.5..+0.5 of grid step
            swungPpq += (double)std::clamp(s.nudge, -0.5f, 0.5f) * stepBeats;
            // humanize timing
            double humT = 0.0;
            if (g.humanize > 0.0001f) {
                double tAmt = g.humanize * std::clamp(g.humanizeTiming, 0.0f, 1.0f);
                humT = (rand01() * 2.0 - 1.0) * 0.03 * tAmt; // up to ~30ms-ish in beats at 120bpm = 0.06 beats max
                // scale by tempo to keep musical (convert ~beats feel)
                humT = (rand01() * 2.0 - 1.0) * 0.02 * tAmt * (bpm / 120.0);
                swungPpq += humT;
            }

            // schedule if inside block
            if (swungPpq >= blockStartPpq && swungPpq < blockEndPpq) {
                float vel = s.velocity;
                float decayMul = 1.0f;
                if (shouldTrigger(s, cycleCount[lane], g.fillHeld, vel, g.humanize, g.humanizeVelocity, g.humanizeDecay, decayMul)) {
                    int rat = std::max(1, s.ratchet);
                    if (rat != 1 && rat != 2 && rat != 3 && rat != 4 && rat != 6 && rat != 8) rat = 1;
                    double ratIntervalBeats = stepBeats / (double)rat;
                    for (int r = 0; r < rat; ++r) {
                        double rPpq = swungPpq + r * ratIntervalBeats;
                        if (rPpq >= blockEndPpq) break;
                        float rVel = vel;
                        if (rat > 1 && s.ramp != RampDir::None) {
                            float t = (rat == 1) ? 0.0f : (float)r / (float)(rat - 1);
                            if (s.ramp == RampDir::Up) rVel = vel * (0.45f + 0.55f * t);
                            else rVel = vel * (1.0f - 0.55f * t);
                        }
                        // small decay for ratchets
                        if (r > 0) rVel *= 0.92f;
                        int sampleOffset = (int)std::round((rPpq - blockStartPpq) / beatsPerSample);
                        sampleOffset = std::clamp(sampleOffset, 0, numSamples - 1);
                        outTriggers.push_back({lane, std::clamp(rVel, 0.0f, 1.0f), decayMul, sampleOffset, r > 0});
                    }
                }
            }

            // momentary roll: when held, generate ratchets on a fast interval (1/16 or 1/32 depending grid) at step rate / 4
            if (rollHeld[lane]) {
                // fire extra roll triggers based on a fixed subdivision of the step
                int rollDiv = 4;
                double rollInterval = stepBeats / (double)rollDiv;
                for (int r = 0; r < rollDiv; ++r) {
                    double rPpq = stepPpq + r * rollInterval;
                    // avoid double-firing main step when it's already triggered; offset slightly
                    // only fire roll if inside block
                    if (rPpq >= blockStartPpq && rPpq < blockEndPpq) {
                        // only if not the exact main trigger we already emitted? keep simple: emit as quiet extra
                        // Skip r==0 to avoid duplicating the main step (main step already handled)
                        if (r == 0) continue;
                        int sampleOffset = (int)std::round((rPpq - blockStartPpq) / beatsPerSample);
                        sampleOffset = std::clamp(sampleOffset, 0, numSamples - 1);
                        float rVel = std::clamp(s.velocity * 0.75f, 0.05f, 1.0f);
                        outTriggers.push_back({lane, rVel, 1.0f, sampleOffset, true});
                    }
                }
            }

            // advance
            stepPpq += stepBeats;
            currentStep[lane] = (si + 1) % len;
            if (currentStep[lane] == 0) cycleCount[lane] = (cycleCount[lane] + 1) % 1024;
            guard++;
        }
        nextStepPpq[lane] = stepPpq;
    }

    lastPpq = blockEndPpq;
    wasPlaying = playing;
}

void Sequencer::toggleABNow(GlobalState& g) {
    g.isB = !g.isB;
    for (auto &v : laneOnB) v = g.isB;
}

} // namespace dm
