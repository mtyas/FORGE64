#pragma once
#include <JuceHeader.h>
#include "../Engine/PadGrid.h"
#include "UICommon.h"

namespace f64 {

// The outline of a pad's last hit, as it leaves the pad's effects. Click to hear the pad.
class PadShapeView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    PadShapeView(PadGrid& g, int p, std::function<juce::Colour()> c) : grid(g), pad(p), colour(std::move(c))
    {
        setTooltip("The loudness of this pad's last hit over 640 ms, after its filter, EQ, compressor and insert effect. Click to play it.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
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

        const auto& rt = grid.runtime(pad);
        if (! rt.shapeKnown.load())
        {
            g.setColour(ui::dim());
            g.setFont(uiFont(12.f));
            g.drawText("Click here or press PLAY to hear and see this pad", r, juce::Justification::centred);
            return;
        }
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
        juce::Path top, bottom;
        for (int i = 0; i < bins; ++i)
        {
            const float v = std::sqrt(juce::jlimit(0.f, 1.f, rt.shape[(size_t) i].load(std::memory_order_relaxed)));
            const float x = r.getX() + ((float) i + 0.5f) * step, h = juce::jmax(0.5f, v * r.getHeight() * 0.5f);
            i == 0 ? top.startNewSubPath(r.getX(), r.getCentreY() - h) : top.lineTo(x, r.getCentreY() - h);
            i == 0 ? bottom.startNewSubPath(r.getX(), r.getCentreY() + h) : bottom.lineTo(x, r.getCentreY() + h);
        }
        juce::Path whole = top;
        for (int i = bins - 1; i >= 0; --i)
        {
            const float v = std::sqrt(juce::jlimit(0.f, 1.f, rt.shape[(size_t) i].load(std::memory_order_relaxed)));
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
        float sum = 0.f;
        for (auto& s : grid.runtime(pad).shape) sum = sum * 1.01f + s.load(std::memory_order_relaxed);
        if (! juce::approximatelyEqual(sum, shown)) { shown = sum; repaint(); }
    }

    PadGrid& grid;
    int pad;
    std::function<juce::Colour()> colour;
    float shown = -1.f;
};

} // namespace f64
