#pragma once
#include <JuceHeader.h>
#include "../Engine/PadDefs.h"
#include "ModRingKnob.h"
#include "ModPanel.h"
#include "WaveformDisplay.h"
#include "PresetBox.h"
#include "EQGraphView.h"
#include "CompGraphView.h"
#include "VCFGraphView.h"
#include "LuaScriptEditorWindow.h"
#include "../Presets/ModulePresetManager.h"
#include "../Scripting/ModuleScripts.h"
#include <functional>
#include <memory>
#include <vector>

namespace f64 {
class PadShapeView;

class Forge64Processor;

class PadEditor : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    PadEditor(Forge64Processor& p, ModRingKnob::Services& svcs, int globalPad,
              std::function<void()> onBack);
    ~PadEditor() override;

    void resized() override;
    void paint(juce::Graphics& g) override;
    int padIndex() const { return pad; }

    // Audio files dropped anywhere on the page: the pad plays them (several become its layers)
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray& files, int, int) override;
    void paintOverChildren(juce::Graphics& g) override;

    // Step P-Lock Mode
    void enterPLockMode(int trackIdx, int stepIdx);
    void exitPLockMode();
    bool isPLockMode() const { return inPLockMode; }
    int  getPLockTrack() const { return pLockTrack; }
    int  getPLockStep() const { return pLockStep; }

    std::function<void(int newPad)> onPadChanged;
    // Something is open or being typed that must not vanish because another pad is played
    bool isBusy() const;
    // The pad's sound was changed from elsewhere, for example by Undo
    void refreshSound();

private:
    class Content;

    ModRingKnob* makeKnob(const char* base, const char* label);
    ModRingKnob* makeChip(const char* destId, const char* label);
    juce::ComboBox* makeCombo(const char* base, const juce::StringArray& items);
    juce::Label* makeCaption(const char* text);
    void updateModuleControls(int srcType);
    void updateSampleLabel();
    void chooseSample();
    void loadSampleFiles(const juce::Array<juce::File>& files);
    bool fileOver = false;
    void updateIfxLabels(int ifxType);

    void visibilityChanged() override;

    PadParams preLockParams;
    bool hadLocksOnEntry = false;

    void syncModuleSelectionQuiet();
    void setAPVTSParam(const char* base, float v);
    float getAPVTSParam(const char* base) const;

    // Unified Category Presets
    void refreshSounds();
    void loadSound(int id);
    const ModulePresetManager::CategorySoundEntry* soundFor(int id) const;
    void nameAfterSound(const juce::String& name);
    void showSavePresetDialog();
    void saveCurrentSoundPreset(const juce::String& name, const juce::String& category);

    // Detached Lua Editor
    void openScriptEditorWindow();

    // P-Lock Actions
    void saveCurrentParamsAsPLock(bool shouldAudition = false);
    void clearPLocksForStep();
    void triggerAuditionForCurrentStep();
    void auditionOnControlTouch();

    void timerCallback() override;

    Forge64Processor& proc;
    ModRingKnob::Services& svcs;
    int pad;
    std::function<void()> backCb;

    Content* content = nullptr;
    std::unique_ptr<juce::Viewport> viewport;
    std::unique_ptr<LuaScriptEditorWindow> scriptWindow;

    // Header & P-Lock Banner
    juce::TextButton *prevPadBtn = nullptr, *nextPadBtn = nullptr, *playBtn = nullptr, *previewToggleBtn = nullptr, *followBtn = nullptr, *colourBtn = nullptr, *fileBtn = nullptr;
    juce::Label *padLabel = nullptr, *nameEdit = nullptr, *sampleLabel = nullptr;
    juce::Label *moduleCaption = nullptr;
    static inline bool auditionOnTouchEnabled = true;

    // P-Lock Banner
    std::unique_ptr<juce::Component> pLockBanner;
    juce::Label* pLockBannerTitle = nullptr;
    juce::TextButton* pLockSaveBtn = nullptr;
    juce::TextButton* pLockClearBtn = nullptr;
    juce::TextButton* pLockExitBtn = nullptr;
    bool inPLockMode = false;
    bool isSyncingPLockUI = false;
    int pLockTrack = -1, pLockStep = -1;

    // Source & Unified Presets
    juce::ComboBox *srcCombo = nullptr;
    PresetBox *soundPresetCombo = nullptr;
    juce::TextButton *previousSoundBtn = nullptr, *nextSoundBtn = nullptr;
    juce::TextButton *savePresetBtn = nullptr, *editScriptBtn = nullptr, *aiPromptBtn = nullptr;
    juce::Label *scriptStatusBadge = nullptr;

    // VCF Filter
    juce::ComboBox *vcfTypeCombo = nullptr;
    ModRingKnob *vcfCutKnob = nullptr, *vcfResKnob = nullptr, *vcfDriveKnob = nullptr;
    std::vector<ModRingKnob*> vcfKnobs;

    // Routing & FX
    juce::ComboBox *chokeCombo = nullptr, *busCombo = nullptr,
                   *modeCombo = nullptr, *chanCombo = nullptr, *noteCombo = nullptr;
    juce::ComboBox *ifxCombo = nullptr;
    std::unique_ptr<juce::FileChooser> chooser;

    WaveformDisplay* waveformDisplay = nullptr;
    PadShapeView* shapeView = nullptr;
    VCFGraphView* vcfGraph = nullptr;
    EQGraphView* eqGraph = nullptr;
    CompGraphView* compGraph = nullptr;

    // Module Knobs - Row 1 (Core) and Row 2 (Variables & Mod)
    ModRingKnob *tuneKnob = nullptr, *decKnob = nullptr, *drvKnob = nullptr,
                *lvlKnob = nullptr,  *panKnob = nullptr;
    ModRingKnob *p1Knob = nullptr, *p2Knob = nullptr, *p3Knob = nullptr,
                *p4Knob = nullptr, *p5Knob = nullptr;

    ModRingKnob *satkKnob = nullptr, *sdecKnob = nullptr, *ssusKnob = nullptr, *srelKnob = nullptr;
    ModRingKnob *startKnob = nullptr, *endKnob = nullptr, *loopStartKnob = nullptr, *loopEndKnob = nullptr;
    std::vector<ModRingKnob*> pointKnobs;
    ModRingKnob* makePointKnob(const char* property, const char* label, const char* help, double fallback);
    void showSamplePoints();
    bool sampleSource() const;
    ModRingKnob *ifx1Knob = nullptr, *ifx2Knob = nullptr, *ifx3Knob = nullptr, *ifx4Knob = nullptr;

    std::vector<juce::Label*> captions; // module, filter, EQ, compressor, insert effect, sends
    std::vector<juce::Rectangle<int>> cards;
    void updateFaint();
    int shownIfx = -1;
    std::vector<juce::Label*> routeLabels;
    std::vector<ModRingKnob*> synthKnobsRow1, synthKnobsRow2, smplKnobsRow1, smplKnobsRow2;
    std::vector<ModRingKnob*> eqKnobs, dynKnobs, sendKnobs, ifxKnobs;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> sliderAtt;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> comboAtt;

    juce::String currentModuleId = "kick_808";
    ModulePresetManager::CategorySoundEntry padSound; // what the pad holds, if that is not one of the list
    bool hasPadSound = false;
};

} // namespace f64
