#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "WaveformView.h"

/** A TooltipWindow whose tips can be switched off outright.

    Raising the appear-delay is not enough to disable tips: while a tip is
    visible (or was hidden less than half a second ago) JUCE shows the next
    tip immediately, bypassing the delay — so once one tip appears, hovering
    keeps them "always on". Returning no tip text is the reliable off switch.
*/
struct GatedTooltipWindow : public juce::TooltipWindow
{
    explicit GatedTooltipWindow (juce::Component* parent) : juce::TooltipWindow (parent) {}

    std::function<bool()> tipsEnabled;

    juce::String getTipFor (juce::Component& c) override
    {
        return (tipsEnabled == nullptr || tipsEnabled()) ? juce::TooltipWindow::getTipFor (c)
                                                         : juce::String();
    }
};

/** Grab-handle that writes the fitted WAV to a temp file and hands it to the
    OS as an external drag, so it can be dropped straight into FL's playlist. */
class DragExportChip : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit DragExportChip (K4VoxFitProcessor& p) : proc (p) {}

    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override   { dragStarted = false; }

private:
    K4VoxFitProcessor& proc;
    bool dragStarted = false;
};

class K4VoxFitEditor : public juce::AudioProcessorEditor,
                       private juce::ChangeListener,
                       private juce::Timer
{
public:
    explicit K4VoxFitEditor (K4VoxFitProcessor&);
    ~K4VoxFitEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BoxAttachment    = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct LabeledKnob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    struct LabeledBox
    {
        juce::ComboBox box;
        juce::Label    label;
        std::unique_ptr<BoxAttachment> attachment;
    };

    void setupKnob (LabeledKnob&, const juce::String& paramID, const juce::String& text,
                    const juce::String& suffix, const juce::String& help);
    void setupBox (LabeledBox&, const juce::String& paramID, const juce::String& text,
                   const juce::StringArray& items, const juce::String& help);
    void setupToggle (juce::ToggleButton&, const juce::String& paramID,
                      std::unique_ptr<ButtonAttachment>&, const juce::String& help);

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void chooseFile();
    void saveAs();
    void applyTipsMode();
    void updateAdvancedView();
    void refreshStatus();

    K4VoxFitProcessor& proc;

    GatedTooltipWindow tooltips { this };

    WaveformView waveform;
    DragExportChip dragChip { proc };

    juce::Label titleLabel, subtitleLabel, versionLabel;
    juce::ToggleButton tipsButton     { "Tips" };
    juce::ToggleButton advancedButton { "Advanced" };

    // file row
    juce::TextButton loadButton { "Load..." };
    juce::TextButton snapButton { "Auto Beat 1" };
    juce::TextButton playButton { "Preview" };
    juce::TextButton saveButton { "Save..." };
    juce::Label fileLabel, statusLabel;
    std::unique_ptr<juce::FileChooser> fileChooser;

    // simple controls
    juce::ToggleButton retimeButton  { "Retime" };
    juce::ToggleButton rekeyButton   { "Rekey" };
    juce::ToggleButton cleanupButton { "Cleanup" };
    juce::ToggleButton syncButton    { "Play with host" };
    std::unique_ptr<ButtonAttachment> retimeAttachment, rekeyAttachment,
                                      cleanupAttachment, syncAttachment;
    LabeledKnob origBpm;
    LabeledBox  timeDiv, origKey, origMode, targetKey, targetMode;
    juce::Label targetTempoLabel;    // "-> Host (128.0)" readout in simple mode

    // advanced controls
    LabeledBox  bpmModeBox;
    LabeledKnob targetBpm, transpose, cents, breath, gainKnob, startBar;
    juce::ToggleButton formantButton { "Keep character" };
    juce::ToggleButton depopButton   { "De-pop" };
    juce::ToggleButton leadInButton  { "Keep lead-in" };
    std::unique_ptr<ButtonAttachment> formantAttachment, depopAttachment, leadInAttachment;

    bool advanced = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (K4VoxFitEditor)
};
