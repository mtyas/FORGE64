#include "SequencerPage.h"
#include "SequencerRecordControl.h"
#include "../PluginProcessor.h"
#include "../Presets/SequencePresetManager.h"
#include "../Engine/StepLockOperations.h"
#include "../Engine/ValueText.h"

namespace f64 {

// ---------------------------------------------------------------------------
// StepButton
// ---------------------------------------------------------------------------
class SequencerPage::StepButton : public juce::Component, public juce::TooltipClient
{
public:
    StepButton(SequencerPage& owner_, int trackIdx_, int stepIdx_)
        : owner(owner_), trackIdx(trackIdx_), stepIdx(stepIdx_) {}

    void setStepIndex(int newStepIdx)
    {
        if (stepIdx != newStepIdx)
        {
            stepIdx = newStepIdx;
            repaint();
        }
    }

    int getStepIndex() const { return stepIdx; }

    void paint(juce::Graphics& g) override
    {
        const auto& trk = owner.seq.currentPattern().tracks[(size_t) trackIdx];
        const bool isInRange = (stepIdx < trk.stepCount);
        const auto& s = trk.steps[(size_t) stepIdx];

        const auto r = getLocalBounds().toFloat().reduced(1.f);
        if (! isInRange)
        {
            // Beyond the track's length
            g.setColour(ui::line().withAlpha(0.35f));
            g.drawRoundedRectangle(r.reduced(0.5f), 3.f, 1.f);
            return;
        }

        const bool playing = owner.seq.isPlaying() && owner.seq.getTrackPlayhead(trackIdx) == stepIdx;
        g.setColour(stepIdx % 4 == 0 ? ui::panelHover() : ui::panelHi().interpolatedWith(ui::panel(), 0.35f));
        g.fillRoundedRectangle(r, 3.f);

        if (s.active)
        {
            // What the chosen view shows: a bar from the bottom, or one that grows from the middle
            using P = SequencerPage;
            const auto percent = [](float v) { return juce::String(juce::roundToInt(v * 100.f)) + "%"; };
            const auto plus = [](int v) { return (v > 0 ? "+" : "") + juce::String(v); };
            float amount = 1.f;       // 0..1, or -1..1 for a two-sided one
            bool twoSided = false, sideways = false;
            juce::String text;
            switch (owner.getLockViewMode())
            {
                case P::LOCK_VIEW_PROBABILITY: amount = s.probability; text = percent(s.probability); break;
                case P::LOCK_VIEW_MICROTIMING: amount = s.microtiming * 2.f; twoSided = true; text = plus(juce::roundToInt(s.microtiming * 100.f)); break;
                case P::LOCK_VIEW_PITCH:       amount = s.pLockPitch / 24.f; twoSided = true; text = plus(juce::roundToInt(s.pLockPitch)); break;
                case P::LOCK_VIEW_DECAY:       amount = (s.pLockDecay - 0.05f) / 4.95f; text = juce::String(s.pLockDecay, 1) + "x"; break;
                case P::LOCK_VIEW_DRIVE:       amount = s.pLockDrive; text = percent(s.pLockDrive); break;
                case P::LOCK_VIEW_LEVEL:       amount = s.pLockLevel / 1.5f; text = percent(s.pLockLevel); break;
                case P::LOCK_VIEW_PAN:
                {
                    amount = s.pLockPan; twoSided = sideways = true;
                    const int pan = juce::roundToInt(std::abs(s.pLockPan) * 100.f);
                    text = pan == 0 ? juce::String("C") : (s.pLockPan < 0.f ? "L" : "R") + juce::String(pan);
                    break;
                }
                case P::LOCK_VIEW_RATCHET:     amount = (float) s.ratchet / 8.f; text = juce::String(s.ratchet) + "x"; break;
                case P::LOCK_VIEW_CONDITION:   amount = s.condition == StepCondition::Always ? 0.15f : 1.f;
                                               text = s.condition == StepCondition::Always ? juce::String("ALL") : juce::String(StepCondition::shortName(s.condition)); break;
                case P::LOCK_VIEW_VELOCITY:
                default:                       amount = s.velocity; text = percent(s.velocity); break;
            }

            g.setColour(ui::accent().withAlpha(0.22f));
            g.fillRoundedRectangle(r, 3.f);
            const auto inner = r.reduced(2.f);
            auto bar = inner;
            if (! twoSided)
                bar = inner.withTop(inner.getBottom() - juce::jmax(3.f, juce::jlimit(0.f, 1.f, amount) * inner.getHeight()));
            else if (sideways)
            {
                const float w = juce::jlimit(-1.f, 1.f, amount) * inner.getWidth() * 0.5f;
                bar = inner.withX(inner.getCentreX() + juce::jmin(w, 0.f) - 1.f).withWidth(std::abs(w) + 2.f);
            }
            else
            {
                const float h = juce::jlimit(-1.f, 1.f, amount) * inner.getHeight() * 0.5f;
                bar = inner.withY(inner.getCentreY() - juce::jmax(h, 0.f) - 1.f).withHeight(std::abs(h) + 2.f);
            }
            g.setColour(ui::accent().withMultipliedAlpha(playing ? 1.f : 0.82f));
            g.fillRoundedRectangle(bar, 2.f);

            if (owner.getLockViewMode() == P::LOCK_VIEW_RATCHET && s.ratchet > 1)
            {
                g.setColour(ui::well());
                for (int k = 1; k < s.ratchet; ++k)
                    g.fillRect(inner.getX() + (float) k * inner.getWidth() / (float) s.ratchet - 0.5f, bar.getY(), 1.f, bar.getHeight());
            }

            // The value stands on a dark strip, readable on any bar
            auto strip = r.reduced(2.f).withSizeKeepingCentre(r.getWidth() - 4.f, 14.f);
            g.setColour(ui::well().withAlpha(0.72f));
            g.fillRoundedRectangle(strip, 2.f);
            g.setColour(ui::txt());
            g.setFont(uiFont(10.f, true));
            g.drawFittedText(text, strip.toNearestInt(), juce::Justification::centred, 1, 0.7f);

            // Marks for what the chosen view does not show
            juce::StringArray marks;
            if (s.ratchet > 1 && owner.getLockViewMode() != P::LOCK_VIEW_RATCHET) marks.add(juce::String(s.ratchet) + "x");
            if (s.condition != StepCondition::Always && owner.getLockViewMode() != P::LOCK_VIEW_CONDITION) marks.add(StepCondition::shortName(s.condition));
            if (! marks.isEmpty())
            {
                auto line = r.reduced(2.f).removeFromTop(12.f);
                g.setColour(ui::well().withAlpha(0.72f));
                g.fillRoundedRectangle(line, 2.f);
                g.setFont(uiFont(9.f, true));
                g.setColour(ui::accentHot());
                g.drawFittedText(marks.joinIntoString(" "), line.toNearestInt(), juce::Justification::centred, 1, 0.6f);
            }
            if (s.hasLocks && (s.lockMask & ~StepLockFlags::LOCK_FLAG_PAD_OVERRIDE) != 0)
            {
                g.setColour(ui::well());
                g.fillEllipse(r.getRight() - 8.5f, r.getBottom() - 8.5f, 6.f, 6.f);
                g.setColour(ui::accentHot());
                g.fillEllipse(r.getRight() - 7.5f, r.getBottom() - 7.5f, 4.f, 4.f);
            }
        }

        if (playing)
        {
            g.setColour(ui::accentHot().withAlpha(0.12f));
            g.fillRoundedRectangle(r, 3.f);
            g.setColour(ui::accentHot());
            g.fillRoundedRectangle(r.getX(), r.getY(), r.getWidth(), 3.f, 1.5f);
        }
        g.setColour(isMouseOver() ? ui::accentHot().withAlpha(0.7f) : ui::line());
        g.drawRoundedRectangle(r.reduced(0.5f), 3.f, 1.f);
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

    juce::String getTooltip() override
    {
        static const char* names[] = { "velocity", "chance to play", "timing (up is later)", "pitch", "decay", "drive", "level", "pan (sideways)", "repeats", "condition" };
        return "Click to add or remove this step. Drag or turn the wheel for its " + juce::String(names[(int) owner.getLockViewMode()])
             + ". Right-click for all of its settings.";
    }

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    SequencerPage& owner;
    int trackIdx, stepIdx;
    float dragStartVal = 0.85f;
    float dragStartY = 0.f;
    float dragStartX = 0.f;
    bool wasActiveOnDown = false;
};

// ---------------------------------------------------------------------------
// P-Lock Popover
// ---------------------------------------------------------------------------
class SequencerPage::PLockPopover : public juce::Component
{
public:
    explicit PLockPopover(SequencerPage& owner_) : owner(owner_)
    {
        title = ui::makeLabel("STEP SETTINGS", 12.f, ui::accentHot());
        title->setFont(uiFont(12.f, true));
        addAndMakeVisible(title.get());

        padCombo = std::make_unique<juce::ComboBox>();
        ui::styleCombo(*padCombo);
        padCombo->addItem("Default Track Pad", 1);
        for (int p = 0; p < kNumPads; ++p)
        {
            const int b = p / 16;
            const char bc = (char) ('A' + b);
            padCombo->addItem("Pad " + juce::String::charToString(bc) + juce::String::formatted("%02d", (p % 16) + 1), p + 2);
        }
        padCombo->onChange = [this] { applyChanges(); };
        addAndMakeVisible(padCombo.get());

        auto makeSlider = [&](std::unique_ptr<juce::Slider>& sl, std::unique_ptr<juce::Label>& lb,
                              const char* name, float minV, float maxV, float def)
        {
            sl = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
            sl->setRange(minV, maxV, 0.01);
            sl->setValue(def, juce::dontSendNotification);
            sl->setDoubleClickReturnValue(true, def);
            sl->setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 20);
            sl->onValueChange = [this] { applyChanges(); };
            addAndMakeVisible(sl.get());

            lb = ui::makeLabel(name, 11.f, ui::dim());
            addAndMakeVisible(lb.get());
        };

