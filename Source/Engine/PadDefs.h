#pragma once
#include <JuceHeader.h>
#include <array>
#include <utility>

namespace f64 {

// juce::jlimit with (value, lo, hi) argument order.
template <typename T>
inline T clampRange(T value, T minVal, T maxVal)
{
    return juce::jlimit(minVal, maxVal, value);
}

constexpr int kNumBanks     = 4;
constexpr int kPadsPerBank  = 16;
constexpr int kNumPads      = kNumBanks * kPadsPerBank;
constexpr int kNumBuses     = 16;
constexpr int kNumChokes    = 16;
constexpr int kMaxVoices    = 64;
constexpr int kMaxPolyphony = 24;
constexpr int kEnvInstances = kMaxVoices;

constexpr int kNumLFO = 10, kNumRnd = 10, kNumEnv = 10, kNumSeq = 10;
constexpr int kNumMidiSrc = 5, kNumMacros = 8;
constexpr int kNumSlots = kNumLFO + kNumRnd + kNumEnv + kNumSeq + kNumMidiSrc + kNumMacros; // 53

inline int slotLFO(int i)   { return i; }
inline int slotRnd(int i)   { return kNumLFO + i; }
inline int slotEnv(int i)   { return kNumLFO + kNumRnd + i; }
inline int slotSeq(int i)   { return kNumLFO + kNumRnd + kNumEnv + i; }
inline int slotMidi(int k)  { return kNumLFO + kNumRnd + kNumEnv + kNumSeq + k; }
inline int slotMacro(int i) { return kNumLFO + kNumRnd + kNumEnv + kNumSeq + kNumMidiSrc + i; }

enum SlotClass { SC_LFO = 0, SC_RND, SC_ENV, SC_SEQ, SC_MIDI, SC_MACRO };

inline int slotClassOf(int slot)
{
    if (slot < slotRnd(0))   return SC_LFO;
    if (slot < slotEnv(0))   return SC_RND;
    if (slot < slotSeq(0))   return SC_ENV;
    if (slot < slotMidi(0))  return SC_SEQ;
    if (slot < slotMacro(0)) return SC_MIDI;
    return SC_MACRO;
}

inline juce::String slotName(int slot)
{
    switch (slotClassOf(slot))
    {
        case SC_LFO: return "LFO " + juce::String(slot - slotLFO(0) + 1);
        case SC_RND: return "RND " + juce::String(slot - slotRnd(0) + 1);
        case SC_ENV: return "ENV " + juce::String(slot - slotEnv(0) + 1);
        case SC_SEQ: return "SEQ " + juce::String(slot - slotSeq(0) + 1);
        case SC_MIDI:
        {
            static const char* names[kNumMidiSrc] = { "Velocity", "ModWheel", "PitchBend", "ChanAT", "PolyAT" };
            return names[clampRange(slot - slotMidi(0), 0, kNumMidiSrc - 1)];
        }
        default: return "MACRO " + juce::String(slot - slotMacro(0) + 1);
    }
}

// The name a source was given (macros can be renamed), else its standard one
inline juce::String sourceName(const juce::ValueTree& state, int slot)
{
    const auto own = state.getProperty("label", "").toString();
    return own.isNotEmpty() ? own : slotName(slot);
}

inline juce::String slotShortName(int slot)
{
    switch (slotClassOf(slot))
    {
        case SC_LFO: return "L" + juce::String(slot - slotLFO(0) + 1);
        case SC_RND: return "R" + juce::String(slot - slotRnd(0) + 1);
        case SC_ENV: return "E" + juce::String(slot - slotEnv(0) + 1);
        case SC_SEQ: return "S" + juce::String(slot - slotSeq(0) + 1);
        case SC_MIDI: return "MI";
        default: return "M" + juce::String(slot - slotMacro(0) + 1);
    }
}

inline juce::Colour slotColour(int slot)
{
    switch (slotClassOf(slot))
    {
        case SC_LFO:   return juce::Colour(0xFF86A6C6);
        case SC_RND:   return juce::Colour(0xFFA992BE);
        case SC_ENV:   return juce::Colour(0xFFD08A6A);
        case SC_SEQ:   return juce::Colour(0xFF94AE80);
        case SC_MIDI:  return juce::Colour(0xFFCDAF6E);
        default:       return juce::Colour(0xFFD9D0C0);
    }
}

// Per-voice modulation destinations (not host parameters).
inline constexpr const char* kDestVoiceAmp   = "v_amp";
inline constexpr const char* kDestVoicePitch = "v_pitch";
inline constexpr const char* kDestVoicePan   = "v_pan";

enum PadSourceType
{
    SRC_SAMPLE = 0,
    SRC_KICK = 1,
    SRC_SNARE = 2,
    SRC_HAT_CLOSED = 3,
    SRC_HAT_OPEN = 4,
    SRC_CLAP = 5,
    SRC_TOM = 6,
    SRC_CRASH = 7,
    SRC_RIDE = 8,
    SRC_RIM = 9,
    SRC_BELL = 10,
    SRC_CONGA = 11,
    SRC_LUA = 12,
    SRC_COUNT
};

inline bool padSourceUsesLua(int source, bool scriptEnabled)
{
    return source != SRC_SAMPLE && (source == SRC_LUA || scriptEnabled);
}

inline const char* padSourceTypeName(int srcType)
{
    switch (srcType)
    {
        case SRC_SAMPLE:     return "Sample Playback";
        case SRC_KICK:       return "Kick 808";
        case SRC_SNARE:      return "Snare 808";
        case SRC_HAT_CLOSED: return "Closed Hat";
        case SRC_HAT_OPEN:   return "Open Hat";
        case SRC_CLAP:       return "Handclap";
        case SRC_TOM:        return "Tom Drum";
        case SRC_CRASH:      return "Crash Cymbal";
        case SRC_RIDE:       return "Ride Cymbal";
        case SRC_RIM:        return "Rimshot";
        case SRC_BELL:       return "Cowbell / Bell";
        case SRC_CONGA:      return "Conga / Bongo";
        case SRC_LUA:        return "Lua DSP Script";
        default:             return "Sample Playback";
    }
}

inline const char* padCategoryName(int srcType)
{
    switch (srcType)
    {
        case SRC_SAMPLE:     return "SMPL";
        case SRC_KICK:       return "KICK";
        case SRC_SNARE:      return "SNAR";
        case SRC_HAT_CLOSED: return "CHAT";
        case SRC_HAT_OPEN:   return "OHAT";
        case SRC_CLAP:       return "CLAP";
        case SRC_TOM:        return "TOM";
        case SRC_CRASH:      return "CRSH";
        case SRC_RIDE:       return "RIDE";
        case SRC_RIM:        return "RIM";
        case SRC_BELL:       return "BELL";
        case SRC_CONGA:      return "CONG";
        case SRC_LUA:        return "LUA";
        default:             return "PAD";
    }
}

inline juce::StringArray insertFxNames()
{
    return { "Off", "Flanger", "Chorus", "Crusher", "Phaser", "Overdrive", "Fuzz", "Tape Echo", "Plate Reverb",
             "Pitch Shift", "Formant", "Ring Mod", "Hall Reverb", "Chamber Reverb", "Spring Reverb", "Gated Reverb",
             "Ping-Pong Delay", "Dub Delay", "Tube Saturator", "Wavefolder", "Freq Shifter", "Stereo Detuner" };
}

// The four knobs of each insert effect, in the order of ifx1..ifx4. "" = this effect does not use the knob.
inline juce::StringArray insertFxKnobs(int fx)
{
    switch (fx)
    {
        case 1:  return { "RATE", "DEPTH", "FEEDBACK", "MIX" };
        case 2:  return { "RATE", "DEPTH", "MIX", "FEEDBACK" };
        case 3:  return { "BITS", "DOWNSMPL", "MIX", "" };
        case 4:  return { "RATE", "DEPTH", "CENTRE", "FEEDBACK" };
        case 5:  return { "DRIVE", "TONE", "", "MIX" };
        case 6:  return { "GAIN", "BITE", "LOW CUT", "MIX" };
        case 7:  return { "TIME", "FEEDBACK", "DAMP", "MIX" };
        case 8:  return { "", "DECAY", "DAMP", "MIX" };
        case 9:  return { "PITCH", "FINE", "FEEDBACK", "MIX" };
        case 10: return { "VOWEL", "RESON", "BRIGHT", "MIX" };
        case 11: return { "FREQ", "SHAPE", "DRIVE", "MIX" };
        case 12: return { "SIZE", "DAMP", "", "MIX" };
        case 13: return { "DECAY", "SIZE", "DAMP", "MIX" };
        case 14: return { "TENSION", "BOING", "DAMP", "MIX" };
        case 15: return { "GATE", "", "TONE", "MIX" };
        case 16: return { "TIME", "FEEDBACK", "DAMP", "MIX" };
        case 17: return { "TIME", "FEEDBACK", "CUTOFF", "MIX" };
        case 18: return { "DRIVE", "BIAS", "TONE", "MIX" };
        case 19: return { "FOLDS", "SYMMETRY", "SMOOTH", "MIX" };
        case 20: return { "SHIFT", "FEEDBACK", "DIR", "MIX" };
        case 21: return { "DETUNE", "SPREAD", "FEEDBACK", "MIX" };
        default: return { "", "", "", "" };
    }
}

inline juce::StringArray filterTypeNames() { return { "Off (Bypass)", "Lowpass 12dB", "Highpass 12dB", "Bandpass 12dB", "Notch 12dB" }; }

struct PadParamDef { const char* base; const char* label; };

// Order here defines the index used by PluginProcessor::fillPadParams - keep in sync!
inline constexpr PadParamDef kPadParams[] = {
    { "lvl",   "Level" },     { "pan",   "Pan" },
    { "tune",  "Tune" },      { "dec",   "Decay" },
    { "eqlf",  "EQ Lo Hz" },  { "eqlg",  "EQ Lo dB" },
    { "eqmf",  "EQ Mid Hz" }, { "eqmg",  "EQ Mid dB" },
    { "eqhf",  "EQ Hi Hz" },  { "eqhg",  "EQ Hi dB" },
    { "cthr",  "Comp Thr" },  { "crat",  "Comp Ratio" },
    { "catk",  "Comp Atk" },  { "crel",  "Comp Rel" },
    { "drv",   "Drive" },
    { "fx",    "FX Type" },   { "fx1",   "FX P1" },
    { "fx2",   "FX P2" },     { "fx3",   "FX P3" },
    { "fx4",   "FX P4" },     { "fx5",   "FX P5" },
    { "snda",  "Send A" },    { "sndb",  "Send B" },
    { "sndc",  "Send C" },    { "sndd",  "Send D" },
    { "chok",  "Choke" },     { "obus",  "Out Bus" },
    { "pmode", "Mode" },      { "mchan", "MIDI Ch" },
    { "mnote", "MIDI Note" }, { "src",   "Source" },
    { "satk",  "SMPL Atk" },  { "sdec",  "SMPL Dec" },
    { "ssus",  "SMPL Sus" },  { "srel",  "SMPL Rel" },
    { "ifx",   "Insert FX" }, { "ifx1",  "IFX P1" },
    { "ifx2",  "IFX P2" },    { "ifx3",  "IFX P3" },
    { "ifx4",  "IFX P4" },
    { "vcft",  "VCF Type" },  { "vcfc",  "VCF Cut" },
    { "vcfr",  "VCF Res" },   { "vcfe",  "VCF Env" },
    { "cmg",   "Comp Gain" }, { "vcfd", "VCF Drive" }
};
constexpr int kNumPadParams = (int) (sizeof(kPadParams) / sizeof(kPadParams[0])); // 46

struct PadParams
{
    float level = 0.55f, pan = 0.f, tune = 0.f, decay = 1.f;
    float eqLF = 200.f, eqLG = 0.f, eqMF = 1000.f, eqMG = 0.f, eqHF = 8000.f, eqHG = 0.f;
    float cThr = 0.f, cRat = 1.f, cAtk = 5.f, cRel = 100.f, cMg = 0.f;
    float drive = 0.f;
    int   fxType = 0;
    float fx1 = 0.5f, fx2 = 0.5f, fx3 = 0.5f, fx4 = 0.5f, fx5 = 0.5f;
    float sendA = 0.f, sendB = 0.f, sendC = 0.f, sendD = 0.f;
    int   choke = 0, outBus = 1, mode = 0, mchan = 0, mnote = 36, srcType = 0;
    float smplAtk = 0.001f, smplDec = 1.0f, smplSus = 1.0f, smplRel = 0.1f;
    int   ifxType = 0;
    float ifx1 = 0.5f, ifx2 = 0.5f, ifx3 = 0.5f, ifx4 = 0.5f;
    int   vcfType = 0; // 0: Bypass, 1: LP, 2: HP, 3: BP, 4: Notch
    float vcfCut = 20000.f;
    float vcfRes = 0.707f;
    float vcfEnv = 0.0f; // Legacy parameter for saved sessions.
    float vcfDrive = 0.0f;
};

inline juce::String padParamId(int pad, juce::StringRef base)
{
    return "p" + juce::String(pad) + "_" + base;
}

inline juce::String padName(int pad)
{
    return juce::String::charToString((juce::juce_wchar) ('A' + pad / kPadsPerBank)) + juce::String(pad % kPadsPerBank + 1).paddedLeft('0', 2);
}

// The colours a pad can be given. A new pad has its bank's own colour, which means "automatic": by its kind of sound.
inline constexpr int kPadColours[8] = { (int) 0xFF3A6EA6, (int) 0xFF3E8E5B, (int) 0xFFC2703B, (int) 0xFF8E5BC8,
                                        (int) 0xFFC74B5B, (int) 0xFF4BB8C7, (int) 0xFFB8A63A, (int) 0xFF7A7F8A };
inline constexpr const char* kPadColourNames[8] = { "Blue", "Green", "Copper", "Violet", "Red", "Teal", "Olive", "Grey" };
inline constexpr int kAutoPadColours[kNumBanks] = { (int) 0xFF3A6EA5, (int) 0xFF3E8E5A, (int) 0xFFC2703A, (int) 0xFF8E5BC7 };

inline juce::Colour padDisplayColour(int stored, const juce::String& name)
{
    bool automatic = false;
    for (int c : kAutoPadColours) automatic = automatic || c == stored;
    if (! automatic)
    {
        const juce::Colour c((juce::uint32) stored);
        return juce::Colour::fromHSV(c.getHue(), c.getSaturation() * 0.55f, juce::jlimit(0.62f, 0.78f, c.getBrightness()), 1.f);
    }
    const auto n = name.toLowerCase();
    const auto has = [&n](std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (n.contains(w)) return true;
        return false;
    };
    if (has({ "kick", "bass drum", "deep bass", "bd" }))                                   return juce::Colour(0xFFC48462); // copper
    if (has({ "snare", "clap", "rim", "stick" }))                                          return juce::Colour(0xFFC9AD7C); // sand
    if (has({ "hat", "shaker", "maraca", "cabasa" }))                                      return juce::Colour(0xFF93A9AF); // steel
    if (has({ "crash", "ride", "splash", "china", "cymbal" }))                             return juce::Colour(0xFFA8B08E); // olive
    if (has({ "tom", "conga", "bongo", "cowbell", "bell", "wood", "agogo", "cha-cha", "perc", "clave", "block", "tamb" })) return juce::Colour(0xFFB08F96); // rose ash
    return juce::Colour(0xFF93A0BD);                                                       // blue slate: synths, effects, the rest
}

inline juce::String destDisplayName(const juce::String& id)
{
    if (id == kDestVoiceAmp)   return "VOICE Amp";
    if (id == kDestVoicePitch) return "VOICE Pitch";
    if (id == kDestVoicePan)   return "VOICE Pan";

    if (id.startsWithChar('p') && id.contains("_"))
    {
        const int pad = id.substring(1, id.indexOf("_")).getIntValue();
        if (pad >= 0 && pad < kNumPads)
        {
            const auto base = id.substring(id.indexOf("_") + 1);
            for (const auto& d : kPadParams)
                if (base == d.base)
                    return padName(pad) + " " + d.label;
        }
    }
    if (id.startsWith("aux") && id.contains("_"))
    {
        const auto knob = id.fromFirstOccurrenceOf("_", false, false);
        return "Aux " + juce::String(id.substring(3).getIntValue() + 1) + " "
             + (knob == "RETURN" ? juce::String("Return") : knob == "PAN" ? juce::String("Pan") : "Knob " + knob.getLastCharacters(1));
    }
    static const std::pair<const char*, const char*> bus[] = {
        { "m_drv", "Drive" }, { "m_vol", "Volume" }, { "m_ceil", "Limiter Ceiling" }, { "m_cthr", "Comp Threshold" }, { "m_crat", "Comp Ratio" }, { "m_cgan", "Comp Makeup" },
        { "m_catk", "Comp Attack" }, { "m_crel", "Comp Release" }, { "m_eqlg", "EQ Low Gain" }, { "m_eqlmg", "EQ Low-Mid Gain" },
        { "m_eqhmg", "EQ Hi-Mid Gain" }, { "m_eqhg", "EQ High Gain" },
    };
    for (const auto& b : bus)
        if (id == b.first)
            return juce::String("Master ") + b.second;
    if (id.startsWith("m_eqf") || id.startsWith("m_eqq"))
        return "Master EQ " + juce::String(id.getTrailingIntValue() + 1) + (id[4] == 'f' ? " Freq" : " Width");

    static const std::pair<const char*, const char*> globals[] = {
        { "master",  "Master Level" }, { "revsize", "Reverb Size" },
        { "revdamp", "Reverb Damp" },  { "dlytime", "Delay Time" },
        { "dlyfb",   "Delay Feedback" },
    };
    for (const auto& g : globals)
        if (id == g.first)
            return g.second;

    if (id.length() == 2 && id.startsWithChar('m'))
        return "MACRO " + juce::String(id.substring(1).getIntValue() + 1);

    return id;
}

inline juce::Font uiFont(float size, bool bold = false)
{
    juce::Font f{ juce::FontOptions(size) };
    if (bold)
        f.setBold(true);
    return f;
}

} // namespace f64
