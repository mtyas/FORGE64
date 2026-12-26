#pragma once
#include "../PluginEditor.h"

// What the window promises: pictures of pads nobody has played yet, FOLLOW KEYS, samples that their knobs never play,
// dropping files, and the browsers for kits, banks, sounds and patterns
static int testWindowFeatures()
{
    int failures = 0;
    auto check = [&](bool ok, const juce::String& message)
    {
        if (!ok) { ++failures; std::cout << "FAILED: " << message << std::endl; }
    };
    constexpr int blockSize = 256;
    auto owned = std::make_unique<f64::Forge64Processor>();
    auto& proc = *owned;
    proc.setPlayConfigDetails(0, 2, 48000., blockSize);
    proc.prepareToPlay(48000., blockSize);
    juce::AudioBuffer<float> audio(2, blockSize);
    juce::MidiBuffer midi;
    auto loudest = [&](int blocks)
    {
        float peak = 0.f;
        for (int b = 0; b < blocks; ++b)
        {
            audio.clear();
            proc.processBlock(audio, midi);
            midi.clear();
            peak = std::max(peak, audio.getMagnitude(0, blockSize));
        }
        return peak;
    };

    // --- The picture of a pad that has not been played is the picture of its hit
    {
        auto& previews = proc.previews();
        for (int pad = 0; pad < 16; ++pad)
            previews.follow(pad);
        check(previews.finish(0, 16), "the pads are drawn before they are played");
        for (int pad : { 0, 2, 5, 9 })
        {
            f64::PadPreview::Shape before {}, after {};
            check(previews.get(pad, before), "a picture of pad " + juce::String(pad + 1));
            proc.triggerAudition(pad, 0.9f);
            check(loudest(500) > 0.001f, "pad " + juce::String(pad + 1) + " sounds");
            auto& played = proc.grid().runtime(pad).shape;
            double both = 0., a = 0., b = 0.;
            for (size_t i = 0; i < before.size(); ++i)
            {
                after[i] = played[i].load();
                both += before[i] * after[i];
                a += before[i] * before[i];
                b += after[i] * after[i];
            }
            check(a > 0. && b > 0. && both / std::sqrt(a * b) > 0.9, "the picture of pad " + juce::String(pad + 1) + " looks like its hit");
        }
    }

    std::unique_ptr<juce::AudioProcessorEditor> window(proc.createEditor());
    auto* editor = dynamic_cast<f64::Forge64Editor*>(window.get());
    check(editor != nullptr, "the window opens");
    if (editor == nullptr) return failures;
    auto padEditor = [editor]() -> f64::PadEditor*
    {
        for (auto* c : editor->getCanvas().getChildren())
            if (auto* p = dynamic_cast<f64::PadEditor*>(c)) return p;
        return nullptr;
    };

    // --- FOLLOW KEYS
    editor->setPage(f64::Forge64Editor::Page_PadEdit);
    check(padEditor() != nullptr && padEditor()->padIndex() == 0, "the pad page opens on pad 1");
    auto play = [&](int note)
    {
        midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), 0);
        midi.addEvent(juce::MidiMessage::noteOff(1, note), 100);
        loudest(1);
        editor->followPlayedPad();
    };
    play(38);
    check(padEditor()->padIndex() == 0, "the page stays on its pad while FOLLOW KEYS is off");
    proc.editorFollowsMidi = true;
    play(38);
    check(padEditor()->padIndex() == 2, "the page goes to the pad that is played");
    play(36 + 20);
    check(padEditor()->padIndex() == 20, "also in another bank");
    proc.triggerAudition(3);
    loudest(1);
    editor->followPlayedPad();
    check(padEditor()->padIndex() == 20, "a pad played with the mouse does not move the page");
    proc.editorFollowsMidi = false;
    play(36);
    check(padEditor()->padIndex() == 20, "switched off, it stays again");

    // --- Dropped files, and knobs that leave the sample quiet
    const auto folder = juce::File::createTempFile("forge64-window");
    folder.createDirectory();
    const auto file = folder.getChildFile("Dropped tone.wav");
    {
        juce::AudioBuffer<float> wave(1, 24000);
        for (int i = 0; i < wave.getNumSamples(); ++i)
            wave.setSample(0, i, .3f * std::sin(juce::MathConstants<float>::twoPi * 330.f * (float) i / 48000.f));
        juce::WavAudioFormat format;
        auto stream = file.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer(stream ? format.createWriterFor(stream.get(), 48000., 1, 16, {}, 0) : nullptr);
        check(writer != nullptr, "a file to drop");
        if (writer == nullptr) return failures;
        stream.release();
        writer->writeFromAudioSampleBuffer(wave, 0, wave.getNumSamples());
    }
    const auto text = folder.getChildFile("Notes.txt");
    text.replaceWithText("not audio");
    auto* page = padEditor();
    check(! page->isInterestedInFileDrag({ text.getFullPathName() }), "a text file is not taken");
    check(page->isInterestedInFileDrag({ file.getFullPathName() }), "the whole pad page takes audio files");
    page->filesDropped({ file.getFullPathName() }, 10, 10);
    check(proc.grid().padState(20).getProperty("sample").toString() == file.getFullPathName(), "the dropped file is on the pad");
    check(juce::roundToInt(proc.getAPVTS().getRawParameterValue(f64::padParamId(20, "src"))->load()) == f64::SRC_SAMPLE, "and the pad plays it");
    check(loudest(20) > 0.01f, "it is heard once when it is dropped");
    loudest(2000); // its reverb too
    const float rest = loudest(20);
    check(rest < 0.001f, "then it is quiet, not " + juce::String(rest, 5));
    std::vector<f64::ModRingKnob*> knobs;
    const std::function<void(juce::Component&)> findKnobs = [&](juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* k = dynamic_cast<f64::ModRingKnob*>(child); k != nullptr && k->isVisible()) knobs.push_back(k);
            findKnobs(*child);
        }
    };
    findKnobs(*page);
    check(knobs.size() > 20, "the page has its knobs");
    for (auto* k : knobs)
    {
        const double was = k->getValue();
        if (k->onDragStart) k->onDragStart();
        k->setValue(k->getMinimum() + 0.4 * (k->getMaximum() - k->getMinimum()), juce::sendNotificationSync);
        if (k->onDragEnd) k->onDragEnd();
        k->setValue(was, juce::sendNotificationSync);
    }
    const float touched = loudest(40);
    check(touched < 0.001f, "no knob plays the sample, but there is " + juce::String(touched, 5));

    // --- The four points of a sample
    auto& grid = proc.grid();
    auto state = grid.padState(20);
    proc.getUndoManager().beginNewTransaction();
    grid.setSamplePoint(20, "sampleStart", 0.25);
    proc.getUndoManager().beginNewTransaction();
    grid.setSamplePoint(20, "sampleEnd", 0.1);
    check((double) state.getProperty("sampleEnd") > 0.25, "the end stays behind the start");
    proc.getUndoManager().undo();
    check(std::abs((double) state.getProperty("sampleEnd", 1.0) - 1.0) < 1e-6 && std::abs((double) state.getProperty("sampleStart") - 0.25) < 1e-6, "Undo brings back one point at a time");

    // --- Kits, banks, sounds and patterns
    const auto kits = f64::PresetManager::listKits();
    const auto banks = f64::PresetManager::listBanks();
    const auto patterns = f64::SequencePresetManager::list();
    const auto& sounds = f64::ModulePresetManager::getAllSounds();
    check(! kits.empty() && ! banks.empty() && ! patterns.empty() && ! sounds.empty(), "every browser has something to offer");
    for (const auto& e : kits) check(e.name.isNotEmpty() && e.category.isNotEmpty(), "every kit has a name and a category");
    for (const auto& e : banks) check(e.name.isNotEmpty() && e.category.isNotEmpty(), "every bank has a name and a category");
    for (const auto& e : patterns) check(e.name.isNotEmpty() && e.category.isNotEmpty(), "every pattern has a name and a category");
    for (const auto& e : sounds) check(e.displayName.isNotEmpty() && e.category.isNotEmpty(), "every sound has a name and a category");
    for (const auto& e : patterns)
        check(f64::SequencePresetManager::load(e, proc.getSequencer()), "pattern " + e.name + " loads");

    auto* tune = proc.getAPVTS().getParameter(f64::padParamId(0, "tune"));
    tune->setValueNotifyingHost(0.31f);
    state.setProperty("name", "Mine", nullptr);
    for (const auto& e : banks)
        check(proc.changeEverything([&] { return proc.presets().loadBank(e.file, 0); }), "bank " + e.name + " loads");
    check(proc.undoLastChange(), "loading a bank can be undone");
    for (size_t i = 1; i < banks.size() && i < 8; ++i)
        proc.undoLastChange();
    if (banks.size() <= 8)
        check(std::abs(tune->getValue() - 0.31f) < 0.01f, "Undo brings back the pads that a bank replaced");
    tune->setValueNotifyingHost(0.27f);
    check(proc.changeEverything([&] { proc.loadFactoryKit(0); return true; }), "a factory kit loads");
    check(grid.padState(20).getProperty("name").toString() != "Mine", "the kit brings its own pads");
    {
        auto fresh = std::make_unique<f64::Forge64Processor>();
        fresh->setPlayConfigDetails(0, 2, 48000., blockSize);
        fresh->prepareToPlay(48000., blockSize);
        fresh->loadFactoryKit(0);
        bool same = true;
        for (int pad = 0; pad < f64::kNumPads; ++pad)
        {
            same = same && grid.padState(pad).isEquivalentTo(fresh->grid().padState(pad));
            for (const auto& def : f64::kPadParams)
                same = same && juce::approximatelyEqual(proc.getAPVTS().getParameter(f64::padParamId(pad, def.base))->getValue(),
                                                        fresh->getAPVTS().getParameter(f64::padParamId(pad, def.base))->getValue());
        }
        check(same, "a factory kit is the same over samples and other banks as in a new project");
        check(grid.runtime(20).sample == nullptr, "and the samples are gone");
    }
    proc.undoLastChange();
    check(grid.runtime(20).sample != nullptr, "Undo loads the sample again");
    check(std::abs(tune->getValue() - 0.27f) < 0.01f && grid.padState(20).getProperty("name").toString() == "Mine", "Undo brings back everything that a kit replaced");

    // --- Renaming never replaces another preset
    const auto one = folder.getChildFile("One.kit"), two = folder.getChildFile("Two.kit");
    one.replaceWithText("1");
    two.replaceWithText("2");
    check(! f64::PresetManager::renameFile(one, "Two") && one.existsAsFile() && two.loadFileAsString() == "2", "a rename does not replace another preset");
    check(f64::PresetManager::renameFile(one, "Three") && folder.getChildFile("Three.kit").existsAsFile(), "a rename to a free name works");

    window.reset();
    folder.deleteRecursively();
    std::cout << "Window features: " << failures << " failures" << std::endl;
    return failures;
}
