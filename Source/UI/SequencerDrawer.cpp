#include "SequencerDrawer.h"
#include "SequencerRecordControl.h"
#include "UICommon.h"
#include "../PluginProcessor.h"

namespace f64 {

SequencerDrawer::SequencerDrawer(Forge64Processor& processor)
    : proc(processor), seq(processor.getSequencer())
{
    // Toggle fold/unfold button
    foldToggleBtn = std::make_unique<juce::TextButton>("SHOW SEQUENCER");
    ui::styleButton(*foldToggleBtn);
    foldToggleBtn->setColour(juce::TextButton::buttonColourId, ui::panelHi());
    foldToggleBtn->onClick = [this] { setUnfolded(! unfolded); };
    addAndMakeVisible(foldToggleBtn.get());


    playBtn = std::make_unique<juce::TextButton>("PLAY");
    ui::styleButton(*playBtn);
    playBtn->onClick = [this]
    {
        seq.setPlaying(! seq.isPlaying());
        playBtn->setToggleState(seq.isPlaying(), juce::dontSendNotification);
    };
    addAndMakeVisible(playBtn.get());

    stopBtn = std::make_unique<juce::TextButton>("STOP");
    ui::styleButton(*stopBtn);
    stopBtn->onClick = [this]
    {
        seq.setPlaying(false);
        playBtn->setToggleState(false, juce::dontSendNotification);
    };
    addAndMakeVisible(stopBtn.get());

    tempoLabel = ui::makeLabel("120 BPM", 10.f, ui::dim());
    addAndMakeVisible(tempoLabel.get());

    patternCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*patternCombo);
    for (int i = 1; i <= 16; ++i)
        patternCombo->addItem("Pattern " + juce::String(i), i);
    patternCombo->setSelectedId(1, juce::dontSendNotification);
    patternCombo->onChange = [this]
    {
        seq.setSelectedPattern(patternCombo->getSelectedId() - 1);
        updateTrackInfo();
        repaint();
    };
    addAndMakeVisible(patternCombo.get());

    clearPatternBtn = std::make_unique<juce::TextButton>("CLEAR");
    ui::styleButton(*clearPatternBtn);
    clearPatternBtn->setTooltip("Clear pattern (click to choose: current pattern, all patterns, or current track)");
    clearPatternBtn->onClick = [this]
    {
        juce::Component::SafePointer<SequencerDrawer> safeThis(this);
        juce::PopupMenu menu;
        const int patIdx = seq.selectedPatternIndex();
        menu.addSectionHeader("CLEAR OPTIONS");
        menu.addItem(1, "Clear Pattern " + juce::String(patIdx + 1) + " (Current)");
        menu.addItem(2, "Clear All 16 Patterns");
        menu.addItem(3, "Clear Track " + juce::String(currentTrack + 1) + " Only");

        menu.setLookAndFeel(&getLookAndFeel());

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(clearPatternBtn.get()),
            [safeThis, patIdx](int result)
            {
                if (safeThis == nullptr || result == 0) return;
                auto* self = safeThis.getComponent();
                if (result == 1)
                {
                    auto before = self->seq.getPatternCopy(patIdx);
                    auto after = std::make_unique<PatternData>(*before);
                    for (auto& t : after->tracks)
                        for (auto& s : t.steps)
                            s.resetStep();
                    self->proc.getUndoManager().beginNewTransaction("Edit sequencer");
                    self->proc.getUndoManager().perform(new SequencerPatternAction(self->seq, patIdx, std::move(before), std::move(after)));
                    self->proc.getUndoManager().beginNewTransaction();
                    self->updateTrackInfo();
                    self->repaint();
                }
                else if (result == 2)
                {
                    auto before = self->seq.getAllPatternsCopy();
                    auto after = std::make_unique<std::array<PatternData, 16>>(*before);
                    for (auto& p : *after)
                        for (auto& t : p.tracks)
                            for (auto& s : t.steps)
                                s.resetStep();
                    self->proc.getUndoManager().beginNewTransaction("Edit sequencer");
                    self->proc.getUndoManager().perform(new SequencerAllPatternsAction(self->seq, std::move(before), std::move(after)));
                    self->proc.getUndoManager().beginNewTransaction();
                    self->updateTrackInfo();
                    self->repaint();
                }
                else if (result == 3)
                {
                    auto before = self->seq.getPatternCopy(patIdx);
                    auto after = std::make_unique<PatternData>(*before);
                    for (auto& s : after->tracks[(size_t) self->currentTrack].steps)
                        s.resetStep();
                    self->proc.getUndoManager().beginNewTransaction("Edit sequencer");
                    self->proc.getUndoManager().perform(new SequencerPatternAction(self->seq, patIdx, std::move(before), std::move(after)));
                    self->proc.getUndoManager().beginNewTransaction();
                    self->updateTrackInfo();
                    self->repaint();
                }
            });
    };
    addAndMakeVisible(clearPatternBtn.get());

    for (int t = 0; t < 8; ++t)
    {
        trackBtns[(size_t) t] = std::make_unique<TrackButton>(*this, t);
        addAndMakeVisible(trackBtns[(size_t) t].get());
    }

