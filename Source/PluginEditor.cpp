#include "UI/SequencerRecordControl.h"
#include "PluginEditor.h"
#include "UI/UICommon.h"

namespace f64 {

class LogoButton : public juce::Button
{
public:
    LogoButton() : juce::Button("About FORGE64")
    {
        setTooltip("Credits, links, licence and version");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        g.setFont(uiFont(22.f, true));
        g.setColour(over || down ? ui::accentHot().brighter(0.2f) : ui::accentHot());
        g.drawText("FORGE64", getLocalBounds().reduced(1, 0), juce::Justification::centredLeft);
    }
};

class InfoScreen : public juce::Component
{
public:
    InfoScreen()
    {
        setName("FORGE64 credits");
        setWantsKeyboardFocus(true);
        setAlwaysOnTop(true);
        const juce::String urls[] = { "https://mtyas.com", "https://github.com/mtyas/FORGE64",
                                     "https://github.com/mtyas/FORGE64/blob/master/LICENSE", "https://ko-fi.com/mtyas" };
        const juce::String labels[] = { "mtyas.com", "github.com/mtyas/FORGE64",
                                       "GNU General Public License (GPL v3)", "ko-fi.com/mtyas" };
        for (size_t i = 0; i < links.size(); ++i)
        {
            links[i] = std::make_unique<juce::HyperlinkButton>(labels[i], juce::URL(urls[i]));
            links[i]->setFont(uiFont(14.f), false, juce::Justification::centredLeft);
            links[i]->setColour(juce::HyperlinkButton::textColourId, ui::accentHot());
            links[i]->setTooltip(urls[i]);
            addAndMakeVisible(*links[i]);
        }
        close.setButtonText("Close");
        ui::styleButton(close);
        close.onClick = [this] { dismiss(); };
        addAndMakeVisible(close);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.68f));
        const auto panel = panelBounds().toFloat();
        ui::drawForgedPlate(g, panel, 10.f, true);
        g.setColour(ui::accentHot());
        g.setFont(uiFont(30.f, true));
        g.drawText("FORGE64", panelBounds().withTrimmedTop(20).removeFromTop(40), juce::Justification::centred);
        juce::String version = JucePlugin_VersionString;
        if (version.endsWith(".0")) version = version.dropLastCharacters(2);
        g.setFont(uiFont(12.f));
        g.setColour(ui::dim());
        g.drawText("VERSION " + version, panelBounds().withTrimmedTop(62).removeFromTop(22), juce::Justification::centred);
        g.setFont(uiFont(16.f, true));
        g.setColour(ui::txt());
        g.drawText("Matthew Tyas (mtyas)", panelBounds().withTrimmedTop(96).removeFromTop(26), juce::Justification::centred);
        g.setColour(ui::line());
        g.drawHorizontalLine(panelBounds().getY() + 138, panel.getX() + 28.f, panel.getRight() - 28.f);
    }

    void resized() override
    {
        const auto panel = panelBounds();
        for (size_t i = 0; i < links.size(); ++i)
            links[i]->setBounds(panel.getX() + 28, panel.getY() + 153 + (int) i * 31, panel.getWidth() - 56, 28);
        close.setBounds(panel.getCentreX() - 45, panel.getBottom() - 48, 90, 28);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (! panelBounds().contains(e.getPosition())) dismiss();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey) { dismiss(); return true; }
        return false;
    }

private:
    juce::Rectangle<int> panelBounds() const
    {
        return juce::Rectangle<int>(380, 350).withCentre(getLocalBounds().getCentre());
    }
    void dismiss()
    {
        setVisible(false);
        if (auto* parent = getParentComponent(); parent != nullptr && parent->isShowing())
            parent->grabKeyboardFocus();
    }
    std::array<std::unique_ptr<juce::HyperlinkButton>, 4> links;
    juce::TextButton close;
};

class ToolIconButton : public juce::Button
{
public:
    enum IconType { Undo, Redo, MidiLearn };

    ToolIconButton(IconType t, const juce::String& name)
        : juce::Button(name), type(t)
    {
    }

