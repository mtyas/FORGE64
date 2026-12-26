#pragma once
#include <JuceHeader.h>
#include "../Engine/PadDefs.h"
#include "../Modulation/ModMatrix.h"
#include "UICommon.h"

namespace f64 {

// Rotary knob with live modulation rings: every connection targeting this
// control draws a coloured arc (per source class) showing its current
// contribution, plus a dot for the effective value. Also a drop target for
// modulation source badges ("f64mod:<slot>") - the drag & drop patching UX.
// Without a destId it sets something that is not a parameter: no MIDI learn and no modulations.
// In "chip" mode it renders as a small round drop zone (voice destinations).
class ModRingKnob : public juce::Slider, public juce::DragAndDropTarget, private juce::Timer
{
public:
    struct Services
    {
        virtual ~Services() = default;
        virtual ModMatrix* matrix() = 0;
        virtual void connectFromDrag(int slot, const juce::String& dest) = 0;
        virtual void registerKnob(ModRingKnob* k) = 0;
        virtual void unregisterKnob(ModRingKnob* k) = 0;
        virtual class MidiLearnManager* midiLearn() { return nullptr; }
        virtual juce::UndoManager* undoManager() { return nullptr; }
    };

    ModRingKnob(juce::StringRef destId, juce::StringRef labelText, Services& svcs, bool chipMode = false);
    ~ModRingKnob() override;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    // An empty label: the control has no job here, so it is not drawn and cannot be moved.
    void setLabel(juce::StringRef newLabel);
    // One sentence for the tooltip; the gestures are added to it.
    void setHelp(const juce::String& text);
    // True: this setting has no effect at the moment (its section is off). It stays usable but faint.
    void setFaint(bool f) { if (faint != f) { faint = f; repaint(); } }
    // Called from the window's timer: repaints only when the modulation moved.
    void refreshModulation();
    void typeValue();
    juce::String getLabel() const { return label; }
    double getDefaultValue() const { return getDoubleClickReturnValue(); }

    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDragEnter(const SourceDetails& details) override { isDragOver = true; repaint(); }
    void itemDragExit(const SourceDetails& details) override { isDragOver = false; repaint(); }
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void itemDropped(const SourceDetails& details) override;

    const juce::String dest;

private:
    void showConnMenu();
    void timerCallback() override;
    void finishTyping(bool use);
    juce::Rectangle<float> valueArea() const;
    float labelHeight() const;
    bool compact() const { return getHeight() < 58; }
    juce::String shownText();

    juce::String label;
    Services& services;
    bool chip;
    bool isDragOver = false;
    bool faint = false;
    bool moved = false;
    float lastDragY = 0.f, lastDragX = 0.f;
    double dragPosition = 0.0;
    float shownModulation = 0.f;
    std::unique_ptr<juce::Slider::ScopedDragNotification> gesture; // tells the host and Undo where a move begins and ends
    std::shared_ptr<juce::TextEditor> typing;
};

} // namespace f64