class ClickableStepsLabel : public juce::Label
{
public:
    ClickableStepsLabel(SequencerDrawer& d) : drawer(d) {}
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        auto& track = drawer.seq.currentPattern().tracks[(size_t) drawer.currentTrack];
        const int delta = (wheel.deltaY > 0.f ? 1 : -1);
        drawer.seq.setTrackLength(drawer.currentTrack, juce::jlimit(1, 64, track.stepCount + delta));
        drawer.updateTrackInfo();
        drawer.repaint();
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.mods.isRightButtonDown())
        {
            juce::PopupMenu m;
            static const int lengths[] = { 8, 12, 16, 24, 32, 48, 64 };
            for (int l : lengths)
                m.addItem(l, juce::String(l) + " Steps");
            m.setLookAndFeel(&getLookAndFeel());
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                            [this](int res)
                            {
                                if (res > 0)
                                {
                                    auto& track = drawer.seq.currentPattern().tracks[(size_t) drawer.currentTrack];
                                    drawer.seq.setTrackLength(drawer.currentTrack, res);
                                    drawer.updateTrackInfo();
                                    drawer.repaint();
                                }
                            });
        }
        else
        {
            auto& track = drawer.seq.currentPattern().tracks[(size_t) drawer.currentTrack];
            int next = 16;
            if (track.stepCount < 16) next = 16;
            else if (track.stepCount < 32) next = 32;
            else if (track.stepCount < 48) next = 48;
            else if (track.stepCount < 64) next = 64;
            else next = 16;
            drawer.seq.setTrackLength(drawer.currentTrack, next);
            drawer.updateTrackInfo();
            drawer.repaint();
        }
    }
private:
    SequencerDrawer& drawer;
};

    stepsDecBtn = std::make_unique<juce::TextButton>("-");
    ui::styleButton(*stepsDecBtn);
    stepsDecBtn->setTooltip("Decrease track length by 1 step");
    stepsDecBtn->onClick = [this]
    {
        auto& track = seq.currentPattern().tracks[(size_t) currentTrack];
        seq.setTrackLength(currentTrack, juce::jlimit(1, 64, track.stepCount - 1));
        updateTrackInfo();
        repaint();
    };
    addAndMakeVisible(stepsDecBtn.get());

    stepsCountLabel = std::make_unique<ClickableStepsLabel>(*this);
    stepsCountLabel->setText("16 STEPS", juce::dontSendNotification);
    stepsCountLabel->setFont(uiFont(10.5f, true));
    stepsCountLabel->setColour(juce::Label::textColourId, ui::accentHot());
    stepsCountLabel->setJustificationType(juce::Justification::centred);
    stepsCountLabel->setTooltip("Track length (1-64 steps). Click or scroll to change");
    addAndMakeVisible(stepsCountLabel.get());

