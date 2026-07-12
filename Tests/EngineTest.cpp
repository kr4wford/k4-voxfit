// Console smoke test for the k4 VoxFit offline engine.
// Build: cmake --build build --target k4VoxFitTests

#include <juce_audio_basics/juce_audio_basics.h>
#include "../Source/RetimeEngine.h"
#include "../Source/VocalCleanup.h"

#include <cstdio>
#include <random>

namespace
{
    int failures = 0;

    void expect (bool ok, const char* name, const juce::String& detail = {})
    {
        std::printf ("%s  %s%s%s\n", ok ? "PASS" : "FAIL", name,
                     detail.isEmpty() ? "" : "  -- ", detail.toRawUTF8());
        if (! ok)
            ++failures;
    }

    juce::AudioBuffer<float> makeSine (double freq, double seconds, double rate,
                                       float amp = 0.5f)
    {
        juce::AudioBuffer<float> b (1, (int) std::lround (seconds * rate));
        auto* d = b.getWritePointer (0);
        for (int i = 0; i < b.getNumSamples(); ++i)
            d[i] = amp * (float) std::sin (juce::MathConstants<double>::twoPi
                                           * freq * i / rate);
        return b;
    }

    // Frequency estimate from rising zero-crossings over the middle half.
    double measureFreq (const juce::AudioBuffer<float>& b, double rate)
    {
        const int n = b.getNumSamples();
        const int start = n / 4, end = 3 * n / 4;
        const float* d = b.getReadPointer (0);
        int crossings = 0;
        for (int i = start + 1; i < end; ++i)
            if (d[i - 1] <= 0.0f && d[i] > 0.0f)
                ++crossings;
        return crossings / ((end - start) / rate);
    }

    double rmsOf (const juce::AudioBuffer<float>& b, int start, int len)
    {
        double acc = 0.0;
        const float* d = b.getReadPointer (0);
        for (int i = start; i < start + len; ++i)
            acc += (double) d[i] * d[i];
        return std::sqrt (acc / len);
    }
}

