#pragma once
#include <JuceHeader.h>
#include <vector>

namespace f64 {

/** Complete scripts made with lib, to start from */
struct ScriptExample { const char* name; const char* code; };

inline const std::vector<ScriptExample>& scriptExamples()
{
    static const std::vector<ScriptExample> examples {
{ "Kick", R"(-- P1: Click
-- P2: Sweep
-- P3: Drive
local osc, env, sweep = lib.sine(), lib.env(), lib.env()
local click = lib.highpass()

function process()
    if trig then osc:reset() env:reset() sweep:reset() end
    local hz = 48 * 2 ^ (param("tune") / 12)
    local clickLevel, depth, drive = param("p1"), 60 + 400 * param("p2"), param("p3")
    local decay = param("decay")
    for i = 0, n - 1 do
        local s = sweep(0, 0.09)
        local x = osc(hz + depth * s * s) * env(0.001, decay)
        x = lib.drive(x + click(rnd(-1, 1), 3000) * s * s * s * clickLevel, drive) * vel
        outL(i, x) outR(i, x)
    end
end
)" },
{ "Plucked string", R"(-- P1: Bright
-- P2: Pluck
-- P3: Width
local left, right, pluck, tone = lib.string(), lib.string(), lib.env(), lib.lowpass()

function process()
    if trig then pluck:reset() end
    local hz = lib.hz(45 + param("tune"))
    local bright, hard, width = param("p1"), 500 + 9000 * param("p2"), param("p3")
    local decay = 0.2 + param("decay") * 2
    for i = 0, n - 1 do
        local x = tone(rnd(-1, 1), hard) * pluck(0.0005, 0.02) * vel
        local a = left(x, hz, decay, bright)
        local b = right(x, hz * (1 + 0.004 * width), decay, bright)
        outL(i, 0.5 * a) outR(i, 0.5 * b)
    end
end
)" },
{ "Acid bass", R"(-- P1: Cutoff
-- P2: Reso
-- P3: Env Amt
-- P4: Shape
local saw, square, filter, amp, sweep = lib.saw(), lib.square(), lib.lowpass(), lib.env(), lib.env()

function process()
    if trig then amp:reset() sweep:reset() end
    local hz = lib.hz(33 + param("tune"))
    local cutoff, reso, depth, shape = 60 * 60 ^ param("p1"), 0.98 * param("p2"), 5 * param("p3"), param("p4")
    local decay = param("decay")
    for i = 0, n - 1 do
        local x = saw(hz) * (1 - shape) + square(hz) * shape
        x = filter(x, cutoff * 2 ^ (depth * sweep(0.002, decay * 0.6)), reso)
        x = lib.drive(x, param("drive")) * amp(0.002, decay * 2) * vel * 0.6
        outL(i, x) outR(i, x)
    end
end
)" },
{ "Metal hat", R"(-- P1: Tone
-- P2: Noise
local a, b, c = lib.square(), lib.square(), lib.square()
local env, high, band = lib.env(), lib.highpass(), lib.bandpass()

function process()
    if trig then env:reset() end
    local t = 2 ^ (param("tune") / 12)
    local hz, noise = 5000 + 6000 * param("p1"), param("p2")
    local decay = param("decay") * 0.5
    for i = 0, n - 1 do
        local x = a(317 * t) * b(421.7 * t) + c(613.3 * t) * a(0)
        x = x * (1 - noise) + rnd(-1, 1) * noise
        x = high(band(x, hz, 0.3) * 2, hz * 0.7) * env(0.0005, decay) * vel
        outL(i, x) outR(i, x)
    end
end
)" },
{ "Ping-pong echo for the pad's input", R"(-- P1: Time
-- P2: Feedback
-- P3: Mix
local left, right, soft = lib.delay(1), lib.delay(1), lib.lowpass()
local back = 0

function process()
    local seconds, feedback, mix = 0.05 + 0.7 * param("p1"), 0.9 * param("p2"), param("p3")
    for i = 0, n - 1 do
        local l, r = inL(i), inR(i)
        local a = left((l + r) * 0.5 + back * feedback, seconds)
        local b = right(a, seconds)
        back = soft(b, 4500)
        outL(i, l + a * mix) outR(i, r + b * mix)
    end
end
)" } };
    return examples;
}

} // namespace f64
