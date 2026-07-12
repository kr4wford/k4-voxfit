#include "PluginEditor.h"
#include "ParamIDs.h"

namespace
{
    constexpr int editorWidth   = 980;
    constexpr int simpleHeight  = 404;
    constexpr int advancedExtra = 104;

    const juce::StringArray keyItems { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
}

// ---------------------------------------------------------------- drag chip

void DragExportChip::paint (juce::Graphics& g)
{
    const bool ready = proc.getRenderState() == K4VoxFitProcessor::RenderState::ready;
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xff4cc2ff).withAlpha (ready ? 0.18f : 0.06f));
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (juce::Colour (0xff4cc2ff).withAlpha (ready ? 0.9f : 0.25f));
    g.drawRoundedRectangle (b, 5.0f, 1.2f);
    g.setFont (juce::Font (13.0f, juce::Font::bold));
    g.drawText ("DRAG TO FL", getLocalBounds(), juce::Justification::centred);
}

void DragExportChip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 8)
        return;
    if (proc.getRenderState() != K4VoxFitProcessor::RenderState::ready)
        return;
    dragStarted = true;
    const auto file = proc.createDragExportFile();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles (
            { file.getFullPathName() }, false, this, nullptr);
}

// ---------------------------------------------------------------- editor

K4VoxFitEditor::K4VoxFitEditor (K4VoxFitProcessor& p)
    : AudioProcessorEditor (p), proc (p), waveform (p)
{
    // header
    titleLabel.setText ("k4 VoxFit", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (24.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (titleLabel);

    subtitleLabel.setText ("drop a vocal - set key, tempo & beat 1 - drag it back out",
                           juce::dontSendNotification);
    subtitleLabel.setFont (juce::Font (13.0f));
    subtitleLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.45f));
    addAndMakeVisible (subtitleLabel);

    versionLabel.setText ("v" + juce::String (JucePlugin_VersionString), juce::dontSendNotification);
    versionLabel.setFont (juce::Font (11.0f));
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.55f));
    addAndMakeVisible (versionLabel);

    tipsButton.setTooltip ("Show these hover tips. Untick when you know your way around.");
    tipsButton.setToggleState ((bool) proc.apvts.state.getProperty ("tipsOn", true),
                               juce::dontSendNotification);
    tooltips.tipsEnabled = [this] { return tipsButton.getToggleState(); };
    tipsButton.onClick = [this]
    {
        proc.apvts.state.setProperty ("tipsOn", tipsButton.getToggleState(), nullptr);
        applyTipsMode();
    };
    addAndMakeVisible (tipsButton);

    advancedButton.setTooltip ("Show the advanced controls: manual target tempo, transpose, "
                               "fine tune, formants, breath amount, gain and alignment.");
    advancedButton.setToggleState ((bool) proc.apvts.state.getProperty ("advancedOn", false),
                                   juce::dontSendNotification);
    advancedButton.onClick = [this]
    {
        advanced = advancedButton.getToggleState();
        proc.apvts.state.setProperty ("advancedOn", advanced, nullptr);
        updateAdvancedView();
    };
    addAndMakeVisible (advancedButton);

    // waveform + file row
    waveform.onFileDropped = [this] (const juce::File& f) { proc.loadFileAsync (f); };
    addAndMakeVisible (waveform);

    loadButton.setTooltip ("Load the vocal to fit. The audio lives inside the plugin, "
                           "Edison-style, so it doesn't need to be in the playlist.");
    loadButton.onClick = [this] { chooseFile(); };
    addAndMakeVisible (loadButton);

    fileLabel.setFont (juce::Font (13.0f));
    fileLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (fileLabel);

    snapButton.setTooltip ("Re-guess beat 1 from the first sound in the file. "
                           "Click the waveform to place it yourself.");
    snapButton.onClick = [this] { proc.autoDetectDownbeat(); };
    addAndMakeVisible (snapButton);

    playButton.setTooltip ("Hear the fitted result from the top. If 'Play with host' is on, "
                           "it also plays in time with your project.");
    playButton.onClick = [this]
    {
        if (proc.isPreviewing()) proc.stopPreview();
        else                     proc.startPreview();
    };
    addAndMakeVisible (playButton);

    saveButton.setTooltip ("Save the fitted vocal as a WAV file.");
    saveButton.onClick = [this] { saveAs(); };
    addAndMakeVisible (saveButton);

    dragChip.setTooltip ("Grab this and drop it on FL's playlist: you get the fitted "
                         "vocal as a fresh WAV, downbeat on the bar line.");
    addAndMakeVisible (dragChip);

    statusLabel.setFont (juce::Font (13.0f));
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xff4cc2ff));
    addAndMakeVisible (statusLabel);

    // simple controls
    setupToggle (retimeButton, ids::retime, retimeAttachment,
                 "Stretch the vocal so its tempo matches the target. "
                 "Untick to keep the original timing.");
    setupKnob (origBpm, ids::origbpm, "File BPM", "",
               "The tempo the vocal was performed at. Get this right and the "
               "beat grid on the waveform will sit on the words.");
    targetTempoLabel.setFont (juce::Font (13.0f));
    targetTempoLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    targetTempoLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (targetTempoLabel);
    setupBox (timeDiv, ids::timediv, "Feel", { "half-time", "normal", "double-time" },
              "Fit at a fraction of the project tempo: half-time syncs a vocal "
              "at 70 to a 140 project. Double-time goes the other way.");

    setupToggle (rekeyButton, ids::rekey, rekeyAttachment,
                 "Shift the vocal from its original key to the target key "
                 "(smallest move, never more than a tritone). Relative keys like "
                 "A minor and C major share their notes, so that's no shift at all. "
                 "Untick to keep the original pitch.");
    setupBox (origKey, ids::origkey, "From", keyItems,
              "The key the vocal was sung in.");
    setupBox (origMode, ids::origmode, "", { "major", "minor" },
              "Whether the vocal's key is major or minor.");
    setupBox (targetKey, ids::targetkey, "To", keyItems,
              "The key your project is in.");
    setupBox (targetMode, ids::targetmode, "", { "major", "minor" },
              "Whether your project's key is major or minor.");

    setupToggle (cleanupButton, ids::cleanup, cleanupAttachment,
                 "Tidy the take: turn down breaths between phrases and tame "
                 "plosive pops. Tune it under Advanced.");
    setupToggle (syncButton, ids::hostsync, syncAttachment,
                 "While FL is playing, the fitted vocal plays along, with beat 1 "
                 "landing on the Start Bar.");

    // advanced controls
    setupBox (bpmModeBox, ids::bpmmode, "Target", { "Host", "Manual" },
              "Host follows FL's tempo automatically; Manual uses the BPM knob next to this.");
    setupKnob (targetBpm, ids::targetbpm, "Manual BPM", "",
               "Target tempo when the Target box says Manual.");
    setupKnob (transpose, ids::transpose, "Transpose", " st",
               "Extra semitones on top of the key change, e.g. +12 for an octave up.");
    setupKnob (cents, ids::cents, "Fine", " ct",
               "Fine tune in cents, for takes that drift a little sharp or flat.");
    setupToggle (formantButton, ids::formant, formantAttachment,
                 "Keep the singer's character when shifting pitch. Untick for "
                 "classic chipmunk/giant artifacts.");
    setupKnob (breath, ids::breath, "Breath", " %",
               "How hard to turn down detected breaths. 100% removes them.");
    setupToggle (depopButton, ids::depop, depopAttachment,
                 "Filter the low-end thump out of plosives (p/b hits).");
    setupKnob (gainKnob, ids::gain, "Gain", " dB",
               "Output level of the fitted vocal (applied live, no re-render).");
    setupToggle (leadInButton, ids::leadin, leadInAttachment,
                 "Keep audio before beat 1 (a pickup or breath), padded with silence "
                 "to whole bars - so drop the file that many bars early. "
                 "Untick to start the file exactly on beat 1.");
    setupKnob (startBar, ids::startbar, "Start Bar", "",
               "Which bar of your project beat 1 lands on when playing with the host.");

    proc.addChangeListener (this);
    startTimerHz (8);

    applyTipsMode();
    advanced = advancedButton.getToggleState();
    updateAdvancedView();
    refreshStatus();
    waveform.refreshFile();
}