class DrawerPageBtn : public juce::TextButton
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

    stepsIncBtn = std::make_unique<juce::TextButton>("+");
    ui::styleButton(*stepsIncBtn);
    stepsIncBtn->setTooltip("Increase track length by 1 step");
    stepsIncBtn->onClick = [this]
    {
        auto& track = seq.currentPattern().tracks[(size_t) currentTrack];
        seq.setTrackLength(currentTrack, juce::jlimit(1, 64, track.stepCount + 1));
        updateTrackInfo();
        repaint();
    };
    addAndMakeVisible(stepsIncBtn.get());

    speedBtn = std::make_unique<juce::TextButton>("1x");
    ui::styleButton(*speedBtn);
    speedBtn->setTooltip("Track clock speed multiplier/divider (click to choose 1/8x to 8x)");
    speedBtn->onClick = [this] { showTrackSpeedMenu(); };
    addAndMakeVisible(speedBtn.get());

    for (int p = 0; p < 4; ++p)
    {
        auto pb = std::make_unique<DrawerPageBtn>(juce::String(p * 16 + 1) + "-" + juce::String((p + 1) * 16));
        ui::styleButton(*pb);
        pb->setTooltip("Steps " + juce::String(p * 16 + 1) + "-" + juce::String((p + 1) * 16) + " (Right-click to Copy/Paste/Duplicate)");
        pb->onRightClick = [this, p](const juce::MouseEvent& e) { showPageContextMenu(p, e); };
        pb->onClick = [this, p]
        {
            currentPage = p;
            for (int i = 0; i < 4; ++i)
                pageBtns[(size_t) i]->setToggleState(i == p, juce::dontSendNotification);
            for (int s = 0; s < 16; ++s)
                stepBtns[(size_t) s]->stepIndex = currentPage * 16 + s;
            repaint();
        };
        addAndMakeVisible(pb.get());
        pageBtns[(size_t) p] = std::move(pb);
    }
    pageBtns[0]->setToggleState(true, juce::dontSendNotification);

    for (int s = 0; s < 16; ++s)
    {
        stepBtns[(size_t) s] = std::make_unique<StepButton>(*this, s);
        addAndMakeVisible(stepBtns[(size_t) s].get());
    }

    trackInfoLabel = ui::makeLabel("Track 1: Kick", 11.f, ui::accentHot());
    trackInfoLabel->setFont(uiFont(11.f, true));
    addAndMakeVisible(trackInfoLabel.get());

    hintLabel = ui::makeLabel("Click: add or choose.  Drag: copy.  Right-click: erase.  Shift-drag or wheel: velocity.", 10.f, ui::dim());
    addAndMakeVisible(hintLabel.get());

    updateTrackInfo();
    startTimerHz(30);
}

SequencerDrawer::~SequencerDrawer()
{
    stopTimer();
}

void SequencerDrawer::showPageContextMenu(int p, const juce::MouseEvent& e)
{
    juce::PopupMenu menu;
    menu.addSectionHeader("PAGE " + juce::String(p * 16 + 1) + "-" + juce::String((p + 1) * 16) + " (TRACK " + juce::String(currentTrack + 1) + ")");
    menu.addItem(1, "Copy Page (Track " + juce::String(currentTrack + 1) + ")");
    menu.addItem(2, "Paste Page (Track " + juce::String(currentTrack + 1) + ")");
    menu.addItem(3, "Duplicate to Next Page (Track " + juce::String(currentTrack + 1) + ")");
    menu.addItem(4, "Duplicate to All 4 Pages (Track " + juce::String(currentTrack + 1) + ")");
    menu.addItem(6, "Duplicate Track Loop x2 (Double Length)");
    menu.addItem(7, "Duplicate Track Loop x4 (Quadruple Length, e.g. 15 -> 60)");
    menu.addItem(5, "Clear Page (Track " + juce::String(currentTrack + 1) + ")");

    menu.addSeparator();
    menu.addSectionHeader("PAGE " + juce::String(p * 16 + 1) + "-" + juce::String((p + 1) * 16) + " (ALL 8 TRACKS)");
    menu.addItem(11, "Copy Page (All 8 Tracks)");
    menu.addItem(12, "Paste Page (All 8 Tracks)");
    menu.addItem(13, "Duplicate to Next Page (All 8 Tracks)");
    menu.addItem(14, "Duplicate to All 4 Pages (All 8 Tracks)");
    menu.addItem(16, "Duplicate All Tracks Loop x2");
    menu.addItem(17, "Duplicate All Tracks Loop x4");
    menu.addItem(15, "Clear Page (All 8 Tracks)");

    juce::Component::SafePointer<SequencerDrawer> safeThis(this);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(juce::Rectangle<int>(e.getScreenX(), e.getScreenY(), 1, 1)),
        [safeThis, p](int res)
        {
            if (safeThis == nullptr || res == 0) return;
            auto* self = safeThis.getComponent();
            switch (res)
            {
                case 1:  self->seq.copyPage(self->currentTrack, p); break;
                case 2:  self->seq.pastePage(self->currentTrack, p); self->updateTrackInfo(); self->repaint(); break;
                case 3:  self->seq.duplicatePageToNext(self->currentTrack, p); self->updateTrackInfo(); self->repaint(); break;
                case 4:  self->seq.duplicatePageToAll(self->currentTrack, p); self->updateTrackInfo(); self->repaint(); break;
                case 5:  self->seq.clearPage(self->currentTrack, p); self->updateTrackInfo(); self->repaint(); break;
                case 6:  self->seq.duplicateTrackLoop(self->currentTrack, 2); self->updateTrackInfo(); self->repaint(); break;
                case 7:  self->seq.duplicateTrackLoop(self->currentTrack, 4); self->updateTrackInfo(); self->repaint(); break;
                case 11: self->seq.copyAllTracksPage(p); break;
                case 12: self->seq.pasteAllTracksPage(p); self->updateTrackInfo(); self->repaint(); break;
                case 13: self->seq.duplicateAllTracksPageToNext(p); self->updateTrackInfo(); self->repaint(); break;
                case 14: self->seq.duplicateAllTracksPageToAll(p); self->updateTrackInfo(); self->repaint(); break;
                case 15: self->seq.clearAllTracksPage(p); self->updateTrackInfo(); self->repaint(); break;
                case 16: self->seq.duplicateAllTracksLoop(2); self->updateTrackInfo(); self->repaint(); break;
                case 17: self->seq.duplicateAllTracksLoop(4); self->updateTrackInfo(); self->repaint(); break;
                default: break;
            }
        });
}

