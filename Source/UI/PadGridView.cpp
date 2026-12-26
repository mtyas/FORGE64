#include "PadGridView.h"
#include "UICommon.h"
#include "../PluginProcessor.h"

namespace f64 {

// ---------------------------------------------------------------------------
class PadGridView::PadCell : public juce::Component, public juce::SettableTooltipClient, public juce::DragAndDropTarget,
                             public juce::FileDragAndDropTarget
{
public:
    PadCell(PadGridView& o) : owner(o)
    {
        muteBtn.setButtonText("M");
        muteBtn.setTooltip("Mute pad");
        ui::styleButton(muteBtn);
        muteBtn.onClick = [this]
        {
            const bool m = ! (bool) owner.proc().grid().padState(pad).getProperty("mute", false);
            owner.proc().grid().padState(pad).setProperty("mute", m, nullptr);
            updateButtons();
        };
        addAndMakeVisible(muteBtn);

        soloBtn.setButtonText("S");
        soloBtn.setTooltip("Solo pad");
        ui::styleButton(soloBtn);
        soloBtn.onClick = [this]
        {
            const bool s = ! (bool) owner.proc().grid().padState(pad).getProperty("solo", false);
            owner.proc().grid().padState(pad).setProperty("solo", s, nullptr);
            owner.refreshPads();
        };
        addAndMakeVisible(soloBtn);

        zoomBtn.setButtonText("EDIT");
        zoomBtn.setTooltip("Open this pad's sound, filter, EQ and effects");
        setTooltip("Click to play: higher up is louder. Right-click for samples, layers, duck, pitch wheel and colour. "
                   "Alt-drag onto another pad to copy it. Drop audio files here to load them.");
        ui::styleButton(zoomBtn);
        zoomBtn.onClick = [this] { owner.host.padClicked(pad); };
        addAndMakeVisible(zoomBtn);
    }

    void setGlobalPad(int gp) { pad = gp; updateButtons(); repaint(); }
    int  globalPad() const { return pad; }
    void setSelectedFlag(bool s) { selected = s; repaint(); }

    void updateButtons()
    {
        const bool m = (bool) owner.proc().grid().padState(pad).getProperty("mute", false);
        const bool s = (bool) owner.proc().grid().padState(pad).getProperty("solo", false);
        muteBtn.setColour(juce::TextButton::buttonColourId, m ? juce::Colour(0xFFA84F45) : ui::panelHi());
        muteBtn.setColour(juce::TextButton::textColourOffId, m ? juce::Colours::white : ui::dim());
        soloBtn.setColour(juce::TextButton::buttonColourId, s ? juce::Colour(0xFFCDAA66) : ui::panelHi());
        soloBtn.setColour(juce::TextButton::textColourOffId, s ? juce::Colour(0xFF111111) : ui::dim());
        muteBtn.repaint();
        soloBtn.repaint();
    }

    void resized() override
    {
        muteBtn.setBounds(getWidth() - 50, 6, 20, 18);
        soloBtn.setBounds(getWidth() - 27, 6, 20, 18);
        zoomBtn.setBounds(getWidth() - 45, getHeight() - 25, 38, 18);
    }

    void paint(juce::Graphics& g) override
    {
        using namespace ui;
        auto& proc = owner.proc();
        const auto st = proc.grid().padState(pad);
        const auto& rt = proc.grid().runtime(pad);
        const auto value = [&](const char* id, int fallback)
        {
            const auto* p = proc.getAPVTS().getRawParameterValue(padParamId(pad, id));
            return p != nullptr ? (int) std::round(p->load()) : fallback;
        };
        const int source = juce::jlimit(0, (int) SRC_COUNT - 1, value("src", SRC_LUA));
        const auto sample = st.getProperty("sample", "").toString();
        auto name = st.getProperty("name", "").toString();
        if (name.isEmpty())
            name = sample.isNotEmpty() ? juce::File(sample).getFileNameWithoutExtension() : juce::String(padSourceTypeName(source));

        const bool silent = rt.isMuted.load() || (bool) st.getProperty("mute", false);
        const auto colour = padDisplayColour((int) st.getProperty("colour", kAutoPadColours[0]), name).withMultipliedAlpha(silent ? 0.4f : 1.f);
        const float hit = (float) flash * juce::jmax(0.3f, vel);

        // Plate: a hit lights it up in the pad's own colour
        const auto plate = getLocalBounds().toFloat().reduced(1.f);
        g.setColour(panelHi().interpolatedWith(colour, 0.10f + 0.5f * hit));
        g.fillRoundedRectangle(plate, 6.f);
        g.setColour(selected ? accentHot() : line().brighter(isMouseOver(true) ? 0.35f : 0.1f));
        g.drawRoundedRectangle(plate, 6.f, selected ? 1.6f : 1.f);

        auto area = getLocalBounds().toFloat().reduced(9.f, 7.f);
        auto top = area.removeFromTop(17.f);
        auto bottom = area.removeFromBottom(18.f);

        g.setFont(uiFont(13.f, true));
        g.setColour(selected ? accentHot() : txt());
        g.drawText(padName(pad), top.removeFromLeft(32.f), juce::Justification::centredLeft);
        g.setFont(uiFont(11.f));
        g.setColour(dim());
        juce::String facts = juce::MidiMessage::getMidiNoteName(juce::jlimit(0, 127, value("mnote", 36 + pad)), true, true, 3);
        if (const int choke = value("chok", 0); choke > 0) facts << "   Choke " << choke;
        if (const int layers = proc.grid().getNumLayers(pad); layers > 1) facts << "   " << layers << " layers";
        g.drawFittedText(facts, top.withTrimmedRight(46.f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

        // How a hit looks: the last one or, if the sound has changed since, the next
        area.reduce(0.f, 3.f);
        constexpr int bins = PadRuntime::kShapeBins;
        PadPreview::Shape shape {};
        const bool known = proc.previews().get(pad, shape);
        const auto heights = PadPreview::heights(shape);
        const float step = area.getWidth() / (float) bins;
        juce::Path outline;
        for (int i = 0; i < bins; ++i)
        {
            const float h = juce::jmax(1.f, heights[(size_t) i] * area.getHeight());
            outline.addRectangle(area.getX() + (float) i * step, area.getCentreY() - h * 0.5f, step * 0.62f, h);
        }
        g.setColour(colour.brighter(0.5f * hit).withMultipliedAlpha(known ? 0.9f : 0.3f));
        g.fillPath(outline);

        bottom.removeFromRight(42.f);
        g.setFont(uiFont(12.5f, true));
        g.setColour(txt().withAlpha(silent ? 0.5f : 1.f));
        g.drawFittedText(name, bottom.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        dragged = false;
        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }

        if (e.mods.isLeftButtonDown())
        {
            const float posFactor = 1.0f - ((float) e.y / (float) juce::jmax(1, getHeight()));
            const float velVal = juce::jlimit(0.35f, 1.0f, 0.45f + posFactor * 0.55f);
            owner.proc().holdAudition(pad, velVal, true);
            held = true;
            owner.setSelected(pad);
            owner.host.padSelected(pad);
        }
    }

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (! dragged && e.getDistanceFromDragStart() > 6)
        {
            dragged = true;
            letGo();
            if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor(this))
            {
                const juce::String dragId = e.mods.isAltDown() ? ("f64padcopy:" + juce::String(pad))
                                                               : ("f64pad:" + juce::String(pad));
                c->startDragging(dragId, this);
            }
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        dragged = false;
        letGo();
    }

    void letGo()
    {
        if (held) owner.proc().releaseAudition(pad);
        held = false;
    }

    bool isInterestedInDragSource(const SourceDetails& details) override
    {
        const auto d = details.description.toString();
        return d.startsWith("f64padcopy:") || details.description.isArray();
    }

    void itemDropped(const SourceDetails& details) override
    {
        const auto desc = details.description.toString();
        if (desc.startsWith("f64padcopy:"))
        {
            const int from = desc.fromFirstOccurrenceOf("f64padcopy:", false, false).getIntValue();
            owner.proc().grid().copyPad(from, pad);
        }
        else if (details.description.isArray())
        {
            juce::StringArray files;
            for (int i = 0; i < details.description.size(); ++i)
                files.add(details.description[i].toString());
            filesDropped(files, 0, 0);
        }
        owner.refreshPads();
    }

    // Files from the desktop. Several at once become layers of one pad.
    bool isInterestedInFileDrag(const juce::StringArray& files) override
    {
        for (const auto& f : files)
            if (PadGrid::canLoad(juce::File(f)) || isKitFile(juce::File(f)))
                return true;
        return false;
    }
    void fileDragEnter(const juce::StringArray&, int, int) override { flash = 1.0; vel = 1.f; repaint(); }
    void filesDropped(const juce::StringArray& files, int, int) override
    {
        juce::Array<juce::File> list;
        for (const auto& f : files)
            list.add(juce::File(f));
        if (list.size() == 1 && isKitFile(list[0]))
        {
            owner.confirmKit(pad, list[0]);
            return;
        }
        if (owner.proc().grid().loadSamples(pad, list))
        {
            owner.host.padSelected(pad);
            owner.proc().triggerAudition(pad);
        }
        else
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "FORGE64 by mtyas",
                                                   "\"" + list[0].getFileName() + "\" could not be read as audio.", "OK", this);
        owner.refreshPads();
    }

    void tickFlash()
    {
        auto& rt = owner.proc().grid().runtime(pad);
        const int64_t stamp = rt.lastHitStamp.load();
        if (stamp != lastStamp)
        {
            lastStamp = stamp;
            if (stamp > 0)
            {
                flash = 1.0;
                vel = rt.lastVel.load();
            }
        }
        if (const int now = owner.proc().previews().follow(pad); now != picture)
        {
            picture = now;
            repaint();
        }
        if (flash > 0.01)
        {
            flash *= 0.86;
            repaint();
        }
    }

private:
    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(20, "Load Pad...");
        menu.addItem(21, "Save Pad...");
        menu.addSeparator();
        menu.addItem(22, "Cut Pad");
        menu.addItem(23, "Copy Pad");
        menu.addItem(24, "Paste Pad...", owner.proc().presets().hasPadClipboard());
        menu.addSeparator();
        auto& grid = owner.proc().grid();
        const int layers = grid.getNumLayers(pad);
        menu.addItem(1, "Load Sample... (several make layers)");
        menu.addItem(6, "Add Layers...", layers > 0);
        menu.addItem(8, "Import Kit (SFZ, DecentSampler)...");
        menu.addItem(9, "Import Kit from a Folder of Samples...");
        juce::PopupMenu modes;
        const int mode = grid.runtime(pad).layerMode.load();
        modes.addItem(30, "Velocity (first file = softest)", true, mode == LAYER_VELOCITY);
        modes.addItem(31, "Round Robin", true, mode == LAYER_ROUND_ROBIN);
        modes.addItem(32, "Random", true, mode == LAYER_RANDOM);
        modes.addSeparator();
        modes.addItem(33, "Remove Extra Layers");
        menu.addSubMenu("Layers (" + juce::String(layers) + ")", modes, layers > 1);
        juce::PopupMenu duck, by, amount, release;
        auto& runtime = grid.runtime(pad);
        by.addItem(100, "Off", true, runtime.duckBy.load() == 0);
        const int firstOfBank = pad / kPadsPerBank * kPadsPerBank;
        for (int p = firstOfBank; p < firstOfBank + kPadsPerBank; ++p)
            if (p != pad)
                by.addItem(101 + p, padName(p) + "  " + grid.padState(p).getProperty("name").toString(), true, runtime.duckBy.load() == p + 1);
        for (int i = 0; i < 4; ++i)
        {
            const auto close = [](float a, float b) { return std::abs(a - b) < 0.001f; };
            amount.addItem(200 + i, juce::String(25 * (i + 1)) + " %", true, close(runtime.duckAmount.load(), 0.25f * (float) (i + 1)));
            release.addItem(210 + i, juce::String(100 << i) + " ms", true, close(runtime.duckRelease.load(), 0.1f * (float) (1 << i)));
        }
        duck.addSubMenu("When this pad hits", by);
        duck.addSubMenu("Amount", amount);
        duck.addSubMenu("Release", release);
        menu.addSubMenu("Duck", duck, true, nullptr, runtime.duckBy.load() > 0);
        juce::PopupMenu bend;
        const auto* mode1 = owner.proc().getAPVTS().getRawParameterValue(padParamId(pad, "pmode"));
        const bool chromatic = mode1 != nullptr && mode1->load() > 0.5f;
        for (const int semitones : { 0, 2, 3, 5, 7, 12, 24, 48 })
            bend.addItem(300 + semitones, semitones == 0 ? juce::String("Off") : juce::String(semitones) + " semitones", true, runtime.bendRange.load() == semitones);
        bend.addSeparator();
        bend.addItem(350, "MPE: every key bends and swells on its own (channels 2-16)", true, runtime.mpe.load());
        menu.addSubMenu(chromatic ? "Pitch Wheel" : "Pitch Wheel (set MODE to Chromatic first)", bend, chromatic, nullptr, chromatic && runtime.bendRange.load() > 0);
        menu.addItem(7, "Slice Sample Across Pads...", layers > 0);
        menu.addItem(2, "Clear Sample");
        menu.addItem(3, "Clear Pad (keeps params)");
        menu.addSeparator();
        menu.addItem(4, "Unmute All Pads");
        menu.addItem(5, "Unsolo All Pads");
        juce::PopupMenu colours;
        const int now = (int) owner.proc().grid().padState(pad).getProperty("colour", kAutoPadColours[0]);
        colours.addItem(18, "Automatic (by kind of sound)", true, now == kAutoPadColours[pad / kPadsPerBank]);
        for (int i = 0; i < 8; ++i)
            colours.addColouredItem(10 + i, kPadColourNames[i], padDisplayColour(kPadColours[i], {}), true, now == kPadColours[i]);
        menu.addSubMenu("Colour", colours);

        juce::Component::SafePointer<PadCell> safe(this);
        menu.setLookAndFeel(&getLookAndFeel());
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                           [safe](int result)
        {
            if (safe == nullptr)
                return;
            auto& cell = *safe;
            if (result == 20 || result == 21)
                cell.owner.choosePadPreset(cell.pad, result == 21);
            else if (result == 22 || result == 23)
            {
                if (result == 22) cell.owner.proc().presets().cutPad(cell.pad);
                else cell.owner.proc().presets().copyPad(cell.pad);
                cell.owner.refreshPads();
            }
            else if (result == 24)
                cell.owner.confirmPastePad(cell.pad);
            else if (result == 1 || result == 6)
                cell.owner.chooseSampleFor(cell.pad, result == 6);
            else if (result == 8 || result == 9)
                cell.owner.chooseKit(cell.pad, result == 9);
            else if (result == 7)
                cell.owner.confirmSlice(cell.pad);
            else if (result >= 30 && result <= 32)
                cell.owner.proc().grid().padState(cell.pad).setProperty("layerMode", result - 30, nullptr);
            else if (result >= 100 && result <= 100 + kNumPads)
                cell.owner.proc().grid().padState(cell.pad).setProperty("duckBy", result - 100, nullptr);
            else if (result >= 200 && result < 204)
                cell.owner.proc().grid().padState(cell.pad).setProperty("duckAmount", 0.25 * (result - 199), nullptr);
            else if (result >= 210 && result < 214)
                cell.owner.proc().grid().padState(cell.pad).setProperty("duckRelease", 0.1 * (1 << (result - 210)), nullptr);
            else if (result >= 300 && result <= 348)
                cell.owner.proc().grid().padState(cell.pad).setProperty("bendRange", result - 300, nullptr);
            else if (result == 350)
            {
                auto pad = cell.owner.proc().grid().padState(cell.pad);
                const bool on = ! bool(pad.getProperty("mpe", false));
                pad.setProperty("mpe", on, nullptr);
                pad.setProperty("bendRange", on ? 48 : 2, nullptr); // what MPE controllers send, and what keyboards do
            }
            else if (result == 33)
                cell.owner.proc().grid().clearLayers(cell.pad);
            else if (result == 2)
            {
                cell.owner.proc().grid().clearSample(cell.pad);
                cell.owner.refreshPads();
            }
            else if (result == 3)
            {
                cell.owner.proc().grid().clearPad(cell.pad);
                cell.owner.refreshPads();
            }
            else if (result == 4)
            {
                for (int p = 0; p < kNumPads; ++p)
                    cell.owner.proc().grid().padState(p).setProperty("mute", false, nullptr);
                cell.owner.refreshPads();
            }
            else if (result == 5)
            {
                for (int p = 0; p < kNumPads; ++p)
                    cell.owner.proc().grid().padState(p).setProperty("solo", false, nullptr);
                cell.owner.refreshPads();
            }
            else if (result >= 10 && result <= 18)
            {
                cell.owner.proc().grid().padState(cell.pad)
                    .setProperty("colour", result == 18 ? kAutoPadColours[cell.pad / kPadsPerBank] : kPadColours[result - 10], nullptr);
                cell.repaint();
            }
        });
    }

    PadGridView& owner;
    int pad = 0;
    bool selected = false;
    bool dragged = false, held = false;
    int picture = -1;
    double flash = 0.0;
    float vel = 0.f;
    int64_t lastStamp = 0;
    juce::TextButton muteBtn;
    juce::TextButton soloBtn;
    juce::TextButton zoomBtn;
};

