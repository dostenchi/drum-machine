#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace dm {

DrumMachineProcessor::DrumMachineProcessor()
    : AudioProcessor(BusesProperties()
        .withOutput("Master", juce::AudioChannelSet::stereo(), true)
        .withOutput("Kick Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("Snare Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("Clap Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("Hat Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("OH Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("Perc1 Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("Perc2 Out", juce::AudioChannelSet::stereo(), false)
        .withOutput("Bass Out", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, "PARAMS", createParameterLayout())
{
    initDefaultLanes();
    for (int i=0;i<kNumLanes;++i) playheadStep[i].store(0);

    const char* globals[] = {"swing","swingOn","swingPreset","swing8th","humanize","humTiming","humVelocity","humDecay",
        "masterVolume","limiterOn","grid","density","grooveBias","randomAmount","randomMode","seed",
        "barQuantize","autoAlternate","autoAltBars"};
    for (auto* g : globals) apvts.addParameterListener(g, this);

    for (int i=0;i<kNumLanes;++i) {
        for (auto* s : {"engine","mute","solo","volume","pan","synthLevel","sampleLevel","choke","pitch","decay","tone","drive","snap","length"}) {
            apvts.addParameterListener(laneParamId(i,s), this);
        }
    }
}

DrumMachineProcessor::~DrumMachineProcessor() = default;

void DrumMachineProcessor::initDefaultLanes() {
    const EngineMode defaults[kNumLanes] = { EngineMode::Kick, EngineMode::Snare, EngineMode::Clap, EngineMode::HatMetal, EngineMode::HatMetal, EngineMode::TomPerc, EngineMode::FMPerc, EngineMode::TomPerc };
    for (int i=0;i<kNumLanes;++i) {
        lanes[(size_t)i] = LaneState{};
        lanes[(size_t)i].engine = defaults[i];
        lanes[(size_t)i].pattern.length = kDefaultSteps;
        lanes[(size_t)i].pattern.a.length = kDefaultSteps;
        lanes[(size_t)i].pattern.b.length = kDefaultSteps;
        auto& m = lanes[(size_t)i].macros;
        switch (defaults[i]) {
            case EngineMode::Kick: m = {0.35f,0.45f,0.45f,0.25f,0.55f}; break;
            case EngineMode::Snare: m = {0.45f,0.35f,0.55f,0.15f,0.5f}; break;
            case EngineMode::Clap: m = {0.5f,0.45f,0.6f,0.1f,0.45f}; break;
            case EngineMode::HatMetal: m = {0.65f, i==3?0.2f:0.55f,0.7f,0.1f,0.5f}; break;
            case EngineMode::TomPerc: m = {0.45f,0.45f,0.5f,0.15f,0.4f}; break;
            case EngineMode::FMPerc: m = {0.55f,0.35f,0.5f,0.1f,0.6f}; break;
            default: break;
        }
        if (i == 3) lanes[(size_t)i].chokeGroup = 1;
        if (i == 4) { lanes[(size_t)i].chokeGroup = 1; lanes[(size_t)i].sampleLevel = 0.0f; lanes[(size_t)i].synthLevel = 0.9f; }
    }
    global = GlobalState{};
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumMachineProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>("swing", "Swing", juce::NormalisableRange<float>(0.f,1.f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("swingOn", "Swing On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("swingPreset", "Swing Preset", juce::NormalisableRange<float>(0.f,1.f), 0.58f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("swing8th", "Swing 8th", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("humanize", "Humanize", juce::NormalisableRange<float>(0.f,1.f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("humTiming", "Humanize Timing", juce::NormalisableRange<float>(0.f,1.f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("humVelocity", "Humanize Velocity", juce::NormalisableRange<float>(0.f,1.f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("humDecay", "Humanize Decay", juce::NormalisableRange<float>(0.f,1.f), 0.2f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("masterVolume", "Master Volume", juce::NormalisableRange<float>(0.f,1.f), 0.9f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("limiterOn", "Limiter On", true));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("grid", "Grid", juce::StringArray{"1/16","1/32","1/8T","1/16T"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("density", "Density", juce::NormalisableRange<float>(0.f,1.f), 0.35f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("grooveBias", "Groove Bias", juce::NormalisableRange<float>(0.f,1.f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("randomAmount", "Random Amount", juce::NormalisableRange<float>(0.f,1.f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("randomMode", "Random Mode", juce::StringArray{"Free","Euclidean","Syncopated","Sparse","Busy"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterInt>("seed", "Seed", 1, 999999, 12345));
    params.push_back(std::make_unique<juce::AudioParameterBool>("barQuantize", "Bar Quantize Switch", true));
    params.push_back(std::make_unique<juce::AudioParameterBool>("autoAlternate", "Auto Alternate", false));
    params.push_back(std::make_unique<juce::AudioParameterInt>("autoAltBars", "Auto Alternate Bars", 1, 16, 2));

    juce::StringArray engineChoices{"Kick","Snare","Clap","Hat/Metal","Tom/Perc","FM Perc"};
    for (int i=0;i<kNumLanes;++i) {
        auto p = [i](const juce::String& s){ return laneParamId(i,s); };
        int defEngine = 0;
        if (i==0) defEngine=0; else if(i==1) defEngine=1; else if(i==2) defEngine=2; else if(i==3) defEngine=3; else if(i==4) defEngine=3; else if(i==5) defEngine=4; else if(i==6) defEngine=5; else if(i==7) defEngine=4;
        params.push_back(std::make_unique<juce::AudioParameterChoice>(p("engine"), "Lane "+juce::String(i+1)+" Engine", engineChoices, defEngine));
        params.push_back(std::make_unique<juce::AudioParameterBool>(p("mute"), "Lane "+juce::String(i+1)+" Mute", false));
        params.push_back(std::make_unique<juce::AudioParameterBool>(p("solo"), "Lane "+juce::String(i+1)+" Solo", false));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("volume"), "Lane "+juce::String(i+1)+" Volume", juce::NormalisableRange<float>(0.f,1.f), 0.85f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("pan"), "Lane "+juce::String(i+1)+" Pan", juce::NormalisableRange<float>(-1.f,1.f), 0.0f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("synthLevel"), "Lane "+juce::String(i+1)+" Synth", juce::NormalisableRange<float>(0.f,1.f), 0.9f));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("sampleLevel"), "Lane "+juce::String(i+1)+" Sample", juce::NormalisableRange<float>(0.f,1.f), 0.0f));
        int defChoke = (i==3 || i==4) ? 1 : 0;
        float defPitch=0.5f, defDecay=0.45f, defTone=0.5f, defDrive=0.15f, defSnap=0.5f;
        if (i==0){ defPitch=0.35f; defDecay=0.45f; defTone=0.45f; defDrive=0.25f; defSnap=0.55f; }
        else if (i==1){ defPitch=0.45f; defDecay=0.35f; defTone=0.55f; defDrive=0.15f; defSnap=0.5f; }
        else if (i==2){ defPitch=0.5f; defDecay=0.45f; defTone=0.6f; defDrive=0.1f; defSnap=0.45f; }
        else if (i==3){ defPitch=0.65f; defDecay=0.2f; defTone=0.7f; defDrive=0.1f; defSnap=0.5f; }
        else if (i==4){ defPitch=0.65f; defDecay=0.55f; defTone=0.7f; defDrive=0.1f; defSnap=0.5f; }
        else if (i==5){ defPitch=0.45f; defDecay=0.45f; defTone=0.5f; defDrive=0.15f; defSnap=0.4f; }
        else if (i==6){ defPitch=0.55f; defDecay=0.35f; defTone=0.5f; defDrive=0.1f; defSnap=0.6f; }
        else if (i==7){ defPitch=0.45f; defDecay=0.45f; defTone=0.5f; defDrive=0.15f; defSnap=0.4f; }
        params.push_back(std::make_unique<juce::AudioParameterInt>(p("choke"), "Lane "+juce::String(i+1)+" Choke", 0, 4, defChoke));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("pitch"), "Lane "+juce::String(i+1)+" Pitch", juce::NormalisableRange<float>(0.f,1.f), defPitch));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("decay"), "Lane "+juce::String(i+1)+" Decay", juce::NormalisableRange<float>(0.f,1.f), defDecay));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("tone"), "Lane "+juce::String(i+1)+" Tone", juce::NormalisableRange<float>(0.f,1.f), defTone));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("drive"), "Lane "+juce::String(i+1)+" Drive", juce::NormalisableRange<float>(0.f,1.f), defDrive));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(p("snap"), "Lane "+juce::String(i+1)+" Snap", juce::NormalisableRange<float>(0.f,1.f), defSnap));
        params.push_back(std::make_unique<juce::AudioParameterInt>(p("length"), "Lane "+juce::String(i+1)+" Length", 1, 64, 16));
    }
    return { params.begin(), params.end() };
}