    void paintButton(juce::Graphics& g, bool isOver, bool isDown) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.f);
        const bool active = (type == MidiLearn && getToggleState());

        juce::Colour bgCol = active ? juce::Colour(0xFF4F382B)
                           : (isDown ? ui::panelHover().brighter(0.12f)
                           : (isOver ? ui::panelHover() : ui::panelHi()));

        g.setColour(bgCol);
        g.fillRoundedRectangle(b, 4.f);

        if (active)
        {
            g.setColour(ui::accent());
            g.drawRoundedRectangle(b, 4.f, 1.5f);
        }
        else
        {
            g.setColour(isOver ? ui::line().brighter(0.2f) : ui::line());
            g.drawRoundedRectangle(b, 4.f, 1.f);
        }

        juce::Colour iconCol = active ? ui::accentHot()
                             : (isOver ? ui::accent() : ui::txt());

        const float cx = b.getCentreX();
        const float cy = b.getCentreY();

        if (type == Undo)
        {
            // Counter-clockwise curved undo arrow
            juce::Path arrow;
            arrow.startNewSubPath(cx - 2.0f, cy - 6.0f);
            arrow.lineTo(cx - 7.0f, cy - 2.5f);
            arrow.lineTo(cx - 2.0f, cy + 1.0f);

            arrow.startNewSubPath(cx - 6.0f, cy - 2.5f);
            arrow.quadraticTo(cx + 6.0f, cy - 5.5f, cx + 5.5f, cy + 5.0f);

            g.setColour(iconCol);
            g.strokePath(arrow, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (type == Redo)
        {
            // Clockwise curved redo arrow (horizontally mirrored)
            juce::Path arrow;
            arrow.startNewSubPath(cx + 2.0f, cy - 6.0f);
            arrow.lineTo(cx + 7.0f, cy - 2.5f);
            arrow.lineTo(cx + 2.0f, cy + 1.0f);

            arrow.startNewSubPath(cx + 6.0f, cy - 2.5f);
            arrow.quadraticTo(cx - 6.0f, cy - 5.5f, cx - 5.5f, cy + 5.0f);

            g.setColour(iconCol);
            g.strokePath(arrow, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (type == MidiLearn)
        {
            // 5-pin DIN connector icon on left + text "LEARN" on right + glowing status LED
            const float dinX = b.getX() + 13.0f;
            const float dinY = cy;
            const float dinR = 6.5f;

            // Outer DIN circle
            g.setColour(iconCol.withAlpha(0.85f));
            g.drawEllipse(dinX - dinR, dinY - dinR, dinR * 2.0f, dinR * 2.0f, 1.2f);

            // 5 pins in classic DIN arc
            static const float pinAngles[5] = { -2.356f, -1.571f, -0.785f, -0.2f, -2.94f };
            g.setColour(iconCol);
            for (float ang : pinAngles)
            {
                float px = dinX + std::cos(ang) * (dinR * 0.58f);
                float py = dinY + std::sin(ang) * (dinR * 0.58f);
                g.fillEllipse(px - 0.9f, py - 0.9f, 1.8f, 1.8f);
            }

            // Text "LEARN"
            g.setFont(uiFont(9.0f, true));
            g.drawText("LEARN", (int) (dinX + dinR + 3.0f), (int) (cy - 7.0f),
                       (int) (b.getRight() - dinX - dinR - 8.0f), 14,
                       juce::Justification::centredLeft);

            // LED indicator dot at top-right
            const float ledX = b.getRight() - 6.0f;
            const float ledY = b.getY() + 7.0f;
            if (active)
            {
                g.setColour(juce::Colour(0xFFD58B55).withAlpha(0.35f));
                g.fillEllipse(ledX - 4.5f, ledY - 4.5f, 9.0f, 9.0f);
                g.setColour(juce::Colour(0xFFEBCFA6));
                g.fillEllipse(ledX - 2.5f, ledY - 2.5f, 5.0f, 5.0f);
            }
            else
            {
                g.setColour(juce::Colour(0xFF35201A));
                g.fillEllipse(ledX - 2.0f, ledY - 2.0f, 4.0f, 4.0f);
                g.setColour(ui::line());
                g.drawEllipse(ledX - 2.0f, ledY - 2.0f, 4.0f, 4.0f, 0.8f);
            }
        }
    }

private:
    IconType type;
};

class PageNavLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& /*backgroundColour*/,
                              bool isMouseOverButton, bool isButtonDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        const bool isOn = button.getToggleState();

        if (isMouseOverButton || isButtonDown)
        {
            g.setColour(ui::panelHi());
            g.fillRoundedRectangle(bounds, 4.f);
        }
        if (isOn)
        {
            g.setColour(ui::accent());
            g.fillRoundedRectangle(bounds.removeFromBottom(3.f).reduced(8.f, 0.f), 1.5f);
        }
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool isMouseOverButton, bool /*isButtonDown*/) override
    {
        const bool isOn = button.getToggleState();
        g.setFont(uiFont(12.f, true));
        const juce::Colour textCol = isOn ? ui::accentHot() : (isMouseOverButton ? ui::txt() : ui::dim());
        g.setColour(textCol);
        auto r = button.getLocalBounds();
        if (isOn)
            r = r.withTrimmedBottom(2);
        g.drawText(button.getButtonText(), r, juce::Justification::centred, false);
    }
};

class BankTabButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<void(const juce::MouseEvent&)> onRightClick;
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.mods.isRightButtonDown())
        {
            if (onRightClick)
                onRightClick(e);
            return;
        }
        juce::TextButton::mouseDown(e);
    }
};

class RecordingPadFrame : public juce::Component
{
public:
    RecordingPadFrame() { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics& g) override
    {
        const float breath = .55f + .25f * std::sin(juce::Time::getMillisecondCounter() * .0025f);
        const auto frame = getLocalBounds().toFloat().reduced(4.f);
        const juce::Colour red(0xFFC25A50);
        g.setColour(red.withAlpha(breath * .07f)); g.drawRoundedRectangle(frame, 8.f, 10.f);
        g.setColour(red.withAlpha(breath * .16f)); g.drawRoundedRectangle(frame, 8.f, 6.f);
        g.setColour(red.withAlpha(breath)); g.drawRoundedRectangle(frame, 8.f, 2.f);
    }
};

class HeaderRecordButton : public juce::TextButton
{
public:
    HeaderRecordButton() : juce::TextButton("") {}
    void paintButton(juce::Graphics& g, bool hover, bool down) override
    {
        auto bounds = getLocalBounds().toFloat().reduced(1.f);
        ui::drawForgedPlate(g, bounds, 4.f, down);
        if (getToggleState())
        {
            g.setColour(juce::Colour(0xFFC25A50));
            g.fillRoundedRectangle(bounds, 4.f);
            g.setColour(juce::Colours::white.withAlpha(.8f));
            g.drawRoundedRectangle(bounds, 4.f, 1.5f);
        }
        auto centre = bounds.getCentre();
        if (getToggleState())
        {
            const float pulse = .65f + .35f * std::sin(juce::Time::getMillisecondCounter() * .006f);
            juce::ColourGradient glow(juce::Colour(0xFFC25A50).withAlpha(pulse), centre.x, centre.y,
                juce::Colours::transparentBlack, centre.x + 13.f, centre.y, true);
            g.setGradientFill(glow); g.fillEllipse(centre.x-13.f, centre.y-13.f, 26.f, 26.f);
        }
        g.setColour(getToggleState() ? juce::Colours::white : juce::Colour(hover ? 0xFFC25A50 : 0xFFC25A50));
        g.fillEllipse(centre.x-6.f, centre.y-6.f, 12.f, 12.f);
    }
};