// ---------------------------------------------------------------------------
PadGridView::PadGridView(Forge64Processor& p, Host& h)
    : processor(p), host(h)
{
    for (int i = 0; i < kPadsPerBank; ++i)
    {
        cells[(size_t) i] = std::make_unique<PadCell>(*this);
        cells[(size_t) i]->setGlobalPad(i);
        addAndMakeVisible(cells[(size_t) i].get());
    }
}

PadGridView::~PadGridView() = default;

void PadGridView::setBank(int b)
{
    bank = clampRange(b, 0, kNumBanks - 1);
    for (int i = 0; i < kPadsPerBank; ++i)
        cells[(size_t) i]->setGlobalPad(bank * kPadsPerBank + i);
    setSelected(-1);
    refreshPads();
}

void PadGridView::setSelected(int globalPad)
{
    selectedPad = globalPad;
    for (auto& c : cells)
        c->setSelectedFlag(c->globalPad() == selectedPad);
}

void PadGridView::refreshPads()
{
    for (auto& c : cells)
    {
        c->updateButtons();
        c->repaint();
    }
}

void PadGridView::tick()
{
    for (auto& c : cells)
        c->tickFlash();
}

void PadGridView::resized()
{
    auto r = getLocalBounds().reduced(10);
    const int gap = 7;
    const int cw = (r.getWidth() - 3 * gap) / 4;
    const int ch = (r.getHeight() - 3 * gap) / 4;
    for (int i = 0; i < kPadsPerBank; ++i)
        cells[(size_t) i]->setBounds(r.getX() + (i % 4) * (cw + gap),
                                     r.getY() + (i / 4) * (ch + gap), cw, ch);
}

