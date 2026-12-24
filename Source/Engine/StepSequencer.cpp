#include "StepSequencer.h"
#include <cmath>
#include <algorithm>

namespace f64 {

StepSequencer::StepSequencer()
{
    for (size_t i = 0; i < 8; ++i)
        trackStepIndices[i].store(0);

    initDefaultPatterns();
}

StepSequencer::~StepSequencer() = default;

class RecordedTrackAction : public juce::UndoableAction
{
public:
    RecordedTrackAction(StepSequencer& owner, int pattern, int track, std::unique_ptr<TrackData> before, std::unique_ptr<TrackData> after)
        : seq(owner), patternIndex(pattern), trackIndex(track), oldTrack(std::move(before)), newTrack(std::move(after)) {}
    bool apply(const TrackData& track)
    {
        auto pattern = seq.getPatternCopy(patternIndex);
        pattern->tracks[(size_t)trackIndex] = track;
        seq.setPattern(patternIndex, *pattern);
        return true;
    }
    bool perform() override { return apply(*newTrack); }
    bool undo() override { return apply(*oldTrack); }
    int getSizeInUnits() override { return (int)(2 * sizeof(TrackData) / 1024); }
private:
    StepSequencer& seq;
    int patternIndex, trackIndex;
    std::unique_ptr<TrackData> oldTrack, newTrack;
};
void StepSequencer::startPadRecording(int track, int patternIndex)
{
    stopPadRecording();
    endEditGesture();
    recordingTrack = juce::jlimit(0, 7, track);
    recordingPattern = juce::jlimit(0, 15, patternIndex);
    std::lock_guard<std::mutex> lock(seqMutex);
    auto& data = patterns[(size_t)recordingPattern].tracks[(size_t)recordingTrack];
    recordingBefore = std::make_unique<TrackData>(data);
    if (!isPlaying()) reset();
    currentPatternIdx.store(recordingPattern);
    selectedTrackIdx = recordingTrack;
    playMode.store(MODE_PATTERN);
    isInternalPlaying.store(true);
    padRecording.store(true);
    bumpPatternVersion();
}
void StepSequencer::stopPadRecording()
{
    if (!padRecording.exchange(false)) return;
    auto after = std::make_unique<TrackData>();
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        *after = patterns[(size_t)recordingPattern].tracks[(size_t)recordingTrack];
    }
    if (editUndo && recordingBefore && *recordingBefore != *after)
    {
        editUndo->beginNewTransaction("Record sequencer track");
        editUndo->perform(new RecordedTrackAction(*this, recordingPattern, recordingTrack, std::move(recordingBefore), std::move(after)));
        editUndo->beginNewTransaction();
    }
    recordingBefore.reset();
    bumpPatternVersion();
}
void StepSequencer::recordPadHit(int pad, float velocity, int sampleOffset, double bpm, float pitch)
{
    if (!padRecording.load() || pad < 0 || pad >= kNumPads) return;
    std::lock_guard<std::mutex> lock(seqMutex);
    if (!padRecording.load()) return;
    auto& track = patterns[(size_t)recordingPattern].tracks[(size_t)recordingTrack];
    const double length = (60. / juce::jmax(20., bpm)) * .25 * sampleRate / juce::jlimit(.125f, 8.f, track.speedMultiplier);
    const int len = juce::jlimit(1, 64, track.stepCount);
    const double position = trackCurrentSteps[(size_t)recordingTrack] + (sampleOffset - trackSamplesRemaining[(size_t)recordingTrack]) / length;
    const int nearest = (int)std::round(position);
    auto& step = track.steps[(size_t)((nearest % len + len) % len)];
    step.resetStep(); step.active = true;
    step.padOverride = pad;
    step.velocity = juce::jlimit(.05f, 1.f, velocity);
    step.lockMask = LOCK_FLAG_PAD_OVERRIDE;
    if (pitch != 0.f) { step.pLockPitch = juce::jlimit(-24.f, 24.f, pitch); step.lockMask |= LOCK_FLAG_PITCH; step.hasLocks = true; }
    bumpPatternVersion();
}



static bool samePattern(const PatternData& a, const PatternData& b)
{
    return a == b;
}

StepSequencer::EditScope::EditScope(StepSequencer& owner) : seq(owner)
{
    if (seq.editDepth++ == 0 && seq.editUndo != nullptr && !seq.gestureActive)
    {
        index = seq.selectedPatternIndex();
        before = seq.getPatternCopy(index);

    }
}
StepSequencer::EditScope::~EditScope()
{
    --seq.editDepth;
    if (before && !samePattern(*before, *seq.getPatternCopy(index)))
    {
        seq.editUndo->beginNewTransaction("Edit sequencer");
        seq.editUndo->perform(new SequencerPatternAction(seq, index, std::move(before), seq.getPatternCopy(index)));
        seq.editUndo->beginNewTransaction();
    }
    seq.bumpPatternVersion();
}
void StepSequencer::beginEditGesture()
{
    if (gestureActive) endEditGesture();
    gestureActive = true;
    if (editUndo)
    {
        gesturePattern = selectedPatternIndex();
        gestureBefore = getPatternCopy(gesturePattern);

    }
}
void StepSequencer::endEditGesture()
{
    gestureActive = false;
    if (gestureBefore && !samePattern(*gestureBefore, *getPatternCopy(gesturePattern)))
    {
        editUndo->beginNewTransaction("Edit sequencer step");
        editUndo->perform(new SequencerPatternAction(*this, gesturePattern, std::move(gestureBefore), getPatternCopy(gesturePattern)));
        editUndo->beginNewTransaction();
    }
    gestureBefore.reset();
}
void StepSequencer::copyTrack(int track)
{
    std::lock_guard<std::mutex> lock(seqMutex);
    if (track >= 0 && track < 8) trackClipboard = std::make_unique<TrackData>(currentPattern().tracks[(size_t)track]);
}
void StepSequencer::pasteTrack(int track)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackClipboard && track >= 0 && track < 8) currentPattern().tracks[(size_t)track] = *trackClipboard;
}
void StepSequencer::setStepRatchet(int track, int step, int count)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (track >= 0 && track < 8 && step >= 0 && step < 64)
    {
        auto& data = currentPattern().tracks[(size_t)track].steps[(size_t)step];
        data.ratchet = juce::jlimit(1, 8, count);
        data.hasLocks = (data.lockMask & ~LOCK_FLAG_PAD_OVERRIDE) != 0 || data.ratchet > 1;
    }
}


void StepSequencer::prepare(double sr)
{
    sampleRate = sr;
    reset();
}

void StepSequencer::reset()
{
    clockAccumulator = 0.0;
    global16thCounter = 0;
    currentPatternStep = 0;
    currentSongBlockIdx.store(0);
    currentBlockRepeatsCount = 0;
    for (size_t i = 0; i < 8; ++i)
    {
        trackSamplesRemaining[i] = 0.0;
        trackCurrentSteps[i] = 0;
        trackStepIndices[i].store(0);
        trackLoops[i] = 0;
        trackStarting[i] = true;
    }
    pendingTriggers.clear();
}