void SequencerDrawer::showTrackSpeedMenu()
{
    juce::PopupMenu m;
    static const struct { float val; const char* label; } speeds[] = {
        { 0.125f, "1/8x (Slowest)" },
        { 0.25f,  "1/4x" },
        { 0.333f, "1/3x (Triplet Div)" },
        { 0.5f,   "1/2x (Half speed)" },
        { 0.667f, "2/3x" },
        { 0.75f,  "3/4x" },
        { 1.0f,   "1x (Normal)" },
        { 1.25f,  "1.25x" },
        { 1.5f,   "1.5x" },
        { 2.0f,   "2x (Double)" },
        { 3.0f,   "3x (Triple)" },
        { 4.0f,   "4x" },
        { 5.0f,   "5x" },
        { 6.0f,   "6x" },
        { 8.0f,   "8x (Fastest)" }
    };
    const float current = seq.getTrackSpeed(currentTrack);
    for (int i = 0; i < 15; ++i)
    {
        const bool isCur = std::abs(current - speeds[i].val) < 0.02f;
        m.addItem(i + 1, speeds[i].label, true, isCur);
    }
    m.setLookAndFeel(&getLookAndFeel());
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(speedBtn.get()),
        [this](int res)
        {
            if (res > 0 && res <= 15)
            {
                seq.setTrackSpeed(currentTrack, speeds[res - 1].val);
                updateTrackInfo();
                repaint();
            }
        });
}

void SequencerDrawer::setTrack(int t)
{
    currentTrack = juce::jlimit(0, 7, t);
    seq.setSelectedTrack(currentTrack);
    updateTrackInfo();
    for (auto& tb : trackBtns)
        tb->repaint();
    repaint();
}

