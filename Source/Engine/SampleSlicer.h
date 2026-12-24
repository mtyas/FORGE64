#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace f64 {

// Finds the hits in a drum loop. Returns where each one starts, as sample positions in order.
// The first entry is always 0. With more hits than maxSlices, the strongest ones win.
inline std::vector<int> findHits(const juce::AudioBuffer<float>& audio, double sampleRate, int maxSlices)
{
    std::vector<int> starts { 0 };
    const int hop = juce::jmax(16, juce::roundToInt(sampleRate * 0.004));
    const int frames = audio.getNumSamples() / hop;
    if (maxSlices < 2 || frames < 8)
        return starts;

    // Loudness in dB per 4 ms, once for everything and once for the high end, where hats and snares live
    std::vector<float> full((size_t) frames), high((size_t) frames);
    float previous = 0.f;
    for (int f = 0; f < frames; ++f)
    {
        double a = 0.0, b = 0.0;
        for (int i = f * hop; i < (f + 1) * hop; ++i)
        {
            float x = 0.f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
                x += audio.getSample(c, i);
            a += x * x;
            b += (x - previous) * (x - previous);
            previous = x;
        }
        full[(size_t) f] = 10.f * std::log10((float) (a / hop) + 1.0e-7f);
        high[(size_t) f] = 10.f * std::log10((float) (b / hop) + 1.0e-7f);
    }

    struct Hit { int frame; float strength; };
    std::vector<Hit> hits;
    const int back = 3, gap = juce::jmax(1, juce::roundToInt(0.045 * sampleRate / hop));
    const auto rise = [&](int f)
    {
        const auto from = [&](const std::vector<float>& level)
        {
            float before = 0.f;
            for (int k = 1; k <= back; ++k)
                before += level[(size_t) juce::jmax(0, f - k)] / (float) back;
            return level[(size_t) f] - before;
        };
        return juce::jmax(from(full), from(high));
    };
    const float loudest = *std::max_element(full.begin(), full.end());
    for (int f = 1; f < frames - 1; ++f)
    {
        const float r = rise(f);
        if (r < 6.f || full[(size_t) f] < loudest - 45.f || r < rise(f - 1) || r < rise(f + 1))
            continue;
        if (! hits.empty() && f - hits.back().frame < gap)
        {
            if (r > hits.back().strength) hits.back() = { f, r };
            continue;
        }
        hits.push_back({ f, r });
    }

    // A hit in the first 30 ms is the start of the loop itself
    hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.frame * hop < sampleRate * 0.03; }), hits.end());
    if ((int) hits.size() > maxSlices - 1)
    {
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.strength > b.strength; });
        hits.resize((size_t) (maxSlices - 1));
        std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.frame < b.frame; });
    }

    // Cut just before the hit, at the quietest sample of the 8 ms around it
    for (const auto& h : hits)
    {
        const int to = h.frame * hop, from = juce::jmax(starts.back() + 1, to - 2 * hop);
        int best = to;
        float quietest = 1.0e9f;
        for (int i = to; i >= from; --i)
        {
            float level = 0.f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
                level += std::abs(audio.getSample(c, i));
            if (level < quietest) { quietest = level; best = i; }
        }
        starts.push_back(best);
    }
    return starts;
}

} // namespace f64
