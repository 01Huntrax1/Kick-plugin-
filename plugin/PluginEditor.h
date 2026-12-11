#pragma once

#include "PluginProcessor.h"
#include "FxViews.h"
#include "ModViews.h"
#include "WtView.h"
#include "WtEditor.h"
#include "FtEditor.h"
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
constexpr int wActive = 26, wRole = 78, wVol = 78, wPitch = 78, wStretch = 78, wFin = 64, wFout = 64, wLen = 64,
              wCurve = 82, wBtn = 26, wSrc = 74, wFx = 34;
constexpr int rowW = wActive + wRole + wVol + wPitch + wStretch + wFin + wFout + wLen + wCurve + wSrc + wFx + wBtn * 4 + gap * 14;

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
    void setData (CetanuProcessor::Rendered::Ptr r, const kf::KickPatch& p);
    void setMode (Mode m) { mode = m; repaint(); }
    void paint (juce::Graphics&) override;

private:
    void drawTrace (juce::Graphics&, const std::vector<float>&, juce::Rectangle<float>, juce::Colour, float alpha);
    CetanuProcessor::Rendered::Ptr data;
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
    SlotRow (CetanuProcessor&, int index, std::function<void (int)> openVault, std::function<void (int)> openSampler,
            std::function<void (int)> openRack);
    void refresh (const kf::SlotParams&);
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void paintOverChildren (juce::Graphics&) override;

private:
    void addBar (juce::Slider&, double lo, double hi, double step, const juce::String& suffix, double mid = 0.0);
    CetanuProcessor& proc;
    int idx;
    std::function<void (int)> openVault, openSampler, openRack;
    juce::ToggleButton active;
    juce::ComboBox role, curve, source;
    juce::Slider vol, pitch, stretch, fin, fout, len;
    juce::TextButton fx { "FX" }, dice { "R" }, lock { "L" }, mute { "M" }, solo { "S" };
    bool updating = false, dropHover = false;
};

// Sample page card (edits the chosen layer's sample source): drop zone with waveform, 8 memory cells, level/pitch/stretch/fade
// Multi-stage envelope editor of a sample layer (amplitude or pitch over time), after njohrr's MSEG:
// drag a node, drag the diamond on a segment for its curve, click empty space to add a node, double click a node to delete it.
class MsegEditor : public juce::Component
{
public:
    explicit MsegEditor (CetanuProcessor&);
    void setSlot (int s) { slot = s; refresh(); }
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    const kf::Mseg& mseg() const;
    float viewMs() const;                       // the time axis
    juce::Rectangle<float> graph() const;
    juce::Point<float> nodePos (int i) const;
    juce::Point<float> diamondPos (int i) const;   // middle of the segment before node i
    int hitNode (juce::Point<float>) const;
    int hitDiamond (juce::Point<float>) const;
    void edit (std::function<void (kf::Mseg&)> fn, bool undoable);
    juce::String levelText (float level) const;

    CetanuProcessor& proc;
    int slot = 0;
    int which = 0;                              // 0 amplitude, 1 pitch
    bool updating = false;
    int dragNode = -1, dragDiamond = -1;
    float dragStartCurve = 0.0f; float dragStartY = 0.0f;
    juce::Point<float> hover { -1, -1 };
    juce::TextButton ampTab { "AMP" }, pitchTab { "PITCH" }, onBtn { "ON" }, resetBtn { "RESET" };
};

class SamplerPanel : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    SamplerPanel (CetanuProcessor&, std::function<void (int)> openVault);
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

    CetanuProcessor& proc;
    int slot = 0;
    juce::ComboBox layerBox, sourceBox;
    std::function<void (int)> openVault;
    juce::TextButton vaultBtn { "VAULT" }, muteBtn { "M" }, soloBtn { "S" }, lockBtn { "L" };
    juce::ComboBox role, curve;
    std::array<Cell, CetanuProcessor::kSamplerCells> cells;
    std::array<Knob, 5> knobs;
    MsegEditor mseg;
    juce::Rectangle<int> zone, clearRect;
    int dragMarker = 0;
    bool dropHover = false, updating = false, moved = false;
};

