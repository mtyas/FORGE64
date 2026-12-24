#include "EQGraphView.h"
#include "UICommon.h"
#include "../Engine/PadDefs.h"
#include <cmath>

namespace f64 {

EQGraphView::EQGraphView(juce::AudioProcessorValueTreeState& apvts, int padIndex)
    : vts(apvts), pad(padIndex)
{
    setTooltip("Drag a point: sideways for its frequency, up and down for its gain. Double-click a point to set it to 0 dB.");
    updateFromParams();
    startTimerHz(30);
}

void EQGraphView::timerCallback()
{
    auto getP = [&](const char* base, float def) -> float
    {
        if (readEffectiveValue) return readEffectiveValue(base, def);
        if (auto* p = vts.getRawParameterValue(padParamId(pad, base)))
            return p->load();
        return def;
    };

    const float curLf = getP("eqlf", 200.f);
    const float curLg = getP("eqlg", 0.f);
    const float curMf = getP("eqmf", 1000.f);
    const float curMg = getP("eqmg", 0.f);
    const float curHf = getP("eqhf", 8000.f);
    const float curHg = getP("eqhg", 0.f);

    if (curLf != lf || curLg != lg || curMf != mf || curMg != mg || curHf != hf || curHg != hg)
    {
        lf = curLf; lg = curLg;
        mf = curMf; mg = curMg;
        hf = curHf; hg = curHg;
        repaint();
    }
}

void EQGraphView::updateFromParams()
{
    auto getP = [&](const char* base, float def) -> float
    {
        if (readEffectiveValue) return readEffectiveValue(base, def);
        if (auto* p = vts.getRawParameterValue(padParamId(pad, base)))
            return p->load();
        return def;
    };

    lf = getP("eqlf", 200.f);
    lg = getP("eqlg", 0.f);
    mf = getP("eqmf", 1000.f);
    mg = getP("eqmg", 0.f);
    hf = getP("eqhf", 8000.f);
    hg = getP("eqhg", 0.f);

    repaint();
}

float EQGraphView::freqToX(float f) const
{
    const float w = (float) getWidth() - 8.f;
    const float minLog = std::log10(20.f);
    const float maxLog = std::log10(20000.f);
    const float curLog = std::log10(juce::jlimit(20.f, 20000.f, f));
    return 4.f + ((curLog - minLog) / (maxLog - minLog)) * w;
}

float EQGraphView::xToFreq(float x) const
{
    const float w = (float) getWidth() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, (x - 4.f) / w);
    const float minLog = std::log10(20.f);
    const float maxLog = std::log10(20000.f);
    return std::pow(10.f, minLog + norm * (maxLog - minLog));
}

float EQGraphView::gainToY(float gDb) const
{
    const float h = (float) getHeight() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, (gDb - (-18.f)) / 36.f);
    return 4.f + (1.f - norm) * h;
}

float EQGraphView::yToGain(float y) const
{
    const float h = (float) getHeight() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, 1.f - (y - 4.f) / h);
    return -18.f + norm * 36.f;
}

int EQGraphView::getNodeAt(float x, float y) const
{
    const float r = 12.f;
    auto dist = [&](float nx, float ny) { return std::hypot(x - nx, y - ny); };

    if (dist(freqToX(lf), gainToY(lg)) < r) return 0;
    if (dist(freqToX(mf), gainToY(mg)) < r) return 1;
    if (dist(freqToX(hf), gainToY(hg)) < r) return 2;
    return -1;
}

void EQGraphView::resized()
{
    repaint();
}

