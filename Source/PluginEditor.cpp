#include "PluginEditor.h"

namespace dm {

static juce::Colour engineModeColour(EngineMode m) {
    switch (m) { case EngineMode::Kick: return juce::Colour(0xffe05a47); case EngineMode::Snare: return juce::Colour(0xfff0a34a);
        case EngineMode::Clap: return juce::Colour(0xfff2d06b); case EngineMode::HatMetal: return juce::Colour(0xff6fd3e8);
        case EngineMode::TomPerc: return juce::Colour(0xff7ddc8a); case EngineMode::FMPerc: return juce::Colour(0xffb48af0); default: return juce::Colours::white; }
}

static juce::String laneDefaultName(int lane) {
    static const char* names[kNumLanes] = {"Kick","Snare","Clap","Closed Hat","Open Hat","Perc 1","Perc 2","Bass/Tom"};
    if (lane >=0 && lane < kNumLanes) return names[lane];
    return "Lane";
}

StepGridComponent::StepGridComponent(DrumMachineProcessor& p, int laneIndex_) : proc(p), laneIndex(laneIndex_) {
    setInterceptsMouseClicks(true, false);
}

int StepGridComponent::stepFromX(float x) const {
    auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() <= 0) return -1;
    int len = 16;
    {
        const juce::ScopedLock sl(proc.stateLock);
        len = clampStepCount(proc.lanes[(size_t)std::clamp(laneIndex,0,kNumLanes-1)].pattern.length);
    }
    float stepW = bounds.getWidth() / (float)len;
    int step = (int)std::floor((x - bounds.getX()) / stepW);
    if (step < 0 || step >= len) return -1;
    return step;
}

void StepGridComponent::mouseDown(const juce::MouseEvent& e) {
    int step = stepFromX((float)e.x);
    if (step < 0) return;
    const int lane = std::clamp(laneIndex, 0, kNumLanes-1);
    if (e.mods.isRightButtonDown()) {
        if (onStepRightClick) onStepRightClick(step);
        return;
    }
    {
        const juce::ScopedLock sl(proc.stateLock);
        auto& pat = proc.lanes[(size_t)lane].pattern.active(proc.global.isB);
        auto& s = pat.steps[(size_t)step];
        paintValue = !s.on;
        s.on = paintValue;
        if (s.on && s.velocity <= 0.001f) s.velocity = 0.85f;
        if (s.on && s.probability <= 0.001f) s.probability = 1.0f;
        if (s.ratchet <= 0) s.ratchet = 1;
    }
    lastPaintedStep = step;
    if (onStepRightClick) onStepRightClick(step);
    repaint();
}

void StepGridComponent::mouseDrag(const juce::MouseEvent& e) {
    if (e.mods.isRightButtonDown()) return;
    int step = stepFromX((float)e.x);
    if (step < 0 || step == lastPaintedStep) return;
    const int lane = std::clamp(laneIndex, 0, kNumLanes-1);
    {
        const juce::ScopedLock sl(proc.stateLock);
        auto& pat = proc.lanes[(size_t)lane].pattern.active(proc.global.isB);
        auto& s = pat.steps[(size_t)step];
        s.on = paintValue;
        if (s.on && s.velocity <= 0.001f) s.velocity = 0.85f;
        if (s.on && s.probability <= 0.001f) s.probability = 1.0f;
    }
    lastPaintedStep = step;
    repaint();
}

void StepGridComponent::paint(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    g.fillAll(juce::Colour(0xff1a1d22));
    const int lane = std::clamp(laneIndex, 0, kNumLanes-1);

    LaneState ls;
    GlobalState gs;
    int playStep = 0;
    {
        const juce::ScopedLock sl(proc.stateLock);
        ls = proc.lanes[(size_t)lane];
        gs = proc.global;
    }
    playStep = proc.playheadStep[lane].load();

    int len = clampStepCount(ls.pattern.length);
    float stepW = bounds.getWidth() / (float)len;
    auto& pat = ls.pattern.active(gs.isB);
    auto col = engineModeColour(ls.engine);

    for (int i=0;i<len;++i) {
        float x = bounds.getX() + i * stepW;
        juce::Rectangle<float> r(x + 1.0f, bounds.getY() + 2.0f, stepW - 2.0f, bounds.getHeight() - 4.0f);
        bool on = pat.steps[(size_t)i].on;
        bool isBeat = (i % 4) == 0;
        juce::Colour bg = isBeat ? juce::Colour(0xff2a2f38) : juce::Colour(0xff23272f);
        g.setColour(bg);
        g.fillRoundedRectangle(r, 3.0f);

        if (on) {
            float vel = std::clamp(pat.steps[(size_t)i].velocity, 0.05f, 1.0f);
            auto c = col.withAlpha(0.25f + 0.75f * vel);
            g.setColour(c);
            auto fill = r.withTrimmedTop(r.getHeight() * (1.0f - std::max(0.2f, vel)));
            g.fillRoundedRectangle(fill, 3.0f);
            g.setColour(col.withAlpha(0.9f));
            g.drawRoundedRectangle(r, 3.0f, 1.0f);

            // probability indicator
            float prob = std::clamp(pat.steps[(size_t)i].probability, 0.0f, 1.0f);
            if (prob < 0.999f) {
                g.setColour(juce::Colours::white.withAlpha(0.7f));
                g.fillRect(r.getX()+2.0f, r.getBottom()-4.0f, (r.getWidth()-4.0f)*prob, 2.0f);
            }
            // ratchet indicator
            int rat = pat.steps[(size_t)i].ratchet;
            if (rat > 1) {
                g.setColour(juce::Colours::black.withAlpha(0.6f));
                g.fillRoundedRectangle(r.removeFromTop(12.0f).reduced(2.0f), 2.0f);
                g.setColour(juce::Colours::white);
                g.setFont(9.0f);
                g.drawText("x"+juce::String(rat), r.getX(), bounds.getY()+2.0f, r.getWidth(), 12.0f, juce::Justification::centred);
            }
        } else {
            g.setColour(juce::Colours::white.withAlpha(isBeat ? 0.12f : 0.06f));
            g.drawRoundedRectangle(r, 3.0f, 1.0f);
        }

        // playhead
        if (i == playStep && proc.hostPlaying.load()) {
            g.setColour(juce::Colours::white.withAlpha(0.25f));
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(juce::Colours::white.withAlpha(0.9f));
            g.drawRoundedRectangle(r, 3.0f, 2.0f);
        }
    }

    // length end marker
    if (len < kMaxSteps) {
        float x = bounds.getX() + len * stepW;
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        g.fillRect(x, bounds.getY(), 1.0f, bounds.getHeight());
    }
}

