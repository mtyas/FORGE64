#pragma once
#include "Engine/XYMotionLooper.h"
#include <JuceHeader.h>
#include "Engine/PadDefs.h"
#include "Engine/SampleManager.h"
#include "Engine/PadGrid.h"
#include "Engine/VoicePool.h"
#include "Engine/PadChain.h"
#include "Engine/GlobalFX.h"
#include "Engine/AuxBusManager.h"
#include "Engine/MidiLearn.h"
#include "Engine/AudioCapture.h"
#include "Engine/StepSequencer.h"
#include "Modulation/ModMatrix.h"
#include "Scripting/LuaEngine.h"
#include "Presets/PresetManager.h"
#include "Engine/PadWorkerPool.h"
#include "Engine/PadPreview.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace f64 {

class Forge64Processor : public juce::AudioProcessor
{
public:
    Forge64Processor();
    ~Forge64Processor() override;

    void prepareToPlay(double sampleRate, int maximumExpectedBlockSize) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    juce::ValueTree& getKit() { return kitRoot; }
    PadGrid& grid() { return *gridPtr; }
    ModMatrix& mods() { return *modPtr; }
    LuaEngine& lua() { return luaEngine; }
    SampleManager& samples() { return sampleManager; }
    PresetManager& presets() { return *presetPtr; }
    AuxBusManager& getAuxManager() { return auxManager; }
    MidiLearnManager& getMidiLearn() { return midiLearn; }
    XYMotionLooper& getXYLooper(int index) { return xyLoopers[(size_t)juce::jlimit(0, 1, index)]; }
    float performanceValue(int index) const { return performanceValues[(size_t)juce::jlimit(0, 10, index)].load(); }
    juce::ValueTree serializeXYLoops() const;
    void deserializeXYLoops(const juce::ValueTree& tree);
    StepSequencer& getSequencer() { return sequencer; }
    juce::UndoManager& getUndoManager() { return undoManager; }
    /** Takes back the last change. Changes made with the controls are only recorded a moment later, so record them first */
    bool undoLastChange();
    bool redoLastChange();
    // For kits and banks: whatever this changes, Undo brings the whole plugin back to how it was. false: nothing was loaded
    bool changeEverything(const std::function<bool()>& change);

    int lastUIWidth = 1200;
    int lastUIHeight = 800;

    std::atomic<int>& uiBank() { return currentBank; }
    int64_t getClock() const { return clock.load(); }

    enum GlobalParam { GI_Master = 0, GI_RevSize, GI_RevDamp, GI_DlyTime, GI_DlyFb, GI_Count };
    float globalEff(int idx) const;

    void triggerAudition(int pad, float velocity = 0.9f, bool recordable = false);
    void triggerStepAudition(int pad, float velocity, const StepData& stepData);
    // A sample that loops or plays as a melody lasts until it is let go. Held: until releaseAudition(); otherwise it is let go after a moment.
    void holdAudition(int pad, float velocity = 0.9f, bool recordable = false);
    void releaseAudition(int pad);
    void setPadPLockPreviewActive(int pad, bool active, const PadParams& baseParams)
    {
        if (pad >= 0 && pad < kNumPads)
        {
            if (active)
                padBaseParams[(size_t) pad] = baseParams;
            if (gridPtr != nullptr)
                gridPtr->runtime(pad).isPLockPreviewActive.store(active);
        }
    }
    void allNotesOff() { voices.allNotesOff(); }

    // What was just played, to drag into the DAW
    MidiCapture::Clip getPlayedMidi(int bars) const { return MidiCapture::withEvenHits(midiCapture.getLastBars(bars), [](int note) { return note; }); }
    const AudioCapture& getPlayedAudio() const { return audioCapture; }
    // The pad that the last MIDI note played (not the sequencer or the mouse), and how many there were
    int getLastMidiPad() const { return lastMidiPad.load(); }
    uint32_t getMidiPadSerial() const { return midiPadSerial.load(); }
    std::atomic<bool> editorFollowsMidi { false }; // the pad editor shows the pad that is played

    PadPreview& previews() { if (preview == nullptr) preview = std::make_unique<PadPreview>(*this); return *preview; } // message thread
    juce::RangedAudioParameter* padParameter(int pad, int index) const { return padPtrs[(size_t) pad][(size_t) index]; }
    const std::string& padParameterId(int pad, int index) const { return padIds[(size_t) pad][(size_t) index]; }

    int getLastTriggeredPad() const { return lastTriggeredPad.load(); }
    uint64_t getPadTriggerSerial() const { return padTriggerSerial.load(); }

