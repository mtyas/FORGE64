#pragma once

// Sample layers (velocity, round robin, random), slicing a loop across pads, and dropped files.
static int testSampleLayersAndSlices()
{
    int failures = 0;
    auto check = [&](bool ok, const juce::String& message)
    {
        if (! ok) { ++failures; std::cout << "FAILED: " << message << std::endl; }
    };
    const auto folder = juce::File::createTempFile("forge64-layers");
    folder.createDirectory();
    auto write = [&](const juce::String& name, const juce::AudioBuffer<float>& audio)
    {
        const auto file = folder.getChildFile(name);
        juce::WavAudioFormat format;
        auto stream = file.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(), 48000., (unsigned) audio.getNumChannels(), 24, {}, 0));
        stream.release();
        writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
        return file;
    };

    // Three samples that can be told apart by their pitch
    const double pitches[3] = { 500., 1500., 4000. };
    juce::Array<juce::File> files;
    for (int k = 0; k < 3; ++k)
    {
        juce::AudioBuffer<float> tone(1, 4800);
        for (int i = 0; i < tone.getNumSamples(); ++i)
            tone.setSample(0, i, .3f * (float) std::sin(juce::MathConstants<double>::twoPi * pitches[k] * i / 48000.));
        files.add(write("tone" + juce::String(k) + ".wav", tone));
    }

    constexpr int blockSize = 512;
    auto start = [&](f64::Forge64Processor& p)
    {
        p.setPlayConfigDetails(0, 2, 48000., blockSize);
        p.prepareToPlay(48000., blockSize);
        auto& master = p.getAuxManager().masterParams;
        master.compOn = master.eqOn = master.driveOn = master.limiterOn = false;
        for (auto& aux : p.getAuxManager().auxParams) aux.enabled = false;
    };
    auto processor = std::make_unique<f64::Forge64Processor>();
    start(*processor);
    auto& grid = processor->grid();

    // Plays a pad's MIDI note and says which of the three samples was heard, by its zero crossings
    auto heard = [&](f64::Forge64Processor& p, int pad, int velocity)
    {
        auto* note = p.getAPVTS().getRawParameterValue(f64::padParamId(pad, "mnote"));
        juce::AudioBuffer<float> audio(2, blockSize);
        int crossings = 0;
        float last = 0.f;
        for (int block = 0; block < 24; ++block)
        {
            juce::MidiBuffer midi;
            if (block == 0) midi.addEvent(juce::MidiMessage::noteOn(1, (int) note->load(), (juce::uint8) velocity), 0);
            if (block == 1) midi.addEvent(juce::MidiMessage::noteOff(1, (int) note->load()), 0);
            p.processBlock(audio, midi);
            if (block < 1 || block > 6) continue;
            for (int i = 0; i < blockSize; ++i)
            {
                const float x = audio.getSample(0, i);
                if ((x > 0.f) != (last > 0.f)) ++crossings;
                last = x;
            }
        }
        const double hz = crossings * 48000. / (2. * 6 * blockSize);
        for (int k = 0; k < 3; ++k)
            if (std::abs(hz - pitches[k]) < pitches[k] * .1)
                return k;
        return -1;
    };

    check(! grid.loadSamples(0, { folder.getChildFile("missing.wav") }), "a missing file is refused");
    check(grid.getNumLayers(0) == 0, "and changes nothing");
    check(grid.loadSamples(0, files) && grid.getNumLayers(0) == 3, "several files make layers");
    check((int) processor->getAPVTS().getRawParameterValue(f64::padParamId(0, "src"))->load() == f64::SRC_SAMPLE,
          "loading a sample switches the pad to sample playback");

    auto results = [&](f64::Forge64Processor& p, std::initializer_list<int> velocities)
    {
        juce::String s;
        for (int v : velocities) s << heard(p, 0, v);
        return s;
    };
    auto velocityOrder = results(*processor, { 10, 40, 60, 80, 90, 127 });
    check(velocityOrder == "001122", "velocity picks the layer: " + velocityOrder);

    grid.padState(0).setProperty("layerMode", f64::LAYER_ROUND_ROBIN, nullptr);
    auto turns = results(*processor, { 100, 100, 100, 100, 100, 100 });
    check(turns == "012012", "round robin takes turns: " + turns);

    grid.padState(0).setProperty("layerMode", f64::LAYER_RANDOM, nullptr);
    auto chance = results(*processor, { 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100 });
    bool repeats = false;
    for (int i = 1; i < chance.length(); ++i) repeats = repeats || chance[i] == chance[i - 1];
    check(! repeats && chance.contains("0") && chance.contains("1") && chance.contains("2"), "random uses all of them and never repeats: " + chance);

    // Saved with the project, copied with the pad, and gone after clearing
    grid.padState(0).setProperty("layerMode", f64::LAYER_VELOCITY, nullptr);
    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    auto restored = std::make_unique<f64::Forge64Processor>();
    start(*restored);
    restored->setStateInformation(saved.getData(), (int) saved.getSize());
    check(restored->grid().getNumLayers(0) == 3, "layers come back with the project");
    const auto after = results(*restored, { 10, 60, 127 });
    check(after == "012", "and play the same: " + after);
    grid.copyPad(0, 1);
    check(grid.getNumLayers(1) == 3, "copying a pad copies its layers");
    grid.clearLayers(1);
    check(grid.getNumLayers(1) == 1 && grid.getNumLayers(0) == 3, "extra layers can be removed from one pad");
    grid.clearSample(0);
    check(grid.getNumLayers(0) == 0, "clearing the sample clears its layers");

    // A loop with hits of different loudness at known times
    const int hits[8] = { 0, 12000, 24000, 30000, 36000, 48000, 60000, 72000 };
    juce::AudioBuffer<float> loop(2, 96000);
    loop.clear();
    juce::Random random(64);
    for (int h = 0; h < 8; ++h)
        for (int i = 0; i < 9000; ++i)
        {
            const float level = (h % 2 ? .25f : .8f) * std::exp(-(float) i / 1800.f);
            const float x = level * (h % 2 ? random.nextFloat() * 2.f - 1.f : (float) std::sin(i * .012));
            for (int c = 0; c < 2; ++c)
                loop.addSample(c, hits[h] + i, x * (c ? .7f : 1.f));
        }
    const auto loopFile = write("break.wav", loop);
    const auto found = f64::findHits(loop, 48000., 16);
    bool right = found.size() == 8;
    for (size_t i = 0; right && i < found.size(); ++i)
        right = std::abs(found[i] - hits[i]) <= 480;
    check(right, "every hit is found within 10 ms (" + juce::String((int) found.size()) + " found)");
    check(f64::findHits(loop, 48000., 4).size() == 4, "no more slices than asked for");
    juce::AudioBuffer<float> silence(1, 48000);
    silence.clear();
    check(f64::findHits(silence, 48000., 16).size() == 1, "silence has no hits");

    const auto below = grid.padState(15).getProperty("name").toString(), above = grid.padState(24).getProperty("name").toString();
    grid.loadSamples(16, { loopFile });
    check(grid.countSlices(16) == 8 && grid.sliceAcrossPads(16) == 8, "the loop is spread over eight pads");
    check(grid.padState(15).getProperty("name").toString() == below && grid.padState(24).getProperty("name").toString() == above, "other pads are left alone");
    double edge = 0.;
    bool joined = true;
    for (int i = 0; i < 8; ++i)
    {
        const auto st = grid.padState(16 + i);
        joined = joined && std::abs((double) st.getProperty("sampleStart") - edge) < 1.0e-9;
        edge = st.getProperty("sampleEnd");
    }
    check(joined && std::abs(edge - 1.) < 1.0e-9, "the slices cover the loop without gaps");
    check((int) processor->getAPVTS().getRawParameterValue(f64::padParamId(20, "chok"))->load() == f64::kNumChokes, "slices cut each other");
    check(grid.sliceAcrossPads(60) == 0, "a pad without a sample cannot be sliced");
    grid.loadSamples(60, { loopFile });
    check(grid.sliceAcrossPads(60) == 4, "slicing stops at the last pad");

    // Ducking: a steady pad gets quieter at the source pad's hit and comes back, also when the source is muted
    auto ducked = std::make_unique<f64::Forge64Processor>();
    start(*ducked);
    juce::AudioBuffer<float> steady(1, 96000);
    for (int i = 0; i < steady.getNumSamples(); ++i)
        steady.setSample(0, i, .3f * (float) std::sin(juce::MathConstants<double>::twoPi * 1000. * i / 48000.));
    ducked->grid().loadSamples(2, { write("steady.wav", steady) });
    ducked->grid().padState(0).setProperty("mute", true, nullptr);
    ducked->grid().padState(2).setProperty("duckAmount", 0.75, nullptr);
    ducked->grid().padState(2).setProperty("duckRelease", 0.2, nullptr);
    std::vector<float> curves[2];
    for (int run = -1; run < 2; ++run) // the first run only settles the smoothed controls
    {
        const int on = juce::jmax(0, run);
        curves[on].clear();
        ducked->grid().padState(2).setProperty("duckBy", on, nullptr);
        juce::AudioBuffer<float> audio(2, 480);
        for (int block = 0; block < 260; ++block)
        {
            juce::MidiBuffer midi;
            auto note = [&](int pad) { return (int) ducked->getAPVTS().getRawParameterValue(f64::padParamId(pad, "mnote"))->load(); };
            if (block == 0) midi.addEvent(juce::MidiMessage::noteOn(1, note(2), 1.f), 0);
            if (block == 40) midi.addEvent(juce::MidiMessage::noteOn(1, note(0), 1.f), 0);
            ducked->processBlock(audio, midi);
            curves[on].push_back(audio.getRMSLevel(0, 0, 480));
        }
    }
    auto ratio = [&](int block) { return curves[1][(size_t) block] / juce::jmax(1.e-6f, curves[0][(size_t) block]); };
    check(curves[0][30] > .01f && std::abs(ratio(30) - 1.f) < .02f, "no ducking before the hit: " + juce::String(curves[0][30], 4) + " " + juce::String(curves[1][30], 4));
    check(std::abs(ratio(41) - .25f) < .05f, "75 % ducking after the hit: " + juce::String(ratio(41), 3));
    check(ratio(50) > .4f && ratio(50) < .85f, "on its way back after 100 ms: " + juce::String(ratio(50), 3));
    check(std::abs(ratio(63) - 1.f) < .02f, "back after the release: " + juce::String(ratio(63), 3));

    folder.deleteRecursively();
    std::cout << "Sample layer and slice tests: " << failures << " failures." << std::endl;
    return failures ? 1 : 0;
}
