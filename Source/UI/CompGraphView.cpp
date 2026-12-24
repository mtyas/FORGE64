#include "CompGraphView.h"
#include "UICommon.h"
#include "../Engine/PadDefs.h"
#include <cmath>

namespace f64 {

CompGraphView::CompGraphView(juce::AudioProcessorValueTreeState& apvts, int padIndex)
    : vts(apvts), pad(padIndex)
{
    setTooltip("Drag the knee sideways for the threshold, and the right end of the line down for a higher ratio.");
    updateFromParams();
    startTimerHz(30);
}

void CompGraphView::timerCallback()
{
    const float curThr = readEffectiveValue ? readEffectiveValue("cthr", 0.f) : vts.getRawParameterValue(padParamId(pad, "cthr"))->load();
    const float curRat = readEffectiveValue ? readEffectiveValue("crat", 1.f) : vts.getRawParameterValue(padParamId(pad, "crat"))->load();

    if (curThr != thresh || curRat != ratio)
    {
        thresh = curThr;
        ratio = curRat;
        repaint();
    }
}

void CompGraphView::updateFromParams()
{
    if (auto* p = vts.getRawParameterValue(padParamId(pad, "cthr")))
        thresh = p->load();
    if (auto* p = vts.getRawParameterValue(padParamId(pad, "crat")))
        ratio = p->load();
    repaint();
}

float CompGraphView::dbToX(float db) const
{
    const float w = (float) getWidth() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, (db - (-60.f)) / 60.f);
    return 4.f + norm * w;
}

float CompGraphView::xToDb(float x) const
{
    const float w = (float) getWidth() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, (x - 4.f) / w);
    return -60.f + norm * 60.f;
}

float CompGraphView::dbToY(float db) const
{
    const float h = (float) getHeight() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, (db - (-60.f)) / 60.f);
    return 4.f + (1.f - norm) * h;
}

float CompGraphView::yToDb(float y) const
{
    const float h = (float) getHeight() - 8.f;
    const float norm = juce::jlimit(0.f, 1.f, 1.f - (y - 4.f) / h);
    return -60.f + norm * 60.f;
}

void CompGraphView::resized()
{
    repaint();
}

void CompGraphView::paint(juce::Graphics& g)
{
    ui::drawWell(g, getLocalBounds().toFloat());
    g.setColour(ui::line().withAlpha(0.7f));
    for (float db : { -40.f, -20.f })
    {
        g.drawVerticalLine((int) dbToX(db), 4.f, (float) getHeight() - 4.f);
        g.drawHorizontalLine((int) dbToY(db), 4.f, (float) getWidth() - 4.f);
    }
    const juce::Point<float> start { dbToX(-60.f), dbToY(-60.f) }, unity { dbToX(0.f), dbToY(0.f) };
    const juce::Point<float> knee { dbToX(thresh), dbToY(thresh) }, end { dbToX(0.f), dbToY(outputAtTop()) };
    g.setColour(ui::steel());
    const float dashes[2] = { 4.f, 4.f };
    g.drawDashedLine({ start, unity }, dashes, 2, 1.f);

    juce::Path wedge;
    wedge.addTriangle(knee, unity, end);
    g.setColour(ui::accent().withAlpha(0.16f));
    g.fillPath(wedge);
    juce::Path curve;
    curve.startNewSubPath(start);
    curve.lineTo(knee);
    curve.lineTo(end);
    g.setColour(ui::accent());
    g.strokePath(curve, juce::PathStrokeType(1.8f));
    ui::drawHandle(g, knee.translated(thresh > -1.f ? -6.f : 0.f, thresh > -1.f ? 6.f * (float) getHeight() / (float) getWidth() : 0.f), draggingThresh, ui::accentHot());
    ui::drawHandle(g, end.translated(-3.f, 0.f), draggingRatio, ui::accentHot());

    g.setFont(uiFont(10.5f));
    g.setColour(ui::dim());
    g.drawText(ratio < 1.02f ? juce::String("No compression") : juce::String(ratio, 1) + ":1 above " + juce::String(thresh > -0.05f ? 0.f : thresh, 1) + " dB",
               getLocalBounds().reduced(7, 4), juce::Justification::topLeft);
}

float CompGraphView::outputAtTop() const { return thresh - thresh / juce::jmax(1.f, ratio); }

void CompGraphView::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    const float toEnd = juce::Point<float>(dbToX(0.f), dbToY(outputAtTop())).getDistanceFrom(e.position);
    const float toKnee = std::abs(e.position.x - dbToX(thresh));
    draggingRatio = toEnd < 14.f && thresh < -1.f;
    draggingThresh = ! draggingRatio && toKnee < 16.f;
    if (draggingRatio || draggingThresh)
        move = std::make_unique<ui::GraphMove>(std::initializer_list<juce::AudioProcessorParameter*> {
            vts.getParameter(padParamId(pad, draggingRatio ? "crat" : "cthr")) });
    repaint();
}

void CompGraphView::mouseDrag(const juce::MouseEvent& e)
{
    const auto set = [this](const char* id, float value)
    {
        if (auto* p = vts.getParameter(padParamId(pad, id)))
            p->setValueNotifyingHost(p->convertTo0to1(value));
        if (onParamsChanged)
            onParamsChanged();
        repaint();
    };
    if (draggingThresh)
        set("cthr", thresh = juce::jlimit(-60.f, 0.f, xToDb(e.position.x)));
    else if (draggingRatio)
        set("crat", ratio = juce::jlimit(1.f, 20.f, -thresh / juce::jmax(0.01f, yToDb(e.position.y) - thresh)));
}

void CompGraphView::mouseUp(const juce::MouseEvent&)
{
    draggingThresh = draggingRatio = false;
    move.reset();
    repaint();
}

} // namespace f64
