#pragma once
#include <JuceHeader.h>
#include "../Engine/StepSequencer.h"
#include <vector>

namespace f64 {

class SequencePresetManager
{
public:
    static juce::File getPresetsDirectory();
    static juce::StringArray getUserPresetNames();
    static bool savePreset(const juce::String& name, const StepSequencer& seq, int patternIndex);
    static bool loadPreset(const juce::String& name, StepSequencer& seq, int patternIndex);
    static bool loadPresetFromFile(const juce::File& file, StepSequencer& seq, int patternIndex);
    static bool exportPresetToFile(const juce::File& file, const StepSequencer& seq, int patternIndex);
    static void initializePresetsOnDisk();

    // What the preset browser offers: the basic patterns, then the ones for each drum machine, then the user's own
    struct Listed
    {
        juce::String name, category;
        juce::File file;
        int factory = -1; // for StepSequencer::loadFactoryPreset
        bool own = false;
    };
    static std::vector<Listed> list();
    static bool load(const Listed& preset, StepSequencer& seq); // into the selected pattern, as one step for Undo
};

} // namespace f64