    void loadFactoryKit(int kitIndex);
    static juce::StringArray getFactoryKitNames();

    void resetPadMidiNote(int pad);
    void resetBankMidiNotes(int bankIndex);
    void resetAllMidiNotes();

    float getMasterPeakL() const { return masterPeakL.load(); }
    float getMasterPeakR() const { return masterPeakR.load(); }

    float displayPadValue(int pad, const char* parameter, float fallback) const;
    MasterFXParams modulatedMasterParams(bool display = true) const;
    void fillPadParams(int pad, PadParams& out, float modScale = 1.0f);

    // getF(k): the value of the pad's parameter k, in the order of kPadParams
    template <typename Get>
    static void assignPadParams(PadParams& out, Get&& getF)
    {
        const auto getI = [&](int k) -> int { return (int) std::lround((double) getF(k)); };
        out.level = getF(0);  out.pan = getF(1);  out.tune = getF(2);  out.decay = getF(3);
        out.eqLF = getF(4);   out.eqLG = getF(5); out.eqMF = getF(6);  out.eqMG = getF(7);
        out.eqHF = getF(8);   out.eqHG = getF(9);
        out.cThr = getF(10);  out.cRat = getF(11); out.cAtk = getF(12); out.cRel = getF(13);
        out.drive = getF(14);
        out.fxType = getI(15);
        out.fx1 = getF(16);   out.fx2 = getF(17); out.fx3 = getF(18);  out.fx4 = getF(19);
        out.fx5 = getF(20);
        out.sendA = getF(21); out.sendB = getF(22);
        out.sendC = getF(23); out.sendD = getF(24);
        out.choke = getI(25); out.outBus = getI(26);
        out.mode = getI(27);  out.mchan = getI(28); out.mnote = getI(29); out.srcType = getI(30);
        out.smplAtk = getF(31); out.smplDec = getF(32); out.smplSus = getF(33); out.smplRel = getF(34);
        out.ifxType = getI(35);
        out.ifx1 = getF(36);  out.ifx2 = getF(37); out.ifx3 = getF(38);  out.ifx4 = getF(39);
        out.vcfType = getI(40);
        out.vcfCut  = getF(41);
        out.vcfRes  = getF(42);
        out.vcfEnv  = getF(43);
        out.cMg     = getF(44);
        out.vcfDrive = getF(45);
    }

private:
    bool applyLearnedControl(const juce::String& id, float normalized);
    std::atomic<float> masterPeakL { 0.f }, masterPeakR { 0.f };
    std::atomic<int> lastTriggeredPad { -1 };
    std::atomic<uint64_t> padTriggerSerial { 0 };
    std::atomic<int> lastMidiPad { -1 };
    std::atomic<uint32_t> midiPadSerial { 0 };
    struct AuditionTrigger
    {
        int   pad = 0;
        float vel = 0.9f;
        bool  recordable = false;
        bool  held = false, release = false;
        bool  hasLocks = false;
        uint64_t lockMask = 0;
        float pitch = 0.f, decay = 1.f, drive = 0.f, tone = 0.5f;
        float p2 = 0.5f, p3 = 0.5f, p4 = 0.5f, p5 = 0.5f;
        float sendA = 0.f, sendB = 0.f, level = 1.f, pan = 0.f, modAmt = 1.f;

        // VCF
        int   vcfType = 0;
        float vcfCut = 20000.f, vcfRes = 0.707f, vcfEnv = 0.f;
        float vcfDrive = 0.f;

        // EQ
        float eqLF = 200.f, eqLG = 0.f, eqMF = 1000.f, eqMG = 0.f, eqHF = 8000.f, eqHG = 0.f;

        // Compressor
        float cThr = 0.f, cRat = 1.f, cAtk = 5.f, cRel = 100.f, cMg = 0.f;

        // Insert Multi-FX
        int   ifxType = 0;
        float ifx1 = 0.5f, ifx2 = 0.5f, ifx3 = 0.5f, ifx4 = 0.5f;

        // Sends C / D
        float sendC = 0.f, sendD = 0.f;
    };
    juce::SpinLock auditionLock;
    std::vector<AuditionTrigger> auditionQueue;
    struct RawMidiEv { int pos = 0; float vel = 0.f; int note = 0; int chan = 1; bool off = false; };

    static BusesProperties makeBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout makeParams();
    void onPresetLoaded();

