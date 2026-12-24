#pragma once
#include "LuaEngine.h"

#if FORGE64_SCRIPTING
#include <algorithm>
#include <cmath>

namespace f64 {

/** The building blocks scripts can use as "lib". Each one is made once, outside process(), and then called for
    every sample, for example:

        local osc, filter = lib.saw(), lib.lowpass()
        ... filter(osc(110), 800, 0.5)

    They run as compiled code, so they are much cheaper than the same thing written in Lua, and never allocate
    memory while they play. */
namespace LuaLibrary {

inline LuaEngine::Ctx* context(lua_State* L)
{
    return static_cast<LuaEngine*>(lua_touserdata(L, lua_upvalueindex(1)))->activeCtxGet();
}

inline double sampleRate(lua_State* L)
{
    auto* ctx = context(L);
    return ctx != nullptr && ctx->sr > 1000.0 ? ctx->sr : 48000.0;
}

inline double finite(lua_State* L, int index, double fallback = 0.0)
{
    const double x = lua_isnoneornil(L, index) ? fallback : lua_tonumber(L, index);
    return std::isfinite(x) ? x : fallback;
}

/** Rounds off the jump of a saw or square, which removes most of its aliasing */
inline double smoothStep(double phase, double step)
{
    if (phase < step) { const double t = phase / step; return t + t - t * t - 1.0; }
    if (phase > 1.0 - step) { const double t = (phase - 1.0) / step; return t * t + t + t + 1.0; }
    return 0.0;
}

struct Oscillator
{
    double phase = 0.0;
    void reset() { phase = 0.0; }
    double advance(double step) { const double p = phase; phase += step; phase -= std::floor(phase); return p; }
    static double stepFor(lua_State* L) { return juce::jlimit(0.0, 0.49, std::abs(finite(L, 2)) / sampleRate(L)); }
};

struct Sine : Oscillator
{
    static constexpr const char* name = "sine";
    double next(lua_State* L) { return std::sin(juce::MathConstants<double>::twoPi * advance(stepFor(L))); }
};

struct Saw : Oscillator
{
    static constexpr const char* name = "saw";
    double next(lua_State* L) { const double step = stepFor(L), p = advance(step); return 2.0 * p - 1.0 - smoothStep(p, step); }
};

struct Square : Oscillator
{
    static constexpr const char* name = "square";
    double next(lua_State* L)
    {
        const double step = stepFor(L), width = juce::jlimit(0.02, 0.98, finite(L, 3, 0.5)), p = advance(step);
        double q = p + 1.0 - width;
        q -= std::floor(q);
        return (p < width ? 1.0 : -1.0) + smoothStep(p, step) - smoothStep(q, step);
    }
};

/** env(attackSeconds, decaySeconds): up in a line, then down as a curve that has fallen by 60 dB after the decay time */
struct Envelope
{
    static constexpr const char* name = "env";
    double level = 0.0;
    bool rising = true;
    void reset() { level = 0.0; rising = true; }
    double next(lua_State* L)
    {
        const double sr = sampleRate(L);
        if (rising)
        {
            level += 1.0 / juce::jmax(1.0, finite(L, 2) * sr);
            if (level < 1.0) return level;
            level = 1.0;
            rising = false;
            return level;
        }
        level *= std::exp(-6.9078 / juce::jmax(1.0, finite(L, 3, 0.3) * sr));
        return level;
    }
};

/** filter(x, hz, resonance 0..1) */
template <int type>
struct Filter
{
    static constexpr const char* name = type == 0 ? "lowpass" : type == 1 ? "bandpass" : "highpass";
    double a = 0.0, b = 0.0;
    void reset() { a = b = 0.0; }
    double next(lua_State* L)
    {
        const double x = finite(L, 2), sr = sampleRate(L);
        const double g = std::tan(juce::MathConstants<double>::pi * juce::jlimit(5.0, 0.45 * sr, finite(L, 3, 1000.0)) / sr);
        const double k = 2.0 - 1.98 * juce::jlimit(0.0, 1.0, finite(L, 4));
        const double band = (g * (x - b) + a) / (1.0 + g * (g + k)), low = b + g * band;
        a = 2.0 * band - a;
        b = 2.0 * low - b;
        if (! std::isfinite(a + b)) reset();
        return type == 0 ? low : type == 1 ? k * band : x - k * band - low;
    }
};

/** A delay whose memory follows it in the same Lua object, long enough for a time at 96 kHz */
struct Line
{
    float* data;
    size_t size, position = 0;
    static size_t sizeFor(double seconds) { return (size_t) (juce::jlimit(0.001, 2.0, seconds) * 96000.0) + 4; }
    Line(float* memory, size_t length) : data(memory), size(length) { reset(); }
    void reset() { std::fill(data, data + size, 0.0f); position = 0; }
    void write(double x) { data[position] = (float) juce::jlimit(-100.0, 100.0, x); if (++position == size) position = 0; }
    double read(double samples) const // 1 is what was written last
    {
        const double d = juce::jlimit(1.0, (double) size - 2.0, samples);
        const auto whole = (size_t) d;
        const double part = d - (double) whole;
        const auto at = [&](size_t back) { return (double) data[(position + size - back) % size]; };
        return at(whole) + part * (at(whole + 1) - at(whole));
    }
};

/** lib.delay(longest time); delay(x, seconds, feedback) */
struct Delay
{
    static constexpr const char* name = "delay";
    Line line;
    static size_t memory(lua_State* L) { return Line::sizeFor(finite(L, 1, 1.0)); }
    Delay(float* data, size_t size) : line(data, size) {}
    void reset() { line.reset(); }
    double next(lua_State* L)
    {
        const double out = line.read(finite(L, 3) * sampleRate(L));
        line.write(finite(L, 2) + out * juce::jlimit(-0.99, 0.99, finite(L, 4)));
        return out;
    }
};

/** string(x, hz, decaySeconds, brightness 0..1): a string that x plucks, bows or hits */
struct String
{
    static constexpr const char* name = "string";
    Line line;
    double last = 0.0;
    static size_t memory(lua_State*) { return Line::sizeFor(0.06); }
    String(float* data, size_t size) : line(data, size) {}
    void reset() { line.reset(); last = 0.0; }
    double next(lua_State* L)
    {
        const double sr = sampleRate(L), hz = juce::jlimit(20.0, 0.3 * sr, finite(L, 3, 110.0));
        const double damp = 0.5 * (1.0 - juce::jlimit(0.0, 1.0, finite(L, 5, 0.5)));
        const double back = line.read(sr / hz - damp); // the damping filter below takes that long
        const double loss = std::exp(-6.9078 / (hz * juce::jmax(0.01, finite(L, 4, 1.0))));
        const double damped = back + damp * (last - back);
        last = back;
        const double out = finite(L, 2) + damped * loss;
        line.write(out);
        return out;
    }
};

template <class T> int call(lua_State* L)
{
    lua_pushnumber(L, static_cast<T*>(lua_touserdata(L, 1))->next(L)); // the metatable is locked, so 1 is always a T
    return 1;
}

template <class T> int reset(lua_State* L)
{
    static_cast<T*>(luaL_checkudata(L, 1, T::name))->reset();
    return 0;
}

template <class T> int create(lua_State* L)
{
    static_assert(std::is_trivially_destructible_v<T>); // so that Lua can simply drop it
    if (context(L) != nullptr) // needs memory, and would start again with every block
        return luaL_error(L, "make lib.%s outside process()", T::name);
    if constexpr (std::is_constructible_v<T, float*, size_t>)
    {
        const size_t size = T::memory(L);
        auto* memory = static_cast<char*>(lua_newuserdatauv(L, sizeof(T) + size * sizeof(float), 0));
        new (memory) T(reinterpret_cast<float*>(memory + sizeof(T)), size);
    }
    else
    {
        new (lua_newuserdatauv(L, sizeof(T), 0)) T();
    }
    luaL_setmetatable(L, T::name);
    return 1;
}

/** Adds lib.<name> to the table on top of the stack */
template <class T> void add(lua_State* L, LuaEngine* engine)
{
    luaL_newmetatable(L, T::name);
    lua_pushlightuserdata(L, engine);
    lua_pushcclosure(L, call<T>, 1);
    lua_setfield(L, -2, "__call");
    lua_newtable(L);
    lua_pushcfunction(L, reset<T>);
    lua_setfield(L, -2, "reset");
    lua_setfield(L, -2, "__index");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable"); // scripts cannot get at the functions above
    lua_pop(L, 1);
    lua_pushlightuserdata(L, engine);
    lua_pushcclosure(L, create<T>, 1);
    lua_setfield(L, -2, T::name);
}

inline int noteToHz(lua_State* L)
{
    lua_pushnumber(L, 440.0 * std::exp2((finite(L, 1, 69.0) - 69.0) / 12.0));
    return 1;
}

inline int drive(lua_State* L)
{
    const double x = finite(L, 1), gain = 1.0 + 20.0 * juce::jlimit(0.0, 1.0, finite(L, 2));
    lua_pushnumber(L, std::tanh(x * gain) / std::tanh(gain));
    return 1;
}

inline void install(lua_State* L, LuaEngine* engine)
{
    lua_newtable(L);
    add<Sine>(L, engine);
    add<Saw>(L, engine);
    add<Square>(L, engine);
    add<Envelope>(L, engine);
    add<Filter<0>>(L, engine);
    add<Filter<1>>(L, engine);
    add<Filter<2>>(L, engine);
    add<Delay>(L, engine);
    add<String>(L, engine);
    lua_pushcfunction(L, noteToHz);
    lua_setfield(L, -2, "hz");
    lua_pushcfunction(L, drive);
    lua_setfield(L, -2, "drive");
    lua_setglobal(L, "lib");
}

} // namespace LuaLibrary
} // namespace f64
#endif
