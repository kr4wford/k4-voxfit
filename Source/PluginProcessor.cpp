#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ParamIDs.h"

namespace
{
    const juce::StringArray keyNames { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
    constexpr int debounceMs = 250;
}

K4VoxFitProcessor::K4VoxFitProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("VoxFit Render"),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    formatManager.registerBasicFormats();

    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    prm = { p (ids::retime), p (ids::origbpm), p (ids::bpmmode), p (ids::targetbpm),
            p (ids::timediv),
            p (ids::rekey), p (ids::origkey), p (ids::origmode),
            p (ids::targetkey), p (ids::targetmode),
            p (ids::transpose), p (ids::cents), p (ids::formant),
            p (ids::cleanup), p (ids::breath), p (ids::depop),
            p (ids::gain), p (ids::leadin), p (ids::hostsync), p (ids::startbar) };

    for (auto* id : { ids::retime, ids::origbpm, ids::bpmmode, ids::targetbpm,
                      ids::timediv,
                      ids::rekey, ids::origkey, ids::origmode,
                      ids::targetkey, ids::targetmode,
                      ids::transpose, ids::cents, ids::formant,
                      ids::cleanup, ids::breath, ids::depop, ids::leadin })
        apvts.addParameterListener (id, this);

    startThread();
}

K4VoxFitProcessor::~K4VoxFitProcessor()
{
    stopThread (4000);
}

juce::AudioProcessorValueTreeState::ParameterLayout K4VoxFitProcessor::createLayout()
{
    using FloatParam  = juce::AudioParameterFloat;
    using BoolParam   = juce::AudioParameterBool;
    using ChoiceParam = juce::AudioParameterChoice;
    using IntParam    = juce::AudioParameterInt;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<BoolParam>   (ids::retime, "Retime", true));
    layout.add (std::make_unique<FloatParam>  (ids::origbpm, "Original BPM",
                    juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f));
    layout.add (std::make_unique<ChoiceParam> (ids::bpmmode, "Target Tempo",
                    juce::StringArray { "Host", "Manual" }, 0));
    layout.add (std::make_unique<FloatParam>  (ids::targetbpm, "Manual BPM",
                    juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f));
    layout.add (std::make_unique<ChoiceParam> (ids::timediv, "Feel",
                    juce::StringArray { "half-time", "normal", "double-time" }, 1));

    layout.add (std::make_unique<BoolParam>   (ids::rekey, "Rekey", true));
    layout.add (std::make_unique<ChoiceParam> (ids::origkey, "Original Key", keyNames, 0));
    layout.add (std::make_unique<ChoiceParam> (ids::origmode, "Original Scale",
                    juce::StringArray { "major", "minor" }, 0));
    layout.add (std::make_unique<ChoiceParam> (ids::targetkey, "Target Key", keyNames, 0));
    layout.add (std::make_unique<ChoiceParam> (ids::targetmode, "Target Scale",
                    juce::StringArray { "major", "minor" }, 0));
    layout.add (std::make_unique<IntParam>    (ids::transpose, "Transpose", -12, 12, 0));
    layout.add (std::make_unique<FloatParam>  (ids::cents, "Fine Tune",
                    juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f));
    layout.add (std::make_unique<BoolParam>   (ids::formant, "Keep Vocal Character", true));

    layout.add (std::make_unique<BoolParam>   (ids::cleanup, "Cleanup", false));
    layout.add (std::make_unique<FloatParam>  (ids::breath, "Breath Reduction",
                    juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f));
    layout.add (std::make_unique<BoolParam>   (ids::depop, "De-Pop", true));

    layout.add (std::make_unique<FloatParam>  (ids::gain, "Gain",
                    juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<BoolParam>   (ids::leadin, "Keep Lead-In", true));
    layout.add (std::make_unique<BoolParam>   (ids::hostsync, "Play With Host", true));
    layout.add (std::make_unique<IntParam>    (ids::startbar, "Start Bar", 1, 999, 1));

    return layout;
}

bool K4VoxFitProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    return in == out && (out == juce::AudioChannelSet::mono()
                         || out == juce::AudioChannelSet::stereo());
}

void K4VoxFitProcessor::prepareToPlay (double sampleRate, int)
{
    const bool changed = std::abs (currentSampleRate.load() - sampleRate) > 0.01;
    currentSampleRate = sampleRate;
    if (changed && hasFile())
        markDirty();
}

// ---------------------------------------------------------------- rendering

void K4VoxFitProcessor::parameterChanged (const juce::String&, float)
{
    markDirty();
}

