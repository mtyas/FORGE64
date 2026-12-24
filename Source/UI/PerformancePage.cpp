#include "PerformancePage.h"
#include "../PluginProcessor.h"
#include <cmath>

namespace f64 {

// ===========================================================================
// XYPadComponent
// ===========================================================================
static juce::String getParamIdFromChoice(int choiceId)
{
    if (choiceId >= 1 && choiceId <= kNumMacros)
        return "m" + juce::String(choiceId - 1);
    if (choiceId == 101) return "master";
    if (choiceId == 102) return "revsize";
    if (choiceId == 103) return "dlytime";
    return {};
}

XYPadComponent::XYPadComponent(Forge64Processor& processor, const juce::String& title,
                               int defaultXMacro, int defaultYMacro)
    : proc(processor), padTitle(title)
{
    titleLabel = ui::makeLabel(padTitle, 11.f, ui::accent());
    titleLabel->setFont(uiFont(11.f, true));
    titleLabel->setBorderSize({});
    addAndMakeVisible(titleLabel.get());

    xDestLabel = ui::makeLabel("X", 11.f, ui::dim());
    addAndMakeVisible(xDestLabel.get());

    xDestCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*xDestCombo);
    for (int i = 0; i < kNumMacros; ++i)
        xDestCombo->addItem("Macro " + juce::String(i + 1), i + 1);
    xDestCombo->addItem("Master Volume", 101);
    xDestCombo->addItem("Reverb Size", 102);
    xDestCombo->addItem("Delay Time", 103);
    xDestCombo->setSelectedId(defaultXMacro + 1, juce::dontSendNotification);
    addAndMakeVisible(xDestCombo.get());

    yDestLabel = ui::makeLabel("Y", 11.f, ui::dim());
    addAndMakeVisible(yDestLabel.get());

    yDestCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*yDestCombo);
    for (int i = 0; i < kNumMacros; ++i)
        yDestCombo->addItem("Macro " + juce::String(i + 1), i + 1);
    yDestCombo->addItem("Master Volume", 101);
    yDestCombo->addItem("Reverb Size", 102);
    yDestCombo->addItem("Delay Time", 103);
    yDestCombo->setSelectedId(defaultYMacro + 1, juce::dontSendNotification);
    addAndMakeVisible(yDestCombo.get());

    springToggle = std::make_unique<juce::ToggleButton>("SPRING");
    ui::styleToggle(*springToggle);
    springToggle->setTooltip("The point goes back to the middle when you let go.");
    springToggle->onClick = [this]
    {
        springToCenter = springToggle->getToggleState();
        speedLabel->setVisible(springToCenter);
        speedSlider->setVisible(springToCenter);
        resized();
        repaint();
    };
    addAndMakeVisible(springToggle.get());

    speedLabel = ui::makeLabel("RETURN SPEED", 10.f, ui::dim());
    
    addAndMakeVisible(speedLabel.get());

    speedSlider = std::make_unique<juce::Slider>();
    speedSlider->setSliderStyle(juce::Slider::LinearHorizontal);
    speedSlider->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    speedSlider->setRange(0.02, 1.0, 0.01);
    speedSlider->setValue(0.20, juce::dontSendNotification);
    speedSlider->setDoubleClickReturnValue(true, 0.20);
    speedSlider->setTooltip("How fast the point goes back to the middle: left is a slow glide, right is at once.");
    addAndMakeVisible(speedSlider.get());
    speedLabel->setVisible(false);
    speedSlider->setVisible(false);

    
    loopIndex = defaultXMacro / 2;
    auto& loop = proc.getXYLooper(loopIndex);
    xDestCombo->setSelectedId(loop.xDestination.load(), juce::dontSendNotification);
    yDestCombo->setSelectedId(loop.yDestination.load(), juce::dontSendNotification);
    xDestCombo->setTooltip("What moving sideways changes.");
    yDestCombo->setTooltip("What moving up and down changes.");
    xDestCombo->onChange = [this] { repaint(); proc.getXYLooper(loopIndex).xDestination.store(xDestCombo->getSelectedId()); };
    yDestCombo->onChange = [this] { repaint(); proc.getXYLooper(loopIndex).yDestination.store(yDestCombo->getSelectedId()); };
    recordButton = std::make_unique<juce::TextButton>("RECORD");
    playButton = std::make_unique<juce::TextButton>("PLAY");
    clearButton = std::make_unique<juce::TextButton>("CLEAR");
    recordButton->setTooltip("Arm gesture recording. Press the puck to start a new loop; release to finish and play it.");
    recordButton->setClickingTogglesState(true);
    clearButton->setTooltip("Erase this XY pad's movement recording");
    for (auto* button : {recordButton.get(), playButton.get(), clearButton.get()}) { ui::styleButton(*button); addAndMakeVisible(button); }
    recordButton->onClick = [this]
    {
        auto& recorder = proc.getXYLooper(loopIndex);
        if (!recordButton->getToggleState() && recorder.recording.load()) recorder.finish();
    };
    playButton->onClick = [this]
    {
        auto& recorder = proc.getXYLooper(loopIndex);
        if (recorder.recording.load()) recorder.finish();
        else recorder.playing.store(!recorder.playing.load() && recorder.size() > 1);
    };
    clearButton->onClick = [this] { proc.getXYLooper(loopIndex).clear(); };
    loopSpeed = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
    loopSpeed->setRange(.125, 8., .001);
    loopSpeed->setSkewFactorFromMidPoint(1.);
    loopSpeed->setValue(loop.speed.load(), juce::dontSendNotification);
    loopSpeed->setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);
    loopSpeed->textFromValueFunction = [](double v) { return juce::String(v, 2) + "x"; };
    loopSpeed->setDoubleClickReturnValue(true, 1.0);
    loopSpeed->updateText();
    loopSpeed->setTooltip("Movement loop playback speed (1x = recorded speed)");
    loopSpeed->onValueChange = [this] { proc.getXYLooper(loopIndex).speed.store((float)loopSpeed->getValue()); };
    addAndMakeVisible(loopSpeed.get());
    startTimerHz(30);
}

