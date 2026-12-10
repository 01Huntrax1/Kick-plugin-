#include "ModViews.h"
#include "PluginEditor.h"
#include <cmath>

namespace kfui
{
juce::Colour modColour (int src)
{
    static const juce::uint32 c[kf::kModEnvs] = { 0xffff5a4d, 0xffff9a3c, 0xffffd23f, 0xffa6e24a, 0xff3fd88a,
                                                   0xff3fd0e0, 0xff4d9bff, 0xff8a7bff, 0xffd16bff, 0xffff6bb5 };
    return juce::Colour (c[(size_t) juce::jlimit (0, kf::kModEnvs - 1, src)]);
}

// ---------------------------------------------------------------- ModSlider --
void ModSlider::paintOverChildren (juce::Graphics& g)
{
    const auto lay = getLookAndFeel().getSliderLayout (*this);
    auto b = lay.sliderBounds.toFloat();
    const float d = std::min (b.getWidth(), b.getHeight()) - 4.0f;
    const auto c = b.getCentre();
    const float rad = d * 0.5f;
    const float a0 = juce::MathConstants<float>::pi * 1.25f, span = juce::MathConstants<float>::pi * 1.5f;
    if (dropHover)
    {
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawEllipse (c.x - rad - 1.0f, c.y - rad - 1.0f, rad * 2.0f + 2.0f, rad * 2.0f + 2.0f, 2.0f);
    }
    if (! assigns) return;
    const auto list = assigns();
    const float n = (float) valueToProportionOfLength (getValue());
    int k = 0;
    for (const auto& a : list)
    {
        const float rr = rad - 2.4f - (float) k * 2.6f;
        const float target = juce::jlimit (0.0f, 1.0f, n + a.amount);
        juce::Path ring, track;
        track.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0, a0 + span, true);
        g.setColour (modColour (a.src).withAlpha (0.12f));
        g.strokePath (track, juce::PathStrokeType (1.0f));
        const float lo = std::min (n, target), hi = std::max (n, target);
        if (hi - lo > 0.002f)
        {
            ring.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0 + span * lo, a0 + span * hi, true);
            g.setColour (modColour (a.src).withAlpha (0.3f));
            g.strokePath (ring, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            g.setColour (modColour (a.src));
            g.strokePath (ring, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }
        // the end where the envelope pushes the knob to
        const float ae = a0 + span * target;
        g.fillEllipse (c.x + std::sin (ae) * rr - 2.0f, c.y - std::cos (ae) * rr - 2.0f, 4.0f, 4.0f);
        ++k;
    }
}

bool ModSlider::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("mod:") && (! canAssign || canAssign());
}

void ModSlider::itemDropped (const SourceDetails& d)
{
    dropHover = false;
    const int src = d.description.toString().fromFirstOccurrenceOf ("mod:", false, false).getIntValue();
    float amount = 0.5f;
    if (assigns) for (auto& a : assigns()) if (a.src == src) amount = a.amount;
    if (assign) assign (src, amount);
    repaint();
}

void ModSlider::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && assigns)
    {
        const auto list = assigns();
        if (list.empty()) return;
        static const float steps[] = { 1.0f, 0.75f, 0.5f, 0.25f, 0.1f, -0.1f, -0.25f, -0.5f, -0.75f, -1.0f };
        juce::PopupMenu m;
        for (size_t i = 0; i < list.size(); ++i)
        {
            juce::PopupMenu sub;
            for (int s = 0; s < 10; ++s)
                sub.addItem (1 + (int) i * 100 + s, juce::String (steps[s] > 0 ? "+" : "") + juce::String (juce::roundToInt (steps[s] * 100.0f)) + " %",
                             true, std::fabs (list[i].amount - steps[s]) < 0.01f);
            sub.addSeparator();
            sub.addItem (1 + (int) i * 100 + 99, "Remove");
            m.addSubMenu ("ENV " + juce::String (list[i].src + 1) + "   " + (list[i].amount >= 0 ? "+" : "") + juce::String (juce::roundToInt (list[i].amount * 100.0f)) + " %", sub);
        }
        juce::Component::SafePointer<ModSlider> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, list] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            const int idx = (r - 1) / 100, code = (r - 1) % 100;
            if (idx < 0 || idx >= (int) list.size()) return;
            if (code == 99) { if (safe->unassign) safe->unassign (list[(size_t) idx].src); }
            else if (code < 10 && safe->assign) safe->assign (list[(size_t) idx].src, steps[code]);
            safe->repaint();
        });
        return;
    }
    juce::Slider::mouseDown (e);
}

