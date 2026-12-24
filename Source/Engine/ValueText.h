#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <functional>

// How values are written, in the window and in the host, and how typed ones are read.
namespace f64::ValueText {

enum class Unit { Percent, Pan, Semitones, Seconds, SampleAttack, SampleTime, Hertz, Decibels, Ratio, Milliseconds, Q };

inline juce::String number(float x, int places)
{
    const auto text = places == 0 ? juce::String(juce::roundToInt(x)) : juce::String(x, places);
    return text.containsAnyOf("123456789") ? text : text.trimCharactersAtStart("-"); // never "-0.0"
}

inline juce::String signedNumber(float x, int places)
{
    const auto t = number(x, places);
    return (x > 0.f && t.containsAnyOf("123456789") ? "+" : "") + t;
}

inline juce::String time(float seconds)
{
    const float ms = seconds * 1000.f;
    if (ms < 9.995f)  return number(ms, 2) + " ms";
    if (ms < 999.5f)  return number(ms, ms < 99.95f ? 1 : 0) + " ms";
    return number(seconds, 2) + " s";
}

inline juce::String write(Unit unit, float v)
{
    switch (unit)
    {
        case Unit::Percent:      return number(v * 100.f, 1) + "%";
        case Unit::Pan:
        {
            const auto t = number(std::abs(v) * 100.f, 0);
            return t == "0" ? juce::String("C") : (v < 0.f ? "L" : "R") + t;
        }
        case Unit::Semitones:    return signedNumber(v, 2) + " st";
        case Unit::Seconds:      return time(v);
        // The sampler plays these longer than the stored number (see VoicePool)
        case Unit::SampleAttack: return time(juce::jmax(0.0005f, v * 2.f));
        case Unit::SampleTime:   return time(juce::jmax(0.005f, v * 4.f));
        case Unit::Hertz:        return v >= 999.5f ? number(v * 0.001f, 2) + " kHz" : number(v, v < 99.95f ? 1 : 0) + " Hz";
        case Unit::Decibels:     return signedNumber(v, 1) + " dB";
        case Unit::Ratio:        return number(v, v < 9.995f ? 2 : 1) + ":1";
        case Unit::Milliseconds: return time(v * 0.001f);
        case Unit::Q:            return number(v, 2);
    }
    return {};
}

// The number in a text such as "1.20 kHz", "L35", "250 ms" or "4:1". Times come out in milliseconds.
inline double numberIn(const juce::String& text, bool isTime)
{
    const auto t = text.trim().toLowerCase();
    if (t.contains("inf") || t == "off") return -1.0e9;
    double v = t.retainCharacters("0123456789.-+:").upToFirstOccurrenceOf(":", false, false).getDoubleValue();
    if (t.contains("k")) v *= 1000.0;
    if (isTime && t.contains("s") && ! t.contains("ms")) v *= 1000.0;
    if (t.startsWithChar('l')) v = -std::abs(v);
    return v;
}

// Finds the position 0..1 whose text says the same as what was typed. Works for any rising scale.
inline double positionOf(const juce::String& typed, const std::function<juce::String(double)>& textAt)
{
    const bool isTime = textAt(0.0).endsWith("s");
    const double wanted = numberIn(typed, isTime);
    const auto shown = [&](double at) { return numberIn(textAt(at), isTime); };
    if (wanted <= shown(0.0)) return 0.0;
    if (wanted >= shown(1.0)) return 1.0;
    // Rounding makes the text a staircase: find both ends of the step that says this
    const auto edge = [&](bool upper)
    {
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 26; ++i)
        {
            const double mid = 0.5 * (lo + hi), v = shown(mid);
            if (upper ? v <= wanted + 1.0e-6 : v < wanted - 1.0e-6) lo = mid; else hi = mid;
        }
        return 0.5 * (lo + hi);
    };
    return 0.5 * (edge(false) + edge(true));
}

// Where a named value ("1/8", "BPM") lies on the scale, or -1 if no position has exactly this text.
inline double positionOfName(const juce::String& typed, const std::function<juce::String(double)>& textAt)
{
    const auto wanted = typed.removeCharacters(" ").toLowerCase();
    int first = -1, last = -1;
    for (int i = 0; i <= 600; ++i)
        if (textAt(i / 600.0).removeCharacters(" ").toLowerCase() == wanted)
        {
            if (first < 0) first = i;
            last = i;
        }
        else if (first >= 0)
            break;
    return first < 0 ? -1.0 : 0.5 * (first + last) / 600.0;
}