void SequencerDrawer::updateTrackInfo()
{
    const auto& track = seq.currentPattern().tracks[(size_t) currentTrack];
    const int defPad = track.defaultPad;
    const char bc = (char) ('A' + (defPad / 16));
    const juce::String coord = juce::String::charToString(bc) + juce::String::formatted("%02d", (defPad % 16) + 1);
    if (trackInfoLabel != nullptr)
        trackInfoLabel->setText("Track " + juce::String(currentTrack + 1) + juce::String::fromUTF8("  \xe2\x86\x92  ") + coord + " "
                                + proc.grid().padState(defPad).getProperty("name", "").toString(), juce::dontSendNotification);

    if (stepsCountLabel != nullptr)
    {
        stepsCountLabel->setText(juce::String(track.stepCount) + " STEPS", juce::dontSendNotification);
    }

    if (speedBtn != nullptr)
    {
        const float s = seq.getTrackSpeed(currentTrack);
        auto formatSpd = [](float spd) -> juce::String
        {
            if (std::abs(spd - 0.125f) < 0.01f) return "1/8x";
            if (std::abs(spd - 0.25f)  < 0.01f) return "1/4x";
            if (std::abs(spd - 0.333f) < 0.02f) return "1/3x";
            if (std::abs(spd - 0.5f)   < 0.01f) return "1/2x";
            if (std::abs(spd - 0.667f) < 0.02f) return "2/3x";
            if (std::abs(spd - 0.75f)  < 0.01f) return "3/4x";
            if (std::abs(spd - 1.0f)   < 0.01f) return "1x";
            if (std::abs(spd - 1.25f)  < 0.01f) return "1.25x";
            if (std::abs(spd - 1.5f)   < 0.01f) return "1.5x";
            if (std::abs(spd - 2.0f)   < 0.01f) return "2x";
            if (std::abs(spd - 3.0f)   < 0.01f) return "3x";
            if (std::abs(spd - 4.0f)   < 0.01f) return "4x";
            if (std::abs(spd - 5.0f)   < 0.01f) return "5x";
            if (std::abs(spd - 6.0f)   < 0.01f) return "6x";
            if (std::abs(spd - 8.0f)   < 0.01f) return "8x";
            return juce::String(spd, 1) + "x";
        };
        speedBtn->setButtonText(formatSpd(s));
    }
}

void SequencerDrawer::setUnfolded(bool shouldUnfold)
{
    unfolded = shouldUnfold;
    foldToggleBtn->setButtonText(unfolded ? "HIDE SEQUENCER" : "SHOW SEQUENCER");
    if (onFoldStateChanged)
        onFoldStateChanged(unfolded);
}

void SequencerDrawer::timerCallback()
{
    const int selTrk = seq.selectedTrackIndex();
    if (selTrk != currentTrack)
    {
        currentTrack = juce::jlimit(0, 7, selTrk);
        updateTrackInfo();
        for (auto& tb : trackBtns)
            tb->repaint();
        repaint();
    }

    const int curPat = seq.selectedPatternIndex();
    const uint32_t curVer = seq.getPatternVersion();
    if (curPat != lastActivePattern || curVer != lastPatternVersion)
    {
        lastActivePattern = curPat;
        lastPatternVersion = curVer;
        if (patternCombo != nullptr && patternCombo->getSelectedId() != curPat + 1)
            patternCombo->setSelectedId(curPat + 1, juce::dontSendNotification);
        updateTrackInfo();
        repaint();
    }

    playBtn->setToggleState(seq.isPlaying(), juce::dontSendNotification);
    if (unfolded)
    {
        const int playhead = seq.isPlaying() ? seq.getTrackPlayhead(currentTrack) : -1;
        if (playhead != shownPlayhead)
        {
            for (auto& b : stepBtns)
                if (b->stepIndex == playhead || b->stepIndex == shownPlayhead)
                    b->repaint();
            shownPlayhead = playhead;
        }
    }
}

void SequencerDrawer::paint(juce::Graphics& g)
{
    g.fillAll(ui::panel());
    g.setColour(ui::line().brighter(0.15f));
    g.drawHorizontalLine(0, 0.f, (float) getWidth());
}

