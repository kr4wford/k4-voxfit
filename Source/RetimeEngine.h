#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "VocalCleanup.h"

// Offline "fit this vocal" pipeline: cleanup -> stretch/shift -> align to the
// bar grid. Runs on a background thread; the processor plays the Result.
namespace engine
{
    struct Settings
    {
        double sampleRate = 48000.0;   // render rate (input must match)

        bool   retime    = true;
        double origBpm   = 120.0;      // tempo the file was performed at
        double targetBpm = 120.0;      // tempo to conform to

        double semitones = 0.0;        // total shift: key change + transpose + cents
        bool   formantPreserve = true;

        bool   cleanupOn = false;
        vocal::CleanupSettings cleanup;

        int    downbeatSample = 0;     // first downbeat, in input samples
        bool   leadIn = true;          // keep the pickup, padded to whole bars
        int    beatsPerBar = 4;
        float  gainDb = 0.0f;
    };

    struct Result
    {
        juce::AudioBuffer<float> audio;      // aligned output at Settings::sampleRate
        double stretchFactor  = 1.0;         // output length / input length
        int    downbeatOffset = 0;           // where the downbeat sits in audio
        int    stretchedStart = 0;           // audio[i] = stretched[i + stretchedStart]
        double gridBpm        = 120.0;       // tempo the output is on
        vocal::CleanupReport cleanupReport;
    };

    Result render (const juce::AudioBuffer<float>& input, const Settings& settings);

    // Smallest signed interval (in semitones, -6..+5) that moves the notes of
    // one key onto the notes of another. Minor keys are folded onto their
    // relative major first, so A minor -> C major is no shift at all.
    double keyShiftSemitones (int origKey, bool origMinor,
                              int targetKey, bool targetMinor);

    // Lagrange resampler used when the file rate differs from the host rate.
    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& input,
                                       double inputRate, double outputRate);
}
