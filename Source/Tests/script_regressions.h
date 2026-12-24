#pragma once
#include "../Scripting/ScriptExamples.h"

// The lib building blocks, watch(), and the example scripts
static int testScriptLibrary()
{
    int failures = 0;
    auto check = [&](bool ok, const juce::String& message)
    {
        if (! ok) { ++failures; std::cout << "FAILED: " << message << std::endl; }
    };
    auto engine = std::make_unique<f64::LuaEngine>();
    f64::PadParams params;
    // Runs a script for a pad and returns the left channel
    auto run = [&](const juce::String& code, int length, int blockSize = 480, double sr = 48000., const std::vector<float>& input = {})
    {
        engine->setScript(0, code, true);
        std::vector<float> out((size_t) length, 0.f), right((size_t) length, 0.f);
        for (size_t i = 0; i < juce::jmin(input.size(), out.size()); ++i) out[i] = right[i] = input[i];
        for (int pos = 0; pos < length; pos += blockSize)
            engine->process(0, out.data() + pos, right.data() + pos, juce::jmin(blockSize, length - pos), sr, 1.f, pos / sr, params, pos == 0, 60);
        return out;
    };
    auto script = [](const juce::String& make, const juce::String& value)
    {
        return make + "\nfunction process()\n  for i = 0, n - 1 do local x = inL(i) outL(i, " + value + ") outR(i, 0) end\nend\n";
    };
    auto level = [](const std::vector<float>& x, double hz, double sr = 48000.)
    {
        std::complex<double> sum = 0.;
        const size_t from = x.size() / 2;
        for (size_t i = from; i < x.size(); ++i)
            sum += (double) x[i] * std::polar(1., -juce::MathConstants<double>::twoPi * hz * (double) i / sr) * (.5 - .5 * std::cos(juce::MathConstants<double>::twoPi * (double) (i - from) / (double) (x.size() - from)));
        return 4. * std::abs(sum) / (double) (x.size() - from);
    };

    check(std::abs(level(run(script("local o = lib.sine()", "o(1000)"), 48000), 1000.) - 1.) < .01, "lib.sine");
    const auto saw = run(script("local o = lib.saw()", "o(3700)"), 48000), square = run(script("local o = lib.square()", "o(3700, 0.5)"), 48000);
    check(std::abs(level(saw, 3700.) - .62) < .05 && std::abs(level(square, 3700.) - 1.24) < .1, "lib.saw and lib.square: " + juce::String(level(saw, 3700.), 3) + " " + juce::String(level(square, 3700.), 3));
    // 3700 * 11 = 40700 folds down to 7300 Hz; a saw without care has a level of 0.058 there
    check(level(saw, 7300.) < .02, "lib.saw keeps aliasing low: " + juce::String(level(saw, 7300.), 4));

    const auto env = run(script("local e = lib.env()", "e(0.01, 0.1)"), 9600);
    check(std::abs(env[240] - .5f) < .01f && std::abs(env[480] - 1.f) < .01f && std::abs(20.f * std::log10(env[480 + 4800]) + 60.f) < 1.f, "lib.env: up in 10 ms, down 60 dB in 100 ms");

    std::vector<float> noise(96000), click(48000);
    juce::Random random(3);
    for (auto& x : noise) x = .4f * std::sin((float) (&x - noise.data()) * .013f) + .4f * std::sin((float) (&x - noise.data()) * 1.3f); // 99 Hz and 9931 Hz
    click[0] = 1.f;
    const auto low = run(script("local f = lib.lowpass()", "f(x, 1000, 0.3)"), 96000, 480, 48000., noise), high = run(script("local f = lib.highpass()", "f(x, 1000, 0.3)"), 96000, 480, 48000., noise);
    const double lowHz = .013 * 48000. / juce::MathConstants<double>::twoPi, highHz = 1.3 * 48000. / juce::MathConstants<double>::twoPi;
    check(level(low, lowHz) > .38 && level(low, highHz) < .005 && level(high, lowHz) < .005 && level(high, highHz) > .38, "lib.lowpass and lib.highpass");
    check(std::abs(level(run(script("local f = lib.bandpass()", "f(x, " + juce::String(highHz) + ", 0.5)"), 96000, 480, 48000., noise), highHz) - .4) < .01, "lib.bandpass keeps the level in the middle");

    const auto echo = run(script("local d = lib.delay(0.5)", "d(x, 0.1, 0.5)"), 48000, 480, 48000., click);
    check(std::abs(echo[4800] - 1.f) < 1e-4f && std::abs(echo[9600] - .5f) < 1e-4f && std::abs(echo[4799]) < 1e-4f, "lib.delay: " + juce::String(echo[4800], 3) + " " + juce::String(echo[9600], 3));
    for (const double sr : { 44100., 96000. })
        for (const double hz : { 82.4, 440. })
        {
            const auto s = run(script("local s = lib.string()", "s(x, " + juce::String(hz) + ", 2, 0.5)"), (int) (2. * sr), 480, sr, click);
            const double h = hz < 200. ? 6. * hz : hz; // a high harmonic shows small errors better
            const double on = level(s, h, sr), above = level(s, h * 1.003, sr), below = level(s, h * .997, sr);
            check(on > 2. * above && on > 2. * below, "lib.string is in tune at " + juce::String(hz) + " Hz: " + juce::String(below * 1e6, 1) + " " + juce::String(on * 1e6, 1) + " " + juce::String(above * 1e6, 1));
        }
    const auto fading = run(script("local s = lib.string()", "s(x, 220, 1, 1)"), 60000, 480, 48000., click);
    const auto part = [&](size_t from) { return level(std::vector<float>(fading.begin() + (ptrdiff_t) from, fading.begin() + (ptrdiff_t) from + 9600), 220.); };
    check(std::abs(20. * std::log10(part(48000) / part(0)) + 60.) < 1.5, "lib.string fades by 60 dB in its decay time");

    check(run(script("local o, f = lib.saw(), lib.lowpass()", "f(o(lib.hz(40)), 700, 0.8)"), 9600, 32) == run(script("local o, f = lib.saw(), lib.lowpass()", "f(o(lib.hz(40)), 700, 0.8)"), 9600, 512), "The block size makes no difference");

    // Wrong numbers never get out, and wrong calls are ordinary script errors
    bool finite = true;
    for (const char* call : { "lib.lowpass()|f(x, 0/0, 9)", "lib.highpass()|f(1/0, -5, 0/0)", "lib.delay(-3)|f(x, 1e9, 50)", "lib.string()|f(1, 0, 0/0, -4)", "lib.square()|f(1e12, 0/0)", "lib.env()|f(-1, 0)", "lib.delay(1e9)|f(x)" })
    {
        const auto parts = juce::StringArray::fromTokens(call, "|", "");
        for (const float v : run(script("local f = " + parts[0], parts[1]), 4800, 480, 48000., noise)) finite = finite && std::isfinite(v) && std::abs(v) < 1000.f;
        finite = finite && engine->enabledFor(0);
    }
    check(finite, "Silly numbers give no silly sound");
    run("function process() lib.sine() end", 480);
    check(engine->errorFor(0).contains("outside process()"), "Blocks are made outside process(): " + engine->errorFor(0));
    run("local o = lib.sine()\nfunction process() o.reset(12) end", 480);
    check(! engine->enabledFor(0) && engine->errorFor(0).contains("f64pad:2:"), "A wrong call stops the script with its line: " + engine->errorFor(0));
    run("local m = getmetatable(lib.sine())\nfunction process() outL(0, m and 1 or 0) end", 480);
    check(engine->enabledFor(0), "Scripts cannot reach the inside of a block");

    run("function process()\n for i = 0, n - 1 do watch(\"ramp\", i) end\n watch(\"hit\", trig)\n watch(5, 1)\nend", 960);
    const auto watched = engine->getWatched(0);
    check(watched.size() == 2 && watched[0].name == "ramp" && watched[0].value == 479.f && watched[0].low == 0.f && watched[0].high == 479.f && watched[1].name == "hit" && watched[1].high == 1.f && watched[1].value == 0.f, "watch shows the last value and the range");
    run("function process() watch(\"b\", 2) for i = 1, 20 do watch(\"x\" .. i, i) end end", 480);
    check(engine->getWatched(0).size() == 8 && engine->getWatched(0)[0].value == 2.f, "A new script starts a new list, of 8 at most");

    // The examples work in the plugin
    auto p = std::make_unique<f64::Forge64Processor>();
    p->setPlayConfigDetails(0, 2, 48000., 480);
    p->prepareToPlay(48000., 480);
    for (const auto& example : f64::scriptExamples())
    {
        const bool isEffect = juce::String(example.code).contains("inL");
        p->lua().setScript(0, example.code, true);
        check(p->lua().errorFor(0).isEmpty(), juce::String(example.name) + ": " + p->lua().errorFor(0));
        if (isEffect) continue;
        p->grid().padState(0).setProperty("script", example.code, nullptr);
        p->grid().padState(0).setProperty("scriptOn", true, nullptr);
        p->grid().runtime(0).scriptOn = true;
        p->triggerAudition(0, 1.f);
        juce::AudioBuffer<float> audio(2, 480);
        juce::MidiBuffer midi;
        float peak = 0.f;
        for (int b = 0; b < 50; ++b)
        {
            audio.clear();
            p->processBlock(audio, midi);
            peak = juce::jmax(peak, audio.getMagnitude(0, 480));
        }
        check(peak > .05f && peak < 1.5f && p->lua().enabledFor(0), juce::String(example.name) + " plays, peak " + juce::String(peak, 3) + " " + p->lua().errorFor(0));
        for (int b = 0; b < 300; ++b) { audio.clear(); p->processBlock(audio, midi); }
    }
    std::cout << "script library, watch and examples: " << failures << " failures" << std::endl;
    return failures;
}