void SequencerDrawer::resized()
{
    auto r = getLocalBounds().reduced(8, 0).withTrimmedTop(4);
    auto bar = r.removeFromTop(23);
    const auto place = [&bar](juce::Component& c, int width, int gap = 4) { c.setBounds(bar.removeFromLeft(width)); bar.removeFromLeft(gap); };
    place(*foldToggleBtn, 122, 8);
    place(*playBtn, 44);
    place(*stopBtn, 44);
    place(*tempoLabel, 54, 4);
    place(*patternCombo, 98, 10);
    for (int p = 3; p >= 0; --p)
    {
        pageBtns[(size_t) p]->setBounds(bar.removeFromRight(46));
        if (p > 0) bar.removeFromRight(4);
    }
    bar.removeFromRight(10);
    for (int t = 0; t < 8; ++t)
        trackBtns[(size_t) t]->setBounds(bar.getX() + bar.getWidth() * t / 8, bar.getY(), bar.getWidth() * (t + 1) / 8 - bar.getWidth() * t / 8 - 2, bar.getHeight());

    for (auto* c : std::initializer_list<juce::Component*> { trackInfoLabel.get(), hintLabel.get(), stepsDecBtn.get(), stepsCountLabel.get(), stepsIncBtn.get(), speedBtn.get(), clearPatternBtn.get() })
        c->setVisible(unfolded);
    for (auto& sb : stepBtns)
        sb->setVisible(unfolded);
    if (! unfolded)
        return;

    updateTrackInfo();
    r.removeFromTop(6);
    bar = r.removeFromTop(22);
    clearPatternBtn->setBounds(bar.removeFromRight(56));
    bar.removeFromRight(8);
    speedBtn->setBounds(bar.removeFromRight(46));
    bar.removeFromRight(8);
    stepsIncBtn->setBounds(bar.removeFromRight(24));
    stepsCountLabel->setBounds(bar.removeFromRight(66));
    stepsDecBtn->setBounds(bar.removeFromRight(24));
    bar.removeFromRight(10);
    trackInfoLabel->setBounds(bar.removeFromLeft(210));
    hintLabel->setBounds(bar);

    r.removeFromTop(6);
    r.removeFromBottom(7);
    for (int s = 0; s < 16; ++s)
    {
        const int space = r.getWidth() - 12;
        stepBtns[(size_t) s]->setBounds(r.getX() + space * s / 16 + (s / 4) * 4, r.getY(), space * (s + 1) / 16 - space * s / 16 - 3, r.getHeight());
    }
}

// ---------------------------------------------------------------------------
// TrackButton Implementation
// ---------------------------------------------------------------------------
SequencerDrawer::TrackButton::TrackButton(SequencerDrawer& d, int track)
    : trackIndex(track), owner(d)
{
}

void SequencerDrawer::TrackButton::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool isSelected = owner.currentTrack == trackIndex;
    g.setColour(isSelected ? ui::activeFill() : (isHovered ? ui::panelHover() : ui::panelHi()));
    g.fillRoundedRectangle(r, 4.f);
    g.setColour(isSelected ? ui::accent().withAlpha(0.7f) : ui::line());
    g.drawRoundedRectangle(r, 4.f, 1.f);
    g.setFont(uiFont(11.f, true));
    g.setColour(isSelected ? ui::accentHot() : (isHovered ? ui::txt() : ui::dim()));
    g.drawText("T" + juce::String(trackIndex + 1), r, juce::Justification::centred);
}

void SequencerDrawer::TrackButton::mouseEnter(const juce::MouseEvent&) { isHovered = true; repaint(); }
void SequencerDrawer::TrackButton::mouseExit(const juce::MouseEvent&)  { isHovered = false; repaint(); }
void SequencerDrawer::TrackButton::mouseDown(const juce::MouseEvent& e)
{
    owner.setTrack(trackIndex);
    if (!e.mods.isPopupMenu()) return;
    juce::PopupMenu menu;
    menu.addItem(1, "Copy track");
    menu.addItem(2, "Paste track", owner.seq.hasTrackClipboard());
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
        [self = juce::Component::SafePointer<TrackButton>(this)](int result)
        {
            if (!self) return;
            if (result == 1) self->owner.seq.copyTrack(self->trackIndex);
            if (result == 2) self->owner.seq.pasteTrack(self->trackIndex);
            self->owner.updateTrackInfo();
            self->owner.repaint();
        });
}

// ---------------------------------------------------------------------------
// StepButton Implementation
// ---------------------------------------------------------------------------
SequencerDrawer::StepButton::StepButton(SequencerDrawer& d, int s)
    : stepIndex(s), owner(d)
{
}

