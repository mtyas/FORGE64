#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UI/ForgeLook.h"
#include "UI/ModRingKnob.h"
#include "UI/PadGridView.h"
#include "UI/PadEditor.h"
#include "UI/PresetBar.h"
#include "UI/ModPanel.h"
#include "UI/MixerFXPage.h"
#include "UI/SequencerPage.h"
#include "UI/SequencerDrawer.h"
#include "UI/PerformancePage.h"
#include <array>
#include <vector>

namespace f64 {

class Forge64Editor : public juce::AudioProcessorEditor,
                      public juce::DragAndDropContainer,
                      public ModRingKnob::Services,
                      public PadGridView::Host,
                      private juce::Timer
{
public:
    explicit Forge64Editor(Forge64Processor& p);
    ~Forge64Editor() override;

    void paint(juce::Graphics& g) override { g.fillAll(ui::bg()); }
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    // ModRingKnob::Services
    ModMatrix* matrix() override { return &processor.mods(); }
    void connectFromDrag(int slot, const juce::String& dest) override;
    void registerKnob(ModRingKnob* k) override { knobList.push_back(k); }
    void unregisterKnob(ModRingKnob* k) override;
    MidiLearnManager* midiLearn() override { return &processor.getMidiLearn(); }
    juce::UndoManager* undoManager() override { return &processor.getUndoManager(); }

    // PadGridView::Host
    void padClicked(int globalPad) override;
    void padSelected(int globalPad) override { selectPad(globalPad); }

    enum ActivePage { Page_Grid = 0, Page_PadEdit, Page_MixerFX, Page_Sequencer, Page_Performance };
    void setPage(ActivePage page);

    void setBank(int b);
    void showGrid();
    void browsePresets(bool kits); // on the pads page
    void followPlayedPad(); // the window's timer calls it
    // Everything in the window lives in here and is drawn at one design size, then scaled to the window
    juce::Component& getCanvas() { return canvas; }
    static constexpr int kDesignW = 1200, kDesignH = 800;

private:
    void layoutCanvas();
    void paintCanvas(juce::Graphics& g);
    void selectPad(int globalPad);
    struct Canvas : juce::Component
    {
        explicit Canvas(Forge64Editor& e) : editor(e) {}
        void paint(juce::Graphics& g) override { editor.paintCanvas(g); }
        void resized() override { editor.layoutCanvas(); }
        Forge64Editor& editor;
    };
    void timerCallback() override;
    juce::Rectangle<int> centerBounds() const;
    void layoutCenter();
    void rebuildPadEditor(bool fade = true);
    void showPadsOfBank(int b);
    void refreshAfterUndo();
    void showKitMenu();
    void showBankMenu();
    void showPadMenu();
    void showInfoScreen();
    void doLoadKit();
    void doSaveKitAs();
    void doLoadBank();
    void doSaveBankAs();
    void doLoadPad();
    void doSavePadAs();
    void afterPresetOp(bool ok);
    int activePad() const { return selectedPad >= 0 ? selectedPad : currentBank * kPadsPerBank; }

    Forge64Processor& processor;
    ForgeLook look;       // before every component that uses it
    Canvas canvas { *this };
    std::unique_ptr<juce::TooltipWindow> tips;

    std::unique_ptr<juce::Button> logo;
    std::unique_ptr<juce::Label> tagline;
    std::unique_ptr<juce::Component> infoScreen;
    std::array<std::unique_ptr<juce::TextButton>, kNumBanks> bankBtns;
    std::unique_ptr<juce::TextButton> recordBtn;
    std::unique_ptr<juce::Label> recordStatus;
    std::unique_ptr<juce::Component> recordingFrame;
    void refreshRecordingStatus();
    std::unique_ptr<juce::TextButton> gridNavBtn, editNavBtn, mixerNavBtn, seqNavBtn, performNavBtn;
    std::unique_ptr<juce::Button> undoBtn, redoBtn, midiLearnBtn;
    float toolDividerLeftX = 0.f;
    float toolDividerRightX = 0.f;
    std::unique_ptr<juce::LookAndFeel_V4> pageNavLnF;
    std::unique_ptr<ModRingKnob> masterKnob;
    std::unique_ptr<juce::SliderParameterAttachment> masterAtt;
    std::unique_ptr<juce::TextButton> kitBtn, bankMenuBtn, padMenuBtn;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastKit;

    std::unique_ptr<PadGridView> grid;
    std::unique_ptr<PresetBar> presetBar;
    std::unique_ptr<PadEditor> padEdit;
    std::unique_ptr<MixerFXPage> mixerPage;
    std::unique_ptr<SequencerPage> seqPage;
    std::unique_ptr<PerformancePage> performPage;
    std::unique_ptr<SequencerDrawer> sequencerDrawer;
    std::unique_ptr<ModPanel> modPanel;
    std::vector<ModRingKnob*> knobList;
    juce::ComponentAnimator animator;

    ActivePage currentPage = Page_Grid;
    int currentBank = 0;
    int zoomedPad = -1;
    int selectedPad = -1;
    uint32_t seenMidiPads = 0;
    bool isInitialized = false;
};

} // namespace f64
