#include "MixerFXPage.h"
#include "../PluginProcessor.h"
#include "../Engine/ValueText.h"

namespace f64 {

static juce::Colour auxColour(int idx)
{
    static const juce::Colour colours[] = { juce::Colour(0xFF74A3AB), juce::Colour(0xFF7FA890), juce::Colour(0xFFD58B55), juce::Colour(0xFFA48DBB) };
    return colours[juce::jlimit(0, 3, idx)];
}

static float fingerprint(const MasterFXParams& p)
{
    float sum = p.eqOn ? 1.f : 0.f;
    for (float v : { p.eqLowGain, p.eqLowMidGain, p.eqHiMidGain, p.eqHighGain, p.compThresh, p.compRatio, p.compOn ? 1.f : 0.f }) sum = sum * 1.37f + v;
    for (size_t i = 0; i < 4; ++i) sum = sum * 1.37f + std::log2(p.eqFrequency[i]) + p.eqQ[i] * 3.f + (float) p.eqShape[i] * 7.f;
    return sum;
}

static std::array<float, 4> gainsOf(const MasterFXParams& p) { return { p.eqLowGain, p.eqLowMidGain, p.eqHiMidGain, p.eqHighGain }; }

// ---------------------------------------------------------------------------
// Master EQ curve
// ---------------------------------------------------------------------------
MasterEQGraphView::MasterEQGraphView(Forge64Processor& processor)
    : proc(processor)
{
    setTooltip("Drag a point: sideways for its frequency, up and down for its gain. Turn the wheel over it for its width (Q). "
               "Double-click it to set it to 0 dB.");
}

void MasterEQGraphView::refresh()
{
    const float now = fingerprint(proc.modulatedMasterParams());
    if (! juce::approximatelyEqual(now, shown)) { shown = now; repaint(); }
}

void MasterEQGraphView::paint(juce::Graphics& g)
{
    ui::drawWell(g, getLocalBounds().toFloat());
    const auto r = plot();
    const auto mp = proc.modulatedMasterParams();

    g.setFont(uiFont(10.f));
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
    {
        const bool named = f == 100.f || f == 1000.f || f == 10000.f;
        g.setColour(ui::line().withAlpha(named ? 0.9f : 0.4f));
        g.drawVerticalLine((int) xOf(f), r.getY(), r.getBottom());
        g.setColour(ui::dim());
        if (named)
            g.drawText(f < 1000.f ? "100 Hz" : juce::String((int) f / 1000) + " kHz", juce::Rectangle<float>(xOf(f) + 4.f, r.getBottom() - 13.f, 44.f, 13.f), juce::Justification::centredLeft);
    }
    for (float db : { 12.f, 6.f, 0.f, -6.f, -12.f })
    {
        g.setColour(ui::line().withAlpha(db == 0.f ? 1.f : 0.4f));
        g.drawHorizontalLine((int) yOf(db), r.getX(), r.getRight());
        g.setColour(ui::dim());
        if (std::abs(db) != 6.f && r.getHeight() > 70.f)
            g.drawText(db > 0.f ? "+12" : juce::String((int) db), juce::Rectangle<float>(r.getX(), yOf(db) - 13.f, 24.f, 12.f), juce::Justification::centredLeft);
    }

    using C = juce::dsp::IIR::Coefficients<float>;
    constexpr double sr = 48000.0;
    const auto gains = gainsOf(mp);
    juce::ReferenceCountedArray<C> bands;
    for (size_t b = 0; b < 4; ++b)
    {
        const float f = juce::jlimit(20.f, (float) sr * .45f, mp.eqFrequency[b]), gain = std::pow(10.f, gains[b] / 20.f);
        bands.add(mp.eqShape[b] == 1 ? C::makeLowShelf(sr, f, mp.eqQ[b], gain) : mp.eqShape[b] == 2 ? C::makeHighShelf(sr, f, mp.eqQ[b], gain)
                                                                                                   : C::makePeakFilter(sr, f, mp.eqQ[b], gain));
    }
    juce::Path curve;
    for (float x = r.getX(); x <= r.getRight(); x += 2.f)
    {
        const double f = 20.0 * std::pow(1000.0, (double) ((x - r.getX()) / r.getWidth()));
        double magnitude = 1.0;
        for (auto* c : bands) magnitude *= c->getMagnitudeForFrequency(f, sr);
        const float y = juce::jlimit(r.getY(), r.getBottom(), yOf((float) (20.0 * std::log10(juce::jmax(0.00001, magnitude)))));
        x <= r.getX() ? curve.startNewSubPath(x, y) : curve.lineTo(x, y); // isEmpty() stays true until there is a line
    }
    auto fill = curve;
    fill.lineTo(r.getRight(), yOf(0.f));
    fill.lineTo(r.getX(), yOf(0.f));
    fill.closeSubPath();
    g.setColour((mp.eqOn ? ui::accent() : ui::dim()).withAlpha(mp.eqOn ? 0.16f : 0.05f));
    g.fillPath(fill);
    g.setColour(mp.eqOn ? ui::accent() : ui::dim().withAlpha(0.5f));
    g.strokePath(curve, juce::PathStrokeType(1.8f));

    const int marked = activeBand >= 0 ? activeBand : hoverBand;
    for (int b = 0; b < 4; ++b)
        ui::drawHandle(g, { xOf(mp.eqFrequency[(size_t) b]), yOf(gains[(size_t) b]) }, b == marked,
                       ! mp.eqOn ? ui::dim().withAlpha(0.5f) : (b == marked || std::abs(gains[(size_t) b]) > 0.05f ? ui::accentHot() : ui::dim()), juce::String(b + 1));
    g.setFont(uiFont(11.f));
    if (! mp.eqOn || marked >= 0)
    {
        g.setColour(ui::txt());
        g.drawText(! mp.eqOn ? juce::String("EQ is off")
                             : ui::hertzText(mp.eqFrequency[(size_t) marked]) + "   " + ValueText::signedNumber(gains[(size_t) marked], 1) + " dB   Q "
                                   + ValueText::number(mp.eqQ[(size_t) marked], 2),
                   r, juce::Justification::topRight);
    }
}

int MasterEQGraphView::bandAt(juce::Point<float> p) const
{
    const auto mp = proc.modulatedMasterParams();
    if (! mp.eqOn)
        return -1;
    const auto gains = gainsOf(mp);
    int best = -1;
    float nearest = 20.f;
    for (int b = 0; b < 4; ++b)
        if (const float d = p.getDistanceFrom({ xOf(mp.eqFrequency[(size_t) b]), yOf(gains[(size_t) b]) }); d < nearest)
        {
            nearest = d;
            best = b;
        }
    return best;
}

void MasterEQGraphView::setBand(int band, float frequency, float gain)
{
    auto& mp = proc.getAuxManager().masterParams;
    float* gains[] = { &mp.eqLowGain, &mp.eqLowMidGain, &mp.eqHiMidGain, &mp.eqHighGain };
    mp.eqFrequency[(size_t) band] = frequency;
    *gains[band] = gain;
    if (onBandFrequencyChanged) onBandFrequencyChanged(band, frequency);
    if (onBandGainChanged) onBandGainChanged(band, gain);
    repaint();
}

void MasterEQGraphView::mouseMove(const juce::MouseEvent& e)
{
    const int b = bandAt(e.position);
    setMouseCursor(b >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (b != hoverBand) { hoverBand = b; repaint(); }
}

void MasterEQGraphView::mouseExit(const juce::MouseEvent&) { hoverBand = -1; repaint(); }

void MasterEQGraphView::mouseDown(const juce::MouseEvent& e)
{
    activeBand = bandAt(e.position);
    repaint();
}

void MasterEQGraphView::mouseDrag(const juce::MouseEvent& e)
{
    if (activeBand < 0) return;
    const auto r = plot();
    setBand(activeBand, 20.f * std::pow(1000.f, juce::jlimit(0.f, 1.f, (e.position.x - r.getX()) / r.getWidth())),
            juce::jlimit(-12.f, 12.f, (r.getCentreY() - e.position.y) / (r.getHeight() * 0.44f) * 15.f));
}

void MasterEQGraphView::mouseUp(const juce::MouseEvent&)
{
    activeBand = -1;
    repaint();
}

void MasterEQGraphView::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (const int b = bandAt(e.position); b >= 0)
        setBand(b, proc.getAuxManager().masterParams.eqFrequency[(size_t) b], 0.f);
}

void MasterEQGraphView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int b = bandAt(e.position);
    if (b < 0)
        return;
    auto& q = proc.getAuxManager().masterParams.eqQ[(size_t) b];
    q = juce::jlimit(0.1f, 12.f, q * std::pow(2.f, wheel.deltaY * (wheel.isReversed ? -1.f : 1.f) * 1.5f));
    if (onBandQChanged) onBandQChanged(b, q);
    repaint();
}

