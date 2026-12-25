#include "SourceGraph.h"
#include <map>
#include "ModPanel.h"
#include "ModRingKnob.h"
#include "../PluginProcessor.h"

namespace f64 {

// ---------------------------------------------------------------------------
// ConnectionList
// ---------------------------------------------------------------------------
class ConnectionList::Row : public juce::Component, private juce::Timer
{
public:
    Row(ConnectionList& o, juce::ValueTree conn) : owner(o), tree(conn)
    {
        id = (int) conn.getProperty("id", 0);
        slot = (int) conn.getProperty("slot", 0);

        label.setText(slotName(slot) + juce::String::fromUTF8("  \xe2\x86\x92  ")
                      + destDisplayName(tree.getProperty("dest", "").toString()),
                      juce::dontSendNotification);
        label.setFont(uiFont(11.5f));
        label.setMinimumHorizontalScale(0.75f);
        label.setBorderSize({});
        addAndMakeVisible(label);

        amount.setSliderStyle(juce::Slider::LinearHorizontal);
        amount.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 18);
        amount.setRange(-1.0, 1.0, 0.005);
        amount.setDoubleClickReturnValue(true, 0.0);
        amount.setValue((double) conn.getProperty("amount", 0.5), juce::dontSendNotification);
        amount.textFromValueFunction = [](double v)
        {
            if (std::abs(v) < 0.01) return juce::String("0%");
            return (v > 0 ? "+" : "") + juce::String((int) std::round(v * 100.0)) + "%";
        };
        amount.valueFromTextFunction = [](const juce::String& text)
        {
            auto t = text.trim().dropLastCharacters(text.endsWith("%") ? 1 : 0);
            return juce::jlimit(-1.0, 1.0, t.getDoubleValue() * 0.01);
        };
        amount.onValueChange = [this]
        {
            double v = amount.getValue();
            if (std::abs(v) < 0.02)
                v = 0.0;
            tree.setProperty("amount", v, nullptr);
        };
        amount.setColour(juce::Slider::thumbColourId, slotColour(slot));
        amount.setColour(juce::Slider::trackColourId, slotColour(slot).withMultipliedAlpha(0.7f));
        amount.setTooltip("Modulation depth (double-click to reset to 0%)");
        addAndMakeVisible(amount);

        inv.setButtonText("INV");
        inv.setTooltip("Turn the movement upside down");
        inv.setClickingTogglesState(true);
        inv.setToggleState(bool(conn.getProperty("invert", false)), juce::dontSendNotification);
        inv.onClick = [this] { tree.setProperty("invert", inv.getToggleState(), nullptr); };
        ui::styleButton(inv);
        addAndMakeVisible(inv);

        mute.setButtonText("M");
        mute.setTooltip("Switch this connection off without losing it");
        mute.setClickingTogglesState(true);
        mute.setToggleState(bool(conn.getProperty("muted", false)), juce::dontSendNotification);
        mute.onClick = [this] { tree.setProperty("muted", mute.getToggleState(), nullptr); };
        ui::styleButton(mute);
        addAndMakeVisible(mute);

        del.setButtonText("x");
        del.setTooltip("Remove this connection");
        del.onClick = [this] { owner.matrix.removeConnection(id); };
        ui::styleButton(del);
        addAndMakeVisible(del);
        timerCallback();
        startTimerHz(10);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(6, 4);
        auto top = r.removeFromTop(18);
        del.setBounds(top.removeFromRight(18));
        top.removeFromRight(3);
        mute.setBounds(top.removeFromRight(20));
        top.removeFromRight(3);
        inv.setBounds(top.removeFromRight(30));
        top.removeFromLeft(13);
        label.setBounds(top.withTrimmedRight(4));
        amount.setBounds(r.withTrimmedLeft(9));
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(slotColour(slot));
        g.fillEllipse(7.f, 9.5f, 7.f, 7.f);
        g.setColour(ui::line().withAlpha(0.6f));
        g.drawHorizontalLine(getHeight() - 1, 6.f, (float) getWidth() - 6.f);
    }

private:
    void timerCallback() override
    {
        const auto dest = tree.getProperty("dest", "").toString().toStdString();
        const bool locked = owner.matrix.melodicPitchConnection(slot, dest);
        amount.setEnabled(!locked);
        const float value = owner.matrix.effectiveConnectionAmount(slot, dest, (float)(double)tree.getProperty("amount", .5));
        amount.setRange(-juce::jmax(1.f, value), juce::jmax(1.f, value), .005);
        amount.setValue(value, juce::dontSendNotification);
        amount.setTooltip(locked ? "Melodic pitch depth is fixed to the selected octave range (exact semitones)." : "Modulation depth");
    }
    ConnectionList& owner;
    juce::ValueTree tree;
    int id = 0, slot = 0;
    juce::Label label;
    juce::Slider amount;
    juce::TextButton inv, mute, del;
};

class ConnectionList::Model : public juce::ListBoxModel
{
public:
    explicit Model(ConnectionList& o) : owner(o) {}
    int getNumRows() override { return (int) owner.items.size(); }

    void paintListBoxItem(int row, juce::Graphics& g, int, int, bool) override
    {
        juce::ignoreUnused(row, g);
    }

    juce::Component* refreshComponentForRow(int row, bool, juce::Component* existing) override
    {
        std::unique_ptr<juce::Component> toDelete(existing);
        if (row >= 0 && row < (int) owner.items.size())
            return new Row(owner, owner.items[(size_t) row]);
        return nullptr;
    }

private:
    ConnectionList& owner;
};

ConnectionList::ConnectionList(ModMatrix& m, juce::ValueTree matTree, juce::String prefixIn)
    : matrix(m), tree(matTree), prefix(prefixIn)
{
    addAndMakeVisible(list);
    list.setModel(nullptr);
    model = std::make_unique<Model>(*this);
    list.setModel(model.get());
    list.setRowHeight(44);
    ui::styleListBox(list);
    tree.addListener(this);
    refresh();
}

ConnectionList::~ConnectionList()
{
    tree.removeListener(this);
    list.setModel(nullptr);
}

void ConnectionList::refresh()
{
    items.clear();
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto c = tree.getChild(i);
        const auto dest = c.getProperty("dest", "").toString();
        if (prefix.isEmpty() || dest.startsWith(prefix))
            items.push_back(c);
    }
    list.updateContent();
    repaint();
    if (onChange) onChange();
}