void K4VoxFitProcessor::markDirty()
{
    lastChangeMs = juce::Time::getMillisecondCounter();
    dirty = true;
    notify();
}

double K4VoxFitProcessor::effectiveTargetBpm() const
{
    const double bpm = prm.bpmmode->load() < 0.5f ? hostBpm.load()
                                                  : (double) prm.targetbpm->load();
    // Feel: fit at half or double the project tempo (140 project, 70 vocal).
    const double mult = prm.timediv->load() < 0.5f ? 0.5
                      : prm.timediv->load() > 1.5f ? 2.0 : 1.0;
    return juce::jlimit (20.0, 999.0, bpm * mult);
}

engine::Settings K4VoxFitProcessor::snapshotSettings() const
{
    engine::Settings s;
    s.sampleRate = currentSampleRate.load();
    s.retime     = prm.retime->load() > 0.5f;
    s.origBpm    = (double) prm.origbpm->load();
    s.targetBpm  = effectiveTargetBpm();

    double semis = (double) prm.transpose->load() + (double) prm.cents->load() / 100.0;
    if (prm.rekey->load() > 0.5f)
        semis += engine::keyShiftSemitones ((int) prm.origkey->load(),
                                            prm.origmode->load() > 0.5f,
                                            (int) prm.targetkey->load(),
                                            prm.targetmode->load() > 0.5f);
    s.semitones       = semis;
    s.formantPreserve = prm.formant->load() > 0.5f;

    s.cleanupOn            = prm.cleanup->load() > 0.5f;
    s.cleanup.breathAmount = prm.breath->load() / 100.0f;
    s.cleanup.depop        = prm.depop->load() > 0.5f;

    s.leadIn = prm.leadin->load() > 0.5f;
    s.gainDb = 0.0f;   // output gain is applied live at playback/export
    return s;
}

void K4VoxFitProcessor::run()
{
    while (! threadShouldExit())
    {
        wait (100);

        // Decode any freshly requested file first, off the message thread.
        juce::File toLoad;
        juce::int64 dbOverride = -1;
        {
            const juce::ScopedLock ll (loadLock);
            if (loadRequested)
            {
                toLoad        = pendingFile;
                dbOverride    = pendingDownbeat;
                loadRequested = false;
            }
        }
        if (toLoad != juce::File())
            performLoad (toLoad, dbOverride);

        if (! dirty)
            continue;
        if (juce::Time::getMillisecondCounter() - lastChangeMs.load() < debounceMs)
            continue;
        dirty = false;

        juce::AudioBuffer<float> src;
        double srcRate = 44100.0;
        {
            const juce::ScopedLock sl (originalLock);
            if (originalBuffer.getNumSamples() == 0)
            {
                renderState = RenderState::noFile;
                continue;
            }
            src     = originalBuffer;
            srcRate = originalRate;
        }

        renderState = RenderState::rendering;
        sendChangeMessage();

        auto s = snapshotSettings();
        auto input = engine::resample (src, srcRate, s.sampleRate);
        s.downbeatSample = (int) std::lround (downbeatSample.load()
                                              * s.sampleRate / srcRate);

        auto res = std::make_shared<const engine::Result> (engine::render (input, s));
        if (threadShouldExit())
            return;

        {
            const juce::SpinLock::ScopedLockType l (resultLock);
            result = res;
        }
        renderedBpm    = s.targetBpm;
        breathsRemoved = res->cleanupReport.breathSegments;
        popsRemoved    = res->cleanupReport.popSegments;
        renderState    = RenderState::ready;
        sendChangeMessage();
    }
}

std::shared_ptr<const engine::Result> K4VoxFitProcessor::grabResult() const
{
    const juce::SpinLock::ScopedTryLockType l (resultLock);
    return l.isLocked() ? result : nullptr;
}

// ---------------------------------------------------------------- audio