        makeSlider(velSlider, velLabel, "Velocity", 0.05f, 1.0f, 0.85f);
        makeSlider(probSlider, probLabel, "Chance", 0.0f, 1.0f, 1.0f);
        makeSlider(mtimeSlider, mtimeLabel, "Timing", -0.5f, 0.5f, 0.0f);
        makeSlider(pitchSlider, pitchLabel, "Pitch", -24.f, 24.f, 0.0f);
        makeSlider(decaySlider, decayLabel, "Decay", 0.1f, 4.0f, 1.0f);
        makeSlider(toneSlider, toneLabel, "Tone", 0.0f, 1.0f, 0.5f);
        makeSlider(driveSlider, driveLabel, "Drive", 0.0f, 1.0f, 0.0f);
        makeSlider(levelSlider, levelLabel, "Level", 0.0f, 1.5f, 1.0f);
        makeSlider(panSlider, panLabel, "Pan", -1.0f, 1.0f, 0.0f);
        makeSlider(sendASlider, sendALabel, "Aux 1 send", 0.0f, 1.0f, 0.0f);
        const auto units = [](juce::Slider& sl, std::function<juce::String(float)> write)
        {
            sl.textFromValueFunction = [write](double v) { return write((float) v); };
            sl.valueFromTextFunction = [&sl, write](const juce::String& text)
            {
                return sl.proportionOfLengthToValue(ValueText::positionOf(text, [&](double at) { return write((float) sl.proportionOfLengthToValue(at)); }));
            };
            sl.updateText();
        };
        const auto percent = [](float v) { return ValueText::number(v * 100.f, 0) + "%"; };
        for (auto* sl : { velSlider.get(), probSlider.get(), toneSlider.get(), driveSlider.get(), levelSlider.get(), sendASlider.get() }) units(*sl, percent);
        units(*mtimeSlider, [](float v) { return ValueText::signedNumber(v * 100.f, 0) + "%"; });
        units(*pitchSlider, [](float v) { return ValueText::signedNumber(v, 1) + " st"; });
        units(*decaySlider, [](float v) { return ValueText::number(v, 2) + "x"; });
        units(*panSlider, [](float v) { return ValueText::write(ValueText::Unit::Pan, v); });

        ratchetCombo = std::make_unique<juce::ComboBox>();
        ui::styleCombo(*ratchetCombo);
        ratchetCombo->addItem("1x (Normal)", 1);
        ratchetCombo->addItem("2x (Roll)", 2);
        ratchetCombo->addItem("3x (Triplet)", 3);
        ratchetCombo->addItem("4x (Rapid)", 4);
        for (int k = 5; k <= 8; ++k) ratchetCombo->addItem(juce::String(k) + "x", k);
        ratchetCombo->onChange = [this] { applyChanges(); };
        addAndMakeVisible(ratchetCombo.get());

        ui::styleCombo(conditionCombo);
        conditionCombo.setTooltip("When this step plays, counted in times round its track");
        for (int k = 0; k < StepCondition::count; ++k) conditionCombo.addItem(StepCondition::longName(k), k + 1);
        conditionCombo.onChange = [this] { applyChanges(); };
        addAndMakeVisible(conditionCombo);

        clearBtn = std::make_unique<juce::TextButton>("Clear Locks");
        ui::styleButton(*clearBtn);
        clearBtn->onClick = [this]
        {
            if (curTrack >= 0 && curStep >= 0)
            {
                auto s = owner.seq.currentPattern().tracks[(size_t) curTrack].steps[(size_t) curStep];
                s.clearLocks();
                s.ratchet = 1;
                s.microtiming = 0.f;
                s.probability = 1.f;
                owner.seq.setStepData(curTrack, curStep, s);
                openForStep(curTrack, curStep);
                owner.repaint();
            }
        };
        addAndMakeVisible(clearBtn.get());

        closeBtn = std::make_unique<juce::TextButton>("Done");
        ui::styleButton(*closeBtn);
        closeBtn->onClick = [this] { setVisible(false); };
        addAndMakeVisible(closeBtn.get());
    }

    void openForStep(int t, int s)
    {
        curTrack = t; curStep = s;
        const auto& st = owner.seq.currentPattern().tracks[(size_t) t].steps[(size_t) s];

        title->setText("Track " + juce::String(t + 1) + ", step " + juce::String(s + 1), juce::dontSendNotification);
        padCombo->setSelectedId(st.padOverride < 0 ? 1 : st.padOverride + 2, juce::dontSendNotification);
        velSlider->setValue(st.velocity, juce::dontSendNotification);
        probSlider->setValue(st.probability, juce::dontSendNotification);
        mtimeSlider->setValue(st.microtiming, juce::dontSendNotification);
        ratchetCombo->setSelectedId(st.ratchet, juce::dontSendNotification);
        conditionCombo.setSelectedId(st.condition + 1, juce::dontSendNotification);

        pitchSlider->setValue(st.pLockPitch, juce::dontSendNotification);
        decaySlider->setValue(st.pLockDecay, juce::dontSendNotification);
        toneSlider->setValue(st.pLockTone, juce::dontSendNotification);
        driveSlider->setValue(st.pLockDrive, juce::dontSendNotification);
        levelSlider->setValue(st.pLockLevel, juce::dontSendNotification);
        panSlider->setValue(st.pLockPan, juce::dontSendNotification);
        sendASlider->setValue(st.pLockSendA, juce::dontSendNotification);

        setBounds(owner.getLocalBounds().withSizeKeepingCentre(380, 424));
        setVisible(true);
        toFront(true);
    }

    void applyChanges()
    {
        if (curTrack < 0 || curStep < 0) return;
        auto s = owner.seq.currentPattern().tracks[(size_t) curTrack].steps[(size_t) curStep];
        s.active = true;
        const int pId = padCombo->getSelectedId();
        s.padOverride = (pId <= 1) ? -1 : (pId - 2);
        s.velocity = (float) velSlider->getValue();
        s.probability = (float) probSlider->getValue();
        s.microtiming = (float) mtimeSlider->getValue();
        s.ratchet = ratchetCombo->getSelectedId();
        s.condition = conditionCombo.getSelectedId() - 1;

        s.pLockPitch = (float) pitchSlider->getValue();
        s.pLockDecay = (float) decaySlider->getValue();
        s.pLockTone  = (float) toneSlider->getValue();
        s.pLockDrive = (float) driveSlider->getValue();
        s.pLockLevel = (float) levelSlider->getValue();
        s.pLockPan   = (float) panSlider->getValue();
        s.pLockSendA = (float) sendASlider->getValue();

        uint64_t mask = 0;
        if (std::abs(s.pLockPitch) > 0.01f) mask |= StepLockFlags::LOCK_FLAG_PITCH;
        if (std::abs(s.pLockDecay - 1.0f) > 0.01f) mask |= StepLockFlags::LOCK_FLAG_DECAY;
        if (s.pLockDrive > 0.01f) mask |= StepLockFlags::LOCK_FLAG_DRIVE;
        if (std::abs(s.pLockTone - 0.5f) > 0.01f) mask |= StepLockFlags::LOCK_FLAG_TONE;
        if (std::abs(s.pLockLevel - 1.0f) > 0.01f) mask |= StepLockFlags::LOCK_FLAG_LEVEL;
        if (std::abs(s.pLockPan) > 0.01f) mask |= StepLockFlags::LOCK_FLAG_PAN;
        if (s.pLockSendA > 0.01f) mask |= StepLockFlags::LOCK_FLAG_SEND_A;
        const uint64_t paramMask = mask;
        if (s.padOverride >= 0 && s.padOverride != owner.seq.currentPattern().tracks[(size_t) curTrack].defaultPad)
            mask |= StepLockFlags::LOCK_FLAG_PAD_OVERRIDE;
        s.lockMask = mask;
        s.hasLocks = (paramMask != 0 || s.ratchet > 1);
        owner.seq.setStepData(curTrack, curStep, s);
        owner.repaint();
    }

    void paint(juce::Graphics& g) override
    {
        ui::drawForgedPlate(g, getLocalBounds().toFloat().reduced(0.5f), 6.f, true);
    }

    void resized() override
    {
        title->setBounds(14, 10, 320, 20);
        closeBtn->setBounds(getWidth() - 70, 10, 56, 22);

        int y = 36;
        auto row = [&](std::unique_ptr<juce::Label>& lb, std::unique_ptr<juce::Slider>& sl)
        {
            lb->setBounds(14, y, 80, 20);
            sl->setBounds(96, y, getWidth() - 110, 20);
            y += 24;
        };

        padCombo->setBounds(14, y, getWidth() - 28, 22); y += 28;
        row(velLabel, velSlider);
        row(probLabel, probSlider);
        row(mtimeLabel, mtimeSlider);

        ratchetCombo->setBounds(14, y, 110, 22);
        conditionCombo.setBounds(130, y, getWidth() - 144, 22); y += 28;
        row(pitchLabel, pitchSlider);
        row(decayLabel, decaySlider);
        row(toneLabel, toneSlider);
        row(driveLabel, driveSlider);
        row(levelLabel, levelSlider);
        row(panLabel, panSlider);
        row(sendALabel, sendASlider);

        clearBtn->setBounds(14, y + 6, 120, 24);
    }

