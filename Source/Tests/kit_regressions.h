#pragma once
#include "../Engine/KitImport.h"

static int testKitImport()
{
    int failures = 0;
    auto check = [&](bool ok, const juce::String& what)
    {
        if (! ok) { ++failures; std::cout << "FAIL: kit import: " << what << std::endl; }
    };
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("forge64_kits", "");
    folder.createDirectory();
    int written = 0;
    auto sample = [&](const juce::String& path)
    {
        juce::AudioBuffer<float> audio(1, 2400);
        ++written;
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample(0, i, .5f * (float) std::sin(i * .01 * written));
        const auto file = folder.getChildFile(path);
        file.getParentDirectory().createDirectory();
        juce::WavAudioFormat format;
        auto stream = file.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(stream.get(), 48000., 1, 24, {}, 0));
        if (writer != nullptr) { stream.release(); writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()); }
        return file;
    };
    auto names = [](const f64::Kit& kit)
    {
        juce::StringArray n;
        for (const auto& s : kit.sounds)
            n.add(s.name + ":" + juce::String(s.note) + ":" + juce::String(s.files.size()) + ":" + juce::String(s.layerMode));
        return n.joinIntoString(" ");
    };

    for (const auto* f : { "Samples/Big Kick.wav", "Samples/Snare soft.wav", "Samples/Snare mid.wav", "Samples/Snare loud.wav", "Samples/Snare loud 2.wav",
                           "Samples/Hat 1.wav", "Samples/Hat 2.wav", "Samples/Open.wav", "Samples/Room.wav" })
        sample(f);
    folder.getChildFile("more.sfzh").replaceWithText("<region> sample=Open.wav key=a#2 group=2 off_by=3 pan=-50\n");
    folder.getChildFile("Kit.sfz").replaceWithText(
        "// a comment <region> sample=nothing.wav\n/* and\n <region> sample=nothing.wav */\n#define $KICK 36\n#define $KICKVOL -6\n"
        "<control> default_path=Samples\\\n<global> ampeg_release=1\n"
        "<group> key=$KICK volume=$KICKVOL tune=50\n<region> sample=Big Kick.wav region_label=Kick\n<region> sample=Room.wav\n"
        "<group> key=d2\n<region> sample=Snare loud.wav lovel=100 seq_position=1 seq_length=2\n<region> sample=Snare loud 2.wav lovel=100 seq_position=2 seq_length=2\n"
        "<region> sample=Snare soft.wav hivel=50 <region> sample=Snare mid.wav lovel=51 hivel=99\n"
        "<group> key=42 group=3 off_by=2 seq_length=2\n<region> sample=Hat 1.wav seq_position=1\n<region> sample=Hat 2.wav seq_position=2\n"
        "<group> key=50\n<region> sample=gone.wav\n<region> sample=*sine\n<region> sample=Room.wav trigger=release\n#include \"more.sfzh\"\n");
    const auto sfz = f64::loadKit(folder.getChildFile("Kit.sfz"));
    // An SFZ group stays open, so the included region has the choke group it names itself
    check(names(sfz) == "Kick:36:1:1 Snare loud:38:3:0 Hat 1:42:2:1 Open:46:1:1", "sfz sounds are " + names(sfz));
    check(sfz.missing == 1, "one missing file is counted: " + juce::String(sfz.missing));
    if (sfz.sounds.size() == 4)
    {
        check(sfz.sounds[0].files[0].getFileName() == "Big Kick.wav" && std::abs(sfz.sounds[0].gainDb + 6.f) < .01f && std::abs(sfz.sounds[0].semitones - .5f) < .01f, "names with spaces, #define, volume and tune");
        check(sfz.sounds[1].files[0].getFileName() == "Snare soft.wav" && sfz.sounds[1].files[2].getFileName() == "Snare loud.wav", "softest first, one per loudness");
        check(std::abs(sfz.sounds[3].pan + .5f) < .01f, "pan");
    }

    folder.getChildFile("Kit.dspreset").replaceWithText(
        "<DecentSampler><groups volume=\"-3dB\"><group tags=\"closed\" silencedByTags=\"hats\"><sample path=\"Samples/Hat 1.wav\" rootNote=\"42\" loNote=\"42\" hiNote=\"42\"/></group>"
        "<group tags=\"hats\" silencedByTags=\"hats\" seqMode=\"round_robin\"><sample path=\"Samples/Hat 2.wav\" rootNote=\"44\" loNote=\"44\" hiNote=\"44\" seqPosition=\"1\"/>"
        "<sample path=\"Samples/Open.wav\" rootNote=\"44\" loNote=\"44\" hiNote=\"44\" seqPosition=\"2\"/></group>"
        "<group><sample path=\"Samples/Big Kick.wav\" rootNote=\"C2\" loNote=\"36\" hiNote=\"36\" volume=\"0.5\"/></group></groups></DecentSampler>");
    const auto ds = f64::loadKit(folder.getChildFile("Kit.dspreset"));
    check(ds.sounds.size() == 3 && ds.sounds[0].note == 36 && std::abs(ds.sounds[0].gainDb + 9.02f) < .05f && ds.sounds[2].files.size() == 2 && ds.sounds[2].layerMode == f64::LAYER_ROUND_ROBIN, "DecentSampler: " + names(ds));
    check(ds.sounds.size() == 3 && ds.sounds[0].choke == 0 && ds.sounds[1].choke != 0 && ds.sounds[1].choke == ds.sounds[2].choke, "DecentSampler choke tags");

    for (const auto* f : { "One Shots/Kick.wav", "One Shots/Snare_v10.wav", "One Shots/Snare_v2.wav", "One Shots/Snare_v1.wav", "One Shots/Hat rr2.wav", "One Shots/Hat rr1.wav", "One Shots/Tom 1.wav", "One Shots/Tom 2.wav" })
        sample(f);
    const auto shots = f64::loadKit(folder.getChildFile("One Shots"));
    check(names(shots) == "Hat:-1:2:1 Kick:-1:1:0 Snare:-1:3:0 Tom 1:-1:1:0 Tom 2:-1:1:0", "folder sounds are " + names(shots));
    check(shots.sounds.size() == 5 && shots.sounds[2].files[2].getFileName() == "Snare_v10.wav", "v10 is louder than v2");

    folder.getChildFile("Empty").createDirectory();
    folder.getChildFile("broken.dspreset").replaceWithText("<DecentSampler><groups>");
    folder.getChildFile("loop.sfz").replaceWithText("#include \"loop.sfz\"\n<region> sample=");
    for (const auto* f : { "Empty", "broken.dspreset", "loop.sfz", "not there.sfz", "more.sfzh" })
        check(f64::loadKit(folder.getChildFile(f)).sounds.empty() && f64::loadKit(folder.getChildFile(f)).error.isNotEmpty(), juce::String(f) + " is refused with a reason");

    // On the pads
    auto processor = std::make_unique<f64::Forge64Processor>();
    auto& grid = processor->grid();
    auto value = [&](int pad, const char* base) { return processor->getAPVTS().getRawParameterValue(f64::padParamId(pad, base))->load(); };
    const auto before = grid.padState(20).getProperty("name").toString();
    check(grid.importKit(sfz, 16, false) == 4 && grid.getNumLayers(17) == 3 && grid.getNumLayers(18) == 2, "in order from the pad");
    check(grid.padState(20).getProperty("name").toString() == before && (int) value(16, "src") == f64::SRC_SAMPLE, "other pads are left alone");
    check(value(18, "chok") > 0.f && value(18, "chok") == value(19, "chok") && value(16, "chok") == 0.f && value(18, "chok") != value(2, "chok"), "hats share a choke group of their own");
    check(value(16, "lvl") < value(17, "lvl") && std::abs(value(17, "lvl") - .55f) < .01f && std::abs(value(16, "tune") - .5f) < .02f && std::abs(value(19, "pan") + .5f) < .01f, "level, tune and pan");
    check(grid.importKit(sfz, 40, true) == 4 && grid.getNumLayers(2) == 3 && grid.getNumLayers(6) == 2 && grid.getNumLayers(40) == 0, "by MIDI key");
    check(grid.importKit(shots, 62, false) == 2, "no more sounds than pads");
    f64::Kit many;
    many.sounds.push_back({});
    for (int i = 0; i < 40; ++i)
        many.sounds[0].files.add(sample("Many/" + juce::String(i) + ".wav"));
    grid.importKit(many, 30, false);
    check(grid.getNumLayers(30) == f64::kMaxLayers && grid.padState(30).getProperty("layers").toString().endsWith("39.wav"), "too many loudness steps are thinned out, the loudest stays");

    folder.deleteRecursively();
    std::cout << "Kit import tests: " << failures << " failures." << std::endl;
    return failures;
}
