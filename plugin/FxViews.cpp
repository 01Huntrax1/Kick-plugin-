#include "FxViews.h"
#include "PluginEditor.h"
#include <cmath>

namespace kfui
{
namespace
{
constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;

float xForHz (float hz, juce::Rectangle<int> r)
{
    return (float) r.getX() + (float) r.getWidth() * std::log (juce::jlimit (kMinHz, kMaxHz, hz) / kMinHz) / std::log (kMaxHz / kMinHz);
}

float hzForX (float x, juce::Rectangle<int> r)
{
    const float n = juce::jlimit (0.0f, 1.0f, (x - (float) r.getX()) / (float) std::max (1, r.getWidth()));
    return kMinHz * std::pow (kMaxHz / kMinHz, n);
}

void paintBack (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.toFloat(), 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r.toFloat(), 3.0f, 1.0f);
}

void paintFreqGrid (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setFont (theme::mono (10.0f, false));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForHz (hz, r);
        g.setColour (juce::Colours::white.withAlpha (hz == 100.0f || hz == 1000.0f || hz == 10000.0f ? 0.14f : 0.06f));
        g.drawVerticalLine ((int) x, (float) r.getY(), (float) r.getBottom());
        if (hz == 100.0f || hz == 1000.0f || hz == 10000.0f)
        {
            g.setColour (theme::dim);
            g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz), (int) x + 2, r.getBottom() - 14, 34, 12, juce::Justification::left);
        }
    }
}

// log spaced spectrum (0 dB = loudest), -80 dB at the bottom
void paintSpectrum (juce::Graphics& g, const std::vector<float>& s, juce::Rectangle<int> r, juce::Colour col, float fillAlpha)
{
    if (s.size() < 2) return;
    juce::Path p;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const float x = (float) r.getX() + (float) r.getWidth() * (float) i / (float) (s.size() - 1);
        const float y = (float) r.getBottom() - (float) r.getHeight() * juce::jlimit (0.0f, 1.0f, (s[i] + 80.0f) / 80.0f);
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    juce::Path fill (p);
    fill.lineTo ((float) r.getRight(), (float) r.getBottom());
    fill.lineTo ((float) r.getX(), (float) r.getBottom());
    fill.closeSubPath();
    g.setColour (col.withAlpha (fillAlpha));
    g.fillPath (fill);
    g.setColour (col.withAlpha (0.8f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

float peakOf (const std::vector<float>& a, const std::vector<float>& b)
{
    float pk = 1e-6f;
    for (float v : a) pk = std::max (pk, std::fabs (v));
    for (float v : b) pk = std::max (pk, std::fabs (v));
    return pk;
}

void paintWave (juce::Graphics& g, const std::vector<float>& w, juce::Rectangle<int> r, float peak, juce::Colour col)
{
    if (w.empty()) return;
    g.setColour (col);
    const int W = r.getWidth();
    const float mid = (float) r.getCentreY(), half = (float) r.getHeight() * 0.48f;
    for (int x = 0; x < W; ++x)
    {
        const size_t a = (size_t) ((double) x / W * (double) w.size());
        const size_t b = std::min (w.size(), std::max (a + 1, (size_t) ((double) (x + 1) / W * (double) w.size())));
        float lo = 0.0f, hi = 0.0f;
        for (size_t i = a; i < b; ++i) { lo = std::min (lo, w[i]); hi = std::max (hi, w[i]); }
        g.drawVerticalLine (r.getX() + x, mid - hi / peak * half, mid - lo / peak * half + 1.0f);
    }
}

void styleSlider (juce::Slider& s, juce::Label& l, const juce::String& name)
{
    s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 14);
    l.setText (name, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (theme::condensed (11.0f));
    l.setColour (juce::Label::textColourId, theme::dim);
}

float dataAt (const kf::FxSlot* x, int i, float def)
{
    return x && i < (int) x->data.size() ? x->data[(size_t) i] : def;
}
} // namespace

// =============================================================== Equalizer ===
namespace
{
constexpr double kEqDbRange = 24.0;

juce::Colour eqTypeColour (int t)
{
    using namespace kf::fxextra;
    if (t == EqBell) return juce::Colour (0xffe0503a);
    if (t == EqLowShelf || t == EqHighShelf || t == EqLowShelf6 || t == EqHighShelf6 || t == EqLowShelf24 || t == EqHighShelf24) return juce::Colour (0xff40b0e0);
    if (t == EqLowCut12 || t == EqLowCut24 || t == EqLowCut48 || t == EqLowCut6 || t == EqHighCut12 || t == EqHighCut24 || t == EqHighCut48 || t == EqHighCut6) return juce::Colour (0xffe0b030);
    if (t == EqCombFf || t == EqCombFb) return juce::Colour (0xffc080f0);
    if (t == EqBandPass || t == EqBandPass24 || t == EqBandPassFlat || t == EqFormant) return juce::Colour (0xff60d090);
    return juce::Colour (0xffe8e8e8);
}
} // namespace

EqPanel::EqPanel (FxContext& ctx) : c (ctx)
{
    auto setup = [this] (juce::Slider& s, double lo, double hi, double step, int k, const char* name, std::function<juce::String (double)> fmt)
    {
        s.setSliderStyle (juce::Slider::LinearBar);
        s.setTextBoxIsEditable (false);
        s.setRange (lo, hi, step);
        s.textFromValueFunction = [name, fmt] (double v) { return juce::String (name) + "  " + fmt (v); };
        s.onDragStart = [this] { c.checkpoint(); };
        s.onValueChange = [this, &s, k] { if (! updating) setBand (sel, k, (float) s.getValue(), false); };
        addAndMakeVisible (s);
    };
    setup (freq, 20.0, 20000.0, 0.1, 2, "FREQ", [] (double v) { return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " k" : juce::String (v, 0) + " Hz"; });
    freq.setSkewFactorFromMidPoint (1000.0);
    setup (gain, -24.0, 24.0, 0.1, 3, "GAIN", [] (double v) { return juce::String (v, 1) + " dB"; });
    gain.setDoubleClickReturnValue (true, 0.0);
    setup (q, 0.1, 30.0, 0.01, 4, "Q", [] (double v) { return juce::String (v, 2); });
    q.setSkewFactorFromMidPoint (1.0);
    q.setDoubleClickReturnValue (true, 1.0);
    setup (harm, 0.0, 16.0, 1.0, 5, "HARMONICS", [] (double v) { return juce::String ((int) v); });
    setup (fall, 0.0, 1.0, 0.01, 6, "FALLOFF", [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; });
    fall.setDoubleClickReturnValue (true, 0.5);
    typeBtn.onClick = [this] { typeMenu(); };
    hsetBtn.onClick = [this]
    {
        juce::PopupMenu m;
        const char* n[] = { "All harmonics", "Odd harmonics (3f, 5f ...)", "Even harmonics (2f, 4f ...)" };
        for (int i = 0; i < 3; ++i) m.addItem (i + 1, n[i], true, (int) std::lround (get (sel, 7)) == i);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&hsetBtn), [this] (int r) { if (r > 0) { c.checkpoint(); setBand (sel, 7, (float) (r - 1), false); refresh(); } });
    };
    onBtn.setClickingTogglesState (true);
    onBtn.onClick = [this] { if (! updating && used (sel)) { c.checkpoint(); setBand (sel, 0, onBtn.getToggleState() ? 1.0f : -1.0f, false); refresh(); } };
    delBtn.onClick = [this] { if (used (sel)) { c.checkpoint(); setBand (sel, 0, 0.0f, false); refresh(); } };
    addBtn.onClick = [this] { addMenu(); };
    presetBtn.onClick = [this] { presetMenu(); };
    for (auto* b : { &typeBtn, &hsetBtn, &onBtn, &delBtn, &addBtn, &presetBtn }) addAndMakeVisible (*b);
}