    SequencerPage& owner;
    int curTrack = -1, curStep = -1;
    std::unique_ptr<juce::Label> title, velLabel, probLabel, mtimeLabel, pitchLabel, decayLabel, toneLabel, driveLabel, levelLabel, panLabel, sendALabel;
    std::unique_ptr<juce::ComboBox> padCombo, ratchetCombo;
    juce::ComboBox conditionCombo;
    std::unique_ptr<juce::Slider> velSlider, probSlider, mtimeSlider, pitchSlider, decaySlider, toneSlider, driveSlider, levelSlider, panSlider, sendASlider;
    std::unique_ptr<juce::TextButton> clearBtn, closeBtn;
};

void SequencerPage::StepButton::mouseDown(const juce::MouseEvent& e)
{
    owner.seq.setSelectedTrack(trackIdx);
    owner.repaint();

    if (e.mods.isPopupMenu() || e.mods.isAltDown())
    {
        owner.popoverTrack = trackIdx;
        owner.popoverStep = stepIdx;
        if (owner.pLockPopover)
            owner.pLockPopover->openForStep(trackIdx, stepIdx);
        return;
    }

    owner.seq.beginEditGesture();
    const auto& trk = owner.seq.currentPattern().tracks[(size_t) trackIdx];
    const auto& s = trk.steps[(size_t) stepIdx];
    wasActiveOnDown = s.active;
    dragStartY = (float) e.position.y;
    dragStartX = (float) e.position.x;

    if (! wasActiveOnDown)
    {
        const int targetPad = (owner.getActivePad) ? owner.getActivePad() : trk.defaultPad;
        owner.seq.setStepActiveWithPad(trackIdx, stepIdx, true, targetPad);
        switch (owner.getLockViewMode())
        {
            case SequencerPage::LOCK_VIEW_RATCHET: owner.seq.setStepRatchet(trackIdx, stepIdx, 1); break;
            case SequencerPage::LOCK_VIEW_CONDITION: owner.seq.setStepCondition(trackIdx, stepIdx, StepCondition::Always); break;
            case SequencerPage::LOCK_VIEW_PROBABILITY: owner.seq.setStepProbability(trackIdx, stepIdx, 1.0f); break;
            case SequencerPage::LOCK_VIEW_MICROTIMING: owner.seq.setStepMicrotiming(trackIdx, stepIdx, 0.0f); break;
            case SequencerPage::LOCK_VIEW_PITCH:       owner.seq.setStepPitch(trackIdx, stepIdx, 0.0f); break;
            case SequencerPage::LOCK_VIEW_DECAY:       owner.seq.setStepDecay(trackIdx, stepIdx, 1.0f); break;
            case SequencerPage::LOCK_VIEW_DRIVE:       owner.seq.setStepDrive(trackIdx, stepIdx, 0.0f); break;
            case SequencerPage::LOCK_VIEW_LEVEL:       owner.seq.setStepLevel(trackIdx, stepIdx, 1.0f); break;
            case SequencerPage::LOCK_VIEW_PAN:         owner.seq.setStepPan(trackIdx, stepIdx, 0.0f); break;
            case SequencerPage::LOCK_VIEW_VELOCITY:
            default:                                   owner.seq.setStepVelocity(trackIdx, stepIdx, 0.85f); break;
        }
    }

    switch (owner.getLockViewMode())
    {
        case SequencerPage::LOCK_VIEW_RATCHET: dragStartVal = (float)s.ratchet; break;
        case SequencerPage::LOCK_VIEW_CONDITION: dragStartVal = (float) s.condition; break;
        case SequencerPage::LOCK_VIEW_PROBABILITY: dragStartVal = s.probability; break;
        case SequencerPage::LOCK_VIEW_MICROTIMING: dragStartVal = s.microtiming; break;
        case SequencerPage::LOCK_VIEW_PITCH:       dragStartVal = s.pLockPitch; break;
        case SequencerPage::LOCK_VIEW_DECAY:       dragStartVal = s.pLockDecay; break;
        case SequencerPage::LOCK_VIEW_DRIVE:       dragStartVal = s.pLockDrive; break;
        case SequencerPage::LOCK_VIEW_LEVEL:       dragStartVal = s.pLockLevel; break;
        case SequencerPage::LOCK_VIEW_PAN:         dragStartVal = s.pLockPan; break;
        case SequencerPage::LOCK_VIEW_VELOCITY:
        default:                                   dragStartVal = s.velocity; break;
    }

    repaint();
}

void SequencerPage::StepButton::mouseDrag(const juce::MouseEvent& e)
{
    const auto& trk = owner.seq.currentPattern().tracks[(size_t) trackIdx];
    if (trk.steps[(size_t) stepIdx].active)
    {
        const float deltaY = dragStartY - (float) e.position.y;
        const float deltaX = (float) e.position.x - dragStartX;
        switch (owner.getLockViewMode())
        {
            case SequencerPage::LOCK_VIEW_RATCHET:
                owner.seq.setStepRatchet(trackIdx, stepIdx, (int)std::round(dragStartVal + deltaY / 12.f));
                break;
            case SequencerPage::LOCK_VIEW_CONDITION:
                owner.seq.setStepCondition(trackIdx, stepIdx, (int) std::round(dragStartVal + deltaY / 10.f));
                break;
            case SequencerPage::LOCK_VIEW_PROBABILITY:
            {
                const float newProb = juce::jlimit(0.0f, 1.0f, dragStartVal + deltaY / 80.0f);
                owner.seq.setStepProbability(trackIdx, stepIdx, newProb);
                break;
            }
            case SequencerPage::LOCK_VIEW_MICROTIMING:
            {
                const float newMicro = juce::jlimit(-0.5f, 0.5f, dragStartVal + deltaY / 120.0f);
                owner.seq.setStepMicrotiming(trackIdx, stepIdx, newMicro);
                break;
            }
            case SequencerPage::LOCK_VIEW_PITCH:
            {
                const float newPitch = std::round(juce::jlimit(-24.0f, 24.0f, dragStartVal + deltaY * (24.0f / 80.0f)));
                owner.seq.setStepPitch(trackIdx, stepIdx, newPitch);
                break;
            }
            case SequencerPage::LOCK_VIEW_DECAY:
            {
                const float newDecay = juce::jlimit(0.05f, 5.0f, dragStartVal + deltaY / 40.0f);
                owner.seq.setStepDecay(trackIdx, stepIdx, newDecay);
                break;
            }
            case SequencerPage::LOCK_VIEW_DRIVE:
            {
                const float newDrive = juce::jlimit(0.0f, 1.0f, dragStartVal + deltaY / 80.0f);
                owner.seq.setStepDrive(trackIdx, stepIdx, newDrive);
                break;
            }
            case SequencerPage::LOCK_VIEW_LEVEL:
            {
                const float newLevel = juce::jlimit(0.0f, 1.5f, dragStartVal + deltaY / 60.0f);
                owner.seq.setStepLevel(trackIdx, stepIdx, newLevel);
                break;
            }
            case SequencerPage::LOCK_VIEW_PAN:
            {
                const float newPan = juce::jlimit(-1.0f, 1.0f, dragStartVal + deltaX / 60.0f);
                owner.seq.setStepPan(trackIdx, stepIdx, newPan);
                break;
            }
            case SequencerPage::LOCK_VIEW_VELOCITY:
            default:
            {
                const float newVel = juce::jlimit(0.05f, 1.0f, dragStartVal + deltaY / 80.0f);
                owner.seq.setStepVelocity(trackIdx, stepIdx, newVel);
                break;
            }
        }
        repaint();
    }
}

void SequencerPage::StepButton::mouseUp(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown())
        return;

    if (wasActiveOnDown && e.getDistanceFromDragStart() < 4)
    {
        owner.seq.setStepActive(trackIdx, stepIdx, false);
        repaint();
    }
    owner.seq.endEditGesture();
}

void SequencerPage::StepButton::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const auto& trk = owner.seq.currentPattern().tracks[(size_t) trackIdx];
    const auto& s = trk.steps[(size_t) stepIdx];
    if (s.active)
    {
        const bool up = (wheel.deltaY > 0.f);
        switch (owner.getLockViewMode())
        {
            case SequencerPage::LOCK_VIEW_RATCHET:
                owner.seq.setStepRatchet(trackIdx, stepIdx, s.ratchet + (up ? 1 : -1));
                break;
            case SequencerPage::LOCK_VIEW_CONDITION:
                owner.seq.setStepCondition(trackIdx, stepIdx, s.condition + (up ? 1 : -1));
                break;
            case SequencerPage::LOCK_VIEW_PROBABILITY:
                owner.seq.setStepProbability(trackIdx, stepIdx, juce::jlimit(0.0f, 1.0f, s.probability + (up ? 0.05f : -0.05f)));
                break;
            case SequencerPage::LOCK_VIEW_MICROTIMING:
                owner.seq.setStepMicrotiming(trackIdx, stepIdx, juce::jlimit(-0.5f, 0.5f, s.microtiming + (up ? 0.02f : -0.02f)));
                break;
            case SequencerPage::LOCK_VIEW_PITCH:
                owner.seq.setStepPitch(trackIdx, stepIdx, juce::jlimit(-24.0f, 24.0f, s.pLockPitch + (up ? 1.0f : -1.0f)));
                break;
            case SequencerPage::LOCK_VIEW_DECAY:
                owner.seq.setStepDecay(trackIdx, stepIdx, juce::jlimit(0.05f, 5.0f, s.pLockDecay + (up ? 0.1f : -0.1f)));
                break;
            case SequencerPage::LOCK_VIEW_DRIVE:
                owner.seq.setStepDrive(trackIdx, stepIdx, juce::jlimit(0.0f, 1.0f, s.pLockDrive + (up ? 0.05f : -0.05f)));
                break;
            case SequencerPage::LOCK_VIEW_LEVEL:
                owner.seq.setStepLevel(trackIdx, stepIdx, juce::jlimit(0.0f, 1.5f, s.pLockLevel + (up ? 0.05f : -0.05f)));
                break;
            case SequencerPage::LOCK_VIEW_PAN:
                owner.seq.setStepPan(trackIdx, stepIdx, juce::jlimit(-1.0f, 1.0f, s.pLockPan + (up ? 0.05f : -0.05f)));
                break;
            case SequencerPage::LOCK_VIEW_VELOCITY:
            default:
                owner.seq.setStepVelocity(trackIdx, stepIdx, juce::jlimit(0.05f, 1.0f, s.velocity + (up ? 0.05f : -0.05f)));
                break;
        }
        repaint();
    }
}