K4VoxFitEditor::~K4VoxFitEditor()
{
    proc.removeChangeListener (this);
}

void K4VoxFitEditor::setupKnob (LabeledKnob& k, const juce::String& paramID,
                                const juce::String& text, const juce::String& suffix,
                                const juce::String& help)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setTextValueSuffix (suffix);
    k.slider.setTooltip (help);
    k.attachment = std::make_unique<SliderAttachment> (proc.apvts, paramID, k.slider);
    addAndMakeVisible (k.slider);

    k.label.setText (text, juce::dontSendNotification);
    k.label.setFont (juce::Font (12.0f));
    k.label.setColour (juce::Label::textColourId, juce::Colours::white);
    k.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.label);
}

void K4VoxFitEditor::setupBox (LabeledBox& b, const juce::String& paramID,
                               const juce::String& text, const juce::StringArray& items,
                               const juce::String& help)
{
    b.box.addItemList (items, 1);
    b.box.setTooltip (help);
    b.attachment = std::make_unique<BoxAttachment> (proc.apvts, paramID, b.box);
    addAndMakeVisible (b.box);

    b.label.setText (text, juce::dontSendNotification);
    b.label.setFont (juce::Font (12.0f));
    b.label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    b.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (b.label);
}

void K4VoxFitEditor::setupToggle (juce::ToggleButton& t, const juce::String& paramID,
                                  std::unique_ptr<ButtonAttachment>& attachment,
                                  const juce::String& help)
{
    t.setTooltip (help);
    attachment = std::make_unique<ButtonAttachment> (proc.apvts, paramID, t);
    addAndMakeVisible (t);
}

