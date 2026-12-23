#pragma once
#include "../PluginProcessor.h"
#include <iostream>
#include <set>

// Step conditions, following the song position, and keeping what was played
static int testConditionsAndCapture()
{
    int failures = 0;
    auto check = [&](bool ok, const char* text) { if (!ok) { ++failures; std::cout << "FAILED: " << text << std::endl; } };

    // 480 samples a block at 48 kHz and 120 BPM: 12.5 blocks a step, 200 blocks a bar
    auto clearAll = [](f64::StepSequencer& seq)
    {
        for (int t = 0; t < 8; ++t) { seq.clearTrack(t); seq.setTrackLength(t, 16); seq.setTrackSpeed(t, 1.f); seq.setTrackSwing(t, 0.f); }
    };
    auto barsWithHits = [](f64::StepSequencer& seq, int bars, int pad)
    {
        std::vector<f64::StepSequencer::TriggerEvent> events;
        std::vector<int> hits((size_t) bars, 0);
        for (int block = 0; block < bars * 200; ++block)
        {
            events.clear();
            seq.process(480, 120., true, events);
            for (const auto& e : events) if (e.pad == pad) ++hits[(size_t) (block / 200)];
        }
        return hits;
    };
    auto ratio = [](int turn, int of)
    {
        for (size_t i = 0; i < f64::StepCondition::ratios.size(); ++i)
            if (f64::StepCondition::ratios[i].turn == turn && f64::StepCondition::ratios[i].of == of) return f64::StepCondition::firstRatio + (int) i;
        return -1;
    };

    auto seq = std::make_unique<f64::StepSequencer>();
    seq->prepare(48000.);
    clearAll(*seq);
    seq->setStepActiveWithPad(0, 4, true, 10); seq->setStepCondition(0, 4, ratio(2, 3));
    seq->setStepActiveWithPad(1, 4, true, 11); seq->setStepCondition(1, 4, f64::StepCondition::First);
    seq->setStepActiveWithPad(2, 4, true, 12); seq->setStepCondition(2, 4, f64::StepCondition::Fill);
    seq->setStepActiveWithPad(3, 0, true, 13); seq->setStepCondition(3, 0, ratio(1, 2)); seq->setStepMicrotiming(3, 0, -0.4f);
    check(barsWithHits(*seq, 6, 10) == std::vector<int>({ 0, 1, 0, 0, 1, 0 }), "2:3 plays the second of every three times");
    seq->resetPlayback();
    check(barsWithHits(*seq, 3, 11) == std::vector<int>({ 1, 0, 0 }), "First plays once after the start");
    seq->resetPlayback();
    check(barsWithHits(*seq, 2, 12) == std::vector<int>({ 0, 0 }), "a fill step is silent without a fill");
    seq->setFill(true); seq->resetPlayback();
    check(barsWithHits(*seq, 2, 12) == std::vector<int>({ 1, 1 }), "a fill step plays during a fill");
    seq->setFill(false); seq->resetPlayback();
    check(barsWithHits(*seq, 4, 13) == std::vector<int>({ 1, 1, 0, 1 }), "an early step counts the time round that it belongs to");

    clearAll(*seq);
    seq->setStepActiveWithPad(0, 1, true, 20); seq->setStepMicrotiming(0, 1, -0.3f);
    seq->resetPlayback();
    check(barsWithHits(*seq, 1, 20) == std::vector<int>({ 1 }), "an early second step does not play twice after the start");

    seq->setStepCondition(0, 1, ratio(3, 4));
    auto copy = std::make_unique<f64::StepSequencer>();
    copy->deserialize(seq->serialize());
    check(copy->pattern(0).tracks[0].steps[1].condition == ratio(3, 4), "conditions are saved");
    std::set<juce::String> names;
    for (int i = 0; i < f64::StepCondition::count; ++i) names.insert(f64::StepCondition::longName(i));
    check((int) names.size() == f64::StepCondition::count, "every condition has its own name");

    // Starting anywhere gives the same steps as playing from the top
    clearAll(*seq);
    for (int s = 0; s < 7; ++s) seq->setStepActiveWithPad(0, s, true, 30 + s);
    seq->setTrackLength(0, 7);
    seq->setTrackSpeed(0, 1.5f);
    seq->setStepCondition(0, 3, ratio(1, 2));
    auto run = [&](double from, double to)
    {
        std::vector<std::pair<int, int>> hits;
        std::vector<f64::StepSequencer::TriggerEvent> events;
        const int first = (int) std::round(from * 24000.), last = (int) std::round(to * 24000.);
        for (int at = first; at < last; at += 480)
        {
            events.clear();
            seq->process(480, 120., true, events);
            for (const auto& e : events) hits.push_back({ (at + e.pos + 4) / 8, e.pad });
        }
        return hits;
    };
    seq->resetPlayback();
    auto whole = run(0., 20.);
    seq->seek(11.3, 120.);
    auto part = run(11.3, 20.);
    whole.erase(std::remove_if(whole.begin(), whole.end(), [](const auto& h) { return h.first < (int) (11.3 * 3000.); }), whole.end());
    bool same = whole.size() == part.size() && ! part.empty();
    for (size_t i = 0; same && i < part.size(); ++i) same = whole[i].second == part[i].second && std::abs(whole[i].first - part[i].first) <= 1;
    check(same, "starting in the middle of a song plays what belongs there");

    seq->setSongSequence({ { 2, 2 }, { 5, 1 } });
    seq->setPlayMode(f64::StepSequencer::MODE_SONG);
    seq->seek(4. * 5., 120.); // sixth bar of a three-bar song
    check(seq->getSongBlockIndex() == 1, "song mode finds its block from the song position");

    // The processor: what was heard can be dragged out
    struct Head : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm(120.); p.setPpqPosition(ppq); p.setIsPlaying(playing); return p; }
        double ppq = 0.; bool playing = true;
    } head;
    auto proc = std::make_unique<f64::Forge64Processor>();
    proc->setPlayConfigDetails(0, 2, 48000., 480);
    proc->setPlayHead(&head);
    proc->prepareToPlay(48000., 480);
    auto& s2 = proc->getSequencer();
    clearAll(s2);
    s2.setStepActiveWithPad(0, 0, true, 0);
    s2.setStepActiveWithPad(1, 6, true, 5);
    juce::AudioBuffer<float> buffer(proc->getTotalNumOutputChannels(), 480);
    auto play = [&](double beats)
    {
        for (int i = 0; i < juce::roundToInt(beats * 50.); ++i)
        {
            juce::MidiBuffer midi;
            proc->processBlock(buffer, midi);
            if (head.playing) head.ppq += 0.02;
        }
    };
    check(proc->getPlayedMidi(1).numNotes == 0 && proc->getPlayedAudio().getLastBars(1).left.empty(), "nothing to drag before playing");
    head.ppq = 8.;
    play(12.);
    const auto clip = proc->getPlayedMidi(2);
    std::vector<std::pair<double, int>> notes;
    for (const auto* e : clip.sequence) if (e->message.isNoteOn()) notes.push_back({ e->message.getTimeStamp(), e->message.getNoteNumber() });
    check(notes.size() == 4 && std::abs(notes[0].first) < 0.001 && std::abs(notes[1].first - 1.5) < 0.001
              && std::abs(notes[2].first - 4.) < 0.001 && notes[0].second == 36 && notes[1].second == 41, "the last bars come out as MIDI on the pads' notes");

    head.playing = false;
    play(4.);
    const auto audio = proc->getPlayedAudio().getLastBars(2);
    check(audio.left.size() == 192000, "two bars of audio have the right length");
    auto rms = [&](size_t from, size_t to) { double sum = 0.; for (size_t i = from; i < to; ++i) sum += (double) audio.left[i] * audio.left[i]; return std::sqrt(sum / (double) (to - from)); };
    check(audio.left.size() == 192000 && rms(0, 4000) > 0.001 && std::abs(rms(0, 4000) / rms(96000, 100000) - 1.) < 0.5, "both bars of audio start with the kick");
    const auto file = juce::File::createTempFile(".wav");
    juce::WavAudioFormat wav;
    check(AudioCapture::writeFile(audio, file), "audio clip is written");
    std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(file.createInputStream().release(), true));
    check(reader != nullptr && reader->lengthInSamples == 192000 && reader->numChannels == 2 && reader->bitsPerSample == 24 && reader->sampleRate == 48000., "audio clip is a 24-bit stereo WAV");
    if (reader)
    {
        juce::AudioBuffer<float> read(2, 4000);
        reader->read(&read, 0, 4000, 0, true, true);
        float worst = 0.f;
        for (int i = 0; i < 4000; ++i) worst = juce::jmax(worst, std::abs(read.getSample(0, i) - juce::jlimit(-1.f, 1.f, audio.left[(size_t) i])));
        check(worst < 1.0e-6f, "audio clip holds the same samples");
    }
    reader.reset();
    file.deleteFile();
    std::cout << "Conditions, song position and capture tests: " << failures << " failures." << std::endl;
    return failures ? 1 : 0;
}