Forge64Editor::Forge64Editor(Forge64Processor& p)
    : AudioProcessorEditor(p), processor(p)
{
    const int width = processor.lastUIWidth, height = processor.lastUIHeight; // the limits below call resized()
    setLookAndFeel(&look);
    addAndMakeVisible(canvas);
    tips = std::make_unique<juce::TooltipWindow>(this, 600);
    setResizable(true, true);
    setResizeLimits(840, 560, 2880, 1800);

    logo = std::make_unique<LogoButton>();
    logo->onClick = [this] { showInfoScreen(); };
    canvas.addAndMakeVisible(logo.get());

    tagline = ui::makeLabel("A CREATION OF MTYAS", 8.0f, ui::dim().brighter(0.2f));
    canvas.addAndMakeVisible(tagline.get());

    static const char* bankNames[kNumBanks] = { "A", "B", "C", "D" };
    for (int i = 0; i < kNumBanks; ++i)
    {
        auto b = std::make_unique<BankTabButton>(bankNames[i]);
        ui::styleButton(*b);
        b->setClickingTogglesState(true);
        b->setTooltip("Show the pads of bank " + juce::String(bankNames[i]) + " (pads "
                      + juce::String(i * kPadsPerBank + 1) + "-"
                      + juce::String((i + 1) * kPadsPerBank) + "). Right-click to load/save bank presets.");
        b->onClick = [this, i] { showPadsOfBank(i); };
        b->onRightClick = [this, i](const juce::MouseEvent&)
        {
            setBank(i);
            showBankMenu();
        };
        canvas.addAndMakeVisible(b.get());
        bankBtns[(size_t) i] = std::move(b);
    }

    recordBtn = std::make_unique<HeaderRecordButton>();
    setupSequencerRecordButton(*recordBtn, processor);
    canvas.addAndMakeVisible(recordBtn.get());
    recordStatus = ui::makeLabel("", 14.f, juce::Colours::white);
    recordStatus->setFont(uiFont(14.f, true));
    recordStatus->setJustificationType(juce::Justification::centred);
    recordStatus->setColour(juce::Label::backgroundColourId, juce::Colour(0xFFC25A50));
    recordStatus->setInterceptsMouseClicks(false, false);
    recordStatus->setComponentID("recordingStatus");
    canvas.addChildComponent(recordStatus.get());
    recordingFrame = std::make_unique<RecordingPadFrame>();
    recordingFrame->setComponentID("recordingPadFrame");
    canvas.addChildComponent(recordingFrame.get());
    auto toggleRecording = recordBtn->onClick;
    recordBtn->onClick = [this, toggleRecording] { toggleRecording(); refreshRecordingStatus(); };


    pageNavLnF = std::make_unique<PageNavLookAndFeel>();

    auto makeNav = [&](std::unique_ptr<juce::TextButton>& btn, const char* name, ActivePage pg)
    {
        btn = std::make_unique<juce::TextButton>(name);
        ui::styleButton(*btn);
        btn->setLookAndFeel(pageNavLnF.get());
        btn->setClickingTogglesState(true);
        btn->onClick = [this, pg] { setPage(pg); };
        canvas.addAndMakeVisible(btn.get());
    };

    makeNav(gridNavBtn,   "PADS",      Page_Grid);
    makeNav(editNavBtn,   "PAD EDIT",  Page_PadEdit);
    makeNav(mixerNavBtn,  "MIX & FX",   Page_MixerFX);
    makeNav(seqNavBtn,    "SEQUENCER", Page_Sequencer);
    makeNav(performNavBtn,"PERFORM",   Page_Performance);

    undoBtn = std::make_unique<ToolIconButton>(ToolIconButton::Undo, "UNDO");
    undoBtn->setTooltip("Undo last edit (Ctrl+Z)");
    undoBtn->onClick = [this]
    {
        processor.undoLastChange();
        refreshAfterUndo();
    };
    canvas.addAndMakeVisible(undoBtn.get());

    redoBtn = std::make_unique<ToolIconButton>(ToolIconButton::Redo, "REDO");
    redoBtn->setTooltip("Redo parameter gesture (Ctrl+Y)");
    redoBtn->onClick = [this]
    {
        processor.redoLastChange();
        refreshAfterUndo();
    };
    canvas.addAndMakeVisible(redoBtn.get());

    midiLearnBtn = std::make_unique<ToolIconButton>(ToolIconButton::MidiLearn, "MIDI LEARN");
    midiLearnBtn->setClickingTogglesState(true);
    midiLearnBtn->setTooltip("Global MIDI CC Learn - toggle ON and touch any knob then move your hardware controller");
    midiLearnBtn->onClick = [this]
    {
        processor.getMidiLearn().setLearnActive(midiLearnBtn->getToggleState());
    };
    canvas.addAndMakeVisible(midiLearnBtn.get());

    masterKnob = std::make_unique<ModRingKnob>("master", "MASTER", *this);
    canvas.addAndMakeVisible(masterKnob.get());
    if (auto* mp = dynamic_cast<juce::RangedAudioParameter*>(
            processor.getAPVTS().getParameter("master")))
        masterAtt = std::make_unique<juce::SliderParameterAttachment>(*mp, *masterKnob, nullptr);

    kitBtn = std::make_unique<juce::TextButton>("KIT");
    bankMenuBtn = std::make_unique<juce::TextButton>("BANK");
    padMenuBtn = std::make_unique<juce::TextButton>("PAD");
    kitBtn->onClick = [this] { showKitMenu(); };
    bankMenuBtn->onClick = [this] { showBankMenu(); };
    padMenuBtn->onClick = [this] { showPadMenu(); };
    for (auto* b : { kitBtn.get(), bankMenuBtn.get(), padMenuBtn.get() })
    {
        ui::styleButton(*b);
        canvas.addAndMakeVisible(b);
    }
    kitBtn->setTooltip("Global kit presets (.kit)");
    bankMenuBtn->setTooltip("Bank presets (.bnk) - 16 pads");
    padMenuBtn->setTooltip("Pad presets (.pad) - single pad");

    grid = std::make_unique<PadGridView>(processor, *this);
    canvas.addChildComponent(grid.get());
    ModulePresetManager::forgetSounds(); // files may have come since the last window
    presetBar = std::make_unique<PresetBar>(processor);
    presetBar->onLoaded = [this](bool ok) { afterPresetOp(ok); };
    presetBar->onKitFile = [this](const juce::File& f) { lastKit = f; };
    canvas.addChildComponent(presetBar.get());

    mixerPage = std::make_unique<MixerFXPage>(processor, *this);
    canvas.addChildComponent(mixerPage.get());

    seqPage = std::make_unique<SequencerPage>(processor);
    seqPage->getActivePad = [this]
    {
        if (currentPage == Page_PadEdit && padEdit != nullptr)
            return padEdit->padIndex();
        return activePad();
    };
    canvas.addChildComponent(seqPage.get());

    performPage = std::make_unique<PerformancePage>(processor, *this);
    canvas.addChildComponent(performPage.get());

    sequencerDrawer = std::make_unique<SequencerDrawer>(processor);
    sequencerDrawer->getActivePad = [this]
    {
        if (currentPage == Page_PadEdit && padEdit != nullptr)
            return padEdit->padIndex();
        return activePad();
    };
    sequencerDrawer->getEditingStep = [this]
    {
        if (currentPage == Page_PadEdit && padEdit != nullptr && padEdit->isPLockMode())
            return padEdit->getPLockStep();
        return -1;
    };
    sequencerDrawer->onFoldStateChanged = [this](bool) { layoutCenter(); };
    sequencerDrawer->isPadEditActive = [this] { return currentPage == Page_PadEdit; };
    sequencerDrawer->onStepClicked = [this](int trackIdx, int stepIdx, int padIdx)
    {
        selectPad(clampRange(padIdx, 0, kNumPads - 1));
        if (sequencerDrawer)
            sequencerDrawer->setSelectedStep(stepIdx);
        if (currentPage == Page_PadEdit)
        {
            if (padEdit == nullptr || padEdit->padIndex() != selectedPad)
            {
                // Restore the previous pad before constructing attachments for
                // the selected step's pad and capturing its base parameters.
                if (padEdit) padEdit->exitPLockMode();
                zoomedPad = selectedPad;
                setBank(selectedPad / kPadsPerBank);
                rebuildPadEditor();
            }
            padEdit->enterPLockMode(trackIdx, stepIdx);
        }
    };
    sequencerDrawer->onStepDeactivated = [this](int trackIdx, int stepIdx)
    {
        if (currentPage == Page_PadEdit && padEdit)
        {
            if (padEdit->getPLockTrack() == trackIdx && padEdit->getPLockStep() == stepIdx)
                padEdit->exitPLockMode();
        }
    };
    canvas.addAndMakeVisible(sequencerDrawer.get());

    modPanel = std::make_unique<ModPanel>(processor.mods(),
                                          processor.getKit().getChildWithName("MODSRC"),
                                          processor.getKit().getChildWithName("MODMAT"),
                                          &processor);
    canvas.addAndMakeVisible(modPanel.get());

    setSize(juce::jlimit(840, 2880, width), juce::jlimit(560, 1800, height));
    setBank(0);
    setPage(Page_Grid);
    refreshRecordingStatus();
    seenMidiPads = processor.getMidiPadSerial();
    startTimerHz(30);
    isInitialized = true;
    canvas.sendLookAndFeelChange(); // number boxes were made before they had this look
    layoutCanvas(); // it may have had this size before its contents existed
}