void PadGridView::chooseSampleFor(int pad, bool addLayers)
{
    chooser = std::make_unique<juce::FileChooser>(
        "Load sample for PAD " + juce::String(pad + 1), juce::File(),
        PadGrid::sampleWildcard(), this);

    juce::Component::SafePointer<PadGridView> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::canSelectMultipleItems,
                         [safe, pad, addLayers](const juce::FileChooser& fc)
    {
        if (safe == nullptr)
            return;
        auto files = fc.getResults();
        files.sort();
        if (addLayers) safe->processor.grid().addLayers(pad, files);
        else           safe->processor.grid().loadSamples(pad, files);
        safe->refreshPads();
    });
}

void PadGridView::chooseKit(int pad, bool folder)
{
    chooser = std::make_unique<juce::FileChooser>(folder ? "Folder with drum samples" : "Import kit", juce::File(),
                                                  folder ? "" : "*.sfz;*.dspreset", this);
    juce::Component::SafePointer<PadGridView> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode
                             | (folder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles),
                         [safe, pad](const juce::FileChooser& fc)
    {
        if (safe != nullptr && fc.getResult() != juce::File())
            safe->confirmKit(pad, fc.getResult());
    });
}

void PadGridView::confirmKit(int pad, const juce::File& file)
{
    auto kit = std::make_shared<Kit>(loadKit(file));
    if (kit->sounds.empty())
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Import kit",
            file.getFileName() + " can't be imported. " + kit->error, "OK", this);
        return;
    }
    const auto count = [](const juce::Array<int>& pads) { return pads.size() - std::count(pads.begin(), pads.end(), -1); };
    const int inOrder = (int) count(processor.grid().padsForKit(*kit, pad, false));
    const int byKey   = (int) count(processor.grid().padsForKit(*kit, pad, true));
    auto text = kit->name + " has " + juce::String((int) kit->sounds.size()) + (kit->sounds.size() == 1 ? " sound" : " sounds");
    if (kit->missing > 0)
        text << " (" << kit->missing << (kit->missing == 1 ? " sample file is missing)" : " sample files are missing)");
    text << ". The import replaces the sounds on the pads it uses.\n\nIn order: " << (inOrder == 1 ? padName(pad)
        : padName(pad) + " to " + padName(juce::jmin(kNumPads - 1, pad + inOrder - 1))) + ".";
    if (byKey > 0)
        text << "\nBy MIDI key: " << byKey << (byKey == 1 ? " sound goes" : " sounds go") << " to the pads that play the keys of the kit.";

    juce::Component::SafePointer<PadGridView> safe(this);
    const auto import = [safe, pad, kit](bool keys)
    {
        if (safe == nullptr)
            return;
        safe->processor.grid().importKit(*kit, pad, keys);
        safe->refreshPads();
    };
    if (byKey > 0)
        juce::AlertWindow::showYesNoCancelBox(juce::MessageBoxIconType::QuestionIcon, "Import kit?", text, "In Order", "By MIDI Key", "Cancel", this,
            juce::ModalCallbackFunction::create([import](int r) { if (r != 0) import(r == 2); }));
    else
        juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon, "Import kit?", text, "Import", "Cancel", this,
            juce::ModalCallbackFunction::create([import](int r) { if (r == 1) import(false); }));
}