// ---------------- Editor ----------------

DrumMachineEditor::DrumMachineEditor(DrumMachineProcessor& p)
    : AudioProcessorEditor(&p), proc(p), stepGrid(p, 0)
{
    setSize(1280, 820);
    setResizable(true, true);
    setResizeLimits(1100, 700, 1800, 1200);

    auto labelSetup = [](juce::Label& l, const juce::String& t, float size=12.0f) {
        l.setText(t, juce::dontSendNotification);
        l.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.85f));
        l.setFont(juce::Font(size));
        l.setJustificationType(juce::Justification::centredLeft);
    };

    titleLabel.setText("DRUM MACHINE  //  8-LANE HYBRID GROOVEBOX", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(18.0f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, juce::Colour(0xfff2d06b));
    addAndMakeVisible(titleLabel);

    labelSetup(bpmLabel, "BPM: --", 14.0f);
    bpmLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(bpmLabel);

    setupSlider(swingSlider, swingLabel, "Swing");
    swingSlider.setRange(0.0, 1.0, 0.001); bindSlider(swingSlider, "swing");
    setupToggle(swingOnBtn); bindButton(swingOnBtn, "swingOn");
    setupToggle(swing8thBtn); bindButton(swing8thBtn, "swing8th");
    setupSlider(humanizeSlider, humanizeLabel, "Humanize");
    humanizeSlider.setRange(0.0,1.0,0.001); bindSlider(humanizeSlider, "humanize");

    setupButton(humanizeExpandBtn);
    humanizeExpandBtn.onClick = [this]{ showHumanizeDetails = !showHumanizeDetails; resized(); };
    addAndMakeVisible(humanizeExpandBtn);

    setupSlider(humTimingSlider, humTimingLabel, "Hum Timing");
    humTimingSlider.setRange(0,1,0.001); bindSlider(humTimingSlider, "humTiming");
    setupSlider(humVelSlider, humVelLabel, "Hum Vel");
    humVelSlider.setRange(0,1,0.001); bindSlider(humVelSlider, "humVelocity");
    setupSlider(humDecaySlider, humDecayLabel, "Hum Decay");
    humDecaySlider.setRange(0,1,0.001); bindSlider(humDecaySlider, "humDecay");
    humTimingSlider.setVisible(false); humTimingLabel.setVisible(false);
    humVelSlider.setVisible(false); humVelLabel.setVisible(false);
    humDecaySlider.setVisible(false); humDecayLabel.setVisible(false);

    setupButton(abAButton); setupButton(abBButton);
    abAButton.onClick = [this]{ proc.requestABSwitch(false); updateABButtons(); };
    abBButton.onClick = [this]{ proc.requestABSwitch(true); updateABButtons(); };
    setupToggle(barQuantBtn); bindButton(barQuantBtn, "barQuantize");
    setupToggle(autoAltBtn); bindButton(autoAltBtn, "autoAlternate");
    setupSlider(autoAltBarsSlider, autoAltBarsLabel, "Alt Bars");
    autoAltBarsSlider.setRange(1,16,1); bindSlider(autoAltBarsSlider, "autoAltBars");

    setupButton(copyABBtn); copyABBtn.onClick = [this]{ proc.copyPattern(selectedLane, true); };
    setupButton(copyBABtn); copyBABtn.onClick = [this]{ proc.copyPattern(selectedLane, false); };

    labelSetup(gridLabel, "Grid"); addAndMakeVisible(gridLabel);
    gridBox.addItemList({"1/16","1/32","1/8T","1/16T"}, 1);
    addAndMakeVisible(gridBox); bindCombo(gridBox, "grid");

    setupSlider(masterVolSlider, masterVolLabel, "Master");
    masterVolSlider.setRange(0,1,0.001); bindSlider(masterVolSlider, "masterVolume");
    setupToggle(limiterBtn); bindButton(limiterBtn, "limiterOn");

    // randomize controls
    labelSetup(randomModeLabel, "Mode"); addAndMakeVisible(randomModeLabel);
    randomModeBox.addItemList({"Free","Euclidean","Syncopated","Sparse","Busy"}, 1);
    addAndMakeVisible(randomModeBox); bindCombo(randomModeBox, "randomMode");
    setupSlider(densitySlider, densityLabel, "Density"); densitySlider.setRange(0,1,0.001); bindSlider(densitySlider, "density");
    setupSlider(biasSlider, biasLabel, "Syncopation"); biasSlider.setRange(0,1,0.001); bindSlider(biasSlider, "grooveBias");
    setupSlider(randAmountSlider, randAmountLabel, "Rnd Amt"); randAmountSlider.setRange(0,1,0.001); bindSlider(randAmountSlider, "randomAmount");
    setupSlider(seedSlider, seedLabel, "Seed"); seedSlider.setRange(1,999999,1); seedSlider.setNumDecimalPlacesToDisplay(0); bindSlider(seedSlider, "seed");

    setupButton(randPatternBtn); randPatternBtn.onClick = [this]{ proc.randomizePatternAll(); };
    setupButton(randSoundBtn); randSoundBtn.onClick = [this]{ proc.randomizeAllLanes(); }; // sound+pattern via Randomize All for now? better split
    // Fix: separate actions
    randSoundBtn.setButtonText("Rand Sound");
    randSoundBtn.onClick = [this]{
        // randomize sound for all lanes
        const juce::ScopedLock sl(proc.stateLock);
        proc.randomizer.pushUndo("Randomize Sound All", proc.lanes, proc.global);
        proc.randomizer.setSeed(proc.global.random.seed ? proc.global.random.seed : 1u);
        for (int i=0;i<kNumLanes;++i) proc.randomizer.randomizeSound(proc.lanes[(size_t)i], proc.global.random);
        uint32_t x = proc.global.random.seed; x ^= x<<13; x^=x>>17; x^=x<<5; proc.global.random.seed = x?x:1u;
        if (auto* prm = proc.apvts.getParameter("seed")) prm->setValueNotifyingHost(proc.apvts.getParameterRange("seed").convertTo0to1((float)proc.global.random.seed));
        // sync macros
        for (int lane=0; lane<kNumLanes; ++lane) {
            auto pth = [lane](const juce::String& s){ return laneParamId(lane,s); };
            auto setP = [&](const juce::String& id, float v){ if (auto* prm = proc.apvts.getParameter(id)) prm->setValueNotifyingHost(proc.apvts.getParameterRange(id).convertTo0to1(v)); };
            setP(pth("pitch"), proc.lanes[(size_t)lane].macros.pitch);
            setP(pth("decay"), proc.lanes[(size_t)lane].macros.decay);
            setP(pth("tone"),  proc.lanes[(size_t)lane].macros.tone);
            setP(pth("drive"), proc.lanes[(size_t)lane].macros.drive);
            setP(pth("snap"),  proc.lanes[(size_t)lane].macros.snap);
        }
        refreshLaneBindings();
    };
    setupButton(randAllBtn); randAllBtn.onClick = [this]{ proc.randomizeAllLanes(); refreshLaneBindings(); };
    setupButton(undoBtn); undoBtn.onClick = [this]{ proc.undoLast(); refreshLaneBindings(); repaint(); };

    setupToggle(tTrig); tTrig.setButtonText("Trig"); tTrig.setToggleState(true, juce::dontSendNotification);
    setupToggle(tVel);  tVel.setButtonText("Vel"); tVel.setToggleState(true, juce::dontSendNotification);
    setupToggle(tProb); tProb.setButtonText("Prob");
    setupToggle(tRat);  tRat.setButtonText("Ratchet");
    setupToggle(tNudge);tNudge.setButtonText("Nudge");
    setupToggle(tMute); tMute.setButtonText("Mutes");
    // wire toggles to global.random
    auto wireRandToggle = [this](juce::ToggleButton& b, bool GlobalState::*dummy, bool RandomSettings::*field) {
        // can't use member pointer to nested easily; use lambdas manually
        (void)dummy; (void)field;
        b.onClick = [this]{
            const juce::ScopedLock sl(proc.stateLock);
            proc.global.random.tTriggers = tTrig.getToggleState();
            proc.global.random.tVelocity = tVel.getToggleState();
            proc.global.random.tProbability = tProb.getToggleState();
            proc.global.random.tRatchets = tRat.getToggleState();
            proc.global.random.tTiming = tNudge.getToggleState();
            proc.global.random.tMutes = tMute.getToggleState();
        };
    };
    wireRandToggle(tTrig, nullptr, nullptr); wireRandToggle(tVel,nullptr,nullptr); wireRandToggle(tProb,nullptr,nullptr);
    wireRandToggle(tRat,nullptr,nullptr); wireRandToggle(tNudge,nullptr,nullptr); wireRandToggle(tMute,nullptr,nullptr);

    // lane strip
    labelSetup(laneLabel, "Lane"); addAndMakeVisible(laneLabel);
    for (int i=0;i<kNumLanes;++i) laneSelectBox.addItem(laneDefaultName(i) + " ("+juce::String(i+1)+")", i+1);
    laneSelectBox.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(laneSelectBox);
    laneSelectBox.onChange = [this]{ selectedLane = laneSelectBox.getSelectedId()-1; if(selectedLane<0) selectedLane=0; stepGrid.setLane(selectedLane); refreshLaneBindings(); updateStepEditor(); repaint(); };
    setupButton(prevLaneBtn); prevLaneBtn.onClick=[this]{ selectedLane = (selectedLane + kNumLanes -1)%kNumLanes; laneSelectBox.setSelectedId(selectedLane+1); };
    setupButton(nextLaneBtn); nextLaneBtn.onClick=[this]{ selectedLane = (selectedLane + 1)%kNumLanes; laneSelectBox.setSelectedId(selectedLane+1); };

    labelSetup(engineLabel, "Engine"); addAndMakeVisible(engineLabel);
    engineBox.addItemList({"Kick","Snare","Clap","Hat/Metal","Tom/Perc","FM Perc"}, 1);
    addAndMakeVisible(engineBox);

    setupSlider(lengthSlider, lengthLabel, "Length"); lengthSlider.setRange(1,64,1); lengthSlider.setNumDecimalPlacesToDisplay(0);
    setupButton(muteBtn); setupButton(soloBtn);
    muteBtn.setClickingTogglesState(true); soloBtn.setClickingTogglesState(true);
    setupSlider(volSlider, volLabel, "Vol"); volSlider.setRange(0,1,0.001);
    setupSlider(panSlider, panLabel, "Pan"); panSlider.setRange(-1,1,0.001);

    setupSlider(pitchS, pitchL, "Pitch"); pitchS.setRange(0,1,0.001);
    setupSlider(decayS, decayL, "Decay"); decayS.setRange(0,1,0.001);
    setupSlider(toneS,  toneL,  "Tone");  toneS.setRange(0,1,0.001);
    setupSlider(driveS, driveL, "Drive"); driveS.setRange(0,1,0.001);
    setupSlider(snapS,  snapL,  "Snap");  snapS.setRange(0,1,0.001);

    setupToggle(lockPitch); setupToggle(lockDecay); setupToggle(lockTone); setupToggle(lockDrive); setupToggle(lockSnap);
    auto wireLock = [this](juce::ToggleButton& b, auto member){
        b.onClick = [this, &b, member]{
            const juce::ScopedLock sl(proc.stateLock);
            (proc.lanes[(size_t)selectedLane].locks.*member) = b.getToggleState();
        };
    };
    wireLock(lockPitch, &MacroLocks::pitch); wireLock(lockDecay,&MacroLocks::decay); wireLock(lockTone,&MacroLocks::tone);
    wireLock(lockDrive,&MacroLocks::drive); wireLock(lockSnap,&MacroLocks::snap);

    setupButton(randLaneSoundBtn); randLaneSoundBtn.onClick = [this]{ proc.randomizeSoundLane(selectedLane); refreshLaneBindings(); };
    setupButton(randLanePatternBtn); randLanePatternBtn.onClick = [this]{ proc.randomizePatternLane(selectedLane); repaint(); };

    // sample controls
    labelSetup(sampleNameLabel, "Sample: (none)"); addAndMakeVisible(sampleNameLabel);
    setupButton(loadSampleBtn); loadSampleBtn.onClick = [this]{ loadSampleForLane(); };
    setupButton(clearSampleBtn); clearSampleBtn.onClick = [this]{ proc.clearSample(selectedLane); refreshLaneBindings(); };
    setupButton(revSampleBtn); revSampleBtn.setClickingTogglesState(true);
    revSampleBtn.onClick = [this]{ const juce::ScopedLock sl(proc.stateLock); proc.lanes[(size_t)selectedLane].sample.reverse = revSampleBtn.getToggleState(); };

    setupSlider(sampleStartS, sampleStartL, "Start"); sampleStartS.setRange(0,1,0.001);
    setupSlider(sampleEndS, sampleEndL, "End"); sampleEndS.setRange(0,1,0.001);
    setupSlider(tuneS, tuneL, "Tune"); tuneS.setRange(-24,24,0.1);
    setupSlider(gainS, gainL, "Gain dB"); gainS.setRange(-24,24,0.1);
    setupSlider(hpS, hpL, "HP"); hpS.setRange(20,5000,1);
    setupSlider(lpS, lpL, "LP"); lpS.setRange(500,20000,1);
    setupSlider(synthLevelS, synthLevelL, "Synth Lvl"); synthLevelS.setRange(0,1,0.001);
    setupSlider(sampleLevelS, sampleLevelL, "Sample Lvl"); sampleLevelS.setRange(0,1,0.001);

    labelSetup(chokeLabel, "Choke"); addAndMakeVisible(chokeLabel);
    chokeBox.addItem("None", 1); chokeBox.addItem("Group 1",2); chokeBox.addItem("Group 2",3); chokeBox.addItem("Group 3",4); chokeBox.addItem("Group 4",5);
    addAndMakeVisible(chokeBox);

    addAndMakeVisible(stepGrid);
    stepGrid.onStepRightClick = [this](int step){ setSelectedStep(step); };

    // step editor
    labelSetup(stepEditLabel, "Step: (click a step)", 13.0f); addAndMakeVisible(stepEditLabel);
    setupSlider(stepVelS, stepVelL, "Vel"); stepVelS.setRange(0,1,0.01);
    setupSlider(stepProbS, stepProbL, "Prob %"); stepProbS.setRange(0,100,1);
    setupSlider(stepNudgeS, stepNudgeL, "Nudge"); stepNudgeS.setRange(-0.5,0.5,0.01);

    labelSetup(stepRatchetL, "Ratchet"); addAndMakeVisible(stepRatchetL);
    stepRatchetBox.addItem("Off",1); stepRatchetBox.addItem("2",2); stepRatchetBox.addItem("3",3); stepRatchetBox.addItem("4",4); stepRatchetBox.addItem("6",5); stepRatchetBox.addItem("8",6);
    addAndMakeVisible(stepRatchetBox);
    labelSetup(stepCondL, "Condition"); addAndMakeVisible(stepCondL);
    for (int i=0;i<(int)TrigCondition::NumConditions;++i) stepCondBox.addItem(trigConditionName((TrigCondition)i), i+1);
    addAndMakeVisible(stepCondBox);
    labelSetup(stepRampL, "Ramp"); addAndMakeVisible(stepRampL);
    stepRampBox.addItemList({"None","Up","Down"}, 1); addAndMakeVisible(stepRampBox);

    stepVelS.onValueChange = [this]{ applyStepEdits(); };
    stepProbS.onValueChange = [this]{ applyStepEdits(); };
    stepNudgeS.onValueChange = [this]{ applyStepEdits(); };
    stepRatchetBox.onChange = [this]{ applyStepEdits(); };
    stepCondBox.onChange = [this]{ applyStepEdits(); };
    stepRampBox.onChange = [this]{ applyStepEdits(); };

    setupButton(rollBtn);
    rollBtn.setClickingTogglesState(false);
    rollBtn.addMouseListener(this, false);

    setupButton(clearLaneBtn); clearLaneBtn.onClick=[this]{ proc.clearLanePattern(selectedLane); repaint(); };
    setupButton(clearAllBtn); clearAllBtn.onClick=[this]{ proc.clearAllPatterns(); repaint(); };

    refreshLaneBindings();
    updateABButtons();
    startTimerHz(15);
}


