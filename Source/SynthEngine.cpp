#include "SynthEngine.h"
#include <cmath>
#include <algorithm>

namespace dm {

static inline float clampf(float v, float lo, float hi) { return std::clamp(v, lo, hi); }
static inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }

float Voice::nextNoise() {
    uint32_t x = rng;
    if (x == 0) x = 0x12345678u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rng = x;
    return ((int32_t)x / 2147483648.0f);
}

void Voice::trigger(EngineMode m, float vel, const MacroState& macros, double sr, float decayMulIn) {
    active = true;
    mode = m;
    velocity = clampf(vel, 0.0f, 1.0f);
    sampleRate = sr > 0 ? sr : 44100.0;
    phase = 0.0;
    phase2 = 0.0;
    env = 1.0f;
    pitchEnv = 1.0f;
    noiseEnv = 1.0f;
    age = 0.0f;
    decayMul = std::max(0.1f, decayMulIn);
    pPitch = macros.pitch; pDecay = macros.decay; pTone = macros.tone; pDrive = macros.drive; pSnap = macros.snap;
    lpState = 0.0f; hpState = 0.0f; hpPrevIn = 0.0f;
    clapStage = 0; clapTimer = 0.0f; clapGain = 1.0f;
    if (rng == 0) rng = 24681357u;
}

