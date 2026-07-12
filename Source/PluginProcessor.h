#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "RetimeEngine.h"

/** Edison-style vocal fitter: the audio lives in the plugin, not the playlist.
    Load a take, say what it is (key + BPM + first downbeat), and a background
    thread renders a fitted version that previews in place, follows the host
    transport, and can be dragged back into FL as a WAV.
*/
class K4VoxFitProcessor : public juce::AudioProcessor,
                          public juce::ChangeBroadcaster,
                          private juce::Thread,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    K4VoxFitProcessor();
    ~K4VoxFitProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "k4 VoxFit"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- file / downbeat ----
    // Decoding happens on the render thread; watch for the change broadcast.
    void         loadFileAsync (const juce::File&, juce::int64 downbeatOverride = -1);
    juce::File   getLoadedFile() const;
    bool         hasFile() const                      { return fileLength.load() > 0; }
    double       getFileSeconds() const;
    double       getDownbeatSeconds() const;
    void         setDownbeatSeconds (double seconds); // from waveform click
    void         autoDetectDownbeat();

    // ---- preview transport ----
    void startPreview();
    void stopPreview();
    bool isPreviewing() const                         { return previewPos.load() >= 0; }
    double getPlaybackSeconds() const;                // in original-file time, -1 if idle

    // ---- render status for the UI ----
    enum class RenderState { noFile, loading, rendering, ready };
    RenderState getRenderState() const                { return renderState.load(); }
    juce::String getStatusText() const;
    double getHostBpm() const                         { return hostBpm.load(); }

    // ---- export ----
    bool writeProcessedWav (const juce::File& dest);
    juce::File createDragExportFile();                // empty File on failure

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioFormatManager formatManager;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void run() override;                              // render thread
    void parameterChanged (const juce::String&, float) override;
    void markDirty();
    engine::Settings snapshotSettings() const;
    double effectiveTargetBpm() const;
    std::shared_ptr<const engine::Result> grabResult() const;

    // Cached raw parameter pointers (no per-block string lookups).
    struct ParamPtrs
    {
        std::atomic<float> *retime, *origbpm, *bpmmode, *targetbpm, *timediv,
                           *rekey, *origkey, *origmode, *targetkey, *targetmode,
                           *transpose, *cents, *formant,
                           *cleanup, *breath, *depop,
                           *gain, *leadin, *hostsync, *startbar;
    };
    ParamPtrs prm {};

    void performLoad (const juce::File&, juce::int64 downbeatOverride); // render thread

    // Original file (render thread writes under lock after an async load).
    mutable juce::CriticalSection originalLock;
    juce::AudioBuffer<float>  originalBuffer;
    double                    originalRate = 44100.0;
    juce::File                loadedFile;
    std::atomic<juce::int64>  fileLength { 0 };       // samples at originalRate
    std::atomic<juce::int64>  downbeatSample { 0 };   // samples at originalRate

    // Pending load request (message thread writes, render thread consumes).
    juce::CriticalSection     loadLock;
    juce::File                pendingFile;
    juce::int64               pendingDownbeat = -1;   // -1 = auto-detect
    bool                      loadRequested = false;
    juce::String              lastLoadError;

    // Render handshake
    std::atomic<bool>         dirty { false };
    std::atomic<juce::uint32> lastChangeMs { 0 };
    std::atomic<RenderState>  renderState { RenderState::noFile };
    std::atomic<double>       renderedBpm { 0.0 };
    std::atomic<int>          breathsRemoved { 0 }, popsRemoved { 0 };

    // Completed render, swapped under a spin lock (audio thread try-locks).
    mutable juce::SpinLock                 resultLock;
    std::shared_ptr<const engine::Result>  result;

    // Host / transport state
    std::atomic<double>       currentSampleRate { 48000.0 };
    std::atomic<double>       hostBpm { 120.0 };
    std::atomic<juce::int64>  previewPos { -1 };
    std::atomic<juce::int64>  playbackOutPos { -1 };  // for the UI cursor

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (K4VoxFitProcessor)
};