// ---------------------------------------------------------------------------
// TrackLane
// ---------------------------------------------------------------------------
class SequencerPage::TrackLane : public juce::Component
{
public:
    TrackLane(SequencerPage& owner_, int trackIdx_)
        : owner(owner_), trackIdx(trackIdx_)
    {
        nameLabel = std::make_unique<juce::Label>();
        nameLabel->setText("TRACK " + juce::String(trackIdx + 1), juce::dontSendNotification);
        nameLabel->setFont(uiFont(11.f, true));
        nameLabel->setBorderSize({});
        nameLabel->setColour(juce::Label::textColourId, ui::txt());
        nameLabel->setJustificationType(juce::Justification::centredLeft);
        nameLabel->setInterceptsMouseClicks(false, false);
        addAndMakeVisible(nameLabel.get());

        muteBtn = std::make_unique<juce::TextButton>("M");
        ui::styleButton(*muteBtn);
        muteBtn->setTooltip("Mute Track");
        muteBtn->onClick = [this]
        {
            const bool m = ! owner.seq.currentPattern().tracks[(size_t) trackIdx].mute;
            owner.seq.setTrackMute(trackIdx, m);
            muteBtn->setToggleState(m, juce::dontSendNotification);
        };
        addAndMakeVisible(muteBtn.get());

        soloBtn = std::make_unique<juce::TextButton>("S");
        ui::styleButton(*soloBtn);
        soloBtn->setTooltip("Solo Track");
        soloBtn->onClick = [this]
        {
            const bool s = ! owner.seq.currentPattern().tracks[(size_t) trackIdx].solo;
            owner.seq.setTrackSolo(trackIdx, s);
            soloBtn->setToggleState(s, juce::dontSendNotification);
        };
        addAndMakeVisible(soloBtn.get());

        speedBtn = std::make_unique<juce::TextButton>("1x");
        ui::styleButton(*speedBtn);
        speedBtn->setTooltip("Track clock speed multiplier/divider (click to choose 1/8x to 8x)");
        speedBtn->onClick = [this] { showSpeedMenu(); };
        addAndMakeVisible(speedBtn.get());

        lenBtn = std::make_unique<juce::TextButton>("16 STEPS");
        ui::styleButton(*lenBtn);
        lenBtn->setTooltip("Track polymetric length (click for options, scroll wheel to adjust 1..64)");
        lenBtn->onClick = [this] { showLengthMenu(); };
        addAndMakeVisible(lenBtn.get());

        padCombo = std::make_unique<juce::ComboBox>();
        ui::styleCombo(*padCombo);
        padCombo->setTooltip("Assigned Drum Pad (Bank & Sound)");
        populatePadCombo();
        padCombo->setSelectedId(owner.seq.currentPattern().tracks[(size_t) trackIdx].defaultPad + 1, juce::dontSendNotification);
        padCombo->onChange = [this]
        {
            owner.seq.setSelectedTrack(trackIdx);
            owner.seq.setTrackPad(trackIdx, padCombo->getSelectedId() - 1);
            owner.repaint();
        };
        addAndMakeVisible(padCombo.get());

        for (int s = 0; s < 16; ++s)
        {
            stepBtns[(size_t) s] = std::make_unique<StepButton>(owner, trackIdx, s);
            addAndMakeVisible(stepBtns[(size_t) s].get());
        }
    }

    void populatePadCombo(bool force = false)
    {
        if (! force && padCombo->getNumItems() > 0)
            return;

        padCombo->clear(juce::dontSendNotification);
        for (int p = 0; p < kNumPads; ++p)
        {
            const int b = p / 16;
            const char bc = (char) ('A' + b);
            const juce::String padName = owner.proc.grid().padState(p).getProperty("name", "Pad " + juce::String(p + 1)).toString();
            if (p % 16 == 0)
                padCombo->getRootMenu()->addSectionHeader("Bank " + juce::String::charToString(bc));
            padCombo->addItem(juce::String::charToString(bc) + juce::String::formatted("%02d: ", (p % 16) + 1) + padName, p + 1);
        }
    }

    void showLengthMenu()
    {
        juce::PopupMenu m;
        const int curLen = owner.seq.currentPattern().tracks[(size_t) trackIdx].stepCount;

        m.addSectionHeader("COMMON LENGTHS");
        m.addItem(16, "16 Steps (1 Bar)", true, curLen == 16);
        m.addItem(32, "32 Steps (2 Bars)", true, curLen == 32);
        m.addItem(48, "48 Steps (3 Bars)", true, curLen == 48);
        m.addItem(64, "64 Steps (4 Bars / Full)", true, curLen == 64);

        m.addSeparator();
        m.addSectionHeader("POLYMETER / ODD");
        static const int oddLens[] = { 3, 5, 7, 9, 10, 11, 12, 13, 14, 15, 24 };
        for (int ol : oddLens)
            m.addItem(ol, juce::String(ol) + " Steps", true, curLen == ol);

        juce::PopupMenu allMenu;
        for (int i = 1; i <= 64; ++i)
            allMenu.addItem(100 + i, juce::String(i) + " Steps", true, curLen == i);
        m.addSubMenu("All Lengths (1 to 64)...", allMenu);

        m.addSeparator();
        m.addItem(201, "Duplicate Loop x2 (Double Length)");
        m.addItem(202, "Duplicate Loop x4 (Quadruple Length, e.g. 15 -> 60)");

        m.setLookAndFeel(&getLookAndFeel());
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(lenBtn.get()),
            [this](int res)
            {
                if (res >= 1 && res <= 64)
                {
                    owner.seq.setTrackLength(trackIdx, res);
                    updateTrackData();
                    owner.repaint();
                }
                else if (res > 100 && res <= 164)
                {
                    owner.seq.setTrackLength(trackIdx, res - 100);
                    updateTrackData();
                    owner.repaint();
                }
                else if (res == 201)
                {
                    owner.seq.duplicateTrackLoop(trackIdx, 2);
                    updateTrackData();
                    owner.repaint();
                }
                else if (res == 202)
                {
                    owner.seq.duplicateTrackLoop(trackIdx, 4);
                    updateTrackData();
                    owner.repaint();
                }
            });
    }

    void showSpeedMenu()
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
        const float current = owner.seq.getTrackSpeed(trackIdx);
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
                    owner.seq.setTrackSpeed(trackIdx, speeds[res - 1].val);
                    updateTrackData();
                    owner.repaint();
                }
            });
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addItem(1, "Copy track");
            menu.addItem(2, "Paste track", owner.seq.hasTrackClipboard());
            menu.setLookAndFeel(&getLookAndFeel());
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                [self = juce::Component::SafePointer<TrackLane>(this)](int result)
                {
                    if (!self) return;
                    if (result == 1) self->owner.seq.copyTrack(self->trackIdx);
                    if (result == 2) self->owner.seq.pasteTrack(self->trackIdx);
                    self->owner.refreshFromSequencer();
                });
            return;
        }
        owner.seq.setSelectedTrack(trackIdx);
        owner.repaint();
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (e.position.x < kHeadWidth)
        {
            const int curLen = owner.seq.currentPattern().tracks[(size_t) trackIdx].stepCount;
            const int delta = (wheel.deltaY > 0.0f) ? 1 : -1;
            const int newLen = juce::jlimit(1, 64, curLen + delta);
            if (newLen != curLen)
            {
                owner.seq.setTrackLength(trackIdx, newLen);
                updateTrackData();
                owner.repaint();
            }
        }
    }

    void updateTrackData()
    {
        const auto& trk = owner.seq.currentPattern().tracks[(size_t) trackIdx];
        if (nameLabel != nullptr)
            nameLabel->setText("TRACK " + juce::String(trackIdx + 1), juce::dontSendNotification);
        if (muteBtn != nullptr)
            muteBtn->setToggleState(trk.mute, juce::dontSendNotification);
        if (soloBtn != nullptr)
            soloBtn->setToggleState(trk.solo, juce::dontSendNotification);
        if (padCombo != nullptr)
        {
            populatePadCombo();
            padCombo->setSelectedId(trk.defaultPad + 1, juce::dontSendNotification);
        }
        if (lenBtn != nullptr)
            lenBtn->setButtonText(juce::String(trk.stepCount) + (trk.stepCount == 1 ? " STEP" : " STEPS"));

        if (speedBtn != nullptr)
        {
            const float s = owner.seq.getTrackSpeed(trackIdx);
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

    void updatePage(int pageIdx)
    {
        updateTrackData();
        const int startStep = pageIdx * 16;
        for (int s = 0; s < 16; ++s)
        {
            if (stepBtns[(size_t) s] != nullptr)
                stepBtns[(size_t) s]->setStepIndex(startStep + s);
        }
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(8, 3);
        auto head = r.removeFromLeft(kHeadWidth - 16);
        r.removeFromLeft(10);
        head = head.withSizeKeepingCentre(head.getWidth(), 22 + 5 + 24);
        auto top = head.removeFromTop(22);
        nameLabel->setBounds(top.removeFromLeft(54));
        muteBtn->setBounds(top.removeFromLeft(24));
        top.removeFromLeft(3);
        soloBtn->setBounds(top.removeFromLeft(24));
        top.removeFromLeft(6);
        speedBtn->setBounds(top.removeFromLeft(44));
        top.removeFromLeft(3);
        lenBtn->setBounds(top);
        head.removeFromTop(5);
        padCombo->setBounds(head);
        for (int s = 0; s < 16; ++s)
        {
            const int gapBefore = (s / 4) * 4; // the beats stand apart
            const int space = r.getWidth() - 12;
            stepBtns[(size_t) s]->setBounds(r.getX() + space * s / 16 + gapBefore, r.getY(), space * (s + 1) / 16 - space * s / 16 - 2, r.getHeight());
        }
    }

    static constexpr int kHeadWidth = 240;

    // The playhead moved: only the steps it left and reached are drawn again
    void refreshPlayhead()
    {
        const int now = owner.seq.isPlaying() ? owner.seq.getTrackPlayhead(trackIdx) : -1;
        if (now == shownPlayhead)
            return;
        for (auto& b : stepBtns)
            if (b->getStepIndex() == now || b->getStepIndex() == shownPlayhead)
                b->repaint();
        shownPlayhead = now;
    }
    int shownPlayhead = -1;

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.5f, 1.f);
        const bool isSelected = owner.seq.selectedTrackIndex() == trackIdx;
        ui::drawForgedPlate(g, r, 5.f, false);
        if (isSelected)
        {
            g.setColour(ui::accent());
            g.drawRoundedRectangle(r, 5.f, 1.2f);
        }
        nameLabel->setColour(juce::Label::textColourId, isSelected ? ui::accentHot() : ui::txt());
    }

    SequencerPage& owner;
    int trackIdx;
    std::unique_ptr<juce::Label> nameLabel;
    std::unique_ptr<juce::TextButton> muteBtn, soloBtn;
    std::unique_ptr<juce::ComboBox> padCombo;
    std::unique_ptr<juce::TextButton> lenBtn;
    std::unique_ptr<juce::TextButton> speedBtn;
    std::array<std::unique_ptr<StepButton>, 16> stepBtns;
};