// ----------------------------------------------------------------- ModStrip --
juce::Rectangle<float> ModStrip::chip (int i) const
{
    const float gapPx = 3.0f;
    const float w = ((float) getWidth() - gapPx * (float) (kf::kModEnvs - 1)) / (float) kf::kModEnvs;
    return { (float) i * (w + gapPx), 0.0f, w, (float) getHeight() };
}

int ModStrip::chipAt (juce::Point<float> p) const
{
    for (int i = 0; i < kf::kModEnvs; ++i) if (chip (i).contains (p)) return i;
    return -1;
}

void ModStrip::paint (juce::Graphics& g)
{
    g.setFont (theme::condensed (13.0f));
    for (int i = 0; i < kf::kModEnvs; ++i)
    {
        const auto r = chip (i);
        const bool used = isUsed && isUsed (i);
        g.setColour (modColour (i).withAlpha (used ? 0.95f : 0.45f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (i == selected ? juce::Colours::white : juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, i == selected ? 1.8f : 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawText (juce::String (i + 1), r.toNearestInt(), juce::Justification::centred);
    }
}

void ModStrip::mouseDown (const juce::MouseEvent& e)
{
    pressed = chipAt (e.position);
    dragging = false;
}

void ModStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed < 0 || dragging || e.getDistanceFromDragStart() < 5) return;
    if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragging = true;
        juce::Image img (juce::Image::ARGB, 34, 22, true);
        {
            juce::Graphics g (img);
            g.setColour (modColour (pressed));
            g.fillRoundedRectangle (1.0f, 1.0f, 32.0f, 20.0f, 4.0f);
            g.setColour (juce::Colours::black);
            g.setFont (theme::condensed (13.0f));
            g.drawText ("ENV " + juce::String (pressed + 1), 0, 0, 34, 22, juce::Justification::centred);
        }
        c->startDragging ("mod:" + juce::String (pressed), this, juce::ScaledImage (img), true);
    }
}

// Click without dragging selects (checked on mouse up via onSelect)
// ------------------------------------------------------------- ModEnvEditor --
ModEnvEditor::ModEnvEditor (CetanuProcessor& p) : proc (p) {}

float ModEnvEditor::viewMs() const
{
    const auto& e = env();
    const float last = e.count > 0 ? e.n[(size_t) e.count - 1].timeMs : 0.0f;
    return std::max (200.0f, last * 1.15f);
}

juce::Point<float> ModEnvEditor::nodePos (int i) const
{
    const auto g = graph();
    const auto& n = env().n[(size_t) i];
    return { g.getX() + g.getWidth() * n.timeMs / viewMs(), g.getBottom() - g.getHeight() * n.level };
}

juce::Point<float> ModEnvEditor::diamondPos (int i) const
{
    const auto& e = env();
    const auto g = graph();
    const float tm = 0.5f * (e.n[(size_t) i - 1].timeMs + e.n[(size_t) i].timeMs);
    return { g.getX() + g.getWidth() * tm / viewMs(), g.getBottom() - g.getHeight() * e.eval (tm) };
}

int ModEnvEditor::hitNode (juce::Point<float> p) const
{
    for (int i = 0; i < env().count; ++i) if (nodePos (i).getDistanceFrom (p) < 9.0f) return i;
    return -1;
}

int ModEnvEditor::hitDiamond (juce::Point<float> p) const
{
    for (int i = 1; i < env().count; ++i) if (diamondPos (i).getDistanceFrom (p) < 8.0f) return i;
    return -1;
}

void ModEnvEditor::edit (std::function<void (kf::ModEnv&)> fn, bool undoable)
{
    const int l = layer, s = src;
    proc.edit ([l, s, fn] (kf::KickPatch& k) { fn (k.slots[(size_t) l].mod.env[(size_t) s]); }, undoable);
}

void ModEnvEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto gr = graph();
    paintInset (g, gr.expanded (4.0f, 6.0f), 3.0f);
    const auto& e = env();
    const float vm = viewMs();
    const auto col = modColour (src);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (gr.getY() + gr.getHeight() * (float) i / 4.0f), gr.getX(), gr.getRight());
    float step = 50.0f;
    while (vm / step > 10.0f) step *= 2.0f;
    g.setFont (mono (9.0f));
    for (float t = 0.0f; t < vm; t += step)
    {
        const float x = gr.getX() + gr.getWidth() * t / vm;
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
        g.setColour (dim);
        g.drawText (juce::String ((int) t) + " ms", (int) x + 2, (int) gr.getBottom() - 11, 50, 10, juce::Justification::left);
    }
    g.setColour (dim);
    g.drawText ("100 %", (int) gr.getX() + 3, (int) gr.getY() + 1, 60, 10, juce::Justification::left);
    g.drawText ("0", (int) gr.getX() + 3, (int) gr.getBottom() - 22, 60, 10, juce::Justification::left);

    // the loop: repeat marks every cycle
    if (e.loop && e.count >= 2)
    {
        const float len = e.n[(size_t) e.count - 1].timeMs;
        g.setColour (col.withAlpha (0.25f));
        for (float t = len; t < vm && len > 1.0f; t += len)
            g.drawVerticalLine ((int) (gr.getX() + gr.getWidth() * t / vm), gr.getY(), gr.getBottom());
    }
    juce::Path line, fill;
    const int px = std::max (2, (int) gr.getWidth());
    for (int x = 0; x <= px; ++x)
    {
        const float t = vm * (float) x / (float) px;
        const float yv = gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, e.eval (t));
        const float xx = gr.getX() + (float) x * gr.getWidth() / (float) px;
        if (x == 0) { line.startNewSubPath (xx, yv); fill.startNewSubPath (xx, gr.getBottom()); fill.lineTo (xx, yv); }
        else { line.lineTo (xx, yv); fill.lineTo (xx, yv); }
    }
    fill.lineTo (gr.getRight(), gr.getBottom()); fill.closeSubPath();
    g.setColour (col.withAlpha (0.16f)); g.fillPath (fill);
    g.setColour (col); g.strokePath (line, juce::PathStrokeType (2.0f));
    for (int i = 1; i < e.count; ++i)
    {
        const auto d = diamondPos (i);
        juce::Path dia; dia.addQuadrilateral (d.x, d.y - 5, d.x + 5, d.y, d.x, d.y + 5, d.x - 5, d.y);
        g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillPath (dia);
    }
    for (int i = 0; i < e.count; ++i)
    {
        const auto n = nodePos (i);
        g.setColour (juce::Colours::black); g.fillEllipse (n.x - 6, n.y - 6, 12, 12);
        g.setColour (i == dragNode ? juce::Colours::white : col); g.fillEllipse (n.x - 4.5f, n.y - 4.5f, 9, 9);
    }
    if (dragNode >= 0 || hitNode (hover) >= 0)
    {
        const int i = dragNode >= 0 ? dragNode : hitNode (hover);
        const auto n = nodePos (i);
        g.setColour (juce::Colours::white);
        g.setFont (mono (10.0f, true));
        g.drawText (juce::String (e.n[(size_t) i].timeMs, 0) + " ms   " + juce::String (juce::roundToInt (e.n[(size_t) i].level * 100.0f)) + " %",
                    juce::Rectangle<float> (n.x - 60, n.y - 22, 120, 12).toNearestInt().constrainedWithin (getLocalBounds()), juce::Justification::centred);
    }
}

void ModEnvEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;
    dragNode = hitNode (p); dragDiamond = -1;
    if (dragNode < 0) dragDiamond = hitDiamond (p);
    if (dragNode >= 0 || dragDiamond >= 0)
    {
        proc.checkpoint();
        if (dragDiamond >= 0) { dragStartCurve = env().n[(size_t) dragDiamond].curve; dragStartY = p.y; }
        return;
    }
    const auto gr = graph();
    if (! gr.expanded (4.0f).contains (p) || env().count >= kf::kModNodes) return;
    const float t = juce::jlimit (0.0f, viewMs() * 1.2f, (p.x - gr.getX()) / gr.getWidth() * viewMs());
    const float lv = juce::jlimit (0.0f, 1.0f, (gr.getBottom() - p.y) / gr.getHeight());
    proc.checkpoint();
    edit ([t, lv] (kf::ModEnv& m) { m.n[(size_t) m.count++] = { t, lv, 0.0f }; m.sort(); }, false);
    dragNode = -1;
    for (int i = 0; i < env().count; ++i) if (std::fabs (env().n[(size_t) i].timeMs - t) < 1e-3f) dragNode = i;
}

void ModEnvEditor::mouseDrag (const juce::MouseEvent& e)
{
    const auto gr = graph();
    if (dragNode >= 0)
    {
        const int i = dragNode;
        const auto& m = env();
        const float lo = i > 0 ? m.n[(size_t) i - 1].timeMs : 0.0f;
        const float hi = i + 1 < m.count ? m.n[(size_t) i + 1].timeMs : viewMs() * 1.5f;
        const float t = juce::jlimit (lo, hi, (e.position.x - gr.getX()) / gr.getWidth() * viewMs());
        const float lv = juce::jlimit (0.0f, 1.0f, (gr.getBottom() - e.position.y) / gr.getHeight());
        edit ([i, t, lv] (kf::ModEnv& k) { if (i < k.count) { k.n[(size_t) i].timeMs = t; k.n[(size_t) i].level = lv; } }, false);
    }
    else if (dragDiamond >= 0)
    {
        const int i = dragDiamond;
        const float c = juce::jlimit (-1.0f, 1.0f, dragStartCurve + (e.position.y - dragStartY) / 60.0f * (env().n[(size_t) i].level >= env().n[(size_t) i - 1].level ? 1.0f : -1.0f));
        edit ([i, c] (kf::ModEnv& k) { if (i < k.count) k.n[(size_t) i].curve = c; }, false);
    }
    hover = e.position;
    repaint();
}

void ModEnvEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = hitNode (e.position);
    if (n >= 0 && env().count > 2)
    {
        edit ([n] (kf::ModEnv& m) { for (int k = n; k + 1 < m.count; ++k) m.n[(size_t) k] = m.n[(size_t) k + 1]; --m.count; }, true);
        dragNode = -1;
        return;
    }
    const int d = hitDiamond (e.position);
    if (d >= 0) edit ([d] (kf::ModEnv& m) { m.n[(size_t) d].curve = 0.0f; }, true);
}

// ------------------------------------------------------------------ ModPanel --
juce::String modTargetName (const kf::SlotParams& s, bool synth, int fxIndex, int param)
{
    if (synth) return juce::String ("SYNTH  -  ") + kf::synthTargetName (param);
    if (fxIndex < 0 || fxIndex >= s.rack.count) return "?";
    const auto& x = s.rack.slots[(size_t) fxIndex];
    const auto& info = kf::fxTypeInfo (x.type);
    juce::String p = param == kf::kModParamMix ? "MIX" : (param == kf::kModParamTrim ? "TRIM" : (param >= 0 && param < info.numParams ? info.paramNames[param] : "?"));
    return "FX " + juce::String (fxIndex + 1) + " " + info.name + "  -  " + p;
}