void DrumMachineProcessor::syncFromParams() {
    global.swing = apvts.getRawParameterValue("swing")->load();
    global.swingOn = apvts.getRawParameterValue("swingOn")->load() > 0.5f;
    global.swingPreset = apvts.getRawParameterValue("swingPreset")->load();
    global.swing8th = apvts.getRawParameterValue("swing8th")->load() > 0.5f;
    global.humanize = apvts.getRawParameterValue("humanize")->load();
    global.humanizeTiming = apvts.getRawParameterValue("humTiming")->load();
    global.humanizeVelocity = apvts.getRawParameterValue("humVelocity")->load();
    global.humanizeDecay = apvts.getRawParameterValue("humDecay")->load();
    global.masterVolume = apvts.getRawParameterValue("masterVolume")->load();
    global.limiterOn = apvts.getRawParameterValue("limiterOn")->load() > 0.5f;
    global.grid = (GridResolution) std::clamp((int)apvts.getRawParameterValue("grid")->load(), 0, 3);
    global.random.density = apvts.getRawParameterValue("density")->load();
    global.random.grooveBias = apvts.getRawParameterValue("grooveBias")->load();
    global.random.amount = apvts.getRawParameterValue("randomAmount")->load();
    global.random.mode = (RandomMode) std::clamp((int)apvts.getRawParameterValue("randomMode")->load(), 0, 4);
    global.random.seed = (uint32_t) apvts.getRawParameterValue("seed")->load();
    global.barQuantizeSwitch = apvts.getRawParameterValue("barQuantize")->load() > 0.5f;
    global.autoAlternate = apvts.getRawParameterValue("autoAlternate")->load() > 0.5f;
    global.autoAlternateBars = (int) apvts.getRawParameterValue("autoAltBars")->load();

    for (int i=0;i<kNumLanes;++i) {
        auto p = [i](const juce::String& s){ return laneParamId(i,s); };
        auto& l = lanes[(size_t)i];
        l.engine = (EngineMode) std::clamp((int)apvts.getRawParameterValue(p("engine"))->load(), 0, (int)EngineMode::NumModes-1);
        l.mute = apvts.getRawParameterValue(p("mute"))->load() > 0.5f;
        l.solo = apvts.getRawParameterValue(p("solo"))->load() > 0.5f;
        l.volume = apvts.getRawParameterValue(p("volume"))->load();
        l.pan = apvts.getRawParameterValue(p("pan"))->load();
        l.synthLevel = apvts.getRawParameterValue(p("synthLevel"))->load();
        l.sampleLevel = apvts.getRawParameterValue(p("sampleLevel"))->load();
        l.chokeGroup = (int) apvts.getRawParameterValue(p("choke"))->load();
        l.macros.pitch = apvts.getRawParameterValue(p("pitch"))->load();
        l.macros.decay = apvts.getRawParameterValue(p("decay"))->load();
        l.macros.tone  = apvts.getRawParameterValue(p("tone"))->load();
        l.macros.drive = apvts.getRawParameterValue(p("drive"))->load();
        l.macros.snap  = apvts.getRawParameterValue(p("snap"))->load();
        int newLen = clampStepCount((int) apvts.getRawParameterValue(p("length"))->load());
        if (newLen != l.pattern.length) {
            l.pattern.length = newLen;
            l.pattern.a.length = newLen;
            l.pattern.b.length = newLen;
        }
    }
}

