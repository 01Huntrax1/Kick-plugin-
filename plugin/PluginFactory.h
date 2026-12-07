// Factory content of the Sound Vault and the Preset Bank, written once into Documents/Cetanu:
//   Samples/Factory/<Category>   njohrr's synthesised drums, bass, tonal, pads and FX (vendored) plus Cetanu's own
//                                Kicks/<Style> and Layers/<Role> (rendered by the engine)
//   Presets/Factory/<Style>      four presets per style
//   Samples/User, Presets/User   empty, for your own files
// Markers (.cetanu-1) hold the number of entries installed: later versions append, files you delete stay deleted.
#pragma once
#include <juce_core/juce_core.h>

namespace cetanu
{
    // Returns the number of files written. Safe to call from a background thread (touches only files).
    int installFactory (const juce::File& root);
}
