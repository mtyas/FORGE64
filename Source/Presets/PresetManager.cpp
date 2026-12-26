#include "PresetManager.h"
#include "../Engine/PadDefs.h"
#include "ForgePresets.h"

namespace f64 {

PresetManager::PresetManager(juce::ValueTree& kitRoot, juce::AudioProcessorValueTreeState& apvtsIn)
    : kit(kitRoot), apvts(apvtsIn) {}

void PresetManager::copyTreeInPlace(juce::ValueTree dst, const juce::ValueTree& src)
{
    dst.copyPropertiesFrom(src, nullptr);
    while (dst.getNumChildren() > src.getNumChildren())
        dst.removeChild(dst.getNumChildren() - 1, nullptr);
    for (int i = 0; i < src.getNumChildren(); ++i)
    {
        if (i < dst.getNumChildren())
            copyTreeInPlace(dst.getChild(i), src.getChild(i));
        else
            dst.appendChild(src.getChild(i).createCopy(), nullptr);
    }
}

int PresetManager::padIndexOfParamId(const juce::String& id)
{
    if (! id.startsWithChar('p') || ! id.contains("_"))
        return -1;
    const int pad = id.substring(1, id.indexOf("_")).getIntValue();
    return (pad >= 0 && pad < kNumPads) ? pad : -1;
}

// ---------------------------------------------------------------------------
// .kit - complete state
// ---------------------------------------------------------------------------
bool PresetManager::saveKit(const juce::File& f)
{
    if (onBeforeSave)
        onBeforeSave();

    kit.removeChild(kit.getChildWithName("PARAMS"), nullptr);
    kit.appendChild(apvts.copyState(), nullptr);

    auto xml = kit.createXml();
    if (! xml)
    {
        err = "serialization failed";
        return false;
    }
    xml->setAttribute("type", "kit");
    xml->setAttribute("version", 1);
    if (! xml->writeTo(f, {}))
    {
        err = "could not write " + f.getFullPathName();
        return false;
    }
    err = {};
    return true;
}

bool PresetManager::loadKit(const juce::File& f)
{
    auto xml = juce::XmlDocument::parse(f);
    if (! xml || xml->getTagName() != kit.getType().toString())
    {
        err = "not a FORGE64 kit file";
        return false;
    }
    auto incoming = juce::ValueTree::fromXml(*xml);
    if (! incoming.isValid())
    {
        err = "corrupt kit file";
        return false;
    }

    auto params = incoming.getChildWithName("PARAMS");
    if (params.isValid())
    {
        for (int pad = 0; pad < kNumPads; ++pad)
            if (! params.getChildWithProperty("id", padParamId(pad, "vcfd")).isValid())
                if (auto* drive = apvts.getParameter(padParamId(pad, "vcfd")))
                    drive->setValueNotifyingHost(0.f);
        apvts.replaceState(params);
    }

    for (const char* name : { "PADS", "MODSRC", "MODMAT", "SEQUENCER", "AUX_MASTER_FX", "MIDI_LEARN" })
    {
        auto src = incoming.getChildWithName(name);
        auto dst = kit.getChildWithName(name);
        if (src.isValid())
        {
            if (dst.isValid())
                copyTreeInPlace(dst, src);
            else
                kit.appendChild(src.createCopy(), nullptr);
        }
    }

    err = {};
    if (onKitLoaded)
        onKitLoaded(incoming);
    if (onLoaded)
        onLoaded();
    return true;
}

// ---------------------------------------------------------------------------
// .bnk / .pad - subsets. File pad indices are mapped modulo padCount onto the
// destination range, so a bank saved from C loads cleanly into A, etc.
// ---------------------------------------------------------------------------
bool PresetManager::saveParamSubset(const juce::File& f, const char* tag,
                                    int firstPad, int padCount, int bankOrPad)
{
    juce::XmlElement root(tag);
    root.setAttribute("version", 1);
    root.setAttribute("index", bankOrPad);

    auto pads = kit.getChildWithName("PADS");
    for (int i = 0; i < padCount; ++i)
    {
        auto padTree = pads.getChild(firstPad + i);
        if (padTree.isValid())
            if (auto* x = padTree.createXml().release())
                root.addChildElement(x);
    }

    if (auto fullParams = apvts.copyState().createXml())
    {
        auto* paramsEl = new juce::XmlElement("PARAMS");
        for (auto* child : fullParams->getChildIterator())
        {
            const auto id = child->getStringAttribute("id");
            if (id.endsWith("_mnote"))
                continue; // Do not bake hardware trigger MIDI notes into sound presets

            const int pad = padIndexOfParamId(id);
            if (pad >= firstPad && pad < firstPad + padCount)
                paramsEl->addChildElement(new juce::XmlElement(*child));
        }
        root.addChildElement(paramsEl);
    }

    if (! root.writeTo(f, {}))
    {
        err = "could not write " + f.getFullPathName();
        return false;
    }
    err = {};
    return true;
}

bool PresetManager::loadParamSubset(const juce::File& f, const char* tag,
                                    int destFirstPad, int padCount)
{
    auto xml = juce::XmlDocument::parse(f);
    if (! xml || xml->getTagName() != juce::String(tag))
    {
        err = juce::String("not a FORGE64 ") + tag + " file";
        return false;
    }

    // pad state children
    auto pads = kit.getChildWithName("PADS");
    int i = 0;
    for (auto* child : xml->getChildIterator())
    {
        if (child->hasTagName("pad") && i < padCount)
        {
            auto incoming = juce::ValueTree::fromXml(*child);
            auto dst = pads.getChild(destFirstPad + i);
            if (incoming.isValid() && dst.isValid())
                copyTreeInPlace(dst, incoming);
            ++i;
        }
    }

    // Ensure all pads in this bank/slot have their default associated MIDI note
    // (e.g. Bank A = 36..51, Bank B = 52..67, Bank C = 68..83, Bank D = 84..99)
    for (int p = destFirstPad; p < destFirstPad + padCount; ++p)
    {
        if (auto* drive = apvts.getParameter(padParamId(p, "vcfd")))
            drive->setValueNotifyingHost(0.f); // Old banks contain no filter-drive parameter.
        if (auto* param = apvts.getParameter(padParamId(p, "mnote")))
        {
            const float defNote = (float) juce::jmin(127, 36 + p);
            param->setValueNotifyingHost(param->convertTo0to1(defNote));
        }
    }

    // parameter subset: remap pad index into destination range
    if (auto* paramsEl = xml->getChildByName("PARAMS"))
    {
        for (auto* child : paramsEl->getChildIterator())
        {
            const auto id = child->getStringAttribute("id");
            const int pad = padIndexOfParamId(id);
            if (pad < 0)
                continue;

            const auto base = id.substring(id.indexOf("_") + 1);
            if (base == "mnote")
                continue; // Do not let bank/pad presets overwrite the destination pad's MIDI note!

            const int mappedPad = destFirstPad + (pad % padCount);
            if (auto* param = apvts.getParameter(padParamId(mappedPad, base)))
                param->setValueNotifyingHost((float) child->getDoubleAttribute("value", 0.0));
        }
    }

    err = {};
    if (onLoaded)
        onLoaded();
    return true;
}

bool PresetManager::saveBank(const juce::File& f, int bank)
{
    return saveParamSubset(f, "FORGE64BANK", bank * kPadsPerBank, kPadsPerBank, bank);
}

bool PresetManager::loadBank(const juce::File& f, int bank)
{
    return loadParamSubset(f, "FORGE64BANK", bank * kPadsPerBank, kPadsPerBank);
}

bool PresetManager::savePad(const juce::File& f, int pad)
{
    return saveParamSubset(f, "FORGE64PAD", pad, 1, pad);
}

bool PresetManager::loadPad(const juce::File& f, int pad)
{
    return loadParamSubset(f, "FORGE64PAD", pad, 1);
}

bool PresetManager::copyPad(int pad)
{
    if (pad < 0 || pad >= kNumPads) return false;
    padClipboard = kit.getChildWithName("PADS").getChild(pad).createCopy();
    padClipboardParams = juce::ValueTree("PARAMS");
    for (const auto& definition : kPadParams)
    {
        if (juce::String(definition.base) == "mnote") continue;
        if (auto* parameter = apvts.getParameter(padParamId(pad, definition.base)))
            padClipboardParams.setProperty(definition.base, parameter->getValue(), nullptr);
    }
    return padClipboard.isValid();
}

bool PresetManager::cutPad(int pad)
{
    if (! copyPad(pad)) return false;
    auto state = kit.getChildWithName("PADS").getChild(pad);
    state.setProperty("name", "", nullptr);
    state.setProperty("sample", "", nullptr);
    state.setProperty("layers", "", nullptr);
    state.setProperty("script", "", nullptr);
    state.setProperty("scriptOn", false, nullptr);
    for (const auto& definition : kPadParams)
    {
        if (juce::String(definition.base) == "mnote") continue;
        if (auto* parameter = apvts.getParameter(padParamId(pad, definition.base)))
            parameter->setValueNotifyingHost(parameter->getDefaultValue());
    }
    // An empty sample source is silent until a sound is pasted or loaded.
    if (auto* source = apvts.getParameter(padParamId(pad, "src")))
        source->setValueNotifyingHost(0.f);
    if (onLoaded) onLoaded();
    return true;
}

bool PresetManager::pastePad(int pad)
{
    if (! hasPadClipboard() || pad < 0 || pad >= kNumPads) return false;
    copyTreeInPlace(kit.getChildWithName("PADS").getChild(pad), padClipboard);
    for (const auto& definition : kPadParams)
        if (padClipboardParams.hasProperty(definition.base))
            if (auto* parameter = apvts.getParameter(padParamId(pad, definition.base)))
                parameter->setValueNotifyingHost((float) padClipboardParams.getProperty(definition.base));
    if (onLoaded) onLoaded();
    return true;
}

juce::File PresetManager::getBanksDirectory()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("Forge64")
                   .getChildFile("Banks");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

juce::StringArray PresetManager::getAvailableBankNames()
{
    juce::StringArray names;
    auto dir = getBanksDirectory();
    if (dir.isDirectory())
    {
        auto files = dir.findChildFiles(juce::File::findFiles, false, "*.bnk");
        for (const auto& f : files)
            names.add(f.getFileNameWithoutExtension());
    }
    names.sort(true);
    return names;
}

juce::File PresetManager::getBankFileByName(const juce::String& name)
{
    auto dir = getBanksDirectory();
    return dir.getChildFile(name.trim() + ".bnk");
}

void PresetManager::initializePresetsOnDisk()
{
    auto targetDir = getBanksDirectory();

    juce::Array<juce::File> candidates;
    auto exe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    auto appDir = exe.getParentDirectory();

    candidates.add(juce::File("F:/forge64").getChildFile("banks presets"));
    candidates.add(appDir.getChildFile("banks presets"));
    candidates.add(appDir.getParentDirectory().getChildFile("banks presets"));
    candidates.add(appDir.getParentDirectory().getParentDirectory().getChildFile("banks presets"));
    candidates.add(appDir.getParentDirectory().getParentDirectory().getParentDirectory().getChildFile("banks presets"));
    candidates.add(juce::File::getCurrentWorkingDirectory().getChildFile("banks presets"));

    for (const auto& cand : candidates)
    {
        if (cand.isDirectory())
        {
            auto sourceFiles = cand.findChildFiles(juce::File::findFiles, false, "*.bnk");
            for (const auto& sf : sourceFiles)
            {
                auto destFile = targetDir.getChildFile(sf.getFileName());
                if (! destFile.existsAsFile())
                    sf.copyFileTo(destFile);
            }
        }
    }
    writeBuiltIn(".bnk", targetDir);
}

bool PresetManager::renameFile(const juce::File& file, const juce::String& newName)
{
    const auto legal = juce::File::createLegalFileName(newName.trim());
    const auto to = file.getSiblingFile(legal + file.getFileExtension());
    return legal.isNotEmpty() && ! to.exists() && file.moveFileTo(to); // moveFileTo() would delete what has the name
}

bool PresetManager::isBuiltIn(const juce::String& fileName)
{
    for (int i = 0; i < ForgePresets::namedResourceListSize; ++i)
        if (fileName == ForgePresets::originalFilenames[i])
            return true;
    return false;
}

void PresetManager::writeBuiltIn(const juce::String& extension, const juce::File& folder)
{
    for (int i = 0; i < ForgePresets::namedResourceListSize; ++i)
    {
        const auto file = folder.getChildFile(ForgePresets::originalFilenames[i]);
        if (! file.hasFileExtension(extension) || file.existsAsFile())
            continue;
        int size = 0;
        if (const auto* data = ForgePresets::getNamedResource(ForgePresets::namedResourceList[i], size))
            file.replaceWithData(data, (size_t) size);
    }
}

juce::File PresetManager::getKitsDirectory()
{
    auto dir = getBanksDirectory().getSiblingFile("Kits");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

// The user's own: what lies in the folder itself, then its sub-folders as categories
static void addOwn(std::vector<PresetManager::Listed>& list, const juce::File& folder, const juce::String& extension,
                   const juce::String& unsorted, const juce::String& about)
{
    auto files = folder.findChildFiles(juce::File::findFiles, true, "*" + extension);
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) { return a.getFullPathName().compareNatural(b.getFullPathName()) < 0; });
    for (const bool sorted : { false, true })
        for (const auto& f : files)
        {
            const auto parent = f.getParentDirectory();
            if ((parent != folder) != sorted || (! sorted && PresetManager::isBuiltIn(f.getFileName())))
                continue;
            list.push_back({ f.getFileNameWithoutExtension(), sorted ? parent.getFileName() : unsorted, about, f, -1, true });
        }
}