// ---------------------------------------------------------------------------
// SongBlockView
// ---------------------------------------------------------------------------
class SequencerPage::SongBlockView : public juce::Component
{
public:
    SongBlockView(SequencerPage& owner_, int blockIdx_)
        : owner(owner_), blockIdx(blockIdx_)
    {
        const auto blocks = owner.seq.getSongSequence();
        const int patIdx = (blockIdx < (int) blocks.size()) ? blocks[(size_t) blockIdx].patternIndex : 0;
        const int rep    = (blockIdx < (int) blocks.size()) ? blocks[(size_t) blockIdx].repeats : 1;

        patCombo = std::make_unique<juce::ComboBox>();
        ui::styleCombo(*patCombo);
        for (int p = 0; p < 16; ++p)
            patCombo->addItem("Pat " + juce::String(p + 1), p + 1);
        patCombo->setSelectedId(patIdx + 1, juce::dontSendNotification);
        patCombo->setTooltip("Pattern played in this song block");
        patCombo->onChange = [this]
        {
            auto seq = owner.seq.getSongSequence();
            if (blockIdx < (int) seq.size())
            {
                seq[(size_t) blockIdx].patternIndex = patCombo->getSelectedId() - 1;
                owner.seq.setSongSequence(seq);
            }
        };
        addAndMakeVisible(patCombo.get());

        repSlider = std::make_unique<juce::Slider>(juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft);
        repSlider->setRange(1, 16, 1);
        repSlider->setValue(rep, juce::dontSendNotification);
        repSlider->setColour(juce::Slider::textBoxTextColourId, ui::txt());
        repSlider->setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        repSlider->setTooltip("Repeats for this block");
        repSlider->onValueChange = [this]
        {
            auto seq = owner.seq.getSongSequence();
            if (blockIdx < (int) seq.size())
            {
                seq[(size_t) blockIdx].repeats = (int) repSlider->getValue();
                owner.seq.setSongSequence(seq);
            }
        };
        addAndMakeVisible(repSlider.get());

        delBtn = std::make_unique<juce::TextButton>("X");
        ui::styleButton(*delBtn);
        delBtn->onClick = [this]
        {
            owner.seq.removeSongBlock(blockIdx);
            owner.refreshFromSequencer();
        };
        addAndMakeVisible(delBtn.get());
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced(2.f);
        const bool isPlayingThis = (owner.seq.getPlayMode() == StepSequencer::MODE_SONG
                                    && owner.seq.getSongBlockIndex() == blockIdx);
        ui::drawForgedPlate(g, r, 4.f, isPlayingThis);
    }

    void resized() override
    {
        patCombo->setBounds(6, 6, getWidth() - 32, 20);
        delBtn->setBounds(getWidth() - 24, 6, 18, 18);
        repSlider->setBounds(6, 30, getWidth() - 12, 22);
    }

    SequencerPage& owner;
    int blockIdx;
    std::unique_ptr<juce::ComboBox> patCombo;
    std::unique_ptr<juce::Slider> repSlider;
    std::unique_ptr<juce::TextButton> delBtn;
};

