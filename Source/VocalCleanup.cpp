#include "VocalCleanup.h"
#include <cmath>
#include <vector>
#include <algorithm>

namespace vocal
{

namespace
{
    // Frame-level features on a mono mix of the buffer.
    struct Frames
    {
        int hop = 0, count = 0;
        std::vector<float> rms;    // full-band level
        std::vector<float> lfRms;  // < ~150 Hz level
        std::vector<float> zcr;    // zero crossings per sample, 0..1
        float voicedRef = 0.0f;    // level of confidently-sung material
    };

    Frames analyse (const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        Frames f;
        const int n = buffer.getNumSamples();
        f.hop   = juce::jmax (32, (int) std::lround (sampleRate * 0.010)); // 10 ms
        f.count = juce::jmax (1, n / f.hop);

        std::vector<float> mono ((size_t) n, 0.0f);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const float* src = buffer.getReadPointer (ch);
            const float scale = 1.0f / (float) buffer.getNumChannels();
            for (int i = 0; i < n; ++i)
                mono[(size_t) i] += src[i] * scale;
        }

        // Two cascaded one-poles ~150 Hz isolate plosive rumble.
        std::vector<float> low ((size_t) n, 0.0f);
        {
            const float k = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                             * 150.0f / (float) sampleRate);
            float s1 = 0.0f, s2 = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                s1 += k * (mono[(size_t) i] - s1);
                s2 += k * (s1 - s2);
                low[(size_t) i] = s2;
            }
        }

        f.rms.resize ((size_t) f.count);
        f.lfRms.resize ((size_t) f.count);
        f.zcr.resize ((size_t) f.count);

        for (int fr = 0; fr < f.count; ++fr)
        {
            const int start = fr * f.hop;
            const int len   = juce::jmin (f.hop, n - start);
            double acc = 0.0, lfAcc = 0.0;
            int crossings = 0;
            for (int i = 0; i < len; ++i)
            {
                const float s = mono[(size_t) (start + i)];
                acc   += (double) s * s;
                const float l = low[(size_t) (start + i)];
                lfAcc += (double) l * l;
                if (i > 0 && (s >= 0.0f) != (mono[(size_t) (start + i - 1)] >= 0.0f))
                    ++crossings;
            }
            f.rms[(size_t) fr]   = (float) std::sqrt (acc / juce::jmax (1, len));
            f.lfRms[(size_t) fr] = (float) std::sqrt (lfAcc / juce::jmax (1, len));
            f.zcr[(size_t) fr]   = (float) crossings / (float) juce::jmax (1, len);
        }

        // 90th-percentile frame level stands in for "how loud is the singing".
        std::vector<float> sorted = f.rms;
        std::sort (sorted.begin(), sorted.end());
        f.voicedRef = sorted[(size_t) juce::jlimit (0, f.count - 1,
                                                    (int) (0.9 * (f.count - 1)))];
        return f;
    }

    // Close short gaps, drop short runs, so the mask follows whole gestures
    // (a breath, a plosive) instead of flickering frame by frame.
    void tidyMask (std::vector<char>& mask, int maxGap, int minRun)
    {
        const int n = (int) mask.size();
        for (int i = 0; i < n; ++i)
        {
            if (mask[(size_t) i] || i == 0) continue;
            int j = i;
            while (j < n && ! mask[(size_t) j]) ++j;
            if (mask[(size_t) (i - 1)] && j < n && (j - i) <= maxGap)
                std::fill (mask.begin() + i, mask.begin() + j, (char) 1);
            i = j;
        }
        for (int i = 0; i < n; ++i)
        {
            if (! mask[(size_t) i]) continue;
            int j = i;
            while (j < n && mask[(size_t) j]) ++j;
            if ((j - i) < minRun)
                std::fill (mask.begin() + i, mask.begin() + j, (char) 0);
            i = j;
        }
    }

    int countRuns (const std::vector<char>& mask)
    {
        int runs = 0;
        for (size_t i = 0; i < mask.size(); ++i)
            if (mask[i] && (i == 0 || ! mask[i - 1]))
                ++runs;
        return runs;
    }

    // Per-sample 0..1 envelope from a frame mask, with raised-cosine edges.
    std::vector<float> maskEnvelope (const std::vector<char>& mask, int hop,
                                     int numSamples, double sampleRate)
    {
        std::vector<float> env ((size_t) numSamples, 0.0f);
        for (int fr = 0; fr < (int) mask.size(); ++fr)
            if (mask[(size_t) fr])
                for (int i = fr * hop; i < juce::jmin (numSamples, (fr + 1) * hop); ++i)
                    env[(size_t) i] = 1.0f;

        const int fade = juce::jmax (8, (int) std::lround (sampleRate * 0.015));
        std::vector<float> smooth = env;
        for (int i = 0; i < numSamples; ++i)
        {
            const bool rising  = i + 1 < numSamples && env[(size_t) i] < env[(size_t) (i + 1)];
            const bool falling = i + 1 < numSamples && env[(size_t) i] > env[(size_t) (i + 1)];
            if (rising)
                for (int k = 0; k < fade; ++k)
                {
                    const int idx = i - k;
                    if (idx < 0) break;
                    const float ramp = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi
                                                               * (float) (fade - k) / (float) fade);
                    smooth[(size_t) idx] = juce::jmax (smooth[(size_t) idx], ramp);
                }
            else if (falling)
                for (int k = 1; k <= fade; ++k)
                {
                    const int idx = i + k;
                    if (idx >= numSamples) break;
                    const float ramp = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi
                                                               * (float) (fade - k) / (float) fade);
                    smooth[(size_t) idx] = juce::jmax (smooth[(size_t) idx], ramp);
                }
        }
        return smooth;
    }
}

