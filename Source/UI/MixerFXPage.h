#pragma once
#include <JuceHeader.h>
#include "../Engine/AuxBusManager.h"
#include "ModRingKnob.h"
#include "UICommon.h"
#include <memory>
#include <vector>
#include <array>
#include <functional>

namespace f64 {

class Forge64Processor;

// ---------------------------------------------------------------------------
// Real-time 4-Band Master EQ Graphical Frequency Visualizer
// ---------------------------------------------------------------------------
class MasterEQGraphView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MasterEQGraphView(Forge64Processor& processor);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void(int band, float newGain)> onBandGainChanged;
    std::function<void(int band, float frequency)> onBandFrequencyChanged;
    std::function<void(int band, float q)> onBandQChanged;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void refresh(); // repaints only when the curve moved

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(8.f); }
    float xOf(float frequency) const { return plot().getX() + std::log10(frequency / 20.f) / 3.f * plot().getWidth(); }
    float yOf(float gain) const { return plot().getCentreY() - gain / 15.f * plot().getHeight() * 0.44f; }
    int bandAt(juce::Point<float> p) const;
    void setBand(int band, float frequency, float gain);

    Forge64Processor& proc;
    int activeBand = -1, hoverBand = -1;
    float shown = -1.f;
};

// ---------------------------------------------------------------------------
// The master compressor's curve, the level that is playing, and the gain reduction
// ---------------------------------------------------------------------------
class CompGRMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CompGRMeter(Forge64Processor& processor);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void refresh();
    std::function<void()> onChanged; // the curve was dragged

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(8.f, 7.f).withTrimmedBottom(20.f); }
    float xOf(float db) const { return plot().getX() + (db + 40.f) / 40.f * plot().getWidth(); }
    float yOf(float db) const { return plot().getBottom() - (db + 40.f) / 40.f * plot().getHeight(); }
    Forge64Processor& proc;
    int dragging = 0; // 1 threshold, 2 ratio
    float shown = -1.f;
};

// ---------------------------------------------------------------------------
// Output level left and right, with clip lights
// ---------------------------------------------------------------------------
class MasterPeakMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MasterPeakMeter(Forge64Processor& processor);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent&) override { clipHoldL = clipHoldR = 0; highest = 0.f; repaint(); }
    void refresh();

private:
    Forge64Processor& proc;
    int clipHoldL = 0;
    int clipHoldR = 0;
    float shownL = 0.f, shownR = 0.f, highest = 0.f;
};

// ---------------------------------------------------------------------------
// Main Mixer & FX Page
// ---------------------------------------------------------------------------
class MixerFXPage : public juce::Component, private juce::Timer
{
public:
    MixerFXPage(Forge64Processor& processor, ModRingKnob::Services& services);
    ~MixerFXPage() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class AuxStrip : public juce::Component
    {
    public:
        AuxStrip(MixerFXPage& owner, int auxIndex);
        void resized() override;
        void paint(juce::Graphics& g) override;
        void updateLabels(int fxType);
        void refresh();
        juce::Rectangle<int> meterArea() const { return { getWidth() - 13, 58, 5, getHeight() - 68 }; }
        float shownLevel = 0.f;

        MixerFXPage& page;
        const int idx;

        std::unique_ptr<juce::ToggleButton> enableBtn;
        std::unique_ptr<juce::ComboBox> fxCombo, delayModeCombo;

        std::unique_ptr<ModRingKnob> p1Knob, p2Knob, p3Knob, p4Knob;
        std::unique_ptr<ModRingKnob> returnKnob, panKnob;
    };

    void timerCallback() override;

    Forge64Processor& proc;
    ModRingKnob::Services& svcs;

    std::vector<juce::Rectangle<int>> cards;
    void updateFaint();

    std::array<std::unique_ptr<AuxStrip>, 4> auxStrips;

    // Master bus section labels & toggle buttons
    std::unique_ptr<juce::Label> compSectionTitle;
    std::unique_ptr<juce::Label> eqSectionTitle;
    std::unique_ptr<juce::Label> outSectionTitle;

    // VCA Compressor
    std::unique_ptr<juce::ToggleButton> masterCompEnable;
    std::unique_ptr<CompGRMeter> compGRMeter;
    std::unique_ptr<ModRingKnob> compThreshKnob, compRatioKnob, compAtkKnob, compRelKnob, compGainKnob;

    // 4-Band Master EQ
    std::unique_ptr<juce::ToggleButton> masterEqEnable;
    std::unique_ptr<MasterEQGraphView> eqGraph;
    std::unique_ptr<ModRingKnob> eqLowGainKnob, eqLowMidGainKnob, eqHiMidGainKnob, eqHighGainKnob;

    std::array<std::unique_ptr<juce::ComboBox>, 4> eqShapeCombos;
    std::array<std::unique_ptr<ModRingKnob>, 4> eqFreqKnobs, eqQKnobs;
    // Output & Saturation
    std::unique_ptr<ModRingKnob> masterDriveKnob, masterVolKnob, ceilingKnob;
    std::unique_ptr<juce::ToggleButton> limiterEnable;
    std::unique_ptr<juce::ComboBox> driveColourCombo;
    std::unique_ptr<juce::ComboBox> chainOrderCombo;
    std::unique_ptr<MasterPeakMeter> masterPeakMeter;
};

} // namespace f64