XYPadComponent::~XYPadComponent()
{
    stopTimer();
    if (proc.getXYLooper(loopIndex).recording.load()) proc.getXYLooper(loopIndex).finish();
}

void XYPadComponent::resized()
{
    auto r = getLocalBounds().reduced(10, 8);
    auto row = r.removeFromTop(24);
    titleLabel->setBounds(row.removeFromLeft(58));
    const int half = row.getWidth() / 2;
    auto x = row.removeFromLeft(half - 4);
    row.removeFromLeft(8);
    xDestLabel->setBounds(x.removeFromLeft(18));
    xDestCombo->setBounds(x);
    yDestLabel->setBounds(row.removeFromLeft(18));
    yDestCombo->setBounds(row);
    r.removeFromTop(5);
    row = r.removeFromTop(24);
    recordButton->setBounds(row.removeFromLeft(62));
    row.removeFromLeft(3);
    playButton->setBounds(row.removeFromLeft(48));
    row.removeFromLeft(3);
    clearButton->setBounds(row.removeFromLeft(52));
    row.removeFromLeft(8);
    springToggle->setBounds(row.removeFromRight(76));
    row.removeFromRight(6);
    loopSpeed->setBounds(row);
    if (springToCenter)
    {
        r.removeFromTop(5);
        row = r.removeFromTop(20);
        speedLabel->setBounds(row.removeFromLeft(96));
        speedSlider->setBounds(row);
    }
    r.removeFromTop(7);
    padArea = r.toFloat();
}

