#pragma once
#include "UICommon.h"
#include "../Engine/ValueText.h"
#include "../Modulation/ModMatrix.h"
#include "../Modulation/ModSources.h"

namespace f64 {

// The picture of a modulation source, on its tile and in its editor. It shows what the engine plays:
// the same curves, and a point that is where the source is now.
class SourceGraph
{
public:
    explicit SourceGraph(ModMatrix& m) : matrix(m) {}

    void setSlot(int s) { slot = s; state = matrix.sourceState(s); history.fill(0.f); shownNow = -9.f; shownAt = -9.f; }

    // Call it 30 times a second. True if the picture changed.
    bool tick()
    {
        const bool on = (bool) state.getProperty("enabled", false);
        const float now = matrix.sourceAverage(slot);
        float at = 0.f;
        if (auto* l = lfo()) at = l->shownPhase.load();
        if (auto* e = env()) at = e->shownPosition.load();
        if (auto* s = seq()) at = (float) s->shownStep.load();
        bool changed = std::abs(now - shownNow) > 0.002f || std::abs(at - shownAt) > 0.002f;
        if (hasHistory())
        {
            const bool wasFlat = flat;
            flat = ! on;
            if (on)
            {
                history[(size_t) next] = now;
                next = (next + 1) % (int) history.size();
            }
            changed = on || wasFlat != flat;
        }
        shownNow = now;
        shownAt = at;
        return changed;
    }