// What a knob of an insert effect does at this position: the same formulas as in PadChain.
inline juce::String insertFx(int fx, int knob, float v)
{
    const auto percent = [](float x) { return number(x * 100.f, 0) + "%"; };
    const auto hertz = [](float x) { return write(Unit::Hertz, x); };
    switch (fx * 10 + knob)
    {
        case 10:  return hertz(0.05f + v * 5.f);
        case 12:  return percent(juce::jmin(0.85f, v));
        case 20:  return hertz(juce::jmax(0.01f, v * 4.f));
        case 22:  return percent(0.3f + v * 0.5f);
        case 23:  return percent(v * 0.6f);
        case 30:  return number(2.f + v * 12.f, 1) + " bit";
        case 31:  return "1/" + number(1.f + v * 39.f, 1);
        case 32:  return percent(0.2f + v * 0.8f);
        case 40:  return hertz(juce::jmax(0.01f, v * 5.f));
        case 42:  return hertz(200.f + v * 6000.f);
        case 43:  return percent(v * 0.7f);
        case 51:  return hertz(400.f + v * 8000.f);
        case 62:  return hertz(20.f + v * 350.f);
        case 70:  return time(0.02f + v * 0.73f);
        case 71:  return percent(juce::jmin(0.85f, v));
        case 90:  return signedNumber((v - 0.5f) * 24.f, 1) + " st";
        case 91:  return signedNumber((v - 0.5f) * 100.f, 0) + " ct";
        case 92:  return percent(juce::jmin(0.75f, v));
        case 110: return hertz(20.f * std::pow(200.f, v));
        case 150: return time(0.04f + std::pow(juce::jlimit(0.f, 1.f, v), 1.6f) * 2.46f);
        case 152: return hertz(1000.f + v * 9000.f);
        case 160: return time(0.02f + v * 0.75f);
        case 161: return percent(juce::jmin(0.86f, v));
        case 170: return time(0.03f + v * 0.85f);
        case 171: return percent(juce::jmin(0.94f, v));
        case 172: return hertz(150.f + v * 8000.f);
        case 182: return hertz(1500.f + v * 10000.f);
        case 191: return signedNumber((v - 0.5f) * 200.f, 0) + "%";
        case 200: return signedNumber((v - 0.5f) * 1000.f, 0) + " Hz";
        case 201: return percent(juce::jmin(0.85f, v));
        case 202: return percent(v) + " up";
        case 210: return number(1.f + v * 36.f, 1) + " ct";
        case 211: return time(0.003f + v * 0.022f);
        case 212: return percent(juce::jmin(0.7f, v));
        default:  return percent(v);
    }
}

inline Unit unitOf(const juce::String& base)
{
    if (base == "pan") return Unit::Pan;
    if (base == "tune") return Unit::Semitones;
    if (base == "dec") return Unit::Seconds;
    if (base == "satk") return Unit::SampleAttack;
    if (base == "sdec" || base == "srel") return Unit::SampleTime;
    if (base == "eqlf" || base == "eqmf" || base == "eqhf" || base == "vcfc") return Unit::Hertz;
    if (base == "eqlg" || base == "eqmg" || base == "eqhg" || base == "cthr" || base == "cmg") return Unit::Decibels;
    if (base == "crat") return Unit::Ratio;
    if (base == "catk" || base == "crel" || base == "dlytime") return Unit::Milliseconds;
    if (base == "vcfr") return Unit::Q;
    return Unit::Percent;
}

inline juce::AudioParameterFloatAttributes attributes(Unit unit, const juce::NormalisableRange<float>& range)
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([unit](float v, int) { return write(unit, v); })
        .withValueFromStringFunction([unit, range](const juce::String& text)
        {
            const double at = positionOf(text, [&](double x) { return write(unit, range.convertFrom0to1((float) x)); });
            return range.snapToLegalValue(range.convertFrom0to1((float) at));
        });
}

} // namespace f64::ValueText
