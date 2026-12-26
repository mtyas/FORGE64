#include "PresetBar.h"
#include "UICommon.h"
#include "../PluginProcessor.h"
#include "../Presets/MoveToBin.h"

namespace f64 {

PresetBar::PresetBar(Forge64Processor& p) : proc(p)
{
    setUp(kitRow, true);
    setUp(bankRow, false);
    refresh();
}

void PresetBar::setUp(Row& row, bool kits)
{
    const juce::String what = kits ? "kit" : "bank";
    row.label = ui::makeLabel(kits ? "KIT" : "BANK A", 11.f, ui::dim());
    row.label->setFont(uiFont(11.f, true));
    row.label->setBorderSize({});
    ui::styleCombo(row.box);
    row.box.setComponentID(what + "Presets");
    row.box.setTextWhenNothingSelected("Choose a " + what + "...");
    row.box.setTooltip(kits ? "All 64 pads, with their effects. Click for all kits, by category, with your favourites and your own. Undo brings back what was there before."
                            : "16 pads for the bank that you see. Sequences, effects and the other banks stay. Undo brings back what was there before.");
    row.box.onChange = [this, &row, kits] { load(kits, row.box.getSelectedId() - 1); };
    row.box.isOwn = [&row](int id) { return juce::isPositiveAndBelow(id - 1, (int) row.list.size()) && row.list[(size_t) id - 1].own; };
    row.box.describe = [&row](int id) { return juce::isPositiveAndBelow(id - 1, (int) row.list.size()) ? row.list[(size_t) id - 1].about : juce::String(); };
    row.box.remove = [this, &row, kits](int id)
    {
        if (row.box.isOwn(id)) moveToBin(row.list[(size_t) id - 1].file);
        fill(row, kits);
    };
    row.box.rename = [this, &row, kits](int id, const juce::String& name)
    {
        if (! row.box.isOwn(id))
            return;
        const auto old = row.list[(size_t) id - 1];
        const auto legal = juce::File::createLegalFileName(name.trim());
        if (PresetManager::renameFile(old.file, legal)
            && proc.getKit().getProperty(property(kits)).toString() == old.key())
            proc.getKit().setProperty(property(kits), old.category + "/" + legal, nullptr);
        fill(row, kits);
    };
    row.previous.onClick = [&row] { row.box.step(-1); };
    row.next.onClick = [&row] { row.box.step(1); };
    row.previous.setTooltip("Previous " + what);
    row.next.setTooltip("Next " + what);
    row.save.onClick = [this, kits] { askToSave(kits); };
    row.save.setTooltip(kits ? "Save all 64 pads, their sequences and effects as a kit of your own" : "Save the 16 pads that you see as a bank of your own");
    for (auto* b : { &row.previous, &row.next, &row.save })
        ui::styleButton(*b);
    for (juce::Component* c : std::initializer_list<juce::Component*> { row.label.get(), &row.previous, &row.box, &row.next, &row.save })
        addAndMakeVisible(c);
}

void PresetBar::fill(Row& row, bool kits)
{
    row.list = kits ? PresetManager::listKits() : PresetManager::listBanks();
    const auto now = proc.getKit().getProperty(property(kits)).toString();
    row.box.clear(juce::dontSendNotification);
    juce::String category;
    int selected = 0;
    for (int i = 0; i < (int) row.list.size(); ++i)
    {
        const auto& e = row.list[(size_t) i];
        if (e.category != category)
            row.box.addSectionHeading(category = e.category);
        row.box.addItem(e.name, i + 1);
        if (e.key() == now) selected = i + 1;
    }
    row.box.setSelectedId(selected, juce::dontSendNotification);
}

void PresetBar::refresh()
{
    fill(kitRow, true);
    fill(bankRow, false);
}

void PresetBar::setBank(int b)
{
    bank = juce::jlimit(0, kNumBanks - 1, b);
    bankRow.label->setText("BANK " + juce::String::charToString((juce::juce_wchar) ('A' + bank)), juce::dontSendNotification);
    fill(bankRow, false);
}

void PresetBar::load(bool kits, int index)
{
    auto& row = kits ? kitRow : bankRow;
    if (! juce::isPositiveAndBelow(index, (int) row.list.size()))
        return;
    const auto preset = row.list[(size_t) index];
    const bool ok = proc.changeEverything([&]
    {
        if (! kits)
            return proc.presets().loadBank(preset.file, bank);
        if (preset.factory < 0)
            return proc.presets().loadKit(preset.file);
        proc.loadFactoryKit(preset.factory);
        return true;
    });
    if (ok)
    {
        if (kits)
            for (int b = 0; b < kNumBanks; ++b)
                proc.getKit().removeProperty("bankPreset" + juce::String(b), nullptr);
        proc.getKit().setProperty(property(kits), preset.key(), nullptr);
        if (kits) bankRow.box.setSelectedId(0, juce::dontSendNotification);
        if (kits && onKitFile) onKitFile(preset.file);
    }
    if (onLoaded) onLoaded(ok);
}

void PresetBar::askToSave(bool kits)
{
    const auto folder = kits ? PresetManager::getKitsDirectory() : PresetManager::getBanksDirectory();
    const juce::String unsorted = kits ? "My kits" : "My banks", extension = kits ? ".kit" : ".bnk";
    auto& row = kits ? kitRow : bankRow;
    juce::StringArray categories { unsorted };
    juce::String name, category = unsorted;
    for (const auto& e : row.list)
        if (e.own) categories.addIfNotAlreadyThere(e.category);
    if (const int now = row.box.getSelectedId(); now > 0)
    {
        name = row.list[(size_t) now - 1].name;
        if (row.list[(size_t) now - 1].own) category = row.list[(size_t) now - 1].category;
    }
    const auto fileFor = [folder, unsorted, extension](const juce::String& n, const juce::String& c)
    {
        return (c.isEmpty() || c == unsorted ? folder : folder.getChildFile(c)).getChildFile(n + extension);
    };
    const int savedBank = bank;
    PresetBox::askToSave(*this, name, categories, category,
        [fileFor](const juce::String& n, const juce::String& c) { return fileFor(n, c).existsAsFile(); },
        [this, fileFor, kits, unsorted, savedBank](const juce::String& n, const juce::String& c)
        {
            const auto file = fileFor(n, c);
            file.getParentDirectory().createDirectory();
            const bool ok = kits ? proc.presets().saveKit(file) : proc.presets().saveBank(file, savedBank);
            if (! ok)
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "FORGE64 by mtyas", proc.presets().lastError());
                return;
            }
            proc.getKit().setProperty(kits ? juce::Identifier("kitPreset") : juce::Identifier("bankPreset" + juce::String(savedBank)),
                                      (c.isEmpty() ? unsorted : c) + "/" + n, nullptr);
            if (kits && onKitFile) onKitFile(file);
            refresh();
        });
}

void PresetBar::resized()
{
    auto r = getLocalBounds().reduced(10, 0).withTrimmedTop(8);
    const auto place = [](Row& row, juce::Rectangle<int> area, int labelWidth)
    {
        row.label->setBounds(area.removeFromLeft(labelWidth));
        row.save.setBounds(area.removeFromRight(52));
        area.removeFromRight(4);
        row.previous.setBounds(area.removeFromLeft(24));
        area.removeFromLeft(3);
        row.next.setBounds(area.removeFromRight(24));
        area.removeFromRight(3);
        row.box.setBounds(area);
    };
    const int half = (r.getWidth() - 20) / 2;
    place(kitRow, r.removeFromLeft(half - 12), 32);
    r.removeFromLeft(20);
    place(bankRow, r, 54);
}

void PresetBar::paint(juce::Graphics& g) { g.fillAll(ui::bg()); }

} // namespace f64
