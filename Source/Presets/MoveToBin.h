#pragma once
#include <JuceHeader.h>

namespace f64
{
/** Moves a file to the bin. On Linux, JUCE does so only if there is a bin, and an account that never threw anything away has none yet */
inline bool moveToBin(const juce::File& file)
{
   #if JUCE_LINUX
    if (! juce::File("~/.Trash").isDirectory())
        juce::File("~/.local/share/Trash/files").createDirectory();
   #endif
    return file.moveToTrash();
}
} // namespace f64