// ---------------------------------------------------------------------------
// Master compressor
// ---------------------------------------------------------------------------
CompGRMeter::CompGRMeter(Forge64Processor& processor)
    : proc(processor)
{
    setTooltip("Drag the knee sideways for the threshold, and the right end of the line down for a higher ratio. The bar shows how much it turns down.");
}

void CompGRMeter::refresh()
{
    const float now = fingerprint(proc.modulatedMasterParams()) + 1000.f * std::round(proc.getAuxManager().getMasterCompGR() * 10.f);
    if (! juce::approximatelyEqual(now, shown)) { shown = now; repaint(); }
}

void CompGRMeter::paint(juce::Graphics& g)
{
    ui::drawWell(g, getLocalBounds().toFloat());
    const auto r = plot();
    const auto mp = proc.modulatedMasterParams();
    g.setFont(uiFont(10.f));
    for (float db : { -30.f, -20.f, -10.f })
    {
        g.setColour(ui::line().withAlpha(0.7f));
        g.drawVerticalLine((int) xOf(db), r.getY(), r.getBottom());
        g.drawHorizontalLine((int) yOf(db), r.getX(), r.getRight());
        g.setColour(ui::dim());
        g.drawText(juce::String((int) db), juce::Rectangle<float>(xOf(db) + 3.f, r.getBottom() - 13.f, 30.f, 12.f), juce::Justification::centredLeft);
    }
    const juce::Point<float> start { xOf(-40.f), yOf(-40.f) }, unity { xOf(0.f), yOf(0.f) };
    const juce::Point<float> knee { xOf(mp.compThresh), yOf(mp.compThresh) }, end { xOf(0.f), yOf(mp.compThresh - mp.compThresh / mp.compRatio) };
    g.setColour(ui::steel());
    const float dashes[2] = { 4.f, 4.f };
    g.drawDashedLine({ start, unity }, dashes, 2, 1.f);
    juce::Path wedge, curve;
    wedge.addTriangle(knee, unity, end);
    g.setColour((mp.compOn ? ui::accent() : ui::dim()).withAlpha(mp.compOn ? 0.16f : 0.05f));
    g.fillPath(wedge);
    curve.startNewSubPath(start);
    curve.lineTo(knee);
    curve.lineTo(end);
    g.setColour(mp.compOn ? ui::accent() : ui::dim().withAlpha(0.6f));
    g.strokePath(curve, juce::PathStrokeType(1.8f));
    const auto handle = mp.compOn ? ui::accentHot() : ui::dim();
    ui::drawHandle(g, knee, dragging == 1, handle);
    ui::drawHandle(g, end.translated(-2.f, 0.f), dragging == 2, handle);

    auto meter = getLocalBounds().toFloat().reduced(8.f, 5.f).removeFromBottom(14.f);
    const float reduction = mp.compOn ? juce::jlimit(0.f, 18.f, proc.getAuxManager().getMasterCompGR()) : 0.f;
    g.setFont(uiFont(10.5f));
    g.setColour(ui::dim());
    if (! mp.compOn)
    {
        g.drawText("Compressor is off", meter, juce::Justification::centredLeft);
        return;
    }
    g.drawText("Reduction", meter.removeFromLeft(58.f), juce::Justification::centredLeft);
    g.drawText((reduction < 0.05f ? juce::String("0.0") : "-" + juce::String(reduction, 1)) + " dB", meter.removeFromRight(52.f), juce::Justification::centredRight);
    meter = meter.withSizeKeepingCentre(meter.getWidth(), 6.f);
    g.setColour(ui::line());
    g.fillRoundedRectangle(meter, 3.f);
    g.setColour(ui::accent());
    g.fillRoundedRectangle(meter.withWidth(meter.getWidth() * reduction / 18.f), 3.f);
}

