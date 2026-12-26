#pragma once
#include <JuceHeader.h>
#include "../Engine/PadPreview.h"
#include "UICommon.h"

namespace f64 {

// What a hit on this pad looks like as it leaves the pad's effects: the last one or, if the sound has changed since, the next. Click to hear it.
class PadShapeView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    PadShapeView(PadPreview& s, int p, std::function<juce::Colour()> c) : source(s), pad(p), colour(std::move(c))
    {
        setTooltip("The loudness of this pad over its first 640 ms, after its filter, EQ, compressor and insert effect. It follows the knobs. Click to play it, higher up for louder.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        known = source.get(pad, shape);
        startTimerHz(30);
    }

    std::function<void(float velocity)> onPlay;

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (onPlay) onPlay(juce::jlimit(0.35f, 1.f, 1.f - 0.65f * e.position.y / (float) juce::jmax(1, getHeight())));
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(ui::well());
        g.fillRoundedRectangle(r, 4.f);
        g.setColour(ui::line());
        g.drawRoundedRectangle(r, 4.f, 1.f);
        r.reduce(8.f, 5.f);

        auto scale = r.removeFromBottom(12.f);
        g.setFont(uiFont(9.5f));
        constexpr int bins = PadRuntime::kShapeBins;
        const float step = r.getWidth() / (float) bins;
        for (int ms = 0; ms <= 600; ms += 100)
        {
            const float x = r.getX() + (float) ms * 0.1f * step;
            g.setColour(ui::line().withAlpha(0.6f));
            g.drawVerticalLine((int) x, r.getY(), r.getBottom());
            g.setColour(ui::dim());
            g.drawText(juce::String(ms) + (ms == 0 ? " ms" : ""), juce::Rectangle<float>(x + 3.f, scale.getY(), 40.f, 12.f), juce::Justification::centredLeft);
        }
        if (! known)
            return;
        const auto heights = PadPreview::heights(shape);
        juce::Path top, bottom;
        for (int i = 0; i < bins; ++i)
        {
            const float v = heights[(size_t) i];
            const float x = r.getX() + ((float) i + 0.5f) * step, h = juce::jmax(0.5f, v * r.getHeight() * 0.5f);
            i == 0 ? top.startNewSubPath(r.getX(), r.getCentreY() - h) : top.lineTo(x, r.getCentreY() - h);
            i == 0 ? bottom.startNewSubPath(r.getX(), r.getCentreY() + h) : bottom.lineTo(x, r.getCentreY() + h);
        }
        juce::Path whole = top;
        for (int i = bins - 1; i >= 0; --i)
        {
            const float v = heights[(size_t) i];
            whole.lineTo(r.getX() + ((float) i + 0.5f) * step, r.getCentreY() + juce::jmax(0.5f, v * r.getHeight() * 0.5f));
        }
        whole.closeSubPath();
        const auto c = colour();
        g.setColour(c.withAlpha(0.35f));
        g.fillPath(whole);
        g.setColour(c);
        g.strokePath(top, juce::PathStrokeType(1.3f));
        g.strokePath(bottom, juce::PathStrokeType(1.3f));
    }

private:
    void timerCallback() override
    {
        if (! isShowing())
            return;
        PadPreview::Shape now {};
        const bool any = source.get(pad, now);
        if (any != known || now != shape) { known = any; shape = now; repaint(); }
    }

    PadPreview& source;
    int pad;
    std::function<juce::Colour()> colour;
    PadPreview::Shape shape {};
    bool known = false;
};

} // namespace f64