void ConnectionList::paintOverChildren(juce::Graphics& g)
{
    if (! items.empty())
        return;
    auto r = getLocalBounds().reduced(24, 16);
    g.setColour(ui::dim());
    g.setFont(uiFont(13.f, true));
    auto text = r.removeFromTop(juce::jmin(120, r.getHeight()));
    g.drawText(prefix.isEmpty() ? "Nothing is modulated yet" : "Nothing moves this pad yet", text.removeFromTop(28), juce::Justification::centredBottom);
    g.setFont(uiFont(12.f));
    g.drawFittedText("Drag a source from above onto any knob.\nIts depth, direction and on/off then appear here.",
                     text.removeFromTop(44), juce::Justification::centred, 2);
}

void ConnectionList::resized()
{
    list.setBounds(getLocalBounds());
}

void ConnectionList::valueTreeChildAdded(juce::ValueTree& parent, juce::ValueTree&)
{
    if (parent == tree) refresh();
}

void ConnectionList::valueTreeChildRemoved(juce::ValueTree& parent, juce::ValueTree&, int)
{
    if (parent == tree) refresh();
}

// ---------------------------------------------------------------------------
// ModPanel - source rows
// ---------------------------------------------------------------------------
class ModPanel::SourceRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    class Badge : public juce::Component
    {
    public:
        void setSlot(int s) { slot = s; repaint(); }

        void paint(juce::Graphics& g) override
        {
            auto rc = getLocalBounds().toFloat().reduced(1.f);
            g.setColour(slotColour(slot));
            g.fillEllipse(rc);
            g.setColour(juce::Colours::black.withAlpha(0.8f));
            g.setFont(uiFont(8.5f, true));
            g.drawFittedText(slotShortName(slot), rc.reduced(1.f, 0.f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
        }

        void mouseDrag(const juce::MouseEvent&) override
        {
            if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor(this))
            {
                juce::Image snap(juce::Image::ARGB, 28, 28, true);
                {
                    juce::Graphics g(snap);
                    g.setColour(slotColour(slot));
                    g.fillEllipse(2.f, 2.f, 24.f, 24.f);
                    g.setColour(juce::Colours::black.withAlpha(0.85f));
                    g.setFont(uiFont(9.f, true));
                    g.drawText(slotShortName(slot), 2, 2, 24, 24, juce::Justification::centred);
                }
                c->startDragging("f64mod:" + juce::String(slot), this, juce::ScaledImage(snap), false, nullptr);
            }
        }
        void mouseDown(const juce::MouseEvent&) override {}
        void mouseUp(const juce::MouseEvent&) override {}

    private:
        int slot = 0;
    };

    class MiniVisualizer : public juce::Component
    {
    public:
        explicit MiniVisualizer(ModMatrix& m) : graph(m) {}
        void setSlot(int s) { graph.setSlot(s); repaint(); }
        void tick() { if (graph.tick()) repaint(); }
        void paint(juce::Graphics& g) override { graph.paint(g, getLocalBounds().toFloat(), false); }
    private:
        SourceGraph graph;
    };

    explicit SourceRow(ModPanel& o) : owner(o), visualizer(o.matrixRef)
    {
        badge.setInterceptsMouseClicks(false, false);
        visualizer.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(badge);
        name.setFont(uiFont(11.f, true));
        name.setBorderSize({});
        name.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(name);
        addAndMakeVisible(visualizer);
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        setTooltip("Drag onto a knob to move it with this source. Click to edit the source.");
    }

    void openEditor() { owner.openSourceEditor(slot, this); }
    int slotShown() const { return slot; }

    void setSlot(int s)
    {
        slot = s;
        badge.setSlot(s);
        name.setText(sourceName(owner.matrixRef.sourceState(s), s), juce::dontSendNotification);
        visualizer.setSlot(s);
        repaint();
    }

    void refresh()
    {
        visualizer.tick();
        if (const auto own = sourceName(owner.matrixRef.sourceState(slot), slot); own != name.getText())
            name.setText(own, juce::dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(5, 4);
        auto top = r.removeFromTop(16);
        badge.setBounds(top.removeFromLeft(17));
        top.removeFromLeft(5);
        name.setBounds(top);
        r.removeFromTop(2);
        visualizer.setBounds(r);
    }

    void paint(juce::Graphics& g) override
    {
        const bool over = isMouseOver(true);
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(ui::panelHi().withMultipliedBrightness(over ? 1.15f : 0.9f));
        g.fillRoundedRectangle(r, 4.f);
        g.setColour(over ? slotColour(slot).withAlpha(0.7f) : ui::line().withAlpha(0.7f));
        g.drawRoundedRectangle(r, 4.f, 1.f);
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void mouseDown(const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (! dragging && e.getDistanceFromDragStart() > 4)
        {
            dragging = true;
            badge.mouseDrag(e);
        }
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (! dragging && getLocalBounds().contains(e.getPosition()))
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<SourceRow>(this)] { if (safe != nullptr) safe->openEditor(); });
    }

private:
    ModPanel& owner;
    int slot = 0;
    bool dragging = false;
    Badge badge;
    juce::Label name;
    MiniVisualizer visualizer;
};

// ---------------------------------------------------------------------------
// ModPanel - per-source editor popups
// ---------------------------------------------------------------------------
class ModPanel::SourceEditorContent : public juce::Component
{
public:
    class StepGrid : public juce::Component
    {
    public:
        StepGrid(ModMatrix& m, int slot_) : matrix(m), slot(slot_) {}