void CompGRMeter::mouseDown(const juce::MouseEvent& e)
{
    const auto& mp = proc.getAuxManager().masterParams;
    dragging = 0;
    if (e.mods.isPopupMenu() || ! mp.compOn)
        return;
    if (e.position.getDistanceFrom({ xOf(0.f), yOf(mp.compThresh - mp.compThresh / mp.compRatio) }) < 16.f && mp.compThresh < -1.f)
        dragging = 2;
    else if (std::abs(e.position.x - xOf(mp.compThresh)) < 18.f)
        dragging = 1;
    repaint();
}

void CompGRMeter::mouseDrag(const juce::MouseEvent& e)
{
    auto& mp = proc.getAuxManager().masterParams;
    const auto r = plot();
    if (dragging == 1)
        mp.compThresh = juce::jlimit(-40.f, 0.f, -40.f + 40.f * (e.position.x - r.getX()) / r.getWidth());
    else if (dragging == 2)
        mp.compRatio = juce::jlimit(1.f, 20.f, -mp.compThresh / juce::jmax(0.01f, -40.f + 40.f * (r.getBottom() - e.position.y) / r.getHeight() - mp.compThresh));
    else
        return;
    if (onChanged) onChanged();
    repaint();
}

void CompGRMeter::mouseUp(const juce::MouseEvent&)
{
    dragging = 0;
    repaint();
}

// ---------------------------------------------------------------------------
// Output meter
// ---------------------------------------------------------------------------
MasterPeakMeter::MasterPeakMeter(Forge64Processor& processor)
    : proc(processor)
{
    setTooltip("The level that leaves the plugin, left and right, and the highest peak so far. Click to start measuring again.");
}

void MasterPeakMeter::refresh()
{
    const float l = proc.getMasterPeakL(), r = proc.getMasterPeakR();
    const bool lights = clipHoldL > 0 || clipHoldR > 0;
    if (l >= 1.f) clipHoldL = 45; else if (clipHoldL > 0) --clipHoldL;
    if (r >= 1.f) clipHoldR = 45; else if (clipHoldR > 0) --clipHoldR;
    const bool changed = std::abs(l - shownL) > 0.0005f || std::abs(r - shownR) > 0.0005f || lights != (clipHoldL > 0 || clipHoldR > 0);
    if (! changed)
        return;
    shownL = l;
    shownR = r;
    highest = juce::jmax(highest, l, r);
    repaint();
}

void MasterPeakMeter::paint(juce::Graphics& g)
{
    ui::drawWell(g, getLocalBounds().toFloat());
    auto r = getLocalBounds().toFloat().reduced(6.f, 5.f);
    const auto text = r.removeFromBottom(13.f);
    r.removeFromBottom(2.f);
    const float width = (r.getWidth() - 4.f) * 0.5f;
    const auto position = [](float v) { return v <= 0.001f ? 0.f : juce::jlimit(0.f, 1.f, (20.f * std::log10(v) + 48.f) / 51.f); };
    const float levels[] = { shownL, shownR };
    const bool clipped[] = { clipHoldL > 0, clipHoldR > 0 };
    for (int c = 0; c < 2; ++c)
    {
        auto bar = r.withWidth(width).withX(r.getX() + (float) c * (width + 4.f));
        g.setColour(clipped[c] ? juce::Colour(0xFFC25A50) : ui::line());
        g.fillRoundedRectangle(bar.removeFromTop(4.f), 1.5f);
        bar.removeFromTop(2.f);
        g.setColour(ui::panelHi());
        g.fillRoundedRectangle(bar, 2.f);
        const float at = position(levels[c]);
        if (at > 0.f)
        {
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF8FAE7A), bar.getX(), bar.getBottom(), ui::accent(), bar.getX(), bar.getY(), false));
            g.fillRoundedRectangle(bar.withTop(bar.getBottom() - at * bar.getHeight()), 2.f);
        }
        g.setColour(ui::well()); // 0 dB
        g.fillRect(bar.getX(), bar.getBottom() - position(1.f) * bar.getHeight(), width, 1.f);
    }
    const float db = highest > 0.0001f ? 20.f * std::log10(highest) : -100.f;
    g.setFont(uiFont(10.f));
    g.setColour(db > 0.f ? juce::Colour(0xFFC25A50) : ui::dim());
    g.drawText(db < -60.f ? juce::String("-inf") : ValueText::number(db, 1), text.expanded(5.f, 0.f), juce::Justification::centred);
}

