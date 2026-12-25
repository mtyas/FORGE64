#pragma once
#include <JuceHeader.h>
#include "UICommon.h"

namespace f64 {

// How every standard control of the window is drawn: flat dark iron, thin seams, one copper accent.
class ForgeLook : public juce::LookAndFeel_V4
{
public:
    ForgeLook()
    {
        using namespace ui;
        setColour(juce::ResizableWindow::backgroundColourId, panel());
        setColour(juce::TextButton::buttonColourId, panelHi());
        setColour(juce::TextButton::buttonOnColourId, activeFill());
        setColour(juce::TextButton::textColourOffId, txt());
        setColour(juce::TextButton::textColourOnId, accentHot());
        setColour(juce::ComboBox::backgroundColourId, panelHi());
        setColour(juce::ComboBox::outlineColourId, line());
        setColour(juce::ComboBox::textColourId, txt());
        setColour(juce::ComboBox::arrowColourId, dim());
        setColour(juce::PopupMenu::backgroundColourId, panel());
        setColour(juce::PopupMenu::textColourId, txt());
        setColour(juce::PopupMenu::headerTextColourId, accent());
        setColour(juce::PopupMenu::highlightedBackgroundColourId, activeFill());
        setColour(juce::PopupMenu::highlightedTextColourId, accentHot());
        setColour(juce::Slider::backgroundColourId, bg());
        setColour(juce::Slider::trackColourId, accent().withMultipliedAlpha(0.75f));
        setColour(juce::Slider::thumbColourId, accentHot());
        setColour(juce::Slider::textBoxTextColourId, txt());
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxHighlightColourId, accent().withAlpha(0.4f));
        setColour(juce::Label::textColourId, txt());
        setColour(juce::TextEditor::backgroundColourId, bg());
        setColour(juce::TextEditor::textColourId, txt());
        setColour(juce::TextEditor::outlineColourId, line());
        setColour(juce::TextEditor::focusedOutlineColourId, accent());
        setColour(juce::TextEditor::highlightColourId, accent().withAlpha(0.4f));
        setColour(juce::TextEditor::highlightedTextColourId, txt());
        setColour(juce::CaretComponent::caretColourId, accentHot());
        setColour(juce::ScrollBar::thumbColourId, steel());
        setColour(juce::ToggleButton::textColourId, txt());
        setColour(juce::ToggleButton::tickColourId, accent());
        setColour(juce::AlertWindow::backgroundColourId, panel());
        setColour(juce::AlertWindow::textColourId, txt());
        setColour(juce::AlertWindow::outlineColourId, line());
        setColour(juce::TooltipWindow::backgroundColourId, panelHi());
        setColour(juce::TooltipWindow::textColourId, txt());
        setColour(juce::TooltipWindow::outlineColourId, line());
    }