        void paint(juce::Graphics& g) override
        {
            auto* seq = dynamic_cast<SeqSource*>(matrix.sourceAt(slot));
            if (seq == nullptr)
                return;
            const int N = clampRange(seq->numSteps.load(), 1, 32);
            const float w = (float) getWidth() / (float) N;
            const float h = (float) getHeight();
            const bool isQuantized = seq->quantize.load();
            const int octs = clampRange(seq->octaves.load(), 1, 4);
            const uint16_t mask = (uint16_t) seq->noteMask.load();

            g.fillAll(ui::bg());

            if (isQuantized)
            {
                const int totalSemis = octs * 12;
                for (int s = 0; s <= totalSemis; ++s)
                {
                    if ((mask & (1 << (s % 12))) != 0)
                    {
                        const float yLine = h - (float) s / (float) totalSemis * (h - 4.f) - 2.f;
                        g.setColour(s % 12 == 0 ? ui::line().brighter(0.3f) : ui::line().withAlpha(0.2f));
                        g.drawHorizontalLine((int) yLine, 0.f, (float) getWidth());
                    }
                }
            }

            for (int i = 0; i < N; ++i)
            {
                float v = juce::jlimit(0.f, 1.f, seq->steps[(size_t) i].load());
                if (isQuantized)
                    v = quantizeValue(v, mask, octs);
                const float bh = juce::jmax(2.f, v * (h - 4.f));
                g.setColour(slotColour(slot).withAlpha(0.35f + 0.6f * v));
                g.fillRect(w * (float) i + 1.f, h - bh - 2.f, w - 2.f, bh);

                if (isQuantized && w >= 14.f && v > 0.04f)
                {
                    g.setColour(ui::txt().withAlpha(0.85f));
                    g.setFont(uiFont(juce::jmin(9.0f, w * 0.45f)));
                    auto noteStr = noteNameForValue(v, octs);
                    g.drawText(noteStr, (int) (w * (float) i), (int) (h - bh - 2.f), (int) w, 12, juce::Justification::centred, false);
                }
            }
            g.setColour(ui::line());
            g.drawRect(getLocalBounds(), 1);
        }

        void mouseDown(const juce::MouseEvent& e) override { setFromMouse(e); }
        void mouseDrag(const juce::MouseEvent& e) override { setFromMouse(e); }

    private:
        void setFromMouse(const juce::MouseEvent& e)
        {
            auto* seq = dynamic_cast<SeqSource*>(matrix.sourceAt(slot));
            if (seq == nullptr)
                return;
            const int N = clampRange(seq->numSteps.load(), 1, 32);
            const int idx = clampRange((int) ((float) e.x / (float) juce::jmax(1, getWidth()) * (float) N), 0, N - 1);
            float v = 1.f - (float) e.y / (float) juce::jmax(1, getHeight());
            if (seq->quantize.load())
            {
                const int octs = clampRange(seq->octaves.load(), 1, 4);
                v = quantizeValue(v, (uint16_t) seq->noteMask.load(), octs);
            }
            matrix.setSeqStep(slot, idx, v);
            repaint();
        }
        ModMatrix& matrix;
        int slot;
    };

    class OctaveKeyboardSelector : public juce::Component
    {
    public:
        OctaveKeyboardSelector(ModMatrix& m, int slot_, juce::ValueTree stateTree)
            : matrix(m), slot(slot_), st(stateTree) {}

        void paint(juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat();
            const float w = bounds.getWidth();
            const float h = bounds.getHeight();
            const float kw = w / 7.0f;
            const float bw = kw * 0.62f;
            const float bh = h * 0.60f;

            auto* seq = dynamic_cast<SeqSource*>(matrix.sourceAt(slot));
            const int mask = seq != nullptr ? seq->noteMask.load() : (int) st.getProperty("noteMask", 0x0FFF);
            const auto activeCol = slotColour(slot);

            static const int whiteNotes[7] = { 0, 2, 4, 5, 7, 9, 11 };
            static const char* whiteNames[7] = { "C", "D", "E", "F", "G", "A", "B" };

            // Draw 7 white keys
            for (int i = 0; i < 7; ++i)
            {
                const float kx = (float) i * kw;
                juce::Rectangle<float> kRect(kx + 0.5f, 0.5f, kw - 1.0f, h - 1.0f);
                const bool on = (mask & (1 << whiteNotes[i])) != 0;

                if (on)
                {
                    g.setColour(activeCol.withAlpha(0.70f));
                    g.fillRoundedRectangle(kRect, 2.0f);
                    g.setColour(ui::line());
                    g.drawRoundedRectangle(kRect, 2.0f, 1.0f);
                    g.setColour(ui::bg().darker(0.8f));
                    g.setFont(uiFont(9.5f).boldened());
                    g.drawText(whiteNames[i], kRect.removeFromBottom(14.0f), juce::Justification::centred, false);
                }
                else
                {
                    g.setColour(juce::Colour(0xFF1E1A18));
                    g.fillRoundedRectangle(kRect, 2.0f);
                    g.setColour(ui::line().withAlpha(0.6f));
                    g.drawRoundedRectangle(kRect, 2.0f, 1.0f);
                    g.setColour(ui::dim().withAlpha(0.45f));
                    g.setFont(uiFont(9.0f));
                    g.drawText(whiteNames[i], kRect.removeFromBottom(14.0f), juce::Justification::centred, false);
                }
            }

            // Draw 5 black keys
            struct BlackKeyDef { int note; const char* name; float centreXRatio; };
            const BlackKeyDef blackKeys[5] = {
                { 1,  "C#", 1.0f },
                { 3,  "D#", 2.0f },
                { 6,  "F#", 4.0f },
                { 8,  "G#", 5.0f },
                { 10, "A#", 6.0f }
            };

            for (int i = 0; i < 5; ++i)
            {
                const float cx = blackKeys[i].centreXRatio * kw;
                juce::Rectangle<float> bkRect(cx - bw * 0.5f, 0.5f, bw, bh);
                const bool on = (mask & (1 << blackKeys[i].note)) != 0;

                if (on)
                {
                    g.setColour(activeCol);
                    g.fillRoundedRectangle(bkRect, 2.0f);
                    g.setColour(ui::line());
                    g.drawRoundedRectangle(bkRect, 2.0f, 1.0f);
                    g.setColour(ui::bg().darker(0.9f));
                    g.setFont(uiFont(8.0f).boldened());
                    g.drawText(blackKeys[i].name, bkRect.removeFromBottom(12.0f), juce::Justification::centred, false);
                }
                else
                {
                    g.setColour(juce::Colour(0xFF0C0A09));
                    g.fillRoundedRectangle(bkRect, 2.0f);
                    g.setColour(ui::line().withAlpha(0.8f));
                    g.drawRoundedRectangle(bkRect, 2.0f, 1.0f);
                    g.setColour(ui::dim().withAlpha(0.45f));
                    g.setFont(uiFont(7.5f));
                    g.drawText(blackKeys[i].name, bkRect.removeFromBottom(12.0f), juce::Justification::centred, false);
                }
            }
        }