std::vector<PresetManager::Listed> PresetManager::listKits()
{
    std::vector<Listed> list {
        { "Clean Electronic",         "Electronic",   "The sound that FORGE64 starts with: all 64 pads, dry and punchy", {}, 0 },
        { "Modular Drum Machine 90s", "Electronic",   "Driven kicks and noisy percussion, as from a wall of modules", {}, 4 },
        { "Jazz Club",                "Acoustic",     "Soft drums with a room around them", {}, 1 },
        { "Garage Punk 77",           "Acoustic",     "Loud, short and distorted", {}, 2 },
        { "Experimental Lab 60s",     "Experimental", "Tape, tones and bells", {}, 3 },
        { "Ambient Space Dub",        "Experimental", "Long tails into delay and reverb", {}, 5 } };
    addOwn(list, getKitsDirectory(), ".kit", "My kits", "Your own kit: all 64 pads, their sequences and effects");
    return list;
}

std::vector<PresetManager::Listed> PresetManager::listBanks()
{
    struct Known { const char *file, *name, *category, *about; };
    static const Known known[] = {
        { "01_AceTone_Rhythm_Ace",   "AceTone Rhythm Ace", "Rhythm boxes", "1960s organ companion: soft kick, clicks and hiss" },
        { "02_Korg_MiniPops",        "Korg Mini Pops",     "Rhythm boxes", "Thin, ringing and charming: guiro, claves, cowbell" },
        { "03_Korg_KR55",            "Korg KR-55",         "Rhythm boxes", "Late 1970s box with a firmer kick and snare" },
        { "04_Roland_CR78",          "Roland CR-78",       "Rhythm boxes", "Warm backbeat, tambourine and metallic beat" },
        { "05_Roland_TR808",         "Roland TR-808",      "Drum machines",        "Deep kick, snappy snare, clap and cowbell" },
        { "06_Roland_TR909",         "Roland TR-909",      "Drum machines",        "Hard kick and snare, bright hats and ride" },
        { "07_Roland_TR606",         "Roland TR-606",      "Drum machines",        "Small, sharp and nervous" },
        { "08_Simmons_SDSV",         "Simmons SDS-V",      "Drum machines",        "Falling toms and the hexagon snare" },
        { "09_Industrial_Glitch",    "Industrial Glitch",  "Experimental",         "Broken machines, noise bursts and metal" },
        { "10_Buchla_Modular",       "Buchla Modular",     "Experimental",         "Bongos, plucks and bells from a modular" },
        { "Forge64_Acoustic_Drums",  "Acoustic Drums",     "Acoustic",             "Modelled kick, snares, toms and cymbals" } };
    std::vector<Listed> list;
    const auto folder = getBanksDirectory();
    for (const auto& k : known)
        if (const auto f = folder.getChildFile(juce::String(k.file) + ".bnk"); f.existsAsFile())
            list.push_back({ k.name, k.category, k.about, f, -1, false });
    addOwn(list, folder, ".bnk", "My banks", "Your own bank of 16 pads");
    return list;
}

} // namespace f64