    void paint(juce::Graphics& g, juce::Rectangle<float> area, bool large) const
    {
        const auto colour = slotColour(slot);
        ui::drawWell(g, area);
        const auto r = area.reduced(3.f, large ? 6.f : 3.f);
        if (r.getWidth() < 12.f || r.getHeight() < 5.f)
            return;
        const float thick = large ? 2.f : 1.4f;
        const auto stroke = [&](const juce::Path& p, float base)
        {
            auto fill = p;
            fill.lineTo(p.getCurrentPosition().x, base);
            fill.lineTo(p.getBounds().getX(), base);
            fill.closeSubPath();
            g.setColour(colour.withAlpha(0.16f));
            g.fillPath(fill);
            g.setColour(colour);
            g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        const auto bead = [&](juce::Point<float> at)
        {
            const float size = large ? 7.f : 5.f;
            g.setColour(juce::Colours::white);
            g.fillEllipse(juce::Rectangle<float>(size, size).withCentre(at));
        };
        const bool on = (bool) state.getProperty("enabled", false);

        if (hasHistory())
        {
            // Steps drawn by chance: what came out in the last seconds
            const bool uni = (bool) state.getProperty("uni", false);
            const auto y = [&](float v) { return uni ? r.getBottom() - juce::jlimit(0.f, 1.f, v) * r.getHeight() : r.getCentreY() - juce::jlimit(-1.f, 1.f, v) * r.getHeight() * 0.5f; };
            g.setColour(ui::line());
            g.drawHorizontalLine((int) y(0.f), r.getX(), r.getRight());
            juce::Path p;
            const int n = (int) history.size();
            for (int i = 0; i < n; ++i)
            {
                static const float example[] = { 0.2f, -0.6f, 0.8f, -0.3f, 0.9f, -0.7f, 0.4f, -0.1f };
                const float v = on ? history[(size_t) ((next + i) % n)] : (uni ? 0.5f + 0.5f * example[i * 8 / n] : example[i * 8 / n]);
                const juce::Point<float> at { r.getX() + r.getWidth() * (float) i / (float) (n - 1), y(v) };
                if (i == 0) p.startNewSubPath(at); else p.lineTo(at);
            }
            g.setColour(colour.withAlpha(on ? 1.f : 0.45f));
            g.strokePath(p, juce::PathStrokeType(thick));
            if (on) bead(p.getCurrentPosition());
            return;
        }
        switch (slotClassOf(slot))
        {
            case SC_LFO:
            {
                const auto y = [&](float ph) { return lfoY(ph, r); };
                const float base = (bool) state.getProperty("uni", false) ? r.getBottom() : r.getCentreY();
                g.setColour(ui::line());
                g.drawHorizontalLine((int) base, r.getX(), r.getRight());
                juce::Path p;
                const int n = (int) r.getWidth();
                for (int i = 0; i <= n; ++i)
                {
                    const juce::Point<float> at { r.getX() + (float) i, y((float) i / (float) n) };
                    if (i == 0) p.startNewSubPath(at); else p.lineTo(at);
                }
                stroke(p, base);
                if (on) bead({ r.getX() + shownAt * r.getWidth(), y(shownAt) });
                break;
            }
            case SC_ENV:
            {
                const auto e = envelope(r, 0.f);
                juce::Path p;
                p.startNewSubPath(r.getX(), e.bottom);
                for (int i = 0; i <= 100; ++i)
                    p.lineTo(envelopeAt((float) i * 0.06f, e, r));
                stroke(p, e.bottom);
                if (on && shownAt >= 0.f) bead(envelopeAt(shownAt, e, r));
                break;
            }
            case SC_SEQ:
                if (auto* s = seq())
                {
                    const int n = clampRange(s->numSteps.load(), 1, 32);
                    const float w = r.getWidth() / (float) n;
                    for (int i = 0; i < n; ++i)
                    {
                        const bool now = on && (int) shownAt == i;
                        const float h = juce::jmax(1.f, s->steps[(size_t) i].load() * r.getHeight());
                        g.setColour(now ? juce::Colours::white : colour.withAlpha(0.7f));
                        g.fillRect(r.getX() + (float) i * w + 0.5f, r.getBottom() - h, juce::jmax(1.f, w - 1.f), h);
                    }
                }
                break;
            default:
            {
                const bool twoSided = slot == slotMidi(2); // pitch bend
                const float from = twoSided ? r.getCentreX() : r.getX();
                const float to = twoSided ? from + juce::jlimit(-1.f, 1.f, shownNow) * r.getWidth() * 0.5f : from + juce::jlimit(0.f, 1.f, shownNow) * r.getWidth();
                g.setColour(colour.withAlpha(0.45f));
                g.fillRect(juce::Rectangle<float>::leftTopRightBottom(juce::jmin(from, to), r.getY(), juce::jmax(from, to), r.getBottom()));
                g.setColour(juce::Colours::white);
                g.fillRect(juce::jlimit(r.getX(), r.getRight() - 2.f, to - 1.f), r.getY(), 2.f, r.getHeight());
            }
        }
    }

    // ---- Envelope, for drawing and dragging
    struct Envelope { float x[7]; float top, bottom, sustain, fullTime; };
    static constexpr float kWidth[] = { 0.14f, 0.2f, 0.14f, 0.2f, 0.1f, 0.2f }; // delay, attack, hold, decay, sustain, release
    static constexpr const char* kKeys[] = { "dly", "atk", "hold", "dec", "sus", "rel" };

    float get(const char* key) const { return (float) (double) state.getProperty(key, 0.0); }

    // fullTime 0: chosen so that the envelope fills the picture
    Envelope envelope(juce::Rectangle<float> r, float fullTime) const
    {
        if (fullTime <= 0.f)
        {
            float sum = 0.f;
            for (int i = 0; i < 6; ++i)
                if (i != 4) sum += kWidth[i] * std::cbrt(juce::jmax(0.f, get(kKeys[i])));
            fullTime = juce::jmax(0.005f, std::pow(sum / 0.87f, 3.f));
        }
        Envelope e;
        e.fullTime = fullTime;
        e.top = r.getY();
        e.bottom = r.getBottom();
        e.sustain = juce::jmap(juce::jlimit(0.f, 1.f, get("sus")), e.bottom, e.top);
        e.x[0] = r.getX();
        for (int i = 0; i < 6; ++i)
            e.x[i + 1] = e.x[i] + (i == 4 ? kWidth[i] : kWidth[i] * std::cbrt(juce::jmax(0.f, get(kKeys[i])) / fullTime)) * r.getWidth();
        return e;
    }

    // stage 0..6: the whole part is the stage, the rest how far in it
    juce::Point<float> envelopeAt(float stage, const Envelope& e, juce::Rectangle<float> r) const
    {
        const int s = juce::jlimit(0, 5, (int) stage);
        const float in = juce::jlimit(0.f, 1.f, stage - (float) s);
        const float c = juce::jlimit(-1.f, 1.f, get("curve"));
        const float up = std::exp(c * 2.f), down = std::exp(-c * 2.f);
        float level = 0.f;
        const float sus = juce::jlimit(0.f, 1.f, get("sus"));
        switch (s)
        {
            case 1: level = std::pow(in, up); break;
            case 2: level = 1.f; break;
            case 3: level = sus + (1.f - sus) * std::pow(1.f - in, down); break;
            case 4: level = sus; break;
            case 5: level = sus * std::pow(1.f - in, down); break;
            default: break;
        }
        return { juce::jmin(r.getRight(), e.x[s] + in * (e.x[s + 1] - e.x[s])), juce::jmap(level, e.bottom, e.top) };
    }

    ModMatrix& matrix;
    int slot = 0;
    juce::ValueTree state;

private:
    LFOSource* lfo() const { return dynamic_cast<LFOSource*>(matrix.sourceAt(slot)); }
    EnvSource* env() const { return dynamic_cast<EnvSource*>(matrix.sourceAt(slot)); }
    SeqSource* seq() const { return dynamic_cast<SeqSource*>(matrix.sourceAt(slot)); }
    bool hasHistory() const
    {
        const int c = slotClassOf(slot);
        return c == SC_RND || (c == SC_LFO && (int) state.getProperty("shape", 0) >= 4);
    }

    // The same shapes as LFOSource::render
    float lfoY(float phase, juce::Rectangle<float> r) const
    {
        float ph = phase + get("phase");
        ph -= std::floor(ph);
        float v = 0.f;
        switch ((int) state.getProperty("shape", 0))
        {
            case 0:  v = std::sin(ph * juce::MathConstants<float>::twoPi); break;
            case 1:  v = ph < 0.5f ? 4.f * ph - 1.f : 3.f - 4.f * ph; break;
            case 2:  v = 2.f * ph - 1.f; break;
            default: v = ph < 0.5f ? 1.f : -1.f; break;
        }
        return r.getCentreY() - v * r.getHeight() * 0.5f;
    }

    std::array<float, 90> history {};
    int next = 0;
    bool flat = true;
    float shownNow = -9.f, shownAt = -9.f;
};

// The large picture in the editor: the curve is moved with the mouse
class SourceGraphView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    std::function<double(const juce::String&)> getValue;
    std::function<void(const juce::String&, double)> setValue;
    std::function<juce::String(const juce::String&)> describe; // "Attack 12.0 ms"