static inline float fastTanh(float x) {
    // lightweight soft clip
    if (x > 3.0f) return 1.0f; if (x < -3.0f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

float Voice::render() {
    if (!active) return 0.0f;
    const float sr = (float)sampleRate;
    const float dt = 1.0f / sr;
    age += dt;

    float out = 0.0f;
    float driveAmt = 1.0f + pDrive * 6.0f;

    auto decaySeconds = [&](float minS, float maxS) {
        // pDecay 0..1 -> min..max, scaled by humanize decayMul
        float t = clampf(pDecay, 0.0f, 1.0f);
        float s = minS + (maxS - minS) * t * t; // exponential-ish feel
        return s * decayMul;
    };
    auto envCoef = [&](float seconds) {
        seconds = std::max(0.001f, seconds);
        return std::exp(-1.0f / (seconds * sr));
    };

    switch (mode) {
        case EngineMode::Kick: {
            float baseHz = 35.0f + pPitch * 45.0f; // 35-80
            float sweep = 120.0f + pSnap * 220.0f;
            float pEnv = pitchEnv;
            float freq = baseHz + sweep * pEnv * pEnv;
            phase += freq / sr;
            if (phase >= 1.0) phase -= std::floor(phase);
            float body = std::sin(2.0f * 3.14159265f * (float)phase);
            // click
            float click = (age < 0.008f) ? (nextNoise() * (1.0f - age / 0.008f) * pSnap) : 0.0f;
            out = (body * 1.1f + click * 0.5f) * env;
            pitchEnv *= envCoef(0.015f + (1.0f - pSnap) * 0.03f);
            env *= envCoef(decaySeconds(0.06f, 1.2f));
            // tone as gentle lowpass/opening
            {
                float cutoff = 800.0f + pTone * 6000.0f;
                float a = std::exp(-2.0f * 3.14159265f * cutoff / sr);
                lpState = (1.0f - a) * out + a * lpState;
                out = lpState;
            }
            if (env < 0.0005f) active = false;
            break;
        }
        case EngineMode::Snare: {
            float baseHz = 140.0f + pPitch * 120.0f;
            float sweep = 80.0f * pSnap;
            float freq = baseHz + sweep * pitchEnv;
            phase += freq / sr; if (phase >= 1.0) phase -= std::floor(phase);
            float toneOsc = std::sin(2.0f * 3.14159265f * (float)phase);
            // add a second partial
            phase2 += (freq * 1.8f) / sr; if (phase2 >= 1.0) phase2 -= std::floor(phase2);
            toneOsc += 0.45f * std::sin(2.0f * 3.14159265f * (float)phase2);
            float noise = nextNoise();
            // tone control balances tone/noise
            float toneMix = 0.25f + (1.0f - pTone) * 0.35f; // more tone when low
            float noiseMix = 0.35f + pTone * 0.65f;
            float nEnv = noiseEnv;
            out = (toneOsc * toneMix * env + noise * noiseMix * nEnv) * 0.9f;
            // snap transient
            if (age < 0.01f) out += nextNoise() * pSnap * (1.0f - age/0.01f) * 0.6f;
            pitchEnv *= envCoef(0.01f + 0.02f * (1.0f - pSnap));
            env *= envCoef(decaySeconds(0.04f, 0.45f));
            noiseEnv *= envCoef(decaySeconds(0.03f, 0.35f) * (0.7f + pTone * 0.3f));
            // band-ish shaping via simple lp
            {
                float cutoff = 1500.0f + pTone * 9000.0f;
                float a = std::exp(-2.0f * 3.14159265f * cutoff / sr);
                lpState = (1.0f - a) * out + a * lpState;
                out = lpState;
            }
            if (env < 0.0005f && noiseEnv < 0.0005f) active = false;
            break;
        }
        case EngineMode::Clap: {
            // bursty noise with staggered impulses
            float noise = nextNoise();
            float burst = 0.0f;
            // 3 quick bursts then tail
            float t = age;
            auto burstEnv = [&](float start, float len) {
                if (t < start || t > start + len) return 0.0f;
                float x = (t - start) / len;
                return (1.0f - x);
            };
            burst += burstEnv(0.0f, 0.012f) * 1.0f;
            burst += burstEnv(0.010f, 0.012f) * 0.8f;
            burst += burstEnv(0.020f, 0.012f) * 0.7f;
            float tail = (t > 0.025f) ? std::exp(-(t - 0.025f) / std::max(0.01f, decaySeconds(0.03f, 0.35f))) : 0.0f;
            float amp = std::max(burst, tail * 0.9f);
            // tone controls bandpass-ish color
            float cutoff = 1200.0f + pTone * 6000.0f;
            float a = std::exp(-2.0f * 3.14159265f * cutoff / sr);
            lpState = (1.0f - a) * noise + a * lpState;
            float hpC = 400.0f + pPitch * 800.0f;
            float ah = std::exp(-2.0f * 3.14159265f * hpC / sr);
            float hp = lpState - ( (1.0f-ah)*lpState + ah*hpState );
            hpState = (1.0f-ah)*lpState + ah*hpState;
            out = hp * amp * (0.9f + pSnap * 0.4f);
            env *= envCoef(decaySeconds(0.05f, 0.5f));
            if (age > 0.6f || (amp < 0.0004f && age > 0.05f)) active = false;
            break;
        }
        case EngineMode::HatMetal: {
            // metallic: mix of inharmonic square-ish partials + noise
            float base = 220.0f + pPitch * 2600.0f;
            float ratios[6] = {1.0f, 1.342f, 1.618f, 2.0f, 2.414f, 3.17f};
            float sig = 0.0f;
            double ph = phase;
            for (int i=0;i<6;++i) {
                double p = std::fmod(ph * ratios[i], 1.0);
                // square-ish
                sig += (p < 0.5 ? 1.0f : -1.0f) * (0.6f / (1.0f + i*0.35f));
            }
            phase += base / sr; if (phase >= 1.0) phase -= std::floor(phase);
            float noise = nextNoise() * 0.35f * pTone;
            float toneMix = 0.5f + (1.0f - pTone) * 0.3f;
            out = (sig * toneMix + noise) * env;
            // brightness / HP
            {
                float hpC = 2000.0f + pTone * 8000.0f;
                float ah = std::exp(-2.0f * 3.14159265f * hpC / sr);
                float hp = out - hpState;
                hpState = hpState + (1.0f - ah) * hp;
                out = hp;
            }
            // open/closed feel via decay (macro) plus snap gives tighter
            float dec = decaySeconds(0.01f, 0.6f) * (0.5f + (1.0f - pSnap) * 0.6f);
            env *= envCoef(dec);
            if (env < 0.0004f) active = false;
            break;
        }
        case EngineMode::TomPerc: {
            float baseHz = 60.0f + pPitch * 220.0f;
            float sweep = 60.0f + pSnap * 120.0f;
            float freq = baseHz + sweep * pitchEnv * pitchEnv;
            phase += freq / sr; if (phase >= 1.0) phase -= std::floor(phase);
            float body = std::sin(2.0f * 3.14159265f * (float)phase);
            // slight overtone
            phase2 += (freq * 1.5f) / sr; if (phase2 >= 1.0) phase2 -= std::floor(phase2);
            body += 0.2f * std::sin(2.0f * 3.14159265f * (float)phase2);
            float click = (age < 0.006f) ? nextNoise() * (1.0f - age/0.006f) * pSnap * 0.3f : 0.0f;
            out = (body * 0.9f + click) * env;
            pitchEnv *= envCoef(0.02f + (1.0f - pSnap) * 0.04f);
            env *= envCoef(decaySeconds(0.05f, 1.0f));
            {
                float cutoff = 600.0f + pTone * 5000.0f;
                float a = std::exp(-2.0f * 3.14159265f * cutoff / sr);
                lpState = (1.0f - a) * out + a * lpState;
                out = lpState;
            }
            if (env < 0.0005f) active = false;
            break;
        }
        case EngineMode::FMPerc: {
            // simple 2-op FM
            float baseHz = 80.0f + pPitch * 900.0f;
            float ratio = 1.0f + pTone * 8.0f; // tone maps to ratio/brightness
            float index = 0.5f + pSnap * 10.0f * env; // snap = FM amount
            phase2 += (baseHz * ratio) / sr; if (phase2 >= 1.0) phase2 -= std::floor(phase2);
            float mod = std::sin(2.0f * 3.14159265f * (float)phase2);
            phase += (baseHz + mod * index * baseHz) / sr; if (phase >= 1.0) phase -= std::floor(phase);
            float car = std::sin(2.0f * 3.14159265f * (float)phase);
            out = car * env;
            // subtle click
            if (age < 0.004f) out += nextNoise() * (1.0f - age/0.004f) * 0.2f;
            env *= envCoef(decaySeconds(0.02f, 0.8f));
            {
                float cutoff = 1000.0f + pTone * 10000.0f;
                float a = std::exp(-2.0f * 3.14159265f * cutoff / sr);
                lpState = (1.0f - a) * out + a * lpState;
                out = lpState;
            }
            if (env < 0.0005f) active = false;
            break;
        }
        default: active = false; break;
    }

    out = fastTanh(out * driveAmt) * velocity;
    return out;
}

void SynthEngine::prepare(double sr, int /*maxBlock*/) {
    sampleRate = sr;
    for (auto& v : voices) { v.active = false; v.sampleRate = sr; v.rng = (uint32_t)(reinterpret_cast<uintptr_t>(&v) & 0xffffffffu) + 1u; }
}

void SynthEngine::trigger(const LaneState& lane, float velocity, float decayMul) {
    // monophonic-ish per lane but allow a few overlapping for ratchets/tails: steal oldest inactive or round robin
    int idx = -1;
    for (int i=0;i<(int)voices.size();++i) { int j=(nextVoice+i)%(int)voices.size(); if (!voices[j].active) { idx=j; break; } }
    if (idx < 0) idx = nextVoice;
    nextVoice = (idx + 1) % (int)voices.size();
    voices[idx].trigger(lane.engine, velocity, lane.macros, sampleRate, decayMul);
}

void SynthEngine::render(juce::AudioBuffer<float>& buffer, int startSample, int numSamples) {
    if (numSamples <= 0) return;
    for (int s = 0; s < numSamples; ++s) {
        float mix = 0.0f;
        bool any = false;
        for (auto& v : voices) { if (v.active) { mix += v.render(); any = true; } }
        if (!any && s > 0) {
            // remaining samples are silent; quick fill
            // but we may have started mid-block; just continue (mix is 0)
        }
        buffer.addSample(0, startSample + s, mix);
        if (buffer.getNumChannels() > 1) buffer.addSample(1, startSample + s, mix);
        if (!any) {
            // if no voices active at all, we can break early? only if rest are zero; but buffer may already contain something? no, we only add.
            // check if all inactive
            bool stillAny = false;
            for (auto& v: voices) if (v.active) { stillAny = true; break; }
            if (!stillAny) break;
        }
    }
}

void SynthEngine::choke() {
    for (auto& v : voices) { v.active = false; v.env = 0.0f; }
}

bool SynthEngine::isActive() const {
    for (auto& v : voices) if (v.active) return true;
    return false;
}

} // namespace dm