void PadGridView::confirmSlice(int pad)
{
    const int slices = processor.grid().countSlices(pad);
    if (slices < 2)
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Slice sample",
            "There is only one hit in this sample.", "OK", this);
        return;
    }
    juce::Component::SafePointer<PadGridView> safe(this);
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon, "Slice sample?",
        "Found " + juce::String(slices) + " hits. They will replace the sounds on PAD " + juce::String(pad + 1)
            + " to PAD " + juce::String(pad + slices) + ".",
        "Slice", "Cancel", this, juce::ModalCallbackFunction::create([safe, pad](int result)
        {
            if (safe != nullptr && result == 1)
            {
                safe->processor.grid().sliceAcrossPads(pad);
                safe->refreshPads();
            }
        }));
}

void PadGridView::choosePadPreset(int pad, bool save)
{
    chooser = std::make_unique<juce::FileChooser>(
        save ? "Save pad" : "Load pad", juce::File(), "*.pad", this);
    juce::Component::SafePointer<PadGridView> safe(this);
    const int flags = juce::FileBrowserComponent::canSelectFiles
        | (save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                : juce::FileBrowserComponent::openMode);
    chooser->launchAsync(flags, [safe, pad, save](const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto file = fc.getResult();
        if (file == juce::File()) return;
        if (save && file.getFileExtension().isEmpty()) file = file.withFileExtension(".pad");
        const bool ok = save ? safe->processor.presets().savePad(file, pad)
                             : safe->processor.presets().loadPad(file, pad);
        if (! ok)
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Pad preset", safe->processor.presets().lastError(), "OK", safe.getComponent());
        safe->refreshPads();
    });
}

void PadGridView::confirmPastePad(int pad)
{
    if (! processor.presets().hasPadClipboard()) return;
    const auto name = processor.grid().padState(pad).getProperty("name").toString();
    juce::Component::SafePointer<PadGridView> safe(this);
    juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,
        "Overwrite pad?", "Paste will overwrite PAD " + juce::String(pad + 1)
            + (name.isNotEmpty() ? " (" + name + ")" : "") + ". Continue?",
        "Paste", "Cancel", this, juce::ModalCallbackFunction::create([safe, pad](int result)
        {
            if (safe != nullptr && result == 1)
            {
                safe->processor.presets().pastePad(pad);
                safe->refreshPads();
            }
        }));
}

} // namespace f64