void DrumMachineEditor::setupSlider(juce::Slider& s, juce::Label& l, const juce::String& name, const juce::String& suffix) {
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 16);
    s.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff2d06b));
    s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xfff2d06b));
    s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff3a3f4a));
    s.setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
    s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff1a1d22));
    if (!suffix.isEmpty()) s.setTextValueSuffix(" " + suffix);
    addAndMakeVisible(s);
    l.setText(name, juce::dontSendNotification);
    l.setJustificationType(juce::Justification::centred);
    l.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.85f));
    l.setFont(juce::Font(11.0f));
    addAndMakeVisible(l);
}
void DrumMachineEditor::setupToggle(juce::ToggleButton& b) {
    b.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xfff2d06b));
    b.setColour(juce::ToggleButton::textColourId, juce::Colours::white.withAlpha(0.9f));
    addAndMakeVisible(b);
}
void DrumMachineEditor::setupButton(juce::TextButton& b) {
    b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2f3540));
    b.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    addAndMakeVisible(b);
}

void DrumMachineEditor::bindSlider(juce::Slider& s, const juce::String& param) {
    if (auto* p = proc.apvts.getParameter(param))
        sliderAtts.push_back(std::make_unique<SliderAtt>(proc.apvts, param, s));
}
void DrumMachineEditor::bindButton(juce::ToggleButton& b, const juce::String& param) {
    if (auto* p = proc.apvts.getParameter(param))
        buttonAtts.push_back(std::make_unique<ButtonAtt>(proc.apvts, param, b));
}
void DrumMachineEditor::bindCombo(juce::ComboBox& c, const juce::String& param) {
    if (auto* p = proc.apvts.getParameter(param))
        comboAtts.push_back(std::make_unique<ComboAtt>(proc.apvts, param, c));
}