void DrumMachineProcessor::parameterChanged(const juce::String&, float) {}

bool DrumMachineProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i) {
        auto set = layouts.getChannelSet(false, i);
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void DrumMachineProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    sequencer.prepare(sampleRate);
    for (int i=0;i<kNumLanes;++i) {
        synths[(size_t)i].prepare(sampleRate, samplesPerBlock);
        samplers[(size_t)i].prepare(sampleRate, samplesPerBlock);
    }
    tempBuffer.setSize(2, samplesPerBlock, false, true, false);
    triggerBuffer.clear();
    triggerBuffer.reserve(256);
}

void DrumMachineProcessor::releaseResources() {}

void DrumMachineProcessor::applyChokes(int triggeredLane) {
    // called from audio thread; uses current lane config snapshot copied into member lanes
    int group = 0;
    {
        // lanes chokeGroup is stable enough; read directly
        group = lanes[(size_t)triggeredLane].chokeGroup;
    }
    if (group <= 0) return;
    for (int i=0;i<kNumLanes;++i) {
        if (i == triggeredLane) continue;
        if (lanes[(size_t)i].chokeGroup == group) {
            synths[(size_t)i].choke();
            samplers[(size_t)i].choke();
        }
    }
}

void DrumMachineProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    for (int bus = 0; bus < getBusCount(false); ++bus) {
        auto b = getBusBuffer(buffer, false, bus);
        if (b.getNumChannels() > 0) b.clear();
    }

    std::array<LaneState, kNumLanes> lanesCopy;
    GlobalState globalCopy;
    {
        const juce::ScopedLock sl(stateLock);
        syncFromParams();
        lanesCopy = lanes;
        globalCopy = global;
    }

    auto* ph = getPlayHead();
    bool gotPos = false;
    juce::AudioPlayHead::PositionInfo posInfo;
    if (ph) {
        if (auto p = ph->getPosition()) { posInfo = *p; gotPos = true; }
    }

    if (gotPos) {
        if (auto bpm = posInfo.getBpm()) lastHostBpm.store(*bpm);
        if (auto playing = posInfo.getIsPlaying()) hostPlaying.store(*playing);
    }

    triggerBuffer.clear();
    if (gotPos) {
        sequencer.process(posInfo, numSamples, globalCopy, lanesCopy, triggerBuffer);
    }
    for (int i=0;i<kNumLanes;++i) playheadStep[i].store(sequencer.getCurrentStep(i));

    bool anySolo = false;
    for (int i=0;i<kNumLanes;++i) if (lanesCopy[(size_t)i].solo) { anySolo = true; break; }

    if (tempBuffer.getNumSamples() < numSamples) tempBuffer.setSize(2, numSamples, false, false, true);
    auto masterBus = getBusBuffer(buffer, false, 0);
    if (masterBus.getNumChannels() == 0) return;

    for (int lane = 0; lane < kNumLanes; ++lane) {
        auto& ls = lanesCopy[(size_t)lane];
        bool audible = !ls.mute && (!anySolo || ls.solo);

        for (auto& t : triggerBuffer) {
            if (t.lane != lane) continue;
            applyChokes(lane);
            synths[(size_t)lane].trigger(ls, t.velocity, t.decayMul);
            if (ls.sampleLevel > 0.001f && samplers[(size_t)lane].isLoaded()) {
                samplers[(size_t)lane].trigger(t.velocity);
            }
        }

        tempBuffer.clear(0, 0, numSamples);
        if (tempBuffer.getNumChannels() > 1) tempBuffer.clear(1, 0, numSamples);

        if (ls.synthLevel > 0.001f) {
            juce::AudioBuffer<float> synthBuf(2, numSamples);
            synthBuf.clear();
            synths[(size_t)lane].render(synthBuf, 0, numSamples);
            synthBuf.applyGain(ls.synthLevel);
            for (int ch=0; ch<2; ++ch)
                tempBuffer.addFrom(ch, 0, synthBuf, ch, 0, numSamples);
        }

        if (ls.sampleLevel > 0.001f && samplers[(size_t)lane].isLoaded()) {
            juce::AudioBuffer<float> sampBuf(2, numSamples);
            sampBuf.clear();
            samplers[(size_t)lane].render(sampBuf, 0, numSamples, ls.sample);
            sampBuf.applyGain(ls.sampleLevel);
            for (int ch=0; ch<2; ++ch)
                tempBuffer.addFrom(ch, 0, sampBuf, ch, 0, numSamples);
        }

        float vol = std::clamp(ls.volume, 0.0f, 1.0f);
        float pan = std::clamp(ls.pan, -1.0f, 1.0f);
        float lGain = vol * (pan <= 0.0f ? 1.0f : 1.0f - pan);
        float rGain = vol * (pan >= 0.0f ? 1.0f : 1.0f + pan);
        tempBuffer.applyGain(0, 0, numSamples, lGain);
        tempBuffer.applyGain(1, 0, numSamples, rGain);

        if (getBusCount(false) > lane + 1) {
            auto laneBus = getBusBuffer(buffer, false, lane + 1);
            if (laneBus.getNumChannels() >= 2) {
                laneBus->addFrom(0, 0, tempBuffer, 0, 0, numSamples);
                laneBus->addFrom(1, 0, tempBuffer, 1, 0, numSamples);
            }
        }

        if (audible && masterBus.getNumChannels() >= 2) {
            masterBus->addFrom(0, 0, tempBuffer, 0, 0, numSamples);
            masterBus->addFrom(1, 0, tempBuffer, 1, 0, numSamples);
        }
    }

    float masterVol = std::clamp(globalCopy.masterVolume, 0.0f, 1.0f);
    masterBus.applyGain(masterVol);

    if (globalCopy.limiterOn) {
        for (int ch = 0; ch < masterBus.getNumChannels(); ++ch) {
            auto* data = masterBus.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i) {
                float x = data[i];
                if (x > 1.0f) x = 1.0f - std::exp(-(x - 1.0f));
                else if (x < -1.0f) x = -1.0f + std::exp(-(-x - 1.0f));
                data[i] = std::clamp(x, -1.2f, 1.2f);
            }
        }
    }
}