// ---------------------------------------------------------------------------
// Aux Channel Strip
// ---------------------------------------------------------------------------
MixerFXPage::AuxStrip::AuxStrip(MixerFXPage& owner, int auxIndex)
    : page(owner), idx(auxIndex)
{
    enableBtn = std::make_unique<juce::ToggleButton>("AUX " + juce::String(idx + 1));
    enableBtn->setTooltip("Switches this effect on or off. Pads reach it through their AUX " + juce::String(idx + 1) + " knob (Pad Edit page).");
    ui::styleToggle(*enableBtn);
    enableBtn->setToggleState(page.proc.getAuxManager().auxParams[idx].enabled, juce::dontSendNotification);
    enableBtn->onClick = [this]
    {
        page.proc.getAuxManager().auxParams[idx].enabled = enableBtn->getToggleState();
        for (auto* k : { p1Knob.get(), p2Knob.get(), p3Knob.get(), p4Knob.get(), returnKnob.get(), panKnob.get() })
            k->setFaint(! enableBtn->getToggleState());
        repaint();
    };
    addAndMakeVisible(enableBtn.get());

    fxCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*fxCombo);
    for (int i = 0; i < AUX_FX_COUNT; ++i)
        fxCombo->addItem(auxFxTypeName(i), i + 1);

    fxCombo->setSelectedId(page.proc.getAuxManager().auxParams[idx].fxType + 1, juce::dontSendNotification);
    fxCombo->onChange = [this]
    {
        const int type = fxCombo->getSelectedId() - 1;
        page.proc.getAuxManager().auxParams[idx].fxType = type;
        updateLabels(type);
    };
    fxCombo->setTooltip("The effect of this aux bus.");
    addAndMakeVisible(fxCombo.get());

    auto makeAuxKnob = [&](std::unique_ptr<ModRingKnob>& knob, const char* name, float def,
                           float minV, float maxV, std::function<void(float)> onChange)
    {
        knob = std::make_unique<ModRingKnob>("aux" + juce::String(idx) + "_" + juce::String(name), name, page.svcs);
        knob->setRange(minV, maxV, 0.001);
        knob->setValue(def, juce::dontSendNotification);
        const juce::String which(name);
        knob->setDoubleClickReturnValue(true, which == "RETURN" ? 0.8 : which == "PAN" ? 0.0 : 0.5);
        if (which == "RETURN") knob->setHelp("How loud the effect comes back into the mix.");
        if (which == "PAN") knob->setHelp("Where the effect sits between left and right.");
        knob->onValueChange = [kPtr = knob.get(), onChange] { onChange((float) kPtr->getValue()); };
        addAndMakeVisible(knob.get());
    };

    auto& p = page.proc.getAuxManager().auxParams[idx];
    makeAuxKnob(p1Knob, "P1", p.p1, 0.f, 1.f, [this](float v)
    {
        page.proc.getAuxManager().auxParams[idx].p1 = v;
    });
    makeAuxKnob(p2Knob, "P2", p.p2, 0.f, 1.f, [this](float v)
    {
        page.proc.getAuxManager().auxParams[idx].p2 = v;
    });
    makeAuxKnob(p3Knob, "P3", p.p3, 0.f, 1.f, [this](float v)
    {
        page.proc.getAuxManager().auxParams[idx].p3 = v;
    });
    makeAuxKnob(p4Knob, "P4", p.p4, 0.f, 1.f, [this](float v)
    {
        page.proc.getAuxManager().auxParams[idx].p4 = v;
        const int type = page.proc.getAuxManager().auxParams[idx].fxType;
        if (type == AUX_FX_DELAY || type == AUX_FX_PINGPONG)
        {
            p1Knob->setLabel(v >= 0.5f ? "DIVISION" : "TIME");
        }
    });

    makeAuxKnob(returnKnob, "RETURN", p.returnLevel, 0.f, 1.5f, [this](float v)
    {
        page.proc.getAuxManager().auxParams[idx].returnLevel = v;
    });
    makeAuxKnob(panKnob, "PAN", p.returnPan, -1.f, 1.f, [this](float v)
    {
        page.proc.getAuxManager().auxParams[idx].returnPan = v;
    });

    p1Knob->textFromValueFunction = [this](double v)
    {
        auto& ap = page.proc.getAuxManager().auxParams[idx];
        return formatAuxParam(ap.fxType, 0, (float) v, ap.p4);
    };
    p2Knob->textFromValueFunction = [this](double v)
    {
        auto& ap = page.proc.getAuxManager().auxParams[idx];
        return formatAuxParam(ap.fxType, 1, (float) v, ap.p4);
    };
    p3Knob->textFromValueFunction = [this](double v)
    {
        auto& ap = page.proc.getAuxManager().auxParams[idx];
        return formatAuxParam(ap.fxType, 2, (float) v, ap.p4);
    };
    p4Knob->textFromValueFunction = [this](double v)
    {
        auto& ap = page.proc.getAuxManager().auxParams[idx];
        return formatAuxParam(ap.fxType, 3, (float) v, ap.p4);
    };
    returnKnob->textFromValueFunction = [](double v)
    {
        return formatAuxReturnLevel((float) v);
    };
    panKnob->textFromValueFunction = [](double v)
    {
        return ValueText::write(ValueText::Unit::Pan, (float) v);
    };

    delayModeCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*delayModeCombo);
    const char* modes[] = { "Stereo 3:4", "Ping-pong", "Multi-tap", "Stereo 1:1", "Stereo 1:2", "Stereo 2:3", "Stereo 3:2" };
    for (int k = 0; k < 7; ++k) delayModeCombo->addItem(modes[k], k + 1);
    delayModeCombo->setSelectedId(p.delayMode + 1, juce::dontSendNotification);
    delayModeCombo->onChange = [this] { page.proc.getAuxManager().auxParams[idx].delayMode = delayModeCombo->getSelectedId() - 1; };
    delayModeCombo->setTooltip("How the left and right echoes relate: ping-pong, several taps, or the right side at a fraction of the left one's time.");
    addAndMakeVisible(delayModeCombo.get());
    updateLabels(p.fxType);
    enableBtn->onClick();
}