void DrumMachineEditor::refreshLaneBindings() {
    // Rebuild per-lane attachments to point at selected lane
    // Remove old per-lane attachments (we keep global ones at front; easier to rebuild all lane-specific)
    // Simpler: just rebuild everything lane-specific by clearing and re-adding globals + lane ones.
    sliderAtts.clear(); buttonAtts.clear(); comboAtts.clear();

    bindSlider(swingSlider, "swing");
    bindButton(swingOnBtn, "swingOn");
    bindButton(swing8thBtn, "swing8th");
    bindSlider(humanizeSlider, "humanize");
    bindSlider(humTimingSlider, "humTiming");
    bindSlider(humVelSlider, "humVelocity");
    bindSlider(humDecaySlider, "humDecay");
    bindButton(barQuantBtn, "barQuantize");
    bindButton(autoAltBtn, "autoAlternate");
    bindSlider(autoAltBarsSlider, "autoAltBars");
    bindCombo(gridBox, "grid");
    bindSlider(masterVolSlider, "masterVolume");
    bindButton(limiterBtn, "limiterOn");
    bindCombo(randomModeBox, "randomMode");
    bindSlider(densitySlider, "density");
    bindSlider(biasSlider, "grooveBias");
    bindSlider(randAmountSlider, "randomAmount");
    bindSlider(seedSlider, "seed");

    auto p = [this](const juce::String& s){ return laneParamId(selectedLane, s); };
    bindCombo(engineBox, p("engine"));
    bindSlider(lengthSlider, p("length"));
    // mute/solo handled manually to keep button state in sync nicely
    // but also bind for automation
    // We'll bind manually via onClick to avoid double toggle issues.
    bindSlider(volSlider, p("volume"));
    bindSlider(panSlider, p("pan"));
    bindSlider(pitchS, p("pitch"));
    bindSlider(decayS, p("decay"));
    bindSlider(toneS, p("tone"));
    bindSlider(driveS, p("drive"));
    bindSlider(snapS, p("snap"));
    bindSlider(synthLevelS, p("synthLevel"));
    bindSlider(sampleLevelS, p("sampleLevel"));
    bindCombo(chokeBox, p("choke"));

    // sync manual buttons
    {
        const juce::ScopedLock sl(proc.stateLock);
        auto& l = proc.lanes[(size_t)selectedLane];
        muteBtn.setToggleState(l.mute, juce::dontSendNotification);
        soloBtn.setToggleState(l.solo, juce::dontSendNotification);
        revSampleBtn.setToggleState(l.sample.reverse, juce::dontSendNotification);
        lockPitch.setToggleState(l.locks.pitch, juce::dontSendNotification);
        lockDecay.setToggleState(l.locks.decay, juce::dontSendNotification);
        lockTone.setToggleState(l.locks.tone, juce::dontSendNotification);
        lockDrive.setToggleState(l.locks.drive, juce::dontSendNotification);
        lockSnap.setToggleState(l.locks.snap, juce::dontSendNotification);
        sampleStartS.setValue(l.sample.startNorm, juce::dontSendNotification);
        sampleEndS.setValue(l.sample.endNorm, juce::dontSendNotification);
        tuneS.setValue(l.sample.tuneSemis, juce::dontSendNotification);
        gainS.setValue(l.sample.gainDb, juce::dontSendNotification);
        hpS.setValue(l.sample.hpHz, juce::dontSendNotification);
        lpS.setValue(l.sample.lpHz, juce::dontSendNotification);
        sampleNameLabel.setText("Sample: " + (l.sample.name.isEmpty() ? juce::String("(none)") : l.sample.name), juce::dontSendNotification);
        tTrig.setToggleState(proc.global.random.tTriggers, juce::dontSendNotification);
        tVel.setToggleState(proc.global.random.tVelocity, juce::dontSendNotification);
        tProb.setToggleState(proc.global.random.tProbability, juce::dontSendNotification);
        tRat.setToggleState(proc.global.random.tRatchets, juce::dontSendNotification);
        tNudge.setToggleState(proc.global.random.tTiming, juce::dontSendNotification);
        tMute.setToggleState(proc.global.random.tMutes, juce::dontSendNotification);
    }

    muteBtn.onClick = [this]{
        const juce::ScopedLock sl(proc.stateLock);
        proc.lanes[(size_t)selectedLane].mute = muteBtn.getToggleState();
        if (auto* prm = proc.apvts.getParameter(laneParamId(selectedLane,"mute")))
            prm->setValueNotifyingHost(prm->convertTo0to1(muteBtn.getToggleState() ? 1.0f : 0.0f));
    };
    soloBtn.onClick = [this]{
        const juce::ScopedLock sl(proc.stateLock);
        proc.lanes[(size_t)selectedLane].solo = soloBtn.getToggleState();
        if (auto* prm = proc.apvts.getParameter(laneParamId(selectedLane,"solo")))
            prm->setValueNotifyingHost(prm->convertTo0to1(soloBtn.getToggleState() ? 1.0f : 0.0f));
    };

    // sample slider callbacks (stored in lane state directly)
    auto wireSample = [this](juce::Slider& s, auto setter){
        s.onValueChange = [this, &s, setter]{
            const juce::ScopedLock sl(proc.stateLock);
            setter(proc.lanes[(size_t)selectedLane].sample, (float)s.getValue());
        };
    };
    wireSample(sampleStartS, [](SampleSettings& ss, float v){ ss.startNorm = v; });
    wireSample(sampleEndS,   [](SampleSettings& ss, float v){ ss.endNorm = v; });
    wireSample(tuneS,        [](SampleSettings& ss, float v){ ss.tuneSemis = v; });
    wireSample(gainS,        [](SampleSettings& ss, float v){ ss.gainDb = v; });
    wireSample(hpS,          [](SampleSettings& ss, float v){ ss.hpHz = v; });
    wireSample(lpS,          [](SampleSettings& ss, float v){ ss.lpHz = v; });

    updateLaneLabels();
    stepGrid.setLane(selectedLane);
    repaint();
}