// ---------------------------------------------------------------------------
// SequencerPage
// ---------------------------------------------------------------------------
SequencerPage::SequencerPage(Forge64Processor& processor)
    : proc(processor), seq(processor.getSequencer())
{
    // Mode toggle button
    modeBtn = std::make_unique<juce::TextButton>(seq.getPlayMode() == StepSequencer::MODE_SONG ? "MODE: SONG" : "MODE: PATTERN");
    ui::styleButton(*modeBtn);
    modeBtn->onClick = [this]
    {
        const bool song = (seq.getPlayMode() == StepSequencer::MODE_PATTERN);
        seq.setPlayMode(song ? StepSequencer::MODE_SONG : StepSequencer::MODE_PATTERN);
        modeBtn->setButtonText(song ? "MODE: SONG" : "MODE: PATTERN");
        patternContainer->setVisible(! song);
        songContainer->setVisible(song);
        resized();
    };
    addAndMakeVisible(modeBtn.get());

    // Play / Stop

    playBtn = std::make_unique<juce::TextButton>("PLAY");
    ui::styleButton(*playBtn);
    playBtn->onClick = [this]
    {
        const bool pl = ! seq.isPlaying();
        seq.setPlaying(pl);
        playBtn->setButtonText(pl ? "STOP" : "PLAY");
        playBtn->setToggleState(pl, juce::dontSendNotification);
    };
    addAndMakeVisible(playBtn.get());

    modeBtn->setTooltip("Pattern: the chosen pattern repeats. Song: the patterns play in the order that you arrange.");
    playBtn->setTooltip("Starts and stops the sequencer. It also follows your DAW's transport.");
    swingLabel = ui::makeLabel("SWING", 10.f, ui::dim());
    addAndMakeVisible(swingLabel.get());
    swingSlider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
    swingSlider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 34, 22);
    swingSlider->setRange(0.0, 0.75, 0.01);
    swingSlider->setDoubleClickReturnValue(true, 0.0);
    swingSlider->setTooltip("Delays every second step of this pattern.");
    swingSlider->textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + "%"; };
    swingSlider->valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue() / 100.0; };
    swingSlider->updateText();
    swingSlider->setValue(0.0, juce::dontSendNotification);
    swingSlider->onValueChange = [this]
    {
        seq.setPatternSwing((float) swingSlider->getValue());
    };
    addAndMakeVisible(swingSlider.get());

    // 16 Pattern Buttons
    patternBarLabel = ui::makeLabel("PATTERN", 10.f, ui::dim());
    addAndMakeVisible(patternBarLabel.get());

    for (int p = 0; p < 16; ++p)
    {
        patternBtns[(size_t) p] = std::make_unique<juce::TextButton>(juce::String(p + 1));
        ui::styleButton(*patternBtns[(size_t) p]);
        patternBtns[(size_t) p]->onClick = [this, p]
        {
            seq.setSelectedPattern(p);
            for (int i = 0; i < 16; ++i)
                patternBtns[(size_t) i]->setToggleState(i == p, juce::dontSendNotification);
            refreshFromSequencer();
        };
        addAndMakeVisible(patternBtns[(size_t) p].get());
    }
    patternBtns[0]->setToggleState(true, juce::dontSendNotification);

    // Pattern Presets
    presetCombo = std::make_unique<juce::ComboBox>();
    ui::styleCombo(*presetCombo);
    presetCombo->setTextWhenNothingSelected("Load a preset...");
    presetCombo->setTooltip("Sequence presets (Factory & User presets)");
    refreshPresetCombo();
    presetCombo->onChange = [this]
    {
        const int id = presetCombo->getSelectedId();
        if (id >= 1 && id <= 5)
        {
            confirmLoadPreset(id, presetCombo->getText(), [this, id] { seq.loadFactoryPreset(id - 1); });
        }
        else if (id >= 100 && id < 900)
        {
            const auto name = presetCombo->getText();
            confirmLoadPreset(id, name, [this, name]
            {
                SequencePresetManager::loadPreset(name, seq, seq.selectedPatternIndex());
            });
        }
        else if (id == 990)
        {
            presetCombo->setSelectedId(lastLoadedPresetId, juce::dontSendNotification);
            promptSaveSequence();
        }
        else if (id == 991)
        {
            presetCombo->setSelectedId(lastLoadedPresetId, juce::dontSendNotification);
            importSequenceFile();
        }
        else if (id == 992)
        {
            presetCombo->setSelectedId(lastLoadedPresetId, juce::dontSendNotification);
            exportSequenceFile();
        }
    };
    addAndMakeVisible(presetCombo.get());

    saveSeqBtn = std::make_unique<juce::TextButton>("SAVE");
    ui::styleButton(*saveSeqBtn);
    saveSeqBtn->setTooltip("Save current pattern as sequence preset");
    saveSeqBtn->onClick = [this] { promptSaveSequence(); };
    addAndMakeVisible(saveSeqBtn.get());

    // Lock View & Quick Edit mode controls
    lockModeLabel = ui::makeLabel("SHOW", 10.f, ui::dim());
    addAndMakeVisible(lockModeLabel.get());

    class LockButton : public juce::TextButton
    {
    public:
        using juce::TextButton::TextButton;
        std::function<void()> onContextMenu;
        void mouseDown(const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                if (onContextMenu) onContextMenu();
                return;
            }
            juce::TextButton::mouseDown(e);
        }
    };
    auto setupLockBtn = [this](std::unique_ptr<juce::TextButton>& btn, const char* name, const char* tip, StepLockViewMode mode)
    {
        auto lockButton = std::make_unique<LockButton>(name);
        lockButton->onContextMenu = [this, mode, button = lockButton.get()] { showLockContextMenu(mode, button); };
        btn = std::move(lockButton);
        ui::styleButton(*btn);
        btn->setTooltip(juce::String(tip) + " Drag the steps to change it. Right-click to reset or randomize it for the selected track.");
        btn->onClick = [this, mode] { setLockViewMode(mode); };
        addAndMakeVisible(btn.get());
    };

    setupLockBtn(velLockBtn,       "VELOCITY", "How hard each step hits.", LOCK_VIEW_VELOCITY);
    setupLockBtn(probLockBtn,      "CHANCE",   "How likely each step is to play.", LOCK_VIEW_PROBABILITY);
    setupLockBtn(microLockBtn,     "TIMING",   "Moves each step earlier or later.", LOCK_VIEW_MICROTIMING);
    setupLockBtn(pitchLockBtn,     "PITCH",    "Pitch of each step, up to 24 semitones up or down.", LOCK_VIEW_PITCH);
    setupLockBtn(decayLockBtn,     "DECAY",    "Length of each step's sound, from 0.05x to 5x.", LOCK_VIEW_DECAY);
    setupLockBtn(driveLockBtn,     "DRIVE",    "Extra saturation of each step.", LOCK_VIEW_DRIVE);
    setupLockBtn(levelLockBtn,     "LEVEL",    "Level of each step.", LOCK_VIEW_LEVEL);
    setupLockBtn(panLockBtn,       "PAN",      "Pan of each step.", LOCK_VIEW_PAN);
    setupLockBtn(ratchetLockBtn,   "REPEAT",   "Plays each step 1 to 8 times, evenly spaced.", LOCK_VIEW_RATCHET);
    setupLockBtn(conditionLockBtn, "WHEN",     "When each step plays: 1:4 is the first of every four times round, FILL is only during a fill.", LOCK_VIEW_CONDITION);

    ui::styleButton(fillBtn);
    fillBtn.setClickingTogglesState(true);
    fillBtn.setTooltip("Plays the steps whose condition is FILL. Automate Sequencer Fill to use it in a song.");
    if (auto* fill = proc.getAPVTS().getParameter("seqfill"))
        fillAttachment = std::make_unique<juce::ButtonParameterAttachment>(*fill, fillBtn, nullptr);
    addAndMakeVisible(fillBtn);

    midiTile = std::make_unique<MidiDragTile>("FORGE64", [this](int bars) { return proc.getPlayedMidi(bars); });
    audioTile = std::make_unique<AudioDragTile>("FORGE64", proc.getPlayedAudio());
    for (auto* tile : { static_cast<CaptureDragTile*>(midiTile.get()), static_cast<CaptureDragTile*>(audioTile.get()) })
    {
        tile->setColours(ui::panel(), ui::accentHot());
        addAndMakeVisible(tile);
    }
    setLockViewMode(LOCK_VIEW_VELOCITY);

    // Action buttons
    copyBtn = std::make_unique<juce::TextButton>("COPY");
    ui::styleButton(*copyBtn);
    copyBtn->onClick = [this] { seq.copyPattern(); };
    addAndMakeVisible(copyBtn.get());

    pasteBtn = std::make_unique<juce::TextButton>("PASTE");
    ui::styleButton(*pasteBtn);
    pasteBtn->onClick = [this]
    {
        seq.pastePattern();
        refreshFromSequencer();
    };
    addAndMakeVisible(pasteBtn.get());

    clearBtn = std::make_unique<juce::TextButton>("CLEAR");
    ui::styleButton(*clearBtn);
    clearBtn->setTooltip("Clear pattern (click to choose: current pattern, all patterns, or selected track)");
    clearBtn->onClick = [this]
    {
        juce::Component::SafePointer<SequencerPage> safeThis(this);
        juce::PopupMenu menu;
        const int patIdx = seq.selectedPatternIndex();
        menu.addSectionHeader("CLEAR OPTIONS");
        menu.addItem(1, "Clear Pattern " + juce::String(patIdx + 1) + " (Current)");
        menu.addItem(2, "Clear All 16 Patterns");
        menu.addItem(3, "Clear Selected Track Only");

        menu.setLookAndFeel(&getLookAndFeel());

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(clearBtn.get()),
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
                    self->refreshFromSequencer();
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
                    self->refreshFromSequencer();
                }
                else if (result == 3)
                {
                    const int selTrk = juce::jlimit(0, 7, self->seq.selectedTrackIndex());
                    auto before = self->seq.getPatternCopy(patIdx);
                    auto after = std::make_unique<PatternData>(*before);
                    for (auto& s : after->tracks[(size_t) selTrk].steps)
                        s.resetStep();
                    self->proc.getUndoManager().beginNewTransaction("Edit sequencer");
                    self->proc.getUndoManager().perform(new SequencerPatternAction(self->seq, patIdx, std::move(before), std::move(after)));
                    self->proc.getUndoManager().beginNewTransaction();
                    self->refreshFromSequencer();
                }
            });
    };
    addAndMakeVisible(clearBtn.get());

    randBtn = std::make_unique<juce::TextButton>("RANDOM");
    ui::styleButton(*randBtn);
    randBtn->setTooltip("Randomize selected track (Shift+click to randomize all 8 tracks)");
    randBtn->onClick = [this]
    {
        if (juce::ModifierKeys::getCurrentModifiers().isShiftDown() ||
            juce::ModifierKeys::getCurrentModifiers().isAltDown())
        {
            seq.randomizeAllTracks();
            refreshFromSequencer();
        }
        else
        {
            seq.randomizeCurrentTrack();
            refreshFromSequencer();
        }
    };
    addAndMakeVisible(randBtn.get());

    class PageNavBtn : public juce::TextButton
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

    // Page Buttons: 1-16, 17-32, 33-48, 49-64
    static const char* pNames[4] = { "1-16", "17-32", "33-48", "49-64" };
    for (int p = 0; p < 4; ++p)
    {
        auto pb = std::make_unique<PageNavBtn>(pNames[p]);
        ui::styleButton(*pb);
        pb->setTooltip("Steps " + juce::String(p * 16 + 1) + "-" + juce::String((p + 1) * 16) + " (Right-click to Copy/Paste/Duplicate)");
        pb->onRightClick = [this, p](const juce::MouseEvent& e) { showPageContextMenu(p, e); };
        pb->onClick = [this, p]
        {
            seq.setPage(p);
            for (int i = 0; i < 4; ++i)
                pageBtns[(size_t) i]->setToggleState(i == p, juce::dontSendNotification);
            for (auto& tl : trackLanes)
                if (tl != nullptr) tl->updatePage(p);
        };
        addAndMakeVisible(pb.get());
        pageBtns[(size_t) p] = std::move(pb);
    }
    pageBtns[0]->setToggleState(true, juce::dontSendNotification);

    // Pattern Container
    patternContainer = std::make_unique<juce::Component>();
    addAndMakeVisible(patternContainer.get());

    for (int t = 0; t < 8; ++t)
    {
        trackLanes[(size_t) t] = std::make_unique<TrackLane>(*this, t);
        patternContainer->addAndMakeVisible(trackLanes[(size_t) t].get());
    }

    // Song Container
    songContainer = std::make_unique<juce::Component>();
    addSongBlockBtn = std::make_unique<juce::TextButton>("+ Add Pattern Block");
    ui::styleButton(*addSongBlockBtn);
    addSongBlockBtn->onClick = [this]
    {
        seq.addSongBlock(seq.selectedPatternIndex(), 2);
        refreshFromSequencer();
    };
    songContainer->addAndMakeVisible(addSongBlockBtn.get());

    clearSongBtn = std::make_unique<juce::TextButton>("Clear Arranger");
    ui::styleButton(*clearSongBtn);
    clearSongBtn->onClick = [this]
    {
        seq.clearSongSequence();
        refreshFromSequencer();
    };
    songContainer->addAndMakeVisible(clearSongBtn.get());

    songViewport = std::make_unique<juce::Viewport>();
    songContainer->addAndMakeVisible(songViewport.get());

    addChildComponent(songContainer.get());
    // The page is built again each time it opens: show the mode that is on
    songContainer->setVisible(seq.getPlayMode() == StepSequencer::MODE_SONG);
    patternContainer->setVisible(seq.getPlayMode() != StepSequencer::MODE_SONG);

    // P-Lock Popover
    pLockPopover = std::make_unique<PLockPopover>(*this);
    pLockPopover->setVisible(false);
    addChildComponent(pLockPopover.get());

    refreshFromSequencer();
    startTimerHz(30);
}

