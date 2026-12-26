#include "PadPreview.h"
#include "../PluginProcessor.h"

namespace f64 {

struct PadPreview::Studio
{
    LuaEngine lua;
};

PadPreview::PadPreview(Forge64Processor& p) : juce::Thread("FORGE64 pad pictures"), proc(p)
{
    for (int i = 0; i < kNumPads; ++i)
        known[(size_t) i].stamp = proc.grid().runtime(i).lastHitStamp.load();
}

PadPreview::~PadPreview()
{
    signalThreadShouldExit();
    notify();
    stopThread(10000);
}

// Everything that changes how the pad sounds
uint64_t PadPreview::fingerprint(int pad) const
{
    uint64_t h = 1469598103934665603ull;
    const auto add = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
    const auto addFloat = [&add](float v) { uint32_t bits = 0; std::memcpy(&bits, &v, sizeof(bits)); add(bits); };

    static const std::array<bool, kNumPadParams> matters = []
    {
        std::array<bool, kNumPadParams> m {};
        const juce::StringArray after { "lvl", "snda", "sndb", "sndc", "sndd", "chok", "obus", "mchan", "mnote" };
        for (size_t k = 0; k < m.size(); ++k) m[k] = ! after.contains(kPadParams[k].base);
        return m;
    }();
    for (int k = 0; k < kNumPadParams; ++k)
        if (matters[(size_t) k])
            if (const auto* par = proc.padParameter(pad, k))
                addFloat(par->getValue());

    auto& rt = proc.grid().runtime(pad);
    {
        const juce::ScopedLock sl(rt.lock);
        add((uint64_t) (juce::pointer_sized_uint) rt.sample.get());
        add(rt.layers.size());
        for (const auto& l : rt.layers) add((uint64_t) (juce::pointer_sized_uint) l.get());
    }
    for (const auto* v : { &rt.sampleStart, &rt.sampleEnd, &rt.loopStart, &rt.loopEnd }) addFloat(v->load());
    add((uint64_t) rt.layerMode.load() * 8 + (rt.loopOn.load() ? 4 : 0) + (rt.reverseOn.load() ? 2 : 0) + (rt.scriptOn.load() ? 1 : 0));
    const auto script = proc.grid().padState(pad).getProperty("script").toString();
    add((uint64_t) (juce::pointer_sized_uint) script.getCharPointer().getAddress()); // strings are shared, so another text has another address
    add(script.getNumBytesAsUTF8());
    if (proc.mods().connectionCount() > 0)
    {
        add((uint64_t) proc.mods().version());
        for (int m = 0; m < kNumMacros; ++m)
            if (const auto* v = proc.getAPVTS().getRawParameterValue("m" + juce::String(m)))
                addFloat(v->load());
    }
    add((uint64_t) proc.getSampleRate());
    return h == 0 ? 1 : h;
}

int PadPreview::follow(int pad)
{
    if (pad < 0 || pad >= kNumPads)
        return 0;
    auto& k = known[(size_t) pad];
    auto& rt = proc.grid().runtime(pad);
    const auto now = fingerprint(pad);
    const auto time = juce::Time::getMillisecondCounter();
    if (const auto stamp = rt.lastHitStamp.load(); stamp != k.stamp)
    {
        k.stamp = stamp;
        if (! rt.isMuted.load())
        {
            k.played = now;
            k.playedAt = time;
            k.wasPlayed = true;
        }
    }
    // While it still sounds, a hit shows as it is, whatever moves in the meantime
    k.real = k.wasPlayed && rt.shapeKnown.load() && (k.played == now || time - k.playedAt < 700u);

    if (! k.real && k.asked != now && ! k.waiting.load() && time - k.askedAt > 100u) // while a knob turns: ten times a second
    {
        k.askedAt = time;
        k.asked = now;
        k.waiting = true;
        auto job = std::make_unique<Job>();
        job->pad = pad;
        job->sampleRate = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
        job->tempo = proc.mods().getTempo();
        if (rt.scriptOn.load())
            job->script = proc.grid().padState(pad).getProperty("script").toString();
        for (int i = 0; i < kNumPadParams; ++i)
            if (const auto* par = proc.padParameter(pad, i))
                job->values[(size_t) i] = par->getValue();
        if (proc.mods().connectionCount() > 0)
            job->mods = std::make_unique<ModMatrix>(proc.getKit().getChildWithName("MODSRC").createCopy(),
                                                    proc.getKit().getChildWithName("MODMAT").createCopy(), proc.getAPVTS());
        {
            const juce::ScopedLock sl(queueLock);
            queue.push_back(std::move(job));
        }
        if (! isThreadRunning())
            startThread(juce::Thread::Priority::low);
        notify();
    }
    return k.serial.load() * 2 + (k.real ? 1 : 0);
}

bool PadPreview::get(int pad, Shape& out)
{
    if (pad < 0 || pad >= kNumPads)
        return false;
    follow(pad);
    const auto& k = known[(size_t) pad];
    if (! k.real && k.serial.load() == 0)
        return false;
    const auto& from = k.real ? proc.grid().runtime(pad).shape : k.shape;
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = from[i].load(std::memory_order_relaxed);
    return true;
}

bool PadPreview::finish(int firstPad, int numPads, int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (uint32_t) milliseconds;
    for (int p = firstPad; p < firstPad + numPads; ++p)
        while (true)
        {
            follow(p);
            const auto& k = known[(size_t) p];
            if (k.real || (! k.waiting.load() && k.asked == fingerprint(p)))
                break;
            if (juce::Time::getMillisecondCounter() > end)
                return false;
            juce::Thread::sleep(2);
        }
    return true;
}

void PadPreview::run()
{
    while (! threadShouldExit())
    {
        std::unique_ptr<Job> job;
        {
            const juce::ScopedLock sl(queueLock);
            if (! queue.empty())
            {
                job = std::move(queue.front());
                queue.erase(queue.begin());
            }
        }
        if (job == nullptr)
        {
            wait(-1);
            continue;
        }
        render(*job);
        known[(size_t) job->pad].waiting = false;
    }
}

void PadPreview::render(Job& job)
{
    const juce::ScopedNoDenormals noDenormals;
    if (studio == nullptr)
        studio = std::make_unique<Studio>();
    constexpr int block = 512;
    constexpr float velocity = 0.9f; // as the PLAY button
    const double sr = job.sampleRate;
    const int pad = job.pad;

    auto voices = std::make_unique<VoicePool>();
    voices->prepare(sr, block);
    voices->setDeps(&proc.grid(), job.mods.get());
    voices->setSilent(true);
    auto chain = std::make_unique<PadChain>();
    chain->prepare(sr, block);
    studio->lua.setScript(pad, job.script, job.script.isNotEmpty());

    PadParams pp;
    const auto readParams = [&]
    {
        Forge64Processor::assignPadParams(pp, [&](int k) -> float
        {
            const auto* par = proc.padParameter(pad, k);
            if (par == nullptr)
                return 0.f;
            const float offset = job.mods != nullptr ? job.mods->offsetFor(proc.padParameterId(pad, k)) : 0.f;
            return par->convertFrom0to1(juce::jlimit(0.f, 1.f, job.values[(size_t) k] + offset));
        });
    };
    readParams();
    const int note = pp.mnote;
    if (job.mods != nullptr)
    {
        job.mods->prepare(sr, block);
        job.mods->setTempo(job.tempo, false);
        job.mods->handleMidiMessage(juce::MidiMessage::noteOn(1, note, velocity));
        job.mods->hitPad(pad, note, 0);
    }

    std::array<std::atomic<float>, PadRuntime::kShapeBins> shape {};
    ShapeFollower follower;
    follower.restart(shape);
    const int perBin = juce::jmax(1, (int) (sr * 0.01));
    std::vector<VoicePool::TimedEvent> hit { { 0, { pad, velocity, note, 1, false } } };
    std::vector<float> left((size_t) block), right((size_t) block);
    for (int at = 0; at < perBin * PadRuntime::kShapeBins && ! threadShouldExit(); at += block)
    {
        if (job.mods != nullptr)
        {
            job.mods->renderSources(block);
            job.mods->computeOffsets();
            readParams();
        }
        std::fill(left.begin(), left.end(), 0.f);
        std::fill(right.begin(), right.end(), 0.f);
        voices->renderPad(pad, left.data(), right.data(), block, sr, pp, hit);
        if (voices->padActive(pad) && padSourceUsesLua(pp.srcType, job.script.isNotEmpty()))
        {
            auto scripted = pp;
            if (job.mods != nullptr)
                scripted.tune += job.mods->offsetFor(kDestVoicePitch);
            studio->lua.process(pad, left.data(), right.data(), block, sr, velocity, (double) at / sr, scripted, at == 0, note);
        }
        hit.clear();
        chain->process(left.data(), right.data(), block, pp);
        follower.follow(shape, left.data(), right.data(), block, perBin);
    }
    studio->lua.setScript(pad, {}, false);

    auto& k = known[(size_t) pad];
    for (size_t i = 0; i < shape.size(); ++i)
        k.shape[i].store(shape[i].load(std::memory_order_relaxed), std::memory_order_relaxed);
    k.serial.fetch_add(1);
}

} // namespace f64