        void mouseDown(const juce::MouseEvent& e) override
        {
            const float w = (float) getWidth();
            const float h = (float) getHeight();
            const float kw = w / 7.0f;
            const float bw = kw * 0.62f;
            const float bh = h * 0.60f;

            auto* seq = dynamic_cast<SeqSource*>(matrix.sourceAt(slot));
            int mask = seq != nullptr ? seq->noteMask.load() : (int) st.getProperty("noteMask", 0x0FFF);

            int clickedNote = -1;

            if (e.position.y <= bh)
            {
                struct BlackKeyDef { int note; float centreXRatio; };
                const BlackKeyDef blackKeys[5] = {
                    { 1, 1.0f }, { 3, 2.0f }, { 6, 4.0f }, { 8, 5.0f }, { 10, 6.0f }
                };
                for (int i = 0; i < 5; ++i)
                {
                    const float cx = blackKeys[i].centreXRatio * kw;
                    if (e.position.x >= cx - bw * 0.5f && e.position.x <= cx + bw * 0.5f)
                    {
                        clickedNote = blackKeys[i].note;
                        break;
                    }
                }
            }

            if (clickedNote < 0)
            {
                static const int whiteNotes[7] = { 0, 2, 4, 5, 7, 9, 11 };
                int wi = clampRange((int) (e.position.x / kw), 0, 6);
                clickedNote = whiteNotes[wi];
            }

            if (clickedNote >= 0)
            {
                if (e.mods.isPopupMenu())
                {
                    if (mask == (1 << clickedNote))
                        mask = 0x0FFF;
                    else
                        mask = (1 << clickedNote);
                }
                else
                {
                    mask ^= (1 << clickedNote);
                    if ((mask & 0x0FFF) == 0)
                        mask = 0x0FFF;
                }

                st.setProperty("noteMask", mask, nullptr);
                matrix.setSourceParam(slot, "noteMask", mask);
                repaint();
                if (onMaskChanged)
                    onMaskChanged();
            }
        }

        std::function<void()> onMaskChanged;

    private:
        ModMatrix& matrix;
        int slot;
        juce::ValueTree st;
    };

    SourceEditorContent(ModMatrix& m, int slot_, Forge64Processor* proc)
        : matrix(m), slot(slot_), st(m.sourceState(slot_))
    {
        const int cls = slotClassOf(slot);

        defaults = cls == SC_LFO ? LFOSource::makeDefault() : cls == SC_RND ? RandomSource::makeDefault()
                 : cls == SC_ENV ? EnvSource::makeDefault() : cls == SC_SEQ ? SeqSource::makeDefault() : juce::ValueTree("MIDI");
        if (cls != SC_SEQ)
        {
            auto* view = new SourceGraphView(matrix, slot);
            view->getValue = [this](const juce::String& key) { return (double) st.getProperty(key, 0.0); };
            view->setValue = [this](const juce::String& key, double v) { setFromGraph(key, v); };
            view->describe = [this](const juce::String& key) { return describe(key); };
            addRow(nullptr, view, cls == SC_ENV ? 150 : cls == SC_LFO || cls == SC_RND ? 116 : 60, true);
        }

        if (cls == SC_LFO)
        {
            addCombo("shape", "Shape", { "Sine", "Triangle", "Saw", "Square", "Random steps", "Random, gliding" });
            addSlider("rate", "Rate", 0.01, 40.0, 0.01, 0.4);
            addToggle("sync", "Follow the tempo");
            addDivCombo();
            addToggle("uni", "One-sided (0 to 1)");
            addSlider("glide", "Glide", 0.0, 1.0, 0.01, 1.0);
            addSlider("phase", "Phase", 0.0, 1.0, 0.01, 1.0);
            addToggle("resetOnPad", "Reset on pad trigger");
            addEnvTriggerRow(proc);
        }
        else if (cls == SC_RND)
        {
            addCombo("kind", "Kind", { "Sample/Hold", "Smooth Random", "Drunk Walk", "Steps by Chance", "Lorenz Chaos" });
            addSlider("rate", "Rate", 0.01, 40.0, 0.01, 0.4);
            addToggle("sync", "Follow the tempo");
            addDivCombo();
            addSlider("p1", "Step / Chance", 0.0, 1.0, 0.01, 1.0);
            addToggle("uni", "One-sided (0 to 1)");
            addToggle("resetOnPad", "Reset on pad trigger");
            addEnvTriggerRow(proc);
            addTrigger("Reseed / Reset");
        }
        else if (cls == SC_ENV)
        {
            addEnvTriggerRow(proc);
            addSlider("dly", "Delay", 0.0, 10.0, 0.001, 0.35);
            addSlider("atk", "Attack", 0.0005, 10.0, 0.001, 0.3);
            addSlider("hold", "Hold", 0.0, 10.0, 0.001, 0.35);
            addSlider("dec", "Decay", 0.0005, 10.0, 0.001, 0.3);
            addSlider("sus", "Sustain", 0.0, 1.0, 0.001, 1.0);
            addSlider("rel", "Release", 0.0005, 10.0, 0.001, 0.3);
            addSlider("curve", "Curve", -1.0, 1.0, 0.01, 1.0);
            addToggle("loop", "Repeat");
            addTrigger("Tap / Retrigger");
        }
        else if (cls == SC_SEQ)
        {
            addNumStepsSlider();
            addStepGridRow();
            addQuantizeToggle();
            addOctavesSlider();
            addKeyboardSelectorRow();
            addSlider("rate", "Rate", 0.01, 40.0, 0.01, 0.4);
            addToggle("sync", "Follow the tempo");
            addDivCombo();
            addSlider("gate", "Gate", 0.05, 1.0, 0.01, 1.0);
            addSlider("slew", "Slew", 0.0, 1.0, 0.01, 1.0);
            addSlider("swing", "Swing", 0.0, 0.6, 0.01, 1.0);
            addCombo("dir", "Direction", { "Forward", "Reverse", "Ping-Pong", "Random" });
            addToggle("uni", "One-sided (0 to 1)");
            addTrigger("Restart");
        }
        addSlider("offset", "Offset", -1.0, 1.0, 0.001, 1.0);

        updateFaint();
        setSize(330, layoutHeight());
    }