void DrumMachineProcessor::triggerLane(int lane, float velocity) {
    if (lane < 0 || lane >= kNumLanes) return;
    const juce::ScopedLock sl(stateLock);
    synths[(size_t)lane].trigger(lanes[(size_t)lane], velocity, 1.0f);
    if (lanes[(size_t)lane].sampleLevel > 0.001f && samplers[(size_t)lane].isLoaded())
        samplers[(size_t)lane].trigger(velocity);
}

void DrumMachineProcessor::loadSample(int lane, const juce::File& file) {
    if (lane < 0 || lane >= kNumLanes) return;
    {
        const juce::ScopedLock sl(stateLock);
        samplers[(size_t)lane].loadFile(file);
        lanes[(size_t)lane].sample.file = file;
        lanes[(size_t)lane].sample.name = file.getFileName();
        if (lanes[(size_t)lane].sampleLevel <= 0.001f) lanes[(size_t)lane].sampleLevel = 0.8f;
    }
}

void DrumMachineProcessor::clearSample(int lane) {
    if (lane < 0 || lane >= kNumLanes) return;
    const juce::ScopedLock sl(stateLock);
    samplers[(size_t)lane].clear();
    lanes[(size_t)lane].sample = SampleSettings{};
}

void DrumMachineProcessor::randomizePatternLane(int lane) {
    if (lane < 0 || lane >= kNumLanes) return;
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Randomize Pattern Lane", lanes, global);
    randomizer.setSeed(global.random.seed ? global.random.seed : 1u);
    randomizer.randomizePattern(lanes[(size_t)lane], lane, global, false);
    uint32_t x = global.random.seed; x ^= x<<13; x^=x>>17; x^=x<<5; global.random.seed = x?x:1u;
    if (auto* prm = apvts.getParameter("seed")) prm->setValueNotifyingHost(apvts.getParameterRange("seed").convertTo0to1((float)global.random.seed));
}