ModPanel::Row::Row (ModPanel& o, int s, bool sy, int fx, int par, float amt) : owner (o), src (s), fxIndex (fx), param (par), synth (sy)
{
    amount.setSliderStyle (juce::Slider::LinearBar);
    amount.setRange (-100.0, 100.0, 1.0);
    amount.setDoubleClickReturnValue (true, 50.0);
    amount.setTextValueSuffix (" %");
    amount.setColour (juce::Slider::trackColourId, modColour (s).withAlpha (0.55f));
    amount.setValue (amt * 100.0, juce::dontSendNotification);
    amount.onDragStart = [this] { owner.proc.checkpoint(); };
    amount.onValueChange = [this]
    {
        if (updating) return;
        const float v = (float) amount.getValue() / 100.0f;
        const int sr = src, p = param, f = fxIndex;
        const bool sy = synth;
        owner.editBank ([=] (kf::SlotParams& sl)
        {
            if (sy) kf::modAssign (sl.mod.synth, sr, p, v);
            else if (f >= 0 && f < sl.rack.count) kf::modAssign (sl.rack.slots[(size_t) f].mods, sr, p, v);
        }, false);
    };
    remove.setTooltip ("Remove this assignment");
    remove.onClick = [this]
    {
        const int sr = src, p = param, f = fxIndex;
        const bool sy = synth;
        owner.editBank ([=] (kf::SlotParams& sl)
        {
            if (sy) kf::modRemove (sl.mod.synth, sr, p);
            else if (f >= 0 && f < sl.rack.count) kf::modRemove (sl.rack.slots[(size_t) f].mods, sr, p);
        });
    };
    addAndMakeVisible (amount);
    addAndMakeVisible (remove);
}

void ModPanel::Row::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.0f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillRoundedRectangle (r, 3.0f);
    auto chip = r.removeFromLeft (44.0f).reduced (3.0f);
    g.setColour (modColour (src));
    g.fillRoundedRectangle (chip, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.setFont (theme::condensed (12.0f));
    g.drawText ("ENV " + juce::String (src + 1), chip.toNearestInt(), juce::Justification::centred);
    g.setColour (theme::ink);
    g.setFont (theme::condensed (13.0f));
    g.drawText (modTargetName (owner.proc.getPatch().slots[(size_t) owner.layer], synth, fxIndex, param), r.reduced (6.0f, 0.0f).withTrimmedRight (160.0f).toNearestInt(), juce::Justification::centredLeft);
}

void ModPanel::Row::resized()
{
    auto r = getLocalBounds().reduced (2, 3);
    remove.setBounds (r.removeFromRight (24)); r.removeFromRight (4);
    amount.setBounds (r.removeFromRight (124));
}

ModPanel::ModPanel (CetanuProcessor& p) : proc (p), editor (p)
{
    for (int i = 0; i < kf::kMaxSlots; ++i) layerBox.addItem ("Layer " + juce::String (i + 1), i + 1);
    layerBox.setSelectedId (1, juce::dontSendNotification);
    layerBox.onChange = [this] { if (! updating) setLayer (layerBox.getSelectedId() - 1); };
    addAndMakeVisible (layerBox);

    strip.selected = 0;
    strip.onSelect = [this] (int i) { selectEnv (i); };
    strip.isUsed = [this] (int s)
    {
        const auto& sl = proc.getPatch().slots[(size_t) layer];
        if (sl.mod.uses (s)) return true;
        for (int j = 0; j < sl.rack.count; ++j) for (auto& a : sl.rack.slots[(size_t) j].mods) if (a.src == s) return true;
        return false;
    };
    addAndMakeVisible (strip);
    addAndMakeVisible (editor);

    loopBtn.setButtonText ("LOOP");
    loopBtn.setTooltip ("Repeat the envelope after its last node");
    loopBtn.onClick = [this]
    {
        if (updating) return;
        const bool on = loopBtn.getToggleState();
        const int e = env;
        editBank ([on, e] (kf::SlotParams& s) { s.mod.env[(size_t) e].loop = on; });
    };
    addAndMakeVisible (loopBtn);
    resetBtn.setTooltip ("Back to a falling line");
    resetBtn.onClick = [this] { const int e = env; editBank ([e] (kf::SlotParams& s) { s.mod.env[(size_t) e] = kf::ModEnv(); }); };
    addAndMakeVisible (resetBtn);
    clearBtn.setTooltip ("Remove every assignment of this layer");
    clearBtn.onClick = [this]
    {
        editBank ([] (kf::SlotParams& s)
        {
            s.mod.synth.clear();
            for (int j = 0; j < s.rack.count; ++j) s.rack.slots[(size_t) j].mods.clear();
        });
    };
    addAndMakeVisible (clearBtn);
    view.setViewedComponent (&holder, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
}

void ModPanel::setLayer (int slot) { layer = juce::jlimit (0, kf::kMaxSlots - 1, slot); refresh(); }
void ModPanel::selectEnv (int e) { env = juce::jlimit (0, kf::kModEnvs - 1, e); refresh(); }

void ModPanel::editBank (std::function<void (kf::SlotParams&)> fn, bool undoable)
{
    const int l = layer;
    proc.edit ([l, fn] (kf::KickPatch& k) { fn (k.slots[(size_t) l]); }, undoable);
}

void ModPanel::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    layerBox.setSelectedId (layer + 1, juce::dontSendNotification);
    strip.selected = env;
    strip.repaint();
    editor.setTarget (layer, env);
    loopBtn.setToggleState (proc.getPatch().slots[(size_t) layer].mod.env[(size_t) env].loop, juce::dontSendNotification);
    rebuildRows();
    repaint();
}

