#include "PadGrid.h"
#include "SampleSlicer.h"
#include "../Presets/ModulePresetManager.h"

namespace f64 {

juce::ValueTree PadGrid::makeDefaultTree()
{
    juce::ValueTree t("PADS");
    static const int bankCols[kNumBanks] = { (int) 0xFF3A6EA5, (int) 0xFF3E8E5A, (int) 0xFFC2703A, (int) 0xFF8E5BC7 };

    static const char* defaultNames[kNumPads] = {
        // Bank A: Core Electronic & Acoustic (0..15)
        "808 Sub Kick", "808 Snare", "Closed Hat", "Open Hat",
        "808 Clap", "Acoustic Low Tom", "Acoustic Mid Tom", "Acoustic Hi Tom",
        "Maple Rimshot", "808 Cowbell", "Sizzle Shaker", "Modal Crash",
        "Ride Bell", "Latin Conga", "Laser Zap", "Rock Kick",
        // Bank B: Heavy / Electro / Industrial Club (16..31)
        "909 Punch Kick", "909 Dance Snare", "Linear FM Hat", "FM Cyber Bell",
        "Stereo Room Clap", "Simmons Low Tom", "Simmons Mid Tom", "Simmons Hi Tom",
        "Hardstyle Kick", "Trash Gated Clap", "Rock Noise Snare", "Trash China Splash",
        "Electro 7-Oct Kick", "Cross-Mod Noise", "303 Acid Stab", "Deep Sub FM Kick",
        // Bank C: World & Acoustic Percussion (32..47)
        "Floor Tom Sub", "Studio Wood Rim", "Agogo High Bell", "Agogo Low Bell",
        "Conga Slap", "Conga Low Mute", "Hardwood Block Hi", "Hardwood Block Lo",
        "High Disco Cowbell", "Low Latin Cha-Cha", "Pure Ride Ping", "China Choke",
        "Fast Splash Wash", "Air Noise Shaker", "Acoustic Snare Rim", "24-Inch Deep Bass",
        // Bank D: Melodic Synths, Acid, Plucks & Cyber FX (48..63)
        "Karplus Nylon", "Karplus Steel Wire", "Karplus Bass Pluck", "303 Screaming Reso",
        "303 Square Bass", "Acid Rave Lead", "Space Invader Zap", "Downer Laser Drop",
        "Laser Chirp Stereo", "FM Chaos Static", "Metallic FM Drone", "Dubstep Low Rattle",
        "Brutal Folded Raw", "Electro Air Crunch", "Ambient Hall Clap", "Plate Shimmer"
    };

    static const char* defaultModules[kNumPads] = {
        // Bank A: Core Electronic & Acoustic (0..15)
        "kick_808", "snare_808", "hat_closed", "hat_open",
        "clap_808", "tom_dual", "tom_dual", "tom_dual",
        "snare_rimshot", "perc_cowbell", "hat_noise", "cymbal_crash",
        "cymbal_ride", "perc_conga", "synth_zap", "kick_rock",
        // Bank B: Heavy / Electro / Industrial Club (16..31)
        "kick_909", "snare_909", "hat_fm", "hat_fm",
        "clap_room", "tom_simmons", "tom_simmons", "tom_simmons",
        "kick_hardstyle", "clap_trash", "snare_rock", "cymbal_china",
        "kick_electro", "synth_noise", "synth_acid", "kick_sub_fm",
        // Bank C: World & Acoustic Percussion (32..47)
        "tom_floor", "perc_rimshot", "perc_agogo", "perc_agogo",
        "perc_conga", "perc_conga", "perc_rimshot", "perc_rimshot",
        "perc_cowbell", "perc_cowbell", "cymbal_ride", "cymbal_china",
        "cymbal_crash", "hat_noise", "snare_rock", "kick_rock",
        // Bank D: Melodic Synths, Acid, Plucks & Cyber FX (48..63)
        "synth_karplus", "synth_karplus", "synth_karplus", "synth_acid",
        "synth_acid", "synth_acid", "synth_zap", "synth_zap",
        "synth_zap", "synth_noise", "synth_noise", "kick_sub_fm",
        "kick_hardstyle", "kick_electro", "clap_room", "cymbal_crash"
    };

    for (int i = 0; i < kNumPads; ++i)
    {
        juce::ValueTree p("pad");
        p.setProperty("name", defaultNames[i], nullptr);
        p.setProperty("moduleId", defaultModules[i], nullptr);
        p.setProperty("sample", "", nullptr);
        p.setProperty("colour", bankCols[i / kPadsPerBank], nullptr);

        auto mod = ModulePresetManager::getModuleById(defaultModules[i]);
        p.setProperty("scriptOn", true, nullptr);
        p.setProperty("script", mod.scriptCode, nullptr);

        p.setProperty("gainTrim", 1.0, nullptr);
        p.setProperty("sampleStart", 0.0, nullptr);
        p.setProperty("sampleEnd", 1.0, nullptr);
        p.setProperty("loopStart", 0.0, nullptr);
        p.setProperty("loopEnd", 1.0, nullptr);
        p.setProperty("loopOn", false, nullptr);
        p.setProperty("reverseOn", false, nullptr);
        p.setProperty("layers", "", nullptr);
        p.setProperty("layerMode", 0, nullptr);
        p.setProperty("duckBy", 0, nullptr);
        p.setProperty("duckAmount", 0.75, nullptr);
        p.setProperty("duckRelease", 0.2, nullptr);
        p.setProperty("bendRange", 0, nullptr);
        p.setProperty("mpe", false, nullptr);
        p.setProperty("mute", false, nullptr);
        p.setProperty("solo", false, nullptr);
        t.appendChild(p, nullptr);
    }
    return t;
}

DefaultPadPreset PadGrid::getDefaultPadPreset(int pad)
{
    static const DefaultPadPreset presets[kNumPads] = {
        // Bank A: Core Electronic & Acoustic (0..15) - Clean, punchy & uncompressed
        { 0.f,  0.65f, 0.00f, 0.60f, 0.40f, 0.50f, 0.40f, 0.30f, 0, 0, 20000.f, 0.707f, 0.f },  // 0: 808 Sub Kick
        { 0.f,  0.28f, 0.00f, 0.75f, 0.55f, 0.35f, 0.60f, 0.45f, 0, 0, 20000.f, 0.707f, 0.f },  // 1: 808 Snare
        { 2.f,  0.06f, 0.00f, 0.60f, 0.75f, 0.40f, 0.65f, 0.50f, 1, 0, 20000.f, 0.707f, 0.f },  // 2: Closed Hat (choke 1)
        { 1.f,  0.45f, 0.00f, 0.70f, 0.55f, 0.60f, 0.45f, 0.50f, 1, 0, 20000.f, 0.707f, 0.f },  // 3: Open Hat (choke 1)
        { 0.f,  0.35f, 0.00f, 0.55f, 0.65f, 0.50f, 0.40f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 4: 808 Clap
        { -5.f, 0.45f, 0.00f, 0.50f, 0.40f, 0.65f, 0.50f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 5: Acoustic Low Tom
        { 0.f,  0.38f, 0.00f, 0.55f, 0.45f, 0.65f, 0.50f, 0.55f, 0, 0, 20000.f, 0.707f, 0.f },  // 6: Acoustic Mid Tom
        { 5.f,  0.30f, 0.00f, 0.60f, 0.50f, 0.65f, 0.50f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 7: Acoustic Hi Tom
        { 3.f,  0.14f, 0.00f, 0.60f, 0.75f, 0.50f, 0.45f, 0.70f, 0, 0, 20000.f, 0.707f, 0.f },  // 8: Maple Rimshot
        { 0.f,  0.25f, 0.00f, 0.65f, 0.55f, 0.50f, 0.60f, 0.30f, 0, 0, 20000.f, 0.707f, 0.f },  // 9: 808 Cowbell
        { 2.f,  0.09f, 0.00f, 0.70f, 0.40f, 0.45f, 0.60f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 10: Sizzle Shaker
        { 0.f,  1.80f, 0.00f, 0.65f, 0.55f, 0.50f, 0.35f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 11: Modal Crash
        { 2.f,  1.20f, 0.00f, 0.75f, 0.45f, 0.60f, 0.40f, 0.30f, 0, 0, 20000.f, 0.707f, 0.f },  // 12: Ride Bell
        { 2.f,  0.28f, 0.00f, 0.60f, 0.50f, 0.55f, 0.40f, 0.45f, 0, 0, 20000.f, 0.707f, 0.f },  // 13: Latin Conga
        { 0.f,  0.22f, 0.00f, 0.70f, 0.65f, 0.50f, 0.35f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 14: Laser Zap
        { 0.f,  0.42f, 0.00f, 0.65f, 0.50f, 0.50f, 0.50f, 0.45f, 0, 0, 20000.f, 0.707f, 0.f },  // 15: Rock Kick

        // Bank B: Heavy / Electro / Industrial Club (16..31)
        { 0.f,  0.36f, 0.15f, 0.65f, 0.65f, 0.50f, 0.50f, 0.45f, 0, 0, 20000.f, 0.707f, 0.f },  // 16: 909 Punch Kick
        { 0.f,  0.28f, 0.12f, 0.70f, 0.70f, 0.55f, 0.45f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 17: 909 Dance Snare
        { 1.f,  0.07f, 0.05f, 0.65f, 0.50f, 0.70f, 0.40f, 0.55f, 2, 0, 20000.f, 0.707f, 0.f },  // 18: Linear FM Hat (choke 2)
        { 6.f,  0.38f, 0.10f, 0.50f, 0.75f, 0.45f, 0.20f, 0.80f, 2, 0, 20000.f, 0.707f, 0.f },  // 19: FM Cyber Bell (choke 2)
        { 0.f,  0.45f, 0.08f, 0.60f, 0.75f, 0.50f, 0.40f, 0.55f, 0, 0, 20000.f, 0.707f, 0.f },  // 20: Stereo Room Clap
        { -5.f, 0.42f, 0.18f, 0.75f, 0.60f, 0.60f, 0.30f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 21: Simmons Low Tom
        { 0.f,  0.35f, 0.18f, 0.70f, 0.60f, 0.60f, 0.30f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 22: Simmons Mid Tom
        { 5.f,  0.28f, 0.18f, 0.65f, 0.60f, 0.60f, 0.30f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 23: Simmons Hi Tom
        { 0.f,  0.48f, 0.35f, 0.85f, 0.65f, 0.60f, 0.60f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 24: Hardstyle Kick
        { 0.f,  0.32f, 0.28f, 0.50f, 0.70f, 0.65f, 0.45f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 25: Trash Gated Clap
        { 0.f,  0.32f, 0.12f, 0.65f, 0.50f, 0.55f, 0.50f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 26: Rock Noise Snare
        { 2.f,  0.75f, 0.15f, 0.75f, 0.65f, 0.70f, 0.40f, 0.55f, 0, 0, 20000.f, 0.707f, 0.f },  // 27: Trash China Splash
        { 0.f,  0.35f, 0.22f, 0.70f, 0.50f, 0.50f, 0.40f, 0.30f, 0, 0, 20000.f, 0.707f, 0.f },  // 28: Electro 7-Oct Kick
        { 0.f,  0.40f, 0.20f, 0.70f, 0.60f, 0.55f, 0.65f, 0.20f, 0, 0, 20000.f, 0.707f, 0.f },  // 29: Cross-Mod Noise
        { -12.f,0.30f, 0.25f, 0.60f, 0.75f, 0.70f, 0.00f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 30: 303 Acid Stab
        { -4.f, 0.55f, 0.15f, 0.60f, 0.50f, 0.65f, 0.35f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 31: Deep Sub FM Kick

        // Bank C: World & Acoustic Percussion (32..47)
        { -4.f, 0.60f, 0.10f, 0.70f, 0.60f, 0.45f, 0.50f, 0.55f, 0, 0, 20000.f, 0.707f, 0.f },  // 32: Floor Tom Sub
        { 4.f,  0.12f, 0.05f, 0.70f, 0.80f, 0.60f, 0.50f, 0.65f, 0, 0, 20000.f, 0.707f, 0.f },  // 33: Studio Wood Rim
        { 7.f,  0.28f, 0.08f, 0.85f, 0.65f, 0.70f, 0.45f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 34: Agogo High Bell
        { 0.f,  0.32f, 0.08f, 0.20f, 0.60f, 0.65f, 0.50f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 35: Agogo Low Bell
        { 5.f,  0.18f, 0.08f, 0.85f, 0.60f, 0.70f, 0.45f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 36: Conga Slap
        { -2.f, 0.22f, 0.05f, 0.30f, 0.80f, 0.50f, 0.60f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 37: Conga Low Mute
        { 9.f,  0.09f, 0.06f, 0.80f, 0.85f, 0.70f, 0.55f, 0.70f, 0, 0, 20000.f, 0.707f, 0.f },  // 38: Hardwood Block Hi
        { 2.f,  0.11f, 0.06f, 0.50f, 0.80f, 0.65f, 0.50f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 39: Hardwood Block Lo
        { 5.f,  0.22f, 0.12f, 0.80f, 0.65f, 0.60f, 0.70f, 0.25f, 0, 0, 20000.f, 0.707f, 0.f },  // 40: High Disco Cowbell
        { -2.f, 0.28f, 0.12f, 0.55f, 0.50f, 0.45f, 0.55f, 0.35f, 0, 0, 20000.f, 0.707f, 0.f },  // 41: Low Latin Cha-Cha
        { 0.f,  1.40f, 0.04f, 0.85f, 0.30f, 0.70f, 0.45f, 0.25f, 0, 0, 20000.f, 0.707f, 0.f },  // 42: Pure Ride Ping
        { 0.f,  0.35f, 0.18f, 0.85f, 0.75f, 0.80f, 0.70f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 43: China Choke
        { 4.f,  0.85f, 0.08f, 0.80f, 0.70f, 0.60f, 0.50f, 0.65f, 0, 0, 20000.f, 0.707f, 0.f },  // 44: Fast Splash Wash
        { 0.f,  0.12f, 0.03f, 0.65f, 0.35f, 0.50f, 0.55f, 0.65f, 0, 0, 20000.f, 0.707f, 0.f },  // 45: Air Noise Shaker
        { 3.f,  0.24f, 0.09f, 0.55f, 0.70f, 0.85f, 0.45f, 0.65f, 0, 0, 20000.f, 0.707f, 0.f },  // 46: Acoustic Snare Rim
        { -4.f, 0.58f, 0.15f, 0.45f, 0.35f, 0.75f, 0.70f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 47: 24-Inch Deep Bass

        // Bank D: Melodic Synths, Acid, Plucks & Cyber FX (48..63)
        { 0.f,  0.85f, 0.05f, 0.35f, 0.45f, 0.60f, 0.50f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 48: Karplus Nylon
        { 7.f,  1.10f, 0.12f, 0.15f, 0.25f, 0.75f, 0.85f, 0.80f, 0, 0, 20000.f, 0.707f, 0.f },  // 49: Karplus Steel Wire
        { -12.f,0.65f, 0.15f, 0.50f, 0.50f, 0.85f, 0.40f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 50: Karplus Bass Pluck
        { -12.f,0.45f, 0.35f, 0.75f, 0.90f, 0.80f, 0.00f, 0.80f, 0, 0, 20000.f, 0.707f, 0.f },  // 51: 303 Screaming Reso
        { -12.f,0.35f, 0.20f, 0.55f, 0.70f, 0.60f, 1.00f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 52: 303 Square Bass
        { 0.f,  0.40f, 0.28f, 0.80f, 0.85f, 0.65f, 0.00f, 0.75f, 0, 0, 20000.f, 0.707f, 0.f },  // 53: Acid Rave Lead
        { 4.f,  0.18f, 0.15f, 0.85f, 0.80f, 0.40f, 0.50f, 0.30f, 0, 0, 20000.f, 0.707f, 0.f },  // 54: Space Invader Zap
        { -2.f, 0.30f, 0.10f, 0.95f, 0.40f, 0.60f, 0.25f, 0.40f, 0, 0, 20000.f, 0.707f, 0.f },  // 55: Downer Laser Drop
        { 8.f,  0.14f, 0.12f, 0.65f, 0.85f, 0.30f, 0.60f, 0.75f, 0, 0, 20000.f, 0.707f, 0.f },  // 56: Laser Chirp Stereo
        { 0.f,  0.30f, 0.25f, 0.85f, 0.75f, 0.70f, 0.80f, 0.00f, 0, 0, 20000.f, 0.707f, 0.f },  // 57: FM Chaos Static
        { -5.f, 0.70f, 0.18f, 0.60f, 0.90f, 0.50f, 0.65f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 58: Metallic FM Drone
        { -7.f, 0.60f, 0.25f, 0.80f, 0.65f, 0.75f, 0.50f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 59: Dubstep Low Rattle
        { 0.f,  0.55f, 0.45f, 0.95f, 0.85f, 0.80f, 0.80f, 0.75f, 0, 0, 20000.f, 0.707f, 0.f },  // 60: Brutal Folded Raw
        { 2.f,  0.28f, 0.30f, 0.85f, 0.70f, 0.40f, 0.60f, 0.50f, 0, 0, 20000.f, 0.707f, 0.f },  // 61: Electro Air Crunch
        { 0.f,  0.65f, 0.10f, 0.80f, 0.85f, 0.40f, 0.35f, 0.60f, 0, 0, 20000.f, 0.707f, 0.f },  // 62: Ambient Hall Clap
        { 2.f,  2.20f, 0.08f, 0.85f, 0.80f, 0.55f, 0.25f, 0.75f, 0, 0, 20000.f, 0.707f, 0.f }   // 63: Plate Shimmer
    };

    if (pad >= 0 && pad < kNumPads)
        return presets[pad];

    return DefaultPadPreset {};
}

PadGrid::PadGrid(juce::ValueTree padsTree, SampleManager& manager)
    : tree(padsTree), sm(manager)
{
    tree.addListener(this);
    syncAllAtomics();
    reloadSamples();
}

PadGrid::~PadGrid()
{
    tree.removeListener(this);
}

void PadGrid::syncAtomics(int pad)
{
    if (pad < 0 || pad >= kNumPads)
        return;
    const auto st = tree.getChild(pad);
    if (! st.isValid())
        return;
    rt[(size_t) pad].scriptOn = bool(st.getProperty("scriptOn", false));
    rt[(size_t) pad].gainTrim = (float) (double) st.getProperty("gainTrim", 1.0);
    rt[(size_t) pad].sampleStart = (float) (double) st.getProperty("sampleStart", 0.0);
    rt[(size_t) pad].sampleEnd   = (float) (double) st.getProperty("sampleEnd", 1.0);
    rt[(size_t) pad].loopStart   = (float) (double) st.getProperty("loopStart", 0.0);
    rt[(size_t) pad].loopEnd     = (float) (double) st.getProperty("loopEnd", 1.0);
    rt[(size_t) pad].loopOn      = bool(st.getProperty("loopOn", false));
    rt[(size_t) pad].reverseOn   = bool(st.getProperty("reverseOn", false));
    rt[(size_t) pad].duckBy      = juce::jlimit(0, kNumPads, (int) st.getProperty("duckBy", 0));
    rt[(size_t) pad].duckAmount  = juce::jlimit(0.f, 1.f, (float) (double) st.getProperty("duckAmount", 0.75));
    rt[(size_t) pad].duckRelease = juce::jlimit(0.02f, 2.f, (float) (double) st.getProperty("duckRelease", 0.2));
    rt[(size_t) pad].bendRange   = juce::jlimit(0, 48, (int) st.getProperty("bendRange", 0));
    rt[(size_t) pad].mpe         = bool(st.getProperty("mpe", false));
    rt[(size_t) pad].layerMode   = (int) st.getProperty("layerMode", 0);
    rt[(size_t) pad].isMuted     = bool(st.getProperty("mute", false));
    rt[(size_t) pad].isSolo      = bool(st.getProperty("solo", false));
}

void PadGrid::syncAllAtomics()
{
    for (int p = 0; p < kNumPads; ++p)
        syncAtomics(p);
}

void PadGrid::valueTreePropertyChanged(juce::ValueTree& t, const juce::Identifier&)
{
    if (t.getParent() == tree)
        syncAtomics(tree.indexOf(t));
}

void PadGrid::reloadSamples()
{
    for (int p = 0; p < kNumPads; ++p)
    {
        const auto path = tree.getChild(p).getProperty("sample", "").toString();
        SampleManager::Ptr smp;
        if (path.isNotEmpty())
        {
            smp = sm.findCached(path);
            if (! smp)
            {
                const juce::File f(path);
                if (f.existsAsFile())
                    smp = sm.loadFile(f);
            }
        }
        auto layers = loadLayers(p);
        const juce::ScopedLock sl(rt[(size_t) p].lock);
        rt[(size_t) p].sample = smp;
        rt[(size_t) p].layers.swap(layers);
    }
}

std::vector<SampleManager::Ptr> PadGrid::loadLayers(int pad)
{
    std::vector<SampleManager::Ptr> layers;
    for (const auto& path : juce::StringArray::fromLines(tree.getChild(pad).getProperty("layers", "").toString()))
    {
        if (path.isEmpty() || ! juce::File::isAbsolutePath(path) || (int) layers.size() >= kMaxLayers - 1)
            continue;
        auto s = sm.findCached(path);
        if (s == nullptr && juce::File(path).existsAsFile())
            s = sm.loadFile(juce::File(path));
        if (s != nullptr)
            layers.push_back(std::move(s));
    }
    return layers;
}

bool PadGrid::canLoad(const juce::File& f)
{
    return f.hasFileExtension("wav;wave;bwf;aif;aiff;flac;ogg;mp3");
}

juce::String PadGrid::sampleWildcard() { return "*.wav;*.wave;*.bwf;*.aif;*.aiff;*.flac;*.mp3;*.ogg"; }

void PadGrid::setPadParam(int pad, const char* base, float value)
{
    if (apvts != nullptr)
        if (auto* p = apvts->getParameter(padParamId(pad, base)))
            p->setValueNotifyingHost(p->convertTo0to1(value));
}

bool PadGrid::loadSamples(int pad, const juce::Array<juce::File>& files)
{
    if (pad < 0 || pad >= kNumPads)
        return false;
    juce::Array<juce::File> good;
    for (const auto& f : files)
        if (canLoad(f) && sm.loadFile(f) != nullptr)
            good.add(f);
    if (good.isEmpty())
        return false;

    auto st = tree.getChild(pad);
    st.setProperty("name", good[0].getFileNameWithoutExtension(), nullptr);
    for (const auto* id : { "sampleStart", "loopStart" }) st.setProperty(id, 0.0, nullptr);
    for (const auto* id : { "sampleEnd", "loopEnd" })     st.setProperty(id, 1.0, nullptr);
    for (const auto* id : { "loopOn", "reverseOn" })      st.setProperty(id, false, nullptr);
    clearLayers(pad);
    setSampleFile(pad, good[0]);
    good.remove(0);
    addLayers(pad, good);
    setPadParam(pad, "src", (float) SRC_SAMPLE);
    return true;
}

void PadGrid::addLayers(int pad, const juce::Array<juce::File>& files)
{
    if (pad < 0 || pad >= kNumPads || files.isEmpty())
        return;
    auto paths = juce::StringArray::fromLines(tree.getChild(pad).getProperty("layers", "").toString());
    for (const auto& f : files)
        if (canLoad(f) && sm.loadFile(f) != nullptr)
            paths.add(f.getFullPathName());
    paths.removeEmptyStrings();
    while (paths.size() > kMaxLayers - 1)
        paths.remove(paths.size() - 1);
    tree.getChild(pad).setProperty("layers", paths.joinIntoString("\n"), nullptr);
    auto layers = loadLayers(pad);
    const juce::ScopedLock sl(rt[(size_t) pad].lock);
    rt[(size_t) pad].layers.swap(layers);
}

void PadGrid::clearLayers(int pad)
{
    if (pad < 0 || pad >= kNumPads)
        return;
    tree.getChild(pad).setProperty("layers", "", nullptr);
    std::vector<SampleManager::Ptr> none;
    const juce::ScopedLock sl(rt[(size_t) pad].lock);
    rt[(size_t) pad].layers.swap(none);
}

void PadGrid::setSamplePoint(int pad, const juce::Identifier& which, double position)
{
    if (pad < 0 || pad >= kNumPads)
        return;
    auto st = tree.getChild(pad);
    const bool isStart = which.toString().endsWith("Start"), isLoop = which.toString().startsWith("loop");
    const double other = (double) st.getProperty(isLoop ? (isStart ? "loopEnd" : "loopStart") : (isStart ? "sampleEnd" : "sampleStart"), isStart ? 1.0 : 0.0);
    constexpr double gap = 0.0005;
    st.setProperty(which, isStart ? juce::jlimit(0.0, juce::jmax(0.0, other - gap), position)
                                  : juce::jlimit(juce::jmin(1.0, other + gap), 1.0, position), undo());
}

int PadGrid::getNumLayers(int pad) const
{
    auto& r = rt[(size_t) pad];
    const juce::ScopedLock sl(r.lock);
    return r.sample == nullptr ? 0 : 1 + (int) r.layers.size();
}

int PadGrid::countSlices(int pad) const
{
    if (pad < 0 || pad >= kNumPads)
        return 0;
    SampleManager::Ptr s;
    {
        const juce::ScopedLock sl(rt[(size_t) pad].lock);
        s = rt[(size_t) pad].sample;
    }
    return s == nullptr ? 0 : (int) findHits(s->buffer, s->sampleRate, juce::jmin(kPadsPerBank, kNumPads - pad)).size();
}

int PadGrid::sliceAcrossPads(int pad)
{
    if (countSlices(pad) < 2)
        return 0;
    const auto s = rt[(size_t) pad].sample;
    const juce::File file(tree.getChild(pad).getProperty("sample").toString());
    const auto starts = findHits(s->buffer, s->sampleRate, juce::jmin(kPadsPerBank, kNumPads - pad));
    const double length = (double) s->buffer.getNumSamples();
    for (size_t i = 0; i < starts.size(); ++i)
    {
        const int p = pad + (int) i;
        loadSamples(p, { file });
        auto st = tree.getChild(p);
        const double end = i + 1 < starts.size() ? (double) starts[i + 1] : length;
        for (const auto* id : { "sampleStart", "loopStart" }) st.setProperty(id, starts[i] / length, nullptr);
        for (const auto* id : { "sampleEnd", "loopEnd" })     st.setProperty(id, end / length, nullptr);
        st.setProperty("name", file.getFileNameWithoutExtension() + " " + juce::String(i + 1), nullptr);
        // Every slice cuts the one before it, as in the loop. They all share one sound to start with.
        setPadParam(p, "chok", (float) kNumChokes);
        for (const auto* base : { "tune", "satk", "sdec", "ssus", "srel", "lvl", "pan", "vcft" })
            if (apvts != nullptr)
                if (auto* q = apvts->getParameter(padParamId(p, base)))
                    q->setValueNotifyingHost(p == pad ? q->getValue() : apvts->getParameter(padParamId(pad, base))->getValue());
    }
    return (int) starts.size();
}

juce::Array<int> PadGrid::padsForKit(const Kit& kit, int pad, bool byKey) const
{
    const auto value = [this](int p, const char* base)
    {
        auto* v = apvts == nullptr ? nullptr : apvts->getRawParameterValue(padParamId(p, base));
        return v == nullptr ? 0 : juce::roundToInt(v->load());
    };
    juce::Array<int> pads;
    for (int i = 0; i < (int) kit.sounds.size(); ++i)
    {
        int found = -1;
        if (! byKey)
            found = pad + i < kNumPads ? pad + i : -1;
        else if (const int note = kit.sounds[(size_t) i].note; note >= 0)
            for (int p = 0; p < kNumPads && found < 0; ++p)
                if (value(p, "pmode") == 0 && value(p, "mnote") == note && ! pads.contains(p))
                    found = p;
        pads.add(found);
    }
    return pads;
}

int PadGrid::importKit(const Kit& kit, int pad, bool byKey)
{
    const auto pads = padsForKit(kit, pad, byKey);

    // Choke groups that no other pad uses
    bool taken[kNumChokes + 1] = {};
    if (apvts != nullptr)
        for (int p = 0; p < kNumPads; ++p)
            if (! pads.contains(p))
                taken[juce::jlimit(0, kNumChokes, juce::roundToInt(apvts->getRawParameterValue(padParamId(p, "chok"))->load()))] = true;
    std::map<int, int> chokes;
    const auto chokeFor = [&](int group)
    {
        if (group == 0)
            return 0;
        if (chokes.count(group) == 0)
        {
            int c = 1;
            while (c < kNumChokes && taken[c])
                ++c;
            taken[c] = true;
            chokes[group] = c;
        }
        return chokes[group];
    };

    float loudest = -200.f;
    for (const auto& s : kit.sounds)
        loudest = juce::jmax(loudest, s.gainDb);

    int used = 0;
    for (int i = 0; i < pads.size(); ++i)
    {
        const int p = pads[i];
        const auto& s = kit.sounds[(size_t) i];
        // More loudness steps than a pad has layers: thinned out, softest and loudest stay
        juce::Array<juce::File> files;
        const int n = juce::jmin(kMaxLayers, s.files.size());
        for (int k = 0; k < n; ++k)
            files.add(s.files[n < 2 ? 0 : k * (s.files.size() - 1) / (n - 1)]);
        if (p < 0 || ! loadSamples(p, files))
            continue;
        auto st = tree.getChild(p);
        st.setProperty("name", s.name, nullptr);
        st.setProperty("layerMode", s.layerMode, nullptr);
        setPadParam(p, "tune", s.semitones);
        setPadParam(p, "pan",  s.pan);
        setPadParam(p, "lvl",  0.55f * juce::Decibels::decibelsToGain(s.gainDb - loudest)); // 0.55 is a new pad's level
        setPadParam(p, "chok", (float) chokeFor(s.choke));
        setPadParam(p, "satk", 0.001f);
        setPadParam(p, "ssus", 1.f);
        setPadParam(p, "vcft", 0.f);
        ++used;
    }
    return used;
}

void PadGrid::setSampleFile(int pad, const juce::File& f)
{
    if (pad < 0 || pad >= kNumPads)
        return;

    auto st = tree.getChild(pad);
    SampleManager::Ptr smp = sm.loadFile(f);
    st.setProperty("sample", smp ? f.getFullPathName() : juce::String(), nullptr);

    if (smp && st.getProperty("name", "").toString().isEmpty())
        st.setProperty("name", f.getFileNameWithoutExtension(), nullptr);

    {
        const juce::ScopedLock sl(rt[(size_t) pad].lock);
        rt[(size_t) pad].sample = smp;
    }
}

void PadGrid::clearSample(int pad)
{
    if (pad < 0 || pad >= kNumPads)
        return;
    tree.getChild(pad).setProperty("sample", "", nullptr);
    clearLayers(pad);
    const juce::ScopedLock sl(rt[(size_t) pad].lock);
    rt[(size_t) pad].sample = nullptr;
}

void PadGrid::copyPad(int from, int to)
{
    if (from == to || from < 0 || from >= kNumPads || to < 0 || to >= kNumPads)
        return;

    tree.getChild(to).copyPropertiesFrom(tree.getChild(from), nullptr);

    {
        const juce::ScopedLock slFrom(rt[(size_t) from].lock);
        const juce::ScopedLock slTo(rt[(size_t) to].lock);
        rt[(size_t) to].sample = rt[(size_t) from].sample;
        rt[(size_t) to].layers = rt[(size_t) from].layers;
    }

    if (apvts != nullptr)
    {
        for (int k = 0; k < kNumPadParams; ++k)
        {
            auto* sp = apvts->getParameter(padParamId(from, kPadParams[k].base));
            auto* dp = apvts->getParameter(padParamId(to, kPadParams[k].base));
            if (sp != nullptr && dp != nullptr)
                dp->setValueNotifyingHost(sp->getValue());
        }
        // Avoid duplicate note mappings: give the copy its default note back.
        if (auto* mp = dynamic_cast<juce::RangedAudioParameter*>(
                apvts->getParameter(padParamId(to, "mnote"))))
            mp->setValueNotifyingHost(mp->convertTo0to1((float) juce::jmin(127, 36 + to)));
    }

    syncAtomics(to);
}

void PadGrid::clearPad(int pad)
{
    if (pad < 0 || pad >= kNumPads)
        return;
    auto st = tree.getChild(pad);
    st.setProperty("name", "", nullptr);
    st.setProperty("sample", "", nullptr);
    st.setProperty("scriptOn", false, nullptr);
    st.setProperty("script", "", nullptr);
    st.setProperty("gainTrim", 1.0, nullptr);
    clearLayers(pad);
    {
        const juce::ScopedLock sl(rt[(size_t) pad].lock);
        rt[(size_t) pad].sample = nullptr;
    }
    syncAtomics(pad);
}

} // namespace f64