void SequencerDrawer::StepButton::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const auto& track = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
    const auto& step = track.steps[(size_t) stepIndex];
    if (stepIndex >= track.stepCount)
    {
        g.setColour(ui::line().withAlpha(0.45f)); // beyond the track's length
        g.drawRoundedRectangle(r, 4.f, 1.f);
        return;
    }
    const bool playing = owner.seq.isPlaying() && owner.seq.getTrackPlayhead(owner.currentTrack) == stepIndex;
    const bool chosen = owner.selectedStep == stepIndex;

    g.setColour(isHoveredTarget ? ui::activeFill() : (stepIndex % 4 == 0 ? ui::panelHover() : ui::panelHi()));
    g.fillRoundedRectangle(r, 4.f);
    if (step.active)
    {
        // The height is the velocity
        g.setColour(ui::accent().withAlpha(0.2f));
        g.fillRoundedRectangle(r, 4.f);
        const auto inner = r.reduced(2.f);
        g.setColour(ui::accent().withAlpha(playing ? 0.95f : 0.7f));
        g.fillRoundedRectangle(inner.withTop(inner.getBottom() - juce::jlimit(0.05f, 1.f, step.velocity) * inner.getHeight()), 3.f);
    }
    auto text = r.reduced(4.f);
    const auto tag = [&](const juce::String& s, float height, float size, juce::Colour c)
    {
        auto line = text.removeFromTop(height);
        if (step.active)
        {
            g.setColour(ui::well().withAlpha(0.7f));
            g.fillRoundedRectangle(line.reduced(0.f, 0.5f), 2.f);
        }
        g.setFont(uiFont(size, true));
        g.setColour(c);
        g.drawFittedText(s, line.toNearestInt(), juce::Justification::centred, 1, 0.7f);
        text.removeFromTop(2.f);
    };
    tag(juce::String(stepIndex + 1), 13.f, 9.5f, ui::dim());
    if (step.active)
    {
        tag(padName(step.padOverride >= 0 ? step.padOverride : track.defaultPad), 16.f, 11.5f, ui::txt());
        if (step.hasLocks && ((step.lockMask & ~StepLockFlags::LOCK_FLAG_PAD_OVERRIDE) != 0 || step.ratchet > 1))
            tag(step.ratchet > 1 ? juce::String(step.ratchet) + "x" : juce::String("LOCK"), 13.f, 9.f, ui::accentHot());
    }
    if (playing)
    {
        g.setColour(ui::accentHot());
        g.fillRoundedRectangle(r.getX(), r.getY(), r.getWidth(), 3.f, 1.5f);
    }
    g.setColour(chosen || isHoveredTarget ? ui::accentHot() : ui::line().brighter(0.1f));
    g.drawRoundedRectangle(chosen ? r.reduced(0.5f) : r, 4.f, chosen ? 2.f : 1.f);
}

void SequencerDrawer::StepButton::mouseDown(const juce::MouseEvent& e)
{
    auto& track = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
    auto& step = track.steps[(size_t) stepIndex];

    if (e.mods.isPopupMenu())
    {
        const bool wasActive = step.active;
        owner.seq.setStepActive(owner.currentTrack, stepIndex, false);
        if (wasActive && owner.onStepDeactivated)
            owner.onStepDeactivated(owner.currentTrack, stepIndex);
        owner.repaint();
        return;
    }

    if (e.mods.isAltDown())
    {
        owner.selectedStep = stepIndex;
        const int targetPad = (step.padOverride >= 0) ? step.padOverride : track.defaultPad;
        if (owner.onStepClicked)
            owner.onStepClicked(owner.currentTrack, stepIndex, targetPad);
        owner.repaint();
        return;
    }

    owner.seq.beginEditGesture();
    velocityAtStart = step.velocity;
    const bool isPadEditOpen = (owner.isPadEditActive && owner.isPadEditActive());

    if (! step.active)
    {
        const int editingStep = (owner.getEditingStep) ? owner.getEditingStep() : -1;
        const int targetPad = (owner.getActivePad) ? owner.getActivePad() : track.defaultPad;

        if (isPadEditOpen && editingStep >= 0 && editingStep < (int) track.steps.size() && editingStep != stepIndex)
        {
            owner.seq.copyStep(owner.currentTrack, editingStep, stepIndex);
        }
        else
        {
            owner.seq.setStepActiveWithPad(owner.currentTrack, stepIndex, true, targetPad);
            owner.seq.setStepVelocity(owner.currentTrack, stepIndex, 0.85f);
        }

        owner.selectedStep = stepIndex;
        owner.repaint();

        const int finalPad = (track.steps[(size_t) stepIndex].padOverride >= 0)
                                 ? track.steps[(size_t) stepIndex].padOverride
                                 : track.defaultPad;

        if (owner.onStepClicked)
            owner.onStepClicked(owner.currentTrack, stepIndex, finalPad);
    }
    else
    {
        owner.selectedStep = stepIndex;
        const int targetPad = (step.padOverride >= 0) ? step.padOverride : track.defaultPad;
        if (owner.onStepClicked)
            owner.onStepClicked(owner.currentTrack, stepIndex, targetPad);
        owner.repaint();
    }
}

