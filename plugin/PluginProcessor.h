#pragma once
#include <thread>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "KickCore.h"
#include "njo/NjoManagerStore.h"

#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <vector>

class CetanuProcessor : public juce::AudioProcessor,
                           private juce::AsyncUpdater,
                           private juce::AudioProcessorValueTreeState::Listener
{
public:
    struct Rendered : public juce::ReferenceCountedObject
    {
        using Ptr = juce::ReferenceCountedObjectPtr<Rendered>;
        std::vector<float> kick;                      // mono, with FX
        std::vector<std::vector<float>> stems;        // per slot, pre-FX (empty = unused)
        kf::RenderStats stats;
        double sampleRate = 44100.0;
    };

    CetanuProcessor();
    ~CetanuProcessor() override;

    // ---- juce::AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Cetanu"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- patch editing (message thread only). Every edit re-renders.
    const kf::KickPatch& getPatch() const { return patch; }
    void edit (const std::function<void (kf::KickPatch&)>& fn, bool undoable = true);
    // like edit (..., false) for drags: the patch changes at once, the (expensive) re-render is coalesced to at most one per ~45 ms
    void editLive (const std::function<void (kf::KickPatch&)>& fn);
    void flushLive();
    // manual render mode: edits only change the patch, the kick is rebuilt when renderNow() is called
    bool isManualRender() const;
    bool isRenderPending() const { return renderDirty; }
    void renderNow();   // render now if a live edit is still waiting
    void randomizeAll();
    void randomizeSlot (int slot);
    void randomizeFxOnly();
    void setStyle (int styleIndex, bool loadStartingPreset);
    void checkpoint(); // call once at the start of a drag / gesture to make it one undo step
    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }

    // ---- shared file store (Documents/Cetanu/{Presets,Samples}); ids are paths relative to the area folder
    njo::mgr::Store& getStore() { return store; }
    // plays a vault sample through the plugin output (the Sound Vault's click-to-preview); a new call replaces the old one
    void auditionSample (std::shared_ptr<const kf::SampleData> d)
    {
        const juce::SpinLock::ScopedLockType l (auditionLock);
        auditionData = std::move (d); auditionPos = 0.0;
    }
    void stopAudition() { auditionSample (nullptr); }
    // synth sounds: the factory list lives in the core, your own are files in Documents/Cetanu/Synth/User/<name>.njosynth
    juce::File getSynthFolder() const { return getRoot().getChildFile ("Synth").getChildFile ("User"); }
    std::vector<juce::String> listUserSynthSounds() const;
    bool saveUserSynthSound (const juce::String& name, int slot);
    bool loadUserSynthSound (const juce::String& name, kf::SlotParams& out) const;
    bool deleteUserSynthSound (const juce::String& name);
    // curve shapes of the Curve Shaper: Documents/Cetanu/Shapes/<name>.njoshape, one number per line
    juce::File getShapeFolder() const { return getRoot().getChildFile ("Shapes"); }
    std::vector<juce::String> listUserShapes() const;
    bool saveUserShape (const juce::String& name, const std::vector<float>& table);
    bool loadUserShape (const juce::String& name, std::vector<float>& out) const;
    bool deleteUserShape (const juce::String& name);
    void applySynthSound (int slot, const kf::SlotParams& sound);   // replaces the synth settings of a layer, keeps its level, FX and sample
    void waitForFactoryInstall() { if (factoryThread.joinable()) factoryThread.join(); }   // the factory files are written in the background
    juce::File getRoot() const;
    juce::File getPresetFolder() const;
    juce::File getSamplesFolder() const;

    // ---- Preset Bank: plain-text presets in nested folders, with favourites
    std::vector<njo::mgr::PresetRec> listPresets() const;
    juce::String savePreset (const juce::String& name, const juce::String& folder, const juce::String& prevId = {}); // returns the id or ""
    bool loadPreset (const juce::String& id);
    bool deletePreset (const juce::String& id);
    juce::String renamePreset (const juce::String& id, const juce::String& newName);
    bool movePreset (const juce::String& id, const juce::String& destFolder);
    void stepPreset (int direction);
    juce::String getCurrentPresetName() const { return currentPresetName; }
    juce::String getCurrentPresetId() const { return currentPresetId; }
    int missingSamplesInLastLoad() const { return lastMissing; }
    std::set<juce::String> getFavourites() const { return store.favLoad(); }
    bool toggleFavourite (const juce::String& key);   // "p:<preset id>" / "s:<vault id>"

    // ---- Sound Vault: audio files in nested folders, ids like "samples/Kicks/boom.wav"
    std::vector<njo::mgr::LibRec> listVault();
    juce::String importToVault (const juce::File& source, const juce::String& folder = {}); // returns the id or ""
    bool deleteVaultFile (const juce::String& id);
    juce::String renameVaultFile (const juce::String& id, const juce::String& newLabel);    // returns the new id or ""
    juce::String moveVaultFile (const juce::String& id, const juce::String& destFolderPath); // "samples/A"
    juce::File fileForVaultId (const juce::String& id) const;
    std::shared_ptr<const kf::SampleData> loadSampleData (const juce::File& file) const;
    std::shared_ptr<const kf::SampleData> getVaultSample (const juce::String& id);

    // ---- Sampler layers
    bool loadVaultFileIntoSlot (int slot, const juce::String& vaultName);
    // Convolution impulse response from the Sound Vault: layer -1 = the master rack, an empty name clears it; switches the effect to User IR
    bool setRackIr (int layer, int fxIndex, const juce::String& vaultName);
    // Filter Table effect: the table (frames * 256 values, empty = the built-in one), a vault file read as spectra or as plain curves, and a save into the vault
    bool setRackFilterTable (int layer, int fxIndex, const std::vector<float>& table, bool undoable = true);
    bool loadRackFilterTableFromVault (int layer, int fxIndex, const juce::String& vaultName, bool asSpectrum);
    juce::String saveRackFilterTableToVault (int layer, int fxIndex, const juce::String& label);
    // Wavetable source: load a vault file as the table of a layer (switches the layer to the Wavetable model);
    // an empty name goes back to the built-in table.
    bool setSlotWavetable (int slot, const juce::String& vaultName);
    // The table of a layer was edited: keep these frames (stored in the project, not yet a vault file)
    void setSlotWavetableFrames (int slot, const std::vector<std::vector<float>>& frames, bool checkpointFirst = true);
    // Write the table of a layer into the vault (Samples/Wavetables/User/<label>.wav) and point the layer at that file; returns its vault id
    juce::String saveSlotWavetableToVault (int slot, const juce::String& label);
    bool loadFileIntoSlot (int slot, const juce::File& file);    // imports to the vault first
    void clearSlot (int slot);
    bool setSlotSource (int slot, bool sample);                   // false = wanted a sample but the layer has none yet
    int nextSampleSlot() const;                                   // first free layer to receive a sample
    static constexpr int kSamplerCells = 8;
    juce::String getSamplerCell (int sampler, int cell) const { return samplerCells[(size_t) sampler][(size_t) cell]; }
    void setSamplerCell (int sampler, int cell, const juce::String& vaultName);
    std::atomic<float> outPeak { 0.0f };                          // for the UI meter

    // ---- rendering results (message thread)
    Rendered::Ptr getRendered() const { return latest; }
    bool writeKickWav (const juce::File& file, bool stereo = false) const;
    bool writeStemWavs (const juce::File& folder) const;
    juce::File makeTempDragFile() const;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    std::function<void()> onPatchChanged; // set by the editor, message thread

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    struct Voice
    {
        Rendered::Ptr kick;
        double pos = 0.0;
        double ratio = 1.0;
        float gain = 1.0f;
        bool active = false;
        bool releasing = false;
        float rel = 1.0f;
        uint64_t age = 0;
    };

    void handleAsyncUpdate() override;
    void parameterChanged (const juce::String& id, float newValue) override;
    void rerender();
    struct LiveTimer : juce::Timer { CetanuProcessor* owner = nullptr; void timerCallback() override { stopTimer(); owner->flushLive(); } };
    LiveTimer liveTimer;
    bool liveDirty = false, renderDirty = false, renderForced = false;
    juce::int64 lastLiveRender = 0;
    void pushPatchToParams();
    int resolveSamples (kf::KickPatch&);
    void rememberInSamplerCells (int slot, const juce::String& name);
    void startVoice (int note, float velocity);
    void notifyChanged();

    kf::KickPatch patch;
    juce::String currentPresetName { "Init" }, currentPresetId;
    juce::SpinLock auditionLock;
    std::shared_ptr<const kf::SampleData> auditionData;
    double auditionPos = 0.0;
    std::thread factoryThread;
    njo::mgr::Store store { juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Cetanu") };
    std::map<juce::String, double> durCache;
    int lastMissing = 0;
    mutable juce::AudioFormatManager formats;
    std::map<std::string, std::shared_ptr<const kf::SampleData>> sampleCache;
    std::array<std::array<juce::String, 8>, 2> samplerCells;
    uint32_t seedCounter = 1;
    std::vector<std::string> undoStack, redoStack;

    double sampleRate = 44100.0;
    static constexpr int kMaxBindings = 32;
    std::array<std::atomic<float>, kMaxBindings> paramValue;
    std::array<std::atomic<bool>, kMaxBindings> paramDirty;
    std::atomic<float> hostBpm { 0.0f };
    bool applyingToParams = false;

    // message thread owns `latest` and `retired`; audio thread reads `pending` under swapLock
    Rendered::Ptr latest;
    std::vector<Rendered::Ptr> retired;
    juce::SpinLock swapLock;
    Rendered::Ptr pending;
    Rendered::Ptr current; // audio thread

    std::array<Voice, 6> voices;
    uint64_t voiceCounter = 0;

    struct Binding
    {
        juce::String id;
        std::function<void (kf::KickPatch&, float)> set;
        std::function<float (const kf::KickPatch&)> get;
    };
    std::vector<Binding> bindings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CetanuProcessor)
};