void DrumMachineEditor::updateLaneLabels() {
    laneLabel.setText("Lane " + juce::String(selectedLane+1) + " - " + laneDefaultName(selectedLane), juce::dontSendNotification);
}

void DrumMachineEditor::updateABButtons() {
    bool isB = false;
    { const juce::ScopedLock sl(proc.stateLock); isB = proc.global.isB; }
    abAButton.setColour(juce::TextButton::buttonColourId, !isB ? juce::Colour(0xff4a90d9) : juce::Colour(0xff2f3540));
    abBButton.setColour(juce::TextButton::buttonColourId,  isB ? juce::Colour(0xffd97a4a) : juce::Colour(0xff2f3540));
}

void DrumMachineEditor::setSelectedStep(int step) {
    selectedStep = step;
    updateStepEditor();
    repaint();
}

void DrumMachineEditor::updateStepEditor() {
    if (selectedStep < 0) { stepEditLabel.setText("Step: (click a step)", juce::dontSendNotification); return; }
    const juce::ScopedLock sl(proc.stateLock);
    auto& ls = proc.lanes[(size_t)selectedLane];
    auto& pat = ls.pattern.active(proc.global.isB);
    if (selectedStep >= ls.pattern.length) { selectedStep = -1; stepEditLabel.setText("Step: (click a step)", juce::dontSendNotification); return; }
    auto& s = pat.steps[(size_t)selectedStep];
    stepEditLabel.setText("Step " + juce::String(selectedStep+1) + " (" + laneDefaultName(selectedLane) + " " + (proc.global.isB?"B":"A") + ")", juce::dontSendNotification);
    stepVelS.setValue(s.velocity, juce::dontSendNotification);
    stepProbS.setValue(s.probability * 100.0f, juce::dontSendNotification);
    stepNudgeS.setValue(s.nudge, juce::dontSendNotification);
    int ratId = 1; // off
    if (s.ratchet == 2) ratId=2; else if (s.ratchet==3) ratId=3; else if (s.ratchet==4) ratId=4; else if (s.ratchet==6) ratId=5; else if (s.ratchet==8) ratId=6;
    stepRatchetBox.setSelectedId(ratId, juce::dontSendNotification);
    stepCondBox.setSelectedId((int)s.condition + 1, juce::dontSendNotification);
    stepRampBox.setSelectedId((int)s.ramp + 1, juce::dontSendNotification);
}