    juce::Font getTextButtonFont(juce::TextButton&, int h) override { return uiFont(juce::jlimit(9.5f, 12.f, (float) h * 0.46f), true); }
    juce::Font getComboBoxFont(juce::ComboBox& c) override { return uiFont(juce::jlimit(10.f, 12.5f, (float) c.getHeight() * 0.52f)); }
    juce::Font getPopupMenuFont() override { return uiFont(13.f); }
    juce::Font getAlertWindowTitleFont() override { return uiFont(16.f, true); }
    juce::Font getAlertWindowMessageFont() override { return uiFont(13.f); }
    juce::Font getAlertWindowFont() override { return uiFont(12.5f); }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& colour, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        auto fill = colour;
        if (down) fill = fill.darker(0.25f);
        else if (over && b.isEnabled()) fill = fill.brighter(0.12f);
        g.setColour(fill.withMultipliedAlpha(b.isEnabled() ? 1.f : 0.45f));
        g.fillRoundedRectangle(r, 4.f);
        g.setColour(b.getToggleState() ? ui::accent().withAlpha(0.7f) : ui::line().brighter(over ? 0.35f : 0.08f));
        g.drawRoundedRectangle(r, 4.f, 1.f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont(getTextButtonFont(b, b.getHeight()));
        g.setColour(b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                        .withMultipliedAlpha(b.isEnabled() ? 1.f : 0.45f));
        g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(3, 0), juce::Justification::centred, 1, 0.8f);
    }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        // A small switch: its position tells the state as well as its colour
        const float h = 12.f, w = 22.f;
        auto r = juce::Rectangle<float>(1.f, ((float) b.getHeight() - h) * 0.5f, w, h);
        const bool on = b.getToggleState();
        g.setColour(on ? ui::accent().withMultipliedAlpha(0.85f) : ui::bg());
        g.fillRoundedRectangle(r, h * 0.5f);
        g.setColour(on ? ui::accent() : ui::line().brighter(over ? 0.5f : 0.2f));
        g.drawRoundedRectangle(r, h * 0.5f, 1.f);
        g.setColour(on ? ui::txt() : ui::dim());
        g.fillEllipse((on ? r.getRight() - h : r.getX()) + 2.f, r.getY() + 2.f, h - 4.f, h - 4.f);
        g.setFont(uiFont(juce::jmin(11.5f, (float) b.getHeight() * 0.62f), true));
        g.setColour((on ? ui::txt() : ui::dim()).withMultipliedAlpha(b.isEnabled() ? 1.f : 0.45f));
        g.drawFittedText(b.getButtonText(), b.getLocalBounds().withTrimmedLeft((int) w + 7), juce::Justification::centredLeft, 1, 0.8f);
    }

    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c) override
    {
        const auto r = juce::Rectangle<int>(w, h).toFloat().reduced(0.5f);
        g.setColour(c.findColour(juce::ComboBox::backgroundColourId).brighter(c.isMouseOver(true) ? 0.08f : 0.f));
        g.fillRoundedRectangle(r, 4.f);
        g.setColour(ui::line().brighter(c.isMouseOver(true) ? 0.35f : 0.08f));
        g.drawRoundedRectangle(r, 4.f, 1.f);
        juce::Path arrow;
        const float x = r.getRight() - 11.f, y = r.getCentreY();
        arrow.startNewSubPath(x - 3.5f, y - 1.75f);
        arrow.lineTo(x, y + 1.75f);
        arrow.lineTo(x + 3.5f, y - 1.75f);
        g.setColour(ui::dim().withAlpha(c.isEnabled() ? 1.f : 0.4f));
        g.strokePath(arrow, juce::PathStrokeType(1.5f));
    }
    void positionComboBoxText(juce::ComboBox& c, juce::Label& l) override
    {
        l.setBounds(4, 0, c.getWidth() - 22, c.getHeight());
        l.setFont(getComboBoxFont(c));
        l.setMinimumHorizontalScale(0.8f);
    }

    int getDefaultScrollbarWidth() override { return 8; }
    bool areScrollbarButtonsVisible() override { return false; }
    void drawScrollbar(juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int w, int h, bool vertical, int pos, int size, bool over, bool down) override
    {
        auto r = vertical ? juce::Rectangle<int>(x, pos, w, size) : juce::Rectangle<int>(pos, y, size, h);
        g.setColour(bar.findColour(juce::ScrollBar::thumbColourId).brighter(over || down ? 0.4f : 0.f));
        g.fillRoundedRectangle(r.toFloat().reduced(2.f), 2.f);
    }

    int getSliderThumbRadius(juce::Slider& s) override { return juce::jmin(6, (s.isHorizontal() ? s.getHeight() : s.getWidth()) / 2); }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float lo, float hi, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, lo, hi, style, s);
            return;
        }
        const float alpha = s.isEnabled() ? 1.f : 0.4f;
        const bool horizontal = style == juce::Slider::LinearHorizontal;
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
        const auto groove = horizontal ? area.withSizeKeepingCentre(area.getWidth(), 3.f) : area.withSizeKeepingCentre(3.f, area.getHeight());
        g.setColour(ui::bg().interpolatedWith(ui::steel(), 0.45f).withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(groove, 1.5f);

        // Two-sided values grow from their middle
        const double zero = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 ? 0.0 : s.getMinimum();
        const float from = (float) s.getPositionOfValue(zero);
        g.setColour(s.findColour(juce::Slider::trackColourId).withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(horizontal ? groove.withLeft(juce::jmin(from, pos)).withRight(juce::jmax(from, pos))
                                          : groove.withTop(juce::jmin(from, pos)).withBottom(juce::jmax(from, pos)), 1.5f);
        const float r = s.isMouseOverOrDragging() ? 5.5f : 4.5f;
        const auto at = horizontal ? juce::Point<float>(pos, area.getCentreY()) : juce::Point<float>(area.getCentreX(), pos);
        g.setColour(s.findColour(juce::Slider::thumbColourId).withMultipliedAlpha(alpha));
        g.fillEllipse(juce::Rectangle<float>(r * 2.f, r * 2.f).withCentre(at));
    }
    juce::Label* createSliderTextBox(juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox(s);
        l->setFont(uiFont(11.f));
        l->setMinimumHorizontalScale(0.75f);
        return l;
    }

    void drawPopupMenuBackground(juce::Graphics& g, int w, int h) override
    {
        g.fillAll(ui::panel());
        g.setColour(ui::line().brighter(0.2f));
        g.drawRect(0, 0, w, h);
    }

    juce::Rectangle<int> getTooltipBounds(const juce::String& text, juce::Point<int> at, juce::Rectangle<int> area) override
    {
        const auto t = layoutTip(text);
        const int w = (int) t.getWidth() + 18, h = (int) t.getHeight() + 12;
        return juce::Rectangle<int>(at.x > area.getCentreX() ? at.x - w - 10 : at.x + 14,
                                    at.y > area.getCentreY() ? at.y - h - 8 : at.y + 18, w, h).constrainedWithin(area);
    }
    void drawTooltip(juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.fillAll(ui::panelHi());
        g.setColour(ui::line().brighter(0.4f));
        g.drawRect(0, 0, w, h);
        layoutTip(text).draw(g, juce::Rectangle<int>(w, h).toFloat().reduced(9.f, 6.f));
    }

private:
    static juce::TextLayout layoutTip(const juce::String& text)
    {
        juce::AttributedString s;
        s.append(text, uiFont(12.5f), ui::txt());
        juce::TextLayout l;
        l.createLayoutWithBalancedLineLengths(s, 300.f);
        return l;
    }
};

} // namespace f64
