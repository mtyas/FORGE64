#pragma once
#include <JuceHeader.h>
#include "../Engine/PadDefs.h"
#include "../PluginProcessor.h"

namespace f64 {

class LuaScriptEditorWindow : public juce::DocumentWindow
{
public:
    LuaScriptEditorWindow(Forge64Processor& processor, int padIndex);
    ~LuaScriptEditorWindow() override = default;

    void setPad(int newPad);
    int  getPad() const { return pad; }
    void closeButtonPressed() override;
    void compileCurrentScript();
    juce::String getCurrentScriptCode() const;

    std::function<void()> onScriptChanged;
    std::function<void()> onSavePreset;

private:
    class EditorContent : public juce::Component, private juce::Timer
    {
    public:
        EditorContent(Forge64Processor& proc, int pad, LuaScriptEditorWindow& owner);
        ~EditorContent() override = default;

        void setPad(int newPad);
        juce::String getCode() const;
        void resized() override;
        void paint(juce::Graphics& g) override;

        void compileAndApply();
        void revertToFactory();
        void clearScript();
        void exportScript();
        void importScript();
        void showExamples();
        /** Selects the line that an error message such as "f64pad:12: ..." is about */
        void selectErrorLine(const juce::String& error);
        void timerCallback() override;

    private:
        Forge64Processor& proc;
        int pad;
        LuaScriptEditorWindow& ownerWindow;

        std::unique_ptr<juce::Label> titleLabel;
        std::unique_ptr<juce::Label> statusLabel;
        std::unique_ptr<juce::TextButton> compileBtn;
        std::unique_ptr<juce::TextButton> savePresetBtn;
        std::unique_ptr<juce::TextButton> revertBtn;
        std::unique_ptr<juce::TextButton> clearBtn;
        std::unique_ptr<juce::TextButton> exportBtn;
        std::unique_ptr<juce::TextButton> importBtn;
        std::unique_ptr<juce::TextButton> aiPromptBtn;
        std::unique_ptr<juce::TextButton> examplesBtn;
        juce::String consoleText; // without the watched values
        bool wasRunning = false;
        void showInConsole(const juce::String& text);
        static juce::String readableError(const juce::String& error);

        std::unique_ptr<juce::TextEditor> codeEditor;
        std::unique_ptr<juce::TextEditor> consoleOutput;
        std::unique_ptr<juce::FileChooser> chooser;
    };

    Forge64Processor& proc;
    int pad;
    std::unique_ptr<EditorContent> content;
};

} // namespace f64
