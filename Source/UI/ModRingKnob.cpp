#include "ModRingKnob.h"
#include "../Engine/MidiLearn.h"
#include "../Engine/ValueText.h"

namespace f64 {

ModRingKnob::ModRingKnob(juce::StringRef destId, juce::StringRef labelText,
                         Services& svcs, bool chipMode)
    : dest(destId), label(labelText), services(svcs), chip(chipMode)
{
    services.registerKnob(this);
    setSliderStyle(juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    if (chip)
        setRange(0.0, 1.0, 0.01);
    setHelp({});
}

ModRingKnob::~ModRingKnob()
{
    stopTimer();
    services.unregisterKnob(this);
}

void ModRingKnob::setLabel(juce::StringRef newLabel)
{
    label = newLabel;
    setInterceptsMouseClicks(label.isNotEmpty(), true);
    setTitle(label);
    repaint();
}

void ModRingKnob::setHelp(const juce::String& text)
{
    if (dest.isEmpty())
    {
        setTooltip((text.isEmpty() ? juce::String() : text + "\n\n")
                   + "Drag to turn, with Shift for fine steps. Click the value to type it. Double-click for the default.");
        return;
    }
    setTooltip((text.isEmpty() ? juce::String() : text + "\n\n")
               + "Drag to turn, with Shift for fine steps. Click the value to type it. Double-click for the default. "
                 "Right-click for MIDI learn and modulations. Drop a modulation source here to move it.");
}

float ModRingKnob::labelHeight() const { return compact() ? 14.f : 27.f; }

juce::Rectangle<float> ModRingKnob::valueArea() const
{
    auto r = getLocalBounds().toFloat();
    return compact() ? r.removeFromBottom(14.f) : r.removeFromBottom(13.f);
}

juce::String ModRingKnob::shownText() { return getTextFromValue(getValue()); }

void ModRingKnob::refreshModulation()
{
    if (chip || ! isShowing())
        return;
    float sum = 0.f;
    if (auto* m = services.matrix())
        for (const auto& ring : m->ringsFor(dest))
            sum += 1.f + ring.amount * (1.f + ModMatrix::shapeCurve(ring.now, ring.curve));
    const bool learning = services.midiLearn() != nullptr && services.midiLearn()->isParamLearning(dest);
    if (learning || std::abs(sum - shownModulation) > 0.002f)
    {
        shownModulation = learning ? -1.f : sum;
        repaint();
    }
}

void ModRingKnob::typeValue()
{
    if (chip || ! isEnabled() || typing != nullptr)
        return;
    typing = std::make_shared<juce::TextEditor>();
    typing->setFont(uiFont(11.f));
    typing->setJustification(juce::Justification::centred);
    typing->setIndents(2, 0);
    typing->setBorder({});
    typing->setText(shownText(), false);
    addAndMakeVisible(*typing);
    typing->setBounds(valueArea().expanded(0.f, 1.5f).toNearestInt().constrainedWithin(getLocalBounds()));
    typing->selectAll();
    typing->onReturnKey = [this] { finishTyping(true); };
    typing->onEscapeKey = [this] { finishTyping(false); };
    typing->onFocusLost = [this] { finishTyping(true); };
    if (typing->isShowing())
        typing->grabKeyboardFocus();
}

void ModRingKnob::finishTyping(bool use)
{
    if (typing == nullptr)
        return;
    gesture.reset();
    auto box = std::move(typing);
    typing = nullptr;
    const auto text = box->getText().trim();
    if (use && text.isNotEmpty() && text != shownText())
    {
        const std::function<juce::String(double)> textAt = [this](double at) { return getTextFromValue(proportionOfLengthToValue(at)); };
        double at = ValueText::positionOfName(text, textAt);
        if (at < 0.0 && text.containsAnyOf("0123456789"))
            at = ValueText::positionOf(text, textAt);
        if (at >= 0.0)
        {
            const juce::Slider::ScopedDragNotification drag(*this);
            setValue(proportionOfLengthToValue(at), juce::sendNotificationSync);
        }
    }
    box->setVisible(false);
    juce::MessageManager::callAsync([box] {}); // it may be the one that is calling us, so let it go later
    repaint();
}

void ModRingKnob::paint(juce::Graphics& g)
{
    using namespace ui;
    auto rc = getLocalBounds().toFloat();

    if (chip)
    {
        const float knobSize = juce::jmin(rc.getWidth(), rc.getHeight()) - 2.f;
        auto kr = rc.withSizeKeepingCentre(knobSize, knobSize);
        g.setGradientFill(juce::ColourGradient(panelHi().brighter(0.15f), kr.getX(), kr.getY(),
                                               juce::Colour(0xFF16100E), kr.getX(), kr.getBottom(), false));
        g.fillEllipse(kr.reduced(2.f));
        g.setColour(isDragOver ? accent() : line().brighter(0.2f));
        g.drawEllipse(kr.reduced(2.f), isDragOver ? 2.5f : 1.f);
        g.setFont(uiFont(8.5f, true));
        g.setColour(isDragOver ? accentHot() : txt());
        g.drawText(label, kr, juce::Justification::centred);
        return;
    }

    if (label.isEmpty())
        return;

    const float labelH = labelHeight();
    auto knobArea = rc.withTrimmedBottom(labelH);
    const float size = juce::jmax(4.f, juce::jmin(knobArea.getWidth(), knobArea.getHeight(), 58.f) - 4.f);
    const auto kr = knobArea.withSizeKeepingCentre(size, size);
    const float radius = size * 0.5f;
    const auto centre = kr.getCentre();
    const bool hot = isMouseOverOrDragging(true) || isDragOver;
    const float strength = ! isEnabled() ? 0.35f : (faint && ! hot ? 0.5f : 1.f);

    const float startAng = -juce::MathConstants<float>::pi * 0.75f;
    const auto ang = [&](float norm) { return startAng * (1.f - 2.f * juce::jlimit(0.f, 1.f, norm)); };
    const auto arc = [&](float r, float from, float to, float width, juce::Colour c)
    {
        if (std::abs(to - from) < 0.004f)
            return;
        juce::Path p;
        p.addCentredArc(centre.x, centre.y, r, r, 0.f, ang(juce::jmin(from, to)), ang(juce::jmax(from, to)), true);
        g.setColour(c.withMultipliedAlpha(strength));
        g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    const float v01 = (float) valueToProportionOfLength(getValue());
    const bool twoSided = getMinimum() < -0.01 && getMaximum() > 0.01;
    const float thin = juce::jlimit(2.f, 3.f, radius * 0.13f);

    // Track, then the value (two-sided ones grow from their middle)
    arc(radius - 1.5f, 0.f, 1.f, thin, well().interpolatedWith(steel(), 0.35f));
    arc(radius - 1.5f, twoSided ? (float) valueToProportionOfLength(0.0) : 0.f, v01, thin, accent());

    // Modulation: how far each source reaches (faint) and where it is now (bright)
    const float capR = radius - thin - 4.f;
    bool modulated = false;
    float offset = 0.f;
    if (auto* m = services.matrix())
    {
        float ringR = radius - 1.5f - thin * 0.5f - 2.f;
        for (const auto& ring : m->ringsFor(dest))
        {
            if (std::abs(ring.amount) < 0.005f)
                continue;
            modulated = true;
            const float sweep = ring.amount * ModMatrix::shapeCurve(ring.now, ring.curve);
            offset += sweep;
            if (ringR < capR - 6.f)
                continue;
            const auto c = slotColour(ring.slot);
            arc(ringR, v01 - (ring.now < 0.f ? std::abs(ring.amount) : 0.f), v01 + ring.amount, 1.6f, c.withAlpha(0.28f));
            arc(ringR, v01, juce::jlimit(0.f, 1.f, v01 + sweep), 2.f, c);
            ringR -= 2.4f;
        }
    }

    // Cap and pointer
    g.setColour((isDragOver ? activeFill() : panelHi().brighter(hot ? 0.14f : 0.05f)).withMultipliedAlpha(strength));
    g.fillEllipse(juce::Rectangle<float>(capR * 2.f, capR * 2.f).withCentre(centre));
    g.setColour((isDragOver ? accent() : line().brighter(0.25f)).withMultipliedAlpha(strength));
    g.drawEllipse(juce::Rectangle<float>(capR * 2.f, capR * 2.f).withCentre(centre), 1.f);
    const auto at = [&](float norm, float r) { return juce::Point<float>(centre.x + std::sin(ang(norm)) * r, centre.y - std::cos(ang(norm)) * r); };
    g.setColour(accentHot().withMultipliedAlpha(strength));
    g.drawLine({ at(v01, capR * 0.35f), at(v01, capR - 1.f) }, 2.f);
    if (modulated)
        g.fillEllipse(juce::Rectangle<float>(4.5f, 4.5f).withCentre(at(v01 + offset, radius - 1.5f)));

    // Name and value. A small knob shows its value in place of the name while it is touched.
    auto text = rc.removeFromBottom(labelH);
    const auto name = [&](juce::Rectangle<float> r)
    {
        g.setFont(uiFont(10.f, true));
        g.setColour(txt().withMultipliedAlpha(0.82f * strength));
        g.drawFittedText(label, r.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    };
    const auto value = [&](juce::Rectangle<float> r)
    {
        if (typing != nullptr)
            return;
        g.setFont(uiFont(10.5f));
        g.setColour((hot ? accentHot() : dim()).withMultipliedAlpha(strength));
        g.drawFittedText(shownText(), r.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    };
    if (compact())
        hot ? value(text) : name(text);
    else
    {
        name(text.removeFromTop(14.f));
        value(text);
    }

    if (auto* learn = services.midiLearn())
    {
        if (learn->isParamLearning(dest))
        {
            const float pulse = 0.5f + 0.5f * std::sin((float) juce::Time::getMillisecondCounter() * 0.009f);
            g.setColour(accentHot().withAlpha(0.35f + 0.55f * pulse));
            g.drawEllipse(kr.expanded(1.f), 2.f);
        }
        else if (learn->getBoundCC(dest) >= 0)
        {
            g.setColour(accentHot());
            g.fillEllipse(kr.getRight() - 3.f, kr.getY(), 4.f, 4.f);
        }
    }
}

void ModRingKnob::mouseDown(const juce::MouseEvent& e)
{
    if (! chip && dest.isNotEmpty() && e.mods.isLeftButtonDown())
        if (auto* learn = services.midiLearn(); learn != nullptr && learn->currentLearningTarget() == "ANY")
            learn->startLearning(dest);
    if (chip)
    {
        if (e.mods.isLeftButtonDown())
            showConnMenu();
        return;
    }
    stopTimer();
    gesture.reset();
    moved = false;
    lastDragX = e.position.x;
    lastDragY = e.position.y;
    dragPosition = valueToProportionOfLength(getValue());
}

void ModRingKnob::mouseDrag(const juce::MouseEvent& e)
{
    if (chip || ! isEnabled() || e.mods.isPopupMenu())
        return;
    if (gesture == nullptr)
    {
        if (e.getDistanceFromDragStart() < 2)
            return;
        gesture = std::make_unique<juce::Slider::ScopedDragNotification>(*this);
        moved = true;
    }
    const double by = (lastDragY - e.position.y) + (e.position.x - lastDragX);
    lastDragX = e.position.x;
    lastDragY = e.position.y;
    dragPosition = juce::jlimit(0.0, 1.0, dragPosition + by * (e.mods.isShiftDown() ? 0.0005 : 0.005));
    setValue(proportionOfLengthToValue(dragPosition), juce::sendNotificationSync);
}

void ModRingKnob::mouseUp(const juce::MouseEvent& e)
{
    if (chip)
        return;
    if (e.mods.isPopupMenu())
    {
        showConnMenu();
        return;
    }
    gesture.reset();
    if (! moved && e.getNumberOfClicks() == 1 && valueArea().contains(e.position))
        typeValue();
    repaint();
}

void ModRingKnob::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (chip || ! isEnabled() || valueArea().contains(e.position))
        return;
    const juce::Slider::ScopedDragNotification drag(*this);
    setValue(getDefaultValue(), juce::sendNotificationSync);
}

void ModRingKnob::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (chip || ! isEnabled() || ! isScrollWheelEnabled())
        return;
    if (auto* learn = services.midiLearn(); dest.isNotEmpty() && learn != nullptr && learn->currentLearningTarget() == "ANY")
        learn->startLearning(dest);

    const double delta = (std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : -wheel.deltaX) * (wheel.isReversed ? -1.0 : 1.0);
    if (std::abs(delta) < 0.00001)
        return;
    if (gesture == nullptr)
    {
        gesture = std::make_unique<juce::Slider::ScopedDragNotification>(*this);
        dragPosition = valueToProportionOfLength(getValue());
    }
    startTimer(350);
    dragPosition = juce::jlimit(0.0, 1.0, dragPosition + delta * (e.mods.isShiftDown() ? 0.02 : 0.15));
    const double before = getValue();
    setValue(proportionOfLengthToValue(dragPosition), juce::sendNotificationSync);
    if (getInterval() > 0.0 && juce::approximatelyEqual(getValue(), before) && getInterval() / (getMaximum() - getMinimum()) > 0.02)
    {
        setValue(before + (delta > 0.0 ? getInterval() : -getInterval()), juce::sendNotificationSync); // coarse steps: one per click
        dragPosition = valueToProportionOfLength(getValue());
    }
}

void ModRingKnob::timerCallback()
{
    stopTimer();
    gesture.reset();
}

void ModRingKnob::showConnMenu()
{
    juce::PopupMenu menu;

    auto* ml = dest.isNotEmpty() ? services.midiLearn() : nullptr;
    if (ml != nullptr)
    {
        const int boundCC = ml->getBoundCC(dest);
        if (boundCC >= 0)
        {
            menu.addItem(10, "MIDI Unlearn (Currently CC " + juce::String(boundCC) + ")");
            menu.addItem(11, "Re-learn MIDI CC...");
        }
        else
        {
            menu.addItem(11, "MIDI Learn (Move hardware knob/fader)");
        }
        menu.addSeparator();
    }

    menu.addItem(13, "Type a Value... (" + shownText() + ")");
    menu.addItem(12, "Reset to Default (" + getTextFromValue(getDefaultValue()) + ")");

    auto* m = dest.isNotEmpty() ? services.matrix() : nullptr;
    if (m != nullptr)
    {
        const auto rings = m->ringsFor(dest);
        if (! rings.empty())
        {
            menu.addSeparator();
            juce::PopupMenu modMenu;
            int itemId = 100;
            for (const auto& r : rings)
            {
                modMenu.addItem(itemId++, "Remove: " + slotName(r.slot)
                    + " (" + juce::String((int) std::round(r.amount * 100.f)) + "%)", true, false);
            }
            menu.addSubMenu("Modulations (" + juce::String((int) rings.size()) + ")", modMenu);
        }
    }

    juce::Component::SafePointer<ModRingKnob> safe(this);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                       [safe, m, ml](int result)
    {
        if (safe == nullptr)
            return;
        if (result == 10 && ml != nullptr)
        {
            ml->unbind(safe->dest);
            safe->repaint();
        }
        else if (result == 11 && ml != nullptr)
        {
            ml->startLearning(safe->dest);
            safe->repaint();
        }
        else if (result == 12)
        {
            const juce::Slider::ScopedDragNotification drag(*safe);
            safe->setValue(safe->getDefaultValue(), juce::sendNotificationSync);
        }
        else if (result == 13)
            safe->typeValue();
        else if (result >= 100 && m != nullptr)
        {
            const int idx = result - 100;
            const auto rr = m->ringsFor(safe->dest);
            if (idx < (int) rr.size())
                m->removeConnection(rr[(size_t) idx].id);
        }
    });
}

bool ModRingKnob::isInterestedInDragSource(const SourceDetails& details)
{
    return dest.isNotEmpty() && details.description.toString().startsWith("f64mod:");
}

void ModRingKnob::itemDropped(const SourceDetails& details)
{
    isDragOver = false;
    repaint();
    const int slot = details.description.toString()
                         .fromFirstOccurrenceOf("f64mod:", false, false)
                         .getIntValue();
    services.connectFromDrag(slot, dest);
}

} // namespace f64