void StepSequencer::resetPlayback()
{
    std::lock_guard<std::mutex> lock(seqMutex);
    reset();
}

void StepSequencer::seek(double beats, double bpm)
{
    std::lock_guard<std::mutex> lock(seqMutex);
    reset();
    const double position = juce::jmax(0.0, beats) * 4.0;
    samplesPer16th = (60.0 / juce::jmax(20.0, bpm)) * 0.25 * sampleRate;
    global16thCounter = (int64_t) std::floor(position + 1.0e-6);
    clockAccumulator = juce::jmax(0.0, position - (double) global16thCounter) * samplesPer16th;

    int patternIndex = currentPatternIdx.load();
    if (playMode.load() == MODE_SONG && ! songSequence.empty())
    {
        int64_t length = 0;
        for (const auto& block : songSequence) length += juce::jmax(1, block.repeats);
        int64_t bar = (global16thCounter / 16) % length;
        int block = 0;
        while (bar >= juce::jmax(1, songSequence[(size_t) block].repeats))
            bar -= juce::jmax(1, songSequence[(size_t) block++].repeats);
        currentSongBlockIdx.store(block);
        currentBlockRepeatsCount = (int) bar;
        currentPatternStep = (int) (global16thCounter % 16);
        patternIndex = songSequence[(size_t) block].patternIndex;
    }

    const auto& pat = patterns[(size_t) clampRange(patternIndex, 0, 15)];
    for (size_t i = 0; i < 8; ++i)
    {
        const auto& track = pat.tracks[i];
        const double speed = juce::jlimit(0.125f, 8.0f, track.speedMultiplier > 0.05f ? track.speedMultiplier : 1.0f);
        const auto length = (int64_t) juce::jmax(1, track.stepCount);
        const double steps = position * speed;
        const auto next = (int64_t) std::ceil(steps - 1.0e-6);
        trackCurrentSteps[i] = (int) (next % length);
        trackLoops[i] = next / length;
        trackSamplesRemaining[i] = juce::jmax(0.0, ((double) next - steps) * samplesPer16th / speed);
        trackStepIndices[i].store((int) (std::max<int64_t>(0, next - 1) % length));
    }
}

PatternData& StepSequencer::currentPattern()
{
    const int idx = clampRange(currentPatternIdx.load(), 0, 15);
    return patterns[(size_t) idx];
}

const PatternData& StepSequencer::currentPattern() const
{
    const int idx = clampRange(currentPatternIdx.load(), 0, 15);
    return patterns[(size_t) idx];
}

PatternData& StepSequencer::pattern(int idx)
{
    return patterns[(size_t) clampRange(idx, 0, 15)];
}

const PatternData& StepSequencer::pattern(int idx) const
{
    return patterns[(size_t) clampRange(idx, 0, 15)];
}

void StepSequencer::setSelectedPattern(int idx)
{
    if (padRecording.load() && idx != recordingPattern) stopPadRecording();
    currentPatternIdx.store(clampRange(idx, 0, 15));
}

void StepSequencer::setTrackLength(int trackIdx, int length)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
    {
        auto& t = currentPattern().tracks[(size_t) trackIdx];
        t.stepCount = clampRange(length, 1, 64);
    }
}

void StepSequencer::setTrackPad(int trackIdx, int pad)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
        currentPattern().tracks[(size_t) trackIdx].defaultPad = clampRange(pad, 0, kNumPads - 1);
}

void StepSequencer::setTrackSpeed(int trackIdx, float speedMultiplier)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
        currentPattern().tracks[(size_t) trackIdx].speedMultiplier = juce::jlimit(0.125f, 8.0f, speedMultiplier);
}

float StepSequencer::getTrackSpeed(int trackIdx) const
{
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
        return currentPattern().tracks[(size_t) trackIdx].speedMultiplier;
    return 1.0f;
}

void StepSequencer::setTrackSwing(int trackIdx, float swing)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
        currentPattern().tracks[(size_t) trackIdx].swing = clampRange(swing, 0.0f, 0.75f);
}

void StepSequencer::setPatternSwing(float swing)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    const float s = clampRange(swing, 0.0f, 0.75f);
    for (auto& trk : currentPattern().tracks)
        trk.swing = s;
}

void StepSequencer::setTrackMute(int trackIdx, bool mute)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
        currentPattern().tracks[(size_t) trackIdx].mute = mute;
}

void StepSequencer::setTrackSolo(int trackIdx, bool solo)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8)
        currentPattern().tracks[(size_t) trackIdx].solo = solo;
}

void StepSequencer::setStepActive(int trackIdx, int stepIdx, bool active)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.active = active;
        if (! active)
        {
            s.resetStep();
        }
        else if ((s.lockMask & StepLockFlags::LOCK_FLAG_PAD_OVERRIDE) == 0)
        {
            s.padOverride = -1;
        }
    }
}

void StepSequencer::setStepActiveWithPad(int trackIdx, int stepIdx, bool active, int padOverride)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.active = active;
        if (! active)
        {
            s.resetStep();
        }
        else
        {
            if (padOverride >= 0 && padOverride < kNumPads)
            {
                s.padOverride = padOverride;
                s.lockMask |= StepLockFlags::LOCK_FLAG_PAD_OVERRIDE;
            }
            else if ((s.lockMask & StepLockFlags::LOCK_FLAG_PAD_OVERRIDE) == 0)
            {
                s.padOverride = -1;
            }
        }
    }
}

void StepSequencer::copyStep(int trackIdx, int srcStepIdx, int dstStepIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 &&
        srcStepIdx >= 0 && srcStepIdx < 64 &&
        dstStepIdx >= 0 && dstStepIdx < 64)
    {
        const auto& src = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) srcStepIdx];
        auto& dst = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) dstStepIdx];
        dst = src;
        dst.active = true;
    }
}

void StepSequencer::setStepVelocity(int trackIdx, int stepIdx, float vel)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
        currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx].velocity = clampRange(vel, 0.05f, 1.0f);
}

void StepSequencer::setStepCondition(int trackIdx, int stepIdx, int condition)
{
    if (trackIdx < 0 || trackIdx >= 8 || stepIdx < 0 || stepIdx >= 64) return;
    auto s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
    s.condition = juce::jlimit(0, StepCondition::count - 1, condition);
    setStepData(trackIdx, stepIdx, s);
}

void StepSequencer::setStepProbability(int trackIdx, int stepIdx, float prob)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
        currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx].probability = clampRange(prob, 0.0f, 1.0f);
}

void StepSequencer::setStepMicrotiming(int trackIdx, int stepIdx, float micro)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
        currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx].microtiming = clampRange(micro, -0.5f, 0.5f);
}