Forge64Editor::~Forge64Editor()
{
    stopTimer();
    if (gridNavBtn)    gridNavBtn->setLookAndFeel(nullptr);
    if (editNavBtn)    editNavBtn->setLookAndFeel(nullptr);
    if (mixerNavBtn)   mixerNavBtn->setLookAndFeel(nullptr);
    if (seqNavBtn)     seqNavBtn->setLookAndFeel(nullptr);
    if (performNavBtn) performNavBtn->setLookAndFeel(nullptr);

    sequencerDrawer.reset();
    performPage.reset();
    seqPage.reset();
    mixerPage.reset();
    padEdit.reset();
    presetBar.reset();
    grid.reset();
    modPanel.reset();
    masterAtt.reset();
    masterKnob.reset();
    tips.reset();
    setLookAndFeel(nullptr);
}

void Forge64Editor::paintCanvas(juce::Graphics& g)
{
    g.fillAll(ui::bg());
    g.setColour(ui::panel());
    g.fillRect(0, 0, canvas.getWidth(), 54);
    g.setColour(ui::line());
    g.drawHorizontalLine(53, 0.f, (float) canvas.getWidth());
    for (float x : { toolDividerLeftX, toolDividerRightX })
        if (x > 0.f)
            g.drawVerticalLine((int) x, 14.f, 40.f);
    if (processor.getSequencer().isPadRecording())
    {
        g.setColour(juce::Colour(0xFFC25A50));
        g.fillRect(0, 51, canvas.getWidth(), 3);
    }
}