SequencerPage::~SequencerPage()
{
    stopTimer();
}

void SequencerPage::showPageContextMenu(int pageIdx, const juce::MouseEvent& e)
{
    juce::PopupMenu menu;
    const int selTrk = seq.selectedTrackIndex();
    menu.addSectionHeader("PAGE " + juce::String(pageIdx * 16 + 1) + "-" + juce::String((pageIdx + 1) * 16) + " (TRACK " + juce::String(selTrk + 1) + ")");
    menu.addItem(1, "Copy Page (Track " + juce::String(selTrk + 1) + ")");
    menu.addItem(2, "Paste Page (Track " + juce::String(selTrk + 1) + ")");
    menu.addItem(3, "Duplicate to Next Page (Track " + juce::String(selTrk + 1) + ")");
    menu.addItem(4, "Duplicate to All 4 Pages (Track " + juce::String(selTrk + 1) + ")");
    menu.addItem(6, "Duplicate Track Loop x2 (Double Length)");
    menu.addItem(7, "Duplicate Track Loop x4 (Quadruple Length, e.g. 15 -> 60)");
    menu.addItem(5, "Clear Page (Track " + juce::String(selTrk + 1) + ")");

    menu.addSeparator();
    menu.addSectionHeader("PAGE " + juce::String(pageIdx * 16 + 1) + "-" + juce::String((pageIdx + 1) * 16) + " (ALL 8 TRACKS)");
    menu.addItem(11, "Copy Page (All 8 Tracks)");
    menu.addItem(12, "Paste Page (All 8 Tracks)");
    menu.addItem(13, "Duplicate to Next Page (All 8 Tracks)");
    menu.addItem(14, "Duplicate to All 4 Pages (All 8 Tracks)");
    menu.addItem(16, "Duplicate All Tracks Loop x2");
    menu.addItem(17, "Duplicate All Tracks Loop x4");
    menu.addItem(15, "Clear Page (All 8 Tracks)");

    juce::Component::SafePointer<SequencerPage> safeThis(this);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(juce::Rectangle<int>(e.getScreenX(), e.getScreenY(), 1, 1)),
        [safeThis, selTrk, pageIdx](int res)
        {
            if (safeThis == nullptr || res == 0) return;
            auto* self = safeThis.getComponent();
            switch (res)
            {
                case 1:  self->seq.copyPage(selTrk, pageIdx); break;
                case 2:  self->seq.pastePage(selTrk, pageIdx); self->refreshFromSequencer(); break;
                case 3:  self->seq.duplicatePageToNext(selTrk, pageIdx); self->refreshFromSequencer(); break;
                case 4:  self->seq.duplicatePageToAll(selTrk, pageIdx); self->refreshFromSequencer(); break;
                case 5:  self->seq.clearPage(selTrk, pageIdx); self->refreshFromSequencer(); break;
                case 6:  self->seq.duplicateTrackLoop(selTrk, 2); self->refreshFromSequencer(); break;
                case 7:  self->seq.duplicateTrackLoop(selTrk, 4); self->refreshFromSequencer(); break;
                case 11: self->seq.copyAllTracksPage(pageIdx); break;
                case 12: self->seq.pasteAllTracksPage(pageIdx); self->refreshFromSequencer(); break;
                case 13: self->seq.duplicateAllTracksPageToNext(pageIdx); self->refreshFromSequencer(); break;
                case 14: self->seq.duplicateAllTracksPageToAll(pageIdx); self->refreshFromSequencer(); break;
                case 15: self->seq.clearAllTracksPage(pageIdx); self->refreshFromSequencer(); break;
                case 16: self->seq.duplicateAllTracksLoop(2); self->refreshFromSequencer(); break;
                case 17: self->seq.duplicateAllTracksLoop(4); self->refreshFromSequencer(); break;
                default: break;
            }
        });
}

void SequencerPage::timerCallback()
{
    const int curPat = seq.selectedPatternIndex();
    const uint32_t curVer = seq.getPatternVersion();
    if (curPat != lastActivePattern || curVer != lastPatternVersion)
    {
        lastActivePattern = curPat;
        lastPatternVersion = curVer;
        for (int i = 0; i < 16; ++i)
            if (patternBtns[(size_t) i] != nullptr)
                patternBtns[(size_t) i]->setToggleState(i == curPat, juce::dontSendNotification);
        refreshFromSequencer();
    }
    const int curPg = seq.getPage();
    if (curPg != lastActivePage)
    {
        lastActivePage = curPg;
        for (int i = 0; i < 4; ++i)
            if (pageBtns[(size_t) i] != nullptr)
                pageBtns[(size_t) i]->setToggleState(i == curPg, juce::dontSendNotification);
        for (auto& tl : trackLanes)
            if (tl != nullptr) tl->updatePage(curPg);
    }

    const bool running = seq.isPlaying();
    playBtn->setButtonText(running ? "STOP" : "PLAY");
    playBtn->setToggleState(running, juce::dontSendNotification);
    if (const int track = seq.selectedTrackIndex(); track != lastSelectedTrack)
    {
        lastSelectedTrack = track;
        repaint();
    }
    if (patternContainer->isShowing())
        for (auto& lane : trackLanes)
            lane->refreshPlayhead();
    else if (const int block = running ? seq.getSongBlockIndex() : -1; block != lastSongBlock)
    {
        lastSongBlock = block;
        songContainer->repaint();
    }
}

void SequencerPage::refreshFromSequencer()
{
    if (swingSlider != nullptr)
        swingSlider->setValue(seq.currentPattern().tracks[0].swing, juce::dontSendNotification);

    const int curPg = seq.getPage();
    for (auto& tl : trackLanes)
        if (tl != nullptr)
            tl->updatePage(curPg);

    // Refresh Song Blocks only if block count changed
    auto blocks = seq.getSongSequence();
    if (songBlockViews.size() != blocks.size())
    {
        songBlockViews.clear();
        for (size_t b = 0; b < blocks.size(); ++b)
        {
            auto view = std::make_unique<SongBlockView>(*this, (int) b);
            songContainer->addAndMakeVisible(view.get());
            songBlockViews.push_back(std::move(view));
        }
        resized();
    }
    for (size_t k = 0; k < blocks.size(); ++k)
    {
        songBlockViews[k]->patCombo->setSelectedId(blocks[k].patternIndex + 1, juce::dontSendNotification);
        songBlockViews[k]->repSlider->setValue(blocks[k].repeats, juce::dontSendNotification);
    }
    repaint();
}

void SequencerPage::paint(juce::Graphics& g)
{
    g.fillAll(ui::bg());
}

void SequencerPage::showLockContextMenu(StepLockViewMode mode, juce::Component* button)
{
    const int patternIndex = seq.selectedPatternIndex();
    const int trackIndex = seq.selectedTrackIndex();
    juce::PopupMenu menu;
    menu.addSectionHeader("Track " + juce::String(trackIndex + 1) + " - " + button->getName());
    menu.addItem(1, "Reset all locks to default");
    juce::PopupMenu amounts;
    amounts.addSectionHeader("Amount of randomness");
    for (int percent : { 10, 25, 50, 75, 100 })
        amounts.addItem(100 + percent, juce::String(percent) + "%");
    menu.addSubMenu("Random locks", amounts);
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(button),
        [self = juce::Component::SafePointer<SequencerPage>(this), mode, patternIndex, trackIndex](int result)
        {
            if (self == nullptr || result == 0) return;
            auto before = self->seq.getPatternCopy(patternIndex);
            auto after = std::make_unique<PatternData>(*before);
            juce::Random random;
            applyTrackLocks(after->tracks[(size_t) trackIndex], static_cast<StepLockParameter>(mode),
                            result != 1, result == 1 ? 0.f : (result - 100) / 100.f, random);
            self->proc.getUndoManager().beginNewTransaction(result == 1 ? "Reset step locks" : "Randomize step locks");
            self->proc.getUndoManager().perform(new SequencerPatternAction(self->seq, patternIndex, std::move(before), std::move(after)));
            self->proc.getUndoManager().beginNewTransaction();
            if (self->pLockPopover != nullptr) self->pLockPopover->setVisible(false);
            self->refreshFromSequencer();
            self->repaint();
        });
}

