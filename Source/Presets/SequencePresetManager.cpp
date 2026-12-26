#include "SequencePresetManager.h"
#include "PresetManager.h"

namespace f64 {

juce::File SequencePresetManager::getPresetsDirectory()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("Forge64")
                   .getChildFile("Sequences");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

juce::StringArray SequencePresetManager::getUserPresetNames()
{
    juce::StringArray names;
    auto dir = getPresetsDirectory();
    if (dir.isDirectory())
    {
        auto files = dir.findChildFiles(juce::File::findFiles, false, "*.f64seq");
        for (const auto& f : files)
            names.add(f.getFileNameWithoutExtension());
    }
    names.sort(true);
    return names;
}

bool SequencePresetManager::savePreset(const juce::String& name, const StepSequencer& seq, int patternIndex)
{
    if (name.trim().isEmpty())
        return false;

    auto dir = getPresetsDirectory();
    auto file = dir.getChildFile(juce::File::createLegalFileName(name.trim()) + ".f64seq");
    return exportPresetToFile(file, seq, patternIndex);
}

bool SequencePresetManager::loadPreset(const juce::String& name, StepSequencer& seq, int patternIndex)
{
    auto dir = getPresetsDirectory();
    auto file = dir.getChildFile(name.trim() + ".f64seq");
    if (! file.existsAsFile())
        return false;
    return loadPresetFromFile(file, seq, patternIndex);
}

bool SequencePresetManager::loadPresetFromFile(const juce::File& file, StepSequencer& seq, int patternIndex)
{
    if (! file.existsAsFile())
        return false;

    auto xml = juce::parseXML(file);
    if (xml == nullptr)
        return false;

    auto tree = juce::ValueTree::fromXml(*xml);
    if (! tree.isValid())
        return false;

    if (tree.hasType("PATTERN"))
    {
        seq.deserializePattern(patternIndex, tree);
        return true;
    }
    else if (tree.hasType("SEQUENCER"))
    {
        auto pats = tree.getChildWithName("PATTERNS");
        if (pats.isValid() && pats.getNumChildren() > 0)
        {
            seq.deserializePattern(patternIndex, pats.getChild(0));
            return true;
        }
    }
    return false;
}

bool SequencePresetManager::exportPresetToFile(const juce::File& file, const StepSequencer& seq, int patternIndex)
{
    auto tree = seq.serializePattern(patternIndex);
    if (! tree.isValid())
        return false;

    tree.setProperty("name", file.getFileNameWithoutExtension(), nullptr);
    auto xml = tree.createXml();
    if (xml == nullptr)
        return false;

    return xml->writeTo(file);
}

static juce::Array<juce::File> getCandidatePresetDirs(const juce::String& subFolderName)
{
    juce::Array<juce::File> candidates;
    auto exe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    auto appDir = exe.getParentDirectory();

    candidates.add(juce::File("F:/forge64").getChildFile(subFolderName));
    candidates.add(appDir.getChildFile(subFolderName));
    candidates.add(appDir.getParentDirectory().getChildFile(subFolderName));
    candidates.add(appDir.getParentDirectory().getParentDirectory().getChildFile(subFolderName));
    candidates.add(appDir.getParentDirectory().getParentDirectory().getParentDirectory().getChildFile(subFolderName));
    candidates.add(juce::File::getCurrentWorkingDirectory().getChildFile(subFolderName));

    return candidates;
}

void SequencePresetManager::initializePresetsOnDisk()
{
    auto targetDir = getPresetsDirectory();

    for (const auto& cand : getCandidatePresetDirs("sequencer presets"))
    {
        if (cand.isDirectory())
        {
            auto sourceFiles = cand.findChildFiles(juce::File::findFiles, false, "*.f64seq");
            for (const auto& sf : sourceFiles)
            {
                auto destFile = targetDir.getChildFile(sf.getFileName());
                if (! destFile.existsAsFile())
                    sf.copyFileTo(destFile);
            }
        }
    }

    PresetManager::writeBuiltIn(".f64seq", targetDir);
}

std::vector<SequencePresetManager::Listed> SequencePresetManager::list()
{
    std::vector<Listed> list {
        { "4-on-the-Floor Techno", "Basics", {}, 0 },
        { "Trap 808 & Rolls",      "Basics", {}, 1 },
        { "Polymetric 5/7/16",     "Basics", {}, 2 },
        { "Breakbeat Funk",        "Basics", {}, 3 },
        { "Afro Clave",            "Basics", {}, 4 } };
    std::vector<Listed> own;
    auto files = getPresetsDirectory().findChildFiles(juce::File::findFiles, false, "*.f64seq");
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural(b.getFileName()) < 0; });
    for (const auto& f : files)
    {
        const auto name = f.getFileNameWithoutExtension();
        if (! PresetManager::isBuiltIn(f.getFileName()))
        {
            own.push_back({ name, "My patterns", f, -1, true });
            continue;
        }
        // "07 - MiniPops Mambo - Bell Conversation": the machine that it is written for, then what it is
        const auto rest = name.fromFirstOccurrenceOf(" - ", false, false);
        const auto machine = rest.startsWith("Rhythm Ace") ? juce::String("Rhythm Ace") : rest.upToFirstOccurrenceOf(" ", false, false);
        list.push_back({ rest.substring(machine.length()).trim(), "For the " + machine, f });
    }
    std::stable_sort(list.begin(), list.end(), [](const Listed& a, const Listed& b)
        { return (a.category != "Basics") != (b.category != "Basics") ? b.category != "Basics" : a.category.compareNatural(b.category) < 0; });
    list.insert(list.end(), own.begin(), own.end());
    return list;
}

bool SequencePresetManager::load(const Listed& preset, StepSequencer& seq)
{
    seq.beginEditGesture();
    bool ok = true;
    if (preset.factory >= 0) seq.loadFactoryPreset(preset.factory);
    else                     ok = loadPresetFromFile(preset.file, seq, seq.selectedPatternIndex());
    seq.endEditGesture();
    return ok;
}

} // namespace f64