void DrumMachineEditor::applyStepEdits() {
    if (selectedStep < 0) return;
    const juce::ScopedLock sl(proc.stateLock);
    auto& ls = proc.lanes[(size_t)selectedLane];
    auto& pat = ls.pattern.active(proc.global.isB);
    if (selectedStep >= ls.pattern.length) return;
    auto& s = pat.steps[(size_t)selectedStep];
    s.velocity = (float)stepVelS.getValue();
    s.probability = (float)stepProbS.getValue() / 100.0f;
    s.nudge = (float)stepNudgeS.getValue();
    int ratId = stepRatchetBox.getSelectedId();
    int rat = 1;
    if (ratId==2) rat=2; else if (ratId==3) rat=3; else if (ratId==4) rat=4; else if (ratId==5) rat=6; else if (ratId==6) rat=8;
    s.ratchet = rat;
    s.condition = (TrigCondition) std::clamp(stepCondBox.getSelectedId()-1, 0, (int)TrigCondition::NumConditions-1);
    s.ramp = (RampDir) std::clamp(stepRampBox.getSelectedId()-1, 0, 2);
    stepGrid.repaint();
}

void DrumMachineEditor::loadSampleForLane() {
    fileChooser = std::make_unique<juce::FileChooser>("Load a drum sample", juce::File(), "*.wav;*.aif;*.aiff;*.mp3");
    auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc) {
        auto f = fc.getResult();
        if (f.existsAsFile()) {
            proc.loadSample(selectedLane, f);
            proc.pushSamplePoolFromFile(f);
            refreshLaneBindings();
        }
    });
}

void DrumMachineEditor::mouseDown(const juce::MouseEvent& e) {
    if (e.eventComponent == &rollBtn)
        proc.setRoll(selectedLane, true);
    juce::AudioProcessorEditor::mouseDown(e);
}
void DrumMachineEditor::mouseUp(const juce::MouseEvent& e) {
    if (e.eventComponent == &rollBtn || e.originalComponent == &rollBtn)
        proc.setRoll(selectedLane, false);
    else
        proc.setRoll(selectedLane, false); // safety release
    juce::AudioProcessorEditor::mouseUp(e);
}

bool DrumMachineEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (auto& p : files) {
        auto ext = juce::File(p).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".mp3") return true;
    }
    return false;
}

void DrumMachineEditor::filesDropped(const juce::StringArray& files, int, int) {
    for (auto& p : files) {
        juce::File f(p);
        auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".mp3") {
            proc.loadSample(selectedLane, f);
            proc.pushSamplePoolFromFile(f);
            refreshLaneBindings();
            break;
        }
    }
}