void DrumMachineProcessor::randomizeSoundLane(int lane) {
    if (lane < 0 || lane >= kNumLanes) return;
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Randomize Sound Lane", lanes, global);
    randomizer.setSeed(global.random.seed ? global.random.seed : 1u);
    randomizer.randomizeSound(lanes[(size_t)lane], global.random);
    auto p = [lane](const juce::String& s){ return laneParamId(lane,s); };
    auto setP = [&](const juce::String& id, float v){ if (auto* prm = apvts.getParameter(id)) prm->setValueNotifyingHost(apvts.getParameterRange(id).convertTo0to1(v)); };
    setP(p("pitch"), lanes[(size_t)lane].macros.pitch);
    setP(p("decay"), lanes[(size_t)lane].macros.decay);
    setP(p("tone"),  lanes[(size_t)lane].macros.tone);
    setP(p("drive"), lanes[(size_t)lane].macros.drive);
    setP(p("snap"),  lanes[(size_t)lane].macros.snap);
    uint32_t x = global.random.seed; x ^= x<<13; x^=x>>17; x^=x<<5; global.random.seed = x?x:1u;
    if (auto* prm = apvts.getParameter("seed")) prm->setValueNotifyingHost(apvts.getParameterRange("seed").convertTo0to1((float)global.random.seed));
}