CleanupReport cleanup (juce::AudioBuffer<float>& buffer, double sampleRate,
                       const CleanupSettings& settings)
{
    CleanupReport report;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() == 0)
        return report;

    const Frames f = analyse (buffer, sampleRate);
    const float silenceFloor = juce::Decibels::decibelsToGain (-70.0f);
    const float breathCeil   = f.voicedRef * juce::Decibels::decibelsToGain (-16.0f);

    // Breaths: clearly quieter than singing, noisy (high zero-crossing rate).
    if (settings.breathAmount > 0.001f)
    {
        std::vector<char> mask ((size_t) f.count, 0);
        for (int fr = 0; fr < f.count; ++fr)
            mask[(size_t) fr] = (f.rms[(size_t) fr] > silenceFloor
                                 && f.rms[(size_t) fr] < breathCeil
                                 && f.zcr[(size_t) fr] > 0.16f) ? 1 : 0;
        tidyMask (mask, 2, 4);
        report.breathSegments = countRuns (mask);

        if (report.breathSegments > 0)
        {
            const auto env = maskEnvelope (mask, f.hop, n, sampleRate);
            const float cutGain = juce::Decibels::decibelsToGain (-45.0f * settings.breathAmount);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                float* d = buffer.getWritePointer (ch);
                for (int i = 0; i < n; ++i)
                    d[i] *= 1.0f + env[(size_t) i] * (cutGain - 1.0f);
            }
        }
    }

    // Plosives: audible frames dominated by sub-150 Hz thump, not noise-like.
    if (settings.depop)
    {
        std::vector<char> mask ((size_t) f.count, 0);
        for (int fr = 0; fr < f.count; ++fr)
            mask[(size_t) fr] = (f.rms[(size_t) fr] > f.voicedRef * 0.1f
                                 && f.lfRms[(size_t) fr] > 0.6f * f.rms[(size_t) fr]
                                 && f.zcr[(size_t) fr] < 0.05f) ? 1 : 0;
        tidyMask (mask, 1, 2);
        report.popSegments = countRuns (mask);

        if (report.popSegments > 0)
        {
            const auto env = maskEnvelope (mask, f.hop, n, sampleRate);
            // Crossfade towards a 150 Hz-highpassed copy inside pop regions.
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                juce::IIRFilter hp;
                hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 150.0, 0.707));
                std::vector<float> filtered ((size_t) n);
                const float* s = buffer.getReadPointer (ch);
                std::copy (s, s + n, filtered.begin());
                hp.processSamples (filtered.data(), n);

                float* d = buffer.getWritePointer (ch);
                for (int i = 0; i < n; ++i)
                    d[i] += env[(size_t) i] * (filtered[(size_t) i] - d[i]);
            }
        }
    }

    return report;
}

} // namespace vocal