void StepSequencer::setStepPitch(int trackIdx, int stepIdx, float pitchSemi)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.pLockPitch = clampRange(pitchSemi, -24.0f, 24.0f);
        s.lockMask |= LOCK_FLAG_PITCH;
        s.hasLocks = true;
    }
}

void StepSequencer::setStepDecay(int trackIdx, int stepIdx, float decayFactor)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.pLockDecay = clampRange(decayFactor, 0.05f, 5.0f);
        s.lockMask |= LOCK_FLAG_DECAY;
        s.hasLocks = true;
    }
}

void StepSequencer::setStepDrive(int trackIdx, int stepIdx, float driveAmt)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.pLockDrive = clampRange(driveAmt, 0.0f, 1.0f);
        s.lockMask |= LOCK_FLAG_DRIVE;
        s.hasLocks = true;
    }
}

void StepSequencer::setStepLevel(int trackIdx, int stepIdx, float levelAmt)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.pLockLevel = clampRange(levelAmt, 0.0f, 1.5f);
        s.lockMask |= LOCK_FLAG_LEVEL;
        s.hasLocks = true;
    }
}

void StepSequencer::setStepPan(int trackIdx, int stepIdx, float panAmt)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
    {
        auto& s = currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx];
        s.pLockPan = clampRange(panAmt, -1.0f, 1.0f);
        s.lockMask |= LOCK_FLAG_PAN;
        s.hasLocks = true;
    }
}

void StepSequencer::setStepData(int trackIdx, int stepIdx, const StepData& data)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx >= 0 && trackIdx < 8 && stepIdx >= 0 && stepIdx < 64)
        currentPattern().tracks[(size_t) trackIdx].steps[(size_t) stepIdx] = data;
}

std::vector<SongBlock> StepSequencer::getSongSequence() const
{
    std::lock_guard<std::mutex> lock(seqMutex);
    return songSequence;
}

void StepSequencer::setSongSequence(const std::vector<SongBlock>& blocks, bool recordUndo)
{
    auto before = getSongSequence();
    bool equal = before.size() == blocks.size();
    for (size_t k = 0; equal && k < blocks.size(); ++k)
        equal = before[k].patternIndex == blocks[k].patternIndex && before[k].repeats == blocks[k].repeats;
    if (equal) return;
    if (recordUndo && editUndo)
    {
        editUndo->beginNewTransaction("Edit song sequence");
        editUndo->perform(new SequencerSongAction(*this, std::move(before), blocks));
        editUndo->beginNewTransaction();
    }
    else
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        songSequence = blocks;
        bumpPatternVersion();
    }
}

void StepSequencer::addSongBlock(int patternIdx, int repeats)
{
    auto blocks = getSongSequence();
    blocks.push_back({ clampRange(patternIdx, 0, 15), clampRange(repeats, 1, 16) });
    setSongSequence(blocks);
}

void StepSequencer::removeSongBlock(int blockIdx)
{
    auto blocks = getSongSequence();
    if (blockIdx >= 0 && blockIdx < (int) blocks.size())
    {
        blocks.erase(blocks.begin() + blockIdx);
        setSongSequence(blocks);
    }
}

void StepSequencer::clearSongSequence()
{
    setSongSequence({});
}

void StepSequencer::copyPattern()
{
    std::lock_guard<std::mutex> lock(seqMutex);
    clipboardPattern = currentPattern();
    hasClipboard = true;
}

void StepSequencer::pastePattern()
{
    EditScope edit(*this);
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        if (hasClipboard)
            currentPattern() = clipboardPattern;
    }
    bumpPatternVersion();
}

std::unique_ptr<PatternData> StepSequencer::getPatternCopy(int idx) const
{
    std::lock_guard<std::mutex> lock(seqMutex);
    auto p = std::make_unique<PatternData>();
    if (idx >= 0 && idx < 16)
        *p = patterns[(size_t) idx];
    return p;
}

void StepSequencer::setPattern(int idx, const PatternData& data)
{
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        if (idx >= 0 && idx < 16)
            patterns[(size_t) idx] = data;
    }
    bumpPatternVersion();
}

std::unique_ptr<std::array<PatternData, 16>> StepSequencer::getAllPatternsCopy() const
{
    std::lock_guard<std::mutex> lock(seqMutex);
    auto arr = std::make_unique<std::array<PatternData, 16>>();
    *arr = patterns;
    return arr;
}

void StepSequencer::setAllPatterns(const std::array<PatternData, 16>& data)
{
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        patterns = data;
    }
    bumpPatternVersion();
}

void StepSequencer::clearCurrentPattern()
{
    EditScope edit(*this);
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        for (auto& t : currentPattern().tracks)
        {
            for (auto& s : t.steps)
                s.resetStep();
        }
    }
    bumpPatternVersion();
}

void StepSequencer::clearAllPatterns()
{
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        for (auto& p : patterns)
        {
            for (auto& t : p.tracks)
            {
                for (auto& s : t.steps)
                    s.resetStep();
            }
        }
    }
    bumpPatternVersion();
}

void StepSequencer::clearTrack(int trackIdx)
{
    EditScope edit(*this);
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        if (trackIdx >= 0 && trackIdx < 8)
        {
            for (auto& s : currentPattern().tracks[(size_t) trackIdx].steps)
                s.resetStep();
        }
    }
    bumpPatternVersion();
}

void StepSequencer::duplicateTrackLoop(int trackIdx, int multiplier)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx < 0 || trackIdx >= 8 || multiplier <= 1) return;
    auto& trk = currentPattern().tracks[(size_t) trackIdx];
    const int curLen = juce::jlimit(1, 64, trk.stepCount);
    std::vector<StepData> src(trk.steps.begin(), trk.steps.begin() + curLen);

    int newLen = curLen * multiplier;
    if (newLen > 64) newLen = 64;

    for (int dst = curLen; dst < newLen; ++dst)
    {
        trk.steps[(size_t) dst] = src[(size_t) (dst % curLen)];
    }
    trk.stepCount = newLen;
}

void StepSequencer::duplicateAllTracksLoop(int multiplier)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (multiplier <= 1) return;
    for (int t = 0; t < 8; ++t)
    {
        auto& trk = currentPattern().tracks[(size_t) t];
        const int curLen = juce::jlimit(1, 64, trk.stepCount);
        std::vector<StepData> src(trk.steps.begin(), trk.steps.begin() + curLen);

        int newLen = curLen * multiplier;
        if (newLen > 64) newLen = 64;

        for (int dst = curLen; dst < newLen; ++dst)
        {
            trk.steps[(size_t) dst] = src[(size_t) (dst % curLen)];
        }
        trk.stepCount = newLen;
    }
}