float EqPanel::get (int b, int k) const
{
    static const float defs[8] = { 0, 0, 1000, 0, 1, 0, 0.5f, 0 };
    return dataAt (c.slot(), b * kf::fxextra::kEqStride + k, defs[k]);
}

void EqPanel::setBand (int b, int k, float v, bool undoable)
{
    c.edit ([b, k, v] (kf::FxSlot& x)
    {
        const size_t need = (size_t) kf::fxextra::kEqBands * kf::fxextra::kEqStride;
        if (x.data.size() < need) x.data.resize (need, 0.0f);
        x.data[(size_t) (b * kf::fxextra::kEqStride + k)] = v;
    }, undoable);
}

int EqPanel::firstFree() const
{
    for (int b = 0; b < kf::fxextra::kEqBands; ++b) if (! used (b)) return b;
    return -1;
}

void EqPanel::addBand (int type, double hz, double db)
{
    const int b = firstFree();
    if (b < 0) return;
    c.checkpoint();
    const bool comb = kf::fxextra::eqIsComb (type);
    c.edit ([=] (kf::FxSlot& x) { kf::fxextra::eqSetBand (x.data, b, type, (float) hz, (float) (comb && db == 0.0 ? 6.0 : db), type == 0 ? 1.0f : 0.707f); }, false);
    sel = b;
    refresh();
}

float EqPanel::xOf (double hz) const { return xForHz ((float) hz, graph.reduced (2, 0)); }
double EqPanel::hzOf (float x) const { return hzForX (x, graph.reduced (2, 0)); }
float EqPanel::yOf (double db) const { return (float) graph.getCentreY() - (float) (juce::jlimit (-kEqDbRange, kEqDbRange, db) / kEqDbRange) * (float) graph.getHeight() * 0.5f; }
double EqPanel::dbOf (float y) const { return juce::jlimit (-kEqDbRange, kEqDbRange, ((double) graph.getCentreY() - y) / ((double) graph.getHeight() * 0.5) * kEqDbRange); }

juce::Point<float> EqPanel::nodeOf (int b) const
{
    const auto sc = kf::fxextra::eqScale (*c.slot());
    const int type = (int) std::lround (get (b, 1));
    return { xOf (get (b, 2) * sc.shift), yOf (kf::fxextra::eqHasGain (type) ? get (b, 3) * sc.gain : 0.0) };
}

int EqPanel::hit (juce::Point<float> p) const
{
    if (! c.slot()) return -1;
    int best = -1;
    float bd = 12.0f * 12.0f;
    for (int b = 0; b < kf::fxextra::kEqBands; ++b)
    {
        if (! used (b)) continue;
        const float d = nodeOf (b).getDistanceSquaredFrom (p);
        if (d < bd) { bd = d; best = b; }
    }
    return best;
}

juce::Rectangle<int> EqPanel::chipRect (int slot) const { return { chipRow.getX() + slot * 28, chipRow.getY(), 26, chipRow.getHeight() }; }

int EqPanel::chipAt (juce::Point<int> p) const
{
    int slot = 0;
    for (int b = 0; b < kf::fxextra::kEqBands; ++b)
    {
        if (! used (b)) continue;
        if (chipRect (slot).contains (p)) return b;
        ++slot;
    }
    return -1;
}

void EqPanel::signalsChanged()
{
    spec = c.in.empty() ? std::vector<float>() : kf::fxextra::spectrumDb (c.in, c.sr, 160);
    repaint();
}

void EqPanel::refresh()
{
    const auto* x = c.slot();
    if (! x) return;
    const juce::ScopedValueSetter<bool> guard (updating, true);
    if (! used (sel)) { sel = -1; for (int b = 0; b < kf::fxextra::kEqBands; ++b) if (used (b)) { sel = b; break; } }
    curve = kf::fxextra::eqResponseCurve (*x, 240, c.sr);
    bandCurve = sel >= 0 && on (sel) ? kf::fxextra::eqResponseCurve (*x, 240, c.sr, sel) : std::vector<float>();
    const bool v = sel >= 0;
    const int type = v ? (int) std::lround (get (sel, 1)) : 0;
    typeBtn.setButtonText (v ? kf::fxextra::eqTypeName (type) : "-");
    static const char* const hs[] = { "ALL", "ODD", "EVEN" };
    hsetBtn.setButtonText (v ? hs[juce::jlimit (0, 2, (int) std::lround (get (sel, 7)))] : "-");
    onBtn.setToggleState (v && on (sel), juce::dontSendNotification);
    freq.setValue (get (std::max (sel, 0), 2), juce::dontSendNotification);
    gain.setValue (get (std::max (sel, 0), 3), juce::dontSendNotification);
    q.setValue (get (std::max (sel, 0), 4), juce::dontSendNotification);
    harm.setValue (get (std::max (sel, 0), 5), juce::dontSendNotification);
    fall.setValue (get (std::max (sel, 0), 6), juce::dontSendNotification);
    const bool hasG = v && kf::fxextra::eqHasGain (type), hasH = v && kf::fxextra::eqHasHarmonics (type), comb = v && kf::fxextra::eqIsComb (type);
    for (auto* s : { &freq, &gain, &q, &harm, &fall }) { s->setEnabled (v); s->updateText(); }
    for (auto* b : { &typeBtn, &onBtn, &delBtn }) b->setEnabled (v);
    gain.setAlpha (hasG ? 1.0f : 0.35f);
    harm.setAlpha (hasH ? 1.0f : 0.35f); fall.setAlpha (hasH ? 1.0f : 0.35f); hsetBtn.setAlpha (hasH ? 1.0f : 0.35f);
    hsetBtn.setEnabled (hasH); harm.setEnabled (hasH); fall.setEnabled (hasH);
    q.setAlpha (comb ? 0.35f : 1.0f);
    addBtn.setEnabled (firstFree() >= 0);
    repaint();
}

void EqPanel::resized()
{
    auto b = getLocalBounds();
    auto band = b.removeFromBottom (30);
    b.removeFromBottom (4);
    chipRow = b.removeFromBottom (24);
    b.removeFromBottom (4);
    graph = b;
    int x = band.getX();
    auto take = [&] (juce::Component& comp, int w) { comp.setBounds (x, band.getY(), w, band.getHeight()); x += w + 5; };
    const int unit = std::max (60, (band.getWidth() - 5 * 9 - 120 - 60 - 60 - 36) / 5);
    take (typeBtn, 120); take (freq, unit + 10); take (gain, unit); take (q, unit - 20); take (harm, unit + 18); take (fall, unit + 4);
    take (hsetBtn, 50); take (onBtn, 36); take (delBtn, 60);
    presetBtn.setBounds (chipRow.getRight() - 80, chipRow.getY(), 80, chipRow.getHeight());
    addBtn.setBounds (presetBtn.getX() - 6 - 74, chipRow.getY(), 74, chipRow.getHeight());
}

