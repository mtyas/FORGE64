#pragma once
#include <JuceHeader.h>
#include "../Engine/PadDefs.h"

namespace f64::ui {

// ---------------------------------------------------------------------------
// FORGE64 theme: dark iron and ash, with one copper accent
// ---------------------------------------------------------------------------
inline juce::Colour bg()          { return juce::Colour(0xFF151312); } // Deep soot cast-iron anvil
inline juce::Colour panel()       { return juce::Colour(0xFF1D1A19); } // Smoked forged iron plate
inline juce::Colour panelHi()     { return juce::Colour(0xFF2A2624); } // Heavy heated iron slab
inline juce::Colour panelHover()  { return juce::Colour(0xFF383230); } // Scorched bronze / furnace metal
inline juce::Colour accent()      { return juce::Colour(0xFFD58B55); } // Molten hot metal fire orange
inline juce::Colour accentGlow()  { return juce::Colour(0xFFB05A36); } // Incandescent red-orange heat bloom
inline juce::Colour accentHot()   { return juce::Colour(0xFFEBCFA6); } // White-hot furnace crucible core
inline juce::Colour ember()       { return juce::Colour(0xFFB9574B); } // Smoldering crimson coal ember
inline juce::Colour smoke()       { return juce::Colour(0xFF6B625D); } // Atmospheric ash smoke gray
inline juce::Colour steel()       { return juce::Colour(0xFF4A4340); } // Weathered anvil steel
inline juce::Colour txt()         { return juce::Colour(0xFFEDE6DF); } // Hot ash silver-white
inline juce::Colour dim()         { return juce::Colour(0xFFA59A92); } // Smoked slag steel gray
inline juce::Colour line()        { return juce::Colour(0xFF3A3431); } // Charcoal iron seam
inline juce::Colour activeFill()  { return juce::Colour(0xFF4F382B); } // A switched-on button
inline juce::Colour well()        { return juce::Colour(0xFF100E0D); } // The dark ground of graphs and meters

inline void styleButton(juce::TextButton& b)
{
    b.setColour(juce::TextButton::buttonColourId, panelHi());
    b.setColour(juce::TextButton::buttonOnColourId, activeFill());
    b.setColour(juce::TextButton::textColourOffId, txt());
    b.setColour(juce::TextButton::textColourOnId, accentHot());
}

inline void styleToggle(juce::ToggleButton& t)
{
    t.setColour(juce::ToggleButton::tickColourId, accent());
    t.setColour(juce::ToggleButton::textColourId, txt());
}

inline void styleCombo(juce::ComboBox& c)
{
    c.setColour(juce::ComboBox::backgroundColourId, panelHi());
    c.setColour(juce::ComboBox::textColourId, txt());
    c.setColour(juce::ComboBox::arrowColourId, dim());
    c.setColour(juce::ComboBox::outlineColourId, line());
}

inline void styleListBox(juce::ListBox& l)
{
    l.setColour(juce::ListBox::backgroundColourId, panel());
    l.setColour(juce::ListBox::outlineColourId, line());
    l.setColour(juce::ListBox::textColourId, txt());
}

inline std::unique_ptr<juce::Label> makeLabel(const juce::String& text, float size = 13.f,
                                              juce::Colour c = {})
{
    auto l = std::make_unique<juce::Label>();
    l->setText(text, juce::dontSendNotification);
    l->setFont(uiFont(size));
    l->setColour(juce::Label::textColourId, c == juce::Colour() ? txt() : c);
    l->setJustificationType(juce::Justification::centredLeft);
    return l;
}

// Tells the host and Undo that a move on a curve begins and ends, for as long as it lives
class GraphMove
{
public:
    explicit GraphMove(std::initializer_list<juce::AudioProcessorParameter*> ps) : params(ps) { for (auto* p : params) if (p) p->beginChangeGesture(); }
    ~GraphMove() { for (auto* p : params) if (p) p->endChangeGesture(); }
    JUCE_DECLARE_NON_COPYABLE(GraphMove)
private:
    std::vector<juce::AudioProcessorParameter*> params;
};

// The dark ground of a curve
inline void drawWell(juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour(well());
    g.fillRoundedRectangle(r.reduced(0.5f), 4.f);
    g.setColour(line());
    g.drawRoundedRectangle(r.reduced(0.5f), 4.f, 1.f);
}

// A point that can be dragged
inline void drawHandle(juce::Graphics& g, juce::Point<float> at, bool active, juce::Colour c, const juce::String& label = {})
{
    const float r = label.isEmpty() ? 4.5f : 7.f;
    if (active)
    {
        g.setColour(c.withAlpha(0.3f));
        g.fillEllipse(juce::Rectangle<float>(2.f * r + 9.f, 2.f * r + 9.f).withCentre(at));
    }
    g.setColour(c);
    g.fillEllipse(juce::Rectangle<float>(2.f * r, 2.f * r).withCentre(at));
    g.setColour(well());
    if (label.isEmpty())
        g.drawEllipse(juce::Rectangle<float>(2.f * r, 2.f * r).withCentre(at), 1.2f);
    else
    {
        g.setFont(uiFont(10.f, true));
        g.drawText(label, juce::Rectangle<float>(2.f * r, 2.f * r).withCentre(at), juce::Justification::centred);
    }
}

inline juce::String hertzText(float f)
{
    return f >= 999.5f ? juce::String(f * 0.001f, 2) + " kHz" : juce::String(juce::roundToInt(f)) + " Hz";
}

// A flat plate that groups what belongs together
inline void drawForgedPlate(juce::Graphics& g, juce::Rectangle<float> r, float corner = 6.f, bool glowing = false)
{
    r = r.reduced(0.5f);
    g.setColour(panel());
    g.fillRoundedRectangle(r, corner);
    g.setColour(glowing ? accent().withAlpha(0.7f) : line().withAlpha(0.8f));
    g.drawRoundedRectangle(r, corner, 1.f);
}

} // namespace f64::ui