// FX page for one layer: the list of its effects (like the njohrr rack) and the page of the selected effect
class RackPanel : public juce::Component, private juce::Timer
{
public:
    explicit RackPanel (CetanuProcessor&);
    void setLayer (int slot) { layer = juce::jlimit (-1, kf::kMaxSlots - 1, slot);   // -1 = the master rack
        sel = 0; refresh(); }
    int getLayer() const { return layer; }
    std::function<void (std::function<bool (const juce::String&)>)> openIrVault;   // asks the editor to show the Sound Vault; the callback gets the picked file
    std::function<void (int layer, int env)> openMod;                               // a chip of the mod strip was clicked
    std::function<void (int layer, int fx)> openFtEditor;                           // Filter Table: open the table editor
    std::function<void (bool asSpectrum, std::function<bool (const juce::String&)>)> openFtVault;   // Filter Table: pick a table file from the Sound Vault
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Knob { ModSlider s; juce::Label l; };
    const kf::Rack& rack() const { return layer < 0 ? proc.getPatch().masterRack : proc.getPatch().slots[(size_t) layer].rack; }
    juce::Rectangle<int> rowRect (int i) const;
    void addKnob (Knob&, std::function<void (kf::FxSlot&, float)> set, double lo, double hi, double step);
    void wireMod (Knob&, int param);                 // makes a knob accept envelopes (param: 0..5, kModParamMix, kModParamTrim)
    void showAddMenu();
    void edit (std::function<void (kf::Rack&)> fn, bool undoable = true);
    juce::Component* customPage (int type);          // the graphical page of an effect, nullptr for the plain knob pages
    void computeSignals();                           // what enters / leaves the selected effect, for the graphs
    void timerCallback() override;                   // recomputes the graph signals at most ~20 times a second while you drag

    CetanuProcessor& proc;
    kfui::FxContext ctx;
    std::unique_ptr<kfui::EqPanel> eqPanel;
    std::unique_ptr<kfui::MultibandPanel> mbPanel;
    std::unique_ptr<kfui::ShaperPanel> shaperPanel;
    std::unique_ptr<kfui::GraphPanel> filtersPanel, transientPanel, finisherPanel;
    std::unique_ptr<kfui::ScopePanel> scopePanel;
    int layer = 0, sel = 0;
    int shownType = -1;
    int lastSignalType = -1, lastSignalSel = -1, lastSignalLayer = -2;
    bool updating = false;
    juce::Rectangle<int> listCard, pageCard;
    juce::TextButton addBtn { "+ ADD FX" }, diceBtn { "RANDOMIZE FX" }, clearBtn { "CLEAR" };
    juce::ComboBox modeBox;
    juce::TextButton irBtn { "IR VAULT..." }, irClearBtn { "CLEAR IR" };
    juce::Label irLabel;
    juce::TextButton ftEditBtn { "EDIT TABLE..." }, ftFileBtn { "TABLE FILE..." };
    juce::Label ftLabel;
    std::array<Knob, kf::kFxParams> knobs;
    Knob mixKnob, trimKnob;
    ModStrip modStrip;
};

// The SYNTH page: browser of synth sounds (factory + your own) on the left, the synth settings of the chosen layer on the right.
class SynthPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit SynthPanel (CetanuProcessor&);
    ~SynthPanel() override;
    void setSlot (int s) { slot = juce::jlimit (0, kf::kMaxSlots - 1, s); refresh(); }
    void refresh();                                  // after the patch changed
    void rebuild();                                  // after the list of sounds changed
    void paint (juce::Graphics&) override;
    void resized() override;
    void selectForTest (int row) { list.selectRow (row); }
    std::function<void (int layer, int env)> openMod;
    std::function<void (std::function<bool (const juce::String&)>)> openVaultPick;   // asks the editor to show the Sound Vault (tables folder); the callback gets the picked file
    std::function<void (int layer)> openWtEditor;

