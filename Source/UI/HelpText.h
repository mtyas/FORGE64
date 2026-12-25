#pragma once
#include <JuceHeader.h>

namespace f64::ui {

// One sentence for each control of a pad, by parameter name
inline juce::String padHelp(const juce::String& base)
{
    static const std::pair<const char*, const char*> texts[] = {
        { "lvl", "How loud this pad is." }, { "pan", "Where the pad sits between left and right." },
        { "tune", "Pitch in semitones." }, { "dec", "How long the sound rings." },
        { "drv", "Warm saturation before the filter." },
        { "satk", "How long the sample takes to fade in." }, { "sdec", "How long it takes to fall to the sustain level." },
        { "ssus", "The level it holds after the decay." }, { "srel", "How long it takes to fade out at the end." },
        { "vcfc", "Where the filter starts to cut. You can also drag the point in the curve." },
        { "vcfr", "How sharp the filter is at the cutoff." }, { "vcfd", "Pushes the filter into saturation." },
        { "eqlf", "Frequency of the low band." }, { "eqlg", "Boost or cut of the low band." },
        { "eqmf", "Frequency of the middle band." }, { "eqmg", "Boost or cut of the middle band." },
        { "eqhf", "Frequency of the high band." }, { "eqhg", "Boost or cut of the high band." },
        { "cthr", "The level above which the compressor turns the pad down. 0 dB with a ratio of 1:1 does nothing." },
        { "crat", "How strongly it turns down." }, { "catk", "How fast it reacts." }, { "crel", "How fast it lets go." },
        { "cmg", "Gain after the compressor, to make up what was lost." },
        { "snda", "How much of this pad goes to Aux 1 (Mix & FX page)." }, { "sndb", "How much of this pad goes to Aux 2 (Mix & FX page)." },
        { "sndc", "How much of this pad goes to Aux 3 (Mix & FX page)." }, { "sndd", "How much of this pad goes to Aux 4 (Mix & FX page)." },
        { "chok", "Pads with the same number cut each other off, as an open and a closed hi-hat do." },
        { "obus", "The plugin output that this pad plays through." },
        { "pmode", "Drum Trigger: one note plays this pad. Chromatic: every key plays it at its own pitch." },
        { "mchan", "The MIDI channel this pad listens to." }, { "mnote", "The MIDI note that plays this pad." },
    };
    for (const auto& t : texts)
        if (base == t.first)
            return t.second;
    return {};
}

} // namespace f64::ui