void Forge64Editor::resized()
{
    if (isInitialized)
    {
        processor.lastUIWidth = getWidth();
        processor.lastUIHeight = getHeight();
    }
    // One design, scaled: text and controls keep their proportions, and a wider or taller window gives the pages more room
    const float scale = juce::jmin((float) getWidth() / (float) kDesignW, (float) getHeight() / (float) kDesignH);
    if (scale <= 0.f)
        return;
    canvas.setTransform(juce::AffineTransform::scale(scale));
    canvas.setBounds(0, 0, (int) std::ceil((float) getWidth() / scale), (int) std::ceil((float) getHeight() / scale));
}

void Forge64Editor::layoutCanvas()
{
    const int w = canvas.getWidth();
    const int h = canvas.getHeight();
    if (infoScreen) infoScreen->setBounds(canvas.getLocalBounds());

    if (logo) logo->setBounds(12, 6, 120, 26);
    if (tagline) tagline->setBounds(14, 33, 130, 14);

    for (int i = 0; i < kNumBanks; ++i)
        if (bankBtns[(size_t) i])
            bankBtns[(size_t) i]->setBounds(136 + i * 29, 11, 26, 32);

    if (recordBtn) recordBtn->setBounds(252, 14, 26, 26);

    // Right-hand header controls (Master knob and Kit/Bank/Pad preset menus)
    if (masterKnob)  masterKnob->setBounds(w - 78, 4, 70, 46);
    if (padMenuBtn)  padMenuBtn->setBounds(w - 140, 11, 56, 32);
    if (bankMenuBtn) bankMenuBtn->setBounds(w - 202, 11, 58, 32);
    if (kitBtn)      kitBtn->setBounds(w - 262, 11, 56, 32);

    toolDividerRightX = (float) (w - 270);

    // Undo, Redo, Midi Learn icon buttons placed right before KIT
    int rx = w - 278;
    if (midiLearnBtn) { rx -= 64; midiLearnBtn->setBounds(rx, 11, 62, 32); rx -= 4; }
    if (redoBtn)      { rx -= 30; redoBtn->setBounds(rx, 11, 28, 32); rx -= 2; }
    if (undoBtn)      { rx -= 30; undoBtn->setBounds(rx, 11, 28, 32); rx -= 6; }

    toolDividerLeftX = (float) (rx + 2);

    // Main Page navigation tabs: prominent, bold, fully readable
    const int availableForNav = (int) toolDividerLeftX - 12 - 286;
    const float navScale = juce::jlimit(0.6f, 1.15f, (float) availableForNav / 474.f);
    const int gW = (int) (88 * navScale), eW = gW, mW = (int) (84 * navScale), sW = (int) (106 * navScale), pW = gW;

    int nx = 286;
    if (gridNavBtn)    { gridNavBtn->setBounds(nx, 11, gW, 32); nx += gW + 4; }
    if (editNavBtn)    { editNavBtn->setBounds(nx, 11, eW, 32); nx += eW + 4; }
    if (mixerNavBtn)   { mixerNavBtn->setBounds(nx, 11, mW, 32); nx += mW + 4; }
    if (seqNavBtn)     { seqNavBtn->setBounds(nx, 11, sW, 32); nx += sW + 4; }
    if (performNavBtn) { performNavBtn->setBounds(nx, 11, pW, 32); nx += pW + 4; }

    if (modPanel) modPanel->setBounds(w - 350, 54, 350, h - 54);
    layoutCenter();
}

void Forge64Editor::showInfoScreen()
{
    if (! infoScreen)
    {
        infoScreen = std::make_unique<InfoScreen>();
        canvas.addChildComponent(*infoScreen);
    }
    infoScreen->setBounds(canvas.getLocalBounds());
    infoScreen->setVisible(true);
    infoScreen->toFront(false);
    if (infoScreen->isShowing()) infoScreen->grabKeyboardFocus();
}