void XYPadComponent::paint(juce::Graphics& g)
{
    ui::drawForgedPlate(g, getLocalBounds().toFloat().reduced(0.5f), 6.f, false);
    if (padArea.isEmpty()) return;
    ui::drawWell(g, padArea);

    const auto well = padArea.reduced(1.f);
    for (int i = 1; i < 4; ++i)
    {
        g.setColour(ui::line().withAlpha(i == 2 ? 1.f : 0.5f));
        g.drawVerticalLine((int) (well.getX() + well.getWidth() * (float) i / 4.f), well.getY(), well.getBottom());
        g.drawHorizontalLine((int) (well.getY() + well.getHeight() * (float) i / 4.f), well.getX(), well.getRight());
    }
    const juce::Point<float> at { padArea.getX() + puckX * padArea.getWidth(), padArea.getBottom() - puckY * padArea.getHeight() };
    g.setColour(ui::accent().withAlpha(isDragging ? 0.7f : 0.4f));
    g.drawVerticalLine((int) at.x, well.getY(), well.getBottom());
    g.drawHorizontalLine((int) at.y, well.getX(), well.getRight());

    // What each direction does, with its value
    const auto percent = [](float v) { return "   " + juce::String(juce::roundToInt(v * 100.f)) + "%"; };
    auto text = padArea.reduced(8.f, 6.f);
    g.setFont(uiFont(11.f));
    g.setColour(ui::dim());
    g.drawText(xDestCombo->getText() + percent(puckX), text, juce::Justification::bottomRight);
    g.drawText(yDestCombo->getText() + percent(puckY), text, juce::Justification::topLeft);
    const auto& recorder = proc.getXYLooper(loopIndex);
    if (recorder.recording.load() || recorder.playing.load() || recordButton->getToggleState())
    {
        g.setColour(recorder.playing.load() ? ui::accentHot() : juce::Colour(0xFFC25A50));
        g.drawText(recorder.playing.load() ? "Loop " + juce::String(recorder.size() / 30.0, 1) + " s"
                   : recorder.recording.load() ? "Recording " + juce::String(recorder.size() / 30.0, 1) + " s" : juce::String("Press and move to record"),
                   text, juce::Justification::topRight);
    }
    ui::drawHandle(g, at, isDragging, ui::accentHot());
    g.setColour(ui::accentHot().withAlpha(0.6f));
    g.drawEllipse(juce::Rectangle<float>(18.f, 18.f).withCentre(at), 1.2f);
}

void XYPadComponent::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown() && padArea.contains(e.position))
    {
        proc.getXYLooper(loopIndex).playing.store(false);
        isDragging = true;
        move.reset();
        auto& params = proc.getAPVTS();
        move = std::make_unique<ui::GraphMove>(std::initializer_list<juce::AudioProcessorParameter*> {
            params.getParameter(getParamIdFromChoice(xDestCombo->getSelectedId())), params.getParameter(getParamIdFromChoice(yDestCombo->getSelectedId())) });
        updateFromMouse(e);
        if (recordButton->getToggleState()) proc.getXYLooper(loopIndex).start(puckX, puckY);
        repaint();
    }
}

void XYPadComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (isDragging)
    {
        updateFromMouse(e);
        repaint();
    }
}

void XYPadComponent::mouseUp(const juce::MouseEvent& /*e*/)
{
    if (isDragging)
    {
        auto& recorder = proc.getXYLooper(loopIndex);
        if (recorder.recording.load()) { recorder.append(puckX, puckY); recorder.finish(); }
        isDragging = false;
        if (springToCenter && !recorder.playing.load())
        {
            if (speedSlider != nullptr && speedSlider->getValue() >= 0.98)
            {
                puckX = 0.5f;
                puckY = 0.5f;
                applyPuckToParams();
            }
        }
        if (! springToCenter || recorder.playing.load())
            move.reset(); // with the spring, the move ends when the point is back
        repaint();
    }
}

void XYPadComponent::updateFromMouse(const juce::MouseEvent& e)
{
    if (padArea.getWidth() <= 0.f || padArea.getHeight() <= 0.f) return;

    puckX = juce::jlimit(0.0f, 1.0f, (e.position.x - padArea.getX()) / padArea.getWidth());
    puckY = juce::jlimit(0.0f, 1.0f, (padArea.getBottom() - e.position.y) / padArea.getHeight());

    applyPuckToParams();
}

void XYPadComponent::applyPuckToParams()
{
    auto setParamNormalized = [this](const juce::String& paramId, float normVal)
    {
        if (paramId.isEmpty()) return;
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(proc.getAPVTS().getParameter(paramId)))
            p->setValueNotifyingHost(normVal);
        for (auto& aux : proc.getAuxManager().auxParams)
        {
            if (paramId == "revsize" && (aux.fxType == AUX_FX_REVERB || aux.fxType == AUX_FX_PLATE || aux.fxType == AUX_FX_SPRING || aux.fxType == AUX_FX_GATED_VERB)) aux.p1 = normVal;
            if (paramId == "dlytime" && (aux.fxType == AUX_FX_DELAY || aux.fxType == AUX_FX_PINGPONG)) aux.p1 = normVal;
        }
    };

    setParamNormalized(getParamIdFromChoice(xDestCombo->getSelectedId()), puckX);
    setParamNormalized(getParamIdFromChoice(yDestCombo->getSelectedId()), puckY);
}

