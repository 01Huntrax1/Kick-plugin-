#pragma once

#include "PluginProcessor.h"
#include "njo/NjoTheme.h"

#include <array>
#include <memory>

namespace kfui
{
using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

// ----------------------------------------------------------------- theme ----
// The look comes from njohrr's native UI (njo/NjoTheme): steel panels, red glow, textured plates.
namespace theme
{
using njo::theme::bg;
using njo::theme::panel;
using njo::theme::panel2;
using njo::theme::steel;
using njo::theme::ink;
using njo::theme::dim;
using njo::theme::line;
using njo::theme::red;
using njo::theme::orange;
using njo::theme::paintInset;
using njo::theme::mono;
inline const juce::Colour deepRed { 0xff7a100c };

inline juce::Font condensed (float height, bool bold = true) { return njo::theme::font (height, bold); }
inline juce::Font logo (float height) { return njo::theme::impact (height); }
void paintCard (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
} // namespace theme

constexpr int rowH = 34, gap = 4;
constexpr int wActive = 26, wRole = 92, wVol = 92, wPitch = 92, wStretch = 92, wFin = 72, wFout = 72,
              wCurve = 82, wBtn = 26, wSrc = 74;
constexpr int rowW = wActive + wRole + wVol + wPitch + wStretch + wFin + wFout + wCurve + wSrc + wBtn * 4 + gap * 12;

juce::Colour roleColour (kf::Role r);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return theme::condensed (12.0f); }
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return theme::condensed (13.0f); }
    juce::Font getPopupMenuFont() override { return theme::condensed (14.0f); }
    juce::Font getLabelFont (juce::Label&) override { return theme::condensed (12.0f, false); }
};

class WaveformView : public juce::Component
{
public:
    enum Mode { Parts = 1, Focus, Sum };
    void setData (KickForgeProcessor::Rendered::Ptr r, const kf::KickPatch& p);
    void setMode (Mode m) { mode = m; repaint(); }
    void paint (juce::Graphics&) override;

private:
    void drawTrace (juce::Graphics&, const std::vector<float>&, juce::Rectangle<float>, juce::Colour, float alpha);
    KickForgeProcessor::Rendered::Ptr data;
    std::array<kf::Role, kf::kMaxSlots> roles {};
    Mode mode = Parts;
};

class Meter : public juce::Component
{
public:
    void setLevel (float peak);
    void paint (juce::Graphics&) override;
private:
    float level = 0.0f;
};

// one row of the layer list; accepts audio files dropped on it
class SlotRow : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    SlotRow (KickForgeProcessor&, int index, std::function<void (int)> openVault, std::function<void (int)> openSampler);
    void refresh (const kf::SlotParams&);
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void paintOverChildren (juce::Graphics&) override;

private:
    void addBar (juce::Slider&, double lo, double hi, double step, const juce::String& suffix, double mid = 0.0);
    KickForgeProcessor& proc;
    int idx;
    std::function<void (int)> openVault, openSampler;
    juce::ToggleButton active;
    juce::ComboBox role, curve, source;
    juce::Slider vol, pitch, stretch, fin, fout;
    juce::TextButton dice { "R" }, lock { "L" }, mute { "M" }, solo { "S" };
    bool updating = false, dropHover = false;
};

// Sample page card (edits the chosen layer's sample source): drop zone with waveform, 8 memory cells, level/pitch/stretch/fade
class SamplerPanel : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    SamplerPanel (KickForgeProcessor&, std::function<void (int)> openVault);
    void setSlot (int s) { slot = juce::jlimit (0, kf::kMaxSlots - 1, s); refresh(); }
    int getSlot() const { return slot; }
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }

private:
    int markerAt (juce::Point<int>) const;   // 1 = start, 2 = end, 0 = none
    struct Cell : public juce::TextButton
    {
        std::function<void (bool)> onPress;
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (getLocalBounds().contains (e.getPosition()) && onPress) onPress (e.mods.isPopupMenu());
        }
    };
    struct Knob { juce::Slider s; juce::Label l; };
    void addKnob (Knob&, const juce::String& name, double lo, double hi, double step, const juce::String& suffix,
                  std::function<void (kf::SlotParams&, float)> set, double mid = 0.0);

    KickForgeProcessor& proc;
    int slot = 0;
    juce::ComboBox layerBox, sourceBox;
    std::function<void (int)> openVault;
    juce::TextButton vaultBtn { "VAULT" }, muteBtn { "M" }, soloBtn { "S" }, lockBtn { "L" };
    juce::ComboBox role, curve;
    std::array<Cell, KickForgeProcessor::kSamplerCells> cells;
    std::array<Knob, 5> knobs;
    juce::Rectangle<int> zone, clearRect;
    int dragMarker = 0;
    bool dropHover = false, updating = false, moved = false;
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