bool Forge64Editor::keyPressed(const juce::KeyPress& key)
{
    if (key.getModifiers().isCommandDown())
    {
        if (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z')
        {
            if (key.getModifiers().isShiftDown())
                processor.redoLastChange();
            else
                processor.undoLastChange();
            refreshAfterUndo();
            return true;
        }
        if (key.getKeyCode() == 'Y' || key.getKeyCode() == 'y')
        {
            processor.redoLastChange();
            refreshAfterUndo();
            return true;
        }
    }
    return false;
}

juce::Rectangle<int> Forge64Editor::centerBounds() const
{
    return canvas.getLocalBounds().withTrimmedTop(54).withTrimmedRight(350);
}

void Forge64Editor::layoutCenter()
{
    auto r = centerBounds();
    if (recordStatus && recordStatus->isVisible())
        recordStatus->setBounds(r.removeFromTop(28));

    if (sequencerDrawer)
    {
        const int dH = sequencerDrawer->getDesiredHeight();
        if (currentPage != Page_Sequencer)
            sequencerDrawer->setBounds(r.removeFromBottom(dH));
        sequencerDrawer->setVisible(currentPage != Page_Sequencer);
        sequencerDrawer->toFront(false);
    }
    if (grid && currentPage == Page_Grid)
    {
        if (presetBar) presetBar->setBounds(r.removeFromTop(34));
        grid->setBounds(r);
    }
    if (padEdit && currentPage == Page_PadEdit)
        padEdit->setBounds(r);
    if (mixerPage && currentPage == Page_MixerFX)
        mixerPage->setBounds(r);
    if (seqPage && currentPage == Page_Sequencer)
        seqPage->setBounds(r);
    if (performPage && currentPage == Page_Performance)
        performPage->setBounds(r);
    if (recordingFrame)
    {
        recordingFrame->setBounds(r);
        recordingFrame->setVisible(processor.getSequencer().isPadRecording() && currentPage == Page_Grid);
        if (recordingFrame->isVisible()) recordingFrame->toFront(false);
        if (infoScreen && infoScreen->isVisible()) infoScreen->toFront(false);
    }

}

void Forge64Editor::setPage(ActivePage p)
{
    currentPage = p;

    if (gridNavBtn)    gridNavBtn->setToggleState(p == Page_Grid, juce::dontSendNotification);
    if (editNavBtn)    editNavBtn->setToggleState(p == Page_PadEdit, juce::dontSendNotification);
    if (mixerNavBtn)   mixerNavBtn->setToggleState(p == Page_MixerFX, juce::dontSendNotification);
    if (seqNavBtn)     seqNavBtn->setToggleState(p == Page_Sequencer, juce::dontSendNotification);
    if (performNavBtn) performNavBtn->setToggleState(p == Page_Performance, juce::dontSendNotification);

    if (p == Page_PadEdit)
    {
        const int targetPad = activePad();
        if (padEdit == nullptr || padEdit->padIndex() != targetPad)
        {
            zoomedPad = targetPad;
            rebuildPadEditor();
        }
        else
        {
            padEdit->setVisible(true);
        }
    }
    else
    {
        zoomedPad = -1;
        if (padEdit)
        {
            if (padEdit->isPLockMode())
                padEdit->exitPLockMode();
            padEdit->setVisible(false);
        }
    }

    if (grid)
    {
        grid->setVisible(p == Page_Grid);
        if (p == Page_Grid)
            grid->refreshPads();
    }

    if (presetBar)
        presetBar->setVisible(p == Page_Grid);

    if (mixerPage)
        mixerPage->setVisible(p == Page_MixerFX);

    if (seqPage)
        seqPage->setVisible(p == Page_Sequencer);

    if (performPage)
        performPage->setVisible(p == Page_Performance);

    layoutCenter();
}

void Forge64Editor::refreshRecordingStatus()
{
    const bool recording = processor.getSequencer().isPadRecording();
    const bool changed = recordStatus->isVisible() != recording;
    if (! recording && ! changed)
        return;
    recordBtn->setToggleState(recording, juce::dontSendNotification);
    recordBtn->repaint();
    if (recordingFrame->isVisible()) recordingFrame->repaint();
    recordStatus->setText("RECORDING  |  TRACK " + juce::String(processor.getSequencer().selectedTrackIndex() + 1)
                         + "  |  OVERDUB", juce::dontSendNotification);
    recordStatus->setVisible(recording);
    if (changed) { layoutCenter(); canvas.repaint(0, 0, canvas.getWidth(), 54); }
}

void Forge64Editor::timerCallback()
{
    refreshRecordingStatus();
    for (auto* knob : knobList)
    {
        float normalized = 0.f;
        if (processor.getMidiLearn().consumeControlValue(knob->dest, normalized))
            knob->setValue(knob->proportionOfLengthToValue(normalized), juce::sendNotificationSync);
    }
    if (grid && currentPage == Page_Grid)
        grid->tick();

    if (midiLearnBtn)
    {
        const bool learning = processor.getMidiLearn().isLearning();
        if (midiLearnBtn->getToggleState() != learning)
        {
            midiLearnBtn->setToggleState(learning, juce::dontSendNotification);
            midiLearnBtn->repaint();
        }
    }

    const int mb = processor.uiBank().load();
    if (mb != currentBank)
        setBank(mb);
    followPlayedPad();

    for (auto* k : knobList)
        k->refreshModulation();
}

void Forge64Editor::setBank(int b)
{
    currentBank = clampRange(b, 0, kNumBanks - 1);
    processor.uiBank().store(currentBank);
    if (grid)
        grid->setBank(currentBank);
    if (presetBar)
        presetBar->setBank(currentBank);
    for (int i = 0; i < kNumBanks; ++i)
        if (bankBtns[(size_t) i])
            bankBtns[(size_t) i]->setToggleState(i == currentBank, juce::dontSendNotification);
}

// A click on A, B, C or D: back to the pads, with the same place selected in that bank
void Forge64Editor::showPadsOfBank(int b)
{
    const int place = activePad() % kPadsPerBank;
    setBank(b);
    setPage(Page_Grid);
    if (selectedPad >= 0)
    {
        selectPad(currentBank * kPadsPerBank + place);
        grid->setSelected(selectedPad);
    }
}

// With FOLLOW KEYS on, the pad editor (or the selection on the pads page) goes to the pad that was played last over MIDI
void Forge64Editor::followPlayedPad()
{
    const auto serial = processor.getMidiPadSerial();
    if (serial == seenMidiPads)
        return;
    seenMidiPads = serial;
    const int pad = processor.getLastMidiPad();
    if (! processor.editorFollowsMidi.load() || pad < 0 || (currentPage != Page_PadEdit && currentPage != Page_Grid)
        || juce::Desktop::getInstance().getNumDraggingMouseSources() > 0
        || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
        return;
    if (currentPage == Page_PadEdit)
    {
        if (padEdit == nullptr || padEdit->padIndex() == pad || padEdit->isBusy())
            return;
        zoomedPad = pad;
    }
    selectPad(pad);
    if (pad / kPadsPerBank != currentBank)
        setBank(pad / kPadsPerBank);
    if (currentPage == Page_PadEdit) rebuildPadEditor(false);
    else                             grid->setSelected(pad);
}

void Forge64Editor::refreshAfterUndo()
{
    if (seqPage) seqPage->refreshFromSequencer();
    if (sequencerDrawer) sequencerDrawer->updateTrackInfo();
    if (grid) grid->refreshPads();
    if (presetBar) presetBar->refresh();
    if (padEdit && currentPage == Page_PadEdit && ! padEdit->isPLockMode()) padEdit->refreshSound();
}

void Forge64Editor::browsePresets(bool kits)
{
    setPage(Page_Grid);
    presetBar->browse(kits);
}

void Forge64Editor::selectPad(int globalPad)
{
    selectedPad = globalPad;
    if (modPanel) modPanel->setPad(globalPad);
}

void Forge64Editor::padClicked(int globalPad)
{
    selectPad(globalPad);
    setPage(Page_PadEdit);
}

void Forge64Editor::rebuildPadEditor(bool fade)
{
    padEdit = std::make_unique<PadEditor>(processor, *this, zoomedPad,
                                          [this] { showGrid(); });
    padEdit->onPadChanged = [this](int newPad)
    {
        selectPad(newPad);
        zoomedPad = newPad;
        const int targetBank = newPad / kPadsPerBank;
        if (targetBank != currentBank)
            setBank(targetBank);
        rebuildPadEditor();
    };
    canvas.addAndMakeVisible(padEdit.get());
    if (grid)
        grid->setVisible(false);
    layoutCenter();
    if (sequencerDrawer)
        sequencerDrawer->toFront(false);
    if (fade)
    {
        padEdit->setAlpha(0.f);
        animator.fadeIn(padEdit.get(), 140);
    }
}

void Forge64Editor::showGrid()
{
    setPage(Page_Grid);
}

void Forge64Editor::connectFromDrag(int slot, const juce::String& dest)
{
    processor.mods().addConnection(slot, dest);
}

void Forge64Editor::unregisterKnob(ModRingKnob* k)
{
    knobList.erase(std::remove(knobList.begin(), knobList.end(), k), knobList.end());
}

void Forge64Editor::afterPresetOp(bool ok)
{
    if (! ok)
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "FORGE64 by mtyas", processor.presets().lastError());
    if (grid)
        grid->refreshPads();
    if (presetBar)
        presetBar->refresh();
    if (zoomedPad >= 0)
        rebuildPadEditor();
    if (seqPage)
        seqPage->refreshFromSequencer();
    if (sequencerDrawer)
        sequencerDrawer->updateTrackInfo();
}

// ---------------------------------------------------------------------------
// Preset menus
// ---------------------------------------------------------------------------
void Forge64Editor::showKitMenu()
{
    juce::PopupMenu menu;
    menu.addItem(5, "Browse Kits...");
    menu.addSeparator();
    menu.addItem(1, "Load Kit from File...");
    menu.addItem(2, lastKit == juce::File() ? "Save Kit As..."
                                            : "Save Kit (" + lastKit.getFileName() + ")");
    menu.addItem(3, "Save Kit As...");
    menu.addSeparator();
    menu.addItem(4, "Reset All 64 Pad MIDI Notes (C1 - D#6 / 36-99)");

    juce::Component::SafePointer<Forge64Editor> safe(this);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(kitBtn.get()),
                       [safe](int result)
    {
        if (safe == nullptr)
            return;
        if (result == 5)
            safe->browsePresets(true);
        else if (result == 1)
            safe->doLoadKit();
        else if (result == 2)
        {
            if (safe->lastKit != juce::File())
                safe->afterPresetOp(safe->processor.presets().saveKit(safe->lastKit));
            else
                safe->doSaveKitAs();
        }
        else if (result == 3)
            safe->doSaveKitAs();
        else if (result == 4)
        {
            safe->processor.resetAllMidiNotes();
            safe->afterPresetOp(true);
        }
    });
}