void MixerFXPage::AuxStrip::updateLabels(int fxType)
{
    auto& p = page.proc.getAuxManager().auxParams[idx];
    delayModeCombo->setVisible(fxType == AUX_FX_DELAY);
    const bool delay = fxType == AUX_FX_DELAY || fxType == AUX_FX_PINGPONG;
    p4Knob->setRange(0.0, 1.0, delay ? 1.0 : 0.001);
    p4Knob->setDoubleClickReturnValue(true, delay ? 0.0 : 0.5);
    const auto names = auxFxKnobs(fxType, p.p4 >= 0.5f);
    ModRingKnob* knobs[] = { p1Knob.get(), p2Knob.get(), p3Knob.get(), p4Knob.get() };
    for (int i = 0; i < 4; ++i)
        knobs[i]->setLabel(names[(size_t) i]);
    resized();
}

void MixerFXPage::AuxStrip::refresh()
{
    const float level = enableBtn->getToggleState() ? std::sqrt(juce::jlimit(0.f, 1.2f, page.proc.getAuxManager().getAuxMeter(idx)) / 1.2f) : 0.f;
    if (std::abs(level - shownLevel) < 0.004f)
        return;
    shownLevel = level;
    repaint(meterArea());
}

void MixerFXPage::AuxStrip::paint(juce::Graphics& g)
{
    ui::drawForgedPlate(g, getLocalBounds().toFloat().reduced(0.5f), 6.f);
    const auto colour = enableBtn->getToggleState() ? auxColour(idx) : ui::steel();
    g.setColour(colour);
    g.fillRoundedRectangle(10.f, 0.f, (float) getWidth() - 20.f, 2.f, 1.f);

    const auto slot = meterArea().toFloat();
    g.setColour(ui::well());
    g.fillRoundedRectangle(slot, 2.5f);
    g.setColour(colour);
    g.fillRoundedRectangle(slot.withTop(slot.getBottom() - shownLevel * slot.getHeight()), 2.5f);
}

void MixerFXPage::AuxStrip::resized()
{
    auto r = getLocalBounds().reduced(8, 7);
    enableBtn->setBounds(r.removeFromTop(20).withWidth(90));
    r.removeFromTop(4);
    auto top = r.removeFromTop(23);
    if (delayModeCombo->isVisible())
    {
        delayModeCombo->setBounds(top.removeFromRight(top.getWidth() * 46 / 100));
        top.removeFromRight(4);
    }
    fxCombo->setBounds(top);
    r.removeFromTop(4);
    r.removeFromRight(8);
    const int w = r.getWidth() / 3, h = r.getHeight() / 2;
    // The effect's own knobs close up, so that one without a job leaves no hole
    int slot = 0;
    for (auto* k : { p1Knob.get(), p2Knob.get(), p3Knob.get(), p4Knob.get() })
        if (k->getLabel().isNotEmpty())
        {
            k->setBounds(r.getX() + (slot % 2) * w + 1, r.getY() + (slot / 2) * h, w - 2, h - 1);
            ++slot;
        }
    for (auto* k : { returnKnob.get(), panKnob.get() })
        k->setBounds(r.getX() + 2 * w + 1, k == panKnob.get() ? r.getY() + h : r.getY(), w - 2, h - 1);
}

