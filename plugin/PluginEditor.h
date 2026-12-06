#pragma once

#include "PluginProcessor.h"

#include <array>
#include <memory>

namespace kfui
{
using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

constexpr int rowH = 34, gap = 4;
constexpr int wActive = 26, wRole = 92, wVol = 92, wPitch = 92, wStretch = 92, wFin = 72, wFout = 72,
              wCurve = 82, wBtn = 26;
constexpr int rowW = wActive + wRole + wVol + wPitch + wStretch + wFin + wFout + wCurve + wBtn * 4 + gap * 11;

juce::Colour roleColour (kf::Role r);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
};

class WaveformView : public juce::Component
{
public:
    enum Mode { Parts = 1, Focus, Sum };
    void setData (KickForgeProcessor::Rendered::Ptr r, const kf::KickPatch& p);
    void setMode (Mode m) { mode = m; repaint(); }
    void paint (juce::Graphics&) override;

private:
    void drawTrace (juce::Graphics&, const std::vector<float>&, juce::Rectangle<float>, juce::Colour, float alpha, float thickness);
    KickForgeProcessor::Rendered::Ptr data;
    std::array<kf::Role, kf::kMaxSlots> roles {};
    Mode mode = Parts;
};

class SlotRow : public juce::Component
{
public:
    SlotRow (KickForgeProcessor&, int index);
    void refresh (const kf::SlotParams&);
    void resized() override;

private:
    void addBar (juce::Slider&, double lo, double hi, double step, const juce::String& suffix, double mid = 0.0);
    KickForgeProcessor& proc;
    int idx;
    juce::ToggleButton active;
    juce::ComboBox role, curve;
    juce::Slider vol, pitch, stretch, fin, fout;
    juce::TextButton dice { "R" }, lock { "L" }, mute { "M" }, solo { "S" };
    bool updating = false;
};

class DragSource : public juce::Component
{
public:
    explicit DragSource (KickForgeProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    KickForgeProcessor& proc;
    bool hover = false;
};
} // namespace kfui

class KickForgeEditor : public juce::AudioProcessorEditor,
                        public juce::DragAndDropContainer,
                        private juce::Timer
{
public:
    explicit KickForgeEditor (KickForgeProcessor&);
    ~KickForgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<kfui::SliderAtt> att;
    };

    void timerCallback() override;
    void refreshFromPatch();
    void addKnob (Knob&, const juce::String& name, const juce::String& paramId, const juce::String& suffix);
    void addToggle (juce::ToggleButton&, std::unique_ptr<kfui::ButtonAtt>&, const juce::String& text, const juce::String& paramId);
    void showPresetMenu();
    void exportKick();
    void exportStems();

    KickForgeProcessor& proc;
    kfui::LookAndFeel laf;

    // top bar
    juce::ComboBox styleBox, blendBox, viewBox;
    juce::TextButton randomBtn { "RANDOMIZE" }, undoBtn { "Undo" }, redoBtn { "Redo" }, presetBtn { "Presets" },
                     exportBtn { "Export WAV" }, stemsBtn { "Export parts" }, playBtn { "PLAY" };
    kfui::DragSource dragSource;
    Knob chaos, bpm, root;
    juce::ToggleButton hostSync, keyTrack, alignOn, phaseOn, cutBeat, autoGain, fxLock, distOn;
    std::unique_ptr<kfui::ButtonAtt> hostSyncAtt, keyTrackAtt, alignAtt, phaseAtt, cutAtt, autoAtt;

    kfui::WaveformView wave;
    juce::Label infoLabel;

    std::array<std::unique_ptr<kfui::SlotRow>, kf::kMaxSlots> rows;
    juce::Component slotPanel;
    juce::Viewport viewport;

    // FX
    juce::ComboBox distMode;
    std::unique_ptr<kfui::ComboAtt> distModeAtt;
    Knob distDrive, distMix, eqLow, eqMid, eqHigh, trans, shaper, boost, clipDrive, ceiling, out;
    juce::TextButton fxDice { "Randomize FX" };

    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    bool playing = false;
    bool refreshing = false;
    juce::Rectangle<int> fxArea, slotsHeaderArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickForgeEditor)
};
