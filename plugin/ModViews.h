// Cetanu: the modulation user interface. Ten node envelopes per layer; a source chip is dragged onto a knob (effects and synth) and
// the knob shows the amount as a coloured ring. The MOD page holds the node editor and the list of everything that is assigned.
#pragma once
#include <functional>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace kfui
{
juce::Colour modColour (int src);                 // each envelope has its own colour

// A knob that accepts envelopes dropped on it and draws the amounts that are assigned to it as rings around it. Right click: amounts, remove.
class ModSlider : public juce::Slider, public juce::DragAndDropTarget
{
public:
    std::function<bool()> canAssign;                                 // false: nothing is accepted (master rack, sample layers)
    std::function<std::vector<kf::ModAssign>()> assigns;             // what is assigned to this knob now
    std::function<void (int src, float amount)> assign;              // add an envelope or change its amount
    std::function<void (int src)> unassign;
    std::function<void (int src)> showEnvelope;                      // double click on a ring chip... (optional)
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;

private:
    bool dropHover = false;
};

// Ten chips (1..10). Drag one onto a knob to assign it, click one to open it on the MOD page.
class ModStrip : public juce::Component
{
public:
    std::function<bool (int)> isUsed;                 // draws a dot on chips that have an assignment
    std::function<void (int)> onSelect;
    int selected = -1;                                // highlighted chip
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> chip (int i) const;
    int chipAt (juce::Point<float>) const;
    int pressed = -1;
    bool dragging = false;
};

// The node editor of one envelope of one layer. Drag a node, drag the diamond of a segment for its curve, click empty space to add a node,
// double click a node to remove it.
class ModEnvEditor : public juce::Component
{
public:
    explicit ModEnvEditor (CetanuProcessor&);
    void setTarget (int slot, int env) { layer = slot; src = env; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragNode = dragDiamond = -1; repaint(); }
    void mouseMove (const juce::MouseEvent& e) override { hover = e.position; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    // tools (also used by the buttons of the panel)
    static int numShapes();
    static const char* shapeName (int);
    void applyShape (int);
    void stretch (float factor);            // scales all times
    void copyEnv();
    void pasteEnv();
    bool hasClipboard() const;
    void showMenu (juce::Point<float> at);
    bool snap = true;                       // times and levels jump to a grid (hold Alt to move freely)

private:
    float snapTime (float ms, bool alt) const;
    float snapLevel (float lv, bool alt) const;
    const kf::ModEnv& env() const { return proc.getPatch().slots[(size_t) layer].mod.env[(size_t) src]; }
    float viewMs() const;
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().reduced (8.0f, 10.0f); }
    juce::Point<float> nodePos (int i) const;
    juce::Point<float> diamondPos (int i) const;
    int hitNode (juce::Point<float>) const;
    int hitDiamond (juce::Point<float>) const;
    void edit (std::function<void (kf::ModEnv&)> fn, bool undoable);

    CetanuProcessor& proc;
    int layer = 0, src = 0;
    int dragNode = -1, dragDiamond = -1;
    float dragStartCurve = 0.0f, dragStartY = 0.0f;
    juce::Point<float> grabOff;                    // where the pointer grabbed the node / diamond, so it does not jump
    juce::Point<float> hover { -1, -1 };
};

// What a modulation target is called ("FX 2 Filters  -  CUTOFF", "SYNTH  -  DRIVE")
juce::String modTargetName (const kf::SlotParams&, bool synth, int fxIndex, int param);

// The MOD page: layer, envelope chips, node editor, loop / reset, and the list of assignments of the layer
class ModPanel : public juce::Component
{
public:
    explicit ModPanel (CetanuProcessor&);
    void setLayer (int slot);
    void selectEnv (int env);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    ModStrip& getStrip() { return strip; }

private:
    struct Row : public juce::Component
    {
        Row (ModPanel&, int src, bool synth, int fxIndex, int param, float amount);
        void paint (juce::Graphics&) override;
        void resized() override;
        ModPanel& owner;
        int src, fxIndex, param;
        bool synth;
        juce::Slider amount;
        juce::TextButton remove { juce::String::charToString (0x00d7) };
        bool updating = false;
    };
    void rebuildRows();
    void editBank (std::function<void (kf::SlotParams&)> fn, bool undoable = true);

    CetanuProcessor& proc;
    int layer = 0, env = 0;
    juce::ComboBox layerBox;
    ModStrip strip;
    ModEnvEditor editor;
    juce::ToggleButton loopBtn, snapBtn, modOnBtn;
    juce::ComboBox qualityBox;
    juce::TextButton resetBtn { "RESET" }, clearBtn { "CLEAR ASSIGNMENTS" };
    juce::TextButton shapesBtn { "SHAPES" }, copyBtn { "COPY" }, pasteBtn { "PASTE" }, slowBtn { "x 2" }, fastBtn { "/ 2" }, playBtn { "PLAY" };
    int previewNote = -1;
    juce::Viewport view;
    juce::Component holder;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Rectangle<int> editorCard, listCard;
    bool updating = false;
};
} // namespace kfui