void StepSequencer::copyPage(int trackIdx, int pageIdx)
{
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx < 0 || trackIdx >= 8 || pageIdx < 0 || pageIdx >= 4) return;
    const auto& trk = currentPattern().tracks[(size_t) trackIdx];
    for (int i = 0; i < 16; ++i)
        pageClipboard[(size_t) i] = trk.steps[(size_t) (pageIdx * 16 + i)];
    hasPageClipboard = true;
}

void StepSequencer::pastePage(int trackIdx, int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (! hasPageClipboard || trackIdx < 0 || trackIdx >= 8 || pageIdx < 0 || pageIdx >= 4) return;
    auto& trk = currentPattern().tracks[(size_t) trackIdx];
    for (int i = 0; i < 16; ++i)
        trk.steps[(size_t) (pageIdx * 16 + i)] = pageClipboard[(size_t) i];
    if (trk.stepCount < (pageIdx + 1) * 16)
        trk.stepCount = (pageIdx + 1) * 16;
}

void StepSequencer::duplicatePageToNext(int trackIdx, int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx < 0 || trackIdx >= 8 || pageIdx < 0 || pageIdx >= 3) return;
    auto& trk = currentPattern().tracks[(size_t) trackIdx];
    for (int i = 0; i < 16; ++i)
        trk.steps[(size_t) ((pageIdx + 1) * 16 + i)] = trk.steps[(size_t) (pageIdx * 16 + i)];
    if (trk.stepCount < (pageIdx + 2) * 16)
        trk.stepCount = (pageIdx + 2) * 16;
}

void StepSequencer::duplicatePageToAll(int trackIdx, int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx < 0 || trackIdx >= 8 || pageIdx < 0 || pageIdx >= 4) return;
    auto& trk = currentPattern().tracks[(size_t) trackIdx];
    std::array<StepData, 16> src;
    for (int i = 0; i < 16; ++i)
        src[(size_t) i] = trk.steps[(size_t) (pageIdx * 16 + i)];
    for (int p = 0; p < 4; ++p)
    {
        if (p == pageIdx) continue;
        for (int i = 0; i < 16; ++i)
            trk.steps[(size_t) (p * 16 + i)] = src[(size_t) i];
    }
    trk.stepCount = 64;
}

void StepSequencer::clearPage(int trackIdx, int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (trackIdx < 0 || trackIdx >= 8 || pageIdx < 0 || pageIdx >= 4) return;
    auto& trk = currentPattern().tracks[(size_t) trackIdx];
    for (int i = 0; i < 16; ++i)
    {
        trk.steps[(size_t) (pageIdx * 16 + i)].active = false;
        trk.steps[(size_t) (pageIdx * 16 + i)].clearLocks();
    }
}

void StepSequencer::copyAllTracksPage(int pageIdx)
{
    std::lock_guard<std::mutex> lock(seqMutex);
    if (pageIdx < 0 || pageIdx >= 4) return;
    for (int t = 0; t < 8; ++t)
    {
        const auto& trk = currentPattern().tracks[(size_t) t];
        for (int i = 0; i < 16; ++i)
            allTracksPageClipboard[(size_t) t][(size_t) i] = trk.steps[(size_t) (pageIdx * 16 + i)];
    }
    hasAllTracksPageClipboard = true;
}

void StepSequencer::pasteAllTracksPage(int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (! hasAllTracksPageClipboard || pageIdx < 0 || pageIdx >= 4) return;
    for (int t = 0; t < 8; ++t)
    {
        auto& trk = currentPattern().tracks[(size_t) t];
        for (int i = 0; i < 16; ++i)
            trk.steps[(size_t) (pageIdx * 16 + i)] = allTracksPageClipboard[(size_t) t][(size_t) i];
        if (trk.stepCount < (pageIdx + 1) * 16)
            trk.stepCount = (pageIdx + 1) * 16;
    }
}

void StepSequencer::duplicateAllTracksPageToNext(int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (pageIdx < 0 || pageIdx >= 3) return;
    for (int t = 0; t < 8; ++t)
    {
        auto& trk = currentPattern().tracks[(size_t) t];
        for (int i = 0; i < 16; ++i)
            trk.steps[(size_t) ((pageIdx + 1) * 16 + i)] = trk.steps[(size_t) (pageIdx * 16 + i)];
        if (trk.stepCount < (pageIdx + 2) * 16)
            trk.stepCount = (pageIdx + 2) * 16;
    }
}

void StepSequencer::duplicateAllTracksPageToAll(int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (pageIdx < 0 || pageIdx >= 4) return;
    for (int t = 0; t < 8; ++t)
    {
        auto& trk = currentPattern().tracks[(size_t) t];
        std::array<StepData, 16> src;
        for (int i = 0; i < 16; ++i)
            src[(size_t) i] = trk.steps[(size_t) (pageIdx * 16 + i)];
        for (int p = 0; p < 4; ++p)
        {
            if (p == pageIdx) continue;
            for (int i = 0; i < 16; ++i)
                trk.steps[(size_t) (p * 16 + i)] = src[(size_t) i];
        }
        trk.stepCount = 64;
    }
}

void StepSequencer::clearAllTracksPage(int pageIdx)
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (pageIdx < 0 || pageIdx >= 4) return;
    for (int t = 0; t < 8; ++t)
    {
        auto& trk = currentPattern().tracks[(size_t) t];
        for (int i = 0; i < 16; ++i)
        {
            trk.steps[(size_t) (pageIdx * 16 + i)].active = false;
            trk.steps[(size_t) (pageIdx * 16 + i)].clearLocks();
        }
    }
}

void StepSequencer::randomizeCurrentTrack()
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    if (selectedTrackIdx >= 0 && selectedTrackIdx < 8)
    {
        auto& t = currentPattern().tracks[(size_t) selectedTrackIdx];
        const int len = t.stepCount;
        for (int i = 0; i < len; ++i)
        {
            t.steps[(size_t) i].active = (rng.nextFloat() > 0.65f);
            t.steps[(size_t) i].velocity = 0.5f + rng.nextFloat() * 0.45f;
            t.steps[(size_t) i].hasLocks = (rng.nextFloat() > 0.8f);
            if (t.steps[(size_t) i].hasLocks)
            {
                t.steps[(size_t) i].pLockPitch = (float) rng.nextInt({ -7, 8 });
                t.steps[(size_t) i].pLockDecay = 0.5f + rng.nextFloat() * 1.5f;
            }
        }
    }
}