void K4VoxFitProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    bool hostPlaying = false;
    double ppq = 0.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
                hostBpm = *bpm;
            if (auto p = pos->getPpqPosition())
                ppq = *p;
            hostPlaying = pos->getIsPlaying();
        }
    }

    // Following the host tempo: re-render when the effective target moves.
    // (Compared post-feel-multiplier, so half-time at 140 settles at 70.)
    if (renderState.load() == RenderState::ready
        && std::abs (effectiveTargetBpm() - renderedBpm.load()) > 0.01)
        markDirty();

    auto res = grabResult();
    juce::int64 uiPos = -1;

    if (res != nullptr && res->audio.getNumSamples() > 0)
    {
        const auto& a  = res->audio;
        const auto len = (juce::int64) a.getNumSamples();
        const int block = buffer.getNumSamples();
        const float g = juce::Decibels::decibelsToGain (prm.gain->load());

        auto addRegion = [&] (juce::int64 outStart)
        {
            const auto first = juce::jmax (outStart, (juce::int64) 0);
            const auto last  = juce::jmin (outStart + block, len);
            if (last <= first)
                return;
            const int destOff = (int) (first - outStart);
            const int n       = (int) (last - first);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.addFrom (ch, destOff, a,
                                juce::jmin (ch, a.getNumChannels() - 1),
                                (int) first, n, g);
        };

        if (auto pv = previewPos.load(); pv >= 0)
        {
            addRegion (pv);
            uiPos = pv;
            const auto next = pv + block >= len ? (juce::int64) -1 : pv + block;
            previewPos.compare_exchange_strong (pv, next);   // lose to a UI stop
        }
        else if (prm.hostsync->load() > 0.5f && hostPlaying)
        {
            // ppq -> samples through the HOST tempo (real time): the render is
            // already at its own grid tempo, which may be half/double the host's.
            const double spq = currentSampleRate.load() * 60.0
                               / juce::jlimit (20.0, 999.0, hostBpm.load());
            const double startPpq = ((double) prm.startbar->load() - 1.0) * 4.0;
            const auto outPos = (juce::int64) std::llround ((ppq - startPpq) * spq)
                                + res->downbeatOffset;
            addRegion (outPos);
            if (outPos >= -block && outPos < len)
                uiPos = outPos;
        }
    }

    playbackOutPos = uiPos;
}

// ---------------------------------------------------------------- file / downbeat

void K4VoxFitProcessor::loadFileAsync (const juce::File& file, juce::int64 downbeatOverride)
{
    {
        const juce::ScopedLock ll (loadLock);
        pendingFile     = file;
        pendingDownbeat = downbeatOverride;
        loadRequested   = true;
        lastLoadError.clear();
    }
    renderState = RenderState::loading;
    notify();
    sendChangeMessage();
}

void K4VoxFitProcessor::performLoad (const juce::File& file, juce::int64 downbeatOverride)
{
    auto fail = [this] (const juce::String& why)
    {
        {
            const juce::ScopedLock ll (loadLock);
            lastLoadError = why;
        }
        renderState = hasFile() ? RenderState::ready : RenderState::noFile;
        sendChangeMessage();
    };

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
        return fail ("Couldn't read " + file.getFileName());
    if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60.0 * 15.0))
        return fail ("File is longer than 15 minutes");
    if (reader->lengthInSamples < 16)
        return fail ("File is empty");

    juce::AudioBuffer<float> tmp ((int) reader->numChannels,
                                  (int) reader->lengthInSamples);
    reader->read (&tmp, 0, tmp.getNumSamples(), 0, true, true);

    // Auto-guess beat 1 unless a saved session brought its own.
    juce::int64 downbeat = downbeatOverride;
    if (downbeat < 0)
    {
        downbeat = 0;
        for (int i = 0; i < tmp.getNumSamples(); ++i)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
                peak = juce::jmax (peak, std::abs (tmp.getSample (ch, i)));
            if (peak > 0.02f)   // ~-34 dB: first thing that sounds on purpose
            {
                downbeat = juce::jmax (0, i - (int) (reader->sampleRate * 0.005));
                break;
            }
        }
    }

    {
        const juce::ScopedLock sl (originalLock);
        originalBuffer = std::move (tmp);
        originalRate   = reader->sampleRate;
        loadedFile     = file;
    }
    fileLength     = reader->lengthInSamples;
    downbeatSample = juce::jlimit ((juce::int64) 0, fileLength.load(), downbeat);

    markDirty();
    sendChangeMessage();
}

juce::File K4VoxFitProcessor::getLoadedFile() const
{
    const juce::ScopedLock sl (originalLock);
    return loadedFile;
}

double K4VoxFitProcessor::getFileSeconds() const
{
    const juce::ScopedLock sl (originalLock);
    return fileLength.load() / originalRate;
}

double K4VoxFitProcessor::getDownbeatSeconds() const
{
    const juce::ScopedLock sl (originalLock);
    return downbeatSample.load() / originalRate;
}