void XYPadComponent::syncPuckFromParams()
{
    if (isDragging) return;

    auto getParamNormalized = [this](const juce::String& paramId) -> float
    {
        if (paramId.isEmpty()) return 0.5f;
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(proc.getAPVTS().getParameter(paramId)))
            return p->getValue();
        return 0.5f;
    };

    float curX = getParamNormalized(getParamIdFromChoice(xDestCombo->getSelectedId()));
    float curY = getParamNormalized(getParamIdFromChoice(yDestCombo->getSelectedId()));

    if (std::abs(curX - puckX) > 0.002f || std::abs(curY - puckY) > 0.002f)
    {
        puckX = curX;
        puckY = curY;
        repaint();
    }
}

void XYPadComponent::timerCallback()
{
    auto& recorder = proc.getXYLooper(loopIndex);
    recordButton->setButtonText(recorder.recording.load() ? "REC..." : "RECORD");
    playButton->setButtonText(recorder.playing.load() ? "STOP" : "PLAY");
    playButton->setEnabled(recorder.size() > 1);
    if (recorder.playing.load())
    {
        puckX = recorder.x.load(); puckY = recorder.y.load();
        repaint();
        return;
    }
    if (recorder.recording.load()) recorder.append(puckX, puckY);
    if (! isDragging && springToCenter)
    {
        const float dx = 0.5f - puckX;
        const float dy = 0.5f - puckY;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > 0.0005f)
        {
            const float factor = speedSlider != nullptr ? (float) speedSlider->getValue() : 0.20f;
            if (factor >= 0.95f || dist < 0.002f)
            {
                puckX = 0.5f;
                puckY = 0.5f;
            }
            else
            {
                puckX += dx * factor;
                puckY += dy * factor;
            }
            applyPuckToParams();
            repaint();
            return;
        }
    }

    if (recorder.recording.load())
    {
        repaint();
        return;
    }
    if (! isDragging)
        move.reset();
    syncPuckFromParams();
}