void EqPanel::paint (juce::Graphics& g)
{
    const auto* x = c.slot();
    if (! x) return;
    paintBack (g, graph);
    g.saveState();
    g.reduceClipRegion (graph);
    paintFreqGrid (g, graph);
    for (double db : { -18.0, -12.0, -6.0, 0.0, 6.0, 12.0, 18.0 })
    {
        g.setColour (juce::Colours::white.withAlpha (db == 0.0 ? 0.2f : 0.06f));
        g.drawHorizontalLine ((int) yOf (db), (float) graph.getX(), (float) graph.getRight());
        g.setColour (theme::dim);
        g.setFont (theme::mono (9.0f, false));
        if (db != 0.0) g.drawText (juce::String ((int) db), graph.getX() + 3, (int) yOf (db) - 11, 24, 10, juce::Justification::left);
    }
    paintSpectrum (g, spec, graph, theme::dim, 0.25f);

    auto curvePath = [&] (const std::vector<float>& cv)
    {
        juce::Path p;
        for (size_t i = 0; i < cv.size(); ++i)
        {
            const float px = (float) graph.getX() + 2.0f + (float) (graph.getWidth() - 4) * (float) i / (float) (cv.size() - 1);
            if (i == 0) p.startNewSubPath (px, yOf (cv[i])); else p.lineTo (px, yOf (cv[i]));
        }
        return p;
    };
    if (! bandCurve.empty() && sel >= 0)
    {
        auto bp = curvePath (bandCurve);
        juce::Path fill (bp);
        fill.lineTo ((float) graph.getRight(), yOf (0.0));
        fill.lineTo ((float) graph.getX(), yOf (0.0));
        fill.closeSubPath();
        const auto col = eqTypeColour ((int) std::lround (get (sel, 1)));
        g.setColour (col.withAlpha (0.14f));
        g.fillPath (fill);
        g.setColour (col.withAlpha (0.7f));
        g.strokePath (bp, juce::PathStrokeType (1.2f));
        // markers where the harmonics of the band sit
        const int type = (int) std::lround (get (sel, 1));
        const int nh = (int) std::lround (get (sel, 5)), hset = (int) std::lround (get (sel, 7));
        if (kf::fxextra::eqHasHarmonics (type) && nh > 0)
        {
            const auto sc = kf::fxextra::eqScale (*x);
            g.setColour (col.withAlpha (0.5f));
            for (int h = 1; h <= nh; ++h)
            {
                const int k = hset == 1 ? 2 * h + 1 : (hset == 2 ? 2 * h : h + 1);
                const double hf = get (sel, 2) * sc.shift * k;
                if (hf < 20000.0) g.drawVerticalLine ((int) xOf (hf), (float) graph.getY(), (float) graph.getBottom());
            }
        }
    }
    auto total = curvePath (curve);
    juce::Path fill (total);
    fill.lineTo ((float) graph.getRight(), yOf (0.0));
    fill.lineTo ((float) graph.getX(), yOf (0.0));
    fill.closeSubPath();
    g.setColour (theme::red.withAlpha (0.14f));
    g.fillPath (fill);
    g.setColour (theme::red);
    g.strokePath (total, juce::PathStrokeType (1.8f));

    for (int b = 0; b < kf::fxextra::kEqBands; ++b)
    {
        if (! used (b)) continue;
        const auto n = nodeOf (b);
        const float rad = b == sel ? 9.0f : (b == hot ? 8.0f : 7.0f);
        const auto col = eqTypeColour ((int) std::lround (get (b, 1)));
        const float a = on (b) ? 1.0f : 0.35f;
        g.setColour (col.darker (0.5f).withAlpha (a));
        g.fillEllipse (n.x - rad, n.y - rad, rad * 2.0f, rad * 2.0f);
        g.setColour ((b == sel ? juce::Colours::white : col).withAlpha (a));
        g.drawEllipse (n.x - rad, n.y - rad, rad * 2.0f, rad * 2.0f, b == sel ? 1.8f : 1.2f);
        g.setFont (theme::mono (10.0f, true));
        g.drawText (juce::String (b + 1), (int) (n.x - rad), (int) (n.y - rad), (int) (rad * 2.0f), (int) (rad * 2.0f), juce::Justification::centred);
    }
    g.restoreState();

    // band chips
    int slot = 0;
    for (int b = 0; b < kf::fxextra::kEqBands; ++b)
    {
        if (! used (b)) continue;
        const auto r = chipRect (slot++).toFloat();
        g.setColour (b == sel ? theme::red.withAlpha (0.55f) : juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (eqTypeColour ((int) std::lround (get (b, 1))).withAlpha (on (b) ? 1.0f : 0.3f));
        g.fillRect (r.getX() + 3, r.getBottom() - 4, r.getWidth() - 6, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (on (b) ? 0.9f : 0.4f));
        g.setFont (theme::mono (10.0f, true));
        g.drawText (juce::String (b + 1), r.toNearestInt(), juce::Justification::centred);
    }
    if (slot == 0)
    {
        g.setColour (theme::dim);
        g.setFont (theme::mono (10.0f, false));
        g.drawText ("No bands: double-click the curve, use + BAND or load a preset.", chipRow.withTrimmedRight (170), juce::Justification::centredLeft);
    }
    g.setColour (theme::dim);
    g.setFont (theme::mono (10.0f, false));
    g.drawText ("drag = move   wheel = Q   double click = new band   right click = menu", graph.reduced (6, 4).removeFromTop (12), juce::Justification::topRight);
}

void EqPanel::typeMenu()
{
    if (sel < 0) return;
    juce::PopupMenu m;
    for (int t = 0; t < kf::fxextra::kEqTypes; ++t) m.addItem (t + 1, kf::fxextra::eqTypeName (t), true, (int) std::lround (get (sel, 1)) == t);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&typeBtn), [this] (int r)
    {
        if (r <= 0 || sel < 0) return;
        c.checkpoint();
        setBand (sel, 1, (float) (r - 1), false);
        if (kf::fxextra::eqIsComb (r - 1) && get (sel, 3) == 0.0f) setBand (sel, 3, 6.0f, false);
        refresh();
    });
}

void EqPanel::addMenu()
{
    juce::PopupMenu m;
    for (int t = 0; t < kf::fxextra::kEqTypes; ++t) m.addItem (t + 1, juce::String ("Add ") + kf::fxextra::eqTypeName (t));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn), [this] (int r) { if (r > 0) addBand (r - 1, 1000.0, 0.0); });
}

void EqPanel::presetMenu()
{
    juce::PopupMenu m;
    for (int i = 0; i < kf::fxextra::kEqPresets; ++i) { m.addItem (i + 1, kf::fxextra::eqPresetName (i)); if (i == 0) m.addSeparator(); }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [this] (int r)
    {
        if (r <= 0) return;
        c.checkpoint();
        std::vector<float> d;
        kf::fxextra::eqPreset (r - 1, d);
        c.edit ([d] (kf::FxSlot& x) { x.data = d; }, false);
        sel = 0;
        refresh();
    });
}

void EqPanel::bandMenu (int b)
{
    juce::PopupMenu m;
    m.addItem (1, on (b) ? "Switch off" : "Switch on");
    m.addItem (2, "Duplicate", firstFree() >= 0);
    m.addItem (3, "Delete");
    m.showMenuAsync ({}, [this, b] (int r)
    {
        if (r == 1) { c.checkpoint(); setBand (b, 0, on (b) ? -1.0f : 1.0f, false); }
        else if (r == 2)
        {
            const int n = firstFree();
            if (n < 0) return;
            c.checkpoint();
            std::array<float, 8> v {};
            for (int k = 0; k < 8; ++k) v[(size_t) k] = get (b, k);
            c.edit ([n, v] (kf::FxSlot& x) { kf::fxextra::eqSetBand (x.data, n, (int) v[1], v[2], v[3], v[4], (int) v[5], v[6], (int) v[7]); }, false);
            sel = n;
        }
        else if (r == 3) { c.checkpoint(); setBand (b, 0, 0.0f, false); }
        refresh();
    });
}

void EqPanel::mouseMove (const juce::MouseEvent& e)
{
    const int h = hit (e.position);
    if (h != hot) { hot = h; repaint(); }
}

