// Cetanu: the pages of the graphical effects (Equalizer, Filters, Transient Shaper, Curve Shaper, Finisher, Multiband).
// Each view works on the selected effect of a rack through a small context, so it does not care whether the rack
// belongs to a layer or to the master.
#pragma once
#include <array>
#include <functional>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "../core/KickFxExtra.h"

namespace kfui
{
struct FxContext
{
    explicit FxContext (CetanuProcessor& p) : proc (p) {}
    CetanuProcessor& proc;
    std::function<const kf::FxSlot*()> slot;                                           // the selected effect, nullptr when none
    std::function<void (std::function<void (kf::FxSlot&)>, bool)> edit;                // change it (second argument: undoable)
    std::function<void()> checkpoint;                                                  // remember the patch for undo before a drag
    std::vector<float> in, out, mid;                                                   // what goes in, what comes out, and (Finisher) the signal before the clipper
    double sr = 44100.0;
};

// Equalizer: up to 24 bands of 25 types as nodes on the frequency response (with the spectrum behind it), the controls of the chosen
// band below (type, frequency, gain, Q, harmonics, falloff, odd / even), band chips, presets
class EqPanel : public juce::Component
{
public:
    explicit EqPanel (FxContext&);
    void refresh();            // cheap: controls and response curves
    void signalsChanged();     // the in / out signal changed: recompute the spectrum
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { if (hot != -1) { hot = -1; repaint(); } }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    float xOf (double hz) const;
    double hzOf (float x) const;
    float yOf (double db) const;
    double dbOf (float y) const;
    juce::Point<float> nodeOf (int b) const;
    int hit (juce::Point<float>) const;
    int chipAt (juce::Point<int>) const;
    juce::Rectangle<int> chipRect (int slot) const;
    void setBand (int b, int k, float v, bool undoable);
    float get (int b, int k) const;
    bool used (int b) const { return get (b, 0) != 0.0f; }
    bool on (int b) const { return get (b, 0) > 0.5f; }
    int firstFree() const;
    void addBand (int type, double hz, double db);
    void bandMenu (int b);
    void typeMenu();
    void presetMenu();
    void addMenu();

    FxContext& c;
    int sel = 0, drag = -1, hot = -1;
    bool updating = false;
    std::vector<float> spec, curve, bandCurve;
    juce::Rectangle<int> graph, chipRow;
    juce::TextButton typeBtn, hsetBtn, onBtn { "ON" }, delBtn { "DELETE" }, addBtn { "+ BAND" }, presetBtn { "PRESETS" };
    juce::Slider freq, gain, q, harm, fall;
};

// Multiband: spectrum with two crossovers, three bands with gain / up / down
class MultibandPanel : public juce::Component
{
public:
    explicit MultibandPanel (FxContext&);
    void refresh();
    void signalsChanged();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }

private:
    struct Knob { juce::Slider s; juce::Label l; };
    float xOf (float hz) const;
    float hzOf (float x) const;
    void setData (int i, float v, bool undoable);

    FxContext& c;
    int drag = -1;
    bool updating = false;
    std::vector<float> specIn, specOut;
    juce::Rectangle<int> graph;
    juce::TextButton linear { "LINEAR PHASE" };
    std::array<Knob, 9> knobs;
};

// Curve Shaper: the volume curve of the kick as points with bendable lines, or start from a preset or one of your own shapes
class ShaperPanel : public juce::Component
{
public:
    explicit ShaperPanel (FxContext&);
    void refresh();
    void signalsChanged() { repaint(); }
    void rebuildShapes();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragNode = dragSeg = -1; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct Shape { juce::String name; bool user = false; std::vector<float> table; };
    using Nodes = std::vector<kf::fxextra::CurveNode>;
    Nodes nodes() const;
    void setNodes (const Nodes&);
    void modify (std::function<void (Nodes&)>);        // flip / reverse / straighten all points
    int hitNode (juce::Point<int>, const Nodes&) const;
    int hitSegment (juce::Point<int>, const Nodes&) const;
    juce::Point<float> toPixel (float x, float y) const;
    juce::Rectangle<int> thumb (int i) const;

    FxContext& c;
    juce::Rectangle<int> graph, shapes;
    juce::Point<int> hover { -1, -1 };
    int dragNode = -1, dragSeg = -1, selNode = -1;
    std::vector<Shape> list;
    juce::TextButton saveBtn { "SAVE SHAPE" }, resetBtn { "RESET" }, straightBtn { "STRAIGHT" }, flipBtn { "FLIP" }, revBtn { "REVERSE" };
};

// the small signal displays: Filters (response, drag to move cutoff and resonance), Transient Shaper (waveform before / after),
// Finisher (what the clipper cuts off)
class GraphPanel : public juce::Component
{
public:
    enum Kind { Filters, Transient, Finisher };
    GraphPanel (FxContext&, Kind);
    void setKind (Kind k) { kind = k; refresh(); }
    Kind getKind() const { return kind; }
    void refresh();
    void signalsChanged() { repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { if (kind == Filters) { c.checkpoint(); mouseDrag (e); } }
    void mouseDrag (const juce::MouseEvent&) override;

private:
    FxContext& c;
    Kind kind;
    std::vector<float> spec;
    juce::TextButton toggleA, toggleB;
};

// Display for every other effect: left the characteristic (transfer curve for the distortions, level curve for the compressor, the answer
// to a click for the time based effects), right the frequency response. Both are measured by running test signals through the effect.
class ScopePanel : public juce::Component
{
public:
    explicit ScopePanel (FxContext&);
    void refresh() { repaint(); }
    void signalsChanged();            // measure the selected effect again
    void paint (juce::Graphics&) override;

private:
    enum Left { Transfer, Level, Impulse };
    static Left leftFor (kf::FxType);
    void paintTransfer (juce::Graphics&, juce::Rectangle<int>);
    void paintLevel (juce::Graphics&, juce::Rectangle<int>);
    void paintImpulse (juce::Graphics&, juce::Rectangle<int>);
    void paintResponse (juce::Graphics&, juce::Rectangle<int>);

    FxContext& c;
    Left left = Impulse;
    kf::FxProbe probe;
};
} // namespace kfui