void DrumMachineProcessor::randomizeAllLanes() {
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Randomize All", lanes, global);
    randomizer.randomizeAll(lanes, global, false, -1);
    for (int lane=0; lane<kNumLanes; ++lane) {
        auto p = [lane](const juce::String& s){ return laneParamId(lane,s); };
        auto setP = [&](const juce::String& id, float v){ if (auto* prm = apvts.getParameter(id)) prm->setValueNotifyingHost(apvts.getParameterRange(id).convertTo0to1(v)); };
        setP(p("pitch"), lanes[(size_t)lane].macros.pitch);
        setP(p("decay"), lanes[(size_t)lane].macros.decay);
        setP(p("tone"),  lanes[(size_t)lane].macros.tone);
        setP(p("drive"), lanes[(size_t)lane].macros.drive);
        setP(p("snap"),  lanes[(size_t)lane].macros.snap);
        setP(p("mute"), lanes[(size_t)lane].mute ? 1.0f : 0.0f);
    }
    if (auto* prm = apvts.getParameter("seed")) prm->setValueNotifyingHost(apvts.getParameterRange("seed").convertTo0to1((float)global.random.seed));
}

void DrumMachineProcessor::randomizePatternAll() {
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Randomize Pattern All", lanes, global);
    randomizer.setSeed(global.random.seed ? global.random.seed : 1u);
    for (int i=0;i<kNumLanes;++i) randomizer.randomizePattern(lanes[(size_t)i], i, global, true);
    uint32_t x = global.random.seed; x ^= x<<13; x^=x>>17; x^=x<<5; global.random.seed = x?x:1u;
    if (auto* prm = apvts.getParameter("seed")) prm->setValueNotifyingHost(apvts.getParameterRange("seed").convertTo0to1((float)global.random.seed));
}

void DrumMachineProcessor::undoLast() {
    const juce::ScopedLock sl(stateLock);
    juce::String name;
    if (randomizer.undo(lanes, global, name)) {
        for (int lane=0; lane<kNumLanes; ++lane) {
            auto p = [lane](const juce::String& s){ return laneParamId(lane,s); };
            auto setP = [&](const juce::String& id, float v){ if (auto* prm = apvts.getParameter(id)) prm->setValueNotifyingHost(apvts.getParameterRange(id).convertTo0to1(v)); };
            setP(p("pitch"), lanes[(size_t)lane].macros.pitch);
            setP(p("decay"), lanes[(size_t)lane].macros.decay);
            setP(p("tone"),  lanes[(size_t)lane].macros.tone);
            setP(p("drive"), lanes[(size_t)lane].macros.drive);
            setP(p("snap"),  lanes[(size_t)lane].macros.snap);
            setP(p("mute"), lanes[(size_t)lane].mute ? 1.0f : 0.0f);
            setP(p("volume"), lanes[(size_t)lane].volume);
            setP(p("length"), (float)lanes[(size_t)lane].pattern.length);
            setP(p("engine"), (float)(int)lanes[(size_t)lane].engine);
        }
        if (auto* prm = apvts.getParameter("seed")) prm->setValueNotifyingHost(apvts.getParameterRange("seed").convertTo0to1((float)global.random.seed));
    }
}

void DrumMachineProcessor::copyPattern(int lane, bool fromAtoB) {
    if (lane < 0 || lane >= kNumLanes) return;
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Copy Pattern", lanes, global);
    auto& lp = lanes[(size_t)lane].pattern;
    if (fromAtoB) lp.b = lp.a; else lp.a = lp.b;
    lp.b.length = lp.a.length = lp.length;
}

