#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "KickCore.h"

#include <atomic>
#include <functional>
#include <vector>

class KickForgeProcessor : public juce::AudioProcessor,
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

    KickForgeProcessor();
    ~KickForgeProcessor() override;

    // ---- juce::AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "KickForge"; }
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
    void randomizeAll();
    void randomizeSlot (int slot);
    void randomizeFxOnly();
    void setStyle (int styleIndex, bool loadStartingPreset);
    void checkpoint(); // call once at the start of a drag / gesture to make it one undo step
    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }

    // ---- user presets (stored as text files)
    juce::File getPresetFolder() const;
    juce::StringArray listUserPresets() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);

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
    void pushPatchToParams();
    void startVoice (int note, float velocity);
    void notifyChanged();

    kf::KickPatch patch;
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickForgeProcessor)
};
