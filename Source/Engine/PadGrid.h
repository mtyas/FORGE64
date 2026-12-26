#pragma once
#include <JuceHeader.h>
#include "PadDefs.h"
#include "SampleManager.h"
#include "KitImport.h"
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace f64 {

constexpr int kMaxLayers = 16;
enum LayerMode { LAYER_VELOCITY = 0, LAYER_ROUND_ROBIN, LAYER_RANDOM };

// Keeps the loudest value of every stretch of a hit: the outline of its sound
struct ShapeFollower
{
    template <size_t bins>
    void restart(std::array<std::atomic<float>, bins>& shape)
    {
        bin = samples = 0;
        for (auto& s : shape) s.store(0.f, std::memory_order_relaxed);
    }
    template <size_t bins>
    void follow(std::array<std::atomic<float>, bins>& shape, const float* l, const float* r, int n, int samplesPerBin)
    {
        for (int i = 0; i < n && bin < (int) bins;)
        {
            const int run = std::min(n - i, samplesPerBin - samples);
            float peak = shape[(size_t) bin].load(std::memory_order_relaxed);
            for (int k = i; k < i + run; ++k)
                peak = std::max(peak, std::max(std::abs(l[k]), std::abs(r[k])));
            shape[(size_t) bin].store(peak, std::memory_order_relaxed);
            i += run;
            samples += run;
            if (samples >= samplesPerBin) { samples = 0; ++bin; }
        }
    }
    int bin = 1 << 20, samples = 0; // nothing to follow until the first hit
};

// Per-pad state that the audio thread touches lives here as atomics;
// everything persistent lives in the PADS ValueTree.
struct PadRuntime
{
    juce::CriticalSection lock;          // guards sample
    SampleManager::Ptr sample;
    std::vector<SampleManager::Ptr> layers;      // more samples for the same pad, after "sample"
    std::atomic<int>     layerMode { 0 };        // LayerMode
    unsigned             layerCounter = 0;       // these two: audio thread only
    uint32_t             layerRandom = 0x5EED64u;
    std::atomic<int64_t> lastHitStamp { 0 };
    std::atomic<float>   lastVel { 0.f };

    // The outline of the last hit, for the picture on the pad: loudest value of every 10 ms, as sent to the mixer
    static constexpr int kShapeBins = 64;
    std::array<std::atomic<float>, kShapeBins> shape {};
    std::atomic<bool>    shapeKnown { false };
    int64_t              shapeStamp = 0;         // the rest: the pad's render thread only
    ShapeFollower        shapeFollower;

    void followShape(const float* l, const float* r, int n, int samplesPerBin)
    {
        if (const auto stamp = lastHitStamp.load(std::memory_order_relaxed); stamp != shapeStamp)
        {
            shapeStamp = stamp;
            shapeFollower.restart(shape);
            shapeKnown.store(true, std::memory_order_relaxed);
        }
        shapeFollower.follow(shape, l, r, n, samplesPerBin);
    }
    std::atomic<int>     lastNote { 60 };
    std::atomic<bool>    scriptOn { false };
    std::atomic<float>   gainTrim { 1.f };
    std::atomic<bool>    isMuted  { false };
    std::atomic<int>     duckBy     { 0 };      // the pad (1..64) whose hits turn this one down, 0 = off
    std::atomic<float>   duckAmount { 0.75f };
    std::atomic<float>   duckRelease { 0.2f };  // seconds until it is back
    std::atomic<bool>    isSolo   { false };

    // Chromatic pads
    std::atomic<int>     bendRange { 0 };       // semitones that the pitch wheel bends, 0 = off
    std::atomic<bool>    mpe       { false };   // one MIDI channel per key: each note bends and swells on its own

    // Sampler boundaries & playback modes
    std::atomic<float>   sampleStart { 0.f };
    std::atomic<float>   sampleEnd   { 1.f };
    std::atomic<float>   loopStart   { 0.f };
    std::atomic<float>   loopEnd     { 1.f };
    std::atomic<bool>    loopOn      { false };
    std::atomic<bool>    reverseOn   { false };

    // Latched Parameter Locks (P-Locks from StepSequencer / MIDI)
    std::atomic<bool>     hasLocks     { false };
    std::atomic<uint64_t> lockMask     { 0 };
    std::atomic<bool>     isPLockPreviewActive { false };
    std::atomic<float>    latchedTune  { 0.f };
    std::atomic<float>   latchedDecay { 1.f };
    std::atomic<float>   latchedTone  { 0.5f };
    std::atomic<float>   latchedDrive { 0.f };
    std::atomic<float>   latchedSendA { 0.f };
    std::atomic<float>   latchedSendB { 0.f };
    std::atomic<float>   latchedLevel { 1.f };
    std::atomic<float>   latchedPan   { 0.f };
    std::atomic<float>   latchedP2    { 0.5f };
    std::atomic<float>   latchedP3    { 0.5f };
    std::atomic<float>   latchedP4    { 0.5f };
    std::atomic<float>   latchedP5    { 0.5f };
    std::atomic<float>   latchedModAmt { 1.0f };

    // Latched VCF Filter
    std::atomic<int>     latchedVcfType { 0 };
    std::atomic<float>   latchedVcfCut  { 20000.f };
    std::atomic<float>   latchedVcfRes  { 0.707f };
    std::atomic<float>   latchedVcfEnv  { 0.f };
    std::atomic<float>   latchedVcfDrive { 0.f };

    // Latched 3-Band Parametric EQ
    std::atomic<float>   latchedEqLF { 200.f };
    std::atomic<float>   latchedEqLG { 0.f };
    std::atomic<float>   latchedEqMF { 1000.f };
    std::atomic<float>   latchedEqMG { 0.f };
    std::atomic<float>   latchedEqHF { 8000.f };
    std::atomic<float>   latchedEqHG { 0.f };

    // Latched Dynamics Compressor
    std::atomic<float>   latchedCThr { 0.f };
    std::atomic<float>   latchedCRat { 1.f };
    std::atomic<float>   latchedCAtk { 5.f };
    std::atomic<float>   latchedCRel { 100.f };
    std::atomic<float>   latchedCMg  { 0.f };

    // Latched Dedicated Insert Multi-FX
    std::atomic<int>     latchedIfxType { 0 };
    std::atomic<float>   latchedIfx1 { 0.5f };
    std::atomic<float>   latchedIfx2 { 0.5f };
    std::atomic<float>   latchedIfx3 { 0.5f };
    std::atomic<float>   latchedIfx4 { 0.5f };

    // Latched Aux Sends C and D
    std::atomic<float>   latchedSendC { 0.f };
    std::atomic<float>   latchedSendD { 0.f };

    std::atomic<bool>    isNewTrigger { false };
};

struct DefaultPadPreset
{
    float tune    = 0.f;
    float decay   = 1.0f;
    float drive   = 0.f;
    float p1      = 0.5f;
    float p2      = 0.5f;
    float p3      = 0.5f;
    float p4      = 0.5f;
    float p5      = 0.5f;
    int   choke   = 0;
    int   vcfType = 0;
    float vcfCut  = 20000.f;
    float vcfRes  = 0.707f;
    float vcfEnv  = 0.f;
};

class PadGrid : private juce::ValueTree::Listener
{
public:
    PadGrid(juce::ValueTree padsTree, SampleManager& sm);
    ~PadGrid() override;

    static juce::ValueTree makeDefaultTree();
    static DefaultPadPreset getDefaultPadPreset(int pad);

    void bindParams(juce::AudioProcessorValueTreeState* a) { apvts = a; }

    juce::ValueTree padState(int pad) const { return tree.getChild(pad); }
    PadRuntime& runtime(int pad) { return rt[(size_t) pad]; }

    void reloadSamples();                               // message thread
    void setSampleFile(int pad, const juce::File& f);   // message thread

    // Loads one or more files and switches the pad to sample playback. More than one makes layers. False if none can be read.
    bool loadSamples(int pad, const juce::Array<juce::File>& files);
    void addLayers(int pad, const juce::Array<juce::File>& files);
    void clearLayers(int pad);
    int  getNumLayers(int pad) const;                   // 0 = no sample, 1 = a single one
    // "sampleStart", "sampleEnd", "loopStart" or "loopEnd", 0..1 of the sample. A start stays before its end. Can be undone.
    void setSamplePoint(int pad, const juce::Identifier& which, double position);
    juce::UndoManager* undo() const { return apvts != nullptr ? apvts->undoManager : nullptr; }
    static bool canLoad(const juce::File& f);
    static juce::String sampleWildcard(); // for file dialogs

    // Cuts the pad's sample at its hits and spreads the slices over this pad and the next ones.
    int  countSlices(int pad) const;
    int  sliceAcrossPads(int pad);                      // returns the number of pads used

    // Puts a kit from another sampler on the pads: in order from `pad` on, or each sound on the pad that plays its MIDI key.
    // Returns the pads used.
    juce::Array<int> padsForKit(const Kit& kit, int pad, bool byKey) const; // one per sound, -1 = no room
    int  importKit(const Kit& kit, int pad, bool byKey);

    void copyPad(int from, int to);                     // message thread
    void clearPad(int pad);                             // message thread
    void clearSample(int pad);                          // message thread
    void syncAllAtomics();

private:
    void syncAtomics(int pad);
    void setPadParam(int pad, const char* base, float value);
    std::vector<SampleManager::Ptr> loadLayers(int pad);
    void valueTreePropertyChanged(juce::ValueTree& t, const juce::Identifier&) override;

    juce::ValueTree tree;
    SampleManager& sm;
    juce::AudioProcessorValueTreeState* apvts = nullptr;
    PadRuntime rt[kNumPads];
};

} // namespace f64
