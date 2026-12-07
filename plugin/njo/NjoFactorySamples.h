// Vendored from njohrr (native_ui/NjoFactory.h), GPL-3.0 (sample part only).
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace njo
{
    // Factory samples: drums, bass hits, tonal one shots, pads, FX - synthesised in code (no recordings), mono 16 bit / 44.1 kHz.
    struct FactorySample { juce::String folder, name; std::vector<float> samples; };
    std::vector<FactorySample> makeFactorySamples();
    // Writes them into <root>/Samples/Factory/<Folder>/ the first time (marker file .factory-2 holds the count, so later versions
    // append and files the user deleted do not come back). Returns the number of files written.
    int installFactorySamples (const juce::File& root);
}