// Preset Bank and Sound Vault: real folders in Documents/KickForge with nested sub-folders and favourites
class ManagerOverlay : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::ListBoxModel
{
public:
    enum Kind { Bank, Vault };
    ManagerOverlay (KickForgeProcessor&, Kind, int targetSlot, std::function<void()> onClose);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return kind == Vault; }
    void filesDropped (const juce::StringArray&, int, int) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Row
    {
        bool isFolder = false;
        juce::String id;       // preset id / vault id / folder path ("presets/A", "samples/A")
        juce::String label;
        juce::String folder;   // relative folder of an item ("" = root)
        int depth = 0;
        bool fav = false;
        double dur = 0;
        juce::int64 size = 0;
    };

    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override { updatePreview(); repaint(); }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    const Row* selected() const;
    juce::String area() const { return kind == Bank ? "presets" : "samples"; }
    juce::String currentFolderPath() const;   // "presets/A" for the selected item or folder, else the area itself
    void rescan();
    void loadRow (const Row&, int slot);
    void updatePreview();
    void setStatus (const juce::String&);
    void prompt (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done);
    void confirm (const juce::String& title, const juce::String& message, std::function<void()> yes);
    void moveMenu();
    void addButton (const juce::String& text, std::function<void()> fn);

    KickForgeProcessor& proc;
    Kind kind;
    int targetSlot; // -1 = no target: offer LOAD TO LAYER...
    std::function<void()> onClose;
    std::vector<Row> rows;
    juce::ListBox list;
    juce::TextEditor search;
    juce::ToggleButton favOnly;
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    juce::TextButton closeBtn { juce::String::charToString (0x00d7) };
    juce::Label status;
    juce::Rectangle<int> panelRect, previewRect;
    std::shared_ptr<const kf::SampleData> preview;
    std::unique_ptr<juce::FileChooser> chooser;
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

    // used by the screenshot test
    void showPageForTest (int pg) { showPage (pg); }
    void openOverlayForTest (int kind) { openOverlay (kind == 0 ? kfui::ManagerOverlay::Bank : kfui::ManagerOverlay::Vault, -1); }

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<kfui::SliderAtt> att;
    };

    void timerCallback() override;
    void refreshFromPatch();
    void showPage (int page);
    void addKnob (Knob&, const juce::String& name, const juce::String& paramId, juce::Component& parent);
    void addToggle (juce::ToggleButton&, std::unique_ptr<kfui::ButtonAtt>&, const juce::String& text,
                    const juce::String& paramId, juce::Component& parent);
    void openOverlay (kfui::ManagerOverlay::Kind, int targetSlot);
    void closeOverlay();
    void savePreset();
    void exportKick();
    void exportStems();

    KickForgeProcessor& proc;
    kfui::LookAndFeel laf;

    // header
    juce::TextButton tabs[3];
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetName, saveBtn { "SAVE" }, bankBtn { "BANK" }, vaultBtn { "VAULT" };
    kfui::Meter meter;

    // control strip
    juce::ComboBox styleBox, viewBox;
    juce::TextButton randomBtn { "RANDOMIZE" }, undoBtn { "UNDO" }, redoBtn { "REDO" },
                     exportBtn { "EXPORT WAV" }, stemsBtn { "EXPORT PARTS" }, playBtn { "PLAY" };
    kfui::DragSource dragSource;
    Knob chaos, bpm, root;
    juce::ToggleButton hostSync, keyTrack;
    std::unique_ptr<kfui::ButtonAtt> hostSyncAtt, keyTrackAtt;
    juce::Label infoLabel;

    // pages
    juce::Component soundPage, samplerPage, fxPage;
    int page = 0;

    // sound page
    kfui::WaveformView wave;
    std::array<std::unique_ptr<kfui::SlotRow>, kf::kMaxSlots> rows;
    juce::Component slotPanel;
    juce::Viewport viewport;
    juce::ComboBox blendBox;
    juce::ToggleButton alignOn, phaseOn, cutBeat, autoGain, stretchCrunch;
    std::unique_ptr<kfui::ButtonAtt> alignAtt, phaseAtt, cutAtt, autoAtt;
    Knob out;
    juce::Label analysis;
    juce::Rectangle<int> slotsHeaderArea, kickCard, analysisCard;

    // sampler page
    std::unique_ptr<kfui::SamplerPanel> sampler;

    // fx page
    juce::ComboBox distMode;
    std::unique_ptr<kfui::ComboAtt> distModeAtt;
    Knob distDrive, distMix, eqLow, eqMid, eqHigh, trans, shaper, boost, clipDrive, ceiling;
    juce::ToggleButton distOn, fxLock;
    juce::TextButton fxDice { "RANDOMIZE FX" };
    juce::Rectangle<int> cardDist, cardEq, cardDyn, cardFin, cardChain;

    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<kfui::ManagerOverlay> overlay;
    bool playing = false;
    bool refreshing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickForgeEditor)
};
