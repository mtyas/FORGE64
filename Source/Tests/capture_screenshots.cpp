#include <JuceHeader.h>
#include "../PluginProcessor.h"
#include "../PluginEditor.h"
#include "../UI/LuaScriptEditorWindow.h"
#include <iostream>

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    auto proc = std::make_unique<f64::Forge64Processor>();
    proc->setPlayConfigDetails(0, 2, 44100.0, 512);
    proc->prepareToPlay(44100.0, 512);

    auto editor = std::unique_ptr<juce::AudioProcessorEditor>(proc->createEditor());
    auto* f64Ed = dynamic_cast<f64::Forge64Editor*>(editor.get());
    f64Ed->setSize(proc->lastUIWidth, proc->lastUIHeight);

    if (argc > 1 && juce::String(argv[1]) == "--about-only")
    {
        for (auto* child : f64Ed->getCanvas().getChildren())
            if (auto* button = dynamic_cast<juce::Button*>(child); button != nullptr && button->getName() == "About FORGE64")
                button->onClick();
        auto image = f64Ed->createComponentSnapshot(f64Ed->getLocalBounds(), true, 1.f);
        auto file = juce::File::getCurrentWorkingDirectory().getChildFile("build_win/FORGE64-info.png");
        juce::FileOutputStream stream(file);
        juce::PNGImageFormat png;
        if (! png.writeImageToStream(image, stream)) return 1;
        std::cout << "Saved: " << file.getFullPathName() << std::endl;
        for (auto* child : f64Ed->getCanvas().getChildren())
            if (child->getName() == "FORGE64 credits" && child->isVisible())
            {
                child->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
                return child->isVisible() ? 1 : 0;
            }
        return 1;
    }

    auto capturePage = [&](f64::Forge64Editor::ActivePage page, const juce::String& filename)
    {
        f64Ed->setPage(page);
        for (auto* child : f64Ed->getCanvas().getChildren())
            child->setAlpha(1.0f);
        f64Ed->repaint();
        auto img = f64Ed->createComponentSnapshot(f64Ed->getLocalBounds(), true, 1.0f);
        juce::File outFile(juce::File::getCurrentWorkingDirectory().getChildFile("docs/images/" + filename));
        outFile.getParentDirectory().createDirectory();
        if (outFile.existsAsFile())
            outFile.deleteFile();
        juce::FileOutputStream fos(outFile);
        juce::PNGImageFormat png;
        png.writeImageToStream(img, fos);
        std::cout << "Saved: docs/images/" << filename << " (" << img.getWidth() << "x" << img.getHeight() << ")" << std::endl;
    };

    for (int pad = 0; pad < 64; ++pad)
        proc->previews().follow(pad);
    if (! proc->previews().finish(0, 64)) std::cout << "Not every pad is drawn yet" << std::endl;

    f64Ed->setBank(0);
    capturePage(f64::Forge64Editor::Page_Grid, "forge64_grid.png");
    f64Ed->setBank(1);
    capturePage(f64::Forge64Editor::Page_Grid, "forge64_grid_bank_b.png");
    f64Ed->setBank(0);
    capturePage(f64::Forge64Editor::Page_PadEdit, "forge64_pad_edit.png");

    // A sample on pad 5: a short bell, only in memory for as long as the picture takes
    {
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Glass Bell.wav");
        file.deleteFile();
        juce::AudioBuffer<float> wave(1, 44100);
        for (int i = 0; i < wave.getNumSamples(); ++i)
        {
            const float t = (float) i / 44100.f;
            wave.setSample(0, i, 0.3f * std::exp(-t * 4.f) * (std::sin(5530.f * t) + 0.6f * std::sin(14870.f * t) + 0.4f * std::sin(29410.f * t) * std::exp(-t * 9.f)));
        }
        juce::WavAudioFormat format;
        if (auto stream = file.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> writer { format.createWriterFor(stream.get(), 44100., 1, 16, {}, 0) })
            {
                stream.release();
                writer->writeFromAudioSampleBuffer(wave, 0, wave.getNumSamples());
            }
        const auto before = proc->grid().padState(4).createCopy();
        proc->grid().loadSamples(4, { file });
        proc->grid().padState(4).setProperty("loopOn", true, nullptr);
        proc->grid().setSamplePoint(4, "loopStart", 0.2);
        proc->grid().setSamplePoint(4, "loopEnd", 0.45);
        f64Ed->padSelected(4);
        f64Ed->setPage(f64::Forge64Editor::Page_Grid);
        capturePage(f64::Forge64Editor::Page_PadEdit, "forge64_sampler.png");
        proc->loadFactoryKit(0);
        file.deleteFile();
    }
    if (const auto patterns = f64::SequencePresetManager::list(); ! patterns.empty())
        f64::SequencePresetManager::load(patterns.front(), proc->getSequencer());
    capturePage(f64::Forge64Editor::Page_Sequencer, "forge64_sequencer.png");
    capturePage(f64::Forge64Editor::Page_MixerFX, "forge64_mixer_fx.png");
    capturePage(f64::Forge64Editor::Page_Performance, "forge64_performance.png");

    {
        auto luaWin = std::make_unique<f64::LuaScriptEditorWindow>(*proc, 0);
        luaWin->setSize(880, 620);
        for (auto* child : luaWin->getChildren())
            child->setAlpha(1.0f);
        luaWin->repaint();
        auto img = luaWin->createComponentSnapshot(luaWin->getLocalBounds(), true, 1.0f);
        juce::File outFile(juce::File::getCurrentWorkingDirectory().getChildFile("docs/images/forge64_lua_editor.png"));
        outFile.getParentDirectory().createDirectory();
        if (outFile.existsAsFile())
            outFile.deleteFile();
        juce::FileOutputStream fos(outFile);
        juce::PNGImageFormat png;
        png.writeImageToStream(img, fos);
        std::cout << "Saved: docs/images/forge64_lua_editor.png (" << img.getWidth() << "x" << img.getHeight() << ")" << std::endl;
    }

    f64Ed->browsePresets(false);
    capturePage(f64::Forge64Editor::Page_Grid, "forge64_presets.png");
    return 0;
}
