#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace dm {

class StepGridComponent : public juce::Component {
public:
    StepGridComponent(DrumMachineProcessor& p, int laneIndex);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void setLane(int lane) { laneIndex = lane; repaint(); }
    int getLane() const { return laneIndex; }

    std::function<void(int step)> onStepRightClick;
private:
    DrumMachineProcessor& proc;
    int laneIndex;
    int lastPaintedStep = -1;
    bool paintValue = true;
    int stepFromX(float x) const;
};

class DrumMachineEditor : public juce::AudioProcessorEditor,
                          private juce::Timer,
                          public juce::FileDragAndDropTarget {
public:
    explicit DrumMachineEditor(DrumMachineProcessor&);
    ~DrumMachineEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    DrumMachineProcessor& proc;
    int selectedLane = 0;

    // top/global
    juce::Label titleLabel;
    juce::Label bpmLabel;
    juce::Slider swingSlider; juce::Label swingLabel;
    juce::ToggleButton swingOnBtn {"Swing On"};
    juce::ToggleButton swing8thBtn {"8th Swing"};
    juce::Slider humanizeSlider; juce::Label humanizeLabel;
    juce::TextButton humanizeExpandBtn {"Humanize Details"};
    juce::Slider humTimingSlider, humVelSlider, humDecaySlider;
    juce::Label humTimingLabel, humVelLabel, humDecayLabel;
    bool showHumanizeDetails = false;

    juce::TextButton abAButton {"A"};
    juce::TextButton abBButton {"B"};
    juce::ToggleButton barQuantBtn {"Bar-Quantized"};
    juce::ToggleButton autoAltBtn {"Auto A<>B"};
    juce::Slider autoAltBarsSlider; juce::Label autoAltBarsLabel;
    juce::TextButton copyABBtn {"Copy A->B"};
    juce::TextButton copyBABtn {"Copy B->A"};

    juce::ComboBox gridBox; juce::Label gridLabel;
    juce::Slider masterVolSlider; juce::Label masterVolLabel;
    juce::ToggleButton limiterBtn {"Limiter"};

    // randomize
    juce::ComboBox randomModeBox; juce::Label randomModeLabel;
    juce::Slider densitySlider; juce::Label densityLabel;
    juce::Slider biasSlider; juce::Label biasLabel;
    juce::Slider randAmountSlider; juce::Label randAmountLabel;
    juce::Slider seedSlider; juce::Label seedLabel;
    juce::TextButton randPatternBtn {"Rand Pattern"};
    juce::TextButton randSoundBtn {"Rand Sound"};
    juce::TextButton randAllBtn {"Rand All"};
    juce::TextButton undoBtn {"Undo"};
    juce::ToggleButton tTrig {"Trig"}, tVel{"Vel"}, tProb{"Prob"}, tRat{"Ratchet"}, tNudge{"Nudge"}, tMute{"Mutes"};

    // lane strip left
    juce::ComboBox laneSelectBox;
    juce::TextButton prevLaneBtn {"<"}, nextLaneBtn {">"};
    juce::Label laneLabel;
    juce::ComboBox engineBox; juce::Label engineLabel;
    juce::Slider lengthSlider; juce::Label lengthLabel;
    juce::TextButton muteBtn {"M"}, soloBtn {"S"};
    juce::Slider volSlider; juce::Label volLabel;
    juce::Slider panSlider; juce::Label panLabel;

    // macros
    juce::Slider pitchS, decayS, toneS, driveS, snapS;
    juce::Label pitchL, decayL, toneL, driveL, snapL;
    juce::ToggleButton lockPitch{"Lk"}, lockDecay{"Lk"}, lockTone{"Lk"}, lockDrive{"Lk"}, lockSnap{"Lk"};
    juce::TextButton randLaneSoundBtn {"Randomize Drum"};
    juce::TextButton randLanePatternBtn {"Rand Lane Pattern"};

    // sample
    juce::Label sampleNameLabel;
    juce::TextButton loadSampleBtn {"Load Sample"};
    juce::TextButton clearSampleBtn {"Clear"};
    juce::TextButton revSampleBtn {"Reverse"};
    juce::Slider sampleStartS, sampleEndS, tuneS, gainS, hpS, lpS;
    juce::Label sampleStartL, sampleEndL, tuneL, gainL, hpL, lpL;
    juce::Slider synthLevelS, sampleLevelS; juce::Label synthLevelL, sampleLevelL;
    juce::ComboBox chokeBox; juce::Label chokeLabel;

    // step grid
    StepGridComponent stepGrid;

    // per-step editor
    juce::Label stepEditLabel;
    juce::Slider stepVelS, stepProbS, stepNudgeS;
    juce::Label stepVelL, stepProbL, stepNudgeL;
    juce::ComboBox stepRatchetBox, stepCondBox, stepRampBox;
    juce::Label stepRatchetL, stepCondL, stepRampL;
    juce::TextButton rollBtn {"Roll (Hold)"};
    juce::TextButton clearLaneBtn {"Clear Lane"};
    juce::TextButton clearAllBtn {"Clear All"};
    int selectedStep = -1;

    std::unique_ptr<juce::FileChooser> fileChooser;

    // attachments
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::vector<std::unique_ptr<SliderAtt>> sliderAtts;
    std::vector<std::unique_ptr<ButtonAtt>> buttonAtts;
    std::vector<std::unique_ptr<ComboAtt>> comboAtts;

    void bindSlider(juce::Slider& s, const juce::String& param);
    void bindButton(juce::ToggleButton& b, const juce::String& param);
    void bindCombo(juce::ComboBox& c, const juce::String& param);

    void refreshLaneBindings();
    void updateABButtons();
    void updateStepEditor();
    void setSelectedStep(int step);
    void loadSampleForLane();
    void applyStepEdits();
    void updateLaneLabels();

    void setupSlider(juce::Slider& s, juce::Label& l, const juce::String& name, const juce::String& suffix="");
    void setupToggle(juce::ToggleButton& b);
    void setupButton(juce::TextButton& b);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DrumMachineEditor)
};

} // namespace dm