    ~SourceEditorContent() override
    {
        deleteAllChildren();
    }

    int layoutHeight() const
    {
        int h = 8;
        for (const auto& r : rows)
            h += r.h;
        return h;
    }

    void resized() override
    {
        int y = 4;
        const int w = getWidth();
        for (const auto& r : rows)
        {
            if (r.fullWidth)
            {
                if (r.l != nullptr)
                    r.l->setBounds(6, y + 2, 88, r.h - 6);
                r.c->setBounds(6, y + 2, w - 12, r.h - 6);
            }
            else if (r.l != nullptr)
            {
                r.l->setBounds(6, y + 2, 88, r.h - 6);
                r.c->setBounds(98, y + 2, w - 104, r.h - 6);
            }
            else
            {
                r.c->setBounds(98, y + 2, w - 104, r.h - 6);
            }
            y += r.h;
        }
    }

    // The sliders were made before they had this window's look
    void parentHierarchyChanged() override { if (getParentComponent() != nullptr) sendLookAndFeelChange(); }

private:
    static juce::String write(const juce::String& key, double value)
    {
        const float v = (float) value;
        if (key == "rate") return ValueText::number(v, 2) + " Hz";
        if (key == "dly" || key == "atk" || key == "hold" || key == "dec" || key == "rel") return ValueText::time(v);
        if (key == "phase") return juce::String(juce::roundToInt(v * 360.f)) + juce::String::fromUTF8("\xc2\xb0");
        if (key == "offset" || key == "curve") return ValueText::signedNumber(v * 100.f, 1) + "%";
        return ValueText::write(ValueText::Unit::Percent, v);
    }

    void setFromGraph(const juce::String& key, double v)
    {
        const auto it = controls.find(key);
        if (it == controls.end()) return;
        if (auto* s = dynamic_cast<juce::Slider*>(it->second)) s->setValue(v, juce::sendNotificationSync);
        else if (auto* c = dynamic_cast<juce::ComboBox*>(it->second)) c->setSelectedId(juce::jlimit(1, c->getNumItems(), (int) v + 1), juce::sendNotificationSync);
    }

    juce::String describe(const juce::String& key) const
    {
        const auto it = controls.find(key);
        if (it == controls.end()) return {};
        juce::String label;
        for (const auto& r : rows) if (r.c == it->second && r.l != nullptr) label = r.l->getText() + " ";
        if (auto* s = dynamic_cast<juce::Slider*>(it->second)) return label + write(key, s->getValue());
        if (auto* c = dynamic_cast<juce::ComboBox*>(it->second)) return label + c->getText();
        return label;
    }

    // What has no effect with the present settings is drawn faint
    void updateFaint()
    {
        const auto on = [this](const char* key) { return (bool) st.getProperty(key, false); };
        const auto faint = [this](const char* key, bool isFaint)
        {
            const auto it = controls.find(key);
            if (it == controls.end()) return;
            for (const auto& r : rows)
                if (r.c == it->second)
                    for (auto* c : { static_cast<juce::Component*>(r.l), r.c })
                        if (c != nullptr) c->setAlpha(isFaint ? 0.4f : 1.f);
        };
        const int cls = slotClassOf(slot);
        faint("rate", on("sync"));
        faint("div", ! on("sync"));
        if (cls == SC_LFO)
        {
            const int shape = (int) st.getProperty("shape", 0);
            faint("glide", shape != 5);
            faint("phase", shape >= 4);
        }
        if (cls == SC_RND)
        {
            const int kind = (int) st.getProperty("kind", 0);
            faint("p1", kind != 2 && kind != 3);
        }
        if (cls == SC_LFO || cls == SC_RND) faint("trigPad", ! on("resetOnPad"));
        if (cls == SC_SEQ) { faint("octaves", ! on("quantize")); faint("noteMask", ! on("quantize")); }
    }

    void addRow(juce::Label* l, juce::Component* c, int h, bool fullWidth = false)
    {
        if (l != nullptr)
            addAndMakeVisible(l);
        addAndMakeVisible(c);
        rows.push_back({ l, c, h, fullWidth });
    }