void Forge64Editor::showBankMenu()
{
    static const char* letters[kNumBanks] = { "A", "B", "C", "D" };
    juce::PopupMenu menu;
    menu.addItem(4, juce::String("Browse Banks for ") + letters[currentBank] + "...");
    menu.addSeparator();
    menu.addItem(1, juce::String("Load Bank into ") + letters[currentBank] + "...");
    menu.addItem(2, juce::String("Save Bank ") + letters[currentBank] + " As...");

    const int bStart = currentBank * kPadsPerBank;
    const int startNote = 36 + bStart;
    const int endNote = startNote + kPadsPerBank - 1;
    const auto startName = juce::MidiMessage::getMidiNoteName(startNote, true, true, 3);
    const auto endName = juce::MidiMessage::getMidiNoteName(endNote, true, true, 3);
    menu.addSeparator();
    menu.addItem(3, juce::String("Reset MIDI Notes for Bank ") + letters[currentBank]
                    + " (" + startName + " - " + endName + " / " + juce::String(startNote) + "-" + juce::String(endNote) + ")");

    juce::Component::SafePointer<Forge64Editor> safe(this);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(bankMenuBtn.get()),
                       [safe](int result)
    {
        if (safe == nullptr)
            return;
        if (result == 1) safe->doLoadBank();
        else if (result == 2) safe->doSaveBankAs();
        else if (result == 3)
        {
            safe->processor.resetBankMidiNotes(safe->currentBank);
            safe->afterPresetOp(true);
        }
        else if (result == 4) safe->browsePresets(false);
    });
}