// ---------------------------------------------------------------------------
// MixerFXPage Constructor & Methods
// ---------------------------------------------------------------------------
MixerFXPage::MixerFXPage(Forge64Processor& processor, ModRingKnob::Services& services)
    : proc(processor), svcs(services)
{
    // 4 Aux Channels
    for (int i = 0; i < 4; ++i)
    {
        auxStrips[(size_t) i] = std::make_unique<AuxStrip>(*this, i);
        addAndMakeVisible(auxStrips[(size_t) i].get());
    }

    // 1. Compressor Module
    compSectionTitle = ui::makeLabel("MASTER COMPRESSOR", 11.f, ui::accent());
    compSectionTitle->setFont(uiFont(11.f, true));
    addAndMakeVisible(compSectionTitle.get());

    masterCompEnable = std::make_unique<juce::ToggleButton>("ON");
    ui::styleToggle(*masterCompEnable);
    masterCompEnable->setToggleState(proc.getAuxManager().masterParams.compOn, juce::dontSendNotification);
    masterCompEnable->onClick = [this]
    {
        proc.getAuxManager().masterParams.compOn = masterCompEnable->getToggleState();
        updateFaint();
    };
    addAndMakeVisible(masterCompEnable.get());

    compGRMeter = std::make_unique<CompGRMeter>(proc);
    compGRMeter->onChanged = [this]
    {
        compThreshKnob->setValue(proc.getAuxManager().masterParams.compThresh, juce::dontSendNotification);
        compRatioKnob->setValue(proc.getAuxManager().masterParams.compRatio, juce::dontSendNotification);
    };
    addAndMakeVisible(compGRMeter.get());

    auto& mp = proc.getAuxManager().masterParams;
    chainOrderCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*chainOrderCombo);
    chainOrderCombo->addItem("EQ before", 1);
    chainOrderCombo->addItem("EQ after", 2);
    chainOrderCombo->setSelectedId(mp.eqPreComp ? 1 : 2, juce::dontSendNotification);
    chainOrderCombo->setTooltip("Choose whether the master EQ processes before or after compression. Colour and limiter follow both.");
    chainOrderCombo->onChange = [this, &mp] { mp.eqPreComp = chainOrderCombo->getSelectedId() == 1; };
    addAndMakeVisible(chainOrderCombo.get());
    // What a double-click goes back to: the values of a new project
    const auto fresh = [](const juce::String& id) -> double
    {
        const MasterFXParams f;
        if (id == "m_cthr") return f.compThresh;
        if (id == "m_crat") return f.compRatio;
        if (id == "m_catk") return f.compAtk;
        if (id == "m_crel") return f.compRel;
        if (id == "m_ceil") return f.ceiling;
        if (id == "master") return 0.8;
        if (id.startsWith("m_eqf")) return f.eqFrequency[(size_t) id.getTrailingIntValue()];
        if (id.startsWith("m_eqq")) return f.eqQ[(size_t) id.getTrailingIntValue()];
        return 0.0;
    };
    const auto help = [](const juce::String& id) -> juce::String
    {
        if (id == "m_cthr") return "The level above which the compressor turns the whole mix down.";
        if (id == "m_crat") return "How strongly it turns down.";
        if (id == "m_cgan") return "Gain after the compressor, to make up what was lost.";
        if (id == "m_catk") return "How fast it reacts. Slower lets the drum hits through.";
        if (id == "m_crel") return "How fast it lets go.";
        if (id == "m_ceil") return "The highest level the limiter lets out.";
        if (id == "m_drv") return "Saturates the whole mix, in the colour chosen beside it.";
        if (id == "master") return "The level of the whole plugin.";
        if (id.startsWith("m_eqf")) return "The frequency of this band.";
        if (id.startsWith("m_eqq")) return "The width of this band: a higher Q is narrower.";
        return "Boost or cut of this band.";
    };
    auto makeMasterKnob = [&](std::unique_ptr<ModRingKnob>& knob, const juce::String& id, const char* name,
                              float def, float minV, float maxV, std::function<void(float)> onChange)
    {
        knob = std::make_unique<ModRingKnob>(id, name, svcs);
        knob->setRange(minV, maxV, 0.01);
        knob->setValue(def, juce::dontSendNotification);
        knob->setDoubleClickReturnValue(true, fresh(id));
        knob->setHelp(help(id));
        knob->onValueChange = [kPtr = knob.get(), onChange] { onChange((float) kPtr->getValue()); };
        addAndMakeVisible(knob.get());
    };

    makeMasterKnob(compThreshKnob, "m_cthr", "THRESH", mp.compThresh, -40.f, 0.f,   [&mp](float v) { mp.compThresh = v; });
    makeMasterKnob(compRatioKnob,  "m_crat", "RATIO",  mp.compRatio,  1.f, 20.f,    [&mp](float v) { mp.compRatio = v; });
    makeMasterKnob(compGainKnob,   "m_cgan", "MAKEUP", mp.compMakeup, 0.f, 18.f,    [&mp](float v) { mp.compMakeup = v; });
    makeMasterKnob(compAtkKnob,    "m_catk", "ATTACK", mp.compAtk,    0.1f, 100.f,  [&mp](float v) { mp.compAtk = v; });
    makeMasterKnob(compRelKnob,    "m_crel", "RELEASE",mp.compRel,    10.f, 1000.f, [&mp](float v) { mp.compRel = v; });

    compThreshKnob->textFromValueFunction = [](double v) { return ValueText::write(ValueText::Unit::Decibels, (float) v); };
    compRatioKnob->textFromValueFunction  = [](double v) { return juce::String(v, 1) + ":1"; };
    compGainKnob->textFromValueFunction   = [](double v) { return ValueText::write(ValueText::Unit::Decibels, (float) v); };
    compAtkKnob->textFromValueFunction    = [](double v) { return juce::String(v, 1) + " ms"; };
    compRelKnob->textFromValueFunction    = [](double v) { return juce::String((int) std::round(v)) + " ms"; };

    // 2. 4-Band Master EQ Module
    eqSectionTitle = ui::makeLabel("MASTER EQ", 11.f, ui::accent());
    eqSectionTitle->setFont(uiFont(11.f, true));
    addAndMakeVisible(eqSectionTitle.get());

    masterEqEnable = std::make_unique<juce::ToggleButton>("ON");
    ui::styleToggle(*masterEqEnable);
    masterEqEnable->setToggleState(mp.eqOn, juce::dontSendNotification);
    masterEqEnable->onClick = [this]
    {
        proc.getAuxManager().masterParams.eqOn = masterEqEnable->getToggleState();
        updateFaint();
    };
    addAndMakeVisible(masterEqEnable.get());

    eqGraph = std::make_unique<MasterEQGraphView>(proc);
    eqGraph->onBandGainChanged = [this](int band, float newGain)
    {
        if (band == 0 && eqLowGainKnob) eqLowGainKnob->setValue(newGain, juce::dontSendNotification);
        else if (band == 1 && eqLowMidGainKnob) eqLowMidGainKnob->setValue(newGain, juce::dontSendNotification);
        else if (band == 2 && eqHiMidGainKnob) eqHiMidGainKnob->setValue(newGain, juce::dontSendNotification);
        else if (band == 3 && eqHighGainKnob) eqHighGainKnob->setValue(newGain, juce::dontSendNotification);
    };
    addAndMakeVisible(eqGraph.get());

    makeMasterKnob(eqLowGainKnob,    "m_eqlg",  "GAIN 1",    mp.eqLowGain,    -12.f, 12.f,
                   [&mp, this](float v) { mp.eqLowGain = v; if (eqGraph) eqGraph->refresh(); });
    makeMasterKnob(eqLowMidGainKnob, "m_eqlmg", "GAIN 2",  mp.eqLowMidGain, -12.f, 12.f,
                   [&mp, this](float v) { mp.eqLowMidGain = v; if (eqGraph) eqGraph->refresh(); });
    makeMasterKnob(eqHiMidGainKnob,  "m_eqhmg", "GAIN 3", mp.eqHiMidGain,  -12.f, 12.f,
                   [&mp, this](float v) { mp.eqHiMidGain = v; if (eqGraph) eqGraph->refresh(); });
    makeMasterKnob(eqHighGainKnob,   "m_eqhg",  "GAIN 4",  mp.eqHighGain,   -12.f, 12.f,
                   [&mp, this](float v) { mp.eqHighGain = v; if (eqGraph) eqGraph->refresh(); });

    auto formatEqGain = [](double v) { return ValueText::write(ValueText::Unit::Decibels, (float) v); };
    eqLowGainKnob->textFromValueFunction    = formatEqGain;
    eqLowMidGainKnob->textFromValueFunction = formatEqGain;
    eqHiMidGainKnob->textFromValueFunction  = formatEqGain;
    eqHighGainKnob->textFromValueFunction   = formatEqGain;

    for (int band = 0; band < 4; ++band)
    {
        eqShapeCombos[(size_t)band] = std::make_unique<juce::ComboBox>();
        auto& shape = *eqShapeCombos[(size_t)band];
        ui::styleCombo(shape);
        shape.addItem("Bell", 1); shape.addItem("Lo shelf", 2); shape.addItem("Hi shelf", 3);
        shape.setSelectedId(mp.eqShape[(size_t)band] + 1, juce::dontSendNotification);
        shape.onChange = [this, &mp, band] { mp.eqShape[(size_t)band] = eqShapeCombos[(size_t)band]->getSelectedId() - 1; eqGraph->repaint(); };
        addAndMakeVisible(&shape);
        makeMasterKnob(eqFreqKnobs[(size_t)band], "m_eqf" + juce::String(band), ("FREQ " + juce::String(band + 1)).toRawUTF8(), mp.eqFrequency[(size_t)band], 20.f, 20000.f,
            [this, &mp, band](float value) { mp.eqFrequency[(size_t)band] = value; eqGraph->repaint(); });
        eqFreqKnobs[(size_t)band]->setSkewFactorFromMidPoint(1000.);
        eqFreqKnobs[(size_t)band]->textFromValueFunction = [](double value) { return ui::hertzText((float) value); };
        shape.setTooltip("Bell: around the frequency. Lo shelf: everything below it. Hi shelf: everything above it.");
        makeMasterKnob(eqQKnobs[(size_t)band], "m_eqq" + juce::String(band), ("Q " + juce::String(band + 1)).toRawUTF8(), mp.eqQ[(size_t)band], .1f, 12.f,
            [this, &mp, band](float value) { mp.eqQ[(size_t)band] = value; eqGraph->repaint(); });
    }
    eqGraph->onBandFrequencyChanged = [this](int band, float value) { eqFreqKnobs[(size_t)band]->setValue(value, juce::dontSendNotification); };
    eqGraph->onBandQChanged = [this](int band, float value) { eqQKnobs[(size_t)band]->setValue(value, juce::dontSendNotification); };
    // 3. Output & Saturation Module
    outSectionTitle = ui::makeLabel("MASTER OUTPUT", 11.f, ui::accent());
    outSectionTitle->setFont(uiFont(11.f, true));
    addAndMakeVisible(outSectionTitle.get());

    makeMasterKnob(masterDriveKnob, "m_drv",  "DRIVE", mp.drive, 0.f, 1.f, [&mp](float v) { mp.drive = v; mp.driveOn = v > .001f; });
    makeMasterKnob(masterVolKnob,   "master", "VOLUME", juce::jlimit(0.f, 1.25f, proc.getAPVTS().getRawParameterValue("master")->load()), 0.f, 1.25f, [this](float v)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(proc.getAPVTS().getParameter("master")))
            p->setValueNotifyingHost(p->convertTo0to1(v));
    });

    masterDriveKnob->textFromValueFunction = [](double v) { return juce::String((int) std::round(v * 100.0)) + " %"; };
    driveColourCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*driveColourCombo);
    driveColourCombo->addItem("Tape", 1); driveColourCombo->addItem("Tube", 2);
    driveColourCombo->addItem("Transistor", 3); driveColourCombo->addItem("Transformer", 4);
    driveColourCombo->setSelectedId(mp.driveColour + 1, juce::dontSendNotification);
    driveColourCombo->onChange = [this, &mp] { mp.driveColour = driveColourCombo->getSelectedId() - 1; };
    addAndMakeVisible(driveColourCombo.get());
    masterVolKnob->textFromValueFunction   = [](double v) { return juce::String((int) std::round(v * 100.0)) + " %"; };

    driveColourCombo->setTooltip("The kind of saturation of the DRIVE knob.");
    limiterEnable = std::make_unique<juce::ToggleButton>("LIMITER");
    limiterEnable->setTooltip("Stops the output from going above the ceiling.");
    limiterEnable->setToggleState(mp.limiterOn, juce::dontSendNotification);
    limiterEnable->onClick = [this]
    {
        proc.getAuxManager().masterParams.limiterOn = limiterEnable->getToggleState();
        updateFaint();
    };
    addAndMakeVisible(limiterEnable.get());
    makeMasterKnob(ceilingKnob, "m_ceil", "CEILING", mp.ceiling, -12.f, 0.f, [&mp](float v) { mp.ceiling = v; });
    ceilingKnob->textFromValueFunction = [](double v) { return ValueText::write(ValueText::Unit::Decibels, (float) v); };

    masterPeakMeter = std::make_unique<MasterPeakMeter>(proc);
    addAndMakeVisible(masterPeakMeter.get());

    updateFaint();
    startTimerHz(30);
}