void K4VoxFitProcessor::setDownbeatSeconds (double seconds)
{
    double rate;
    {
        const juce::ScopedLock sl (originalLock);
        rate = originalRate;
    }
    downbeatSample = juce::jlimit ((juce::int64) 0, fileLength.load(),
                                   (juce::int64) std::llround (seconds * rate));
    markDirty();
    sendChangeMessage();
}

void K4VoxFitProcessor::autoDetectDownbeat()
{
    juce::int64 found = 0;
    {
        const juce::ScopedLock sl (originalLock);
        const int n = originalBuffer.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < originalBuffer.getNumChannels(); ++ch)
                peak = juce::jmax (peak, std::abs (originalBuffer.getSample (ch, i)));
            if (peak > 0.02f)   // ~-34 dB: first thing that sounds on purpose
            {
                found = juce::jmax (0, i - (int) (originalRate * 0.005));
                break;
            }
        }
    }
    downbeatSample = found;
    markDirty();
    sendChangeMessage();
}

// ---------------------------------------------------------------- preview

void K4VoxFitProcessor::startPreview()
{
    if (grabResult() != nullptr)
        previewPos = 0;
}

void K4VoxFitProcessor::stopPreview()
{
    previewPos = -1;
}

double K4VoxFitProcessor::getPlaybackSeconds() const
{
    const auto outPos = playbackOutPos.load();
    if (outPos < 0)
        return -1.0;
    auto res = grabResult();
    if (res == nullptr)
        return -1.0;
    const double stretchedIdx = (double) outPos + res->stretchedStart;
    return stretchedIdx / res->stretchFactor / currentSampleRate.load();
}

// ---------------------------------------------------------------- status / export

juce::String K4VoxFitProcessor::getStatusText() const
{
    {
        const juce::ScopedLock ll (loadLock);
        if (lastLoadError.isNotEmpty())
            return lastLoadError;
    }

    switch (renderState.load())
    {
        case RenderState::noFile:    return "Drop a vocal on the waveform, or hit Load";
        case RenderState::loading:   return "Loading" + juce::String ("...");
        case RenderState::rendering: return "Fitting" + juce::String ("...");
        case RenderState::ready:     break;
    }

    auto res = grabResult();
    if (res == nullptr)
        return {};

    const double spb  = currentSampleRate.load() * 60.0 / res->gridBpm;
    const double bars = res->audio.getNumSamples() / (spb * 4.0);
    juce::String text = "Fitted: " + juce::String (bars, 1) + " bars at "
                      + juce::String (res->gridBpm, 1) + " BPM";
    if (prm.cleanup->load() > 0.5f)
        text << "  |  " << breathsRemoved.load() << " breaths, "
             << popsRemoved.load() << " pops tamed";
    return text;
}

bool K4VoxFitProcessor::writeProcessedWav (const juce::File& dest)
{
    auto res = grabResult();
    if (res == nullptr || res->audio.getNumSamples() == 0)
        return false;

    juce::AudioBuffer<float> out (res->audio);
    out.applyGain (juce::Decibels::decibelsToGain (prm.gain->load()));

    dest.deleteFile();
    auto stream = dest.createOutputStream();
    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.get(), currentSampleRate.load(),
                             (unsigned int) out.getNumChannels(), 24, {}, 0));
    if (writer == nullptr)
        return false;
    stream.release();   // writer owns it now

    return writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
}

juce::File K4VoxFitProcessor::createDragExportFile()
{
    if (! hasFile())
        return {};
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("k4VoxFit");
    dir.createDirectory();
    auto dest = dir.getChildFile (loadedFile.getFileNameWithoutExtension()
                                  + " [fitted].wav");
    return writeProcessedWav (dest) ? dest : juce::File();
}

// ---------------------------------------------------------------- state

void K4VoxFitProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // File path and downbeat are materialised here from the live values, so
    // nothing but the message thread ever touches the ValueTree properties.
    auto state = apvts.copyState();
    state.setProperty ("filePath", getLoadedFile().getFullPathName(), nullptr);
    state.setProperty ("downbeat", downbeatSample.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void K4VoxFitProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    const juce::String path = apvts.state.getProperty ("filePath", {});
    const juce::int64 savedDownbeat = apvts.state.getProperty ("downbeat", 0);
    if (path.isNotEmpty())
    {
        const juce::File file (path);
        if (file.existsAsFile())
            loadFileAsync (file, savedDownbeat);   // saved beat 1 wins over auto-detect
    }
    markDirty();
    sendChangeMessage();
}

juce::AudioProcessorEditor* K4VoxFitProcessor::createEditor()
{
    return new K4VoxFitEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new K4VoxFitProcessor();
}