    SourceGraphView(ModMatrix& m, int slot) : graph(m)
    {
        graph.setSlot(slot);
        const int c = slotClassOf(slot);
        if (c == SC_LFO)
            setTooltip("Drag sideways for the phase, up or down for the rate. Double-click: phase back to 0.");
        else if (c == SC_ENV)
            setTooltip("Drag the points for the times and the sustain level, and the slopes up or down for their curve.");
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        graph.paint(g, area, true);
        if (slotClassOf(graph.slot) == SC_ENV)
        {
            const auto e = graph.envelope(inner(), fullTime);
            for (int h = 0; h < kHandles; ++h)
                if (h != Curve)
                    ui::drawHandle(g, handle(h, e), h == active, slotColour(graph.slot));
        }
        if (active >= 0 && describe)
        {
            g.setColour(ui::txt());
            g.setFont(uiFont(11.f));
            juce::StringArray lines;
            for (const auto& key : keysOf(active)) lines.add(describe(key));
            g.drawText(lines.joinIntoString("   "), area.reduced(7.f, 4.f), juce::Justification::topRight);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int h = handleAt(e.position);
        setMouseCursor(h < 0 ? juce::MouseCursor::NormalCursor : h == Decay || h == Shape ? juce::MouseCursor::UpDownLeftRightResizeCursor
                       : h == Curve ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        active = handleAt(e.position);
        if (active < 0) return;
        fullTime = graph.envelope(inner(), 0.f).fullTime;
        last = e.position;
        for (const auto& key : keysOf(active)) start.set(key, getValue(key));
        moved = {};
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (active < 0) return;
        moved += (e.position - last) * (e.mods.isShiftDown() ? 0.2f : 1.f);
        last = e.position;
        const auto r = inner();
        if (active == Shape)
        {
            if (keysOf(active).contains("phase"))
            {
                const double p = (double) start["phase"] - moved.x / r.getWidth();
                setValue("phase", p - std::floor(p));
            }
            const auto rate = keysOf(active)[0];
            if (rate == "div") setValue("div", juce::roundToInt((double) start["div"] - moved.y / 12.0));
            else               setValue("rate", (double) start["rate"] * std::pow(2.0, -moved.y / 30.0));
        }
        else if (active == Curve)
            setValue("curve", (double) start["curve"] + (curveOfAttack ? 1.0 : -1.0) * moved.y / 60.0);
        else
        {
            const int stage = active == Delay ? 0 : active == Attack ? 1 : active == Hold ? 2 : active == Decay ? 3 : 5;
            const juce::String key = SourceGraph::kKeys[stage];
            const double full = SourceGraph::kWidth[stage] * r.getWidth();
            const double was = std::cbrt((double) start[key.toRawUTF8()] / fullTime) * full;
            const double part = juce::jmax(0.0, was + moved.x) / full;
            setValue(key, part * part * part * fullTime);
            if (active == Decay) setValue("sus", (double) start["sus"] - moved.y / r.getHeight());
        }
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override { active = -1; fullTime = 0.f; repaint(); }
    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        if (slotClassOf(graph.slot) == SC_LFO) setValue("phase", 0.0);
    }

private:
    enum { Delay, Attack, Hold, Decay, Release, Curve, kHandles, Shape };

    juce::Rectangle<float> inner() const { return getLocalBounds().toFloat().reduced(3.f, 6.f); }

    juce::StringArray keysOf(int h) const
    {
        switch (h)
        {
            case Delay:   return { "dly" };
            case Attack:  return { "atk" };
            case Hold:    return { "hold" };
            case Decay:   return { "dec", "sus" };
            case Release: return { "rel" };
            case Curve:   return { "curve" };
            default: break;
        }
        juce::StringArray keys { (bool) graph.state.getProperty("sync", false) ? "div" : "rate" };
        if ((int) graph.state.getProperty("shape", 0) < 4) keys.add("phase");
        return keys;
    }

    static juce::Point<float> handle(int h, const SourceGraph::Envelope& e)
    {
        switch (h)
        {
            case Delay:  return { e.x[1], e.bottom };
            case Attack: return { e.x[2], e.top };
            case Hold:   return { juce::jmax(e.x[3], e.x[2] + 9.f), e.top }; // beside the attack's when there is no hold
            case Decay:  return { e.x[4], e.sustain };
            default:     return { e.x[6], e.bottom };
        }
    }

    int handleAt(juce::Point<float> p)
    {
        const int c = slotClassOf(graph.slot);
        if (c == SC_LFO) return Shape;
        if (c != SC_ENV) return -1;
        const auto e = graph.envelope(inner(), fullTime);
        int best = -1;
        float nearest = 13.f;
        for (int h = 0; h < Curve; ++h)
            if (const float d = handle(h, e).getDistanceFrom(p); d < nearest) { nearest = d; best = h; }
        if (best >= 0) return best;
        curveOfAttack = p.x < e.x[2];
        const bool onSlope = (p.x > e.x[1] && p.x < e.x[2]) || (p.x > e.x[3] && p.x < e.x[4]) || (p.x > e.x[5] && p.x < e.x[6]);
        return onSlope ? Curve : -1;
    }

    void timerCallback() override { if (graph.tick()) repaint(); }

    SourceGraph graph;
    int active = -1;
    float fullTime = 0.f;
    bool curveOfAttack = false;
    juce::Point<float> last, moved;
    juce::NamedValueSet start;
};

} // namespace f64