    void addSlider(const juce::String& key, const juce::String& text,
                   double min, double max, double interval, double skew)
    {
        auto* l = new juce::Label();
        l->setText(text, juce::dontSendNotification);
        l->setFont(uiFont(11.f));
        l->setColour(juce::Label::textColourId, ui::dim());

        auto* s = new juce::Slider();
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 18);
        s->setNormalisableRange(juce::NormalisableRange<double>(min, max, interval, skew));
        s->setValue((double) st.getProperty(key, key == "offset" ? 0.0 : min), juce::dontSendNotification);
        s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 18);
        s->setDoubleClickReturnValue(true, juce::jlimit(min, max, (double) defaults.getProperty(key, 0.0)));
        s->textFromValueFunction = [key](double v) { return write(key, v); };
        s->valueFromTextFunction = [key, s](const juce::String& typed)
        {
            return s->proportionOfLengthToValue(ValueText::positionOf(typed, [&](double at) { return write(key, s->proportionOfLengthToValue(at)); }));
        };
        s->updateText();
        controls[key] = s;
        if (key == "offset")
        {
            s->setTooltip("Shift this source's modulation centre. Added to the destination knob's base value through the connection amount. Double-click to reset.");
            s->setComponentID("source-offset");
        }
        s->setColour(juce::Slider::thumbColourId, slotColour(slot));
        s->setColour(juce::Slider::trackColourId, slotColour(slot).withMultipliedAlpha(0.7f));
        s->onValueChange = [this, key, s] { matrix.setSourceParam(slot, key, s->getValue()); };
        addRow(l, s, 26);
    }

    void addCombo(const juce::String& key, const juce::String& text, juce::StringArray items)
    {
        auto* l = new juce::Label();
        l->setText(text, juce::dontSendNotification);
        l->setFont(uiFont(11.f));
        l->setColour(juce::Label::textColourId, ui::dim());

        auto* cb = new juce::ComboBox();
        ui::styleCombo(*cb);
        for (int i = 0; i < items.size(); ++i)
            cb->addItem(items[i], i + 1);
        cb->setSelectedId((int) st.getProperty(key, 0) + 1, juce::dontSendNotification);
        controls[key] = cb;
        cb->onChange = [this, key, cb] { matrix.setSourceParam(slot, key, cb->getSelectedId() - 1); updateFaint(); };
        addRow(l, cb, 26);
    }

    void addDivCombo()
    {
        juce::StringArray divs;
        for (int i = 0; i < kNumSyncDivs; ++i)
            divs.add(kSyncDivNames[i]);
        addCombo("div", "Note Length", divs);
    }

    void addNumStepsSlider()
    {
        auto* l = new juce::Label();
        l->setText("Steps", juce::dontSendNotification);
        l->setFont(uiFont(11.f));
        l->setColour(juce::Label::textColourId, ui::dim());

        auto* s = new juce::Slider();
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 18);
        s->setNormalisableRange(juce::NormalisableRange<double>(1.0, 32.0, 1.0, 1.0));
        s->setValue((double) st.getProperty("numSteps", 16), juce::dontSendNotification);
        s->setColour(juce::Slider::thumbColourId, slotColour(slot));
        s->setColour(juce::Slider::trackColourId, slotColour(slot).withMultipliedAlpha(0.7f));
        s->onValueChange = [this, s]
        {
            matrix.setSourceParam(slot, "numSteps", (int) s->getValue());
            if (stepGrid != nullptr)
                stepGrid->repaint();
        };
        addRow(l, s, 26);
    }

    void addQuantizeToggle()
    {
        auto* tb = new juce::ToggleButton("Play notes of a scale");
        ui::styleToggle(*tb);
        tb->setToggleState(bool(st.getProperty("quantize", false)), juce::dontSendNotification);
        tb->onClick = [this, tb]
        {
            matrix.setSourceParam(slot, "quantize", tb->getToggleState());
            updateFaint();
            if (stepGrid != nullptr)
                stepGrid->repaint();
        };
        addRow(nullptr, tb, 24);
    }

    void addOctavesSlider()
    {
        auto* l = new juce::Label();
        l->setText("Octaves", juce::dontSendNotification);
        l->setFont(uiFont(11.f));
        l->setColour(juce::Label::textColourId, ui::dim());

        auto* s = new juce::Slider();
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 18);
        s->setNormalisableRange(juce::NormalisableRange<double>(1.0, 4.0, 1.0, 1.0));
        s->setValue((double) st.getProperty("octaves", 2), juce::dontSendNotification);
        s->setColour(juce::Slider::thumbColourId, slotColour(slot));
        s->setColour(juce::Slider::trackColourId, slotColour(slot).withMultipliedAlpha(0.7f));
        controls["octaves"] = s;
        s->onValueChange = [this, s]
        {
            matrix.setSourceParam(slot, "octaves", (int) s->getValue());
            if (stepGrid != nullptr)
                stepGrid->repaint();
        };
        addRow(l, s, 26);
    }

    void addKeyboardSelectorRow()
    {
        auto* l = new juce::Label();
        l->setText("Scale Notes", juce::dontSendNotification);
        l->setFont(uiFont(11.f));
        l->setColour(juce::Label::textColourId, ui::dim());

        keyboardSelector = new OctaveKeyboardSelector(matrix, slot, st);
        keyboardSelector->onMaskChanged = [this]
        {
            if (stepGrid != nullptr)
                stepGrid->repaint();
        };
        controls["noteMask"] = keyboardSelector;
        addRow(l, keyboardSelector, 44);
    }

    void addStepGridRow()
    {
        stepGrid = new StepGrid(matrix, slot);
        addRow(nullptr, stepGrid, 96, true);
    }

    void addToggle(const juce::String& key, const juce::String& text)
    {
        auto* tb = new juce::ToggleButton(text);
        ui::styleToggle(*tb);
        tb->setToggleState(bool(st.getProperty(key, false)), juce::dontSendNotification);
        if (key == "resetOnPad") tb->setTooltip("Restart this shared modulator on each hit of the selected pad, or any pad. Leave off for free-running modulation.");
        tb->onClick = [this, key, tb] { matrix.setSourceParam(slot, key, tb->getToggleState()); updateFaint(); };
        addRow(nullptr, tb, 24);
    }

    void addTrigger(const juce::String& text)
    {
        auto* b = new juce::TextButton(text);
        ui::styleButton(*b);
        b->onClick = [this] { matrix.retriggerSource(slot); };
        addRow(nullptr, b, 28);
    }

    void addEnvTriggerRow(Forge64Processor* proc)
    {
        auto* l = new juce::Label();
        l->setText("Started By", juce::dontSendNotification);
        l->setFont(uiFont(11.f));
        l->setColour(juce::Label::textColourId, ui::dim());

        class PadLearner : public juce::Component, private juce::Timer
        {
        public:
            PadLearner(Forge64Processor* p, ModMatrix& m, int sl, juce::ValueTree& tree)
                : proc(p), matrix(m), slot(sl), st(tree)
            {
                ui::styleCombo(combo);
                combo.addItem("Any pad", 1);
                for (int i = 0; i < kNumPads; ++i)
                {
                    const int b = i / kPadsPerBank;
                    const char bc = (char) ('A' + b);
                    const juce::String name = "Pad " + juce::String::charToString(bc)
                                            + juce::String::formatted("%02d", (i % kPadsPerBank) + 1);
                    combo.addItem(name, i + 2);
                }
                if (slotClassOf(slot) == SC_ENV) combo.addItem("Any MIDI note", kNumPads + 2);

                int curPad = (int) st.getProperty("trigPad", -1);
                if (curPad >= 0 && curPad < kNumPads)
                    combo.setSelectedId(curPad + 2, juce::dontSendNotification);
                else if (curPad == -2)
                    combo.setSelectedId(kNumPads + 2, juce::dontSendNotification);
                else
                    combo.setSelectedId(1, juce::dontSendNotification);

                combo.onChange = [this]
                {
                    int id = combo.getSelectedId();
                    int pVal = -1;
                    if (id == 1) pVal = -1;
                    else if (id == kNumPads + 2) pVal = -2;
                    else pVal = id - 2;
                    matrix.setSourceParam(slot, "trigPad", pVal);
                };
                addAndMakeVisible(combo);

                learnBtn.setButtonText("LEARN");
                ui::styleButton(learnBtn);
                learnBtn.setTooltip("Touch or hit a pad to assign as modulator trigger");
                learnBtn.onClick = [this]
                {
                    learning = ! learning;
                    if (learning)
                    {
                        learnBtn.setButtonText("HIT PAD...");
                        learnBtn.setColour(juce::TextButton::buttonColourId, ui::activeFill());
                        if (proc) lastTrigger = proc->getPadTriggerSerial();
                        startTimerHz(30);
                    }
                    else
                    {
                        stopLearning();
                    }
                };
                addAndMakeVisible(learnBtn);
            }

            ~PadLearner() override { stopTimer(); }

            void stopLearning()
            {
                learning = false;
                stopTimer();
                learnBtn.setButtonText("LEARN");
                learnBtn.setColour(juce::TextButton::buttonColourId, ui::panelHi());
            }

            void timerCallback() override
            {
                if (! learning || ! proc) return;
                int current = proc->getLastTriggeredPad();
                if (current >= 0 && current < kNumPads && proc->getPadTriggerSerial() != lastTrigger)
                {
                    combo.setSelectedId(current + 2, juce::sendNotificationSync);
                    stopLearning();
                }
            }

            void resized() override
            {
                auto r = getLocalBounds();
                learnBtn.setBounds(r.removeFromRight(64));
                r.removeFromRight(4);
                combo.setBounds(r);
            }

        private:
            Forge64Processor* proc;
            ModMatrix& matrix;
            int slot;
            juce::ValueTree& st;
            juce::ComboBox combo;
            juce::TextButton learnBtn;
            bool learning = false;
            uint64_t lastTrigger = 0;
        };

        auto* learner = new PadLearner(proc, matrix, slot, st);
        controls["trigPad"] = learner;
        addRow(l, learner, 28);
    }

    struct RowSpec { juce::Label* l; juce::Component* c; int h; bool fullWidth = false; };

    ModMatrix& matrix;
    int slot;
    juce::ValueTree st;
    std::vector<RowSpec> rows;
    StepGrid* stepGrid = nullptr;
    OctaveKeyboardSelector* keyboardSelector = nullptr;
    juce::ValueTree defaults;
    std::map<juce::String, juce::Component*> controls;
};

