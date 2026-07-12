#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

/** The heart of the UI: shows the loaded take, accepts dropped files, and a
    click anywhere places the first-downbeat marker. A faint beat grid at the
    file's original BPM radiates from the marker so you can see it lock in.
*/
class WaveformView : public juce::Component,
                     public juce::SettableTooltipClient,
                     public juce::FileDragAndDropTarget,
                     private juce::Timer
{
public:
    explicit WaveformView (K4VoxFitProcessor&);

    std::function<void (const juce::File&)> onFileDropped;

    void refreshFile();   // re-reads the processor's loaded file into the thumbnail

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;

private:
    void timerCallback() override;
    void placeDownbeat (const juce::MouseEvent&);
    void paintBusyOverlay (juce::Graphics&);

    K4VoxFitProcessor& proc;
    juce::AudioThumbnailCache cache { 8 };
    juce::AudioThumbnail thumbnail { 512, proc.formatManager, cache };
    juce::File shownFile;
    bool dragOver = false;
    double lastCursor = -1.0, lastDownbeat = -1.0;
    float lastGridBpm = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