void EqPanel::mouseDown (const juce::MouseEvent& e)
{
    const int chip = chipAt (e.getPosition());
    if (chip >= 0)
    {
        sel = chip;
        if (e.mods.isPopupMenu()) bandMenu (chip);
        refresh();
        return;
    }
    if (! graph.contains (e.getPosition())) return;
    const int h = hit (e.position);
    if (h >= 0)
    {
        sel = h;
        if (e.mods.isPopupMenu()) { bandMenu (h); return; }
        c.checkpoint();
        drag = h;
        refresh();
    }
}

void EqPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (drag < 0) return;
    const auto sc = kf::fxextra::eqScale (*c.slot());
    const int type = (int) std::lround (get (drag, 1));
    const float f = (float) juce::jlimit (20.0, 20000.0, hzOf ((float) e.x) / sc.shift);
    const bool hasGain = kf::fxextra::eqHasGain (type) && sc.gain > 0.05;
    const float g = hasGain ? (float) juce::jlimit (-24.0, 24.0, dbOf ((float) e.y) / sc.gain) : 0.0f;
    const int b = drag;
    c.edit ([b, f, g, hasGain] (kf::FxSlot& x)      // one edit (one coalesced re-render) per mouse move
    {
        const size_t need = (size_t) kf::fxextra::kEqBands * kf::fxextra::kEqStride;
        if (x.data.size() < need) x.data.resize (need, 0.0f);
        x.data[(size_t) (b * kf::fxextra::kEqStride + 2)] = f;
        if (hasGain) x.data[(size_t) (b * kf::fxextra::kEqStride + 3)] = g;
    }, false);
    refresh();
}

void EqPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! graph.contains (e.getPosition()) || hit (e.position) >= 0) return;
    const auto sc = kf::fxextra::eqScale (*c.slot());
    addBand (kf::fxextra::EqBell, hzOf ((float) e.x) / sc.shift, sc.gain > 0.05 ? dbOf ((float) e.y) / sc.gain : 0.0);
}

void EqPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int h = hit (e.position);
    const int b = h >= 0 ? h : sel;
    if (b < 0 || ! used (b)) return;
    sel = b;
    setBand (b, 4, juce::jlimit (0.1f, 30.0f, get (b, 4) * std::exp (w.deltaY * 0.8f)), false);
    refresh();
}

// ============================================================== Multiband ===
MultibandPanel::MultibandPanel (FxContext& ctx) : c (ctx)
{
    static const char* const nm[9] = { "GAIN", "GAIN", "GAIN", "UP", "UP", "UP", "DOWN", "DOWN", "DOWN" };
    for (int i = 0; i < 9; ++i)
    {
        auto& k = knobs[(size_t) i];
        styleSlider (k.s, k.l, nm[i]);
        if (i < 3)
        {
            k.s.setRange (-12.0, 12.0, 0.1);
            k.s.setDoubleClickReturnValue (true, 0.0);
            k.s.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
        }
        else
        {
            k.s.setRange (0.0, 1.0, 0.001);
            k.s.setDoubleClickReturnValue (true, 1.0);
            k.s.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
        }
        // data layout: gain L M H, up L M H, down L M H, so the knob index is the data index
        const int di = i < 3 ? i : (i < 6 ? i : i);
        k.s.onDragStart = [this] { c.checkpoint(); };
        k.s.onValueChange = [this, &k, di] { if (! updating) setData (di, (float) k.s.getValue(), false); };
        addAndMakeVisible (k.s);
        addAndMakeVisible (k.l);
    }
    linear.setClickingTogglesState (true);
    linear.onClick = [this] { if (! updating) setData (9, linear.getToggleState() ? 1.0f : 0.0f, true); };
    addAndMakeVisible (linear);
}

void MultibandPanel::setData (int i, float v, bool undoable)
{
    c.edit ([i, v] (kf::FxSlot& x)
    {
        if ((int) x.data.size() < kf::fxextra::kMbData) { const std::vector<float> d { 0, 0, 0, 1, 1, 1, 1, 1, 1, 0 }; x.data.resize (kf::fxextra::kMbData); for (size_t k = 0; k < d.size(); ++k) x.data[k] = d[k]; }
        x.data[(size_t) i] = v;
    }, undoable);
}

float MultibandPanel::xOf (float hz) const { return xForHz (hz, graph); }
float MultibandPanel::hzOf (float x) const { return hzForX (x, graph); }

void MultibandPanel::refresh()
{
    const auto* x = c.slot();
    if (! x) return;
    const juce::ScopedValueSetter<bool> guard (updating, true);
    for (int i = 0; i < 9; ++i)
    {
        const float def = i < 3 ? 0.0f : 1.0f;
        knobs[(size_t) i].s.setValue (dataAt (x, i, def), juce::dontSendNotification);
        knobs[(size_t) i].s.updateText();
    }
    linear.setToggleState (dataAt (x, 9, 0.0f) > 0.5f, juce::dontSendNotification);
    repaint();
}

void MultibandPanel::signalsChanged()
{
    specIn = c.in.empty() ? std::vector<float>() : kf::fxextra::spectrumDb (c.in, c.sr, 160);
    specOut = c.out.empty() ? std::vector<float>() : kf::fxextra::spectrumDb (c.out, c.sr, 160);
    repaint();
}

void MultibandPanel::resized()
{
    auto b = getLocalBounds();
    auto bottom = b.removeFromBottom (112);
    b.removeFromBottom (6);
    graph = b;
    auto top = bottom.removeFromTop (20);
    linear.setBounds (top.removeFromRight (120));
    const int w = bottom.getWidth() / 3;
    for (int band = 0; band < 3; ++band)
    {
        auto cell = bottom.removeFromLeft (w).reduced (4, 0);
        const int cw = cell.getWidth() / 3;
        const int idx[3] = { band, 3 + band, 6 + band };
        for (int k = 0; k < 3; ++k)
        {
            auto kc = cell.removeFromLeft (cw);
            knobs[(size_t) idx[k]].l.setBounds (kc.removeFromTop (14));
            knobs[(size_t) idx[k]].s.setBounds (kc);
        }
    }
}

void MultibandPanel::paint (juce::Graphics& g)
{
    const auto* x = c.slot();
    if (! x) return;
    paintBack (g, graph);
    g.saveState();
    g.reduceClipRegion (graph);
    paintFreqGrid (g, graph);
    const float xl = 40.0f * std::pow (10.0f, x->p[2]);
    const float xh = std::max (1000.0f * std::pow (10.0f, x->p[3]), xl * 1.5f);
    const float x1 = xOf (xl), x2 = xOf (xh);
    const juce::Colour cols[3] = { juce::Colour (0xffd2452f), juce::Colour (0xffe0a040), juce::Colour (0xff5aa8c8) };
    const float edges[4] = { (float) graph.getX(), x1, x2, (float) graph.getRight() };
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (cols[i].withAlpha (0.10f));
        g.fillRect (juce::Rectangle<float> (edges[i], (float) graph.getY(), edges[i + 1] - edges[i], (float) graph.getHeight()));
    }
    paintSpectrum (g, specIn, graph, theme::dim, 0.25f);
    paintSpectrum (g, specOut, graph, theme::red, 0.12f);
    for (float lx : { x1, x2 })
    {
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawVerticalLine ((int) lx, (float) graph.getY(), (float) graph.getBottom());
        g.fillRoundedRectangle (lx - 4.0f, (float) graph.getCentreY() - 10.0f, 8.0f, 20.0f, 2.0f);
    }
    g.restoreState();
    g.setFont (theme::condensed (12.0f));
    static const char* const bn[3] = { "LOW", "MID", "HIGH" };
    auto cell = getLocalBounds().removeFromBottom (112).withTrimmedTop (0);
    const int w = cell.getWidth() / 3;
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (cols[i]);
        g.drawText (bn[i], cell.getX() + i * w + 6, cell.getY(), 60, 20, juce::Justification::centredLeft);
    }
}

void MultibandPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto* x = c.slot();
    if (! x || ! graph.contains (e.getPosition())) return;
    const float xl = 40.0f * std::pow (10.0f, x->p[2]);
    const float xh = std::max (1000.0f * std::pow (10.0f, x->p[3]), xl * 1.5f);
    const float d1 = std::fabs (xOf (xl) - (float) e.x), d2 = std::fabs (xOf (xh) - (float) e.x);
    if (std::min (d1, d2) > 14.0f) return;
    drag = d1 <= d2 ? 0 : 1;
    c.checkpoint();
}

void MultibandPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (drag < 0) return;
    const float hz = hzOf ((float) e.x);
    const int which = drag;
    c.edit ([which, hz] (kf::FxSlot& x)
    {
        // X-LOW 40..400 Hz, X-HIGH 1k..10k Hz, both log mapped
        const float n = which == 0 ? std::log10 (juce::jlimit (40.0f, 400.0f, hz) / 40.0f) : std::log10 (juce::jlimit (1000.0f, 10000.0f, hz) / 1000.0f);
        x.p[(size_t) (2 + which)] = juce::jlimit (0.0f, 1.0f, n);
    }, false);
    refresh();
}

// ============================================================ Curve Shaper ===
ShaperPanel::ShaperPanel (FxContext& ctx) : c (ctx)
{
    for (auto* b : { &saveBtn, &resetBtn, &straightBtn, &flipBtn, &revBtn }) addAndMakeVisible (*b);
    straightBtn.setTooltip ("Make every line between the points straight");
    flipBtn.setTooltip ("Turn the curve upside down around unity gain");
    revBtn.setTooltip ("Mirror the curve in time");
    straightBtn.onClick = [this] { modify ([] (Nodes& n) { for (auto& p : n) p.t = 0.0f; }); };
    flipBtn.onClick = [this] { modify ([] (Nodes& n) { for (auto& p : n) p.y = 1.0f - p.y; }); };
    revBtn.onClick = [this] { modify ([] (Nodes& n)
    {
        std::reverse (n.begin(), n.end());
        for (auto& p : n) p.x = 1.0f - p.x;
        for (size_t i = 0; i + 1 < n.size(); ++i) n[i].t = -n[i + 1].t;   // the bend belongs to the other end of the line now
        n.back().t = 0.0f;
    }); };
    resetBtn.onClick = [this] { c.checkpoint(); setNodes ({ { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.5f, 0.0f } }); selNode = -1; };
    saveBtn.onClick = [this]
    {
        auto* w = new juce::AlertWindow ("Save shape", "Name of the shape:", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", "", "");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<ShaperPanel> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            if (r != 1 || safe == nullptr) return;
            const auto name = w->getTextEditorContents ("name").trim();
            const auto* x = safe->c.slot();
            if (name.isEmpty() || ! x || (int) x->data.size() < kf::fxextra::kCurvePoints) return;
            safe->c.proc.saveUserShape (name, std::vector<float> (x->data.begin(), x->data.begin() + kf::fxextra::kCurvePoints));
            safe->rebuildShapes();
            safe->repaint();
        }), true);
    };
    rebuildShapes();
}

ShaperPanel::Nodes ShaperPanel::nodes() const
{
    const auto* x = c.slot();
    return x ? kf::fxextra::curveNodes (x->data) : Nodes();
}

void ShaperPanel::setNodes (const Nodes& n)
{
    c.edit ([n] (kf::FxSlot& x) { kf::fxextra::curveBake (n, x.data); }, false);
    refresh();
}

void ShaperPanel::modify (std::function<void (Nodes&)> fn)
{
    auto n = nodes();
    if (n.empty()) return;
    c.checkpoint();
    fn (n);
    setNodes (n);
}

juce::Point<float> ShaperPanel::toPixel (float x, float y) const
{
    return { (float) graph.getX() + x * (float) graph.getWidth(), (float) graph.getBottom() - y * (float) graph.getHeight() };
}

int ShaperPanel::hitNode (juce::Point<int> p, const Nodes& n) const
{
    for (int i = (int) n.size() - 1; i >= 0; --i)
        if (toPixel (n[(size_t) i].x, n[(size_t) i].y).getDistanceFrom (p.toFloat()) < 10.0f) return i;
    return -1;
}

int ShaperPanel::hitSegment (juce::Point<int> p, const Nodes& n) const
{
    for (size_t i = 0; i + 1 < n.size(); ++i)
    {
        const float mx = 0.5f * (n[i].x + n[i + 1].x);
        if (toPixel (mx, kf::fxextra::curveNodesAt (n, mx)).getDistanceFrom (p.toFloat()) < 9.0f) return (int) i;
    }
    return -1;
}

void ShaperPanel::mouseMove (const juce::MouseEvent& e)
{
    hover = graph.contains (e.getPosition()) ? e.getPosition() : juce::Point<int> (-1, -1);
    repaint (graph);
}

void ShaperPanel::rebuildShapes()
{
    list.clear();
    for (int i = 0; i < kf::fxextra::kCurvePresets; ++i)
    {
        Shape s; s.name = kf::fxextra::curvePresetName (i);
        kf::fxextra::curvePreset (i, s.table);
        list.push_back (std::move (s));
    }
    for (auto& n : c.proc.listUserShapes())
    {
        Shape s; s.name = n; s.user = true;
        if (c.proc.loadUserShape (n, s.table)) list.push_back (std::move (s));
    }
}

void ShaperPanel::refresh() { repaint(); }

void ShaperPanel::resized()
{
    auto b = getLocalBounds();
    shapes = b.removeFromBottom (92);
    b.removeFromBottom (6);
    auto top = b.removeFromTop (24);
    resetBtn.setBounds (top.removeFromRight (64));
    top.removeFromRight (4);
    saveBtn.setBounds (top.removeFromRight (96));
    top.removeFromRight (10);
    revBtn.setBounds (top.removeFromRight (74));
    top.removeFromRight (4);
    flipBtn.setBounds (top.removeFromRight (56));
    top.removeFromRight (4);
    straightBtn.setBounds (top.removeFromRight (80));
    b.removeFromTop (4);
    graph = b;
}

juce::Rectangle<int> ShaperPanel::thumb (int i) const
{
    const int tw = 74, th = 40, gp = 4;
    const int cols = std::max (1, shapes.getWidth() / (tw + gp));
    const int col = i % cols, row = i / cols;
    return { shapes.getX() + col * (tw + gp), shapes.getY() + row * (th + gp), tw, th };
}