void StepSequencer::randomizeAllTracks()
{
    EditScope edit(*this);
    std::lock_guard<std::mutex> lock(seqMutex);
    for (int t = 0; t < 8; ++t)
    {
        auto& trk = currentPattern().tracks[(size_t) t];
        const int len = trk.stepCount;
        for (int i = 0; i < len; ++i)
        {
            trk.steps[(size_t) i].active = (rng.nextFloat() > 0.65f);
            trk.steps[(size_t) i].velocity = 0.5f + rng.nextFloat() * 0.45f;
            trk.steps[(size_t) i].hasLocks = (rng.nextFloat() > 0.8f);
            if (trk.steps[(size_t) i].hasLocks)
            {
                trk.steps[(size_t) i].pLockPitch = (float) rng.nextInt({ -7, 8 });
                trk.steps[(size_t) i].pLockDecay = 0.5f + rng.nextFloat() * 1.5f;
            }
        }
    }
}

void StepSequencer::process(int numSamples, double bpm, bool hostPlaying, std::vector<TriggerEvent>& outEvents)
{
    isHostPlaying.store(hostPlaying);
    const bool active = hostPlaying || isInternalPlaying.load();
    if (! active)
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        pendingTriggers.clear();
        return;
    }

    const double safeBpm = juce::jmax(20.0, bpm);
    samplesPer16th = (60.0 / safeBpm) * 0.25 * sampleRate;

    std::lock_guard<std::mutex> lock(seqMutex);

    // 1. Dispatch pending delayed triggers that matured in this audio block
    for (auto it = pendingTriggers.begin(); it != pendingTriggers.end(); )
    {
        if (it->samplesRemaining < numSamples)
        {
            auto ev = it->event;
            ev.pos = juce::jlimit(0, numSamples - 1, it->samplesRemaining);
            outEvents.push_back(ev);
            it = pendingTriggers.erase(it);
        }
        else
        {
            it->samplesRemaining -= numSamples;
            ++it;
        }
    }

    int activePatIdx = currentPatternIdx.load();
    if (playMode.load() == MODE_SONG && ! songSequence.empty())
    {
        const int blockIdx = clampRange(currentSongBlockIdx.load(), 0, (int) songSequence.size() - 1);
        activePatIdx = songSequence[(size_t) blockIdx].patternIndex;
    }
    const auto& pat = patterns[(size_t) clampRange(activePatIdx, 0, 15)];

    bool anySolo = false;
    for (int t = 0; t < 8; ++t)
        if (pat.tracks[(size_t) t].solo) anySolo = true;

    // Advance master 16th-note clock and song structure
    int sampleOffset = 0;
    while (sampleOffset < numSamples)
    {
        const double samplesUntilNext16th = samplesPer16th - clockAccumulator;
        const int samplesToProcess = juce::jmin(numSamples - sampleOffset, (int) std::ceil(samplesUntilNext16th));

        clockAccumulator += samplesToProcess;
        sampleOffset += samplesToProcess;

        if (clockAccumulator >= samplesPer16th)
        {
            clockAccumulator -= samplesPer16th;
            ++global16thCounter;
            ++currentPatternStep;

            if (playMode.load() == MODE_SONG && ! songSequence.empty())
            {
                if (currentPatternStep >= 16)
                {
                    currentPatternStep = 0;
                    ++currentBlockRepeatsCount;
                    const int curBlock = currentSongBlockIdx.load();
                    if (curBlock < (int) songSequence.size() && currentBlockRepeatsCount >= songSequence[(size_t) curBlock].repeats)
                    {
                        currentBlockRepeatsCount = 0;
                        const int nextBlock = (curBlock + 1) % (int) songSequence.size();
                        currentSongBlockIdx.store(nextBlock);
                    }
                }
            }
        }
    }

    auto scheduleStepTriggers = [&](const StepData& s, int defaultPad, int startOffset, double stepLen)
    {
        const int padToTrigger = (s.padOverride >= 0 && s.padOverride < kNumPads) ? s.padOverride : defaultPad;
        const int rCount = juce::jlimit(1, 8, s.ratchet);


        for (int r = 0; r < rCount; ++r)
        {
            const int rTargetPos = startOffset + (int)std::round(r * stepLen / (double)rCount);
            TriggerEvent ev;
            ev.pad = padToTrigger;
            ev.vel = clampRange(s.velocity, 0.05f, 1.0f);
            ev.hasLocks = s.hasLocks;
            ev.lockMask = s.lockMask;
            if (s.hasLocks)
            {
                ev.pitch = s.pLockPitch;
                ev.decay = s.pLockDecay;
                ev.tone  = s.pLockTone;
                ev.drive = s.pLockDrive;
                ev.sendA = s.pLockSendA;
                ev.sendB = s.pLockSendB;
                ev.level = s.pLockLevel;
                ev.pan   = s.pLockPan;
                ev.p2    = s.pLockP2;
                ev.p3    = s.pLockP3;
                ev.p4    = s.pLockP4;
                ev.p5    = s.pLockP5;
                ev.modAmt = s.pLockModAmt;
                ev.vcfType = s.pLockVcfType;
                ev.vcfCut  = s.pLockVcfCut;
                ev.vcfRes  = s.pLockVcfRes;
                ev.vcfEnv  = s.pLockVcfEnv;
                ev.vcfDrive = s.pLockVcfDrive;
                ev.eqLF    = s.pLockEqLF;
                ev.eqLG    = s.pLockEqLG;
                ev.eqMF    = s.pLockEqMF;
                ev.eqMG    = s.pLockEqMG;
                ev.eqHF    = s.pLockEqHF;
                ev.eqHG    = s.pLockEqHG;
                ev.cThr    = s.pLockCThr;
                ev.cRat    = s.pLockCRat;
                ev.cAtk    = s.pLockCAtk;
                ev.cRel    = s.pLockCRel;
                ev.cMg     = s.pLockCMg;
                ev.ifxType = s.pLockIfxType;
                ev.ifx1    = s.pLockIfx1;
                ev.ifx2    = s.pLockIfx2;
                ev.ifx3    = s.pLockIfx3;
                ev.ifx4    = s.pLockIfx4;
                ev.sendC   = s.pLockSendC;
                ev.sendD   = s.pLockSendD;
            }

            if (rTargetPos < numSamples)
            {
                ev.pos = juce::jlimit(0, numSamples - 1, rTargetPos);
                outEvents.push_back(ev);
            }
            else
            {
                PendingTrigger pt;
                pt.samplesRemaining = rTargetPos - numSamples;
                pt.event = ev;
                pendingTriggers.push_back(pt);
            }
        }
    };

    // 2. Advance each track independently based on its speed multiplier
    for (int tIdx = 0; tIdx < 8; ++tIdx)
    {
        const auto& trk = pat.tracks[(size_t) tIdx];
        const bool isTrackAudible = (! trk.mute) && (! anySolo || trk.solo);

        const float spd = juce::jlimit(0.125f, 8.0f, trk.speedMultiplier > 0.05f ? trk.speedMultiplier : 1.0f);
        const double stepLenSamples = samplesPer16th / (double) spd;
        const int len = juce::jmax(1, trk.stepCount);

        double rem = trackSamplesRemaining[(size_t) tIdx];
        int curSample = 0;

        while (curSample < numSamples)
        {
            if (rem <= 0.0)
            {
                const int stepIdx = juce::jlimit(0, 63, trackCurrentSteps[(size_t) tIdx]);
                trackStepIndices[(size_t) tIdx].store(stepIdx);
                const auto& step = trk.steps[(size_t) stepIdx];

                const auto loop = trackLoops[(size_t) tIdx];
                const bool fill = fillActive.load();
                const bool shouldTriggerNow = isTrackAudible && step.active && (step.microtiming >= -0.001f || trackStarting[(size_t) tIdx])
                                              && StepCondition::passes(step.condition, loop, fill);
                trackStarting[(size_t) tIdx] = false;
                if (shouldTriggerNow)
                {
                    if (step.probability >= 0.999f || rng.nextFloat() <= step.probability)
                    {
                        int swingOffset = ((stepIdx % 2 != 0) && trk.swing > 0.001f)
                                          ? (int) (trk.swing * stepLenSamples * 0.5) : 0;
                        const int mOffset = (step.microtiming >= -0.001f) ? (int) (step.microtiming * stepLenSamples) : 0;
                        scheduleStepTriggers(step, trk.defaultPad, curSample + mOffset + swingOffset, stepLenSamples);
                    }
                }

                // Look-ahead for next step with negative microtiming (rushed hit)
                const int nextStepIdx = juce::jlimit(0, 63, (stepIdx + 1) % len);
                const auto& nextStep = trk.steps[(size_t) nextStepIdx];
                const auto nextLoop = nextStepIdx <= stepIdx ? loop + 1 : loop;
                if (isTrackAudible && nextStep.active && nextStep.microtiming < -0.001f && StepCondition::passes(nextStep.condition, nextLoop, fill))
                {
                    if (nextStep.probability >= 0.999f || rng.nextFloat() <= nextStep.probability)
                    {
                        int nextSwingOffset = ((nextStepIdx % 2 != 0) && trk.swing > 0.001f)
                                              ? (int) (trk.swing * stepLenSamples * 0.5) : 0;
                        const int earlyOffset = curSample + (int) ((1.0f + nextStep.microtiming) * stepLenSamples) + nextSwingOffset;
                        scheduleStepTriggers(nextStep, trk.defaultPad, earlyOffset, stepLenSamples);
                    }
                }

                trackCurrentSteps[(size_t) tIdx] = nextStepIdx;
                trackLoops[(size_t) tIdx] = nextLoop;
                rem += stepLenSamples;
            }

            const int toAdvance = juce::jmin(numSamples - curSample, (int) std::ceil(rem));
            rem -= toAdvance;
            curSample += toAdvance;
        }

        trackSamplesRemaining[(size_t) tIdx] = rem;
    }

    if (outEvents.size() > 1)
    {
        std::sort(outEvents.begin(), outEvents.end(), [](const TriggerEvent& a, const TriggerEvent& b) {
            return a.pos < b.pos;
        });
    }
}