// ===========================================================================
// PerformancePage Implementation
// ===========================================================================
PerformancePage::PerformancePage(Forge64Processor& processor, ModRingKnob::Services& svcs)
    : proc(processor), services(svcs)
{
    pageTitle = ui::makeLabel("MACROS", 11.f, ui::accent());
    pageTitle->setFont(uiFont(11.f, true));
    pageTitle->setBorderSize({});
    addAndMakeVisible(pageTitle.get());

    resetMacrosBtn = std::make_unique<juce::TextButton>("RESET");
    ui::styleButton(*resetMacrosBtn);
    resetMacrosBtn->setTooltip("Reset all 8 macros to default 50%");
    resetMacrosBtn->onClick = [this]
    {
        for (int i = 0; i < kNumMacros; ++i)
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(proc.getAPVTS().getParameter("m" + juce::String(i))))
            {
                const ui::GraphMove one { p };
                p->setValueNotifyingHost(0.5f);
            }
        }
    };
    addAndMakeVisible(resetMacrosBtn.get());

    randomMacrosBtn = std::make_unique<juce::TextButton>("RANDOM");
    ui::styleButton(*randomMacrosBtn);
    randomMacrosBtn->setTooltip("Generate random creative macro settings");
    randomMacrosBtn->onClick = [this]
    {
        juce::Random rnd;
        for (int i = 0; i < kNumMacros; ++i)
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(proc.getAPVTS().getParameter("m" + juce::String(i))))
            {
                const ui::GraphMove one { p };
                p->setValueNotifyingHost(rnd.nextFloat() * 0.8f + 0.1f);
            }
        }
    };
    addAndMakeVisible(randomMacrosBtn.get());

    // 8 Macro Dials
    for (int i = 0; i < kNumMacros; ++i)
    {
        auto& slot = macroSlots[(size_t) i];
        slot.knob = std::make_unique<ModRingKnob>("m" + juce::String(i), " ", services); // its name is the label below, which can be edited
        slot.knob->setTitle("Macro " + juce::String(i + 1));
        slot.knob->setHelp("Moves everything that this macro is connected to (tab MACRO of the modulation panel). Double-click its name to change it.");
        slot.nameEdit = std::make_unique<juce::Label>("", macroName(i));
        slot.nameEdit->setFont(uiFont(11.f, true));
        slot.nameEdit->setBorderSize({});
        slot.nameEdit->setMinimumHorizontalScale(0.7f);
        slot.nameEdit->setJustificationType(juce::Justification::centred);
        slot.nameEdit->setEditable(false, true);
        slot.nameEdit->setTooltip("Double-click to rename this macro. The name is saved with the project and the kit.");
        slot.nameEdit->onTextChange = [this, i]
        {
            const auto text = macroSlots[(size_t) i].nameEdit->getText().trim();
            proc.mods().sourceState(slotMacro(i)).setProperty("label", text == "Macro " + juce::String(i + 1) ? juce::String() : text, nullptr);
            macroSlots[(size_t) i].nameEdit->setText(macroName(i), juce::dontSendNotification);
        };
        if (auto* par = dynamic_cast<juce::RangedAudioParameter*>(proc.getAPVTS().getParameter("m" + juce::String(i))))
            slot.attachment = std::make_unique<juce::SliderParameterAttachment>(*par, *slot.knob, nullptr);
        addAndMakeVisible(slot.knob.get());
        addAndMakeVisible(slot.nameEdit.get());
    }

    // Dual XY Expression Pads
    xyPadA = std::make_unique<XYPadComponent>(proc, "PAD A", 0, 1);
    addAndMakeVisible(xyPadA.get());

    xyPadB = std::make_unique<XYPadComponent>(proc, "PAD B", 2, 3);
    addAndMakeVisible(xyPadB.get());
    startTimerHz(30);

}

juce::String PerformancePage::macroName(int i) const
{
    const auto own = proc.mods().sourceState(slotMacro(i)).getProperty("label", "").toString();
    return own.isNotEmpty() ? own : "Macro " + juce::String(i + 1);
}

void PerformancePage::paint(juce::Graphics& g)
{
    g.fillAll(ui::bg());
    ui::drawForgedPlate(g, macroCard.toFloat(), 6.f);
}

void PerformancePage::timerCallback()
{
    for (int k = 0; k < kNumMacros; ++k)
    {
        if (const auto name = macroName(k); ! macroSlots[(size_t) k].nameEdit->isBeingEdited() && name != macroSlots[(size_t) k].nameEdit->getText())
            macroSlots[(size_t) k].nameEdit->setText(name, juce::dontSendNotification);
        const float motion = proc.performanceValue(k);
        auto* parameter = proc.getAPVTS().getParameter("m" + juce::String(k));
        macroSlots[(size_t)k].knob->setValue(motion >= 0.f ? motion : parameter->getValue(), juce::dontSendNotification);
    }
}

void PerformancePage::resized()
{
    auto r = getLocalBounds().reduced(8, 7);
    macroCard = r.removeFromTop(132);
    r.removeFromTop(7);
    auto card = macroCard.reduced(10, 7);
    auto head = card.removeFromTop(20);
    randomMacrosBtn->setBounds(head.removeFromRight(66));
    head.removeFromRight(4);
    resetMacrosBtn->setBounds(head.removeFromRight(56));
    pageTitle->setBounds(head);
    for (int i = 0; i < kNumMacros; ++i)
    {
        auto cell = card.withX(card.getX() + card.getWidth() * i / kNumMacros).withWidth(card.getWidth() / kNumMacros);
        macroSlots[(size_t) i].knob->setBounds(cell.reduced(8, 0));
        macroSlots[(size_t) i].nameEdit->setBounds(cell.getX(), cell.getBottom() - 28, cell.getWidth(), 15);
    }
    xyPadA->setBounds(r.removeFromLeft((r.getWidth() - 7) / 2));
    r.removeFromLeft(7);
    xyPadB->setBounds(r);
}

} // namespace f64
