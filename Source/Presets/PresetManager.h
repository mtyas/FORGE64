#pragma once
#include <JuceHeader.h>
#include <functional>
#include <vector>

namespace f64 {

// Preset file formats:
//   .kit - complete 64-pad setup: all params, pad states, modulation, scripts
//   .bnk - one bank (16 pads) incl. their parameters
//   .pad - a single pad incl. its parameters
// Files are XML; samples are referenced by absolute path (embedding = later phase).
class PresetManager
{
public:
    std::function<void()> onLoaded;
    std::function<void(const juce::ValueTree&)> onKitLoaded;
    std::function<void()> onBeforeSave;

    PresetManager(juce::ValueTree& kitRoot, juce::AudioProcessorValueTreeState& apvtsIn);

    bool saveKit(const juce::File& f);
    bool loadKit(const juce::File& f);
    bool saveBank(const juce::File& f, int bank);
    bool loadBank(const juce::File& f, int bank);
    bool savePad(const juce::File& f, int pad);
    bool loadPad(const juce::File& f, int pad);
    bool copyPad(int pad);
    bool cutPad(int pad);
    bool pastePad(int pad);
    bool hasPadClipboard() const { return padClipboard.isValid(); }

    const juce::String& lastError() const { return err; }

    static void copyTreeInPlace(juce::ValueTree dst, const juce::ValueTree& src);
    static int padIndexOfParamId(const juce::String& id);
    static juce::File getBanksDirectory();
    static juce::StringArray getAvailableBankNames();
    static juce::File getBankFileByName(const juce::String& name);
    static void initializePresetsOnDisk();

    // What the preset browser offers
    struct Listed
    {
        juce::String name, category, about;
        juce::File file;
        int factory = -1; // the number of a factory kit, which has no file
        bool own = false;
        juce::String key() const { return category + "/" + name; }
    };
    static std::vector<Listed> listKits();
    static std::vector<Listed> listBanks();
    static juce::File getKitsDirectory(); // own kits; a folder in it is a category
    static bool renameFile(const juce::File& file, const juce::String& newName); // keeps its extension; never replaces another file
    // The factory files inside the plugin (extension ".bnk" or ".f64seq")
    static bool isBuiltIn(const juce::String& fileName);
    static void writeBuiltIn(const juce::String& extension, const juce::File& folder);

private:
    bool saveParamSubset(const juce::File& f, const char* tag, int firstPad, int padCount, int bankOrPad);
    bool loadParamSubset(const juce::File& f, const char* tag, int destFirstPad, int padCount);

    juce::ValueTree& kit;
    juce::AudioProcessorValueTreeState& apvts;
    juce::String err;
    juce::ValueTree padClipboard;
    juce::ValueTree padClipboardParams;
};

} // namespace f64