void SequencerPage::setLockViewMode(StepLockViewMode mode)
{
    lockViewMode = mode;
    const std::pair<juce::TextButton*, StepLockViewMode> buttons[] = {
        { velLockBtn.get(), LOCK_VIEW_VELOCITY }, { probLockBtn.get(), LOCK_VIEW_PROBABILITY }, { microLockBtn.get(), LOCK_VIEW_MICROTIMING },
        { pitchLockBtn.get(), LOCK_VIEW_PITCH }, { decayLockBtn.get(), LOCK_VIEW_DECAY }, { driveLockBtn.get(), LOCK_VIEW_DRIVE },
        { levelLockBtn.get(), LOCK_VIEW_LEVEL }, { panLockBtn.get(), LOCK_VIEW_PAN }, { ratchetLockBtn.get(), LOCK_VIEW_RATCHET },
        { conditionLockBtn.get(), LOCK_VIEW_CONDITION } };
    for (const auto& [button, shows] : buttons)
        button->setToggleState(shows == mode, juce::dontSendNotification);
    repaint();
}

void SequencerPage::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    auto bar = juce::Rectangle<int>(8, 6, w - 16, 24);
    const auto place = [&bar](juce::Component& c, int width, int gap = 4) { c.setBounds(bar.removeFromLeft(width)); bar.removeFromLeft(gap); };

    // How it plays, presets, and which 16 steps
    for (int p = 3; p >= 0; --p)
    {
        pageBtns[(size_t) p]->setBounds(bar.removeFromRight(46));
        bar.removeFromRight(4);
    }
    place(*modeBtn, 104);
    place(*playBtn, 50, 12);
    place(*swingLabel, 44, 0);
    place(*swingSlider, 116, 12);
    saveSeqBtn->setBounds(bar.removeFromRight(56).withTrimmedRight(10));
    presetCombo->setBounds(bar.withTrimmedRight(4));

    // Patterns
    bar = { 8, 36, w - 16, 24 };
    place(*patternBarLabel, 58, 0);
    fillBtn.setBounds(bar.removeFromRight(46));
    bar.removeFromRight(12);
    for (auto* b : { randBtn.get(), clearBtn.get(), pasteBtn.get(), copyBtn.get() })
    {
        b->setBounds(bar.removeFromRight(b == randBtn.get() ? 60 : 50));
        bar.removeFromRight(4);
    }
    bar.removeFromRight(8);
    for (int p = 0; p < 16; ++p)
        patternBtns[(size_t) p]->setBounds(bar.getX() + bar.getWidth() * p / 16, bar.getY(), bar.getWidth() * (p + 1) / 16 - bar.getWidth() * p / 16 - 3, 24);

    // What the steps show, and the clips to drag out
    bar = { 8, 66, w - 16, 24 };
    place(*lockModeLabel, 42, 0);
    const int tileW = juce::jlimit(110, 170, (bar.getWidth() - 10 * 50 - 12) / 2);
    audioTile->setBounds(bar.removeFromRight(tileW));
    bar.removeFromRight(4);
    midiTile->setBounds(bar.removeFromRight(tileW));
    bar.removeFromRight(12);
    juce::TextButton* views[] = { velLockBtn.get(), probLockBtn.get(), microLockBtn.get(), pitchLockBtn.get(), decayLockBtn.get(),
                                  driveLockBtn.get(), levelLockBtn.get(), panLockBtn.get(), ratchetLockBtn.get(), conditionLockBtn.get() };
    int letters = 0, used = 0;
    for (auto* b : views) letters += b->getButtonText().length() + 3;
    const int from = bar.getX(), space = bar.getWidth();
    for (auto* b : views)
    {
        const int x0 = from + space * used / letters;
        used += b->getButtonText().length() + 3;
        b->setBounds(x0, bar.getY(), from + space * used / letters - x0 - 3, 24);
    }

    const int topMargin = 96;
    patternContainer->setBounds(8, topMargin, w - 16, h - topMargin - 6);
    for (int track = 0; track < 8; ++track)
    {
        const int y0 = patternContainer->getHeight() * track / 8, y1 = patternContainer->getHeight() * (track + 1) / 8;
        trackLanes[(size_t) track]->setBounds(0, y0, patternContainer->getWidth(), y1 - y0 - 2);
    }

    // Song Mode
    songContainer->setBounds(8, topMargin, w - 16, h - topMargin - 8);
    addSongBlockBtn->setBounds(10, 8, 150, 26);
    clearSongBtn->setBounds(170, 8, 110, 26);

    int bx = 10, by = 46;
    for (auto& sb : songBlockViews)
    {
        if (sb != nullptr)
        {
            sb->setBounds(bx, by, 100, 60);
            bx += 106;
            if (bx + 100 > w - 24)
            {
                bx = 10;
                by += 68;
            }
        }
    }

    // Popover overlay center
    if (pLockPopover->isVisible())
        pLockPopover->setBounds(getLocalBounds().withSizeKeepingCentre(380, 424));
}

void SequencerPage::refreshPresetCombo()
{
    if (presetCombo == nullptr) return;
    presetCombo->clear(juce::dontSendNotification);

    presetCombo->addItem("Factory presets", 900);
    presetCombo->setItemEnabled(900, false);
    presetCombo->addItem("4-on-the-Floor Techno", 1);
    presetCombo->addItem("Trap 808 & Rolls", 2);
    presetCombo->addItem("Polymetric 5/7/16", 3);
    presetCombo->addItem("Breakbeat Funk", 4);
    presetCombo->addItem("Afro Clave", 5);

    auto userPresets = SequencePresetManager::getUserPresetNames();
    presetCombo->addSeparator();
    presetCombo->addItem("Your presets", 901);
    presetCombo->setItemEnabled(901, false);

    if (userPresets.isEmpty())
    {
        presetCombo->addItem("None saved yet", 902);
        presetCombo->setItemEnabled(902, false);
    }
    else
    {
        for (int i = 0; i < userPresets.size(); ++i)
        {
            presetCombo->addItem(userPresets[i], 100 + i);
        }
    }

    presetCombo->addSeparator();
    presetCombo->addItem("Save Sequence...", 990);
    presetCombo->addItem("Import Sequence File...", 991);
    presetCombo->addItem("Export Sequence File...", 992);
}

void SequencerPage::confirmLoadPreset(int id, const juce::String& name, std::function<void()> loadAction)
{
    auto* w = new juce::AlertWindow("Load Sequence",
                                    "Loading sequence preset '" + name + "' will overwrite your current pattern.\n"
                                    "Any unsaved work will be lost!\n\nDo you want to proceed?",
                                    juce::AlertWindow::WarningIcon);
    w->addButton("Load", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->toFront(true);

    juce::Component::SafePointer<SequencerPage> safe(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([safe, w, id, loadAction](int result)
    {
        std::unique_ptr<juce::AlertWindow> deleter(w);
        if (safe == nullptr) return;
        if (result == 1)
        {
            safe->lastLoadedPresetId = id;
            loadAction();
            safe->refreshFromSequencer();
            safe->repaint();
        }
        else
        {
            if (safe->presetCombo)
                safe->presetCombo->setSelectedId(safe->lastLoadedPresetId, juce::dontSendNotification);
        }
    }));
}

void SequencerPage::promptSaveSequence()
{
    auto* w = new juce::AlertWindow("Save Sequence Preset",
                                    "Enter a name for this sequence preset:",
                                    juce::AlertWindow::QuestionIcon);
    juce::String defName = seq.currentPattern().name;
    if (defName.isEmpty() || defName.startsWith("Pattern "))
        defName = "My Sequence";
    w->addTextEditor("name", defName, "Preset Name:");
    w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->toFront(true);

    juce::Component::SafePointer<SequencerPage> safe(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([safe, w](int result)
    {
        std::unique_ptr<juce::AlertWindow> deleter(w);
        if (safe == nullptr || result != 1) return;
        auto name = w->getTextEditorContents("name").trim();
        if (name.isEmpty()) return;

        if (SequencePresetManager::savePreset(name, safe->seq, safe->seq.selectedPatternIndex()))
        {
            safe->refreshPresetCombo();
            auto userPresets = SequencePresetManager::getUserPresetNames();
            for (int i = 0; i < userPresets.size(); ++i)
            {
                if (userPresets[i] == name)
                {
                    safe->lastLoadedPresetId = 100 + i;
                    safe->presetCombo->setSelectedId(100 + i, juce::dontSendNotification);
                    break;
                }
            }
        }
    }));
}

void SequencerPage::importSequenceFile()
{
    auto chooser = std::make_shared<juce::FileChooser>(
        "Import Sequence File",
        SequencePresetManager::getPresetsDirectory(),
        "*.f64seq;*.xml");

    auto folderFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    juce::Component::SafePointer<SequencerPage> safe(this);
    chooser->launchAsync(folderFlags, [safe, chooser](const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file.existsAsFile() && safe != nullptr)
        {
            safe->confirmLoadPreset(991, file.getFileNameWithoutExtension(), [safe, file]
            {
                SequencePresetManager::loadPresetFromFile(file, safe->seq, safe->seq.selectedPatternIndex());
            });
        }
    });
}

void SequencerPage::exportSequenceFile()
{
    auto chooser = std::make_shared<juce::FileChooser>(
        "Export Sequence File",
        SequencePresetManager::getPresetsDirectory().getChildFile(
            juce::File::createLegalFileName(seq.currentPattern().name.isNotEmpty() ? seq.currentPattern().name : "Sequence") + ".f64seq"),
        "*.f64seq");

    auto folderFlags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting;
    juce::Component::SafePointer<SequencerPage> safe(this);
    chooser->launchAsync(folderFlags, [safe, chooser](const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file != juce::File() && safe != nullptr)
        {
            SequencePresetManager::exportPresetToFile(file, safe->seq, safe->seq.selectedPatternIndex());
            safe->refreshPresetCombo();
        }
    });
}

} // namespace f64