void ModPanel::rebuildRows()
{
    const auto& sl = proc.getPatch().slots[(size_t) layer];
    struct Item { int src, fx, par; bool synth; float amt; };
    std::vector<Item> items;
    for (auto& a : sl.mod.synth) items.push_back ({ a.src, -1, a.param, true, a.amount });
    for (int j = 0; j < sl.rack.count; ++j) for (auto& a : sl.rack.slots[(size_t) j].mods) items.push_back ({ a.src, j, a.param, false, a.amount });
    bool same = items.size() == rows.size();
    for (size_t i = 0; same && i < items.size(); ++i)
        same = rows[i]->src == items[i].src && rows[i]->fxIndex == items[i].fx && rows[i]->param == items[i].par && rows[i]->synth == items[i].synth;
    if (same)
    {
        for (size_t i = 0; i < items.size(); ++i)
        {
            const juce::ScopedValueSetter<bool> g (rows[i]->updating, true);
            rows[i]->amount.setValue (items[i].amt * 100.0, juce::dontSendNotification);
            rows[i]->repaint();
        }
        return;
    }
    rows.clear();
    holder.removeAllChildren();
    int y = 0;
    for (auto& it : items)
    {
        auto row = std::make_unique<Row> (*this, it.src, it.synth, it.fx, it.par, it.amt);
        holder.addAndMakeVisible (*row);
        row->setBounds (0, y, std::max (100, view.getWidth() - view.getScrollBarThickness()), 30);
        y += 32;
        rows.push_back (std::move (row));
    }
    holder.setSize (std::max (100, view.getWidth() - view.getScrollBarThickness()), std::max (y, 10));
}

void ModPanel::resized()
{
    auto b = getLocalBounds();
    listCard = b.removeFromRight (470);
    b.removeFromRight (12);
    editorCard = b;
    auto e = editorCard.reduced (14);
    e.removeFromTop (22);
    auto top = e.removeFromTop (28);
    layerBox.setBounds (top.removeFromLeft (110)); top.removeFromLeft (10);
    resetBtn.setBounds (top.removeFromRight (70)); top.removeFromRight (6);
    loopBtn.setBounds (top.removeFromRight (70)); top.removeFromRight (10);
    strip.setBounds (top.removeFromLeft (std::min (top.getWidth(), 380)));
    e.removeFromTop (8);
    editor.setBounds (e);

    auto l = listCard.reduced (12);
    l.removeFromTop (22);
    clearBtn.setBounds (l.removeFromBottom (26));
    l.removeFromBottom (6);
    view.setBounds (l);
    const int w = std::max (100, view.getWidth() - view.getScrollBarThickness());
    for (auto& r : rows) r->setSize (w, 30);
    holder.setSize (w, std::max (10, (int) rows.size() * 32));
}

void ModPanel::paint (juce::Graphics& g)
{
    using namespace theme;
    paintCard (g, editorCard.toFloat(), "Envelope " + juce::String (env + 1));
    paintCard (g, listCard.toFloat(), "Assignments of layer " + juce::String (layer + 1));
    if (rows.empty())
    {
        g.setColour (dim);
        g.setFont (condensed (13.0f));
        g.drawFittedText ("DRAG AN ENVELOPE (THE NUMBERED CHIPS) ONTO A KNOB ON THE FX OR SYNTH PAGE.\nRIGHT CLICK A KNOB TO CHANGE OR REMOVE.",
                          listCard.reduced (30, 60), juce::Justification::centredTop, 4);
    }
}
} // namespace kfui