void EQGraphView::paint(juce::Graphics& g)
{
    ui::drawWell(g, getLocalBounds().toFloat());
    if (getWidth() < 16)
        return;
    const float bottom = (float) getHeight() - 4.f, right = (float) getWidth() - 4.f, zeroY = gainToY(0.f);
    g.setColour(ui::line().withAlpha(0.7f));
    for (float f : { 100.f, 1000.f, 10000.f })
        g.drawVerticalLine((int) freqToX(f), 4.f, bottom);
    g.drawHorizontalLine((int) zeroY, 4.f, right);

    // The same filters as in the pad's sound (PadChain)
    using C = juce::dsp::IIR::Coefficients<float>;
    constexpr double rate = 48000.0;
    const auto low = C::makeLowShelf(rate, lf, 0.707f, juce::Decibels::decibelsToGain(lg));
    const auto mid = C::makePeakFilter(rate, mf, 1.f, juce::Decibels::decibelsToGain(mg));
    const auto high = C::makeHighShelf(rate, hf, 0.707f, juce::Decibels::decibelsToGain(hg));
    juce::Path curve;
    for (float x = 4.f; x <= right; x += 2.f)
    {
        const double f = xToFreq(x);
        const double gain = low->getMagnitudeForFrequency(f, rate) * mid->getMagnitudeForFrequency(f, rate) * high->getMagnitudeForFrequency(f, rate);
        const float y = gainToY((float) juce::Decibels::gainToDecibels(gain));
        x <= 4.f ? curve.startNewSubPath(x, y) : curve.lineTo(x, y);
    }
    auto fill = curve;
    fill.lineTo(right, zeroY);
    fill.lineTo(4.f, zeroY);
    fill.closeSubPath();
    g.setColour(ui::accent().withAlpha(0.16f));
    g.fillPath(fill);
    g.setColour(ui::accent());
    g.strokePath(curve, juce::PathStrokeType(1.8f));

    const float freqs[] = { lf, mf, hf }, gains[] = { lg, mg, hg };
    const int shown = activeNode >= 0 ? activeNode : hoverNode;
    for (int i = 0; i < 3; ++i)
        ui::drawHandle(g, { freqToX(freqs[i]), gainToY(gains[i]) }, i == shown,
                       i == shown || std::abs(gains[i]) >= 0.05f ? ui::accentHot() : ui::dim(), juce::String(i + 1));
    if (shown >= 0)
    {
        g.setFont(uiFont(10.5f));
        g.setColour(ui::txt());
        g.drawText(ui::hertzText(freqs[shown]) + "   " + (gains[shown] >= 0.05f ? "+" : "") + juce::String(std::abs(gains[shown]) < 0.05f ? 0.f : gains[shown], 1) + " dB",
                   getLocalBounds().reduced(7, 4), juce::Justification::topRight);
    }
}

void EQGraphView::mouseMove(const juce::MouseEvent& e)
{
    const int n = getNodeAt(e.position.x, e.position.y);
    setMouseCursor(n >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (n != hoverNode) { hoverNode = n; repaint(); }
}

void EQGraphView::mouseExit(const juce::MouseEvent&) { hoverNode = -1; repaint(); }

void EQGraphView::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    activeNode = getNodeAt(e.position.x, e.position.y);
    if (activeNode >= 0)
    {
        static const char* f[] = { "eqlf", "eqmf", "eqhf" };
        static const char* g[] = { "eqlg", "eqmg", "eqhg" };
        move = std::make_unique<ui::GraphMove>(std::initializer_list<juce::AudioProcessorParameter*> {
            vts.getParameter(padParamId(pad, f[activeNode])), vts.getParameter(padParamId(pad, g[activeNode])) });
    }
    repaint();
}

void EQGraphView::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int n = getNodeAt(e.position.x, e.position.y);
    if (n < 0)
        return;
    move.reset();
    activeNode = -1;
    auto* p = vts.getParameter(padParamId(pad, n == 0 ? "eqlg" : n == 1 ? "eqmg" : "eqhg"));
    {
        const ui::GraphMove one { p };
        p->setValueNotifyingHost(p->convertTo0to1(0.f));
    }
    updateFromParams();
    if (onParamsChanged)
        onParamsChanged();
}

void EQGraphView::mouseDrag(const juce::MouseEvent& e)
{
    if (activeNode < 0)
        return;

    const float freq = xToFreq((float) e.x);
    const float gain = juce::jlimit(-18.f, 18.f, yToGain((float) e.y));

    auto setParam = [&](const char* base, float val)
    {
        if (auto* p = vts.getParameter(padParamId(pad, base)))
            p->setValueNotifyingHost(p->convertTo0to1(val));
    };

    if (activeNode == 0)
    {
        lf = juce::jlimit(20.f, 2000.f, freq);
        lg = gain;
        setParam("eqlf", lf);
        setParam("eqlg", lg);
    }
    else if (activeNode == 1)
    {
        mf = juce::jlimit(100.f, 8000.f, freq);
        mg = gain;
        setParam("eqmf", mf);
        setParam("eqmg", mg);
    }
    else if (activeNode == 2)
    {
        hf = juce::jlimit(2000.f, 16000.f, freq);
        hg = gain;
        setParam("eqhf", hf);
        setParam("eqhg", hg);
    }

    if (onParamsChanged)
        onParamsChanged();

    repaint();
}

void EQGraphView::mouseUp(const juce::MouseEvent&)
{
    activeNode = -1;
    move.reset();
    repaint();
}

} // namespace f64
