// Headless processor test: MIDI -> audio, parameters <-> patch, state round trip, WAV export.
#include "../core/KickFxExtra.h"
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
    CetanuProcessor p;
    p.waitForFactoryInstall();
    p.setPlayConfigDetails (0, 2, 44100.0, 512);
    p.prepareToPlay (44100.0, 512);

    // optional: render the editor pages to PNGs (needs an X display on Linux): test --snapshot <prefix>
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
    {
        // two demo samples in the vault so the sampler page has something to show
        const auto demoDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kf_demo");
        demoDir.createDirectory();
        for (int k = 0; k < 2; ++k)
        {
            auto kick = kf::renderKick (kf::makeStylePatch (k == 0 ? 0 : 4, 40u + (uint32_t) k), 44100.0);
            const auto f = demoDir.getChildFile (k == 0 ? "Demo Kick Long.wav" : "Demo Kick Short.wav");
            p.writeKickWav (f); // writes the current kick; replace with the demo kick below
            juce::WavAudioFormat wav; f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 1u, 16, {}, 0));
            os.release();
            juce::AudioBuffer<float> b (1, (int) kick.size());
            b.copyFrom (0, 0, kick.data(), (int) kick.size());
            w->writeFromAudioSampleBuffer (b, 0, (int) kick.size());
            w.reset(); // flushes and closes the file
            p.loadFileIntoSlot (6 + k, f);
        }
        p.importToVault (demoDir.getChildFile ("Demo Kick Long.wav"), "Kicks");
        p.savePreset ("Demo preset", "");

        std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
        auto* ed = static_cast<CetanuEditor*> (base.get());
        ed->setVisible (true);
        auto shot = [&] (const juce::String& name)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            juce::File f (juce::String (argv[2]) + name + ".png");
            f.deleteFile();
            juce::PNGImageFormat png;
            std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
            png.writeImageToStream (img, *os);
        };
        ed->showPageForTest (0); shot ("sound");
        p.edit ([] (kf::KickPatch& k)
        {
            auto& a = k.slots[6].ampMseg; a.on = true; a.count = 4;
            a.n[0] = { 0.0f, 0.0f, 0.0f }; a.n[1] = { 8.0f, 1.0f, -0.3f }; a.n[2] = { 120.0f, 0.55f, 0.4f }; a.n[3] = { 330.0f, 0.0f, 0.5f };
            auto& pm = k.slots[6].pitchMseg; pm.on = true; pm.count = 3;
            pm.n[0] = { 0.0f, 0.8f, 0.0f }; pm.n[1] = { 70.0f, 0.5f, 0.6f }; pm.n[2] = { 330.0f, 0.5f, 0.0f };
        });
        ed->samplerSlotForTest (6);
        ed->showPageForTest (1); shot ("sampler");
        ed->showPageForTest (2); shot ("fx");
        ed->showPageForTest (3); ed->synthSelectForTest (2); shot ("synth");
        ed->showPageForTest (2);
        p.edit ([] (kf::KickPatch& k)
        {
            auto& r = k.slots[0].rack;
            r.add (kf::FxType::Distortion); r.add (kf::FxType::Filter); r.add (kf::FxType::Compressor);
            r.slots[1].on = false; r.slots[0].mode = 2;
        });
        ed->showRackForTest (1); shot ("layerfx");
        p.edit ([] (kf::KickPatch& k)
        {
            auto& r = k.slots[1].rack;
            r = kf::Rack();
            for (int t = (int) kf::FxType::Delay; r.count < kf::kRackSlots; ++t) r.add ((kf::FxType) t);
        });
        ed->showRackForTest (2); shot ("layerfx16");
        p.edit ([] (kf::KickPatch& k) { k.slots[1].rack = kf::Rack(); });
        p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); k.slots[0].rack.add (kf::FxType::Convolution); });
        {
            juce::String irId;
            for (auto& r : p.listVault()) if (r.fname.startsWith ("Hall Medium")) irId = r.id;
            p.setRackIr (0, 0, irId);
        }
        ed->showRackForTest (1); shot ("convolution");
        {   // the graphical effect pages
            const std::pair<kf::FxType, const char*> pages[] = { { kf::FxType::Equalizer, "fx_equalizer" }, { kf::FxType::Filters, "fx_filters" },
                { kf::FxType::TransientShaper, "fx_transient" }, { kf::FxType::CurveShaper, "fx_curve" }, { kf::FxType::Finisher, "fx_finisher" },
                { kf::FxType::Multiband, "fx_multiband" },
                { kf::FxType::Clipper, "fx_clipper" }, { kf::FxType::Compressor, "fx_compressor" }, { kf::FxType::Delay, "fx_delay" }, { kf::FxType::Reverb, "fx_reverb" } };
            for (auto& pg : pages)
            {
                p.edit ([t = pg.first] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); k.slots[0].rack.add (t); if (t == kf::FxType::Filters) { k.slots[0].rack.slots[0].mode = 36; k.slots[0].rack.slots[0].p[1] = 0.6f; } if (t == kf::FxType::Equalizer) { kf::fxextra::eqPreset (1, k.slots[0].rack.slots[0].data); kf::fxextra::eqSetBand (k.slots[0].rack.slots[0].data, 4, kf::fxextra::EqBell, 180.0f, 5.0f, 3.0f, 4, 0.7f, 0); kf::fxextra::eqSetBand (k.slots[0].rack.slots[0].data, 5, kf::fxextra::EqHighShelf, 9000.0f, 3.0f, 0.7f); } if (t == kf::FxType::CurveShaper) kf::fxextra::curveBake ({ { 0.0f, 0.5f, 0.0f }, { 0.08f, 0.95f, -0.4f }, { 0.45f, 0.35f, 0.6f }, { 1.0f, 0.15f, 0.0f } }, k.slots[0].rack.slots[0].data); });
                ed->showRackForTest (0); ed->showRackForTest (1); shot (pg.second);
            }
        }
        {   // modulation: assignments on the synth and on an effect, shown on the three pages
            p.edit ([] (kf::KickPatch& k)
            {
                auto& L = k.slots[0];
                L.isSample = false;
                L.rack = kf::Rack(); L.rack.add (kf::FxType::Filters); L.rack.add (kf::FxType::Delay);
                L.rack.slots[0].mode = 4;
                kf::modAssign (L.rack.slots[0].mods, 0, 0, -0.5f);
                kf::modAssign (L.rack.slots[0].mods, 2, 1, 0.3f);
                kf::modAssign (L.rack.slots[1].mods, 4, kf::kModParamMix, 0.4f);
                kf::modAssign (L.mod.synth, 0, kf::SynDrive, 0.5f);
                kf::modAssign (L.mod.synth, 1, kf::SynDrive, -0.3f);
                kf::modAssign (L.mod.synth, 3, kf::SynPitch, 0.35f);
                L.mod.env[0].count = 4; L.mod.env[0].n[1] = { 40.0f, 0.55f, -0.4f }; L.mod.env[0].n[2] = { 160.0f, 0.2f, 0.3f }; L.mod.env[0].n[3] = { 420.0f, 0.0f, 0.0f };
            });
            ed->showRackForTest (0); ed->showRackForTest (1); shot ("mod_fx");
            p.edit ([] (kf::KickPatch& k) { kf::applySourceDefaults (k.slots[0], kf::SynthSource::K909); });
            ed->showPageForTest (3); shot ("mod_synth");
            ed->showPageForTest (4); shot ("mod_page");
            {   // wavetable source: a factory table from the vault, warps, a modulated position, the editor
                juce::String tableId;
                for (auto& r : p.listVault()) if (r.id.containsIgnoreCase ("Wavetables/Factory/") && r.id.endsWithIgnoreCase (".wav")) { tableId = r.id; break; }
                CHECK (tableId.isNotEmpty(), "there are factory wavetables in the vault");
                if (tableId.isNotEmpty())
                {
                    CHECK (p.setSlotWavetable (0, tableId), "a vault file becomes the table of a layer");
                    const auto& L = p.getPatch().slots[0];
                    CHECK (L.source == kf::SynthSource::Wavetable && L.wt != nullptr && L.wtName == tableId.toStdString(), "the layer uses the table");
                    CHECK (L.wt->mono.size() >= 2048, "the table has frames");
                    p.edit ([] (kf::KickPatch& k) { auto& s = k.slots[0]; s.wtMode[0] = 3; s.wtAmt[0] = 0.6f; s.wtMode[1] = 8; s.wtAmt[1] = 0.4f; s.wtUni = 3; s.wtPos = 0.35f;
                                                    kf::modAssign (s.mod.synth, 2, kf::SynWtPos, 0.5f); });
                    { const auto r = kf::renderSlot (p.getPatch().slots[0], 44100.0); bool ok = r.size() > 1000; for (float v : r) ok = ok && std::isfinite (v); CHECK (ok, "the wavetable layer renders"); }
                    ed->showPageForTest (3); shot ("wt_synth");
                    ed->openWtEditorForTest (0); shot ("wt_editor"); ed->closeEditorsForTest();
                    // an edited table is kept in the project and can be written to the vault
                    auto frames = kf::wtFramesFromFile (p.getPatch().slots[0].wt->mono, p.getPatch().slots[0].wtFrameSize);
                    for (auto& v : frames[0]) v = -v;
                    p.setSlotWavetableFrames (0, frames);
                    CHECK (p.getPatch().slots[0].wtName == "edited table", "an edited table is not a vault file yet");
                    const auto id = p.saveSlotWavetableToVault (0, "Demo table");
                    CHECK (id.isNotEmpty() && p.getPatch().slots[0].wtName == id.toStdString(), "the edited table was written to the vault");
                    kf::KickPatch back;
                    CHECK (kf::deserializePatch (kf::serializePatch (p.getPatch()), back), "patch with a vault table loads");
                    CHECK (back.slots[0].wtName == id.toStdString() && p.getVaultSample (id) != nullptr && p.getVaultSample (id)->mono.size() == p.getPatch().slots[0].wt->mono.size(), "the table is found again by its name");
                    p.deleteVaultFile (id);
                    ed->showPageForTest (3);
                }
            }
            {   // Filter Table effect: the page, the editor, vault round trip
                p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); k.slots[0].rack.add (kf::FxType::FilterTable); k.slots[0].rack.slots[0].p[2] = 0.4f; });
                ed->showPageForTest (2); ed->showRackForTest (0); ed->showRackForTest (1); shot ("ft_page");
                ed->openFtEditorForTest (0, 0); shot ("ft_editor"); ed->closeEditorsForTest();
                std::vector<float> wave (2048 * 3); for (size_t i = 0; i < wave.size(); ++i) wave[i] = std::sin (0.05f * (float) i) + 0.3f * std::sin (0.31f * (float) i);
                const auto tbl = kf::fxextra::ftFromSpectrum (wave, 2048);
                CHECK (p.setRackFilterTable (0, 0, tbl), "a table can be set on a Filter Table effect");
                CHECK (kf::fxextra::ftFrameCount (p.getPatch().slots[0].rack.slots[0].data) == 3, "the table has three frames");
                const auto id = p.saveRackFilterTableToVault (0, 0, "Demo filter table");
                CHECK (id.isNotEmpty() && p.getVaultSample (id) != nullptr && p.getVaultSample (id)->mono.size() == 3 * 2048, "the table was written to the vault");
                CHECK (p.loadRackFilterTableFromVault (0, 0, id, false) && kf::fxextra::ftFrameCount (p.getPatch().slots[0].rack.slots[0].data) == 3, "it loads back as curves");
                CHECK (p.loadRackFilterTableFromVault (0, 0, id, true), "and as spectra");
                p.deleteVaultFile (id);
                CHECK (! p.setRackFilterTable (0, 5, tbl), "no table for a missing effect");
                p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); });
            }
            ed->showPageForTest (2);
        }
        ed->showRackForTest (0);
        ed->showPageForTest (0);
        ed->openOverlayForTest (0); shot ("bank");
        ed->openOverlayForTest (1); shot ("vault");
        ed->overlayFolderForTest ("Factory/Kicks"); shot ("vault2");
        ed->overlayFolderForTest ("Factory/Drums"); shot ("vault3");
        {
            ed->overlayBranchForTest ({}, false);
            const int closed = ed->overlayTreeRowsForTest();
            ed->overlayBranchForTest ({}, true); shot ("vault_branch");
            CHECK (ed->overlayTreeRowsForTest() > closed, "shift-click opens a folder with all its sub folders");
        }
        base = nullptr;
        p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); });
        // clean up what the demo created
        p.deletePreset ("Demo preset.njopreset");
        for (auto& r : p.listVault()) if (r.fname.startsWith ("Demo Kick")) p.deleteVaultFile (r.id);
        p.getStore().folderDelete ("samples/Kicks");
        demoDir.deleteRecursively();
        return 0;
    }

    // synth sounds: factory list, apply, user save/load/delete
    {
        const auto& fs = kf::factorySynthSounds();
        CHECK (fs.size() >= 10, "factory synth sounds exist");
        CHECK (kf::factorySynthSounds().size() == fs.size() && fs[0].name == kf::factorySynthSounds()[0].name, "factory synth sounds are stable");
        p.setSlotSource (2, true);
        p.applySynthSound (2, fs[3].params);
        CHECK (! p.getPatch().slots[2].isSample, "applying a synth sound turns a sample layer back into synth");
        CHECK (p.getPatch().slots[2].f0 == fs[3].params.f0 && p.getPatch().slots[2].decayMs == fs[3].params.decayMs, "synth sound settings applied");
        CHECK (p.saveUserSynthSound ("Test Sound", 2), "user synth sound saved");
        bool listed = false;
        {   // curve shapes: save, list, load, delete
            std::vector<float> t ((size_t) kf::fxextra::kCurvePoints), back;
            for (size_t i = 0; i < t.size(); ++i) t[i] = (float) i / (float) (t.size() - 1);
            CHECK (p.saveUserShape ("Test Shape", t), "shape saved");
            bool found = false;
            for (auto& n : p.listUserShapes()) found = found || n == "Test Shape";
            CHECK (found, "shape listed");
            CHECK (p.loadUserShape ("Test Shape", back) && back.size() == t.size() && std::fabs (back[10] - t[10]) < 1e-3f, "shape loads back");
            CHECK (! p.saveUserShape ("Bad", { 0.5f }), "wrong sized shape refused");
            CHECK (p.deleteUserShape ("Test Shape"), "shape deleted");
        }
        for (auto& n : p.listUserSynthSounds()) listed = listed || n == "Test Sound";
        CHECK (listed, "user synth sound listed");
        kf::SlotParams back;
        CHECK (p.loadUserSynthSound ("Test Sound", back) && std::abs (back.f0 - fs[3].params.f0) < 0.01f, "user synth sound round trip");
        p.deleteUserSynthSound ("Test Sound");
        bool still = false;
        for (auto& n : p.listUserSynthSounds()) still = still || n == "Test Sound";
        CHECK (! still, "user synth sound deleted");
    }

    // convolution impulse response from the vault
    {
        p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); k.slots[0].rack.add (kf::FxType::Convolution); });
        juce::String irId;
        for (auto& r : p.listVault()) if (r.fname.startsWith ("Hall Medium")) irId = r.id;
        CHECK (irId.isNotEmpty(), "factory impulse in the vault");
        CHECK (p.setRackIr (0, 0, irId), "impulse response set from the vault");
        const auto& cx = p.getPatch().slots[0].rack.slots[0];
        CHECK (cx.mode == 8 && cx.ir != nullptr && cx.irName == irId.toStdString(), "impulse response is user IR mode");
        CHECK (! p.setRackIr (0, 5, irId), "no impulse response on a missing slot");
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); });
        p.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (p.getPatch().slots[0].rack.count == 1 && p.getPatch().slots[0].rack.slots[0].ir != nullptr, "impulse response survives the state round trip");
        p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); });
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
    CetanuProcessor q;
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
    {
        const auto id = p.savePreset ("kf unit test", "");
        CHECK (id == "kf unit test.njopreset", "preset saved");
        bool listed = false;
        for (auto& r : p.listPresets()) if (r.id == id) listed = true;
        CHECK (listed, "preset listed");
        CHECK (p.loadPreset (id), "preset loaded");
        p.stepPreset (1);
        CHECK (! p.getCurrentPresetName().isEmpty(), "step preset");
        CHECK (p.deletePreset (id), "preset deleted");
    }

    // Sound Vault + sampler layers
    {
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kf_vault_test");
        tmp.createDirectory();
        const auto wavFile = tmp.getChildFile ("kf test kick.wav");
        {
            juce::WavAudioFormat wav;
            wavFile.deleteFile();
            std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 1u, 16, {}, 0));
            os.release();
            juce::AudioBuffer<float> b (1, 8000);
            for (int i = 0; i < 8000; ++i) b.setSample (0, i, std::sin (i * 0.02f) * std::exp (-i / 2500.0f));
            w->writeFromAudioSampleBuffer (b, 0, 8000);
        }
        const auto id = p.importToVault (wavFile, "KfTest");
        CHECK (id == "samples/KfTest/kf test kick.wav", "import into a vault folder");
        CHECK (p.importToVault (wavFile, "KfTest") == id, "re-import of identical file is not duplicated");
        bool listed = false;
        for (auto& r : p.listVault()) if (r.id == id) listed = true;
        CHECK (listed, "vault lists the file");

        const auto before = p.getRendered()->kick;
        CHECK (p.loadVaultFileIntoSlot (6, id), "load into sampler slot");
        CHECK (p.getPatch().slots[6].isSample && p.getPatch().slots[6].active, "slot is a sampler layer");
        CHECK (p.getRendered()->kick != before, "sampler layer changes the kick");
        CHECK (p.getSamplerCell (0, 0) == id, "memory cell remembers the file");
        {   // swap the source of an active synth layer: synth settings must survive the round trip
            const auto f0 = p.getPatch().slots[1].f0;
            const bool wasActive = p.getPatch().slots[1].active;
            CHECK (p.loadVaultFileIntoSlot (1, id), "load a sample onto a synth layer");
            CHECK (p.getPatch().slots[1].isSample && juce::exactlyEqual (p.getPatch().slots[1].f0, f0), "synth settings kept under the sample");
            CHECK (p.setSlotSource (1, false) && ! p.getPatch().slots[1].isSample, "switch back to synth");
            CHECK (p.getPatch().slots[1].active == wasActive && juce::exactlyEqual (p.getPatch().slots[1].f0, f0), "synth source restored");
            CHECK (p.setSlotSource (1, true) && p.getPatch().slots[1].isSample, "switch to the stored sample again");
            p.randomizeAll();
            CHECK (p.getPatch().slots[1].isSample, "roll keeps a sample source");
            p.clearSlot (1);
            CHECK (! p.getPatch().slots[1].isSample && p.getPatch().slots[1].sampleName.empty(), "clear unloads the sample");
            CHECK (! p.setSlotSource (1, true), "no sample to switch to");
        }
        {   // layer FX: edit, undo, state round trip
            const auto plain = p.getRendered()->kick;
            p.edit ([] (kf::KickPatch& k) { k.slots[0].rack.add (kf::FxType::Distortion); k.slots[0].rack.slots[0].p[0] = 0.9f; });
            CHECK (p.getRendered()->kick != plain, "layer fx changes the kick");
            juce::MemoryBlock fxState;
            p.getStateInformation (fxState);
            p.undo();
            CHECK (p.getPatch().slots[0].rack.count == 0 && p.getRendered()->kick == plain, "undo removes the layer fx");
            p.setStateInformation (fxState.getData(), (int) fxState.getSize());
            CHECK (p.getPatch().slots[0].rack.count == 1 && p.getPatch().slots[0].rack.slots[0].type == kf::FxType::Distortion, "layer fx survive the state round trip");
            p.edit ([] (kf::KickPatch& k) { k.slots[0].rack = kf::Rack(); });
        }
        const auto untrimmed = p.getRendered()->kick;
        p.edit ([] (kf::KickPatch& k) { k.slots[6].sampleStart = 0.3f; k.slots[6].sampleEnd = 0.6f; });
        CHECK (p.getRendered()->kick != untrimmed, "trim markers change the kick");

        juce::MemoryBlock st2;
        p.getStateInformation (st2);
        p.deleteVaultFile (id); // project must not depend on the vault copy
        CetanuProcessor r;
        r.prepareToPlay (44100.0, 512);
        r.setStateInformation (st2.getData(), (int) st2.getSize());
        CHECK (r.getPatch().slots[6].sample != nullptr && r.getPatch().slots[6].active, "state embeds sampler audio");
        CHECK (juce::exactlyEqual (r.getPatch().slots[6].sampleStart, 0.3f), "state keeps trim markers");
        {
            const auto& a = r.getRendered()->kick; const auto& b = p.getRendered()->kick;
            float maxDiff = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) maxDiff = std::max (maxDiff, std::fabs (a[i] - b[i]));
            CHECK (a.size() == b.size() && maxDiff < 0.02f, "state restores kick with sampler audio (16-bit rounding only)");
        }

        const auto id2 = p.importToVault (wavFile, "KfTest");
        p.getVaultSample (id2);
        const auto renamed = p.renameVaultFile (id2, "kf renamed");
        CHECK (renamed == "samples/KfTest/kf renamed.wav", "rename vault file");
        p.loadVaultFileIntoSlot (6, renamed);
        const auto moved = p.moveVaultFile (renamed, "samples");
        CHECK (moved == "samples/kf renamed.wav", "move vault file to top level");
        CHECK (p.getPatch().slots[6].sampleName == "samples/kf renamed.wav", "move follows layers");
        p.edit ([] (kf::KickPatch& k) { k.slots[6].volumeDb = -9.0f; });
        p.undo();
        CHECK (p.getPatch().slots[6].sample != nullptr, "undo keeps sampler audio");

        CHECK (p.toggleFavourite ("s:" + moved), "favourite on");
        CHECK (p.getFavourites().count ("s:" + moved) == 1, "favourite stored");
        CHECK (! p.toggleFavourite ("s:" + moved), "favourite off");

        // presets: nested folders, sampler references, missing files
        const auto pid = p.savePreset ("kf sample preset", "KfTest");
        CHECK (pid == "KfTest/kf sample preset.njopreset", "save preset into a folder");
        CHECK (p.getCurrentPresetName() == "kf sample preset", "current preset name");
        p.deleteVaultFile (moved);
        CetanuProcessor m; m.prepareToPlay (44100.0, 512);
        CHECK (m.loadPreset (pid), "load preset");
        CHECK (m.missingSamplesInLastLoad() == 1, "missing sample is reported");
        const auto rid = m.renamePreset (pid, "kf sample preset 2");
        CHECK (rid == "KfTest/kf sample preset 2.njopreset", "rename preset");
        CHECK (m.movePreset (rid, ""), "move preset to top level");
        bool found = false;
        for (auto& pr : m.listPresets()) if (pr.id == "kf sample preset 2.njopreset") found = true;
        CHECK (found, "preset listed after move");
        CHECK (m.deletePreset ("kf sample preset 2.njopreset"), "delete preset");

        // folders
        CHECK (m.getStore().folderCreate ("samples", "KfTest2").isNotEmpty(), "create vault folder");
        CHECK (m.getStore().folderDelete ("samples/KfTest2"), "delete vault folder");
        m.getStore().folderDelete ("samples/KfTest");
        m.getStore().folderDelete ("presets/KfTest");
        tmp.deleteRecursively();
    }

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

    // manual render mode
    {
        CetanuProcessor p; p.prepareToPlay (44100.0, 512);
        const auto before = p.getRendered();
        p.apvts.getParameter ("manualRender")->setValueNotifyingHost (1.0f);
        p.edit ([] (kf::KickPatch& k) { k.slots[0].volumeDb = -9.0f; });
        CHECK (p.isRenderPending(), "manual mode: edit leaves a render pending");
        CHECK (p.getRendered() == before, "manual mode: the kick is not rebuilt by an edit");
        p.renderNow();
        CHECK (! p.isRenderPending(), "RENDER clears the pending flag");
        CHECK (p.getRendered() != before, "RENDER builds a new kick");
        p.apvts.getParameter ("manualRender")->setValueNotifyingHost (0.0f);
        const auto mid = p.getRendered();
        p.edit ([] (kf::KickPatch& k) { k.slots[0].volumeDb = -3.0f; });
        CHECK (! p.isRenderPending() && p.getRendered() != mid, "auto mode renders at once");
    }

    if (failures == 0) std::printf ("all plugin processor tests passed\n");
    return failures ? 1 : 0;
}
