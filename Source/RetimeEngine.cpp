#include "RetimeEngine.h"
#include "signalsmith-stretch/signalsmith-stretch.h"

namespace engine
{

double keyShiftSemitones (int origKey, bool origMinor, int targetKey, bool targetMinor)
{
    const int from = origMinor   ? (origKey   + 3) % 12 : origKey;    // relative major
    const int to   = targetMinor ? (targetKey + 3) % 12 : targetKey;
    return (double) (((to - from) % 12 + 18) % 12 - 6);
}

juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& input,
                                   double inputRate, double outputRate)
{
    const int inLen = input.getNumSamples();
    if (inLen == 0 || std::abs (inputRate - outputRate) < 0.01)
        return input;

    const double speed = inputRate / outputRate;
    const int outLen = (int) std::lround (inLen / speed);
    juce::AudioBuffer<float> out (input.getNumChannels(), outLen);

    for (int ch = 0; ch < input.getNumChannels(); ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.process (speed, input.getReadPointer (ch),
                        out.getWritePointer (ch), outLen, inLen, 0);
    }
    return out;
}

namespace
{
    // Exact-length offline stretch/shift, per the library's seek/flush recipe:
    // the first outputLatency() samples of output are pre-roll and dropped.
    juce::AudioBuffer<float> stretchAndShift (const juce::AudioBuffer<float>& in,
                                              double sampleRate, double factor,
                                              double semitones, bool formantPreserve)
    {
        const int channels = in.getNumChannels();
        const int n = in.getNumSamples();
        const int outLen = juce::jmax (1, (int) std::lround (n * factor));

        signalsmith::stretch::SignalsmithStretch<float> st;
        st.presetDefault (channels, (float) sampleRate);
        st.setTransposeSemitones ((float) semitones);
        if (formantPreserve)
        {
            st.setFormantSemitones (0.0f, true);
            st.setFormantBase (220.0f / (float) sampleRate); // vocal mid-register
        }

        const int iLat = st.inputLatency();
        const int oLat = st.outputLatency();

        // Prime with the first inputLatency() samples so processing time
        // starts at the beginning of the file.
        juce::AudioBuffer<float> seekBuf (channels, iLat);
        seekBuf.clear();
        for (int ch = 0; ch < channels; ++ch)
            seekBuf.copyFrom (ch, 0, in, ch, 0, juce::jmin (iLat, n));
        st.seek (seekBuf.getArrayOfReadPointers(), iLat, 1.0 / juce::jmax (0.01, factor));

        // Remaining input plus inputLatency() of silence pushes the
        // processing time exactly to the end of the file.
        const int restLen = juce::jmax (0, n - iLat);
        juce::AudioBuffer<float> ext (channels, restLen + iLat);
        ext.clear();
        for (int ch = 0; ch < channels; ++ch)
            if (restLen > 0)
                ext.copyFrom (ch, 0, in, ch, iLat, restLen);

        juce::AudioBuffer<float> full (channels, outLen + oLat);
        full.clear();
        st.process (ext.getArrayOfReadPointers(), ext.getNumSamples(),
                    full.getArrayOfWritePointers(), outLen);

        juce::AudioBuffer<float> tail (channels, oLat);
        tail.clear();
        st.flush (tail.getArrayOfWritePointers(), oLat);
        for (int ch = 0; ch < channels; ++ch)
            full.copyFrom (ch, outLen, tail, ch, 0, oLat);

        // Drop the pre-roll.
        juce::AudioBuffer<float> out (channels, outLen);
        for (int ch = 0; ch < channels; ++ch)
            out.copyFrom (ch, 0, full, ch, oLat, outLen);
        return out;
    }
}

Result render (const juce::AudioBuffer<float>& input, const Settings& s)
{
    Result r;
    if (input.getNumSamples() == 0 || input.getNumChannels() == 0)
        return r;

    juce::AudioBuffer<float> work (input);

    if (s.cleanupOn)
        r.cleanupReport = vocal::cleanup (work, s.sampleRate, s.cleanup);

    const double factor = s.retime ? s.origBpm / juce::jmax (1.0, s.targetBpm) : 1.0;
    r.stretchFactor = factor;
    r.gridBpm = s.retime ? s.targetBpm : s.origBpm;

    const bool needStretch = std::abs (factor - 1.0) > 1.0e-6
                          || std::abs (s.semitones) > 1.0e-3;
    juce::AudioBuffer<float> stretched = needStretch
        ? stretchAndShift (work, s.sampleRate, factor, s.semitones, s.formantPreserve)
        : std::move (work);

    const int channels = stretched.getNumChannels();
    const int downbeat = juce::jlimit (0, stretched.getNumSamples(),
                                       (int) std::lround (s.downbeatSample * factor));

    if (! s.leadIn)
    {
        // Start the output exactly on the downbeat; the pickup is dropped.
        const int len = stretched.getNumSamples() - downbeat;
        r.audio.setSize (channels, juce::jmax (1, len));
        r.audio.clear();
        for (int ch = 0; ch < channels; ++ch)
            r.audio.copyFrom (ch, 0, stretched, ch, downbeat, len);
        r.downbeatOffset = 0;
        r.stretchedStart = downbeat;
    }
    else if (downbeat == 0)
    {
        r.audio = std::move (stretched);
        r.downbeatOffset = 0;
        r.stretchedStart = 0;
    }
    else
    {
        // Keep the pickup, padded with silence to a whole number of bars so
        // the file can be dropped on a bar line ahead of the downbeat.
        const double samplesPerBeat = s.sampleRate * 60.0 / juce::jmax (1.0, r.gridBpm);
        const double pickupBeats = downbeat / samplesPerBeat;
        const int barBeats = juce::jmax (1, s.beatsPerBar);
        const int preBeats = barBeats * (int) std::ceil (pickupBeats / barBeats - 1.0e-9);
        const int pad = juce::jmax (0, (int) std::lround (preBeats * samplesPerBeat) - downbeat);

        r.audio.setSize (channels, pad + stretched.getNumSamples());
        r.audio.clear();
        for (int ch = 0; ch < channels; ++ch)
            r.audio.copyFrom (ch, pad, stretched, ch, 0, stretched.getNumSamples());
        r.downbeatOffset = pad + downbeat;
        r.stretchedStart = -pad;
    }

    if (std::abs (s.gainDb) > 0.01f)
        r.audio.applyGain (juce::Decibels::decibelsToGain (s.gainDb));

    return r;
}

} // namespace engine
