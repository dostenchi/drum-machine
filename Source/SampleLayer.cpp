#include "SampleLayer.h"
#include <cmath>

namespace dm {

static inline float clampf(float v, float lo, float hi) { return std::clamp(v, lo, hi); }

void SampleLayer::prepare(double sr, int) {
    currentSampleRate = sr > 0 ? sr : 44100.0;
    formatManager.registerBasicFormats();
}

void SampleLayer::loadFile(const juce::File& file) {
    if (!file.existsAsFile()) return;
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader) return;
    juce::AudioBuffer<float> newBuf((int)std::max(1, (int)reader->numChannels), (int)reader->lengthInSamples);
    reader->read(&newBuf, 0, (int)reader->lengthInSamples, 0, true, true);
    buffer = std::move(newBuf);
    sourceSampleRate = reader->sampleRate > 0 ? reader->sampleRate : currentSampleRate;
    loadedFile = file;
    name = file.getFileName();
    active = false;
    position = 0.0;
}

void SampleLayer::clear() {
    buffer.setSize(0, 0);
    loadedFile = juce::File();
    name.clear();
    active = false;
}

void SampleLayer::trigger(float vel) {
    if (buffer.getNumSamples() <= 0) return;
    active = true;
    velocity = clampf(vel, 0.0f, 1.0f);
    // position set in render based on settings (start/end/reverse) because settings passed there
    position = -1.0; // sentinel to init in render
}

void SampleLayer::choke() {
    active = false;
}

float SampleLayer::sampleAt(double pos, int channel) const {
    const int n = buffer.getNumSamples();
    if (n <= 0) return 0.0f;
    if (pos < 0.0 || pos >= (double)(n - 1)) {
        int i = (int)std::clamp((int)std::floor(pos), 0, n - 1);
        int ch = std::min(channel, buffer.getNumChannels() - 1);
        return buffer.getSample(ch, i);
    }
    int i0 = (int)std::floor(pos);
    int i1 = std::min(i0 + 1, n - 1);
    float frac = (float)(pos - (double)i0);
    int ch = std::min(channel, buffer.getNumChannels() - 1);
    float a = buffer.getSample(ch, i0);
    float b = buffer.getSample(ch, i1);
    return a + (b - a) * frac;
}

void SampleLayer::render(juce::AudioBuffer<float>& out, int startSample, int numSamples, const SampleSettings& settings) {
    if (!active || buffer.getNumSamples() <= 0 || numSamples <= 0) return;
    const int n = buffer.getNumSamples();
    int startIdx = (int)std::floor(clampf((float)settings.startNorm, 0.0f, 1.0f) * (float)(n - 1));
    int endIdx = (int)std::floor(clampf((float)settings.endNorm, 0.0f, 1.0f) * (float)(n - 1));
    if (endIdx <= startIdx) endIdx = std::min(startIdx + 1, n - 1);
    if (position < 0.0) {
        playingReverse = settings.reverse;
        position = playingReverse ? (double)endIdx : (double)startIdx;
        // reset filter state on trigger
        lpStateL = lpStateR = 0.0f;
        hpStateL = hpStateR = 0.0f;
    }

    double speed = std::pow(2.0, (double)settings.tuneSemis / 12.0) * (sourceSampleRate / currentSampleRate);
    if (playingReverse) speed = -std::abs(speed);
    else speed = std::abs(speed);

    float gain = juce::Decibels::decibelsToGain(settings.gainDb) * velocity;
    const float sr = (float)currentSampleRate;
    float hpHz = clampf(settings.hpHz, 20.0f, 18000.0f);
    float lpHz = clampf(settings.lpHz, 40.0f, 20000.0f);
    float lpA = std::exp(-2.0f * 3.14159265f * lpHz / sr);
    float hpA = std::exp(-2.0f * 3.14159265f * hpHz / sr);

    const int outChans = out.getNumChannels();
    const int srcChans = buffer.getNumChannels();

    for (int i = 0; i < numSamples; ++i) {
        if (!active) break;
        if (!playingReverse && position >= (double)endIdx) { active = false; break; }
        if (playingReverse && position <= (double)startIdx) { active = false; break; }

        float l = sampleAt(position, 0);
        float r = sampleAt(position, srcChans > 1 ? 1 : 0);

        // LP
        lpStateL = (1.0f - lpA) * l + lpA * lpStateL;
        lpStateR = (1.0f - lpA) * r + lpA * lpStateR;
        l = lpStateL; r = lpStateR;
        // HP (simple one-pole)
        float hpOutL = l - hpStateL;
        hpStateL = hpStateL + (1.0f - hpA) * hpOutL;
        float hpOutR = r - hpStateR;
        hpStateR = hpStateR + (1.0f - hpA) * hpOutR;
        l = hpOutL; r = hpOutR;

        l *= gain; r *= gain;
        if (outChans >= 1) out.addSample(0, startSample + i, l);
        if (outChans >= 2) out.addSample(1, startSample + i, r);

        position += speed;
    }
}

} // namespace dm