private:
    struct Item { juce::String category, name; bool user = false; int factoryIndex = -1; };
    struct Knob { ModSlider s; juce::Label l; };
    int getNumRows() override { return (int) view.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override;
    void timerCallback() override { stopTimer(); proc.keyboardState.noteOff (1, previewNote, 0.0f); }
    void addKnob (Knob&, const juce::String& name, double lo, double hi, double step, const juce::String& suffix,
                  std::function<void (kf::SlotParams&, float)> set, double mid = 0.0);
    void audition();
    void wireMod (Knob&, int target);

    CetanuProcessor& proc;
    int slot = 0, previewNote = 60;
    bool updating = false, applying = false;
    std::vector<Item> items;
    std::vector<int> view;                           // indices into items after the category / search filter
    juce::ComboBox catBox, layerBox, sourceBox, modelBox;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton saveBtn { "SAVE LAYER AS..." }, deleteBtn { "DELETE" }, rollBtn { "ROLL LAYER" };
    juce::ToggleButton autoPlay;
    std::array<Knob, 12> knobs;
    ModStrip modStrip;
    // wavetable section (visible while the layer uses the Wavetable model)
    std::array<Knob, 8> wtKnobs;                     // TABLE POS, WARP 1-3 amounts, TONE, UNISON, DETUNE, BLEND
    juce::ComboBox wtMorph, wtWarp[3], wtFrame;
    juce::TextButton wtVaultBtn { "TABLE FROM VAULT..." }, wtEditBtn { "EDIT TABLE..." }, wtSaveBtn { "SAVE TO VAULT..." };
    juce::Label wtNameLabel;
    WtPreview wtPreview;
    bool wtShown() const;
    juce::Rectangle<int> listCard, editCard;
    std::unique_ptr<juce::AlertWindow> prompt;
};

class DragSource : public juce::Component
{
public:
    explicit DragSource (CetanuProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    CetanuProcessor& proc;
    bool hover = false;
};

// Preset Bank and Sound Vault: real folders in Documents/Cetanu with nested sub-folders and favourites
class ManagerOverlay : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::ListBoxModel
{
public:
    enum Kind { Bank, Vault };
    ManagerOverlay (CetanuProcessor&, Kind, int targetSlot, std::function<void()> onClose);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return kind == Vault; }
    void filesDropped (const juce::StringArray&, int, int) override;
    bool keyPressed (const juce::KeyPress&) override;
    void showFolderForTest (const juce::String& rel) { enterFolder (rel); }
    void toggleBranchForTest (const juce::String& rel, bool open) { toggleFolder (rel, open, true); rescan(); }
    int treeRowsForTest() const { return (int) treeRows.size(); }
    // when set, picking a file calls this (returns true when it took the file) instead of loading the file into a layer
    std::function<bool (const juce::String&)> pick;
    ~ManagerOverlay() override;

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
    juce::String currentFolderPath() const;   // "presets/A": the selected folder / the folder of the selected item, else the folder being viewed
    void enterFolder (const juce::String& rel);   // explorer navigation ("" = the area itself)
    bool isFactory (const juce::String& pathOrId) const;   // inside a Factory folder: read only (except delete)
    bool refuseFactory (const juce::String& pathOrId);     // says so in the status line and returns true
    void rescan();
    void loadRow (const Row&, int slot);
    void updatePreview();
    void setStatus (const juce::String&);
    void prompt (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done);
    void confirm (const juce::String& title, const juce::String& message, std::function<void()> yes);
    void moveMenu();
    void addButton (const juce::String& text, std::function<void()> fn);

    CetanuProcessor& proc;
    Kind kind;
    int targetSlot; // -1 = no target: offer LOAD TO LAYER...
    std::function<void()> onClose;
    std::vector<Row> rows;
    juce::String curFolder;                 // folder being viewed, relative to the area ("" = root)
    bool flat = false;                      // searching / favourites: every match from every folder
    juce::Rectangle<int> pathRect;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> pathHits;
    juce::TextButton upBtn { juce::String::charToString (0x2191) };

