#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include "../Engine/PadDefs.h"

#if FORGE64_SCRIPTING
extern "C" {
#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"
}
#endif

namespace f64 {

// Embedded, sandboxed Lua engine - one VM per pad.
//
// Script API (v1, maps 1:1 onto the planned LuaJIT C-FFI interface):
//   function process()        -- called once per audio block while the pad sounds
//     inL(i) / inR(i)         -- read input sample, i in [0, n)
//     outL(i, v) / outR(i, v) -- write output sample
//     n, sr                   -- block size, sample rate
//     vel, age                -- trigger velocity, seconds since last hit
//     lib.*                   -- ready-made oscillators, filters, delays: see LuaLibrary.h
//     watch(name, value)      -- shows a value in the script editor
//     param("level"|"tune"|"drive"|"fx1"...) -- effective pad DSP parameters
//
// Sandbox: base/table/string/math only (no io/os/package/load/dofile/print),
// plus an instruction-count hook so runaway scripts are killed per call.
class LuaEngine
{
public:
    LuaEngine() = default;
    ~LuaEngine();

    void setScript(int pad, const juce::String& code, bool enable);   // message thread
    bool enabledFor(int pad) const { return slots[(size_t) pad].enabled.load(); }
    juce::String errorFor(int pad) const;
    // What setScript() was last given. Message thread only
    const juce::String& codeOf(int pad) const { return slots[(size_t) pad].code; }
    bool wantedOn(int pad) const { return slots[(size_t) pad].wanted; }

    /** What the pad's script shows with watch("name", value). Message thread only */
    struct Watched { juce::String name; float value, low, high; };
    std::vector<Watched> getWatched(int pad);
    void watch(int pad, const char* name, float value);

    // Audio thread: runs the pad's process() in-place over the pad buffer.
    void process(int pad, float* L, float* R, int n, double sr,
                 float vel, double age, const PadParams& p, bool trig = false, int note = 60);

    struct Ctx
    {
        const float* inL = nullptr;
        const float* inR = nullptr;
        float* outL = nullptr;
        float* outR = nullptr;
        int n = 0;
        double sr = 48000.0;
        float vel = 1.f;
        double age = 0.0;
        bool trig = false;
        int note = 60;
        const PadParams* params = nullptr;
        int pad = 0;
        uint32_t* noiseSeed = nullptr; // the pad's own rnd() sequence
    };

    Ctx* activeCtxGet() { return activeCtx; } // used by C closures

private:
    struct Slot
    {
        juce::CriticalSection lock;      // setScript (message) vs process (audio)
        std::atomic<bool> enabled { false };
        juce::String error, code;
        bool wanted = false;

        // A name is written before the count that makes it visible, and does not change after that
        struct Watch { char name[24] {}; std::atomic<float> value { 0.f }, low { 0.f }, high { 0.f }; std::atomic<bool> fresh { true }; };
        std::array<Watch, 8> watches;
        std::atomic<int> numWatches { 0 };
#if FORGE64_SCRIPTING
        lua_State* L = nullptr;
        uint32_t noiseSeed = 123456789;
#endif
    };

#if FORGE64_SCRIPTING
    void closeState(Slot& s);
#endif

    Slot slots[kNumPads];
    // Per-thread: pads may be processed concurrently on DSP worker threads.
    static inline thread_local Ctx* activeCtx = nullptr;
};

} // namespace f64