    juce::AudioProcessorValueTreeState apvts;
    juce::ValueTree kitRoot;
    SampleManager sampleManager;
    std::unique_ptr<PadGrid> gridPtr;
    std::unique_ptr<ModMatrix> modPtr;
    std::unique_ptr<PresetManager> presetPtr;
    LuaEngine luaEngine;
    VoicePool voices;
    std::unique_ptr<PadChain[]> chains { new PadChain[kNumPads] };
    GlobalFX gfx;
    AuxBusManager auxManager;
    MidiLearnManager midiLearn;
    std::array<XYMotionLooper, 2> xyLoopers;
    std::array<std::atomic<float>, 11> performanceValues;
    StepSequencer sequencer;
    juce::UndoManager undoManager;

    std::array<PadParams, kNumPads> eff;
    std::array<std::array<juce::RangedAudioParameter*, kNumPadParams>, kNumPads> padPtrs {};
    std::array<std::array<std::string, kNumPadParams>, kNumPads> padIds;
    std::array<juce::RangedAudioParameter*, GI_Count> globalPtrs {};

    std::array<int, kNumBuses> busOffset {};
    std::array<bool, kNumBuses> busActive {};

    bool wasHostPlaying = false;
    double lastPpqPosition = -1.0;
    std::array<PadParams, kNumPads> padBaseParams {};

    juce::AudioBuffer<float> busScratch, auxA, auxB, auxC, auxD;
    std::vector<float> scratchL, scratchR;
    std::array<std::vector<VoicePool::TimedEvent>, kNumPads> padEvents;
    std::array<int, kNumPads> padTailHold {};
    VoicePool::ChannelState channels;       // pitch wheel and pressure now
    VoicePool::Expression expression;       // and through this block

    // The last two hits of every pad, on the running clock, for the pads that duck to them
    struct DuckHits { int64_t last = -(int64_t (1) << 40), previous = -(int64_t (1) << 40); };
    std::array<DuckHits, kNumPads> duckHits {};
    void applyDucking(int pad, int n, int64_t blockStart);

    // Multi-core per-pad rendering: each sounding pad gets its own buffer,
    // and the heavy per-pad DSP (Lua script + insert chain) runs in parallel.
    struct PadJob
    {
        int pad = 0;
        bool runLua = false;
        bool lastTail = false;
        PadParams pp;

        // Scripted pads: the hits in this block, and the note that was sounding before the first one
        struct Hit
        {
            int pos = 0;
            float vel = 0.f;
            int note = 60;
            int chan = 1;
        };
        std::array<Hit, 16> hits {};
        int numHits = 0;
        bool wasSounding = false;
        Hit previous; // pos is negative: samples since that hit
        float pitchMod = 0.f;

        void addHit(const Hit& hit)
        {
            numHits = juce::jmin(numHits + 1, (int) hits.size());
            hits[(size_t) numHits - 1] = hit;
        }
    };
    struct LastHit
    {
        int64_t time = 0;
        float vel = 0.f;
        int note = 60;
        int chan = 1;
    };
    std::array<LastHit, kNumPads> lastScriptHit {};
    std::vector<float> padBuf;
    int padBufStride = 0;
    float* padBufL(int p) { return padBuf.data() + (size_t) p * 2 * (size_t) padBufStride; }
    float* padBufR(int p) { return padBufL(p) + padBufStride; }
    std::array<PadJob, kNumPads> padJobs {};
    juce::MidiBuffer playedNotes; // every pad hit of the block, for the capture
    MidiCapture midiCapture;
    AudioCapture audioCapture;
    std::atomic<float>* fillParam = nullptr;

    int numPadJobs = 0;
    int jobBlockSize = 0;
    double jobSampleRate = 48000.0;
    PadWorkerPool workerPool;
    static void runPadJob(void* self, int jobIndex);
    float dynamicSummingGain = 1.0f;
    std::array<std::vector<int>, 128> noteMap;
    std::array<int, 17> chromMap {};
    std::vector<RawMidiEv> rawEvents;
    std::vector<StepSequencer::TriggerEvent> seqTriggers;

    // Converted parameter values, reused while neither the knob nor its modulation moves
    struct CachedValue { float normalised = -1.f, value = 0.f; };
    std::array<std::array<CachedValue, kNumPadParams>, kNumPads> padValueCache {};

    std::atomic<int64_t> clock { 0 };
    std::atomic<int> currentBank { 0 };
    std::array<int, kNumPads> auditionLeft {}; // samples until an audition that would not end is let go, 0 = none
    std::vector<juce::String> beforePresets; // the last few states that changeEverything() replaced
    juce::String wholeState();
    void restoreState(const void* data, int size);
    void updateKitRoot();
    void syncScripts();
    std::unique_ptr<PadPreview> preview; // last: it reads the rest
};

} // namespace f64