void DrumMachineProcessor::clearLanePattern(int lane) {
    if (lane < 0 || lane >= kNumLanes) return;
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Clear Lane", lanes, global);
    auto& pat = lanes[(size_t)lane].pattern.active(global.isB);
    for (auto& s : pat.steps) s = Step{};
}

void DrumMachineProcessor::clearAllPatterns() {
    const juce::ScopedLock sl(stateLock);
    randomizer.pushUndo("Clear All", lanes, global);
    for (int lane=0; lane<kNumLanes; ++lane) {
        auto& pat = lanes[(size_t)lane].pattern.active(global.isB);
        for (auto& s : pat.steps) s = Step{};
    }
}

void DrumMachineProcessor::requestABSwitch(bool toB) {
    const juce::ScopedLock sl(stateLock);
    global.isB = toB;
    if (global.barQuantizeSwitch) {
        sequencer.requestSwitch(toB);
    } else {
        sequencer.setAllOnB(toB);
    }
}

void DrumMachineProcessor::applyABSwitchImmediate(bool toB) {
    const juce::ScopedLock sl(stateLock);
    global.isB = toB;
    sequencer.setAllOnB(toB);
}

void DrumMachineProcessor::setRoll(int lane, bool held) { sequencer.setRollHeld(lane, held); }

void DrumMachineProcessor::pushSamplePoolFromFile(const juce::File& file) {
    auto dir = file.getParentDirectory();
    juce::Array<juce::File> results;
    dir.findChildFiles(results, juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.mp3");
    std::vector<juce::File> pool;
    for (auto& f : results) pool.push_back(f);
    const juce::ScopedLock sl(stateLock);
    randomizer.setSamplePool(pool);
}

void DrumMachineProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml = state.createXml();
    juce::XmlElement custom("CUSTOM");
    custom.setAttribute("isB", global.isB);
    custom.setAttribute("seed", (int)global.random.seed);

    for (int lane=0; lane<kNumLanes; ++lane) {
        auto* ln = custom.createNewChildElement("LANE");
        ln->setAttribute("i", lane);
        const auto& l = lanes[(size_t)lane];
        ln->setAttribute("engine", (int)l.engine);
        ln->setAttribute("length", l.pattern.length);
        ln->setAttribute("choke", l.chokeGroup);
        ln->setAttribute("synthLevel", l.synthLevel);
        ln->setAttribute("sampleLevel", l.sampleLevel);
        ln->setAttribute("samplePath", l.sample.file.getFullPathName());
        ln->setAttribute("sampleStart", l.sample.startNorm);
        ln->setAttribute("sampleEnd", l.sample.endNorm);
        ln->setAttribute("sampleTune", l.sample.tuneSemis);
        ln->setAttribute("sampleGain", l.sample.gainDb);
        ln->setAttribute("sampleHP", l.sample.hpHz);
        ln->setAttribute("sampleLP", l.sample.lpHz);
        ln->setAttribute("sampleRev", l.sample.reverse);
        ln->setAttribute("lockPitch", l.locks.pitch);
        ln->setAttribute("lockDecay", l.locks.decay);
        ln->setAttribute("lockTone", l.locks.tone);
        ln->setAttribute("lockDrive", l.locks.drive);
        ln->setAttribute("lockSnap", l.locks.snap);

        auto savePattern = [&](const char* tag, const Pattern& p) {
            auto* pn = ln->createNewChildElement(tag);
            pn->setAttribute("len", p.length);
            juce::MemoryOutputStream mos;
            for (int i=0;i<kMaxSteps;++i) {
                const auto& s = p.steps[(size_t)i];
                mos.writeBool(s.on);
                mos.writeFloat(s.velocity);
                mos.writeFloat(s.probability);
                mos.writeInt(s.ratchet);
                mos.writeFloat(s.nudge);
                mos.writeInt((int)s.condition);
                mos.writeInt((int)s.ramp);
            }
            pn->setAttribute("data", mos.getMemoryBlock().toBase64Encoding());
        };
        savePattern("A", l.pattern.a);
        savePattern("B", l.pattern.b);
    }

    xml->addChildElement(new juce::XmlElement(custom));
    copyXmlToBinary(*xml, destData);
}

void DrumMachineProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml) return;
    if (xml->hasTagName(apvts.state.getType())) {
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
    }
    auto* custom = xml->getChildByName("CUSTOM");
    if (!custom) return;

    const juce::ScopedLock sl(stateLock);
    global.isB = custom->getBoolAttribute("isB", false);
    global.random.seed = (uint32_t) custom->getIntAttribute("seed", (int)global.random.seed);

    for (auto* ln : custom->getChildIterator()) {
        if (!ln->hasTagName("LANE")) continue;
        int i = ln->getIntAttribute("i", -1);
        if (i < 0 || i >= kNumLanes) continue;
        auto& l = lanes[(size_t)i];
        l.pattern.length = clampStepCount(ln->getIntAttribute("length", l.pattern.length));
        l.pattern.a.length = l.pattern.length;
        l.pattern.b.length = l.pattern.length;
        l.chokeGroup = ln->getIntAttribute("choke", l.chokeGroup);
        l.synthLevel = (float) ln->getDoubleAttribute("synthLevel", l.synthLevel);
        l.sampleLevel = (float) ln->getDoubleAttribute("sampleLevel", l.sampleLevel);
        l.sample.startNorm = ln->getDoubleAttribute("sampleStart", 0.0);
        l.sample.endNorm = ln->getDoubleAttribute("sampleEnd", 1.0);
        l.sample.tuneSemis = (float) ln->getDoubleAttribute("sampleTune", 0.0);
        l.sample.gainDb = (float) ln->getDoubleAttribute("sampleGain", 0.0);
        l.sample.hpHz = (float) ln->getDoubleAttribute("sampleHP", 20.0);
        l.sample.lpHz = (float) ln->getDoubleAttribute("sampleLP", 20000.0);
        l.sample.reverse = ln->getBoolAttribute("sampleRev", false);
        l.locks.pitch = ln->getBoolAttribute("lockPitch", false);
        l.locks.decay = ln->getBoolAttribute("lockDecay", false);
        l.locks.tone = ln->getBoolAttribute("lockTone", false);
        l.locks.drive = ln->getBoolAttribute("lockDrive", false);
        l.locks.snap = ln->getBoolAttribute("lockSnap", false);

        juce::String path = ln->getStringAttribute("samplePath");
        if (path.isNotEmpty()) {
            juce::File f(path);
            if (f.existsAsFile()) {
                samplers[(size_t)i].loadFile(f);
                l.sample.file = f;
                l.sample.name = f.getFileName();
            } else {
                l.sample.file = f;
                l.sample.name = f.getFileName();
            }
        }

        auto loadPattern = [&](const char* tag, Pattern& p) {
            auto* pn = ln->getChildByName(tag);
            if (!pn) return;
            p.length = clampStepCount(pn->getIntAttribute("len", l.pattern.length));
            juce::String b64 = pn->getStringAttribute("data");
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding(b64)) {
                juce::MemoryInputStream mis(mb, false);
                for (int s=0;s<kMaxSteps;++s) {
                    auto& st = p.steps[(size_t)s];
                    if (mis.getNumBytesRemaining() <= 0) break;
                    st.on = mis.readBool();
                    st.velocity = mis.readFloat();
                    st.probability = mis.readFloat();
                    st.ratchet = mis.readInt();
                    st.nudge = mis.readFloat();
                    st.condition = (TrigCondition) std::clamp(mis.readInt(), 0, (int)TrigCondition::NumConditions-1);
                    st.ramp = (RampDir) std::clamp(mis.readInt(), 0, 2);
                }
            }
        };
        loadPattern("A", l.pattern.a);
        loadPattern("B", l.pattern.b);
    }

    if (auto* prm = apvts.getParameter("seed")) prm->setValueNotifyingHost(apvts.getParameterRange("seed").convertTo0to1((float)global.random.seed));
    sequencer.setAllOnB(global.isB);
}

juce::AudioProcessorEditor* DrumMachineProcessor::createEditor() {
    return new DrumMachineEditor(*this);
}

} // namespace dm

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new dm::DrumMachineProcessor();
}