void ShaperPanel::paint (juce::Graphics& g)
{
    const auto* x = c.slot();
    if (! x) return;
    g.setColour (theme::dim);
    g.setFont (theme::condensed (12.0f).withExtraKerningFactor (0.06f));
    g.drawText ("CLICK = ADD POINT  |  DRAG LINE = BEND  |  RIGHT = REMOVE", getLocalBounds().removeFromTop (24).withTrimmedRight (440), juce::Justification::centredLeft);
    paintBack (g, graph);
    g.saveState();
    g.reduceClipRegion (graph);
    const float pk = peakOf (c.in, c.out);
    paintWave (g, c.in, graph, pk, theme::dim.withAlpha (0.5f));
    paintWave (g, c.out, graph, pk, theme::red.withAlpha (0.55f));
    g.setColour (juce::Colours::white.withAlpha (0.2f));
    g.drawHorizontalLine (graph.getCentreY(), (float) graph.getX(), (float) graph.getRight());

    const auto nd = kf::fxextra::curveNodes (x->data);
    const juce::Colour amber (0xffe0a040);
    juce::Path p;
    const int steps = std::max (32, graph.getWidth() / 2);
    for (int i = 0; i <= steps; ++i)
    {
        const float f = (float) i / (float) steps;
        const auto pt = toPixel (f, kf::fxextra::curveNodesAt (nd, f));
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    juce::Path fill (p);
    fill.lineTo ((float) graph.getRight(), (float) graph.getBottom());
    fill.lineTo ((float) graph.getX(), (float) graph.getBottom());
    fill.closeSubPath();
    g.setColour (amber.withAlpha (0.12f));
    g.fillPath (fill);
    g.setColour (amber);
    g.strokePath (p, juce::PathStrokeType (2.0f));

    // axes: time in ms along the bottom, gain on the right (the middle line is unity)
    const double lenMs = c.in.empty() ? 400.0 : (double) c.in.size() / c.sr * 1000.0;
    double step = 1000.0;
    for (double st : { 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0 }) if (lenMs / st <= 8.0) { step = st; break; }
    g.setFont (theme::mono (10.0f, false));
    for (double ms = step; ms < lenMs; ms += step)
    {
        const int tx = graph.getX() + (int) std::lround (ms / lenMs * graph.getWidth());
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine (tx, (float) graph.getY(), (float) graph.getBottom());
        g.setColour (theme::dim);
        g.drawText (juce::String ((int) ms) + " ms", tx + 2, graph.getBottom() - 13, 50, 12, juce::Justification::left);
    }
    g.setColour (theme::dim);
    g.drawText ("x2", graph.getRight() - 34, graph.getY() + 2, 30, 12, juce::Justification::right);
    g.drawText ("x1", graph.getRight() - 34, graph.getCentreY() - 13, 30, 12, juce::Justification::right);
    g.drawText ("0", graph.getRight() - 34, graph.getBottom() - 26, 30, 12, juce::Justification::right);

    // bend handles in the middle of each line, then the points
    for (size_t i = 0; i + 1 < nd.size(); ++i)
    {
        if (std::fabs (nd[i + 1].y - nd[i].y) < 0.01f) continue;
        const float mx = 0.5f * (nd[i].x + nd[i + 1].x);
        const auto hp = toPixel (mx, kf::fxextra::curveNodesAt (nd, mx));
        juce::Path d;
        d.addQuadrilateral (hp.x, hp.y - 5.0f, hp.x + 5.0f, hp.y, hp.x, hp.y + 5.0f, hp.x - 5.0f, hp.y);
        g.setColour (amber.withAlpha (dragSeg == (int) i ? 0.9f : 0.35f));
        g.fillPath (d);
        g.setColour (amber);
        g.strokePath (d, juce::PathStrokeType (1.0f));
    }
    for (int i = 0; i < (int) nd.size(); ++i)
    {
        const auto pt = toPixel (nd[(size_t) i].x, nd[(size_t) i].y);
        const bool on = i == selNode || i == dragNode;
        g.setColour (on ? theme::red : juce::Colour (0xff201410));
        g.fillEllipse (pt.x - 6.0f, pt.y - 6.0f, 12.0f, 12.0f);
        g.setColour (on ? juce::Colours::white : amber);
        g.drawEllipse (pt.x - 6.0f, pt.y - 6.0f, 12.0f, 12.0f, 1.6f);
    }
    if (hover.x >= 0)
    {
        const float f = (float) (hover.x - graph.getX()) / (float) graph.getWidth();
        const float gn = 2.0f * kf::fxextra::curveNodesAt (nd, f);
        const juce::String db = gn < 0.001f ? juce::String ("-inf dB") : juce::String (20.0f * std::log10 (gn), 1) + " dB";
        g.setColour (juce::Colours::white.withAlpha (0.2f));
        g.drawVerticalLine (hover.x, (float) graph.getY(), (float) graph.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.setFont (theme::mono (11.0f, true));
        g.drawText (juce::String ((int) std::lround (f * lenMs)) + " ms   x" + juce::String (gn, 2) + "   " + db, graph.reduced (8, 4).removeFromTop (14), juce::Justification::topLeft);
    }
    g.restoreState();

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto r = thumb (i);
        if (r.getBottom() > shapes.getBottom()) break;
        paintBack (g, r);
        juce::Path tp;
        const auto& tb = list[(size_t) i].table;
        for (size_t k = 0; k < tb.size(); ++k)
        {
            const float px = (float) r.getX() + 4.0f + (float) (r.getWidth() - 8) * (float) k / (float) (tb.size() - 1);
            const float py = (float) r.getBottom() - 4.0f - tb[k] * (float) (r.getHeight() - 8);
            if (k == 0) tp.startNewSubPath (px, py); else tp.lineTo (px, py);
        }
        g.setColour (list[(size_t) i].user ? theme::red : amber);
        g.strokePath (tp, juce::PathStrokeType (1.2f));
        g.setColour (theme::dim);
        g.setFont (theme::condensed (10.0f));
        g.drawText (list[(size_t) i].name, r.reduced (3, 1), juce::Justification::topLeft, true);
    }
}

void ShaperPanel::mouseDown (const juce::MouseEvent& e)
{
    if (shapes.contains (e.getPosition()))
    {
        for (int i = 0; i < (int) list.size(); ++i)
        {
            const auto r = thumb (i);
            if (r.getBottom() > shapes.getBottom() || ! r.contains (e.getPosition())) continue;
            if (e.mods.isPopupMenu())
            {
                if (! list[(size_t) i].user) return;
                juce::PopupMenu m;
                m.addItem (1, "Delete \"" + list[(size_t) i].name + "\"");
                const auto name = list[(size_t) i].name;
                juce::Component::SafePointer<ShaperPanel> safe (this);
                m.showMenuAsync ({}, [safe, name] (int id)
                {
                    if (id == 1 && safe != nullptr) { safe->c.proc.deleteUserShape (name); safe->rebuildShapes(); safe->repaint(); }
                });
            }
            else
            {
                c.checkpoint();
                selNode = -1;
                setNodes (kf::fxextra::curveFit (list[(size_t) i].table));
            }
            return;
        }
        return;
    }
    if (! graph.contains (e.getPosition())) return;
    auto nd = nodes();
    if (nd.empty()) return;
    c.checkpoint();
    const int hn = hitNode (e.getPosition(), nd);
    if (e.mods.isPopupMenu())
    {
        if (hn > 0 && hn + 1 < (int) nd.size()) { nd.erase (nd.begin() + hn); selNode = -1; setNodes (nd); }
        return;
    }
    if (hn >= 0) { selNode = dragNode = hn; repaint(); return; }
    const int hs = hitSegment (e.getPosition(), nd);
    if (hs >= 0) { dragSeg = hs; repaint(); return; }
    if ((int) nd.size() >= kf::fxextra::kCurveMaxNodes) return;
    // a click on empty space adds a point there and picks it up
    const float fx = juce::jlimit (0.01f, 0.99f, (float) (e.x - graph.getX()) / (float) graph.getWidth());
    const float fy = juce::jlimit (0.0f, 1.0f, (float) (graph.getBottom() - e.y) / (float) graph.getHeight());
    kf::fxextra::CurveNode nn { fx, fy, 0.0f };
    size_t at = 1;
    while (at < nd.size() - 1 && nd[at].x < fx) ++at;
    nd.insert (nd.begin() + (long) at, nn);
    selNode = dragNode = (int) at;
    setNodes (nd);
}

void ShaperPanel::mouseDrag (const juce::MouseEvent& e)
{
    auto nd = nodes();
    if (nd.empty()) return;
    hover = e.getPosition();
    float fy = juce::jlimit (0.0f, 1.0f, (float) (graph.getBottom() - e.y) / (float) graph.getHeight());
    if (std::fabs (fy - 0.5f) < 0.012f) fy = 0.5f;                  // snaps to unity gain
    if (dragNode >= 0 && dragNode < (int) nd.size())
    {
        auto& n = nd[(size_t) dragNode];
        n.y = fy;
        if (dragNode > 0 && dragNode + 1 < (int) nd.size())
        {
            const float fx = (float) (e.x - graph.getX()) / (float) graph.getWidth();
            n.x = juce::jlimit (nd[(size_t) dragNode - 1].x + 0.004f, nd[(size_t) dragNode + 1].x - 0.004f, fx);
        }
        setNodes (nd);
    }
    else if (dragSeg >= 0 && dragSeg + 1 < (int) nd.size())
    {
        // bend: the middle of the line follows the mouse height
        const float y0 = nd[(size_t) dragSeg].y, y1 = nd[(size_t) dragSeg + 1].y;
        if (std::fabs (y1 - y0) > 0.01f)
        {
            const float frac = juce::jlimit (0.03f, 0.97f, (fy - y0) / (y1 - y0));
            const float k = std::log (frac) / std::log (0.5f);
            nd[(size_t) dragSeg].t = juce::jlimit (-1.0f, 1.0f, std::log2 (k) / 2.5f);
            setNodes (nd);
        }
    }
}

void ShaperPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! graph.contains (e.getPosition())) return;
    auto nd = nodes();
    const int hn = hitNode (e.getPosition(), nd);
    if (hn > 0 && hn + 1 < (int) nd.size())
    {
        c.checkpoint();
        nd.erase (nd.begin() + hn);
        selNode = dragNode = -1;
        setNodes (nd);
    }
    else
    {
        const int hs = hitSegment (e.getPosition(), nd);
        if (hs >= 0) { c.checkpoint(); nd[(size_t) hs].t = 0.0f; setNodes (nd); }   // double click on the bend handle straightens the line
    }
}

