#pragma once

#include "MidiCapture.h"
#include <algorithm>

/** Always remembers the sound that was last played, so the last bars can be kept as audio.
    The audio thread writes without locks or allocations; the window reads. */
class AudioCapture
{
public:
    /** Not while audio runs. 50 seconds are 16 bars at 77 BPM or faster */
    void prepare(double newSampleRate, double seconds = 50.0)
    {
        const juce::ScopedLock sl(sizeLock);
        sampleRate = newSampleRate;
        const auto size = static_cast<size_t>(juce::jmax(1.0, newSampleRate * seconds));
        if (size != left.size())
        {
            left.assign(size, 0.0f);
            right.assign(size, 0.0f);
        }
        written.store(0);
        lastBar.store(-1);
        playedTo.store(0);
        started = false;
    }

    /** Audio thread, once per block. ppq is the position in quarter notes, while it is playing */
    void record(const float* l, const float* r, int numSamples, double bpm, double beatsPerBar, bool isPlaying, double ppq) noexcept
    {
        const auto size = static_cast<juce::int64>(left.size());
        if (size == 0 || numSamples <= 0)
            return;

        const auto start = written.load(std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
        {
            const auto index = static_cast<size_t>((start + i) % size);
            left[index] = l[i];
            right[index] = r[i];
        }
        written.store(start + numSamples, std::memory_order_release);

        if (!isPlaying || bpm <= 0.0 || beatsPerBar <= 0.0)
        {
            started = false;
            return;
        }
        const double barLength = sampleRate * 60.0 / bpm * beatsPerBar;
        const double bar = ppq / beatsPerBar;
        const double line = started ? std::ceil(bar - 1.0e-6) : std::floor(bar + 1.0e-6);
        const double offset = (line - bar) * barLength;
        if (offset < numSamples)
            lastBar.store(start + static_cast<juce::int64>(std::llround(offset)), std::memory_order_relaxed);
        started = true;
        samplesPerBar.store(barLength, std::memory_order_relaxed);
        playedTo.store(start + numSamples, std::memory_order_relaxed);
    }

    struct Clip { std::vector<float> left, right; double sampleRate = 0.0; };

    /** The last whole bars that were played. After playing stops, a last bar that was more than half played counts */
    Clip getLastBars(int bars) const
    {
        const juce::ScopedLock sl(sizeLock);
        Clip clip;
        clip.sampleRate = sampleRate;
        const auto size = static_cast<juce::int64>(left.size());
        const double barLength = samplesPerBar.load(std::memory_order_relaxed);
        auto end = lastBar.load(std::memory_order_relaxed);
        if (size == 0 || end < 0 || barLength <= 0.0)
            return clip;

        const auto now = written.load(std::memory_order_acquire);
        const bool stopped = now > playedTo.load(std::memory_order_relaxed);
        if ((stopped && static_cast<double>(playedTo.load() - end) > barLength * 0.5) || static_cast<double>(end) < barLength * 0.5)
            end += static_cast<juce::int64>(std::llround(barLength));
        const auto length = static_cast<juce::int64>(std::llround(barLength * bars));
        const auto begin = end - length;
        const auto oldest = std::max<juce::int64>(0, now - size + static_cast<juce::int64>(sampleRate * 0.25));

        clip.left.assign(static_cast<size_t>(length), 0.0f);
        clip.right.assign(static_cast<size_t>(length), 0.0f);
        bool any = false;
        for (auto i = juce::jmax(begin, oldest); i < juce::jmin(end, now); ++i)
        {
            const auto from = static_cast<size_t>(i % size), to = static_cast<size_t>(i - begin);
            clip.left[to] = left[from];
            clip.right[to] = right[from];
            any = any || std::abs(left[from]) > 1.0e-5f || std::abs(right[from]) > 1.0e-5f;
        }
        if (!any)
            clip.left.clear();
        return clip;
    }

    /** 24-bit stereo WAV */
    static bool writeFile(const Clip& clip, const juce::File& file)
    {
        const auto frames = clip.left.size();
        juce::MemoryOutputStream data;
        const auto rate = juce::roundToInt(clip.sampleRate);
        const auto bytes = static_cast<int>(frames * 6);
        data.write("RIFF", 4); data.writeInt(36 + bytes);
        data.write("WAVEfmt ", 8); data.writeInt(16);
        data.writeShort(1); data.writeShort(2);
        data.writeInt(rate); data.writeInt(rate * 6);
        data.writeShort(6); data.writeShort(24);
        data.write("data", 4); data.writeInt(bytes);
        for (size_t i = 0; i < frames; ++i)
            for (const float value : { clip.left[i], clip.right[i] })
            {
                const int sample = juce::roundToInt(juce::jlimit(-1.0f, 1.0f, value) * 8388607.0f);
                const char packed[3] { static_cast<char>(sample), static_cast<char>(sample >> 8), static_cast<char>(sample >> 16) };
                data.write(packed, 3);
            }
        return file.replaceWithData(data.getData(), data.getDataSize());
    }

private:
    juce::CriticalSection sizeLock; // the window and prepare() only, never the audio thread
    std::vector<float> left, right;
    double sampleRate = 44100.0;
    std::atomic<juce::int64> written { 0 }, lastBar { -1 }, playedTo { 0 };
    std::atomic<double> samplesPerBar { 0.0 };
    bool started = false;
};

class AudioDragTile : public CaptureDragTile
{
public:
    AudioDragTile(const juce::String& nameForFiles, const AudioCapture& source)
        : CaptureDragTile("AUDIO", ".wav", nameForFiles, [&source](int bars) -> Writer
          {
              auto clip = std::make_shared<const AudioCapture::Clip>(source.getLastBars(bars));
              if (clip->left.empty()) return {};
              return [clip](const juce::File& file) { return AudioCapture::writeFile(*clip, file); };
          }) {}
};