    // left pane: the folder tree (like the Windows explorer), ▸ / ▾ opens and closes the sub folders
    struct TreeRow { juce::String rel, label; int depth = 0; bool hasKids = false, open = false; };
    struct TreeModel : juce::ListBoxModel
    {
        explicit TreeModel (ManagerOverlay& o) : owner (o) {}
        int getNumRows() override { return (int) owner.treeRows.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        ManagerOverlay& owner;
    };
    void rebuildTree (const std::vector<juce::String>& folders);
    void toggleFolder (const juce::String& rel, bool open, bool wholeBranch);
    std::vector<TreeRow> treeRows;
    std::set<juce::String> expanded;
    TreeModel treeModel { *this };
    juce::ListBox treeList;
    juce::Rectangle<int> headerRect;
    juce::TextButton playBtn { juce::String::charToString (0x25b6) }, stopBtn { juce::String::charToString (0x25a0) };
    juce::ToggleButton autoPlay;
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

class CetanuEditor : public juce::AudioProcessorEditor,
                        public juce::DragAndDropContainer,
                        private juce::Timer
{
public:
    explicit CetanuEditor (CetanuProcessor&);
    ~CetanuEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // used by the screenshot test
    void showPageForTest (int pg) { showPage (pg); }
    void overlayFolderForTest (const juce::String& rel) { if (overlay != nullptr) overlay->showFolderForTest (rel); }
    void overlayBranchForTest (const juce::String& rel, bool open) { if (overlay != nullptr) overlay->toggleBranchForTest (rel, open); }
    int overlayTreeRowsForTest() const { return overlay != nullptr ? overlay->treeRowsForTest() : 0; }
    void synthSelectForTest (int row) { synthPanel->selectForTest (row); }
    void openWtEditorForTest (int slot) { openWtEditor (slot); }
    void openFtEditorForTest (int layer, int fx) { openFtEditor (layer, fx); }
    void closeEditorsForTest() { wtEditor.setVisible (false); ftEditor.setVisible (false); }
    void samplerSlotForTest (int slot) { sampler->setSlot (slot); }
    void showRackForTest (int item) { rackBox.setSelectedId (item + 1, juce::sendNotificationSync); }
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
    void showRack (int item);                     // 0 = master chain, 1.. = layer
    void addKnob (Knob&, const juce::String& name, const juce::String& paramId, juce::Component& parent);
    void addToggle (juce::ToggleButton&, std::unique_ptr<kfui::ButtonAtt>&, const juce::String& text,
                    const juce::String& paramId, juce::Component& parent);
    void openWtEditor (int slot);
    void openFtEditor (int layer, int fx);
    void openOverlay (kfui::ManagerOverlay::Kind, int targetSlot, std::function<bool (const juce::String&)> pick = nullptr);
    void closeOverlay();
    void savePreset();
    void exportKick();
    void exportStems();

    CetanuProcessor& proc;
    kfui::LookAndFeel laf;

    // header
    juce::TextButton tabs[5];
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetName, saveBtn { "SAVE" }, bankBtn { "BANK" }, vaultBtn { "VAULT" };
    kfui::Meter meter;

    // control strip
    juce::ComboBox styleBox, viewBox;
    juce::TextButton randomBtn { "RANDOMIZE" }, undoBtn { "UNDO" }, redoBtn { "REDO" },
                     exportBtn { "EXPORT WAV" }, stemsBtn { "EXPORT PARTS" }, playBtn { "PLAY" };
    kfui::DragSource dragSource;
    Knob chaos, bpm, root;
    juce::ToggleButton manualRender;
    std::unique_ptr<kfui::ButtonAtt> manualRenderAtt;
    juce::TextButton renderBtn { "RENDER" };
    juce::ToggleButton hostSync, keyTrack;
    std::unique_ptr<kfui::ButtonAtt> hostSyncAtt, keyTrackAtt;
    juce::Label infoLabel;

    // pages
    juce::Component soundPage, samplerPage, fxPage, synthPage, modPage;
    std::unique_ptr<kfui::SynthPanel> synthPanel;
    std::unique_ptr<kfui::ModPanel> modPanel;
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
    juce::ComboBox rackBox;                       // Master / Layer n
    std::unique_ptr<kfui::RackPanel> rackPanel;
    juce::Component masterFx;                     // the master chain controls below
    juce::ComboBox distMode;
    std::unique_ptr<kfui::ComboAtt> distModeAtt;
    Knob distDrive, distMix, eqLow, eqMid, eqHigh, trans, shaper, boost, clipDrive, ceiling;
    juce::ToggleButton distOn, fxLock;
    juce::TextButton fxDice { "RANDOMIZE FX" };
    juce::Rectangle<int> cardDist, cardEq, cardDyn, cardFin, cardChain;

    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<kfui::ManagerOverlay> overlay;
    kfui::WtEditor wtEditor;
    int wtEditorSlot = 0;
    kfui::FtEditor ftEditor;
    int ftLayer = 0, ftFx = 0;
    bool playing = false;
    bool refreshing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CetanuEditor)
};