// =================================================== Filters / Transient / Finisher
GraphPanel::GraphPanel (FxContext& ctx, Kind k) : c (ctx), kind (k)
{
    for (auto* b : { &toggleA, &toggleB })
    {
        b->setClickingTogglesState (true);
        addChildComponent (*b);
    }
    toggleA.onClick = [this]
    {
        const bool v = toggleA.getToggleState();
        c.edit ([v] (kf::FxSlot& x) { if (x.data.empty()) x.data.assign (2, 1.0f); x.data[0] = v ? 1.0f : 0.0f; }, true);
        refresh();
    };
    toggleB.onClick = [this]
    {
        const bool v = toggleB.getToggleState();
        c.edit ([v] (kf::FxSlot& x) { if (x.data.size() < 2) x.data.resize (2, 1.0f); x.data[1] = v ? 1.0f : 0.0f; }, true);
        refresh();
    };
}

void GraphPanel::refresh()
{
    const auto* x = c.slot();
    if (! x) return;
    if (kind == Filters) spec = kf::fxextra::filtersResponseDb (*x, 200, c.sr);
    toggleA.setButtonText (kind == Filters ? "INVERT POLARITY" : "BOOST BASS");
    toggleB.setButtonText ("CLIP");
    toggleA.setVisible (kind != Transient);
    toggleB.setVisible (kind == Finisher);
    toggleA.setToggleState (kind == Filters ? dataAt (x, 0, 0.0f) > 0.5f : dataAt (x, 0, 1.0f) > 0.5f, juce::dontSendNotification);
    toggleB.setToggleState (dataAt (x, 1, 1.0f) > 0.5f, juce::dontSendNotification);
    repaint();
}

void GraphPanel::resized()
{
    auto b = getLocalBounds().removeFromBottom (26);
    toggleA.setBounds (b.removeFromLeft (140));
    b.removeFromLeft (6);
    toggleB.setBounds (b.removeFromLeft (90));
}

void GraphPanel::paint (juce::Graphics& g)
{
    const auto* x = c.slot();
    if (! x) return;
    auto r = getLocalBounds();
    if (kind != Transient) r.removeFromBottom (32);
    paintBack (g, r);
    g.saveState();
    g.reduceClipRegion (r);
    if (kind == Filters)
    {
        paintFreqGrid (g, r);
        auto yOfDb = [&] (float db) { return (float) r.getBottom() - (juce::jlimit (-30.0f, 24.0f, db) + 30.0f) / 54.0f * (float) r.getHeight(); };
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawHorizontalLine ((int) yOfDb (0.0f), (float) r.getX(), (float) r.getRight());
        juce::Path p;
        for (size_t i = 0; i < spec.size(); ++i)
        {
            const float px = (float) r.getX() + (float) r.getWidth() * (float) i / (float) (spec.size() - 1);
            if (i == 0) p.startNewSubPath (px, yOfDb (spec[i])); else p.lineTo (px, yOfDb (spec[i]));
        }
        juce::Path fill (p);
        fill.lineTo ((float) r.getRight(), (float) r.getBottom());
        fill.lineTo ((float) r.getX(), (float) r.getBottom());
        fill.closeSubPath();
        g.setColour (theme::red.withAlpha (0.18f));
        g.fillPath (fill);
        g.setColour (theme::red);
        g.strokePath (p, juce::PathStrokeType (1.8f));
        const float cx = xForHz (20.0f * std::pow (1000.0f, x->p[0]), r);
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.fillEllipse (cx - 5.0f, yOfDb (0.0f) - 5.0f, 10.0f, 10.0f);
    }
    else
    {
        const float pk = peakOf (c.in, c.out);
        paintWave (g, c.in, r, pk, theme::dim.withAlpha (0.55f));
        paintWave (g, c.out, r, pk, theme::red.withAlpha (0.6f));
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawHorizontalLine (r.getCentreY(), (float) r.getX(), (float) r.getRight());
        g.setColour (theme::dim);
        g.setFont (theme::mono (10.0f, false));
        g.drawText (kind == Transient ? "grey = in   red = out" : "grey = in   red = after bass boost and clip", r.reduced (6, 4).removeFromTop (12), juce::Justification::topRight);
    }
    g.restoreState();
}

void GraphPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (kind != Filters) return;
    auto r = getLocalBounds();
    r.removeFromBottom (32);
    const float hz = hzForX ((float) e.x, r);
    const float n0 = juce::jlimit (0.0f, 1.0f, std::log (hz / 20.0f) / std::log (1000.0f));
    const float n1 = juce::jlimit (0.0f, 1.0f, ((float) r.getBottom() - (float) e.y) / (float) r.getHeight());
    c.edit ([n0, n1] (kf::FxSlot& x) { x.p[0] = n0; x.p[1] = n1; }, false);
    refresh();
}

// ================================================================= Scope ===
ScopePanel::ScopePanel (FxContext& ctx) : c (ctx) {}

ScopePanel::Left ScopePanel::leftFor (kf::FxType t)
{
    switch (t)
    {
        case kf::FxType::Distortion: case kf::FxType::BitCrush: case kf::FxType::Clipper: case kf::FxType::Saturator:
        case kf::FxType::Waveshaper: case kf::FxType::Plasma: case kf::FxType::Console: return Transfer;
        case kf::FxType::Compressor: return Level;
        default: return Impulse;
    }
}

void ScopePanel::signalsChanged()
{
    const auto* x = c.slot();
    if (! x) return;
    left = leftFor (x->type);
    probe = kf::probeEffect (*x, c.sr, (left == Transfer ? kf::ProbeTransfer : (left == Level ? kf::ProbeLevel : kf::ProbeImpulse)) | kf::ProbeResponse);
    repaint();
}