void Forge64Editor::showPadMenu()
{
    const int p = activePad();
    const int defNote = juce::jmin(127, 36 + p);
    const auto noteName = juce::MidiMessage::getMidiNoteName(defNote, true, true, 3);

    juce::PopupMenu menu;
    menu.addItem(1, "Load Pad into PAD " + juce::String(p + 1) + "...");
    menu.addItem(2, "Save PAD " + juce::String(p + 1) + " As...");
    menu.addSeparator();
    menu.addItem(3, "Reset MIDI Note for PAD " + juce::String(p + 1)
                    + " (" + noteName + " / " + juce::String(defNote) + ")");

    juce::Component::SafePointer<Forge64Editor> safe(this);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(padMenuBtn.get()),
                       [safe, p](int result)
    {
        if (safe == nullptr)
            return;
        if (result == 1) safe->doLoadPad();
        else if (result == 2) safe->doSavePadAs();
        else if (result == 3)
        {
            safe->processor.resetPadMidiNote(p);
            safe->afterPresetOp(true);
        }
    });
}

void Forge64Editor::doLoadKit()
{
    chooser = std::make_unique<juce::FileChooser>("Load Kit", juce::File(), "*.kit", this);
    juce::Component::SafePointer<Forge64Editor> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectFiles,
                         [safe](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        const auto f = fc.getResult();
        if (f == juce::File())
            return;
        const bool ok = safe->processor.changeEverything([&] { return safe->processor.presets().loadKit(f); });
        if (ok)
        {
            safe->lastKit = f;
            for (const char* name : { "kitPreset", "bankPreset0", "bankPreset1", "bankPreset2", "bankPreset3" })
                safe->processor.getKit().removeProperty(name, nullptr);
        }
        safe->afterPresetOp(ok);
    });
}

void Forge64Editor::doSaveKitAs()
{
    const auto start = lastKit != juce::File()
        ? lastKit
        : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
              .getChildFile("forge64.kit");
    chooser = std::make_unique<juce::FileChooser>("Save Kit", start, "*.kit", this);
    juce::Component::SafePointer<Forge64Editor> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode
                             | juce::FileBrowserComponent::canSelectFiles,
                         [safe](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        auto f = fc.getResult();
        if (f == juce::File())
            return;
        if (f.getFileExtension().isEmpty())
            f = f.withFileExtension(".kit");
        safe->lastKit = f;
        safe->afterPresetOp(safe->processor.presets().saveKit(f));
    });
}

void Forge64Editor::doLoadBank()
{
    chooser = std::make_unique<juce::FileChooser>("Load Bank", juce::File(), "*.bnk", this);
    juce::Component::SafePointer<Forge64Editor> safe(this);
    const int bank = currentBank;
    chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectFiles,
                         [safe, bank](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        const auto f = fc.getResult();
        if (f != juce::File())
        {
            const bool ok = safe->processor.changeEverything([&] { return safe->processor.presets().loadBank(f, bank); });
            if (ok) safe->processor.getKit().removeProperty("bankPreset" + juce::String(bank), nullptr);
            safe->afterPresetOp(ok);
        }
    });
}

void Forge64Editor::doSaveBankAs()
{
    chooser = std::make_unique<juce::FileChooser>("Save Bank", juce::File(), "*.bnk", this);
    juce::Component::SafePointer<Forge64Editor> safe(this);
    const int bank = currentBank;
    chooser->launchAsync(juce::FileBrowserComponent::saveMode
                             | juce::FileBrowserComponent::canSelectFiles,
                         [safe, bank](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        auto f = fc.getResult();
        if (f == juce::File())
            return;
        if (f.getFileExtension().isEmpty())
            f = f.withFileExtension(".bnk");
        safe->afterPresetOp(safe->processor.presets().saveBank(f, bank));
    });
}

void Forge64Editor::doLoadPad()
{
    chooser = std::make_unique<juce::FileChooser>("Load Pad", juce::File(), "*.pad", this);
    juce::Component::SafePointer<Forge64Editor> safe(this);
    const int pad = activePad();
    chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectFiles,
                         [safe, pad](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        const auto f = fc.getResult();
        if (f != juce::File())
            safe->afterPresetOp(safe->processor.presets().loadPad(f, pad));
    });
}

void Forge64Editor::doSavePadAs()
{
    chooser = std::make_unique<juce::FileChooser>("Save Pad", juce::File(), "*.pad", this);
    juce::Component::SafePointer<Forge64Editor> safe(this);
    const int pad = activePad();
    chooser->launchAsync(juce::FileBrowserComponent::saveMode
                             | juce::FileBrowserComponent::canSelectFiles,
                         [safe, pad](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        auto f = fc.getResult();
        if (f == juce::File())
            return;
        if (f.getFileExtension().isEmpty())
            f = f.withFileExtension(".pad");
        safe->afterPresetOp(safe->processor.presets().savePad(f, pad));
    });
}

} // namespace f64