MixerFXPage::~MixerFXPage()
{
    stopTimer();
}

// What is switched off is drawn faint
void MixerFXPage::updateFaint()
{
    const auto& mp = proc.getAuxManager().masterParams;
    for (auto* k : { eqLowGainKnob.get(), eqLowMidGainKnob.get(), eqHiMidGainKnob.get(), eqHighGainKnob.get() }) k->setFaint(! mp.eqOn);
    for (size_t b = 0; b < 4; ++b)
    {
        eqFreqKnobs[b]->setFaint(! mp.eqOn);
        eqQKnobs[b]->setFaint(! mp.eqOn);
    }
    for (auto* k : { compThreshKnob.get(), compRatioKnob.get(), compGainKnob.get(), compAtkKnob.get(), compRelKnob.get() }) k->setFaint(! mp.compOn);
    ceilingKnob->setFaint(! mp.limiterOn);
}

void MixerFXPage::timerCallback()
{
    if (! isShowing())
        return;
    eqGraph->refresh();
    compGRMeter->refresh();
    masterPeakMeter->refresh();
    for (auto& strip : auxStrips)
        strip->refresh();
    if (! masterVolKnob->isMouseButtonDown()) // the header has the same knob
        masterVolKnob->setValue(proc.getAPVTS().getRawParameterValue("master")->load(), juce::dontSendNotification);
}