void ScopePanel::paint (juce::Graphics& g)
{
    if (! c.slot()) return;
    auto r = getLocalBounds();
    auto l = r.removeFromLeft (r.getWidth() / 2 - 4);
    r.removeFromLeft (8);
    g.setFont (theme::condensed (11.0f).withExtraKerningFactor (0.08f));
    auto title = [&] (juce::Rectangle<int>& area, const char* t)
    {
        g.setColour (theme::dim);
        g.drawText (t, area.removeFromTop (16), juce::Justification::centredLeft);
    };
    title (l, left == Transfer ? "TRANSFER CURVE" : (left == Level ? "LEVEL IN / OUT" : "ANSWER TO A CLICK"));
    title (r, "FREQUENCY RESPONSE");
    if (left == Transfer) paintTransfer (g, l);
    else if (left == Level) paintLevel (g, l);
    else paintImpulse (g, l);
    paintResponse (g, r);
}

void ScopePanel::paintTransfer (juce::Graphics& g, juce::Rectangle<int> r)
{
    paintBack (g, r);
    const auto sq = r.withSizeKeepingCentre (std::min (r.getWidth(), r.getHeight()), std::min (r.getWidth(), r.getHeight())).reduced (6);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawHorizontalLine (sq.getCentreY(), (float) sq.getX(), (float) sq.getRight());
    g.drawVerticalLine (sq.getCentreX(), (float) sq.getY(), (float) sq.getBottom());
    g.drawRect (sq);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawLine ((float) sq.getX(), (float) sq.getBottom(), (float) sq.getRight(), (float) sq.getY(), 1.0f);
    if (probe.transfer.size() != 65) return;
    juce::Path p;
    for (int i = 0; i < 65; ++i)
    {
        const float px = (float) sq.getX() + (float) sq.getWidth() * (float) i / 64.0f;
        const float py = (float) sq.getCentreY() - juce::jlimit (-1.2f, 1.2f, probe.transfer[(size_t) i]) * 0.5f * (float) sq.getHeight();
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.saveState();
    g.reduceClipRegion (sq);
    g.setColour (theme::red);
    g.strokePath (p, juce::PathStrokeType (2.0f));
    g.restoreState();
    g.setColour (theme::dim);
    g.setFont (theme::mono (10.0f, false));
    g.drawText ("in", sq.getRight() - 24, sq.getCentreY() + 2, 22, 11, juce::Justification::right);
    g.drawText ("out", sq.getCentreX() + 3, sq.getY() + 1, 30, 11, juce::Justification::left);
}

void ScopePanel::paintLevel (juce::Graphics& g, juce::Rectangle<int> r)
{
    paintBack (g, r);
    const auto sq = r.withSizeKeepingCentre (std::min (r.getWidth(), r.getHeight()), std::min (r.getWidth(), r.getHeight())).reduced (8);
    auto X = [&] (float db) { return (float) sq.getX() + (float) sq.getWidth() * (db + 60.0f) / 60.0f; };
    auto Y = [&] (float db) { return (float) sq.getBottom() - (float) sq.getHeight() * (juce::jlimit (-60.0f, 6.0f, db) + 60.0f) / 66.0f; };
    g.setFont (theme::mono (9.0f, false));
    for (float db : { -48.0f, -36.0f, -24.0f, -12.0f, 0.0f })
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) X (db), (float) sq.getY(), (float) sq.getBottom());
        g.drawHorizontalLine ((int) Y (db), (float) sq.getX(), (float) sq.getRight());
        g.setColour (theme::dim);
        g.drawText (juce::String ((int) db), (int) X (db) - 12, sq.getBottom() + 0, 24, 10, juce::Justification::centred);
    }
    g.setColour (juce::Colours::white.withAlpha (0.2f));
    g.drawLine (X (-60.0f), Y (-60.0f), X (0.0f), Y (0.0f), 1.0f);      // unity
    if (probe.level.size() != 16) return;
    juce::Path p;
    for (int i = 0; i < 16; ++i)
    {
        const float px = X (-60.0f + 4.0f * (float) i), py = Y (probe.level[(size_t) i]);
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.saveState();
    g.reduceClipRegion (sq.expanded (2));
    g.setColour (theme::red);
    g.strokePath (p, juce::PathStrokeType (2.0f));
    g.restoreState();
}

void ScopePanel::paintImpulse (juce::Graphics& g, juce::Rectangle<int> r)
{
    paintBack (g, r);
    auto a = r.reduced (4, 4);
    if (probe.impulse.empty()) return;
    // show as much of the answer as there is something to see: up to the last sample that is above -60 dB of the peak
    float pk = 1e-6f;
    for (float v : probe.impulse) pk = std::max (pk, std::fabs (v));
    size_t len = 512;
    for (size_t i = probe.impulse.size(); i-- > 0;) if (std::fabs (probe.impulse[i]) > pk * 0.001f) { len = std::max<size_t> (512, i + 1); break; }
    std::vector<float> w (probe.impulse.begin(), probe.impulse.begin() + (long) std::min (len, probe.impulse.size()));
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawHorizontalLine (a.getCentreY(), (float) a.getX(), (float) a.getRight());
    paintWave (g, w, a, pk, theme::red.withAlpha (0.85f));
    const double ms = (double) w.size() / c.sr * 1000.0;
    g.setColour (theme::dim);
    g.setFont (theme::mono (10.0f, false));
    g.drawText ((ms < 100.0 ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms", a.removeFromBottom (12), juce::Justification::bottomRight);
}

void ScopePanel::paintResponse (juce::Graphics& g, juce::Rectangle<int> r)
{
    paintBack (g, r);
    auto a = r.reduced (2, 4);
    if (probe.response.size() < 2) return;
    float lo = 0.0f, hi = 0.0f;
    for (float v : probe.response) { lo = std::min (lo, v); hi = std::max (hi, v); }
    lo = juce::jlimit (-60.0f, -12.0f, std::floor ((lo - 3.0f) / 12.0f) * 12.0f);
    hi = juce::jlimit (6.0f, 48.0f, std::ceil ((hi + 3.0f) / 12.0f) * 12.0f);
    auto Y = [&] (float db) { return (float) a.getBottom() - (float) a.getHeight() * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };
    g.saveState();
    g.reduceClipRegion (r);
    paintFreqGrid (g, a);
    g.setFont (theme::mono (9.0f, false));
    for (float db = std::ceil (lo / 12.0f) * 12.0f; db <= hi; db += 12.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (db == 0.0f ? 0.2f : 0.06f));
        g.drawHorizontalLine ((int) Y (db), (float) a.getX(), (float) a.getRight());
        g.setColour (theme::dim);
        g.drawText (juce::String ((int) db), a.getX() + 3, (int) Y (db) - 10, 24, 10, juce::Justification::left);
    }
    juce::Path p;
    for (size_t i = 0; i < probe.response.size(); ++i)
    {
        const float px = (float) a.getX() + (float) a.getWidth() * (float) i / (float) (probe.response.size() - 1);
        if (i == 0) p.startNewSubPath (px, Y (probe.response[i])); else p.lineTo (px, Y (probe.response[i]));
    }
    juce::Path fill (p);
    fill.lineTo ((float) a.getRight(), Y (0.0f));
    fill.lineTo ((float) a.getX(), Y (0.0f));
    fill.closeSubPath();
    g.setColour (theme::red.withAlpha (0.14f));
    g.fillPath (fill);
    g.setColour (theme::red);
    g.strokePath (p, juce::PathStrokeType (1.8f));
    g.restoreState();
}
} // namespace kfui