// ---------------------------------------------------------------------------
// ModPanel - In-window Source Inspector Overlay
// ---------------------------------------------------------------------------
class ModPanel::SourceInspectorOverlay : public juce::Component
{
public:
    SourceInspectorOverlay(ModPanel& o, ModMatrix& m, int slot_, Forge64Processor* proc)
        : owner(o), matrix(m), slot(slot_)
    {
        setWantsKeyboardFocus(true);

        backBtn.setButtonText("BACK");
        backBtn.setTooltip("Close inspector");
        ui::styleButton(backBtn);
        backBtn.onClick = [this] { owner.closeInspector(); };
        addAndMakeVisible(backBtn);

        badge.setSlot(slot);
        addAndMakeVisible(badge);

        title.setText(sourceName(owner.matrixRef.sourceState(slot), slot), juce::dontSendNotification);
        title.setFont(uiFont(13.f, true));
        title.setColour(juce::Label::textColourId, ui::txt());
        addAndMakeVisible(title);

        prevBtn.setButtonText("<");
        prevBtn.setTooltip("Previous modulator (Up arrow key)");
        ui::styleButton(prevBtn);
        prevBtn.onClick = [this] { owner.openSourceEditor((slot - 1 + kNumSlots) % kNumSlots, nullptr); };
        addAndMakeVisible(prevBtn);

        nextBtn.setButtonText(">");
        nextBtn.setTooltip("Next modulator (Down arrow key)");
        ui::styleButton(nextBtn);
        nextBtn.onClick = [this] { owner.openSourceEditor((slot + 1) % kNumSlots, nullptr); };
        addAndMakeVisible(nextBtn);

        closeBtn.setButtonText(juce::String::charToString(0x00D7)); // Ã—
        ui::styleButton(closeBtn);
        closeBtn.onClick = [this] { owner.closeInspector(); };
        addAndMakeVisible(closeBtn);

        content = std::make_unique<SourceEditorContent>(matrix, slot, proc);
        viewport = std::make_unique<juce::Viewport>();
        viewport->setViewedComponent(content.get(), false);
        viewport->setScrollBarsShown(true, false);
        addAndMakeVisible(viewport.get());
    }

    ~SourceInspectorOverlay() override = default;

    void resized() override
    {
        auto r = getLocalBounds();
        auto topBar = r.removeFromTop(36).reduced(6, 4);
        backBtn.setBounds(topBar.removeFromLeft(54));
        topBar.removeFromLeft(4);
        badge.setBounds(topBar.removeFromLeft(22).withSizeKeepingCentre(22, 22));
        topBar.removeFromLeft(6);
        closeBtn.setBounds(topBar.removeFromRight(24));
        topBar.removeFromRight(4);
        nextBtn.setBounds(topBar.removeFromRight(22));
        topBar.removeFromRight(2);
        prevBtn.setBounds(topBar.removeFromRight(22));
        topBar.removeFromRight(6);
        title.setBounds(topBar);

        r.removeFromTop(2);
        viewport->setBounds(r.reduced(4, 2));
        if (content != nullptr)
            content->setSize(viewport->getMaximumVisibleWidth(), content->layoutHeight());
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(ui::panel().darker(0.18f));
        g.setColour(ui::panelHi());
        g.fillRect(0, 0, getWidth(), 36);
        g.setColour(slotColour(slot));
        g.fillRect(0, 34, getWidth(), 2);
        g.setColour(ui::line());
        g.drawRect(getLocalBounds(), 1);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            owner.closeInspector();
            return true;
        }
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::leftKey)
        {
            owner.openSourceEditor((slot - 1 + kNumSlots) % kNumSlots, nullptr);
            return true;
        }
        if (key == juce::KeyPress::downKey || key == juce::KeyPress::rightKey)
        {
            owner.openSourceEditor((slot + 1) % kNumSlots, nullptr);
            return true;
        }
        return false;
    }