void DrumMachineEditor::timerCallback() {
    double bpm = proc.lastHostBpm.load();
    bool playing = proc.hostPlaying.load();
    bpmLabel.setText("BPM: " + juce::String(bpm, 1) + (playing ? "  [PLAYING]" : "  [STOPPED]"), juce::dontSendNotification);
    updateABButtons();
    // keep selected-lane sample name fresh
    {
        const juce::ScopedLock sl(proc.stateLock);
        auto& l = proc.lanes[(size_t)selectedLane];
        sampleNameLabel.setText("Sample: " + (l.sample.name.isEmpty() ? juce::String("(none)") : l.sample.name), juce::dontSendNotification);
    }
    stepGrid.repaint();
}

void DrumMachineEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff14171c));
    // panels
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff1d2128));
    g.fillRoundedRectangle(bounds.reduced(6.0f), 6.0f);

    // section blocks
    auto top = bounds.removeFromTop(140.0f).reduced(10.0f, 8.0f);
    g.setColour(juce::Colour(0xff232830));
    g.fillRoundedRectangle(top, 4.0f);

    auto mid = bounds.removeFromTop(260.0f).reduced(10.0f, 4.0f);
    g.setColour(juce::Colour(0xff1f242c));
    g.fillRoundedRectangle(mid, 4.0f);

    auto bottom = bounds.reduced(10.0f, 4.0f);
    g.setColour(juce::Colour(0xff232830));
    g.fillRoundedRectangle(bottom, 4.0f);

    // lane color accent
    auto col = engineModeColour(proc.lanes[(size_t)selectedLane].engine);
    g.setColour(col.withAlpha(0.15f));
    g.fillRoundedRectangle(mid.removeFromTop(4.0f), 2.0f);
}