void SequencerDrawer::StepButton::mouseDrag(const juce::MouseEvent& e)
{
    if (! e.mods.isLeftButtonDown())
        return;
    if (e.mods.isShiftDown())
    {
        auto& track = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
        auto& step = track.steps[(size_t) stepIndex];
        if (step.active)
        {
            owner.seq.setStepVelocity(owner.currentTrack, stepIndex,
                                      juce::jlimit(0.05f, 1.0f, velocityAtStart - (float) e.getDistanceFromDragStartY() / (float) juce::jmax(40, getHeight())));
            repaint();
        }
        return;
    }

    if (e.getDistanceFromDragStart() > 6)
    {
        if (auto* dragContainer = juce::DragAndDropContainer::findParentDragContainerFor(this))
        {
            if (! dragContainer->isDragAndDropActive())
            {
                auto& track = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
                const auto& step = track.steps[(size_t) stepIndex];
                if (step.active)
                {
                    const juce::String desc = "f64step:" + juce::String(owner.currentTrack) + ":" + juce::String(stepIndex);
                    auto snap = createComponentSnapshot(getLocalBounds(), false, 1.0f);
                    dragContainer->startDragging(desc, this, juce::ScaledImage(snap), true);
                }
            }
        }
    }
}

void SequencerDrawer::StepButton::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    auto& track = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
    auto& step = track.steps[(size_t) stepIndex];
    if (step.active)
    {
        const float delta = (wheel.deltaY > 0.f ? 0.05f : -0.05f);
        owner.seq.setStepVelocity(owner.currentTrack, stepIndex, juce::jlimit(0.05f, 1.0f, step.velocity + delta));
        repaint();
    }
}

bool SequencerDrawer::StepButton::isInterestedInDragSource(const SourceDetails& details)
{
    const auto d = details.description.toString();
    return d.startsWith("f64pad:") || d.startsWith("f64step:");
}

void SequencerDrawer::StepButton::itemDragEnter(const SourceDetails&)
{
    isHoveredTarget = true;
    repaint();
}

void SequencerDrawer::StepButton::itemDragExit(const SourceDetails&)
{
    isHoveredTarget = false;
    repaint();
}

void SequencerDrawer::StepButton::itemDropped(const SourceDetails& details)
{
    owner.seq.endEditGesture();
    isHoveredTarget = false;
    const auto d = details.description.toString();
    if (d.startsWith("f64pad:"))
    {
        const int padNumber = d.fromFirstOccurrenceOf("f64pad:", false, false).getIntValue();
        auto& track = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
        auto& step = track.steps[(size_t) stepIndex];
        owner.seq.setStepActiveWithPad(owner.currentTrack, stepIndex, true, padNumber);
        owner.repaint();

        // Audition the assigned pad without switching page away from current mode
        const int targetPad = (step.padOverride >= 0) ? step.padOverride : track.defaultPad;
        owner.proc.triggerAudition(targetPad, step.velocity > 0.05f ? step.velocity : 0.85f);
    }
    else if (d.startsWith("f64step:"))
    {
        auto rest = d.fromFirstOccurrenceOf("f64step:", false, false);
        auto parts = juce::StringArray::fromTokens(rest, ":", "");
        if (parts.size() >= 2)
        {
            const int srcTrack = parts[0].getIntValue();
            const int srcStep  = parts[1].getIntValue();
            if (srcTrack >= 0 && srcTrack < 8 && srcStep >= 0 && srcStep < 64)
            {
                const auto srcStepData = owner.seq.currentPattern().tracks[(size_t) srcTrack].steps[(size_t) srcStep];
                auto& dstTrack = owner.seq.currentPattern().tracks[(size_t) owner.currentTrack];
                owner.seq.setStepData(owner.currentTrack, stepIndex, srcStepData);
                owner.selectedStep = stepIndex;
                owner.repaint();

                // Audition the copied step without forcing page switch
                const int targetPad = (srcStepData.padOverride >= 0) ? srcStepData.padOverride : dstTrack.defaultPad;
                if (srcStepData.hasLocks)
                    owner.proc.triggerStepAudition(targetPad, srcStepData.velocity > 0.05f ? srcStepData.velocity : 0.85f, srcStepData);
                else
                    owner.proc.triggerAudition(targetPad, srcStepData.velocity > 0.05f ? srcStepData.velocity : 0.85f);
            }
        }
    }
}

} // namespace f64