private:
    ModPanel& owner;
    ModMatrix& matrix;
    int slot = 0;
    juce::TextButton backBtn;
    SourceRow::Badge badge;
    juce::Label title;
    juce::TextButton prevBtn;
    juce::TextButton nextBtn;
    juce::TextButton closeBtn;
    std::unique_ptr<SourceEditorContent> content;
    std::unique_ptr<juce::Viewport> viewport;
};

// ---------------------------------------------------------------------------
// ModPanel
// ---------------------------------------------------------------------------
ModPanel::ModPanel(ModMatrix& m, juce::ValueTree, juce::ValueTree matTree, Forge64Processor* proc)
    : matrixRef(m), procPtr(proc)
{
    titleA = ui::makeLabel("MODULATION   drag a source onto any knob", 11.f, ui::dim());
    titleB = ui::makeLabel("CONNECTIONS", 11.f, ui::dim());
    addAndMakeVisible(titleA.get());
    addAndMakeVisible(titleB.get());

    static const std::pair<const char*, const char*> classes[] = {
        { "LFO", "Repeating shapes" }, { "RANDOM", "Random and chaotic movement" }, { "ENV", "Envelopes that start with a pad or a key" },
        { "SEQ", "Step sequences" }, { "MIDI", "Velocity, wheel and the other MIDI controllers" }, { "MACRO", "The eight macro knobs" } };
    static const int slotClasses[] = { SC_LFO, SC_RND, SC_ENV, SC_SEQ, SC_MIDI, SC_MACRO };
    for (int i = 0; i < 6; ++i)
    {
        auto b = std::make_unique<juce::TextButton>(classes[i].first);
        b->setTooltip(classes[i].second);
        b->setColour(juce::TextButton::textColourOnId, ui::accentHot());
        b->onClick = [this, c = slotClasses[i]] { showSourceClass(c); };
        addAndMakeVisible(*b);
        classButtons.push_back(std::move(b));
    }

    conns = std::make_unique<ConnectionList>(m, matTree);
    addAndMakeVisible(conns.get());

    allButton = std::make_unique<juce::TextButton>("ALL");
    padButton = std::make_unique<juce::TextButton>("THIS PAD");
    allButton->setTooltip("Show every connection");
    padButton->setTooltip("Show only what moves the selected pad");
    allButton->onClick = [this] { onlyThisPad = false; updateFilter(); };
    padButton->onClick = [this] { onlyThisPad = true; updateFilter(); };
    addAndMakeVisible(*allButton);
    addAndMakeVisible(*padButton);
    conns->onChange = [this] { titleB->setText("CONNECTIONS   " + juce::String(conns->size()), juce::dontSendNotification); };

    updateFilter();
    conns->onChange();
    showSourceClass(SC_LFO);
    startTimerHz(30);
}

ModPanel::~ModPanel()
{
    stopTimer();
    inspector.reset();
}

void ModPanel::setPad(int pad)
{
    if (pad == shownPad)
        return;
    shownPad = pad;
    updateFilter();
}

void ModPanel::updateFilter()
{
    allButton->setToggleState(! onlyThisPad, juce::dontSendNotification);
    padButton->setToggleState(onlyThisPad, juce::dontSendNotification);
    padButton->setButtonText("ONLY " + padName(shownPad));
    conns->setPrefix(onlyThisPad ? "p" + juce::String(shownPad) + "_" : juce::String());
}

void ModPanel::showSourceClass(int slotClass)
{
    static const int order[] = { SC_LFO, SC_RND, SC_ENV, SC_SEQ, SC_MIDI, SC_MACRO };
    for (int i = 0; i < 6; ++i)
        classButtons[(size_t) i]->setToggleState(order[i] == slotClass, juce::dontSendNotification);
    shownClass = slotClass;
    sources.clear();
    for (int s = 0; s < kNumSlots; ++s)
        if (slotClassOf(s) == slotClass)
        {
            auto tile = std::make_unique<SourceRow>(*this);
            tile->setSlot(s);
            addAndMakeVisible(*tile);
            sources.push_back(std::move(tile));
        }
    if (inspector != nullptr)
        inspector->toFront(false);
    resized();
}

void ModPanel::timerCallback()
{
    if (! isShowing() || inspector != nullptr)
        return;
    for (auto& s : sources)
        s->refresh();
}

void ModPanel::resized()
{
    auto r = getLocalBounds().reduced(8, 6);
    titleA->setBounds(r.removeFromTop(20));
    r.removeFromTop(2);
    auto tabs = r.removeFromTop(24);
    const int gap = 4, tabW = (tabs.getWidth() - 5 * gap) / 6;
    for (auto& b : classButtons)
    {
        b->setBounds(tabs.removeFromLeft(tabW));
        tabs.removeFromLeft(gap);
    }
    r.removeFromTop(6);

    // Two columns, always with room for the ten sources of the largest kind, so that the list below stays put
    const int tileH = 46, tileW = (r.getWidth() - gap) / 2;
    auto tiles = r.removeFromTop(5 * tileH + 4 * gap);
    for (size_t i = 0; i < sources.size(); ++i)
        sources[i]->setBounds(tiles.getX() + (int) (i % 2) * (tileW + gap), tiles.getY() + (int) (i / 2) * (tileH + gap), tileW, tileH);

    r.removeFromTop(8);
    auto head = r.removeFromTop(22);
    padButton->setBounds(head.removeFromRight(76));
    head.removeFromRight(gap);
    allButton->setBounds(head.removeFromRight(44));
    titleB->setBounds(head);
    r.removeFromTop(4);
    conns->setBounds(r);

    if (inspector != nullptr)
        inspector->setBounds(getLocalBounds());
}

void ModPanel::paint(juce::Graphics& g)
{
    g.fillAll(ui::bg());
    g.setColour(ui::line());
    g.drawVerticalLine(0, 0.f, (float) getHeight());
}

void ModPanel::openSourceEditor(int slot, juce::Component* /*near*/)
{
    if (! matrixRef.sourceState(slot).isValid())
        return;

    inspector = std::make_unique<SourceInspectorOverlay>(*this, matrixRef, slot, procPtr);
    addAndMakeVisible(inspector.get());
    inspector->setBounds(getLocalBounds());
    inspector->toFront(true);
    if (inspector->isShowing())
        inspector->grabKeyboardFocus();
}

void ModPanel::closeInspector()
{
    inspector.reset();
}

} // namespace f64
