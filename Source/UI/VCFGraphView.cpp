#include "VCFGraphView.h"
#include "UICommon.h"
#include <cmath>

namespace f64 {

VCFGraphView::VCFGraphView(juce::AudioProcessorValueTreeState& apvts, int padIndex)
    : state(apvts), pad(padIndex)
{
    setTooltip("Drag the point: sideways for the cutoff, up for more resonance. Double-click opens the filter again.");
    startTimerHz(30);
}

VCFGraphView::~VCFGraphView()
{
    stopTimer();
}

void VCFGraphView::resized()
{
    plotArea = getLocalBounds().reduced(4).toFloat();
}

float VCFGraphView::freqToX(float freq) const
{
    const float minF = 20.f;
    const float maxF = 20000.f;
    const float norm = (std::log10(juce::jlimit(minF, maxF, freq)) - std::log10(minF))
                     / (std::log10(maxF) - std::log10(minF));
    return plotArea.getX() + norm * plotArea.getWidth();
}

float VCFGraphView::xToFreq(float x) const
{
    if (plotArea.getWidth() <= 0.f) return 1000.f;
    const float minF = 20.f;
    const float maxF = 20000.f;
    const float norm = juce::jlimit(0.f, 1.f, (x - plotArea.getX()) / plotArea.getWidth());
    return std::pow(10.f, std::log10(minF) + norm * (std::log10(maxF) - std::log10(minF)));
}

float VCFGraphView::dbToY(float db) const
{
    const float minDb = -30.f;
    const float maxDb = 18.f;
    const float norm = (juce::jlimit(minDb, maxDb, db) - minDb) / (maxDb - minDb);
    return plotArea.getBottom() - norm * plotArea.getHeight();
}

float VCFGraphView::yToDb(float y) const
{
    if (plotArea.getHeight() <= 0.f) return 0.f;
    const float minDb = -30.f;
    const float maxDb = 18.f;
    const float norm = juce::jlimit(0.f, 1.f, (plotArea.getBottom() - y) / plotArea.getHeight());
    return minDb + norm * (maxDb - minDb);
}

void VCFGraphView::timerCallback()
{
    auto getP = [&](const char* base, float def) -> float
    {
        if (readEffectiveValue) return readEffectiveValue(base, def);
        if (auto* p = state.getRawParameterValue(padParamId(pad, base)))
            return p->load();
        return def;
    };

    const int curType = (int) getP("vcft", 0.f);
    const float curCut = getP("vcfc", 20000.f);
    const float curRes = getP("vcfr", 0.707f);
    const float curDrive = getP("vcfd", 0.f);

    if (curType != filterType || std::abs(curCut - cutoff) > 0.5f ||
        std::abs(curRes - resonance) > 0.01f || std::abs(curDrive - drive) > 0.01f)
    {
        filterType = curType;
        cutoff = curCut;
        resonance = curRes;
        drive = curDrive;
        repaint();
    }
}

void VCFGraphView::paint(juce::Graphics& g)
{
    ui::drawWell(g, getLocalBounds().toFloat());
    if (plotArea.isEmpty()) return;

    g.setColour(ui::line().withAlpha(0.7f));
    for (float f : { 100.f, 1000.f, 10000.f })
        g.drawVerticalLine((int) freqToX(f), plotArea.getY(), plotArea.getBottom());
    g.drawHorizontalLine((int) dbToY(0.f), plotArea.getX(), plotArea.getRight());

    // Compute curve path
    juce::Path curve;
    const int numPoints = (int) plotArea.getWidth();
    if (numPoints <= 0) return;

    const float Q = juce::jmax(0.1f, resonance);
    const float invQ = 1.0f / Q;

    for (int i = 0; i < numPoints; ++i)
    {
        float x = plotArea.getX() + (float) i;
        float f = xToFreq(x);
        float r = f / juce::jmax(10.f, cutoff);
        float r2 = r * r;

        // 2nd-order state-variable filter magnitude
        float denom = std::sqrt((1.f - r2) * (1.f - r2) + r2 * (invQ * invQ)) + 1e-6f;
        float mag = 1.0f;

        switch (filterType)
        {
            case 1: // Lowpass
                mag = 1.0f / denom;
                break;
            case 2: // Highpass
                mag = r2 / denom;
                break;
            case 3: // Bandpass
                mag = (r * invQ) / denom;
                break;
            case 4: // Notch
                mag = std::abs(1.f - r2) / denom;
                break;
            default: // Bypass (0)
                mag = 1.0f;
                break;
        }

        float db = 20.f * std::log10(juce::jmax(0.001f, mag));
        float y = dbToY(db);

        if (i == 0) curve.startNewSubPath(x, y);
        else        curve.lineTo(x, y);
    }

    // Fill under curve
    if (filterType != 0)
    {
        juce::Path fillPath = curve;
        fillPath.lineTo(plotArea.getRight(), plotArea.getBottom());
        fillPath.lineTo(plotArea.getX(), plotArea.getBottom());
        fillPath.closeSubPath();

        g.setColour(ui::accent().withAlpha(0.16f));
        g.fillPath(fillPath);
    }
    g.setColour(filterType == 0 ? ui::dim().withAlpha(0.6f) : ui::accent());
    g.strokePath(curve, juce::PathStrokeType(filterType == 0 ? 1.f : 1.8f));
    if (filterType != 0)
        ui::drawHandle(g, handle(), isDragging, ui::accentHot());

    g.setFont(uiFont(10.5f));
    g.setColour(ui::dim());
    g.drawText(filterType == 0 ? juce::String("Filter off") : ui::hertzText(cutoff) + "   Q " + juce::String(resonance, 2),
               plotArea.reduced(5, 2), filterType == 4 ? juce::Justification::bottomRight : juce::Justification::topRight, false);
}

juce::Point<float> VCFGraphView::handle() const
{
    return { freqToX(cutoff), dbToY(filterType == 3 ? 0.f : (filterType == 4 ? -24.f : 20.f * std::log10(juce::jmax(0.01f, resonance)))) };
}

void VCFGraphView::mouseDown(const juce::MouseEvent& e)
{
    if (filterType == 0 || e.mods.isPopupMenu()) return;
    isDragging = true;
    move = std::make_unique<ui::GraphMove>(std::initializer_list<juce::AudioProcessorParameter*> {
        state.getParameter(padParamId(pad, "vcfc")), state.getParameter(padParamId(pad, "vcfr")) });
    if (handle().getDistanceFrom(e.position) > 12.f) // on the point itself, it only moves with the drag
        updateFromMouse(e);
    repaint();
}

void VCFGraphView::mouseDrag(const juce::MouseEvent& e)
{
    if (isDragging && filterType != 0)
        updateFromMouse(e);
}

void VCFGraphView::mouseUp(const juce::MouseEvent& /*e*/)
{
    isDragging = false;
    move.reset();
    repaint();
}

void VCFGraphView::mouseDoubleClick(const juce::MouseEvent& /*e*/)
{
    const ui::GraphMove both { state.getParameter(padParamId(pad, "vcfc")), state.getParameter(padParamId(pad, "vcfr")) };
    if (auto* cp = dynamic_cast<juce::RangedAudioParameter*>(state.getParameter(padParamId(pad, "vcfc"))))
        cp->setValueNotifyingHost(cp->convertTo0to1(20000.f));
    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(state.getParameter(padParamId(pad, "vcfr"))))
        rp->setValueNotifyingHost(rp->convertTo0to1(0.707f));
    if (onParamsChanged) onParamsChanged();
    repaint();
}

void VCFGraphView::updateFromMouse(const juce::MouseEvent& e)
{
    float newF = xToFreq((float) e.x);
    // The point follows the mouse: its height is the filter's peak, which is 20 log Q
    float newQ = resonance;
    if (filterType == 1 || filterType == 2)
        newQ = juce::jlimit(0.1f, 10.f, std::pow(10.f, yToDb((float) e.y) / 20.f));
    else // a band or a notch has no peak to grab: up is narrower
        newQ = juce::jlimit(0.1f, 10.f, 0.1f * std::pow(100.f, juce::jlimit(0.f, 1.f, (plotArea.getBottom() - (float) e.y) / plotArea.getHeight())));

    if (auto* cp = dynamic_cast<juce::RangedAudioParameter*>(state.getParameter(padParamId(pad, "vcfc"))))
        cp->setValueNotifyingHost(cp->convertTo0to1(newF));
    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(state.getParameter(padParamId(pad, "vcfr"))))
        rp->setValueNotifyingHost(rp->convertTo0to1(newQ));

    cutoff = newF;
    resonance = newQ;

    if (onParamsChanged)
        onParamsChanged();

    repaint();
}

} // namespace f64
