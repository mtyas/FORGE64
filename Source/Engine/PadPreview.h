#pragma once
#include <JuceHeader.h>
#include "PadGrid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <memory>
#include <vector>

namespace f64 {

class Forge64Processor;
class ModMatrix;

// What the pads look like before anybody has played them. A thread of its own plays each pad once, silently, through the
// same voices, script, modulations and effects as the real one, and keeps the outline. It does so again whenever the sound changes.
class PadPreview : private juce::Thread
{
public:
    using Shape = std::array<float, PadRuntime::kShapeBins>;

    // The heights to draw, 0..1. A loud pad fills its picture and only a quiet one stays lower, so that the shape is always seen
    static Shape heights(const Shape& s)
    {
        const float scale = 1.f / std::max(0.4f, *std::max_element(s.begin(), s.end()));
        Shape h {};
        for (size_t i = 0; i < s.size(); ++i)
            h[i] = std::pow(std::max(0.f, s[i] * scale), 0.75f);
        return h;
    }

    explicit PadPreview(Forge64Processor& p);
    ~PadPreview() override;

    // All on the message thread.
    // Looks whether the pad has changed. The number that it returns differs when there is something else to draw.
    int follow(int pad);
    // The pad's last hit or, if its sound has changed since or it has not been played, how a hit would look. False: not known yet.
    bool get(int pad, Shape& out);
    // Waits until these pads are known, for tests and pictures.
    bool finish(int firstPad, int numPads, int milliseconds = 20000);

private:
    struct Job
    {
        int pad = 0;
        double sampleRate = 48000.0, tempo = 120.0;
        juce::String script;
        std::array<float, kNumPadParams> values {};
        std::unique_ptr<ModMatrix> mods; // its own copy, or none if nothing is modulated
    };
    struct Known
    {
        // Message thread
        uint64_t asked = 0, played = 0;
        int64_t stamp = 0;
        uint32_t playedAt = 0, askedAt = 0;
        bool wasPlayed = false, real = false;
        // Shared
        std::array<std::atomic<float>, PadRuntime::kShapeBins> shape {};
        std::atomic<bool> waiting { false };
        std::atomic<int> serial { 0 }; // 0 = nothing yet
    };

    void run() override;
    void render(Job& job);
    uint64_t fingerprint(int pad) const;

    Forge64Processor& proc;
    std::array<Known, kNumPads> known;
    juce::CriticalSection queueLock;
    std::vector<std::unique_ptr<Job>> queue;
    struct Studio; // the voices, script engine and effects that it plays with
    std::unique_ptr<Studio> studio;
};

} // namespace f64