void StepSequencer::initDefaultPatterns()
{
    // Default pad assignments: 0: Kick, 1: Snare, 2: Closed Hat, 3: Open Hat, 4: Clap, 5: Low Tom, 6: High Tom, 7: Crash
    static const int defPads[8] = { 0, 1, 2, 3, 4, 5, 6, 8 };
    static const char* defNames[8] = { "Kick", "Snare", "Closed Hat", "Open Hat", "Clap", "Tom Low", "Tom Hi", "Crash" };

    for (int p = 0; p < 16; ++p)
    {
        patterns[(size_t) p].name = "Pattern " + juce::String(p + 1);
        for (int t = 0; t < 8; ++t)
        {
            auto& trk = patterns[(size_t) p].tracks[(size_t) t];
            trk.name = defNames[t];
            trk.defaultPad = defPads[t];
            trk.stepCount = 16;
            trk.swing = 0.f;
            trk.mute = false;
            trk.solo = false;
            for (auto& s : trk.steps)
            {
                s.active = false;
                s.velocity = 0.85f;
                s.padOverride = -1;
                s.probability = 1.0f;
                s.ratchet = 1;
                s.microtiming = 0.0f;
                s.hasLocks = false;
            }
        }
    }

    // Sequencer initializes completely clean and empty by default
    clearCurrentPattern();
    songSequence.clear();
}

void StepSequencer::loadFactoryPreset(int presetIdx)
{
    EditScope edit(*this);
    auto& pat = currentPattern();
    clearCurrentPattern();

    if (presetIdx == 0) // 4-on-the-floor
    {
        pat.name = "4-on-the-Floor";
        // Kick on 1, 5, 9, 13
        for (int s : { 0, 4, 8, 12 }) pat.tracks[0].steps[(size_t) s].active = true;
        // Snare/Clap on 4, 12
        for (int s : { 4, 12 }) pat.tracks[1].steps[(size_t) s].active = true;
        // Closed hat on every 8th
        for (int s = 0; s < 16; s += 2) pat.tracks[2].steps[(size_t) s].active = true;
        // Open hat on offbeats
        for (int s : { 2, 6, 10, 14 }) pat.tracks[3].steps[(size_t) s].active = true;
    }
    else if (presetIdx == 1) // Trap 808
    {
        pat.name = "Trap 808";
        // Kick
        for (int s : { 0, 6, 10 }) pat.tracks[0].steps[(size_t) s].active = true;
        // Snare on 8
        pat.tracks[1].steps[8].active = true;
        // Hi-Hat with ratchets
        for (int s = 0; s < 16; ++s)
        {
            pat.tracks[2].steps[(size_t) s].active = true;
            if (s == 6 || s == 14)
            {
                pat.tracks[2].steps[(size_t) s].ratchet = 3;
                pat.tracks[2].steps[(size_t) s].hasLocks = true;
                pat.tracks[2].steps[(size_t) s].pLockPitch = 4.0f;
            }
        }
        // Clap on 8
        pat.tracks[4].steps[8].active = true;
    }
    else if (presetIdx == 2) // Polymetric 5 vs 7 vs 16
    {
        pat.name = "Polymetric 5/7/16";
        pat.tracks[0].stepCount = 16; // Kick 4-on-floor
        for (int s : { 0, 4, 8, 12 }) pat.tracks[0].steps[(size_t) s].active = true;

        pat.tracks[1].stepCount = 5; // Snare loops every 5 steps!
        pat.tracks[1].steps[3].active = true;

        pat.tracks[2].stepCount = 7; // Hat loops every 7 steps!
        for (int s : { 0, 2, 4, 6 }) pat.tracks[2].steps[(size_t) s].active = true;

        pat.tracks[5].stepCount = 3; // Tom loops every 3 steps!
        pat.tracks[5].steps[1].active = true;
    }
    else if (presetIdx == 3) // Breakbeat
    {
        pat.name = "Breakbeat Funk";
        for (int s : { 0, 6, 10, 11 }) pat.tracks[0].steps[(size_t) s].active = true;
        for (int s : { 4, 12, 15 }) pat.tracks[1].steps[(size_t) s].active = true;
        for (int s = 0; s < 16; s += 2) pat.tracks[2].steps[(size_t) s].active = true;
        pat.tracks[2].steps[7].active = true;
        pat.tracks[2].steps[15].active = true;
    }
    else if (presetIdx == 4) // Latin Clave
    {
        pat.name = "Afro Clave";
        // Son Clave 3-2: 0, 3, 6, 10, 12
        for (int s : { 0, 3, 6, 10, 12 }) pat.tracks[4].steps[(size_t) s].active = true;
        for (int s : { 0, 8 }) pat.tracks[0].steps[(size_t) s].active = true;
        for (int s : { 2, 5, 7, 9, 13, 14 }) pat.tracks[5].steps[(size_t) s].active = true;
    }
}