int main()
{
    constexpr double rate = 48000.0;

    // ---- key intervals take the shortest path ----
    expect (engine::keyShiftSemitones (0, false, 11, false) == -1.0, "C to B goes down 1");
    expect (engine::keyShiftSemitones (0, false, 6, false)  == -6.0, "C to F# is a tritone");
    expect (engine::keyShiftSemitones (9, false, 0, false)  ==  3.0, "A to C goes up 3");
    expect (engine::keyShiftSemitones (5, false, 5, false)  ==  0.0, "F to F stays put");
    expect (engine::keyShiftSemitones (9, true, 0, false)   ==  0.0, "Am to C: relative keys, no shift");
    expect (engine::keyShiftSemitones (9, true, 0, true)    ==  3.0, "Am to Cm goes up 3");
    expect (engine::keyShiftSemitones (2, false, 11, true)  ==  0.0, "D to Bm: relative keys, no shift");

    // ---- retime: 120 -> 150 BPM shortens a 2 s file to 1.6 s, same pitch ----
    {
        engine::Settings s;
        s.sampleRate = rate;
        s.retime = true;  s.origBpm = 120.0;  s.targetBpm = 150.0;
        s.semitones = 0.0;
        auto r = engine::render (makeSine (220.0, 2.0, rate), s);
        const double expectedLen = 2.0 * 120.0 / 150.0 * rate;
        expect (std::abs (r.audio.getNumSamples() - expectedLen) < expectedLen * 0.01,
                "retime length", juce::String (r.audio.getNumSamples()));
        const double f = measureFreq (r.audio, rate);
        expect (std::abs (f - 220.0) < 220.0 * 0.03,
                "retime keeps pitch", juce::String (f, 2) + " Hz");
    }

    // ---- rekey: +3 semitones, same length ----
    {
        engine::Settings s;
        s.sampleRate = rate;
        s.retime = false;
        s.semitones = 3.0;
        s.formantPreserve = false;
        auto r = engine::render (makeSine (220.0, 2.0, rate), s);
        expect (std::abs (r.audio.getNumSamples() - 2.0 * rate) < 2.0 * rate * 0.01,
                "rekey keeps length", juce::String (r.audio.getNumSamples()));
        const double f = measureFreq (r.audio, rate);
        const double target = 220.0 * std::pow (2.0, 3.0 / 12.0);
        expect (std::abs (f - target) < target * 0.03,
                "rekey shifts pitch", juce::String (f, 2) + " Hz vs "
                                          + juce::String (target, 2));
    }

    // ---- rekey with formant preservation still lands on pitch ----
    {
        engine::Settings s;
        s.sampleRate = rate;
        s.retime = false;
        s.semitones = -4.0;
        s.formantPreserve = true;
        auto r = engine::render (makeSine (330.0, 2.0, rate), s);
        const double f = measureFreq (r.audio, rate);
        const double target = 330.0 * std::pow (2.0, -4.0 / 12.0);
        expect (std::abs (f - target) < target * 0.04,
                "formant-preserving shift", juce::String (f, 2) + " Hz vs "
                                                + juce::String (target, 2));
    }

    // ---- breath cleanup: noise floors drop, the sung part survives ----
    {
        const int noiseLen = (int) (0.5 * rate);
        const int sineLen  = (int) (1.0 * rate);
        juce::AudioBuffer<float> b (1, 2 * noiseLen + sineLen);
        b.clear();
        std::mt19937 rng (42);
        std::uniform_real_distribution<float> dist (-0.02f, 0.02f);
        auto* d = b.getWritePointer (0);
        for (int i = 0; i < noiseLen; ++i)
            d[i] = dist (rng);
        for (int i = 0; i < sineLen; ++i)
            d[noiseLen + i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi
                                                       * 220.0 * i / rate);
        for (int i = 0; i < noiseLen; ++i)
            d[noiseLen + sineLen + i] = dist (rng);

        const double breathBefore = rmsOf (b, noiseLen / 4, noiseLen / 2);
        const double voiceBefore  = rmsOf (b, noiseLen + sineLen / 4, sineLen / 2);

        vocal::CleanupSettings cs;
        cs.breathAmount = 1.0f;
        cs.depop = false;
        const auto report = vocal::cleanup (b, rate, cs);

        const double breathAfter = rmsOf (b, noiseLen / 4, noiseLen / 2);
        const double voiceAfter  = rmsOf (b, noiseLen + sineLen / 4, sineLen / 2);

        expect (report.breathSegments >= 1, "breaths detected",
                juce::String (report.breathSegments) + " segments");
        expect (breathAfter < breathBefore * 0.25, "breaths attenuated >= 12 dB",
                juce::String (juce::Decibels::gainToDecibels (breathAfter / breathBefore), 1) + " dB");
        expect (std::abs (juce::Decibels::gainToDecibels (voiceAfter / voiceBefore)) < 1.0,
                "voice untouched",
                juce::String (juce::Decibels::gainToDecibels (voiceAfter / voiceBefore), 2) + " dB");
    }

    // ---- alignment: downbeat at 0.5 s / 120 BPM pads the pickup to one bar ----
    {
        engine::Settings s;
        s.sampleRate = rate;
        s.retime = true;  s.origBpm = 120.0;  s.targetBpm = 120.0;
        s.downbeatSample = (int) (0.5 * rate);   // one beat of pickup
        s.leadIn = true;
        auto r = engine::render (makeSine (220.0, 2.0, rate), s);
        const int oneBar = (int) (4 * 0.5 * rate);
        expect (std::abs (r.downbeatOffset - oneBar) <= 2,
                "lead-in pads to a whole bar", juce::String (r.downbeatOffset));
        expect (r.audio.getNumSamples() == oneBar - s.downbeatSample + (int) (2.0 * rate),
                "lead-in length", juce::String (r.audio.getNumSamples()));

        s.leadIn = false;
        auto r2 = engine::render (makeSine (220.0, 2.0, rate), s);
        expect (r2.downbeatOffset == 0 && r2.audio.getNumSamples()
                    == (int) (2.0 * rate) - s.downbeatSample,
                "no lead-in starts on the downbeat", juce::String (r2.audio.getNumSamples()));
    }

    std::printf (failures == 0 ? "\nAll tests passed.\n"
                               : "\n%d test(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}
