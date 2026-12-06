// Headless processor test: MIDI -> audio, parameters <-> patch, state round trip, WAV export.
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, msg) do { if (!(c)) { ++failures; std::printf ("FAIL: %s (%s)\n", msg, #c); } } while (0)

static float peakOf (const juce::AudioBuffer<float>& b)
{
    return b.getMagnitude (0, b.getNumSamples());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    KickForgeProcessor p;
    p.setPlayConfigDetails (0, 2, 44100.0, 512);
    p.prepareToPlay (44100.0, 512);

    // optional: render the editor to a PNG (needs an X display on Linux): test --snapshot out.png
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setVisible (true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
        juce::File f (argv[2]);
        f.deleteFile();
        juce::PNGImageFormat png;
        std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
        png.writeImageToStream (img, *os);
        ed = nullptr;
        return 0;
    }

    // silent without notes
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    p.processBlock (buf, midi);
    CHECK (peakOf (buf) == 0.0f, "silence without MIDI");

    // note on produces a kick that then ends
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 10);
    float pk = 0; double energy = 0;
    for (int b = 0; b < 60; ++b)
    {
        buf.clear();
        p.processBlock (buf, midi);
        midi.clear();
        pk = std::max (pk, peakOf (buf));
        energy += buf.getRMSLevel (0, 0, 512);
    }
    CHECK (pk > 0.3f && pk <= 1.01f, "kick audible and not clipping");
    buf.clear(); p.processBlock (buf, midi);
    CHECK (peakOf (buf) == 0.0f, "kick finished");

    // parameter -> patch (async path is a MessageManager callback; pump it)
    auto pump = []
    {
        // JUCE 8: run pending async messages for a short while
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    };
    auto* drive = p.apvts.getParameter ("distDrive");
    drive->setValueNotifyingHost (drive->convertTo0to1 (20.0f));
    pump();
    CHECK (std::abs (p.getPatch().fx.distDriveDb - 20.0f) < 0.05f, "param change reaches patch");

    // patch -> parameter
    p.edit ([] (kf::KickPatch& k) { k.fx.distDriveDb = 11.0f; k.bpm = 170.0f; });
    CHECK (std::abs (p.apvts.getRawParameterValue ("distDrive")->load() - 11.0f) < 0.05f, "patch change reaches param");
    CHECK (std::abs (p.apvts.getRawParameterValue ("bpm")->load() - 170.0f) < 0.15f, "bpm mirrored");

    // undo / redo
    p.randomizeAll();
    const auto rolled = kf::serializePatch (p.getPatch());
    p.undo();
    CHECK (kf::serializePatch (p.getPatch()) != rolled, "undo restores previous patch");
    p.redo();
    CHECK (kf::serializePatch (p.getPatch()) == rolled, "redo reapplies");

    // state round trip keeps the exact sound
    p.setStyle (5, true);
    p.edit ([] (kf::KickPatch& k) { k.slots[1].lock = true; });
    juce::MemoryBlock state;
    p.getStateInformation (state);
    const auto before = kf::serializePatch (p.getPatch());
    KickForgeProcessor q;
    q.prepareToPlay (44100.0, 512);
    q.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (kf::serializePatch (q.getPatch()) == before, "state restores patch");
    CHECK (q.getRendered()->kick == p.getRendered()->kick, "state restores audio");

    // exports
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kf_test_export");
    dir.deleteRecursively();
    CHECK (p.writeKickWav (dir.getChildFile ("k.wav")), "kick wav written");
    CHECK (dir.getChildFile ("k.wav").getSize() > 1000, "kick wav has data");
    CHECK (p.writeStemWavs (dir.getChildFile ("stems")), "stems written");
    CHECK (dir.getChildFile ("stems").findChildFiles (juce::File::findFiles, false, "*.wav").size() >= 4, "several stems");

    // user presets
    CHECK (p.saveUserPreset ("kf unit test"), "preset saved");
    CHECK (p.listUserPresets().contains ("kf unit test"), "preset listed");
    CHECK (p.loadUserPreset ("kf unit test"), "preset loaded");
    p.getPresetFolder().getChildFile ("kf unit test.kfpreset").deleteFile();

    // key tracking: an octave up plays in half the time
    p.apvts.getParameter ("keyTrack")->setValueNotifyingHost (1.0f);
    p.edit ([] (kf::KickPatch& k) { k.bpm = 150.0f; });
    auto length = [&] (int note)
    {
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
        int blocks = 0, quiet = 0;
        for (int b = 0; b < 200 && quiet < 2; ++b)
        {
            buf.clear(); p.processBlock (buf, m); m.clear();
            if (peakOf (buf) == 0.0f && b > 0) ++quiet; else { quiet = 0; blocks = b; }
        }
        return blocks;
    };
    const int base = length (60), up = length (72);
    CHECK (up < base * 0.7 && up > 0, "octave up is shorter");

    if (failures == 0) std::printf ("all plugin processor tests passed\n");
    return failures ? 1 : 0;
}