static juce::ValueTree serializePatternRaw(const f64::PatternData& pat, int p)
{
    juce::ValueTree pTree("PATTERN");
    pTree.setProperty("idx", p, nullptr);
    pTree.setProperty("name", pat.name, nullptr);

    for (size_t t = 0; t < 8; ++t)
    {
        const auto& trk = pat.tracks[t];
        juce::ValueTree tTree("TRACK");
        tTree.setProperty("idx", (int) t, nullptr);
        tTree.setProperty("name", trk.name, nullptr);
        tTree.setProperty("pad", trk.defaultPad, nullptr);
        tTree.setProperty("len", trk.stepCount, nullptr);
        tTree.setProperty("speed", trk.speedMultiplier, nullptr);
        tTree.setProperty("swing", trk.swing, nullptr);
        tTree.setProperty("mute", trk.mute, nullptr);
        tTree.setProperty("solo", trk.solo, nullptr);

        for (size_t s = 0; s < (size_t) trk.stepCount; ++s)
        {
            const auto& step = trk.steps[s];
            if (step.active || step.hasLocks)
            {
                juce::ValueTree sTree("STEP");
                sTree.setProperty("idx", (int) s, nullptr);
                sTree.setProperty("act", step.active, nullptr);
                sTree.setProperty("vel", step.velocity, nullptr);
                sTree.setProperty("pad", step.padOverride, nullptr);
                sTree.setProperty("prob", step.probability, nullptr);
                sTree.setProperty("ratch", step.ratchet, nullptr);
                sTree.setProperty("mtime", step.microtiming, nullptr);
                if (step.condition != StepCondition::Always)
                    sTree.setProperty("cond", step.condition, nullptr);
                if (step.hasLocks)
                {
                    sTree.setProperty("hl", true, nullptr);
                    sTree.setProperty("lm", (juce::int64) step.lockMask, nullptr);
                    sTree.setProperty("lp", step.pLockPitch, nullptr);
                    sTree.setProperty("ld", step.pLockDecay, nullptr);
                    sTree.setProperty("lt", step.pLockTone, nullptr);
                    sTree.setProperty("ldrv", step.pLockDrive, nullptr);
                    sTree.setProperty("lsa", step.pLockSendA, nullptr);
                    sTree.setProperty("lsb", step.pLockSendB, nullptr);
                    sTree.setProperty("lvl", step.pLockLevel, nullptr);
                    sTree.setProperty("lpan", step.pLockPan, nullptr);
                    sTree.setProperty("lp2", step.pLockP2, nullptr);
                    sTree.setProperty("lp3", step.pLockP3, nullptr);
                    sTree.setProperty("lp4", step.pLockP4, nullptr);
                    sTree.setProperty("lp5", step.pLockP5, nullptr);
                    sTree.setProperty("lmod", step.pLockModAmt, nullptr);

                    sTree.setProperty("lvt", step.pLockVcfType, nullptr);
                    sTree.setProperty("lvc", step.pLockVcfCut, nullptr);
                    sTree.setProperty("lvr", step.pLockVcfRes, nullptr);
                    sTree.setProperty("lve", step.pLockVcfEnv, nullptr);
                    sTree.setProperty("lvd", step.pLockVcfDrive, nullptr);
                    sTree.setProperty("lelf", step.pLockEqLF, nullptr);
                    sTree.setProperty("lelg", step.pLockEqLG, nullptr);
                    sTree.setProperty("lemf", step.pLockEqMF, nullptr);
                    sTree.setProperty("lemg", step.pLockEqMG, nullptr);
                    sTree.setProperty("lehf", step.pLockEqHF, nullptr);
                    sTree.setProperty("lehg", step.pLockEqHG, nullptr);
                    sTree.setProperty("lcthr", step.pLockCThr, nullptr);
                    sTree.setProperty("lcrat", step.pLockCRat, nullptr);
                    sTree.setProperty("lcatk", step.pLockCAtk, nullptr);
                    sTree.setProperty("lcrel", step.pLockCRel, nullptr);
                    sTree.setProperty("lcmg",  step.pLockCMg,  nullptr);
                    sTree.setProperty("lift", step.pLockIfxType, nullptr);
                    sTree.setProperty("lif1", step.pLockIfx1, nullptr);
                    sTree.setProperty("lif2", step.pLockIfx2, nullptr);
                    sTree.setProperty("lif3", step.pLockIfx3, nullptr);
                    sTree.setProperty("lif4", step.pLockIfx4, nullptr);
                    sTree.setProperty("lsc", step.pLockSendC, nullptr);
                    sTree.setProperty("lsd", step.pLockSendD, nullptr);
                }
                tTree.appendChild(sTree, nullptr);
            }
        }
        pTree.appendChild(tTree, nullptr);
    }
    return pTree;
}