void DrumMachineEditor::resized() {
    auto area = getLocalBounds().reduced(10);
    auto top = area.removeFromTop(140);
    auto gridArea = area.removeFromTop(260);
    auto bottom = area;

    // top row
    auto topRow1 = top.removeFromTop(34);
    titleLabel.setBounds(topRow1.removeFromLeft(520));
    bpmLabel.setBounds(topRow1.removeFromRight(200));

    auto topRow2 = top.removeFromTop(90);
    auto swingArea = topRow2.removeFromLeft(240);
    swingLabel.setBounds(swingArea.removeFromTop(16));
    auto swingKnobs = swingArea.removeFromTop(74);
    swingSlider.setBounds(swingKnobs.removeFromLeft(70));
    auto swingBtns = swingKnobs;
    swingOnBtn.setBounds(swingBtns.removeFromTop(24));
    swing8thBtn.setBounds(swingBtns.removeFromTop(24));

    auto humArea = topRow2.removeFromLeft(260);
    humanizeLabel.setBounds(humArea.removeFromTop(16));
    auto humRow = humArea.removeFromTop(74);
    humanizeSlider.setBounds(humRow.removeFromLeft(70));
    humanizeExpandBtn.setBounds(humRow.removeFromLeft(100).removeFromTop(24).reduced(2));

    auto abArea = topRow2.removeFromLeft(260);
    auto abRow = abArea.removeFromTop(28);
    abAButton.setBounds(abRow.removeFromLeft(50).reduced(2));
    abBButton.setBounds(abRow.removeFromLeft(50).reduced(2));
    copyABBtn.setBounds(abRow.removeFromLeft(80).reduced(2));
    copyBABtn.setBounds(abRow.removeFromLeft(80).reduced(2));
    auto abRow2 = abArea.removeFromTop(24);
    barQuantBtn.setBounds(abRow2.removeFromLeft(130));
    autoAltBtn.setBounds(abRow2.removeFromLeft(100));
    auto abRow3 = abArea.removeFromTop(40);
    autoAltBarsLabel.setBounds(abRow3.removeFromLeft(60));
    autoAltBarsSlider.setBounds(abRow3.removeFromLeft(120));

    auto gridAreaTop = topRow2.removeFromLeft(120);
    gridLabel.setBounds(gridAreaTop.removeFromTop(16));
    gridBox.setBounds(gridAreaTop.removeFromTop(28).reduced(4));
    masterVolLabel.setBounds(gridAreaTop.removeFromTop(14));
    masterVolSlider.setBounds(gridAreaTop.removeFromTop(40).reduced(2));

    auto randArea = topRow2;
    auto randTop = randArea.removeFromTop(26);
    randomModeLabel.setBounds(randTop.removeFromLeft(40));
    randomModeBox.setBounds(randTop.removeFromLeft(110).reduced(2));
    randPatternBtn.setBounds(randTop.removeFromLeft(90).reduced(2));
    randSoundBtn.setBounds(randTop.removeFromLeft(90).reduced(2));
    randAllBtn.setBounds(randTop.removeFromLeft(70).reduced(2));
    undoBtn.setBounds(randTop.removeFromLeft(60).reduced(2));
    limiterBtn.setBounds(randTop.removeFromLeft(70));

    auto randKnobs = randArea.removeFromTop(70);
    auto placeKnob = [&](juce::Slider& s, juce::Label& l, int w){
        auto a = randKnobs.removeFromLeft(w);
        l.setBounds(a.removeFromTop(14));
        s.setBounds(a);
    };
    placeKnob(densitySlider, densityLabel, 70);
    placeKnob(biasSlider, biasLabel, 80);
    placeKnob(randAmountSlider, randAmountLabel, 70);
    placeKnob(seedSlider, seedLabel, 90);

    auto randTog = randArea.removeFromTop(24);
    tTrig.setBounds(randTog.removeFromLeft(60));
    tVel.setBounds(randTog.removeFromLeft(55));
    tProb.setBounds(randTog.removeFromLeft(60));
    tRat.setBounds(randTog.removeFromLeft(70));
    tNudge.setBounds(randTog.removeFromLeft(65));
    tMute.setBounds(randTog.removeFromLeft(60));

    // humanize details overlay area (simple): show below if enabled
    humTimingSlider.setVisible(showHumanizeDetails);
    humTimingLabel.setVisible(showHumanizeDetails);
    humVelSlider.setVisible(showHumanizeDetails);
    humVelLabel.setVisible(showHumanizeDetails);
    humDecaySlider.setVisible(showHumanizeDetails);
    humDecayLabel.setVisible(showHumanizeDetails);
    if (showHumanizeDetails) {
        // place in bottom-left of top panel area (quick/simple)
        auto d = juce::Rectangle<int>(20, 110, 320, 70);
        humTimingLabel.setBounds(d.removeFromLeft(100).removeFromTop(14));
        // not perfect layout, but functional; keep simple
    }

    // grid area
    auto gridHeader = gridArea.removeFromTop(28);
    laneLabel.setBounds(gridHeader.removeFromLeft(180));
    prevLaneBtn.setBounds(gridHeader.removeFromLeft(30).reduced(2));
    laneSelectBox.setBounds(gridHeader.removeFromLeft(180).reduced(2));
    nextLaneBtn.setBounds(gridHeader.removeFromLeft(30).reduced(2));
    engineLabel.setBounds(gridHeader.removeFromLeft(50));
    engineBox.setBounds(gridHeader.removeFromLeft(130).reduced(2));
    lengthLabel.setBounds(gridHeader.removeFromLeft(45));
    lengthSlider.setBounds(gridHeader.removeFromLeft(140).reduced(2));
    muteBtn.setBounds(gridHeader.removeFromLeft(36).reduced(2));
    soloBtn.setBounds(gridHeader.removeFromLeft(36).reduced(2));
    rollBtn.setBounds(gridHeader.removeFromLeft(100).reduced(2));
    clearLaneBtn.setBounds(gridHeader.removeFromLeft(90).reduced(2));
    clearAllBtn.setBounds(gridHeader.removeFromLeft(80).reduced(2));

    stepGrid.setBounds(gridArea.reduced(4));

    // bottom: left macros/sample, right step editor
    auto left = bottom.removeFromLeft(760);
    auto right = bottom;

    auto macroRow = left.removeFromTop(110);
    auto placeMacro = [&](juce::Slider& s, juce::Label& l, juce::ToggleButton& lk){
        auto a = macroRow.removeFromLeft(90);
        l.setBounds(a.removeFromTop(14));
        s.setBounds(a.removeFromTop(72));
        lk.setBounds(a.removeFromTop(20).reduced(18,0));
    };
    placeMacro(pitchS,pitchL,lockPitch);
    placeMacro(decayS,decayL,lockDecay);
    placeMacro(toneS,toneL,lockTone);
    placeMacro(driveS,driveL,lockDrive);
    placeMacro(snapS,snapL,lockSnap);

    auto macroBtns = macroRow.removeFromLeft(160);
    randLaneSoundBtn.setBounds(macroBtns.removeFromTop(28).reduced(4));
    randLanePatternBtn.setBounds(macroBtns.removeFromTop(28).reduced(4));
    volLabel.setBounds(macroBtns.removeFromTop(14));
    volSlider.setBounds(macroBtns.removeFromTop(40).reduced(2));

    auto macroBtns2 = macroRow;
    panLabel.setBounds(macroBtns2.removeFromTop(14));
    panSlider.setBounds(macroBtns2.removeFromTop(40).reduced(2));
    // synthLevel slider is placed in sample knob row
    // synthLevel slider placed below in sample row area for space

    auto sampleRow1 = left.removeFromTop(28);
    sampleNameLabel.setBounds(sampleRow1.removeFromLeft(420));
    loadSampleBtn.setBounds(sampleRow1.removeFromLeft(100).reduced(2));
    clearSampleBtn.setBounds(sampleRow1.removeFromLeft(70).reduced(2));
    revSampleBtn.setBounds(sampleRow1.removeFromLeft(80).reduced(2));
    chokeLabel.setBounds(sampleRow1.removeFromLeft(50));
    chokeBox.setBounds(sampleRow1.removeFromLeft(100).reduced(2));

    auto sampleKnobs = left.removeFromTop(90);
    auto placeS = [&](juce::Slider& s, juce::Label& l, int w){
        auto a = sampleKnobs.removeFromLeft(w);
        l.setBounds(a.removeFromTop(14));
        s.setBounds(a);
    };
    placeS(sampleStartS, sampleStartL, 90);
    placeS(sampleEndS, sampleEndL, 90);
    placeS(tuneS, tuneL, 90);
    placeS(gainS, gainL, 90);
    placeS(hpS, hpL, 90);
    placeS(lpS, lpL, 90);
    placeS(synthLevelS, synthLevelL, 90);
    placeS(sampleLevelS, sampleLevelL, 90);

    // step editor right side
    stepEditLabel.setBounds(right.removeFromTop(24));
    auto stepKnobs = right.removeFromTop(90);
    auto placeStep = [&](juce::Slider& s, juce::Label& l, int w){
        auto a = stepKnobs.removeFromLeft(w);
        l.setBounds(a.removeFromTop(14));
        s.setBounds(a);
    };
    placeStep(stepVelS, stepVelL, 90);
    placeStep(stepProbS, stepProbL, 90);
    placeStep(stepNudgeS, stepNudgeL, 90);

    auto stepBoxes = right.removeFromTop(60);
    auto b1 = stepBoxes.removeFromLeft(140);
    stepRatchetL.setBounds(b1.removeFromTop(14)); stepRatchetBox.setBounds(b1.removeFromTop(28).reduced(2));
    auto b2 = stepBoxes.removeFromLeft(140);
    stepCondL.setBounds(b2.removeFromTop(14)); stepCondBox.setBounds(b2.removeFromTop(28).reduced(2));
    auto b3 = stepBoxes.removeFromLeft(120);
    stepRampL.setBounds(b3.removeFromTop(14)); stepRampBox.setBounds(b3.removeFromTop(28).reduced(2));
}

DrumMachineEditor::~DrumMachineEditor() {
    stopTimer();
}

} // namespace dm








