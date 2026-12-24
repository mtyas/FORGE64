#pragma once

// Chromatic pads: chords, the pitch wheel, and MPE
static int testChromaticBend()
{
    int failures = 0;
    auto check = [&](bool ok, const juce::String& message)
    {
        if (! ok) { ++failures; std::cout << "FAILED: " << message << std::endl; }
    };
    const auto file = juce::File::createTempFile(".wav");
    {
        juce::AudioBuffer<float> tone(1, 96000);
        for (int i = 0; i < tone.getNumSamples(); ++i)
            tone.setSample(0, i, .2f * (float) std::sin(juce::MathConstants<double>::twoPi * 500. * i / 48000.));
        juce::WavAudioFormat format;
        auto stream = file.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(), 48000., 1, 24, {}, 0));
        stream.release();
        writer->writeFromAudioSampleBuffer(tone, 0, tone.getNumSamples());
    }

    constexpr int blockSize = 512;
    auto set = [](f64::Forge64Processor& p, const char* id, float value)
    {
        auto* parameter = p.getAPVTS().getParameter(f64::padParamId(0, id));
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };
    auto make = [&]
    {
        auto p = std::make_unique<f64::Forge64Processor>();
        p->setPlayConfigDetails(0, 2, 48000., blockSize);
        p->prepareToPlay(48000., blockSize);
        auto& master = p->getAuxManager().masterParams;
        master.compOn = master.eqOn = master.driveOn = master.limiterOn = false;
        for (auto& aux : p->getAuxManager().auxParams) aux.enabled = false;
        p->grid().loadSamples(0, { file });
        set(*p, "pmode", 1.f);
        set(*p, "mchan", 3.f);
        set(*p, "mnote", 60.f);
        set(*p, "ssus", 1.f);
        return p;
    };
    // Plays the events at the start, and returns half a second of sound
    using Events = std::vector<std::pair<int, juce::MidiMessage>>;
    auto play = [&](f64::Forge64Processor& p, const Events& events, int length = 24576)
    {
        juce::AudioBuffer<float> all(2, length), audio(2, blockSize);
        for (int at = 0; at < length; at += blockSize)
        {
            juce::MidiBuffer midi;
            for (const auto& [pos, m] : events)
                if (pos >= at && pos < at + blockSize) midi.addEvent(m, pos - at);
            audio.clear();
            p.processBlock(audio, midi);
            for (int c = 0; c < 2; ++c) all.copyFrom(c, at, audio, c, 0, blockSize);
        }
        return all;
    };
    auto tone = [](const juce::AudioBuffer<float>& b, double hz, int from = 12288, int length = 12288)
    {
        double re = 0., im = 0.;
        for (int i = 0; i < length; ++i)
        {
            const double w = .5 - .5 * std::cos(juce::MathConstants<double>::twoPi * i / length), x = b.getSample(0, from + i);
            re += w * x * std::cos(juce::MathConstants<double>::twoPi * hz * i / 48000.);
            im += w * x * std::sin(juce::MathConstants<double>::twoPi * hz * i / 48000.);
        }
        return 4. * std::hypot(re, im) / length;
    };
    const auto hz = [](double semitones) { return 500. * std::pow(2., semitones / 12.); };
    const auto on = [](int chan, int note) { return juce::MidiMessage::noteOn(chan, note, (juce::uint8) 127); };
    const auto wheel = [](int chan, double amount) { return juce::MidiMessage::pitchWheel(chan, juce::jlimit(0, 16383, 8192 + (int) std::round(amount * 8192.))); };

    {
        auto p = make();
        const auto one = tone(play(*p, { { 0, on(3, 60) } }), 500.);
        p = make();
        const auto chord = play(*p, { { 0, on(3, 60) }, { 0, on(3, 64) }, { 0, on(3, 67) }, { 0, on(3, 72) } });
        double least = 1e9;
        for (const int n : { 0, 4, 7, 12 }) least = std::min(least, tone(chord, hz(n)));
        check(one > .02 && least > .9 * one, "a chromatic pad plays all four notes of a chord: " + juce::String(least / one, 3));
        const auto after = play(*p, { { 0, juce::MidiMessage::noteOff(3, 64) } });
        juce::ignoreUnused(after);
        set(*p, "srel", 0.f);
        const auto released = play(*p, {});
        check(tone(released, hz(4)) < .02 * one && tone(released, hz(7)) > .9 * one, "each key releases its own note");

        p = make();
        check(tone(play(*p, { { 0, on(3, 60) }, { 0, wheel(3, 1.) } }), 500.) > .95 * one, "the pitch wheel does nothing until it is switched on");
        p = make();
        p->grid().padState(0).setProperty("bendRange", 12, nullptr);
        const auto bent = play(*p, { { 0, on(3, 60) }, { 100, wheel(3, 1.) } });
        check(tone(bent, 1000.) > .9 * one && tone(bent, 500.) < .02 * one, "the wheel bends by its range");
        const auto back = play(*p, { { 0, juce::MidiMessage::controllerEvent(3, 121, 0) } });
        check(tone(back, 500.) > .9 * one, "Reset All Controllers brings the pitch back");

        // The block size must not matter: a bend starts where its message is
        p = make();
        p->grid().padState(0).setProperty("bendRange", 12, nullptr);
        const auto late = play(*p, { { 0, on(3, 60) }, { 12288 + 300, wheel(3, 1.) } }, 36864);
        int crossings = 0;
        for (int i = 12288; i < 12288 + 300; ++i) crossings += (late.getSample(0, i) > 0.f) != (late.getSample(0, i + 1) > 0.f);
        check(crossings >= 5 && crossings <= 8, "a bend does not start before its message: " + juce::String(crossings));
    }
    {
        auto p = make();
        const auto one = tone(play(*p, { { 0, on(3, 60) } }), 500.);
        p = make();
        p->grid().padState(0).setProperty("mpe", true, nullptr);
        p->grid().padState(0).setProperty("bendRange", 48, nullptr);
        const auto hand = play(*p, { { 0, wheel(5, 2. / 48.) }, { 0, on(5, 60) }, { 0, on(6, 67) }, { 50, wheel(6, -3. / 48.) }, { 0, on(7, 72) }, { 60, juce::MidiMessage::channelPressureChange(7, 127) } });
        check(tone(hand, hz(2)) > .9 * one && tone(hand, hz(0)) < .03 * one, "MPE: one key bends up");
        check(tone(hand, hz(4)) > .9 * one && tone(hand, hz(7)) < .03 * one, "MPE: another one bends down at the same time");
        check(std::abs(tone(hand, hz(12)) / one - 2.) < .1, "MPE: pressure makes its own note louder: " + juce::String(tone(hand, hz(12)) / one, 3));
        const auto all = play(*p, { { 0, wheel(1, 1.) } });
        check(tone(all, hz(4)) > .9 * one && tone(all, hz(6)) > .9 * one, "MPE: channel 1 bends all notes by 2 semitones");
        set(*p, "srel", 0.f);
        play(*p, { { 0, juce::MidiMessage::noteOff(5, 60) } });
        const auto less = play(*p, {});
        check(tone(less, hz(4)) < .02 * one && tone(less, hz(6)) > .9 * one, "MPE: keys release their own notes");

        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto q = std::make_unique<f64::Forge64Processor>();
        q->setStateInformation(state.getData(), (int) state.getSize());
        check(q->grid().runtime(0).mpe.load() && q->grid().runtime(0).bendRange.load() == 48, "bend settings are saved with the project");
    }
    file.deleteFile();
    std::cout << "chromatic pads, pitch wheel and MPE: " << failures << " failures" << std::endl;
    return failures;
}