// ---------------------------------------------------------------- callbacks

void K4VoxFitEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    waveform.refreshFile();
    refreshStatus();
}

void K4VoxFitEditor::timerCallback()
{
    refreshStatus();
}

void K4VoxFitEditor::refreshStatus()
{
    statusLabel.setText (proc.getStatusText(), juce::dontSendNotification);
    fileLabel.setText (proc.hasFile() ? proc.getLoadedFile().getFileName()
                                      : juce::String ("no file"),
                       juce::dontSendNotification);
    playButton.setButtonText (proc.isPreviewing() ? "Stop" : "Preview");

    const bool manual = proc.apvts.getRawParameterValue (ids::bpmmode)->load() > 0.5f;
    const float divVal = proc.apvts.getRawParameterValue (ids::timediv)->load();
    const double mult  = divVal < 0.5f ? 0.5 : divVal > 1.5f ? 2.0 : 1.0;
    const double base  = manual
        ? (double) proc.apvts.getRawParameterValue (ids::targetbpm)->load()
        : proc.getHostBpm();
    juce::String tempoText = "-> " + juce::String (base * mult, 1) + " BPM ("
                           + (manual ? "manual" : "host");
    if (mult < 1.0)      tempoText << " x1/2";
    else if (mult > 1.0) tempoText << " x2";
    targetTempoLabel.setText (tempoText + ")", juce::dontSendNotification);

    const bool retimeOn  = retimeButton.getToggleState();
    const bool rekeyOn   = rekeyButton.getToggleState();
    const bool cleanupOn = cleanupButton.getToggleState();
    origBpm.slider.setEnabled (retimeOn);
    targetTempoLabel.setEnabled (retimeOn);
    timeDiv.box.setEnabled (retimeOn);
    bpmModeBox.box.setEnabled (retimeOn);
    targetBpm.slider.setEnabled (retimeOn && manual);
    origKey.box.setEnabled (rekeyOn);
    origMode.box.setEnabled (rekeyOn);
    targetKey.box.setEnabled (rekeyOn);
    targetMode.box.setEnabled (rekeyOn);
    breath.slider.setEnabled (cleanupOn);
    depopButton.setEnabled (cleanupOn);
    startBar.slider.setEnabled (syncButton.getToggleState());
}

void K4VoxFitEditor::chooseFile()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Load a vocal", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() != juce::File())
                proc.loadFileAsync (fc.getResult());
        });
}

void K4VoxFitEditor::saveAs()
{
    const auto suggested = proc.hasFile()
        ? proc.getLoadedFile().getParentDirectory()
              .getChildFile (proc.getLoadedFile().getFileNameWithoutExtension() + " [fitted].wav")
        : juce::File();
    fileChooser = std::make_unique<juce::FileChooser> ("Save fitted vocal", suggested, "*.wav");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() == juce::File())
                return;
            if (! proc.writeProcessedWav (fc.getResult().withFileExtension ("wav")))
                statusLabel.setText ("Couldn't save - is the render finished?",
                                     juce::dontSendNotification);
        });
}

void K4VoxFitEditor::applyTipsMode()
{
    // The gate (getTipFor) blocks new tips; this clears one already showing.
    if (! tipsButton.getToggleState())
        tooltips.hideTip();
}