void MixerFXPage::paint(juce::Graphics& g)
{
    g.fillAll(ui::bg());
    for (const auto& card : cards)
        ui::drawForgedPlate(g, card.toFloat(), 6.f);
}

void MixerFXPage::resized()
{
    const int gap = 7;
    auto r = getLocalBounds().reduced(8, 7);
    // With the sequencer drawer open there is less height: the knobs shrink first, then the curves
    const bool tight = r.getHeight() < 600;
    const int knobRow = tight ? 54 : 74;

    auto strips = r.removeFromTop(tight ? 176 : 214);
    r.removeFromTop(gap);
    for (int i = 0; i < 4; ++i)
    {
        const int x0 = (strips.getWidth() + gap) * i / 4, x1 = (strips.getWidth() + gap) * (i + 1) / 4 - gap;
        auxStrips[(size_t) i]->setBounds(strips.getX() + x0, strips.getY(), x1 - x0, strips.getHeight());
    }

    cards.clear();
    cards.push_back(r.removeFromLeft((r.getWidth() - gap) * 53 / 100));
    r.removeFromLeft(gap);
    cards.push_back(r.removeFromBottom(14 + 20 + 6 + (tight ? 60 : 82)));
    r.removeFromBottom(gap);
    cards.push_back(r);
    const auto spread = [](std::initializer_list<juce::Component*> row, juce::Rectangle<int> area)
    {
        int i = 0;
        for (auto* c : row)
        {
            const int n = (int) row.size(), x0 = area.getWidth() * i / n, x1 = area.getWidth() * (i + 1) / n;
            c->setBounds(area.getX() + x0 + 2, area.getY(), x1 - x0 - 4, area.getHeight());
            ++i;
        }
    };

    auto eq = cards[0].reduced(10, 7);
    auto head = eq.removeFromTop(20);
    masterEqEnable->setBounds(head.removeFromRight(56));
    eqSectionTitle->setBounds(head);
    eq.removeFromTop(4);
    spread({ eqShapeCombos[0].get(), eqShapeCombos[1].get(), eqShapeCombos[2].get(), eqShapeCombos[3].get() }, eq.removeFromBottom(22));
    eq.removeFromBottom(4);
    spread({ eqQKnobs[0].get(), eqQKnobs[1].get(), eqQKnobs[2].get(), eqQKnobs[3].get() }, eq.removeFromBottom(knobRow));
    spread({ eqFreqKnobs[0].get(), eqFreqKnobs[1].get(), eqFreqKnobs[2].get(), eqFreqKnobs[3].get() }, eq.removeFromBottom(knobRow));
    spread({ eqLowGainKnob.get(), eqLowMidGainKnob.get(), eqHiMidGainKnob.get(), eqHighGainKnob.get() }, eq.removeFromBottom(knobRow));
    eq.removeFromBottom(5);
    eqGraph->setBounds(eq);

    auto comp = cards[2].reduced(10, 7);
    head = comp.removeFromTop(20);
    masterCompEnable->setBounds(head.removeFromRight(56));
    head.removeFromRight(8);
    chainOrderCombo->setBounds(head.removeFromRight(96));
    compSectionTitle->setBounds(head);
    comp.removeFromTop(4);
    spread({ compThreshKnob.get(), compRatioKnob.get(), compAtkKnob.get(), compRelKnob.get(), compGainKnob.get() }, comp.removeFromBottom(knobRow));
    comp.removeFromBottom(5);
    compGRMeter->setBounds(comp);

    auto out = cards[1].reduced(10, 7);
    masterPeakMeter->setBounds(out.removeFromRight(44));
    out.removeFromRight(8);
    head = out.removeFromTop(20);
    limiterEnable->setBounds(head.removeFromRight(86));
    outSectionTitle->setBounds(head);
    out.removeFromTop(6);
    const int w = out.getWidth() / 4;
    masterVolKnob->setBounds(out.removeFromLeft(w));
    masterDriveKnob->setBounds(out.removeFromLeft(w - 14));
    ceilingKnob->setBounds(out.removeFromRight(w - 14));
    driveColourCombo->setBounds(out.withSizeKeepingCentre(out.getWidth() - 8, 24));
}

} // namespace f64
