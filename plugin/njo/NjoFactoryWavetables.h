// Vendored from github.com/01Huntrax1/njohrr (native_ui/NjoFactory.h), GPL-3.0 (wavetable part only).
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace njo
{
    struct FactoryTable { juce::String name; std::vector<float> samples; };   // mono, frames of 2048 samples, each frame normalized to a peak of 0.97

    std::vector<FactoryTable> makeFactoryWavetables();
    juce::String factoryTableFolder (const juce::String& name);

    // Writes the 16 bit WAV files into <root>/Samples/Wavetables/Factory/<Folder> the first time (a marker file remembers how many, so files you
    // deleted do not come back). Returns the number of files written.
    int installFactoryWavetables (const juce::File& root);
}