void K4VoxFitEditor::updateAdvancedView()
{
    for (auto* k : { &bpmModeBox })
    {
        k->box.setVisible (advanced);
        k->label.setVisible (advanced);
    }
    for (auto* k : { &targetBpm, &transpose, &cents, &breath, &gainKnob, &startBar })
    {
        k->slider.setVisible (advanced);
        k->label.setVisible (advanced);
    }
    formantButton.setVisible (advanced);
    depopButton.setVisible (advanced);
    leadInButton.setVisible (advanced);

    setSize (editorWidth, simpleHeight + (advanced ? advancedExtra : 0));
}

// ---------------------------------------------------------------- layout

void K4VoxFitEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121218));
}

void K4VoxFitEditor::resized()
{
    auto area = getLocalBounds().reduced (12);

    auto header = area.removeFromTop (32);
    tipsButton.setBounds (header.removeFromRight (56));
    advancedButton.setBounds (header.removeFromRight (92));
    versionLabel.setBounds (header.removeFromRight (48));
    titleLabel.setBounds (header.removeFromLeft (130));
    subtitleLabel.setBounds (header);

    area.removeFromTop (6);
    waveform.setBounds (area.removeFromTop (160));
    area.removeFromTop (8);

    auto fileRow = area.removeFromTop (28);
    loadButton.setBounds (fileRow.removeFromLeft (72));
    fileRow.removeFromLeft (8);
    snapButton.setBounds (fileRow.removeFromLeft (94));
    fileRow.removeFromLeft (8);
    playButton.setBounds (fileRow.removeFromLeft (80));
    fileRow.removeFromLeft (8);
    dragChip.setBounds (fileRow.removeFromRight (120));
    fileRow.removeFromRight (8);
    saveButton.setBounds (fileRow.removeFromRight (72));
    fileRow.removeFromRight (8);
    fileLabel.setBounds (fileRow);

    area.removeFromTop (4);
    statusLabel.setBounds (area.removeFromTop (20));
    area.removeFromTop (4);

    auto placeKnob = [] (LabeledKnob& k, juce::Rectangle<int> cell)
    {
        k.label.setBounds (cell.removeFromBottom (14));
        k.slider.setBounds (cell);
    };
    auto placeBox = [] (LabeledBox& b, juce::Rectangle<int> cell)
    {
        b.label.setBounds (cell.removeFromTop (14));
        b.box.setBounds (cell.withSizeKeepingCentre (cell.getWidth(), 24));
    };

    auto row = area.removeFromTop (96);
    retimeButton.setBounds (row.removeFromLeft (76).withSizeKeepingCentre (76, 24));
    placeKnob (origBpm, row.removeFromLeft (84));
    targetTempoLabel.setBounds (row.removeFromLeft (108).withSizeKeepingCentre (108, 24));
    placeBox (timeDiv, row.removeFromLeft (86));
    row.removeFromLeft (14);

    rekeyButton.setBounds (row.removeFromLeft (70).withSizeKeepingCentre (70, 24));
    placeBox (origKey, row.removeFromLeft (58));
    placeBox (origMode, row.removeFromLeft (68));
    placeBox (targetKey, row.removeFromLeft (58));
    placeBox (targetMode, row.removeFromLeft (68));
    row.removeFromLeft (18);

    cleanupButton.setBounds (row.removeFromLeft (90).withSizeKeepingCentre (90, 24));
    row.removeFromLeft (18);
    syncButton.setBounds (row.removeFromLeft (120).withSizeKeepingCentre (120, 24));

    if (advanced)
    {
        auto adv = area.removeFromTop (96);
        placeBox (bpmModeBox, adv.removeFromLeft (76));
        placeKnob (targetBpm, adv.removeFromLeft (84));
        adv.removeFromLeft (10);
        placeKnob (transpose, adv.removeFromLeft (76));
        placeKnob (cents, adv.removeFromLeft (76));
        formantButton.setBounds (adv.removeFromLeft (120).withSizeKeepingCentre (120, 24));
        adv.removeFromLeft (10);
        placeKnob (breath, adv.removeFromLeft (76));
        depopButton.setBounds (adv.removeFromLeft (80).withSizeKeepingCentre (80, 24));
        adv.removeFromLeft (10);
        placeKnob (gainKnob, adv.removeFromLeft (76));
        leadInButton.setBounds (adv.removeFromLeft (110).withSizeKeepingCentre (110, 24));
        placeKnob (startBar, adv.removeFromLeft (76));
    }
}