static void deserializePatternRaw(f64::PatternData& pat, const juce::ValueTree& pTree)
{
    pat.name = pTree.getProperty("name", pat.name).toString();
    for (int t = 0; t < pTree.getNumChildren(); ++t)
    {
        auto tTree = pTree.getChild(t);
        const int tIdx = tTree.getProperty("idx", t);
        if (tIdx >= 0 && tIdx < 8)
        {
            auto& trk = pat.tracks[(size_t) tIdx];
            trk.name = tTree.getProperty("name", trk.name).toString();
            trk.defaultPad = tTree.getProperty("pad", trk.defaultPad);
            trk.stepCount = f64::clampRange((int) tTree.getProperty("len", 16), 1, 64);
            trk.speedMultiplier = (float) tTree.getProperty("speed", 1.0f);
            trk.swing = tTree.getProperty("swing", 0.f);
            trk.mute = tTree.getProperty("mute", false);
            trk.solo = tTree.getProperty("solo", false);

            for (auto& s : trk.steps)
            {
                s.active = false;
                s.hasLocks = false;
            }

            for (int s = 0; s < tTree.getNumChildren(); ++s)
            {
                auto sTree = tTree.getChild(s);
                const int sIdx = sTree.getProperty("idx", s);
                if (sIdx >= 0 && sIdx < 64)
                {
                    auto& step = trk.steps[(size_t) sIdx];
                    step.active = sTree.getProperty("act", true);
                    step.velocity = sTree.getProperty("vel", 0.85f);
                    step.padOverride = sTree.getProperty("pad", -1);
                    step.probability = sTree.getProperty("prob", 1.0f);
                    step.ratchet = juce::jlimit(1, 8, (int)sTree.getProperty("ratch", 1));
                    step.microtiming = sTree.getProperty("mtime", 0.0f);
                    step.condition = juce::jlimit(0, f64::StepCondition::count - 1, (int) sTree.getProperty("cond", 0));
                    step.hasLocks = sTree.getProperty("hl", false);
                    if (step.hasLocks)
                    {
                        step.lockMask = (uint64_t) (juce::int64) sTree.getProperty("lm", (juce::int64) 0);
                        if (step.lockMask == 0)
                            step.lockMask = ~0ULL;
                        step.pLockPitch = sTree.getProperty("lp", 0.0f);
                        step.pLockDecay = sTree.getProperty("ld", 1.0f);
                        step.pLockTone  = sTree.getProperty("lt", 0.5f);
                        step.pLockDrive = sTree.getProperty("ldrv", 0.0f);
                        step.pLockSendA = sTree.getProperty("lsa", 0.0f);
                        step.pLockSendB = sTree.getProperty("lsb", 0.0f);
                        step.pLockLevel = sTree.getProperty("lvl", 1.0f);
                        step.pLockPan   = sTree.getProperty("lpan", 0.0f);
                        step.pLockP2    = sTree.getProperty("lp2", 0.5f);
                        step.pLockP3    = sTree.getProperty("lp3", 0.5f);
                        step.pLockP4    = sTree.getProperty("lp4", 0.5f);
                        step.pLockP5    = sTree.getProperty("lp5", 0.5f);
                        step.pLockModAmt = sTree.getProperty("lmod", 1.0f);

                        step.pLockVcfType = sTree.getProperty("lvt", 0);
                        step.pLockVcfCut  = sTree.getProperty("lvc", 20000.f);
                        step.pLockVcfRes  = sTree.getProperty("lvr", 0.707f);
                        step.pLockVcfEnv  = sTree.getProperty("lve", 0.0f);
                        step.pLockVcfDrive = sTree.getProperty("lvd", 0.f);
                        step.pLockEqLF    = sTree.getProperty("lelf", 200.f);
                        step.pLockEqLG    = sTree.getProperty("lelg", 0.0f);
                        step.pLockEqMF    = sTree.getProperty("lemf", 1000.f);
                        step.pLockEqMG    = sTree.getProperty("lemg", 0.0f);
                        step.pLockEqHF    = sTree.getProperty("lehf", 8000.f);
                        step.pLockEqHG    = sTree.getProperty("lehg", 0.0f);
                        step.pLockCThr    = sTree.getProperty("lcthr", 0.0f);
                        step.pLockCRat    = sTree.getProperty("lcrat", 1.0f);
                        step.pLockCAtk    = sTree.getProperty("lcatk", 5.0f);
                        step.pLockCRel    = sTree.getProperty("lcrel", 100.0f);
                        step.pLockCMg     = sTree.getProperty("lcmg", 0.0f);
                        step.pLockIfxType = sTree.getProperty("lift", 0);
                        step.pLockIfx1    = sTree.getProperty("lif1", 0.5f);
                        step.pLockIfx2    = sTree.getProperty("lif2", 0.5f);
                        step.pLockIfx3    = sTree.getProperty("lif3", 0.5f);
                        step.pLockIfx4    = sTree.getProperty("lif4", 0.5f);
                        step.pLockSendC   = sTree.getProperty("lsc", 0.0f);
                        step.pLockSendD   = sTree.getProperty("lsd", 0.0f);
                    }
                }
            }
        }
    }
}

juce::ValueTree StepSequencer::serializePattern(int p) const
{
    if (p < 0 || p >= 16) return {};
    std::lock_guard<std::mutex> lock(seqMutex);
    return serializePatternRaw(patterns[(size_t) p], p);
}

void StepSequencer::deserializePattern(int pIdx, const juce::ValueTree& pTree)
{
    if (pIdx < 0 || pIdx >= 16 || ! pTree.isValid()) return;
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        deserializePatternRaw(patterns[(size_t) pIdx], pTree);
    }
    bumpPatternVersion();
}

juce::ValueTree StepSequencer::serialize() const
{
    std::lock_guard<std::mutex> lock(seqMutex);
    juce::ValueTree tree("SEQUENCER");
    tree.setProperty("curPat", currentPatternIdx.load(), nullptr);
    tree.setProperty("mode", (int) playMode.load(), nullptr);

    juce::ValueTree patsTree("PATTERNS");
    for (size_t p = 0; p < 16; ++p)
        patsTree.appendChild(serializePatternRaw(patterns[p], (int) p), nullptr);
    tree.appendChild(patsTree, nullptr);

    juce::ValueTree songTree("SONG");
    for (size_t b = 0; b < songSequence.size(); ++b)
    {
        juce::ValueTree bTree("BLOCK");
        bTree.setProperty("pat", songSequence[b].patternIndex, nullptr);
        bTree.setProperty("rep", songSequence[b].repeats, nullptr);
        songTree.appendChild(bTree, nullptr);
    }
    tree.appendChild(songTree, nullptr);

    return tree;
}

void StepSequencer::deserialize(const juce::ValueTree& tree)
{
    if (! tree.isValid()) return;
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        padRecording.store(false);
        recordingBefore.reset();
    }

    currentPatternIdx.store(tree.getProperty("curPat", 0));
    playMode.store((PlayMode) (int) tree.getProperty("mode", 0));

    auto patsTree = tree.getChildWithName("PATTERNS");
    if (patsTree.isValid())
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        for (int p = 0; p < patsTree.getNumChildren(); ++p)
        {
            auto pTree = patsTree.getChild(p);
            const int pIdx = pTree.getProperty("idx", p);
            if (pIdx >= 0 && pIdx < 16)
                deserializePatternRaw(patterns[(size_t) pIdx], pTree);
        }
    }

    auto songTree = tree.getChildWithName("SONG");
    if (songTree.isValid())
    {
        std::lock_guard<std::mutex> lock(seqMutex);
        songSequence.clear();
        for (int b = 0; b < songTree.getNumChildren(); ++b)
        {
            auto bTree = songTree.getChild(b);
            SongBlock sb;
            sb.patternIndex = bTree.getProperty("pat", 0);
            sb.repeats = bTree.getProperty("rep", 1);
            songSequence.push_back(sb);
        }
    }

    bumpPatternVersion();
}

} // namespace f64
