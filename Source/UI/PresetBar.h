#pragma once
#include <JuceHeader.h>
#include "PresetBox.h"
#include "../Presets/PresetManager.h"

namespace f64 {

class Forge64Processor;

// Above the pads: which kit and which bank are loaded, arrows to try the next one, a browser with categories and favourites, and SAVE
class PresetBar : public juce::Component
{
public:
    explicit PresetBar(Forge64Processor& p);

    std::function<void(bool ok)> onLoaded;                 // the window shows what is there now
    std::function<void(const juce::File& file)> onKitFile; // the kit's file, none for a factory kit

    void setBank(int b);
    void refresh(); // reads the lists and the names again
    void browse(bool kits) { (kits ? kitRow : bankRow).box.showPopup(); }

    void resized() override;
    void paint(juce::Graphics& g) override;

private:
    struct Row
    {
        explicit Row(const juce::String& name) : box(name) {}
        std::unique_ptr<juce::Label> label;
        PresetBox box;
        juce::TextButton previous { "<" }, next { ">" }, save { "SAVE" };
        std::vector<PresetManager::Listed> list;
    };
    void setUp(Row& row, bool kits);
    void fill(Row& row, bool kits);
    void load(bool kits, int index);
    void askToSave(bool kits);
    juce::Identifier property(bool kits) const { return kits ? juce::Identifier("kitPreset") : juce::Identifier("bankPreset" + juce::String(bank)); }

    Forge64Processor& proc;
    int bank = 0;
    Row kitRow { "FORGE64 kits" }, bankRow { "FORGE64 banks" };
};

} // namespace f64
