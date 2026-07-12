#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Offline breath / plosive reduction for a vocal take. Runs on the render
// thread before time-stretching, so detection sees the untouched recording.
namespace vocal
{
    struct CleanupSettings
    {
        float breathAmount = 0.5f;   // 0 = leave breaths, 1 = remove them
        bool  depop        = true;   // tame low-frequency plosive thumps
    };

    struct CleanupReport
    {
        int breathSegments = 0;
        int popSegments    = 0;
    };

    CleanupReport cleanup (juce::AudioBuffer<float>& buffer,
                           double sampleRate,
                           const CleanupSettings& settings);
}
