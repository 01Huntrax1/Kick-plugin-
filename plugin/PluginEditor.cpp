#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace kfui
{
namespace
{
bool isAudioFile (const juce::String& path)
{
    const auto e = juce::File (path).getFileExtension().toLowerCase();
    return e == ".wav" || e == ".aif" || e == ".aiff" || e == ".flac" || e == ".ogg" || e == ".mp3";
}

bool anyAudio (const juce::StringArray& files)
{
    for (auto& f : files) if (isAudioFile (f)) return true;
    return false;
}

// decimated min/max trace of a mono buffer
void drawTrace (juce::Graphics& g, const std::vector<float>& v, juce::Rectangle<float> r, juce::Colour c, float alpha)
{
    if (v.empty() || r.getWidth() < 1.0f) return;
    g.setColour (c.withAlpha (alpha));
    const int w = (int) r.getWidth();
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f;
    const double per = (double) v.size() / std::max (1, w);
    for (int x = 0; x < w; ++x)
    {
        const size_t a = (size_t) (x * per), b = std::min (v.size(), (size_t) ((x + 1) * per) + 1);
        float lo = 0, hi = 0;
        for (size_t i = a; i < b; ++i) { lo = std::min (lo, v[i]); hi = std::max (hi, v[i]); }
        g.drawLine (r.getX() + (float) x, mid - hi * half, r.getX() + (float) x, mid - lo * half, 1.0f);
    }
}
} // namespace

namespace theme
{
void paintCard (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    njo::theme::paintCard (g, r);
    if (title.isEmpty()) return;
    g.setColour (juce::Colour (0xffe8dedb));
    g.setFont (njo::theme::impact (13.0f).withExtraKerningFactor (0.25f));
    g.drawText (title.toUpperCase(), (int) r.getX() + 16, (int) r.getY() + 8, (int) r.getWidth() - 32, 18, juce::Justification::centredLeft);
}
} // namespace theme

juce::Colour roleColour (kf::Role r)
{
    switch (r)
    {
        case kf::Role::Punch:     return juce::Colour (0xffff8a3d);
        case kf::Role::Crunch:    return juce::Colour (0xffff3b30);
        case kf::Role::Rumble:    return juce::Colour (0xff4d8dff);
        case kf::Role::Transient: return juce::Colour (0xffffd23f);
        case kf::Role::Tail:      return juce::Colour (0xffb26bff);
        case kf::Role::Count:
        default:                  return juce::Colours::grey;
    }
}

// ----------------------------------------------------------- look & feel ----
LookAndFeel::LookAndFeel()
{
    using namespace theme;
    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::TextButton::textColourOffId, juce::Colour (0xffd6cdc9));
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff17181a));
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::arrowColourId, red);
    setColour (juce::Slider::trackColourId, red.withAlpha (0.55f));
    setColour (juce::Slider::backgroundColourId, juce::Colour (0xff141517));
    setColour (juce::Slider::thumbColourId, juce::Colours::white);
    setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffff6a5c));
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, ink);
    setColour (juce::ToggleButton::tickColourId, red);
    setColour (juce::ToggleButton::textColourId, ink);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, deepRed);
    setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff141517));
    setColour (juce::ListBox::outlineColourId, line);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, ink);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff141517));
    setColour (juce::TextEditor::textColourId, ink);
    setColour (juce::TextEditor::outlineColourId, line);
    setColour (juce::ScrollBar::thumbColourId, red.withAlpha (0.6f));
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    njo::theme::paintButton (g, r, b.getToggleState(), over && b.isEnabled(), down && b.isEnabled(), 3.0f);
    if (! b.isEnabled()) { g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r, 3.0f); }
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    using namespace theme;
    auto r = b.getLocalBounds().toFloat();
    const float s = 13.0f;
    juce::Rectangle<float> box (r.getX() + 2, r.getCentreY() - s / 2, s, s);
    paintInset (g, box, 2.0f);
    if (b.getToggleState())
    {
        g.setColour (red.withAlpha (0.35f));
        g.fillRoundedRectangle (box.expanded (2.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff6a5c), box.getX(), box.getY(), juce::Colour (0xffa3140c), box.getX(), box.getBottom(), false));
        g.fillRoundedRectangle (box.reduced (2.5f), 1.5f);
    }
    g.setColour (over ? juce::Colours::white : ink);
    g.setFont (condensed (12.5f));
    g.drawText (b.getButtonText(), (int) (box.getRight() + 6), 0, b.getWidth() - (int) (box.getRight() + 6), b.getHeight(), juce::Justification::centredLeft);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s)
{
    const float d = (float) std::min (w, h) - 4.0f;
    const juce::Rectangle<float> r ((float) x + ((float) w - d) * 0.5f, (float) y + ((float) h - d) * 0.5f, d, d);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    njo::theme::paintKnob (g, r, pos, bipolar, s.isMouseOver(), s.isMouseButtonDown());
}

// ------------------------------------------------------------- waveform ----
void WaveformView::setData (CetanuProcessor::Rendered::Ptr r, const kf::KickPatch& p)
{
    data = r;
    for (int i = 0; i < kf::kMaxSlots; ++i) roles[(size_t) i] = p.slots[(size_t) i].role;
    repaint();
}

void WaveformView::drawTrace (juce::Graphics& g, const std::vector<float>& v, juce::Rectangle<float> r, juce::Colour c, float alpha)
{
    kfui::drawTrace (g, v, r, c, alpha);
}

void WaveformView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    theme::paintInset (g, r, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 2, r.getRight() - 2);
    if (data == nullptr) return;

    auto area = r.reduced (4.0f);
    if (mode != Sum)
        for (size_t i = 0; i < data->stems.size(); ++i)
            drawTrace (g, data->stems[i], area, roleColour (roles[i]), mode == Focus ? 0.28f : 0.7f);
    if (mode != Parts) drawTrace (g, data->kick, area, juce::Colours::white, 0.95f);
    else               drawTrace (g, data->kick, area, juce::Colours::white, 0.22f);

    if (data->stats.clippedSamples > 0)
    {
        g.setColour (theme::red);
        g.setFont (theme::mono (10.0f, true));
        g.drawText ("CLIP " + juce::String (data->stats.clippedSamples), getLocalBounds().reduced (8, 4), juce::Justification::topRight);
    }
}

// ---------------------------------------------------------------- meter ----
void Meter::setLevel (float peak)
{
    const float db = 20.0f * std::log10 (std::max (1e-5f, peak));
    const float n = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    level = std::max (n, level - 0.04f);
    repaint();
}

void Meter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    theme::paintInset (g, r, 2.0f);
    auto f = r.reduced (2.0f);
    f.setWidth (f.getWidth() * level);
    g.setGradientFill (juce::ColourGradient (theme::deepRed, f.getX(), 0, juce::Colour (0xffffb199), r.getRight(), 0, false));
    g.fillRect (f);
}

// ------------------------------------------------------------- slot rows ----
SlotRow::SlotRow (CetanuProcessor& p, int index, std::function<void (int)> ov, std::function<void (int)> os,
                 std::function<void (int)> orack)
    : proc (p), idx (index), openVault (std::move (ov)), openSampler (std::move (os)), openRack (std::move (orack))
{
    addAndMakeVisible (active);
    for (int i = 0; i < (int) kf::Role::Count; ++i) role.addItem (kf::roleName ((kf::Role) i), i + 1);
    for (int i = 0; i < (int) kf::FadeCurve::Count; ++i) curve.addItem (kf::fadeCurveName ((kf::FadeCurve) i), i + 1);
    source.addItem ("Synth", 1);
    source.addItem ("Sample", 2);
    addAndMakeVisible (role);
    addAndMakeVisible (curve);
    addAndMakeVisible (source);

    addBar (vol, -24.0, 10.0, 0.1, " dB");
    addBar (pitch, -24.0, 24.0, 0.01, " st");
    addBar (stretch, 0.25, 8.0, 0.01, "x", 1.0);
    addBar (fin, 0.0, 400.0, 0.5, " ms");
    addBar (fout, 0.0, 400.0, 0.5, " ms");
    addBar (len, 0.0, 2000.0, 1.0, " ms", 300.0);
    len.setTextValueSuffix ({});
    len.textFromValueFunction = [] (double v) { return v < 0.5 ? juce::String ("Auto") : juce::String ((int) std::lround (v)) + " ms"; };
    len.setTooltip ("Length of this part. Auto = as long as the part is; otherwise it is cut (with a short fade) at this time");

    for (auto* b : { &fx, &dice, &lock, &mute, &solo })
    {
        addAndMakeVisible (*b);
        if (b != &dice && b != &fx) b->setClickingTogglesState (true);
    }
    lock.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffc83d));
    source.setTooltip ("Sound source of this layer: the synth, or a sample from the Sound Vault (drop an audio file on the row to load one)");
    dice.setTooltip ("Re-roll this part (keeps its volume)");

    auto edit = [this] (std::function<void (kf::SlotParams&)> fn, bool undoable)
    {
        if (updating) return;
        proc.edit ([this, fn] (kf::KickPatch& k) { fn (k.slots[(size_t) idx]); }, undoable);
    };

    active.onClick = [this]
    {
        if (updating) return;
        const bool on = active.getToggleState();
        proc.edit ([this, on] (kf::KickPatch& k)
        {
            auto& s = k.slots[(size_t) idx];
            if (on && ! s.isSample && juce::exactlyEqual (s.f0, kf::SlotParams().f0) && s.seed == 1)
                kf::randomizeSlot (k, idx, (uint32_t) juce::Random::getSystemRandom().nextInt());
            if (on && s.isSample && s.sample == nullptr) return; // nothing to play
            s.active = on;
        });
    };
    role.onChange = [this]
    {
        if (updating) return;
        const auto r = (kf::Role) (role.getSelectedId() - 1);
        proc.edit ([this, r] (kf::KickPatch& k)
        {
            auto& s = k.slots[(size_t) idx];
            if (s.lock) return;
            s.role = r;
            if (s.isSample) return; // a sample keeps its sound; only its role (alignment) changes
            if (! s.active) s.active = true;
            kf::randomizeSlot (k, idx, (uint32_t) juce::Random::getSystemRandom().nextInt());
        });
    };
    curve.onChange = [this, edit] { const auto c = (kf::FadeCurve) (curve.getSelectedId() - 1); edit ([c] (kf::SlotParams& s) { s.fadeCurve = c; }, true); };

    auto hook = [this, edit] (juce::Slider& s, std::function<void (kf::SlotParams&, float)> set)
    {
        s.onDragStart = [this] { proc.checkpoint(); };
        s.onValueChange = [&s, edit, set] { const float v = (float) s.getValue(); edit ([set, v] (kf::SlotParams& sp) { set (sp, v); }, false); };
    };
    hook (vol, [] (kf::SlotParams& s, float v) { s.volumeDb = v; });
    hook (pitch, [] (kf::SlotParams& s, float v) { s.pitchSemis = v; });
    hook (stretch, [] (kf::SlotParams& s, float v) { s.stretch = v; });
    hook (fin, [] (kf::SlotParams& s, float v) { s.fadeInMs = v; });
    hook (fout, [] (kf::SlotParams& s, float v) { s.fadeOutMs = v; });
    hook (len, [] (kf::SlotParams& s, float v) { s.lengthMs = v; });

    source.onChange = [this]
    {
        if (updating) return;
        const bool smp = source.getSelectedId() == 2;
        if (! proc.setSlotSource (idx, smp) && openVault) openVault (idx); // no sample yet: pick one
        refresh (proc.getPatch().slots[(size_t) idx]);
    };
    fx.setTooltip ("Open the effects of this layer");
    fx.onClick = [this] { if (openRack) openRack (idx); };
    dice.onClick = [this]
    {
        if (proc.getPatch().slots[(size_t) idx].isSample) { if (openSampler) openSampler (idx); }
        else proc.randomizeSlot (idx);
    };
    lock.onClick = [this, edit] { const bool v = lock.getToggleState(); edit ([v] (kf::SlotParams& s) { s.lock = v; }, true); };
    mute.onClick = [this, edit] { const bool v = mute.getToggleState(); edit ([v] (kf::SlotParams& s) { s.mute = v; }, true); };
    solo.onClick = [this, edit] { const bool v = solo.getToggleState(); edit ([v] (kf::SlotParams& s) { s.solo = v; }, true); };
}

void SlotRow::addBar (juce::Slider& s, double lo, double hi, double step, const juce::String& suffix, double mid)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setRange (lo, hi, step);
    if (mid > 0.0) s.setSkewFactorFromMidPoint (mid);
    s.setTextValueSuffix (suffix);
    s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 18);
    s.setDoubleClickReturnValue (true, (lo <= 0.0 && hi >= 0.0 && juce::exactlyEqual (mid, 0.0)) ? 0.0 : (mid > 0.0 ? mid : lo));
    addAndMakeVisible (s);
}

void SlotRow::refresh (const kf::SlotParams& s)
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    active.setToggleState (s.active, juce::dontSendNotification);
    role.setSelectedId ((int) s.role + 1, juce::dontSendNotification);
    curve.setSelectedId ((int) s.fadeCurve + 1, juce::dontSendNotification);
    vol.setValue (s.volumeDb, juce::dontSendNotification);
    pitch.setValue (s.pitchSemis, juce::dontSendNotification);
    stretch.setValue (s.stretch, juce::dontSendNotification);
    fin.setValue (s.fadeInMs, juce::dontSendNotification);
    fout.setValue (s.fadeOutMs, juce::dontSendNotification);
    len.setValue (s.lengthMs, juce::dontSendNotification);
    len.updateText();
    lock.setToggleState (s.lock, juce::dontSendNotification);
    mute.setToggleState (s.mute, juce::dontSendNotification);
    solo.setToggleState (s.solo, juce::dontSendNotification);
    source.setSelectedId (s.isSample ? 2 : 1, juce::dontSendNotification);
    source.setTooltip (s.isSample ? juce::String ("Sample: ") + s.sampleName : juce::String ("Sound source of this layer: the synth, or a sample from the Sound Vault (drop an audio file on the row to load one)"));
    fx.setButtonText (s.rack.count > 0 ? "FX " + juce::String (s.rack.count) : juce::String ("FX"));
    fx.setToggleState (s.rack.count > 0, juce::dontSendNotification);
    dice.setButtonText (s.isSample ? "E" : "R");
    dice.setTooltip (s.isSample ? "Edit this sample (trim, pitch, stretch)" : "Re-roll this part (keeps its volume)");
    const float a = s.active ? 1.0f : 0.4f;
    for (auto* c : std::initializer_list<juce::Component*> { &role, &curve, &vol, &pitch, &stretch, &fin, &fout, &len, &dice, &lock, &mute, &solo, &source, &fx })
        c->setAlpha (a);
    role.setColour (juce::ComboBox::textColourId, roleColour (s.role));
    repaint();
}

void SlotRow::resized()
{
    auto r = getLocalBounds().reduced (0, 3);
    auto put = [&r] (juce::Component& c, int w) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); };
    put (active, wActive); put (role, wRole); put (vol, wVol); put (pitch, wPitch); put (stretch, wStretch);
    put (fin, wFin); put (fout, wFout); put (len, wLen); put (curve, wCurve);
    put (source, wSrc); put (fx, wFx); put (dice, wBtn); put (lock, wBtn); put (mute, wBtn); put (solo, wBtn);
}

bool SlotRow::isInterestedInFileDrag (const juce::StringArray& f) { return anyAudio (f); }

void SlotRow::filesDropped (const juce::StringArray& files, int, int)
{
    dropHover = false;
    for (auto& f : files)
        if (isAudioFile (f)) { proc.loadFileIntoSlot (idx, juce::File (f)); break; }
    repaint();
}

void SlotRow::paintOverChildren (juce::Graphics& g)
{
    if (! dropHover) return;
    g.setColour (theme::red.withAlpha (0.25f));
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 3.0f);
    g.setColour (theme::red);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 3.0f, 1.5f);
}

// ------------------------------------------------------------------- drag ---
void DragSource::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (hover ? 0xffff5a4a : 0xffff4a3a), r.getX(), r.getY(), juce::Colour (0xff9d130b), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::white);
    g.setFont (theme::condensed (12.0f));
    g.drawText ("DRAG KICK TO DAW", getLocalBounds(), juce::Justification::centred);
}

void DragSource::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 6) return;
    const auto file = proc.makeTempDragFile();
    if (! proc.writeKickWav (file)) return;
    if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
        c->performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

// ------------------------------------------------------------- layer rack --
RackPanel::RackPanel (CetanuProcessor& p) : proc (p), ctx (p)
{
    ctx.slot = [this]() -> const kf::FxSlot* { const auto& r = rack(); return sel < r.count ? &r.slots[(size_t) sel] : nullptr; };
    ctx.edit = [this] (std::function<void (kf::FxSlot&)> fn, bool undoable)
    {
        const int i = sel;
        edit ([i, fn] (kf::Rack& r) { if (i < r.count) fn (r.slots[(size_t) i]); }, undoable);
    };
    ctx.checkpoint = [this] { proc.checkpoint(); };
    eqPanel = std::make_unique<kfui::EqPanel> (ctx);
    mbPanel = std::make_unique<kfui::MultibandPanel> (ctx);
    shaperPanel = std::make_unique<kfui::ShaperPanel> (ctx);
    filtersPanel = std::make_unique<kfui::GraphPanel> (ctx, kfui::GraphPanel::Filters);
    transientPanel = std::make_unique<kfui::GraphPanel> (ctx, kfui::GraphPanel::Transient);
    finisherPanel = std::make_unique<kfui::GraphPanel> (ctx, kfui::GraphPanel::Finisher);
    scopePanel = std::make_unique<kfui::ScopePanel> (ctx);
    for (auto* c : std::initializer_list<juce::Component*> { eqPanel.get(), mbPanel.get(), shaperPanel.get(), filtersPanel.get(), transientPanel.get(), finisherPanel.get(), scopePanel.get() })
        addChildComponent (*c);
    for (auto* b : { &addBtn, &diceBtn, &clearBtn }) addAndMakeVisible (*b);
    addBtn.onClick = [this] { showAddMenu(); };
    diceBtn.setTooltip ("Replace this layer's effects with a random kick-friendly rack");
    diceBtn.onClick = [this] { edit ([] (kf::Rack& r) { kf::randomizeRack (r, (uint32_t) juce::Random::getSystemRandom().nextInt()); }); sel = 0; };
    clearBtn.onClick = [this] { edit ([] (kf::Rack& r) { r = kf::Rack(); }); sel = 0; };
    irBtn.setTooltip ("Pick an impulse response from the Sound Vault (Factory/Impulses has generated ones, or drop your own audio into the Vault)");
    irBtn.onClick = [this]
    {
        if (! openIrVault) return;
        const int l = layer, i = sel;
        openIrVault ([this, l, i] (const juce::String& id) { const bool ok = proc.setRackIr (l, i, id); return ok; });
    };
    irClearBtn.onClick = [this] { proc.setRackIr (layer, sel, {}); };
    irLabel.setFont (theme::condensed (13.0f));
    irLabel.setColour (juce::Label::textColourId, theme::dim);
    for (auto* c : std::initializer_list<juce::Component*> { &irBtn, &irClearBtn, &irLabel }) { addChildComponent (*c); }
    ftEditBtn.setTooltip ("Open the table editor: draw the frames of the filter table, generators, edit tools, file drop");
    ftEditBtn.onClick = [this] { if (openFtEditor) openFtEditor (layer, sel); };
    ftFileBtn.setTooltip ("Load a table: a wavetable from the Sound Vault read as spectra (Filter Table compatible) or as plain curves, or the built-in table");
    ftFileBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "Wavetable from the Sound Vault, as spectrum...");
        m.addItem (2, "File from the Sound Vault, as plain curves...");
        m.addSeparator();
        m.addItem (3, "Back to the built-in table (16 frames)");
        const int l = layer, i = sel;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&ftFileBtn), [this, l, i] (int id)
        {
            if (id == 3) proc.setRackFilterTable (l, i, {});
            else if ((id == 1 || id == 2) && openFtVault)
            {
                const bool spec = id == 1;
                openFtVault (spec, [this, l, i, spec] (const juce::String& f) { return proc.loadRackFilterTableFromVault (l, i, f, spec); });
            }
        });
    };
    ftLabel.setFont (theme::condensed (13.0f));
    ftLabel.setColour (juce::Label::textColourId, theme::dim);
    for (auto* c : std::initializer_list<juce::Component*> { &ftEditBtn, &ftFileBtn, &ftLabel }) addChildComponent (*c);

    addAndMakeVisible (modeBox);
    modeBox.onChange = [this]
    {
        if (updating) return;
        const int m = modeBox.getSelectedId() - 1, i = sel;
        edit ([i, m] (kf::Rack& r) { if (i < r.count) r.slots[(size_t) i].mode = m; });
    };

    for (int i = 0; i < kf::kFxParams; ++i)
        addKnob (knobs[(size_t) i], [i] (kf::FxSlot& x, float v) { x.p[(size_t) i] = v; }, 0.0, 1.0, 0.001);
    addKnob (mixKnob, [] (kf::FxSlot& x, float v) { x.mix = v; }, 0.0, 1.0, 0.001);
    addKnob (trimKnob, [] (kf::FxSlot& x, float v) { x.trimDb = v; }, -24.0, 12.0, 0.1);
    for (int i = 0; i < kf::kFxParams; ++i) wireMod (knobs[(size_t) i], i);
    wireMod (mixKnob, kf::kModParamMix);
    wireMod (trimKnob, kf::kModParamTrim);
    modStrip.isUsed = [this] (int src)
    {
        if (layer < 0) return false;
        for (int j = 0; j < rack().count; ++j) for (auto& a : rack().slots[(size_t) j].mods) if (a.src == src) return true;
        return false;
    };
    modStrip.onSelect = [this] (int env) { if (openMod && layer >= 0) openMod (layer, env); };
    addAndMakeVisible (modStrip);
    mixKnob.l.setText ("MIX", juce::dontSendNotification);
    trimKnob.l.setText ("TRIM", juce::dontSendNotification);
    mixKnob.s.setDoubleClickReturnValue (true, 1.0);
    trimKnob.s.setDoubleClickReturnValue (true, 0.0);
    mixKnob.s.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    trimKnob.s.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
    for (int i = 0; i < kf::kFxParams; ++i)
        knobs[(size_t) i].s.textFromValueFunction = [this, i] (double v)
        {
            const auto& r = rack();
            if (sel >= r.count) return juce::String();
            const auto& x = r.slots[(size_t) sel];
            return juce::String (kf::fxParamText (x.type, x.mode, i, (float) v));
        };
    refresh();
}

void RackPanel::addKnob (Knob& k, std::function<void (kf::FxSlot&, float)> set, double lo, double hi, double step)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setRange (lo, hi, step);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 14);
    k.s.onDragStart = [this] { proc.checkpoint(); };
    k.s.onValueChange = [this, &k, set]
    {
        if (updating) return;
        const float v = (float) k.s.getValue();
        const int i = sel;
        edit ([i, set, v] (kf::Rack& r) { if (i < r.count) set (r.slots[(size_t) i], v); }, false);
    };
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setFont (theme::condensed (11.0f));
    k.l.setColour (juce::Label::textColourId, theme::dim);
    addAndMakeVisible (k.s);
    addAndMakeVisible (k.l);
}

void RackPanel::wireMod (Knob& k, int param)
{
    k.s.canAssign = [this] { return layer >= 0 && sel < rack().count; };
    k.s.showEnvelope = [this] (int src) { if (openMod && layer >= 0) openMod (layer, src); };
    k.s.assigns = [this, param]
    {
        std::vector<kf::ModAssign> v;
        if (layer >= 0 && sel < rack().count)
            for (auto& a : rack().slots[(size_t) sel].mods) if (a.param == param) v.push_back (a);
        return v;
    };
    k.s.assign = [this, param] (int src, float amount)
    {
        const int i = sel;
        edit ([i, src, param, amount] (kf::Rack& r) { if (i < r.count) kf::modAssign (r.slots[(size_t) i].mods, src, param, amount); });
    };
    k.s.unassign = [this, param] (int src)
    {
        const int i = sel;
        edit ([i, src, param] (kf::Rack& r) { if (i < r.count) kf::modRemove (r.slots[(size_t) i].mods, src, param); });
    };
}

void RackPanel::edit (std::function<void (kf::Rack&)> fn, bool undoable)
{
    const int l = layer;
    auto f = [l, fn] (kf::KickPatch& k) { fn (l < 0 ? k.masterRack : k.slots[(size_t) l].rack); };
    if (undoable) proc.edit (f, true);
    else proc.editLive (f);
}

juce::Rectangle<int> RackPanel::rowRect (int i) const
{
    return { listCard.getX() + 10, listCard.getY() + 36 + i * 25, listCard.getWidth() - 20, 23 };
}

void RackPanel::showAddMenu()
{
    if (rack().count >= kf::kRackSlots) return;
    juce::PopupMenu m;
    std::vector<std::string> cats { "Distortion", "Analog / Console", "Filter / EQ", "Dynamics", "Modulation", "Delay / Reverb", "Creative" };
    for (const auto& c : cats)
    {
        juce::PopupMenu sub;
        for (int t = 0; t < (int) kf::FxType::Count; ++t)
            if (c == kf::fxTypeInfo ((kf::FxType) t).category) sub.addItem (t + 1, kf::fxTypeInfo ((kf::FxType) t).name);
        m.addSubMenu (c, sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn), [this] (int id)
    {
        if (id <= 0) return;
        edit ([id] (kf::Rack& r) { r.add ((kf::FxType) (id - 1)); });
        sel = std::max (0, rack().count - 1);
        refresh();
    });
}

juce::Component* RackPanel::customPage (int type)
{
    switch ((kf::FxType) type)
    {
        case kf::FxType::Equalizer:       return eqPanel.get();
        case kf::FxType::Multiband:       return mbPanel.get();
        case kf::FxType::CurveShaper:     return shaperPanel.get();
        case kf::FxType::Filters:         return filtersPanel.get();
        case kf::FxType::TransientShaper: return transientPanel.get();
        case kf::FxType::Finisher:        return finisherPanel.get();
        case kf::FxType::Distortion: case kf::FxType::BitCrush: case kf::FxType::Clipper: case kf::FxType::Compressor: case kf::FxType::Delay: case kf::FxType::Chorus:
        case kf::FxType::Flanger: case kf::FxType::Phaser: case kf::FxType::Tremolo: case kf::FxType::Reverb: case kf::FxType::Saturator: case kf::FxType::Waveshaper:
        case kf::FxType::Unison: case kf::FxType::Plasma: case kf::FxType::Granular: case kf::FxType::Warp: case kf::FxType::Filterbank: case kf::FxType::Console:
        case kf::FxType::Convolution: case kf::FxType::CloudSeed: case kf::FxType::Waveguide: case kf::FxType::Spectral: case kf::FxType::FilterTable: return scopePanel.get();
        default: return nullptr;
    }
}

void RackPanel::computeSignals()
{
    ctx.in.clear(); ctx.out.clear();
    const auto* x = ctx.slot();
    if (! x || customPage ((int) x->type) == nullptr || customPage ((int) x->type) == scopePanel.get()) return;      // the scope measures the effect itself
    ctx.sr = 44100.0;
    ctx.in = kf::rackInput (proc.getPatch(), layer, sel, ctx.sr);
    ctx.out = ctx.in;
    kf::Rack one;
    one.slots[0] = *x;
    one.slots[0].on = true;
    one.count = 1;
    kf::processRack (one, ctx.out, ctx.sr, layer >= 0 ? &proc.getPatch().slots[(size_t) layer].mod : nullptr);
}

void RackPanel::timerCallback()
{
    stopTimer();
    const auto* x = ctx.slot();
    if (! x) return;
    computeSignals();
    if (auto* pg = customPage ((int) x->type))
    {
        if (pg == eqPanel.get()) eqPanel->signalsChanged();
        else if (pg == mbPanel.get()) mbPanel->signalsChanged();
        else if (pg == scopePanel.get()) scopePanel->signalsChanged();
        else pg->repaint();
    }
}

void RackPanel::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    const auto& r = rack();
    sel = r.count > 0 ? juce::jlimit (0, r.count - 1, sel) : 0;
    const bool have = sel < r.count;
    addBtn.setEnabled (r.count < kf::kRackSlots);
    clearBtn.setEnabled (r.count > 0);

    const int type = have ? (int) r.slots[(size_t) sel].type : -1;
    if (type != shownType)
    {
        shownType = type;
        modeBox.clear (juce::dontSendNotification);
        if (have)
        {
            const auto& info = kf::fxTypeInfo (r.slots[(size_t) sel].type);
            const bool filters = r.slots[(size_t) sel].type == kf::FxType::Filters;
            for (int i = 0; i < info.numModes; ++i)
            {
                if (filters) if (auto* gname = kf::fxextra::filterGroupAt (i)) modeBox.addSectionHeading (gname);
                modeBox.addItem (info.modeNames[i], i + 1);
            }
            for (int i = 0; i < kf::kFxParams; ++i) knobs[(size_t) i].l.setText (info.paramNames[i], juce::dontSendNotification);
        }
        resized();
    }
    if (have)
    {
        // the signals (a render of the kick up to this effect) are the expensive part: compute them straight away when the
        // page changes, otherwise at most every 50 ms
        const bool pageChanged = type != lastSignalType || sel != lastSignalSel || layer != lastSignalLayer;
        lastSignalType = type; lastSignalSel = sel; lastSignalLayer = layer;
        if (pageChanged) { stopTimer(); computeSignals(); }
        for (auto* c : std::initializer_list<juce::Component*> { eqPanel.get(), mbPanel.get(), shaperPanel.get(), filtersPanel.get(), transientPanel.get(), finisherPanel.get(), scopePanel.get() })
            c->setVisible (c == customPage (type));
        if (pageChanged)
        {
            if (type == (int) kf::FxType::Equalizer) eqPanel->signalsChanged();
            else if (type == (int) kf::FxType::Multiband) mbPanel->signalsChanged();
            else if (type == (int) kf::FxType::CurveShaper) shaperPanel->rebuildShapes();
            else if (customPage (type) == scopePanel.get()) scopePanel->signalsChanged();
        }
        else if (customPage (type) != nullptr && ! isTimerRunning()) startTimer (50);
        if (type == (int) kf::FxType::Equalizer) eqPanel->refresh();
        else if (type == (int) kf::FxType::Multiband) mbPanel->refresh();
        else if (type == (int) kf::FxType::CurveShaper) shaperPanel->refresh();
        else if (type == (int) kf::FxType::Filters) filtersPanel->refresh();
        else if (type == (int) kf::FxType::TransientShaper) transientPanel->refresh();
        else if (type == (int) kf::FxType::Finisher) finisherPanel->refresh();
        else if (customPage (type) == scopePanel.get()) scopePanel->refresh();
        const auto& x = r.slots[(size_t) sel];
        modeBox.setSelectedId (x.mode + 1, juce::dontSendNotification);
        irLabel.setText (x.irName.empty() ? juce::String ("no impulse response chosen") : juce::String (x.irName).fromLastOccurrenceOf ("/", false, false), juce::dontSendNotification);
        irClearBtn.setEnabled (! x.irName.empty());
        ftLabel.setText (x.data.empty() ? juce::String ("built-in table, 16 frames") : "own table, " + juce::String (kf::fxextra::ftFrameCount (x.data)) + " frames", juce::dontSendNotification);
        for (int i = 0; i < kf::kFxParams; ++i) { knobs[(size_t) i].s.setValue (x.p[(size_t) i], juce::dontSendNotification); knobs[(size_t) i].s.updateText(); }
        mixKnob.s.setValue (x.mix, juce::dontSendNotification);   mixKnob.s.updateText();
        trimKnob.s.setValue (x.trimDb, juce::dontSendNotification); trimKnob.s.updateText();
        const float a = x.on ? 1.0f : 0.45f;
        for (auto& k : knobs) { k.s.setAlpha (a); k.l.setAlpha (a); }
    }
    if (! have) for (auto* c : std::initializer_list<juce::Component*> { eqPanel.get(), mbPanel.get(), shaperPanel.get(), filtersPanel.get(), transientPanel.get(), finisherPanel.get(), scopePanel.get() }) c->setVisible (false);
    repaint();
}

void RackPanel::resized()
{
    auto b = getLocalBounds();
    listCard = b.removeFromLeft (310);
    b.removeFromLeft (12);
    pageCard = b;

    auto btns = juce::Rectangle<int> (listCard.getX() + 10, listCard.getBottom() - 38, listCard.getWidth() - 20, 28);
    modStrip.setBounds (listCard.getX() + 10, listCard.getBottom() - 72, listCard.getWidth() - 20, 24);
    modStrip.setVisible (layer >= 0);
    addBtn.setBounds (btns.removeFromLeft (100)); btns.removeFromLeft (6);
    diceBtn.setBounds (btns.removeFromLeft (120)); btns.removeFromLeft (6);
    clearBtn.setBounds (btns);

    const bool have = shownType >= 0;
    const auto& info = have ? kf::fxTypeInfo ((kf::FxType) shownType) : kf::fxTypeInfo (kf::FxType::Distortion);
    auto c = pageCard.reduced (16, 0);
    c.removeFromTop (38);
    auto mrow = c.removeFromTop (28);
    modeBox.setBounds (mrow.removeFromLeft (170));
    modeBox.setVisible (have && info.numModes > 0);
    mrow.removeFromLeft (12);
    irBtn.setBounds (mrow.removeFromLeft (112)); mrow.removeFromLeft (6);
    irClearBtn.setBounds (mrow.removeFromLeft (84)); mrow.removeFromLeft (10);
    irLabel.setBounds (mrow);
    for (auto* ctl : std::initializer_list<juce::Component*> { &irBtn, &irClearBtn, &irLabel }) ctl->setVisible (have && shownType == (int) kf::FxType::Convolution);
    {
        auto fr = pageCard.reduced (16, 0).withTrimmedTop (38).removeFromTop (28);
        fr.removeFromLeft (182);
        ftEditBtn.setBounds (fr.removeFromLeft (112)); fr.removeFromLeft (6);
        ftFileBtn.setBounds (fr.removeFromLeft (112)); fr.removeFromLeft (10);
        ftLabel.setBounds (fr);
        for (auto* ctl : std::initializer_list<juce::Component*> { &ftEditBtn, &ftFileBtn, &ftLabel }) ctl->setVisible (have && shownType == (int) kf::FxType::FilterTable);
    }
    c.removeFromTop (10);
    c.removeFromBottom (12);
    auto* page = have ? customPage (shownType) : nullptr;
    juce::Rectangle<int> row;
    if (page != nullptr)
    {
        row = c.removeFromBottom (118);
        c.removeFromBottom (8);
        page->setBounds (c);
    }
    else
        row = c.removeFromTop (130);
    const int cells = (have ? info.numParams : 0) + 2;
    const int cw = std::min (130, row.getWidth() / std::max (1, cells));
    for (int i = 0; i < kf::kFxParams; ++i)
    {
        const bool vis = have && i < info.numParams;
        knobs[(size_t) i].s.setVisible (vis);
        knobs[(size_t) i].l.setVisible (vis);
        if (! vis) continue;
        auto cell = row.removeFromLeft (cw);
        knobs[(size_t) i].l.setBounds (cell.removeFromTop (14));
        knobs[(size_t) i].s.setBounds (cell);
    }
    auto mixCell = row.removeFromLeft (cw), trimCell = row.removeFromLeft (cw);
    mixKnob.l.setBounds (mixCell.removeFromTop (14)); mixKnob.s.setBounds (mixCell);
    trimKnob.l.setBounds (trimCell.removeFromTop (14)); trimKnob.s.setBounds (trimCell);
    for (auto* k : { &mixKnob, &trimKnob }) { k->s.setVisible (have); k->l.setVisible (have); }
}

void RackPanel::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto& r = rack();
    paintCard (g, listCard.toFloat(), layer < 0 ? juce::String ("Master rack") : "Layer " + juce::String (layer + 1) + " effects");
    paintCard (g, pageCard.toFloat(), sel < r.count ? juce::String (kf::fxTypeInfo (r.slots[(size_t) sel].type).name) : juce::String ("Effect"));

    if (r.count == 0)
    {
        g.setColour (dim);
        g.setFont (condensed (13.0f).withExtraKerningFactor (0.08f));
        g.drawText ("NO EFFECTS ON THIS LAYER", listCard.withTrimmedTop (40).withHeight (40), juce::Justification::centred);
        g.drawText ("USE + ADD FX", pageCard, juce::Justification::centred);
    }
    for (int i = 0; i < r.count; ++i)
    {
        const auto& x = r.slots[(size_t) i];
        const auto rr = rowRect (i).toFloat();
        const bool selected = i == sel;
        g.setColour (selected ? deepRed.withAlpha (0.9f) : juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (rr, 3.0f);
        g.setColour (selected ? red : juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (rr, 3.0f, 1.0f);
        // bypass dot
        g.setColour (x.on ? red : juce::Colours::black);
        g.fillEllipse (rr.getX() + 9.0f, rr.getCentreY() - 5.0f, 10.0f, 10.0f);
        g.setColour (x.on ? juce::Colour (0xffffb199) : dim);
        g.drawEllipse (rr.getX() + 9.0f, rr.getCentreY() - 5.0f, 10.0f, 10.0f, 1.0f);
        g.setColour (x.on ? juce::Colours::white : dim);
        g.setFont (condensed (14.0f));
        g.drawText (juce::String (i + 1) + "  " + kf::fxTypeInfo (x.type).name, (int) rr.getX() + 28, (int) rr.getY(), (int) rr.getWidth() - 120, (int) rr.getHeight(), juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (mono (12.0f, true));
        g.drawText (juce::String::charToString (0x25b2), (int) rr.getRight() - 78, (int) rr.getY(), 24, (int) rr.getHeight(), juce::Justification::centred);
        g.drawText (juce::String::charToString (0x25bc), (int) rr.getRight() - 54, (int) rr.getY(), 24, (int) rr.getHeight(), juce::Justification::centred);
        g.drawText (juce::String::charToString (0x00d7), (int) rr.getRight() - 28, (int) rr.getY(), 24, (int) rr.getHeight(), juce::Justification::centred);
    }
}

void RackPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto& r = rack();
    for (int i = 0; i < r.count; ++i)
    {
        const auto rr = rowRect (i);
        if (! rr.contains (e.getPosition())) continue;
        const int dx = e.x - rr.getX(), w = rr.getWidth();
        if (dx < 28) { edit ([i] (kf::Rack& k) { k.slots[(size_t) i].on = ! k.slots[(size_t) i].on; }); sel = i; }
        else if (dx >= w - 78 && dx < w - 54) { edit ([i] (kf::Rack& k) { k.move (i, -1); }); sel = std::max (0, i - 1); }
        else if (dx >= w - 54 && dx < w - 28) { edit ([i] (kf::Rack& k) { k.move (i, 1); }); sel = std::min (r.count - 1, i + 1); }
        else if (dx >= w - 28) { edit ([i] (kf::Rack& k) { k.remove (i); }); sel = std::max (0, i - 1); }
        else sel = i;
        shownType = -2;   // force the page to rebuild
        refresh();
        return;
    }
}

// ------------------------------------------------------------------- MSEG --
MsegEditor::MsegEditor (CetanuProcessor& p) : proc (p)
{
    for (auto* b : { &ampTab, &pitchTab })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (771);
        addAndMakeVisible (*b);
    }
    ampTab.setToggleState (true, juce::dontSendNotification);
    ampTab.onClick = [this] { which = 0; refresh(); };
    pitchTab.onClick = [this] { which = 1; refresh(); };
    onBtn.setClickingTogglesState (true);
    onBtn.setTooltip ("Use this envelope on the sample");
    onBtn.onClick = [this]
    {
        if (updating) return;
        const bool on = onBtn.getToggleState();
        const float len = std::max (100.0f, viewMs());
        const float flat = which == 0 ? 1.0f : 0.5f;
        edit ([on, len, flat] (kf::Mseg& m)
        {
            m.on = on;
            if (on && m.count == 0) { m.count = 2; m.n[0] = { 0.0f, flat, 0.0f }; m.n[1] = { len, flat, 0.0f }; }
        }, true);
    };
    resetBtn.setTooltip ("Back to a flat line");
    resetBtn.onClick = [this]
    {
        const float len = std::max (100.0f, viewMs());
        const float flat = which == 0 ? 1.0f : 0.5f;
        edit ([len, flat] (kf::Mseg& m) { m.count = 2; m.n[0] = { 0.0f, flat, 0.0f }; m.n[1] = { len, flat, 0.0f }; }, true);
    };
    for (auto* b : { &onBtn, &resetBtn }) addAndMakeVisible (*b);
}

const kf::Mseg& MsegEditor::mseg() const
{
    const auto& s = proc.getPatch().slots[(size_t) slot];
    return which == 0 ? s.ampMseg : s.pitchMseg;
}

float MsegEditor::viewMs() const
{
    const auto& s = proc.getPatch().slots[(size_t) slot];
    float len = 400.0f;
    if (s.sample != nullptr && ! s.sample->mono.empty())
        len = (s.sampleEnd - s.sampleStart) * (float) s.sample->mono.size() / (float) std::max (1, s.sample->rate) * 1000.0f * s.stretch;
    const auto& m = which == 0 ? s.ampMseg : s.pitchMseg;
    const float last = m.count > 0 ? m.n[(size_t) m.count - 1].timeMs : 0.0f;
    return std::max (50.0f, std::max (len, last * 1.02f));
}

juce::Rectangle<float> MsegEditor::graph() const
{
    return juce::Rectangle<float> ((float) getWidth() - 0.0f, (float) getHeight() - 28.0f).withPosition (0.0f, 28.0f).reduced (6.0f, 8.0f);
}

juce::Point<float> MsegEditor::nodePos (int i) const
{
    const auto g = graph();
    const auto& n = mseg().n[(size_t) i];
    return { g.getX() + g.getWidth() * n.timeMs / viewMs(), g.getBottom() - g.getHeight() * n.level };
}

juce::Point<float> MsegEditor::diamondPos (int i) const
{
    const auto& m = mseg();
    const auto g = graph();
    const auto& a = m.n[(size_t) i - 1];
    const float tm = 0.5f * (a.timeMs + m.n[(size_t) i].timeMs);
    return { g.getX() + g.getWidth() * tm / viewMs(), g.getBottom() - g.getHeight() * m.eval (tm) };
}

int MsegEditor::hitNode (juce::Point<float> p) const
{
    for (int i = 0; i < mseg().count; ++i) if (nodePos (i).getDistanceFrom (p) < 9.0f) return i;
    return -1;
}

int MsegEditor::hitDiamond (juce::Point<float> p) const
{
    for (int i = 1; i < mseg().count; ++i) if (diamondPos (i).getDistanceFrom (p) < 8.0f) return i;
    return -1;
}

void MsegEditor::edit (std::function<void (kf::Mseg&)> fn, bool undoable)
{
    const int sl = slot, w = which;
    proc.edit ([sl, w, fn] (kf::KickPatch& k)
    {
        auto& m = w == 0 ? k.slots[(size_t) sl].ampMseg : k.slots[(size_t) sl].pitchMseg;
        fn (m);
    }, undoable);
}

juce::String MsegEditor::levelText (float level) const
{
    if (which == 0) return juce::String (juce::roundToInt (level * 100.0f)) + " %";
    const float st = (level - 0.5f) * 2.0f * kf::kMsegPitchRangeSemis;
    return (st >= 0 ? "+" : "") + juce::String (st, 1) + " st";
}

void MsegEditor::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    ampTab.setToggleState (which == 0, juce::dontSendNotification);
    pitchTab.setToggleState (which == 1, juce::dontSendNotification);
    onBtn.setToggleState (mseg().on, juce::dontSendNotification);
    repaint();
}

void MsegEditor::resized()
{
    auto top = getLocalBounds().removeFromTop (24);
    ampTab.setBounds (top.removeFromLeft (60)); top.removeFromLeft (2);
    pitchTab.setBounds (top.removeFromLeft (60)); top.removeFromLeft (10);
    onBtn.setBounds (top.removeFromLeft (50)); top.removeFromLeft (4);
    resetBtn.setBounds (top.removeFromLeft (64));
}

void MsegEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto gr = graph();
    paintInset (g, gr.expanded (4.0f, 6.0f), 3.0f);
    const auto& m = mseg();
    const float vm = viewMs();
    const float a = m.on ? 1.0f : 0.4f;

    // grid and axis labels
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
    g.drawText (which == 0 ? "100 %" : "+24 st", (int) gr.getX() + 3, (int) gr.getY() + 1, 60, 10, juce::Justification::left);
    g.drawText (which == 0 ? "0" : "0 st", (int) gr.getX() + 3, (int) (gr.getCentreY() - 5), 60, 10, juce::Justification::left);

    if (m.count == 0)
    {
        g.setFont (condensed (13.0f));
        g.drawText ("SWITCH ON TO DRAW AN ENVELOPE", gr.toNearestInt(), juce::Justification::centred);
        return;
    }
    juce::Path line, fill;
    const int px = std::max (2, (int) gr.getWidth());
    for (int x = 0; x <= px; ++x)
    {
        const float t = vm * (float) x / (float) px;
        const float yv = gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, m.eval (t));
        if (x == 0) { line.startNewSubPath (gr.getX(), yv); fill.startNewSubPath (gr.getX(), gr.getBottom()); fill.lineTo (gr.getX(), yv); }
        else { line.lineTo (gr.getX() + (float) x * gr.getWidth() / (float) px, yv); fill.lineTo (gr.getX() + (float) x * gr.getWidth() / (float) px, yv); }
    }
    fill.lineTo (gr.getRight(), gr.getBottom()); fill.closeSubPath();
    g.setColour (red.withAlpha (0.18f * a)); g.fillPath (fill);
    g.setColour (red.withAlpha (a)); g.strokePath (line, juce::PathStrokeType (2.0f));

    for (int i = 1; i < m.count; ++i)
    {
        const auto d = diamondPos (i);
        juce::Path dia; dia.addQuadrilateral (d.x, d.y - 5, d.x + 5, d.y, d.x, d.y + 5, d.x - 5, d.y);
        g.setColour (orange.withAlpha (a)); g.fillPath (dia);
    }
    for (int i = 0; i < m.count; ++i)
    {
        const auto n = nodePos (i);
        g.setColour (juce::Colours::black); g.fillEllipse (n.x - 6, n.y - 6, 12, 12);
        g.setColour ((i == dragNode ? juce::Colours::white : red).withAlpha (a)); g.fillEllipse (n.x - 4.5f, n.y - 4.5f, 9, 9);
    }
    if (dragNode >= 0 || hitNode (hover) >= 0)
    {
        const int i = dragNode >= 0 ? dragNode : hitNode (hover);
        const auto n = nodePos (i);
        g.setColour (juce::Colours::white);
        g.setFont (mono (10.0f, true));
        const auto txt = juce::String (m.n[(size_t) i].timeMs, 0) + " ms   " + levelText (m.n[(size_t) i].level);
        g.drawText (txt, juce::Rectangle<float> (n.x - 60, n.y - 22, 120, 12).toNearestInt().constrainedWithin (getLocalBounds()), juce::Justification::centred);
    }
}

void MsegEditor::mouseMove (const juce::MouseEvent& e)
{
    hover = e.position;
    repaint();
}

void MsegEditor::mouseDown (const juce::MouseEvent& e)
{
    if (mseg().count == 0) return;
    const auto p = e.position;
    dragNode = hitNode (p); dragDiamond = -1;
    if (dragNode < 0) dragDiamond = hitDiamond (p);
    if (dragNode >= 0 || dragDiamond >= 0)
    {
        proc.checkpoint();
        if (dragDiamond >= 0) { dragStartCurve = mseg().n[(size_t) dragDiamond].curve; dragStartY = p.y; }
        if (! mseg().on) edit ([] (kf::Mseg& m) { m.on = true; }, false);
        return;
    }
    // empty space: add a node there
    const auto gr = graph();
    if (! gr.expanded (4.0f).contains (p) || mseg().count >= kf::kMsegNodes) return;
    const float t = juce::jlimit (0.0f, viewMs(), (p.x - gr.getX()) / gr.getWidth() * viewMs());
    const float lv = juce::jlimit (0.0f, 1.0f, (gr.getBottom() - p.y) / gr.getHeight());
    proc.checkpoint();
    edit ([t, lv] (kf::Mseg& m)
    {
        m.on = true;
        m.n[(size_t) m.count++] = { t, lv, 0.0f };
        m.sort();
    }, false);
    dragNode = -1;
    for (int i = 0; i < mseg().count; ++i) if (std::fabs (mseg().n[(size_t) i].timeMs - t) < 1e-3f) dragNode = i;
}

void MsegEditor::mouseDrag (const juce::MouseEvent& e)
{
    const auto gr = graph();
    if (dragNode >= 0)
    {
        const int i = dragNode;
        const auto& m = mseg();
        const float lo = i > 0 ? m.n[(size_t) i - 1].timeMs : 0.0f;
        const float hi = i + 1 < m.count ? m.n[(size_t) i + 1].timeMs : viewMs() * 1.5f;
        const float t = juce::jlimit (lo, hi, (e.position.x - gr.getX()) / gr.getWidth() * viewMs());
        const float lv = juce::jlimit (0.0f, 1.0f, (gr.getBottom() - e.position.y) / gr.getHeight());
        edit ([i, t, lv] (kf::Mseg& k) { if (i < k.count) { k.n[(size_t) i].timeMs = t; k.n[(size_t) i].level = lv; } }, false);
    }
    else if (dragDiamond >= 0)
    {
        const int i = dragDiamond;
        const float c = juce::jlimit (-1.0f, 1.0f, dragStartCurve + (e.position.y - dragStartY) / 60.0f * (mseg().n[(size_t) i].level >= mseg().n[(size_t) i - 1].level ? 1.0f : -1.0f));
        edit ([i, c] (kf::Mseg& k) { if (i < k.count) k.n[(size_t) i].curve = c; }, false);
    }
    hover = e.position;
    repaint();
}

void MsegEditor::mouseUp (const juce::MouseEvent&)
{
    dragNode = dragDiamond = -1;
    repaint();
}

void MsegEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = hitNode (e.position);
    if (n >= 0 && mseg().count > 2)
    {
        edit ([n] (kf::Mseg& m)
        {
            for (int k = n; k + 1 < m.count; ++k) m.n[(size_t) k] = m.n[(size_t) k + 1];
            --m.count;
        }, true);
        dragNode = -1;
        return;
    }
    const int d = hitDiamond (e.position);
    if (d >= 0) edit ([d] (kf::Mseg& m) { m.n[(size_t) d].curve = 0.0f; }, true);
}

// ------------------------------------------------------------------ synth ---
SynthPanel::SynthPanel (CetanuProcessor& p) : proc (p)
{
    catBox.addItem ("All sounds", 1);
    for (int i = 0; i < (int) kf::Role::Count; ++i) catBox.addItem (kf::roleName ((kf::Role) i), i + 2);
    catBox.addItem ("User", (int) kf::Role::Count + 2);
    catBox.setSelectedId (1, juce::dontSendNotification);
    catBox.onChange = [this] { rebuild(); };
    addAndMakeVisible (catBox);
    search.setTextToShowWhenEmpty ("search...", theme::dim);
    search.onTextChange = [this] { rebuild(); };
    addAndMakeVisible (search);

    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::black.withAlpha (0.35f));
    addAndMakeVisible (list);

    autoPlay.setButtonText ("Play on click");
    autoPlay.setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (autoPlay);
    for (auto* b : { &saveBtn, &deleteBtn, &rollBtn }) addAndMakeVisible (*b);
    rollBtn.setTooltip ("A new random synth sound for this layer (keeps its level and effects)");
    rollBtn.onClick = [this] { proc.randomizeSlot (slot); audition(); };
    saveBtn.setTooltip ("Keep the synth settings of this layer as one of your sounds");
    saveBtn.onClick = [this]
    {
        prompt = std::make_unique<juce::AlertWindow> ("Save synth sound", "Name of the sound", juce::MessageBoxIconType::NoIcon);
        prompt->addTextEditor ("n", "My sound");
        prompt->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
        {
            if (r == 1 && prompt != nullptr)
            {
                const auto n = prompt->getTextEditorContents ("n").trim();
                if (n.isNotEmpty() && proc.saveUserSynthSound (n, slot)) { catBox.setSelectedId ((int) kf::Role::Count + 2, juce::dontSendNotification); rebuild(); }
            }
            prompt.reset();
        }), false);
    };
    deleteBtn.setTooltip ("Delete the selected sound of yours (factory sounds stay)");
    deleteBtn.onClick = [this]
    {
        const int r = list.getSelectedRow();
        if (r < 0 || r >= (int) view.size() || ! items[(size_t) view[(size_t) r]].user) return;
        proc.deleteUserSynthSound (items[(size_t) view[(size_t) r]].name);
        rebuild();
    };

    for (int i = 0; i < kf::kMaxSlots; ++i) layerBox.addItem ("Layer " + juce::String (i + 1), i + 1);
    layerBox.setSelectedId (1, juce::dontSendNotification);
    layerBox.onChange = [this] { slot = layerBox.getSelectedId() - 1; refresh(); };
    addAndMakeVisible (layerBox);
    sourceBox.addItem ("Synth", 1);
    sourceBox.addItem ("Sample", 2);
    sourceBox.onChange = [this]
    {
        if (updating) return;
        proc.setSlotSource (slot, sourceBox.getSelectedId() == 2);
        refresh();
    };
    addAndMakeVisible (sourceBox);
    for (int i = 0; i < kf::kNumSynthSources; ++i)
        modelBox.addItem (kf::synthSourceName ((kf::SynthSource) i), i + 1);
    modelBox.setTooltip ("What the synth layer is built from: the classic sine kick or a complete kick model (the knobs below keep their meaning)");
    modelBox.onChange = [this]
    {
        if (updating) return;
        const auto m = (kf::SynthSource) (modelBox.getSelectedId() - 1);
        const int sl = slot;
        proc.edit ([sl, m] (kf::KickPatch& p) { auto& s = p.slots[(size_t) sl]; s.active = true; s.isSample = false; kf::applySourceDefaults (s, m); });
        audition();
    };
    addAndMakeVisible (modelBox);

    addKnob (knobs[0], "START FREQ", 20.0, 2000.0, 0.1, " Hz", [] (kf::SlotParams& s, float v) { s.f0 = v; }, 220.0);
    addKnob (knobs[1], "END FREQ", 20.0, 400.0, 0.1, " Hz", [] (kf::SlotParams& s, float v) { s.f1 = v; }, 55.0);
    addKnob (knobs[2], "SWEEP", 0.5, 400.0, 0.1, " ms", [] (kf::SlotParams& s, float v) { s.sweepMs = v; }, 40.0);
    addKnob (knobs[3], "ATTACK", 0.05, 60.0, 0.05, " ms", [] (kf::SlotParams& s, float v) { s.attackMs = v; }, 2.0);
    addKnob (knobs[4], "DECAY", 5.0, 1500.0, 1.0, " ms", [] (kf::SlotParams& s, float v) { s.decayMs = v; }, 200.0);
    addKnob (knobs[5], "DRIVE", 1.0, 12.0, 0.01, "", [] (kf::SlotParams& s, float v) { s.drive = v; }, 3.0);
    addKnob (knobs[6], "NOISE", 0.0, 1.0, 0.001, "", [] (kf::SlotParams& s, float v) { s.noise = v; });
    addKnob (knobs[7], "NOISE COLOR", 0.0, 1.0, 0.001, "", [] (kf::SlotParams& s, float v) { s.noiseColor = v; });
    addKnob (knobs[8], "HARMONIC", 0.0, 1.0, 0.001, "", [] (kf::SlotParams& s, float v) { s.harmonic = v; });
    addKnob (knobs[9], "START PHASE", 0.0, 1.0, 0.001, "", [] (kf::SlotParams& s, float v) { s.startPhase = v; });
    addKnob (knobs[10], "PITCH", -24.0, 24.0, 0.01, " st", [] (kf::SlotParams& s, float v) { s.pitchSemis = v; });
    addKnob (knobs[11], "LAYER LEVEL", -60.0, 6.0, 0.1, " dB", [] (kf::SlotParams& s, float v) { s.volumeDb = v; });
    knobs[10].s.setDoubleClickReturnValue (true, 0.0);
    knobs[11].s.setDoubleClickReturnValue (true, 0.0);
    wireMod (knobs[5], kf::SynDrive);
    wireMod (knobs[6], kf::SynNoise);
    wireMod (knobs[7], kf::SynColor);
    wireMod (knobs[8], kf::SynHarmonic);
    wireMod (knobs[10], kf::SynPitch);
    wireMod (knobs[11], kf::SynLevel);
    // ---- wavetable section
    const char* wtNames[8] = { "TABLE POS", "WARP 1", "WARP 2", "WARP 3", "TONE", "UNISON", "DETUNE", "BLEND" };
    addKnob (wtKnobs[0], wtNames[0], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtPos = v; });
    addKnob (wtKnobs[1], wtNames[1], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtAmt[0] = v; });
    addKnob (wtKnobs[2], wtNames[2], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtAmt[1] = v; });
    addKnob (wtKnobs[3], wtNames[3], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtAmt[2] = v; });
    addKnob (wtKnobs[4], wtNames[4], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtTone = v; });
    addKnob (wtKnobs[5], wtNames[5], 1.0, 7.0, 1.0, "", [] (kf::SlotParams& q, float v) { q.wtUni = (int) std::lround (v); });
    addKnob (wtKnobs[6], wtNames[6], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtDetune = v; });
    addKnob (wtKnobs[7], wtNames[7], 0.0, 1.0, 0.001, "", [] (kf::SlotParams& q, float v) { q.wtBlend = v; });
    wireMod (wtKnobs[0], kf::SynWtPos);
    wireMod (wtKnobs[1], kf::SynWarp1);
    wireMod (wtKnobs[2], kf::SynWarp2);
    wireMod (wtKnobs[3], kf::SynWarp3);
    for (int i = 0; i < kf::kWtWarpModes; ++i) for (auto& c : wtWarp) c.addItem (i == 0 ? juce::String ("Warp off") : juce::String (kf::wtWarpName (i)), i + 1);
    for (int w = 0; w < 3; ++w)
    {
        wtWarp[w].setTooltip ("Warp " + juce::String (w + 1) + ": bend, mirror, fold or sync the table (the amount is the knob below)");
        wtWarp[w].onChange = [this, w]
        {
            if (updating) return;
            const int m = wtWarp[w].getSelectedId() - 1, sl = slot;
            proc.edit ([sl, w, m] (kf::KickPatch& p) { p.slots[(size_t) sl].wtMode[w] = m; });
        };
        addAndMakeVisible (wtWarp[w]);
    }
    for (int i = 0; i < 3; ++i) wtMorph.addItem (kf::wtMorphName (i), i + 1);
    wtMorph.setTooltip ("How the sound moves between two frames of the table");
    wtMorph.onChange = [this] { if (updating) return; const int m = wtMorph.getSelectedId() - 1, sl = slot; proc.edit ([sl, m] (kf::KickPatch& p) { p.slots[(size_t) sl].wtMorph = m; }); };
    addAndMakeVisible (wtMorph);
    for (int i = 0; i < kf::kWtFrameSizeCount; ++i) wtFrame.addItem ("Frame " + juce::String (kf::kWtFrameSizes[i]), i + 1);
    wtFrame.setTooltip ("How many samples of the file make one frame of the table");
    wtFrame.onChange = [this] { if (updating) return; const int m = wtFrame.getSelectedId() - 1, sl = slot; proc.edit ([sl, m] (kf::KickPatch& p) { p.slots[(size_t) sl].wtFrameSize = m; }); };
    addAndMakeVisible (wtFrame);
    wtNameLabel.setFont (theme::condensed (13.0f));
    wtNameLabel.setColour (juce::Label::textColourId, theme::ink);
    addAndMakeVisible (wtNameLabel);
    for (auto* b : { &wtVaultBtn, &wtEditBtn, &wtSaveBtn }) addAndMakeVisible (*b);
    wtVaultBtn.setTooltip ("Pick a wavetable (any wav file) from the Sound Vault - the factory tables are in Wavetables/Factory");
    wtVaultBtn.onClick = [this]
    {
        if (! openVaultPick) return;
        const int sl = slot;
        openVaultPick ([this, sl] (const juce::String& id) { return proc.setSlotWavetable (sl, id); });
    };
    wtEditBtn.setTooltip ("Open the wavetable editor: draw, harmonics, spectral tools, razor");
    wtEditBtn.onClick = [this] { if (openWtEditor) openWtEditor (slot); };
    wtPreview.onOpen = [this] { if (openWtEditor) openWtEditor (slot); };
    wtSaveBtn.setTooltip ("Keep this table as a wav file in the Sound Vault (Wavetables/User), so presets can find it");
    wtSaveBtn.onClick = [this]
    {
        prompt = std::make_unique<juce::AlertWindow> ("Save wavetable", "Name of the table", juce::MessageBoxIconType::NoIcon);
        prompt->addTextEditor ("n", "My table");
        prompt->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
        {
            if (r == 1 && prompt != nullptr) { proc.saveSlotWavetableToVault (slot, prompt->getTextEditorContents ("n")); refresh(); }
            prompt.reset();
        }), false);
    };
    wtPreview.onPos = [this] (float v)
    {
        const int sl = slot;
        proc.edit ([sl, v] (kf::KickPatch& p) { p.slots[(size_t) sl].wtPos = v; }, false);
        const juce::ScopedValueSetter<bool> guard (updating, true);
        wtKnobs[0].s.setValue (v, juce::dontSendNotification);
    };
    addAndMakeVisible (wtPreview);

    modStrip.isUsed = [this] (int src)
    {
        const auto& sl = proc.getPatch().slots[(size_t) slot];
        if (sl.mod.uses (src)) return true;
        for (int j = 0; j < sl.rack.count; ++j) for (auto& a : sl.rack.slots[(size_t) j].mods) if (a.src == src) return true;
        return false;
    };
    modStrip.onSelect = [this] (int env) { if (openMod) openMod (slot, env); };
    addAndMakeVisible (modStrip);
    rebuild();
}

SynthPanel::~SynthPanel()
{
    if (isTimerRunning()) proc.keyboardState.noteOff (1, previewNote, 0.0f);
}

void SynthPanel::addKnob (Knob& k, const juce::String& name, double lo, double hi, double step, const juce::String& suffix,
                          std::function<void (kf::SlotParams&, float)> set, double mid)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setRange (lo, hi, step);
    if (mid > 0.0) k.s.setSkewFactorFromMidPoint (mid);
    k.s.setTextValueSuffix (suffix);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 14);
    k.s.onDragStart = [this] { proc.checkpoint(); };
    k.s.onValueChange = [this, &k, set]
    {
        if (updating) return;
        const float v = (float) k.s.getValue();
        proc.edit ([this, set, v] (kf::KickPatch& p) { set (p.slots[(size_t) slot], v); }, false);
    };
    k.l.setText (name, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setFont (theme::condensed (11.0f));
    k.l.setColour (juce::Label::textColourId, theme::dim);
    addAndMakeVisible (k.s);
    addAndMakeVisible (k.l);
}

void SynthPanel::wireMod (Knob& k, int target)
{
    k.s.canAssign = [this] { return ! proc.getPatch().slots[(size_t) slot].isSample; };
    k.s.showEnvelope = [this] (int src) { if (openMod) openMod (slot, src); };
    k.s.assigns = [this, target]
    {
        std::vector<kf::ModAssign> v;
        for (auto& a : proc.getPatch().slots[(size_t) slot].mod.synth) if (a.param == target) v.push_back (a);
        return v;
    };
    k.s.assign = [this, target] (int src, float amount)
    {
        const int sl = slot;
        proc.edit ([sl, src, target, amount] (kf::KickPatch& p) { kf::modAssign (p.slots[(size_t) sl].mod.synth, src, target, amount); });
    };
    k.s.unassign = [this, target] (int src)
    {
        const int sl = slot;
        proc.edit ([sl, src, target] (kf::KickPatch& p) { kf::modRemove (p.slots[(size_t) sl].mod.synth, src, target); });
    };
}

void SynthPanel::rebuild()
{
    items.clear();
    const auto& fs = kf::factorySynthSounds();
    for (size_t i = 0; i < fs.size(); ++i) items.push_back ({ juce::String (fs[i].category), juce::String (fs[i].name), false, (int) i });
    for (auto& n : proc.listUserSynthSounds()) items.push_back ({ "User", n, true, -1 });

    const int cat = catBox.getSelectedId();
    const auto q = search.getText().trim().toLowerCase();
    juce::String want;
    if (cat >= 2 && cat < (int) kf::Role::Count + 2) want = kf::roleName ((kf::Role) (cat - 2));
    else if (cat == (int) kf::Role::Count + 2) want = "User";
    view.clear();
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (want.isNotEmpty() && items[i].category != want) continue;
        if (q.isNotEmpty() && ! (items[i].name.toLowerCase().contains (q) || items[i].category.toLowerCase().contains (q))) continue;
        view.push_back ((int) i);
    }
    list.deselectAllRows();
    list.updateContent();
    list.repaint();
}

void SynthPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool isSelected)
{
    using namespace theme;
    if (row < 0 || row >= (int) view.size()) return;
    const auto& it = items[(size_t) view[(size_t) row]];
    if (isSelected)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffa3140c), 0, 0, juce::Colour (0xff5a0b07), 0, (float) h, false));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (isSelected ? juce::Colours::white : ink);
    g.setFont (condensed (14.0f));
    g.drawText ((it.user ? juce::String::charToString (0x2605) + " " : juce::String ("  ")) + it.name, 8, 0, w - 110, h, juce::Justification::centredLeft);
    g.setColour (isSelected ? juce::Colours::white.withAlpha (0.8f) : orange);
    g.setFont (mono (10.0f));
    g.drawText (it.category.toUpperCase(), w - 100, 0, 92, h, juce::Justification::centredRight);
}

void SynthPanel::audition()
{
    if (! autoPlay.getToggleState()) return;
    previewNote = (int) proc.apvts.getRawParameterValue ("root")->load();
    if (isTimerRunning()) proc.keyboardState.noteOff (1, previewNote, 0.0f);
    proc.keyboardState.noteOn (1, previewNote, 1.0f);
    startTimer (700);
}

void SynthPanel::selectedRowsChanged (int row)
{
    if (row < 0 || row >= (int) view.size()) return;
    const auto& it = items[(size_t) view[(size_t) row]];
    if (it.user)
    {
        kf::SlotParams sp;
        if (proc.loadUserSynthSound (it.name, sp)) proc.applySynthSound (slot, sp);
    }
    else proc.applySynthSound (slot, kf::factorySynthSounds()[(size_t) it.factoryIndex].params);
    audition();
}

void SynthPanel::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    const auto& s = proc.getPatch().slots[(size_t) slot];
    layerBox.setSelectedId (slot + 1, juce::dontSendNotification);
    sourceBox.setSelectedId (s.isSample ? 2 : 1, juce::dontSendNotification);
    modelBox.setSelectedId ((int) s.source + 1, juce::dontSendNotification);
    modelBox.setEnabled (! s.isSample);
    const float a = s.isSample ? 0.4f : 1.0f;   // a sample layer does not use these
    const float vals[12] = { s.f0, s.f1, s.sweepMs, s.attackMs, s.decayMs, s.drive, s.noise, s.noiseColor, s.harmonic, s.startPhase, s.pitchSemis, s.volumeDb };
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i].s.setValue (vals[i], juce::dontSendNotification);
        const float ai = i >= 10 ? 1.0f : a;
        knobs[i].s.setAlpha (ai); knobs[i].l.setAlpha (ai);
        knobs[i].s.repaint();
    }
    const bool wtOn = wtShown();
    wtPreview.setTable (s.wt, s.wtFrameSize);
    wtPreview.setPos (s.wtPos);
    const float wv[8] = { s.wtPos, s.wtAmt[0], s.wtAmt[1], s.wtAmt[2], s.wtTone, (float) s.wtUni, s.wtDetune, s.wtBlend };
    for (size_t i = 0; i < wtKnobs.size(); ++i) { wtKnobs[i].s.setValue (wv[i], juce::dontSendNotification); wtKnobs[i].s.repaint(); }
    for (int w = 0; w < 3; ++w) wtWarp[w].setSelectedId (s.wtMode[w] + 1, juce::dontSendNotification);
    wtMorph.setSelectedId (s.wtMorph + 1, juce::dontSendNotification);
    wtFrame.setSelectedId (s.wtFrameSize + 1, juce::dontSendNotification);
    wtNameLabel.setText (s.wtName.empty() ? juce::String ("built-in table (sine - triangle - saw - square)") : juce::String (s.wtName).fromLastOccurrenceOf ("/", false, false), juce::dontSendNotification);
    wtSaveBtn.setEnabled (s.wt != nullptr && s.wtName.find ('/') == std::string::npos);   // already a vault file: nothing to save
    for (auto* c : std::initializer_list<juce::Component*> { &wtMorph, &wtWarp[0], &wtWarp[1], &wtWarp[2], &wtFrame, &wtNameLabel, &wtVaultBtn, &wtEditBtn, &wtSaveBtn, &wtPreview })
        c->setVisible (wtOn);
    for (auto& k : wtKnobs) { k.s.setVisible (wtOn); k.l.setVisible (wtOn); }
    resized();
    repaint();
}

bool SynthPanel::wtShown() const
{
    const auto& s = proc.getPatch().slots[(size_t) slot];
    return ! s.isSample && s.source == kf::SynthSource::Wavetable;
}

void SynthPanel::resized()
{
    auto b = getLocalBounds();
    listCard = b.removeFromLeft (380);
    b.removeFromLeft (12);
    editCard = b;

    auto l = listCard.reduced (12);
    l.removeFromTop (28);
    auto bar = l.removeFromTop (26);
    catBox.setBounds (bar.removeFromLeft (130)); bar.removeFromLeft (6);
    search.setBounds (bar);
    l.removeFromTop (6);
    auto bottom = l.removeFromBottom (58);
    autoPlay.setBounds (bottom.removeFromTop (22));
    bottom.removeFromTop (4);
    saveBtn.setBounds (bottom.removeFromLeft (130)); bottom.removeFromLeft (4);
    deleteBtn.setBounds (bottom.removeFromLeft (70)); bottom.removeFromLeft (4);
    rollBtn.setBounds (bottom);
    l.removeFromBottom (6);
    list.setBounds (l);

    auto e = editCard.reduced (14);
    auto hdr = e.removeFromTop (28);
    sourceBox.setBounds (hdr.removeFromRight (110)); hdr.removeFromRight (8);
    layerBox.setBounds (hdr.removeFromRight (110)); hdr.removeFromRight (8);
    modelBox.setBounds (hdr.removeFromRight (150));
    e.removeFromTop (24);
    const bool wtOn = wtShown();
    const int rowHeight = wtOn ? 84 : 128;
    for (int row = 0; row < 3; ++row)
    {
        auto r = e.removeFromTop (rowHeight);
        const int kw = r.getWidth() / 5;
        for (int i = 0; i < 5; ++i)
        {
            auto cell = r.removeFromLeft (kw);
            if (row == 2 && i >= 2)
            {
                if (i == 2) modStrip.setBounds (cell.withWidth (kw * 3 - 20).withSizeKeepingCentre (kw * 3 - 20, 26));
                continue;
            }
            auto& k = knobs[(size_t) (row * 5 + i)];
            k.l.setBounds (cell.removeFromTop (14));
            k.s.setBounds (cell);
        }
        e.removeFromTop (wtOn ? 4 : 8);
    }
    if (wtOn)
    {
        e.removeFromTop (22);   // title of the section, painted in paint()
        auto top = e.removeFromTop (26);
        wtVaultBtn.setBounds (top.removeFromLeft (150)); top.removeFromLeft (4);
        wtEditBtn.setBounds (top.removeFromLeft (110)); top.removeFromLeft (4);
        wtSaveBtn.setBounds (top.removeFromLeft (130)); top.removeFromLeft (8);
        wtFrame.setBounds (top.removeFromRight (96)); top.removeFromRight (6);
        wtNameLabel.setBounds (top);
        e.removeFromTop (6);
        wtPreview.setBounds (e.removeFromLeft (200).withHeight (std::min (e.getHeight() - 4, 140)));
        e.removeFromLeft (10);
        auto combos = e.removeFromTop (24);
        const int cw = combos.getWidth() / 4;
        for (int w = 0; w < 3; ++w) { wtWarp[w].setBounds (combos.removeFromLeft (cw).reduced (2, 0)); }
        wtMorph.setBounds (combos.reduced (2, 0));
        e.removeFromTop (4);
        const int kw = e.getWidth() / 8;
        auto r = e.removeFromTop (std::min (110, e.getHeight()));
        for (int i = 0; i < 8; ++i)
        {
            auto cell = r.removeFromLeft (kw);
            auto& k = wtKnobs[(size_t) i];
            k.l.setBounds (cell.removeFromTop (13));
            k.s.setBounds (cell);
        }
    }
}

void SynthPanel::paint (juce::Graphics& g)
{
    using namespace theme;
    paintCard (g, listCard.toFloat(), "Synth sounds");
    const auto& s = proc.getPatch().slots[(size_t) slot];
    paintCard (g, editCard.toFloat(), "Layer " + juce::String (slot + 1) + " synth  -  " + juce::String (kf::roleName (s.role)));
    if (wtShown())
    {
        g.setColour (orange);
        g.setFont (condensed (12.0f).withExtraKerningFactor (0.1f));
        g.drawText ("WAVETABLE", wtVaultBtn.getX(), wtVaultBtn.getY() - 20, 200, 16, juce::Justification::centredLeft);
        g.setColour (line);
        g.drawHorizontalLine (wtVaultBtn.getY() - 4, (float) wtVaultBtn.getX(), (float) wtFrame.getRight());
    }
    if (s.isSample)
    {
        g.setColour (orange);
        g.setFont (condensed (13.0f).withExtraKerningFactor (0.06f));
        g.drawText ("THIS LAYER PLAYS A SAMPLE - PICK A SOUND OR TURN A KNOB TO USE THE SYNTH AGAIN", editCard.withTrimmedTop (editCard.getHeight() - 36), juce::Justification::centred);
    }
}

// ---------------------------------------------------------------- sampler ---
SamplerPanel::SamplerPanel (CetanuProcessor& p, std::function<void (int)> ov)
    : proc (p), openVault (std::move (ov)), mseg (p)
{
    addAndMakeVisible (mseg);
    for (int i = 0; i < kf::kMaxSlots; ++i) layerBox.addItem ("Layer " + juce::String (i + 1), i + 1);
    layerBox.setSelectedId (1, juce::dontSendNotification);
    layerBox.onChange = [this] { slot = layerBox.getSelectedId() - 1; refresh(); };
    addAndMakeVisible (layerBox);
    sourceBox.addItem ("Synth", 1);
    sourceBox.addItem ("Sample", 2);
    sourceBox.onChange = [this]
    {
        if (updating) return;
        if (! proc.setSlotSource (slot, sourceBox.getSelectedId() == 2) && openVault) openVault (slot);
        refresh();
    };
    addAndMakeVisible (sourceBox);
    for (int i = 0; i < (int) kf::Role::Count; ++i) role.addItem (kf::roleName ((kf::Role) i), i + 1);
    for (int i = 0; i < (int) kf::FadeCurve::Count; ++i) curve.addItem (kf::fadeCurveName ((kf::FadeCurve) i), i + 1);
    addAndMakeVisible (role);
    addAndMakeVisible (curve);
    role.onChange = [this]
    {
        if (updating) return;
        const auto r = (kf::Role) (role.getSelectedId() - 1);
        proc.edit ([this, r] (kf::KickPatch& k) { k.slots[(size_t) slot].role = r; });
    };
    curve.onChange = [this]
    {
        if (updating) return;
        const auto c = (kf::FadeCurve) (curve.getSelectedId() - 1);
        proc.edit ([this, c] (kf::KickPatch& k) { k.slots[(size_t) slot].fadeCurve = c; });
    };

    for (auto* b : { &muteBtn, &soloBtn, &lockBtn }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    muteBtn.onClick = [this] { if (! updating) { const bool v = muteBtn.getToggleState(); proc.edit ([this, v] (kf::KickPatch& k) { k.slots[(size_t) slot].mute = v; }); } };
    soloBtn.onClick = [this] { if (! updating) { const bool v = soloBtn.getToggleState(); proc.edit ([this, v] (kf::KickPatch& k) { k.slots[(size_t) slot].solo = v; }); } };
    lockBtn.onClick = [this] { if (! updating) { const bool v = lockBtn.getToggleState(); proc.edit ([this, v] (kf::KickPatch& k) { k.slots[(size_t) slot].lock = v; }); } };
    lockBtn.setTooltip ("Keep this sample through Randomize");
    vaultBtn.onClick = [this] { if (openVault) openVault (slot); };
    addAndMakeVisible (vaultBtn);

    for (int i = 0; i < CetanuProcessor::kSamplerCells; ++i)
    {
        auto& c = cells[(size_t) i];
        c.setButtonText (juce::String (i + 1));
        c.onPress = [this, i] (bool right)
        {
            const auto name = proc.getSamplerCell (0, i);
            if (right) { proc.setSamplerCell (0, i, {}); return; }
            if (name.isEmpty()) { if (openVault) openVault (slot); }
            else proc.loadVaultFileIntoSlot (slot, name);
        };
        addAndMakeVisible (c);
    }

    addKnob (knobs[0], "LEVEL", -24.0, 10.0, 0.1, " dB", [] (kf::SlotParams& s, float v) { s.volumeDb = v; });
    addKnob (knobs[1], "PITCH", -24.0, 24.0, 0.01, " st", [] (kf::SlotParams& s, float v) { s.pitchSemis = v; });
    addKnob (knobs[2], "STRETCH", 0.25, 8.0, 0.01, "x", [] (kf::SlotParams& s, float v) { s.stretch = v; }, 1.0);
    addKnob (knobs[3], "FADE IN", 0.0, 400.0, 0.5, " ms", [] (kf::SlotParams& s, float v) { s.fadeInMs = v; });
    addKnob (knobs[4], "FADE OUT", 0.0, 400.0, 0.5, " ms", [] (kf::SlotParams& s, float v) { s.fadeOutMs = v; });
}

void SamplerPanel::addKnob (Knob& k, const juce::String& name, double lo, double hi, double step, const juce::String& suffix,
                            std::function<void (kf::SlotParams&, float)> set, double mid)
{
    k.s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.s.setRange (lo, hi, step);
    if (mid > 0.0) k.s.setSkewFactorFromMidPoint (mid);
    k.s.setTextValueSuffix (suffix);
    k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 14);
    k.s.setDoubleClickReturnValue (true, (lo <= 0.0 && hi >= 0.0 && juce::exactlyEqual (mid, 0.0)) ? 0.0 : (mid > 0.0 ? mid : lo));
    k.s.onDragStart = [this] { proc.checkpoint(); };
    k.s.onValueChange = [this, &k, set]
    {
        if (updating) return;
        const float v = (float) k.s.getValue();
        proc.edit ([this, set, v] (kf::KickPatch& p) { set (p.slots[(size_t) slot], v); }, false);
    };
    k.l.setText (name, juce::dontSendNotification);
    k.l.setJustificationType (juce::Justification::centred);
    k.l.setFont (theme::condensed (11.0f));
    k.l.setColour (juce::Label::textColourId, theme::dim);
    addAndMakeVisible (k.s);
    addAndMakeVisible (k.l);
}

void SamplerPanel::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    const auto& s = proc.getPatch().slots[(size_t) slot];
    knobs[0].s.setValue (s.volumeDb, juce::dontSendNotification);
    knobs[1].s.setValue (s.pitchSemis, juce::dontSendNotification);
    knobs[2].s.setValue (s.stretch, juce::dontSendNotification);
    knobs[3].s.setValue (s.fadeInMs, juce::dontSendNotification);
    knobs[4].s.setValue (s.fadeOutMs, juce::dontSendNotification);
    role.setSelectedId ((int) s.role + 1, juce::dontSendNotification);
    curve.setSelectedId ((int) s.fadeCurve + 1, juce::dontSendNotification);
    muteBtn.setToggleState (s.mute, juce::dontSendNotification);
    soloBtn.setToggleState (s.solo, juce::dontSendNotification);
    lockBtn.setToggleState (s.lock, juce::dontSendNotification);
    for (int i = 0; i < CetanuProcessor::kSamplerCells; ++i)
    {
        const auto name = proc.getSamplerCell (0, i);
        auto& c = cells[(size_t) i];
        c.setToggleState (s.isSample && name.isNotEmpty() && name.toStdString() == s.sampleName, juce::dontSendNotification);
        c.setTooltip (name.isEmpty() ? "Empty memory: click to pick a file" : name + " (right-click to clear)");
        c.setAlpha (name.isEmpty() ? 0.45f : 1.0f);
    }
    layerBox.setSelectedId (slot + 1, juce::dontSendNotification);
    mseg.setSlot (slot);
    mseg.setAlpha (proc.getPatch().slots[(size_t) slot].isSample ? 1.0f : 0.4f);
    sourceBox.setSelectedId (s.isSample ? 2 : 1, juce::dontSendNotification);
    const float a = s.isSample ? 1.0f : 0.5f;
    for (auto& k : knobs) { k.s.setAlpha (a); k.l.setAlpha (a); }
    repaint();
}

void SamplerPanel::paint (juce::Graphics& g)
{
    using namespace theme;
    paintCard (g, getLocalBounds().toFloat(), "Sample source");
    const auto& s = proc.getPatch().slots[(size_t) slot];

    paintInset (g, zone.toFloat(), 3.0f);
    if (s.isSample && s.sample != nullptr)
    {
        drawTrace (g, s.sample->mono, zone.toFloat().reduced (4.0f, 14.0f), red, 0.9f);
        g.setColour (ink);
        g.setFont (mono (11.0f, true));
        const double dur = (double) s.sample->mono.size() / std::max (1, s.sample->rate);
        g.drawText (juce::String (s.sampleName) + "   " + juce::String (dur, 2) + " s", zone.reduced (8, 3), juce::Justification::topLeft);
        // trim markers: the dimmed parts are not played
        const auto z = zone.toFloat();
        const float xs = z.getX() + s.sampleStart * z.getWidth(), xe = z.getX() + s.sampleEnd * z.getWidth();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (z.getX(), z.getY(), xs - z.getX(), z.getHeight());
        g.fillRect (xe, z.getY(), z.getRight() - xe, z.getHeight());
        g.setColour (orange);
        g.fillRect (xs - 1.0f, z.getY(), 2.0f, z.getHeight());
        g.fillRect (xe - 1.0f, z.getY(), 2.0f, z.getHeight());
        g.setFont (mono (9.0f, true));
        g.drawText ("START", (int) xs + 3, (int) z.getBottom() - 14, 40, 12, juce::Justification::left);
        g.drawText ("END", (int) xe - 43, (int) z.getBottom() - 14, 40, 12, juce::Justification::right);
        g.setColour (dim);
        g.setFont (condensed (16.0f));
        g.drawText (juce::String::charToString (0x00d7), clearRect, juce::Justification::centred);
    }
    else
    {
        g.setColour (dropHover ? red : dim);
        g.setFont (condensed (14.0f).withExtraKerningFactor (0.1f));
        g.drawText (s.isSample ? "FILE MISSING - CLICK TO LOAD" : "DROP AUDIO / CLICK TO LOAD A SAMPLE FOR THIS LAYER", zone, juce::Justification::centred);
    }
    if (dropHover)
    {
        g.setColour (red);
        g.drawRoundedRectangle (zone.toFloat(), 3.0f, 2.0f);
    }
}

void SamplerPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    {
        auto hdr = r.removeFromTop (26);
        sourceBox.setBounds (hdr.removeFromRight (110));
        hdr.removeFromRight (8);
        layerBox.setBounds (hdr.removeFromRight (110));
    }
    r.removeFromTop (6);
    zone = r.removeFromTop (112);
    clearRect = juce::Rectangle<int> (zone.getRight() - 28, zone.getY() + 2, 26, 22);
    r.removeFromTop (8);

    auto top = r.removeFromTop (26);
    vaultBtn.setBounds (top.removeFromLeft (90)); top.removeFromLeft (8);
    role.setBounds (top.removeFromLeft (100)); top.removeFromLeft (6);
    curve.setBounds (top.removeFromLeft (90)); top.removeFromLeft (10);
    muteBtn.setBounds (top.removeFromLeft (30)); top.removeFromLeft (4);
    soloBtn.setBounds (top.removeFromLeft (30)); top.removeFromLeft (4);
    lockBtn.setBounds (top.removeFromLeft (30));
    r.removeFromTop (10);

    auto cellRow = r.removeFromTop (26);
    const int cw = (cellRow.getWidth() - 7 * 4) / CetanuProcessor::kSamplerCells;
    for (auto& c : cells) { c.setBounds (cellRow.removeFromLeft (cw)); cellRow.removeFromLeft (4); }
    r.removeFromTop (14);

    auto kr = r.removeFromTop (100);
    r.removeFromTop (6);
    mseg.setBounds (r);
    const int kw = kr.getWidth() / 5;
    for (auto& k : knobs)
    {
        auto cell = kr.removeFromLeft (kw);
        k.l.setBounds (cell.removeFromTop (14));
        k.s.setBounds (cell);
    }
}

int SamplerPanel::markerAt (juce::Point<int> p) const
{
    const auto& s = proc.getPatch().slots[(size_t) slot];
    if (! s.isSample || ! zone.contains (p)) return 0;
    const float x = (float) p.x;
    const float xs = (float) zone.getX() + s.sampleStart * (float) zone.getWidth();
    const float xe = (float) zone.getX() + s.sampleEnd * (float) zone.getWidth();
    const float ds = std::abs (x - xs), de = std::abs (x - xe);
    if (std::min (ds, de) > 7.0f) return 0;
    return ds <= de ? 1 : 2;
}

void SamplerPanel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (markerAt (e.getPosition()) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void SamplerPanel::mouseDown (const juce::MouseEvent& e)
{
    moved = false;
    dragMarker = markerAt (e.getPosition());
    if (dragMarker) proc.checkpoint();
}

void SamplerPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragMarker) return;
    moved = true;
    const float f = juce::jlimit (0.0f, 1.0f, (float) (e.x - zone.getX()) / (float) zone.getWidth());
    const int which = dragMarker;
    proc.edit ([this, f, which] (kf::KickPatch& k)
    {
        auto& s = k.slots[(size_t) slot];
        if (which == 1) s.sampleStart = std::min (f, s.sampleEnd - 0.01f);
        else            s.sampleEnd = std::max (f, s.sampleStart + 0.01f);
    }, false);
}

void SamplerPanel::mouseUp (const juce::MouseEvent& e)
{
    const bool wasMarker = dragMarker != 0;
    dragMarker = 0;
    if (wasMarker) return;
    const auto& s = proc.getPatch().slots[(size_t) slot];
    if (s.isSample && clearRect.contains (e.getPosition())) { proc.clearSlot (slot); return; }
    if (zone.contains (e.getPosition()) && openVault) openVault (slot);
}

bool SamplerPanel::isInterestedInFileDrag (const juce::StringArray& f) { return anyAudio (f); }

void SamplerPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dropHover = false;
    for (auto& f : files)
        if (isAudioFile (f)) { proc.loadFileIntoSlot (slot, juce::File (f)); break; }
    repaint();
}

// ------------------------------------------------------- bank / vault ------
ManagerOverlay::ManagerOverlay (CetanuProcessor& p, Kind k, int target, std::function<void()> close)
    : proc (p), kind (k), targetSlot (target), onClose (std::move (close))
{
    setWantsKeyboardFocus (true);
    list.setModel (this);
    list.setRowHeight (24);
    addAndMakeVisible (list);

    search.setTextToShowWhenEmpty ("search...", theme::dim);
    search.onTextChange = [this] { rescan(); };
    addAndMakeVisible (search);
    favOnly.setButtonText ("Favourites");
    favOnly.onClick = [this] { rescan(); };
    addAndMakeVisible (favOnly);

    status.setFont (theme::mono (10.0f));
    status.setColour (juce::Label::textColourId, theme::red);
    addAndMakeVisible (status);

    closeBtn.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeBtn);
    treeList.setTooltip ("Click the arrow to open or close a folder. Shift + click opens or closes the folder with all its sub folders");
    treeList.setModel (&treeModel);
    treeList.setRowHeight (24);
    treeList.setColour (juce::ListBox::backgroundColourId, juce::Colours::black.withAlpha (0.35f));
    treeList.setColour (juce::ListBox::outlineColourId, juce::Colours::white.withAlpha (0.1f));
    treeList.setOutlineThickness (1);
    addAndMakeVisible (treeList);
    if (kind == Vault)
    {
        autoPlay.setButtonText ("Auto-play on click");
        autoPlay.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (autoPlay);
        playBtn.setTooltip ("Play the selected sample");
        stopBtn.setTooltip ("Stop");
        playBtn.onClick = [this] { if (preview != nullptr) proc.auditionSample (preview); };
        stopBtn.onClick = [this] { proc.stopAudition(); };
        addAndMakeVisible (playBtn);
        addAndMakeVisible (stopBtn);
    }
    upBtn.setTooltip ("Up one folder");
    upBtn.onClick = [this] { enterFolder (njo::mgr::parentRel (curFolder)); };
    addAndMakeVisible (upBtn);

    if (kind == Bank)
    {
        addButton ("LOAD", [this] { if (auto* r = selected()) loadRow (*r, -1); else setStatus ("SELECT A PRESET FIRST"); });
        addButton ("SAVE AS NEW", [this]
        {
            const auto folder = currentFolderPath().fromFirstOccurrenceOf ("presets", false, false).trimCharactersAtStart ("/");
            if (refuseFactory (folder)) return;
            prompt ("Save preset as new", proc.getCurrentPresetName() == "Init" ? juce::String ("My kick") : proc.getCurrentPresetName(),
                    [this, folder] (juce::String n)
                    {
                        if (n.trim().isEmpty()) return;
                        setStatus (proc.savePreset (n, folder).isNotEmpty() ? "SAVED " + n.toUpperCase() : "COULD NOT SAVE");
                        rescan();
                    });
        });
        addButton ("OVERWRITE", [this]
        {
            auto* r = selected();
            if (r == nullptr || r->isFolder) { setStatus ("SELECT A PRESET FIRST"); return; }
            if (refuseFactory (r->id)) return;
            const auto id = r->id;
            confirm ("Overwrite preset", "Replace \"" + r->label + "\" with the current kick?", [this, id]
            {
                const auto name = juce::File (id).getFileNameWithoutExtension();
                for (auto& pr : proc.listPresets())
                    if (pr.id == id) { setStatus (proc.savePreset (pr.name, pr.folder, id).isNotEmpty() ? "OVERWROTE " + pr.name.toUpperCase() : "COULD NOT SAVE"); rescan(); return; }
                setStatus ("PRESET NOT FOUND " + name);
            });
        });
    }
    else
    {
        addButton ("ADD FILES", [this]
        {
            const auto folder = currentFolderPath().fromFirstOccurrenceOf ("samples", false, false).trimCharactersAtStart ("/");
            if (refuseFactory (folder)) return;
            chooser = std::make_unique<juce::FileChooser> ("Add audio to the Sound Vault",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this, folder] (const juce::FileChooser& fc)
                                  {
                                      int n = 0;
                                      for (auto& f : fc.getResults()) if (proc.importToVault (f, folder).isNotEmpty()) ++n;
                                      setStatus (juce::String (n) + " FILE(S) ADDED");
                                      rescan();
                                  });
        });
        if (targetSlot >= 0)
            addButton ("LOAD", [this] { if (auto* r = selected()) loadRow (*r, targetSlot); else setStatus ("SELECT A FILE FIRST"); });
        else
        {
            addButton ("LOAD TO LAYER...", [this]
            {
                if (selected() == nullptr) { setStatus ("SELECT A FILE FIRST"); return; }
                juce::PopupMenu m;
                for (int i = 0; i < kf::kMaxSlots; ++i)
                {
                    const auto& s = proc.getPatch().slots[(size_t) i];
                    m.addItem (i + 1, "Layer " + juce::String (i + 1) + (s.isSample ? "  (sample)" : s.active ? "  (synth)" : "  (empty)"));
                }
                m.showMenuAsync (juce::PopupMenu::Options(), [this] (int id)
                {
                    if (id > 0) if (auto* r = selected()) loadRow (*r, id - 1);
                });
            });
        }
    }

    addButton ("RENAME", [this]
    {
        auto* r = selected();
        if (r == nullptr) return;
        const Row row = *r;
        if (refuseFactory (row.id)) return;
        const auto initial = row.isFolder ? njo::mgr::leafRel (row.id.fromFirstOccurrenceOf (area(), false, false).trimCharactersAtStart ("/"))
                                          : (kind == Bank ? row.label : njo::mgr::stemOf (njo::mgr::leafRel (row.id)));
        prompt (row.isFolder ? "Rename folder" : "Rename", initial, [this, row] (juce::String to)
        {
            bool ok = false;
            if (row.isFolder)      ok = proc.getStore().folderRename (row.id, to).isNotEmpty();
            else if (kind == Bank) ok = proc.renamePreset (row.id, to).isNotEmpty();
            else                   ok = proc.renameVaultFile (row.id, to).isNotEmpty();
            setStatus (ok ? "RENAMED" : "RENAME FAILED (NAME TAKEN?)");
            rescan();
        });
    });
    addButton ("DELETE", [this]
    {
        auto* r = selected();
        if (r == nullptr) return;
        const Row row = *r;
        const int n = row.isFolder ? proc.getStore().folderFileCount (row.id) : 0;
        confirm ("Delete", row.isFolder ? "Delete folder \"" + row.label + "\" with " + juce::String (n) + " file(s)?"
                                         : "Delete \"" + row.label + "\" for good?",
                 [this, row]
                 {
                     bool ok;
                     if (row.isFolder)      ok = proc.getStore().folderDelete (row.id);
                     else if (kind == Bank) ok = proc.deletePreset (row.id);
                     else                   ok = proc.deleteVaultFile (row.id);
                     setStatus (ok ? "DELETED" : "COULD NOT DELETE");
                     rescan();
                 });
    });
    addButton ("FAVOURITE", [this]
    {
        auto* r = selected();
        if (r == nullptr || r->isFolder) return;
        const bool now = proc.toggleFavourite ((kind == Bank ? "p:" : "s:") + r->id);
        setStatus (now ? "ADDED TO FAVOURITES" : "REMOVED FROM FAVOURITES");
        rescan();
    });
    addButton ("NEW FOLDER", [this]
    {
        const auto parent = currentFolderPath();
        if (refuseFactory (parent)) return;
        prompt ("New folder", "New folder", [this, parent] (juce::String n)
        {
            setStatus (proc.getStore().folderCreate (parent, n).isNotEmpty() ? "FOLDER CREATED" : "COULD NOT CREATE FOLDER");
            rescan();
        });
    });
    addButton ("MOVE TO...", [this] { moveMenu(); });
    addButton ("OPEN FOLDER", [this] { (kind == Bank ? proc.getPresetFolder() : proc.getSamplesFolder()).startAsProcess(); });
    addButton ("RESCAN", [this] { rescan(); setStatus ("RESCANNED"); });

    rescan();
    setStatus (kind == Vault ? "DROP AUDIO FILES HERE TO ADD THEM" : "DOUBLE-CLICK A PRESET TO LOAD IT");
    grabKeyboardFocus();
}

void ManagerOverlay::addButton (const juce::String& text, std::function<void()> fn)
{
    auto b = std::make_unique<juce::TextButton> (text);
    b->onClick = std::move (fn);
    addAndMakeVisible (*b);
    buttons.push_back (std::move (b));
}

void ManagerOverlay::setStatus (const juce::String& s) { status.setText (s, juce::dontSendNotification); }

const ManagerOverlay::Row* ManagerOverlay::selected() const
{
    const int r = list.getSelectedRow();
    return (r >= 0 && r < (int) rows.size()) ? &rows[(size_t) r] : nullptr;
}

juce::String ManagerOverlay::currentFolderPath() const
{
    if (auto* r = selected())
    {
        if (r->isFolder) return r->id;
        return r->folder.isEmpty() ? area() : area() + "/" + r->folder;
    }
    return curFolder.isEmpty() ? area() : area() + "/" + curFolder;
}

bool ManagerOverlay::isFactory (const juce::String& s) const { return ("/" + s + "/").contains ("/Factory/"); }

bool ManagerOverlay::refuseFactory (const juce::String& s)
{
    if (! isFactory (s)) return false;
    setStatus ("FACTORY IS READ ONLY - USE THE USER FOLDER");
    return true;
}

void ManagerOverlay::enterFolder (const juce::String& rel)
{
    curFolder = rel;
    search.setText ({}, false);
    favOnly.setToggleState (false, juce::dontSendNotification);
    list.deselectAllRows();
    rescan();
}

ManagerOverlay::~ManagerOverlay() { proc.stopAudition(); }

void ManagerOverlay::TreeModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool isSelected)
{
    using namespace theme;
    if (row < 0 || row >= (int) owner.treeRows.size()) return;
    const auto& t = owner.treeRows[(size_t) row];
    if (isSelected)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffa3140c), 0, 0, juce::Colour (0xff5a0b07), 0, (float) h, false));
        g.fillRect (0, 0, w, h);
    }
    const int x = 6 + t.depth * 14;
    g.setColour (isSelected ? juce::Colours::white : orange);
    g.setFont (condensed (13.0f));
    if (t.hasKids) g.drawText (juce::String::charToString (t.open ? 0x25be : 0x25b8), x, 0, 14, h, juce::Justification::centred);
    g.setColour (isSelected ? juce::Colours::white : (t.depth == 0 ? juce::Colour (0xffffb199) : ink));
    g.setFont (condensed (14.0f));
    g.drawText (t.label.toUpperCase(), x + 16, 0, w - x - 18, h, juce::Justification::centredLeft);
}

void ManagerOverlay::TreeModel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= (int) owner.treeRows.size()) return;
    const auto t = owner.treeRows[(size_t) row];
    if (t.hasKids && e.x >= 4 + t.depth * 14 && e.x < 22 + t.depth * 14)
    {
        owner.toggleFolder (t.rel, ! t.open, e.mods.isShiftDown());   // shift: the whole branch with all its sub folders
        owner.rescan();
        return;
    }
    owner.enterFolder (t.rel);
}

void ManagerOverlay::toggleFolder (const juce::String& rel, bool open, bool wholeBranch)
{
    auto apply = [&] (const juce::String& f) { if (open) expanded.insert (f); else expanded.erase (f); };
    apply (rel);
    if (! wholeBranch) return;
    const auto prefix = rel.isEmpty() ? juce::String() : rel + "/";
    for (auto& f : proc.getStore().folders (area()))
        if (prefix.isEmpty() || f.startsWith (prefix)) apply (f);
}

void ManagerOverlay::rebuildTree (const std::vector<juce::String>& folders)
{
    // the folders on the way to the folder being viewed are always open
    for (juce::String f = curFolder; f.isNotEmpty(); f = njo::mgr::parentRel (f)) expanded.insert (njo::mgr::parentRel (f));
    expanded.insert ({});
    treeRows.clear();
    treeRows.push_back ({ {}, kind == Bank ? "Presets" : "Samples", 0, ! folders.empty(), expanded.count ({}) > 0 });
    std::function<void (const juce::String&, int)> add = [&] (const juce::String& parent, int depth)
    {
        for (auto& f : folders)
        {
            if (njo::mgr::parentRel (f) != parent) continue;
            bool kids = false;
            for (auto& g2 : folders) if (njo::mgr::parentRel (g2) == f) { kids = true; break; }
            const bool open = expanded.count (f) > 0;
            treeRows.push_back ({ f, njo::mgr::leafRel (f), depth, kids, open });
            if (kids && open) add (f, depth + 1);
        }
    };
    if (expanded.count ({}) > 0) add ({}, 1);
    treeList.updateContent();
    int sel = -1;
    if (! flat) for (size_t i = 0; i < treeRows.size(); ++i) if (treeRows[i].rel == curFolder) sel = (int) i;
    if (sel >= 0) treeList.selectRow (sel, true, false); else treeList.deselectAllRows();
    treeList.repaint();
}

void ManagerOverlay::rescan()
{
    const auto keepId = selected() != nullptr ? selected()->id : juce::String();
    const auto fav = proc.getFavourites();
    const auto q = search.getText().trim().toLowerCase();
    const bool onlyFav = favOnly.getToggleState();
    const auto prefix = kind == Bank ? "p:" : "s:";
    flat = q.isNotEmpty() || onlyFav;

    struct Item { juce::String id, label, folder; double dur = 0; juce::int64 size = 0; };
    std::vector<Item> items;
    if (kind == Bank)
        for (auto& p : proc.listPresets()) items.push_back ({ p.id, p.name.isNotEmpty() ? p.name : njo::mgr::stemOf (njo::mgr::leafRel (p.id)), p.folder, 0, 0 });
    else
        for (auto& r : proc.listVault()) items.push_back ({ r.id, r.label, r.folder, r.dur, r.size });

    auto folders = proc.getStore().folders (area());
    std::sort (folders.begin(), folders.end(), [] (const juce::String& a, const juce::String& b) { return a.compareNatural (b) < 0; });
    std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.label.compareNatural (b.label) < 0; });
    if (curFolder.isNotEmpty() && std::find (folders.begin(), folders.end(), curFolder) == folders.end()) curFolder = {};   // the folder is gone

    rows.clear();
    auto addItem = [&] (const Item& it)
    {
        Row r; r.id = it.id; r.label = it.label; r.folder = it.folder; r.fav = fav.count (prefix + it.id) > 0; r.dur = it.dur; r.size = it.size;
        rows.push_back (r);
    };
    if (flat)
    {
        // a search looks through every folder
        for (auto& it : items)
        {
            if (onlyFav && fav.count (prefix + it.id) == 0) continue;
            if (q.isNotEmpty() && ! (it.label.toLowerCase().contains (q) || it.folder.toLowerCase().contains (q))) continue;
            addItem (it);
        }
    }
    else
    {
        // explorer view: the sub folders of the folder being viewed, then its files
        for (auto& f : folders)
        {
            if (njo::mgr::parentRel (f) != curFolder) continue;
            Row hdr; hdr.isFolder = true; hdr.id = area() + "/" + f; hdr.label = njo::mgr::leafRel (f);
            rows.push_back (hdr);
        }
        for (auto& it : items) if (it.folder == curFolder) addItem (it);
    }
    rebuildTree (folders);
    list.updateContent();
    int sel = -1;
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].id == keepId) sel = (int) i;
    if (sel >= 0) list.selectRow (sel);
    list.repaint();
    updatePreview();
    repaint();
}

void ManagerOverlay::loadRow (const Row& r, int slot)
{
    if (r.isFolder) { enterFolder (r.id.fromFirstOccurrenceOf (area(), false, false).trimCharactersAtStart ("/")); return; }
    if (kind == Bank)
    {
        if (proc.loadPreset (r.id))
        {
            const int miss = proc.missingSamplesInLastLoad();
            setStatus ("LOADED " + r.label.toUpperCase() + (miss ? "  (" + juce::String (miss) + " FILE(S) NOT IN SOUND VAULT)" : ""));
            list.repaint();
        }
        else setStatus ("COULD NOT LOAD");
        return;
    }
    if (slot < 0 && ! pick) { setStatus ("PICK LOAD TO LAYER"); return; }
    if (pick ? pick (r.id) : proc.loadVaultFileIntoSlot (slot, r.id))
    {
        setStatus ("LOADED " + r.label.toUpperCase());
        if (onClose && targetSlot >= 0) onClose(); // opened for one specific layer: close once loaded
    }
    else setStatus ("COULD NOT READ THAT FILE");
}

void ManagerOverlay::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= (int) rows.size()) return;
    loadRow (rows[(size_t) row], targetSlot >= 0 ? targetSlot : (kind == Vault ? proc.nextSampleSlot() : -1));
}

void ManagerOverlay::updatePreview()
{
    preview = nullptr;
    if (kind == Vault)
        if (auto* r = selected()) if (! r->isFolder) preview = proc.getVaultSample (r->id);
    if (kind == Vault)
    {
        if (preview != nullptr && autoPlay.getToggleState()) proc.auditionSample (preview);   // click to hear it
        else proc.stopAudition();
    }
}

void ManagerOverlay::moveMenu()
{
    auto* r = selected();
    if (r == nullptr || r->isFolder) { setStatus ("SELECT A FILE FIRST"); return; }
    const auto id = r->id;
    if (refuseFactory (id)) return;
    juce::PopupMenu m;
    m.addItem (1, "(top level)");
    auto folders = proc.getStore().folders (area());
    for (size_t i = 0; i < folders.size(); ++i) m.addItem ((int) i + 2, folders[i], ! isFactory (folders[i]));
    m.showMenuAsync (juce::PopupMenu::Options(), [this, id, folders] (int pick)
    {
        if (pick <= 0) return;
        const auto dest = pick == 1 ? area() : area() + "/" + folders[(size_t) pick - 2];
        const bool ok = kind == Bank ? proc.movePreset (id, dest.fromFirstOccurrenceOf ("presets", false, false).trimCharactersAtStart ("/"))
                                     : proc.moveVaultFile (id, dest).isNotEmpty();
        setStatus (ok ? "MOVED" : "MOVE FAILED");
        rescan();
    });
}

void ManagerOverlay::prompt (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done)
{
    auto* aw = new juce::AlertWindow (title, "Name:", juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", initial);
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, done] (int r)
    {
        if (r == 1 && done) done (aw->getTextEditorContents ("name"));
        delete aw;
    }), false);
}

void ManagerOverlay::confirm (const juce::String& title, const juce::String& message, std::function<void()> yes)
{
    juce::Component::SafePointer<ManagerOverlay> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle (title).withMessage (message).withButton ("OK").withButton ("Cancel"),
                                  [safe, yes] (int r) { if (r == 1 && safe != nullptr) yes(); });
}

void ManagerOverlay::paint (juce::Graphics& g)
{
    using namespace theme;
    g.fillAll (juce::Colours::black.withAlpha (0.65f));
    paintCard (g, panelRect.toFloat(), kind == Bank ? "Preset Bank" : "Sound Vault");

    // column header of the list
    {
        g.setColour (dim);
        g.setFont (mono (10.0f, true));
        g.drawText (flat ? "NAME / FOLDER" : "NAME", headerRect.getX() + 8, headerRect.getY(), 300, headerRect.getHeight(), juce::Justification::centredLeft);
        if (kind == Vault)
        {
            g.drawText ("LENGTH", headerRect.getRight() - 160, headerRect.getY(), 60, headerRect.getHeight(), juce::Justification::centredRight);
            g.drawText ("SIZE", headerRect.getRight() - 90, headerRect.getY(), 76, headerRect.getHeight(), juce::Justification::centredRight);
        }
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine (headerRect.getBottom() - 1, (float) headerRect.getX(), (float) headerRect.getRight());
    }

    // path bar: Samples > Factory > Kicks, every part is clickable
    paintInset (g, pathRect.toFloat(), 3.0f);
    pathHits.clear();
    {
        juce::StringArray parts;
        parts.add (kind == Bank ? "Presets" : "Samples");
        if (flat) parts.add ("search results");
        else if (curFolder.isNotEmpty()) parts.addArray (juce::StringArray::fromTokens (curFolder, "/", ""));
        g.setFont (condensed (14.0f));
        int x = pathRect.getX() + 8;
        for (int i = 0; i < parts.size(); ++i)
        {
            const bool last = i == parts.size() - 1;
            const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), parts[i].toUpperCase()) + 4;
            g.setColour (last ? juce::Colours::white : orange);
            g.drawText (parts[i].toUpperCase(), x, pathRect.getY(), w, pathRect.getHeight(), juce::Justification::centredLeft);
            if (! flat)
            {
                juce::StringArray up;
                for (int k = 1; k <= i; ++k) up.add (parts[k]);
                pathHits.push_back ({ juce::Rectangle<int> (x, pathRect.getY(), w, pathRect.getHeight()), up.joinIntoString ("/") });
            }
            x += w;
            if (! last)
            {
                g.setColour (dim);
                g.drawText (juce::String::charToString (0x203a), x, pathRect.getY(), 16, pathRect.getHeight(), juce::Justification::centred);
                x += 16;
            }
        }
    }

    if (kind == Vault)
    {
        paintInset (g, previewRect.toFloat(), 3.0f);
        if (preview != nullptr)
        {
            drawTrace (g, preview->mono, previewRect.toFloat().reduced (3.0f), red, 0.9f);
            g.setColour (dim);
            g.setFont (mono (10.0f));
            g.drawText (juce::String ((double) preview->mono.size() / std::max (1, preview->rate), 2) + " s  "
                            + juce::String (preview->rate / 1000.0, 1) + " kHz",
                        previewRect.reduced (6, 3), juce::Justification::topRight);
        }
        else
        {
            g.setColour (dim);
            g.setFont (condensed (12.0f));
            g.drawText ("NO PREVIEW", previewRect, juce::Justification::centred);
        }
    }
}

void ManagerOverlay::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool isSelected)
{
    using namespace theme;
    if (row < 0 || row >= (int) rows.size()) return;
    const auto& r = rows[(size_t) row];
    if (isSelected)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffa3140c), 0, 0, juce::Colour (0xff5a0b07), 0, (float) h, false));
        g.fillRect (0, 0, w, h);
    }
    const int x = 8 + r.depth * 16;
    if (r.isFolder)
    {
        g.setColour (isSelected ? juce::Colours::white : orange);
        g.setFont (condensed (14.0f));
        g.drawText (juce::String::charToString (0x25b8) + "  " + r.label.toUpperCase(), x, 0, w - x - 8, h, juce::Justification::centredLeft);
        return;
    }
    g.setColour (isSelected ? juce::Colours::white : ink);
    g.setFont (condensed (14.0f));
    auto name = r.label;
    if (kind == Bank && r.id == proc.getCurrentPresetId()) name += "   (current)";
    g.drawText ((r.fav ? juce::String::charToString (0x2605) + " " : juce::String ("  ")) + name, x, 0, w - x - (kind == Vault ? 170 : 90), h, juce::Justification::centredLeft);
    if (flat && r.folder.isNotEmpty())
    {
        g.setColour (isSelected ? juce::Colours::white.withAlpha (0.7f) : dim);
        g.setFont (mono (10.0f));
        g.drawText (r.folder, w - 170 - 220, 0, 214, h, juce::Justification::centredRight);
    }
    if (kind == Vault)
    {
        g.setColour (isSelected ? juce::Colours::white.withAlpha (0.8f) : dim);
        g.setFont (mono (10.0f));
        g.drawText (njo::mgr::fmtBytes (r.size), w - 84, 0, 76, h, juce::Justification::centredRight);
        g.drawText (r.dur > 0.0 ? juce::String (r.dur, 2) + " s" : juce::String ("-"), w - 160, 0, 60, h, juce::Justification::centredRight);
    }
}

void ManagerOverlay::resized()
{
    panelRect = getLocalBounds().withSizeKeepingCentre (1000, 600);
    auto r = panelRect.reduced (14);
    r.removeFromTop (30);
    closeBtn.setBounds (panelRect.getRight() - 38, panelRect.getY() + 6, 26, 22);

    auto right = r.removeFromRight (170);
    r.removeFromRight (10);
    status.setBounds (r.removeFromBottom (18));
    treeList.setBounds (r.removeFromLeft (190));
    r.removeFromLeft (10);
    auto bar = r.removeFromTop (26);
    favOnly.setBounds (bar.removeFromRight (110));
    search.setBounds (bar);
    r.removeFromTop (6);
    auto pathBar = r.removeFromTop (24);
    upBtn.setBounds (pathBar.removeFromLeft (30));
    pathBar.removeFromLeft (6);
    pathRect = pathBar;
    r.removeFromTop (6);
    headerRect = r.removeFromTop (18);
    list.setBounds (r);

    if (kind == Vault)
    {
        previewRect = right.removeFromTop (70); right.removeFromTop (6);
        auto pb = right.removeFromTop (26);
        playBtn.setBounds (pb.removeFromLeft (80)); pb.removeFromLeft (6);
        stopBtn.setBounds (pb.removeFromLeft (80));
        right.removeFromTop (2);
        autoPlay.setBounds (right.removeFromTop (22));
        right.removeFromTop (6);
    }
    for (auto& b : buttons)
    {
        b->setBounds (right.removeFromTop (28));
        right.removeFromTop (5);
    }
}

void ManagerOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (! panelRect.contains (e.getPosition()) && onClose) { onClose(); return; } // click on the scrim closes
    for (auto& h : pathHits) if (h.first.contains (e.getPosition())) { enterFolder (h.second); return; }
}

void ManagerOverlay::filesDropped (const juce::StringArray& files, int, int)
{
    const auto folder = currentFolderPath().fromFirstOccurrenceOf ("samples", false, false).trimCharactersAtStart ("/");
    if (refuseFactory (folder)) return;
    int n = 0;
    for (auto& f : files) if (isAudioFile (f) && proc.importToVault (juce::File (f), folder).isNotEmpty()) ++n;
    setStatus (juce::String (n) + " FILE(S) ADDED");
    rescan();
}

bool ManagerOverlay::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    if (k == juce::KeyPress::backspaceKey && search.getText().isEmpty() && ! search.hasKeyboardFocus (false)) { enterFolder (njo::mgr::parentRel (curFolder)); return true; }
    if (k == juce::KeyPress::returnKey) { if (auto* r = selected()) if (r->isFolder) { loadRow (*r, -1); return true; } }
    return false;
}
} // namespace kfui

// ----------------------------------------------------------------- editor ---
namespace theme = kfui::theme;

CetanuEditor::CetanuEditor (CetanuProcessor& p)
    : AudioProcessorEditor (&p), proc (p), dragSource (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&laf);
    auto openVaultFor = [this] (int slot) { openOverlay (kfui::ManagerOverlay::Vault, slot); };

    // header
    static const char* tabNames[5] = { "SOUND", "SYNTH", "SAMPLE", "FX", "MOD" };
    static const int tabPage[5] = { 0, 3, 1, 2, 4 };   // page index behind each tab
    for (int i = 0; i < 5; ++i)
    {
        tabs[i].setButtonText (tabNames[i]);
        tabs[i].setClickingTogglesState (false);
        tabs[i].onClick = [this, i] { showPage (tabPage[i]); };
        addAndMakeVisible (tabs[i]);
    }
    prevBtn.onClick = [this] { proc.stepPreset (-1); };
    nextBtn.onClick = [this] { proc.stepPreset (1); };
    presetName.onClick = [this] { openOverlay (kfui::ManagerOverlay::Bank, -1); };
    saveBtn.onClick = [this] { savePreset(); };
    bankBtn.onClick = [this] { openOverlay (kfui::ManagerOverlay::Bank, -1); };
    vaultBtn.onClick = [this] { openOverlay (kfui::ManagerOverlay::Vault, -1); };
    presetName.setTooltip ("Open the Preset Bank");
    bankBtn.setTooltip ("Preset Bank: save, rename, delete and organise presets");
    vaultBtn.setTooltip ("Sound Vault: your samples (Documents/Cetanu/Samples)");
    for (auto* b : { &prevBtn, &nextBtn, &presetName, &saveBtn, &bankBtn, &vaultBtn }) addAndMakeVisible (*b);
    addAndMakeVisible (meter);

    // control strip
    for (int i = 0; i < kf::styleCount(); ++i) styleBox.addItem (kf::styleName (i), i + 1);
    styleBox.onChange = [this] { if (! refreshing) proc.setStyle (styleBox.getSelectedId() - 1, true); };
    addAndMakeVisible (styleBox);
    viewBox.addItemList ({ "Parts", "Focus", "Sum" }, 1);
    viewBox.setSelectedId (1, juce::dontSendNotification);
    viewBox.onChange = [this] { wave.setMode ((kfui::WaveformView::Mode) viewBox.getSelectedId()); };
    addAndMakeVisible (viewBox);

    randomBtn.onClick = [this] { proc.randomizeAll(); };
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    exportBtn.onClick = [this] { exportKick(); };
    stemsBtn.onClick = [this] { exportStems(); };
    playBtn.onStateChange = [this]
    {
        const int note = (int) proc.apvts.getRawParameterValue ("root")->load();
        if (playBtn.isDown() && ! playing) { playing = true; proc.keyboardState.noteOn (1, note, 1.0f); }
        else if (! playBtn.isDown() && playing) { playing = false; proc.keyboardState.noteOff (1, note, 0.0f); }
    };
    randomBtn.setToggleState (true, juce::dontSendNotification); // lit red like the web UI's active tab
    for (auto* b : { &randomBtn, &undoBtn, &redoBtn, &exportBtn, &stemsBtn, &playBtn }) addAndMakeVisible (*b);
    addAndMakeVisible (dragSource);

    addKnob (chaos, "CHAOS", "chaos", *this);
    addKnob (bpm, "BPM", "bpm", *this);
    addKnob (root, "ROOT", "root", *this);
    addToggle (manualRender, manualRenderAtt, "Manual render", "manualRender", *this);
    manualRender.setTooltip ("Edits only change the patch; press RENDER (or the button next to it) to rebuild the kick. Keeps heavy patches responsive");
    renderBtn.onClick = [this] { proc.renderNow(); };
    addAndMakeVisible (renderBtn);
    chaos.slider.setTooltip ("Adds random pitch, stretch and FX variations on top of each roll");
    addToggle (hostSync, hostSyncAtt, "Host BPM", "hostSync", *this);
    addToggle (keyTrack, keyTrackAtt, "Key track", "keyTrack", *this);
    infoLabel.setFont (theme::mono (11.0f));
    infoLabel.setColour (juce::Label::textColourId, theme::red);
    addAndMakeVisible (infoLabel);

    for (auto* pg : { &soundPage, &samplerPage, &fxPage, &synthPage, &modPage }) addAndMakeVisible (*pg);

    // ---- sound page
    soundPage.addAndMakeVisible (wave);
    for (int i = 0; i < kf::kMaxSlots; ++i)
    {
        rows[(size_t) i] = std::make_unique<kfui::SlotRow> (proc, i, openVaultFor, [this] (int slot) { sampler->setSlot (slot); showPage (1); },
                                                  [this] (int slot) { rackBox.setSelectedId (slot + 2); showPage (2); });
        slotPanel.addAndMakeVisible (*rows[(size_t) i]);
    }
    slotPanel.setSize (kfui::rowW, kf::kMaxSlots * kfui::rowH);
    viewport.setViewedComponent (&slotPanel, false);
    viewport.setScrollBarsShown (true, false);
    soundPage.addAndMakeVisible (viewport);

    blendBox.addItemList ({ "Gentle", "Normal", "Tight" }, 1);
    blendBox.onChange = [this]
    {
        if (refreshing) return;
        const int v = blendBox.getSelectedId() - 1;
        proc.edit ([v] (kf::KickPatch& k) { k.alignBlend = v; });
    };
    soundPage.addAndMakeVisible (blendBox);
    addToggle (alignOn, alignAtt, "Align", "alignOn", soundPage);
    addToggle (phaseOn, phaseAtt, "Phase align", "phaseOn", soundPage);
    addToggle (cutBeat, cutAtt, "Cut at 1 beat", "cutAtBeat", soundPage);
    addToggle (autoGain, autoAtt, "Auto gain", "autoGain", soundPage);
    stretchCrunch.setButtonText ("Stretch crunch");
    stretchCrunch.onClick = [this] { if (! refreshing) { const bool v = stretchCrunch.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.stretchCrunch = v; }); } };
    soundPage.addAndMakeVisible (stretchCrunch);
    addKnob (out, "OUTPUT", "out", soundPage);
    analysis.setFont (theme::mono (11.0f));
    analysis.setColour (juce::Label::textColourId, theme::ink);
    analysis.setJustificationType (juce::Justification::topLeft);
    soundPage.addAndMakeVisible (analysis);

    // ---- sampler page
    sampler = std::make_unique<kfui::SamplerPanel> (proc, openVaultFor);
    samplerPage.addAndMakeVisible (*sampler);

    // ---- synth page
    synthPanel = std::make_unique<kfui::SynthPanel> (proc);
    synthPage.addAndMakeVisible (*synthPanel);
    modPanel = std::make_unique<kfui::ModPanel> (proc);
    modPage.addAndMakeVisible (*modPanel);
    auto openMod = [this] (int layerIdx, int env) { modPanel->setLayer (layerIdx); modPanel->selectEnv (env); showPage (4); };
    synthPanel->openMod = openMod;
    synthPanel->openVaultPick = [this] (std::function<bool (const juce::String&)> pickFn) { openOverlay (kfui::ManagerOverlay::Vault, 0, std::move (pickFn)); };
    synthPanel->openWtEditor = [this] (int layer) { openWtEditor (layer); };
    addChildComponent (wtEditor);
    addChildComponent (ftEditor);
    ftEditor.onCommit = [this] (const std::vector<float>& t) { proc.setRackFilterTable (ftLayer, ftFx, t); };
    ftEditor.onSave = [this] (const juce::String& label) { proc.saveRackFilterTableToVault (ftLayer, ftFx, label); };
    ftEditor.onVault = [this] (bool spectrum)
    {
        openOverlay (kfui::ManagerOverlay::Vault, 0, [this, spectrum] (const juce::String& id)
        {
            const bool ok = proc.loadRackFilterTableFromVault (ftLayer, ftFx, id, spectrum);
            if (ok)
            {
                juce::Component::SafePointer<CetanuEditor> safe (this);
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->openFtEditor (safe->ftLayer, safe->ftFx); });
            }
            return ok;
        });
    };
    ftEditor.onClose = [this] (const std::vector<float>&)
    {
        juce::Component::SafePointer<CetanuEditor> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->refreshFromPatch(); });
    };
    wtEditor.onCommit = [this] (const std::vector<std::vector<float>>& frames) { proc.setSlotWavetableFrames (wtEditorSlot, frames); };
    wtEditor.onSave = [this] (const juce::String& label)
    {
        proc.saveSlotWavetableToVault (wtEditorSlot, label);   // the layer now points at the vault file
    };
    wtEditor.onClose = [this]
    {
        juce::Component::SafePointer<CetanuEditor> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->refreshFromPatch(); });
    };

    // ---- fx page: rack selector (master chain / one rack per layer), then the chosen rack
    fxPage.addAndMakeVisible (masterFx);
    rackPanel = std::make_unique<kfui::RackPanel> (proc);
    rackPanel->openMod = openMod;
    rackPanel->openFtEditor = [this] (int layer, int fx) { openFtEditor (layer, fx); };
    rackPanel->openFtVault = [this] (bool, std::function<bool (const juce::String&)> pickFn) { openOverlay (kfui::ManagerOverlay::Vault, 0, std::move (pickFn)); };
    rackPanel->openIrVault = [this] (std::function<bool (const juce::String&)> pickFn) { openOverlay (kfui::ManagerOverlay::Vault, 0, std::move (pickFn)); };
    fxPage.addAndMakeVisible (*rackPanel);
    rackBox.addItem ("Master chain", 1);
    for (int i = 0; i < kf::kMaxSlots; ++i) rackBox.addItem ("Layer " + juce::String (i + 1), i + 2);
    rackBox.addItem ("Master rack", kf::kMaxSlots + 2);
    rackBox.setSelectedId (1, juce::dontSendNotification);
    rackBox.onChange = [this] { showRack (rackBox.getSelectedId() - 1); };
    fxPage.addAndMakeVisible (rackBox);
    rackPanel->setVisible (false);                 // starts on the master chain
    for (int i = 0; i < (int) kf::DistMode::Count; ++i) distMode.addItem (kf::distModeName ((kf::DistMode) i), i + 1);
    masterFx.addAndMakeVisible (distMode);
    distModeAtt = std::make_unique<kfui::ComboAtt> (proc.apvts, "distMode", distMode);
    addKnob (distDrive, "DRIVE", "distDrive", masterFx);
    addKnob (distMix, "MIX", "distMix", masterFx);
    addKnob (eqLow, "LOW", "eq1Gain", masterFx);
    addKnob (eqMid, "MID", "eq2Gain", masterFx);
    addKnob (eqHigh, "HIGH", "eq3Gain", masterFx);
    addKnob (trans, "TRANSIENT", "transAmt", masterFx);
    addKnob (shaper, "SHAPER", "shaperAmt", masterFx);
    addKnob (boost, "BASS", "boost", masterFx);
    addKnob (clipDrive, "CLIP", "clipDrive", masterFx);
    addKnob (ceiling, "CEILING", "ceiling", masterFx);
    distOn.setButtonText ("On");
    distOn.onClick = [this] { if (! refreshing) { const bool v = distOn.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.fx.distOn = v; }); } };
    masterFx.addAndMakeVisible (distOn);
    fxLock.setButtonText ("Lock FX chain through Randomize");
    fxLock.onClick = [this] { if (! refreshing) { const bool v = fxLock.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.fx.lock = v; }); } };
    masterFx.addAndMakeVisible (fxLock);
    fxDice.onClick = [this] { proc.randomizeFxOnly(); };
    masterFx.addAndMakeVisible (fxDice);

    keyboard.setAvailableRange (36, 84);
    keyboard.setKeyWidth (22.0f);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, theme::red.withAlpha (0.8f));
    addAndMakeVisible (keyboard);

    proc.onPatchChanged = [this]
    {
        juce::Component::SafePointer<CetanuEditor> safe (this);
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) refreshFromPatch();
        else juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->refreshFromPatch(); });
    };
    setSize (1200, 760); // last: resized() touches every child
    showPage (0);
    refreshFromPatch();
    startTimerHz (30);
}

CetanuEditor::~CetanuEditor()
{
    proc.onPatchChanged = nullptr;
    stopTimer();
    setLookAndFeel (nullptr);
}

void CetanuEditor::addKnob (Knob& k, const juce::String& name, const juce::String& id, juce::Component& parent)
{
    k.slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 14);
    k.slider.onDragStart = [this] { proc.checkpoint(); };
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (theme::condensed (11.0f));
    k.label.setColour (juce::Label::textColourId, theme::dim);
    parent.addAndMakeVisible (k.slider);
    parent.addAndMakeVisible (k.label);
    k.att = std::make_unique<kfui::SliderAtt> (proc.apvts, id, k.slider);
}

void CetanuEditor::addToggle (juce::ToggleButton& b, std::unique_ptr<kfui::ButtonAtt>& att,
                                 const juce::String& text, const juce::String& id, juce::Component& parent)
{
    b.setButtonText (text);
    parent.addAndMakeVisible (b);
    att = std::make_unique<kfui::ButtonAtt> (proc.apvts, id, b);
}

void CetanuEditor::showPage (int p)
{
    page = p;
    soundPage.setVisible (p == 0);
    samplerPage.setVisible (p == 1);
    fxPage.setVisible (p == 2);
    synthPage.setVisible (p == 3);
    modPage.setVisible (p == 4);
    static const int tabPage[5] = { 0, 3, 1, 2, 4 };
    for (int i = 0; i < 5; ++i) tabs[i].setToggleState (tabPage[i] == p, juce::dontSendNotification);
    if (p == 3) synthPanel->refresh();
    if (p == 4) modPanel->refresh();
    repaint();
}

void CetanuEditor::showRack (int item)
{
    if (item > 0) rackPanel->setLayer (item > kf::kMaxSlots ? -1 : item - 1);
    masterFx.setVisible (item == 0);
    rackPanel->setVisible (item > 0);
    repaint();
}

void CetanuEditor::openOverlay (kfui::ManagerOverlay::Kind kind, int targetSlot, std::function<bool (const juce::String&)> pick)
{
    closeOverlay();
    overlay = std::make_unique<kfui::ManagerOverlay> (proc, kind, targetSlot, [this]
    {
        juce::Component::SafePointer<CetanuEditor> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeOverlay(); });
    });
    overlay->pick = std::move (pick);
    addAndMakeVisible (*overlay);
    overlay->setBounds (getLocalBounds());
    overlay->toFront (true);
}

void CetanuEditor::openFtEditor (int layer, int fx)
{
    ftLayer = layer; ftFx = fx;
    const auto& rk = layer < 0 ? proc.getPatch().masterRack : proc.getPatch().slots[(size_t) juce::jlimit (0, kf::kMaxSlots - 1, layer)].rack;
    if (fx < 0 || fx >= rk.count || rk.slots[(size_t) fx].type != kf::FxType::FilterTable) return;
    const auto& x = rk.slots[(size_t) fx];
    ftEditor.setBounds (getLocalBounds());
    ftEditor.open (kf::fxextra::ftTable (x.data), 2.0f + 12.0f * x.p[3], x.mode == 1 ? 1 : 0, x.data.empty() ? juce::String ("built-in") : juce::String ("own table"));
    ftEditor.setPosition (x.p[2]);
    ftEditor.toFront (true);
}

void CetanuEditor::openWtEditor (int slot)
{
    wtEditorSlot = juce::jlimit (0, kf::kMaxSlots - 1, slot);
    const auto& sp = proc.getPatch().slots[(size_t) wtEditorSlot];
    auto frames = sp.wt != nullptr && ! sp.wt->mono.empty() ? kf::wtFramesFromFile (sp.wt->mono, sp.wtFrameSize) : kf::wtDefaultFrames();
    wtEditor.setBounds (getLocalBounds());
    wtEditor.open (frames, juce::String (sp.wtName));
    wtEditor.toFront (true);
}

void CetanuEditor::closeOverlay()
{
    if (overlay == nullptr) return;
    removeChildComponent (overlay.get());
    overlay.reset();
    refreshFromPatch();
}

void CetanuEditor::savePreset()
{
    if (proc.getCurrentPresetId().isNotEmpty())
    {
        const auto id = proc.getCurrentPresetId();
        proc.savePreset (proc.getCurrentPresetName(), njo::mgr::parentRel (id), id);
        refreshFromPatch();
    }
    else openOverlay (kfui::ManagerOverlay::Bank, -1); // no name yet: the Bank asks for one
}

void CetanuEditor::refreshFromPatch()
{
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    const auto& p = proc.getPatch();
    styleBox.setSelectedId (p.styleIndex + 1, juce::dontSendNotification);
    blendBox.setSelectedId (p.alignBlend + 1, juce::dontSendNotification);
    distOn.setToggleState (p.fx.distOn, juce::dontSendNotification);
    fxLock.setToggleState (p.fx.lock, juce::dontSendNotification);
    stretchCrunch.setToggleState (p.stretchCrunch, juce::dontSendNotification);
    for (int i = 0; i < kf::kMaxSlots; ++i) rows[(size_t) i]->refresh (p.slots[(size_t) i]);
    sampler->refresh();
    synthPanel->refresh();
    rackPanel->refresh();
    modPanel->refresh();
    for (int i = 0; i < kf::kMaxSlots; ++i)
    {
        const int n = proc.getPatch().slots[(size_t) i].rack.count;
        rackBox.changeItemText (i + 2, "Layer " + juce::String (i + 1) + (n > 0 ? "   (" + juce::String (n) + " FX)" : juce::String()));
    }
    {
        const int n = p.masterRack.count;
        rackBox.changeItemText (kf::kMaxSlots + 2, "Master rack" + (n > 0 ? "   (" + juce::String (n) + " FX)" : juce::String()));
    }
    wave.setData (proc.getRendered(), p);
    presetName.setButtonText (proc.getCurrentPresetName());
    if (auto r = proc.getRendered())
    {
        infoLabel.setText (juce::String (r->kick.size() * 1000.0 / r->sampleRate, 0) + " ms   PEAK "
                               + juce::String (20.0 * std::log10 (std::max (1e-6f, r->stats.peak)), 1) + " dB   GAIN "
                               + juce::String (r->stats.gainAppliedDb, 1) + " dB",
                           juce::dontSendNotification);
        analysis.setText ("LENGTH   " + juce::String (r->kick.size() * 1000.0 / r->sampleRate, 0) + " ms\n"
                              + "PEAK     " + juce::String (20.0 * std::log10 (std::max (1e-6f, r->stats.peak)), 1) + " dB\n"
                              + "GAIN     " + juce::String (r->stats.gainAppliedDb, 1) + " dB\n"
                              + "CLIPPED  " + juce::String (r->stats.clippedSamples) + " samples\n"
                              + "SEED     " + juce::String::toHexString ((int) p.rollSeed),
                          juce::dontSendNotification);
    }
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
    renderBtn.setEnabled (proc.isManualRender());
    renderBtn.setToggleState (proc.isRenderPending(), juce::dontSendNotification);
}

void CetanuEditor::timerCallback()
{
    meter.setLevel (proc.outPeak.exchange (0.0f));
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
    renderBtn.setEnabled (proc.isManualRender());
    renderBtn.setToggleState (proc.isRenderPending(), juce::dontSendNotification);
}

void CetanuEditor::exportKick()
{
    chooser = std::make_unique<juce::FileChooser> ("Export kick",
        juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (proc.makeTempDragFile().getFileName()), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != juce::File()) proc.writeKickWav (f.withFileExtension ("wav"));
                          });
}

void CetanuEditor::exportStems()
{
    chooser = std::make_unique<juce::FileChooser> ("Export parts to folder",
        juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != juce::File()) proc.writeStemWavs (f);
                          });
}

void CetanuEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    njo::theme::paintBackground (g, getLocalBounds());

    // header plate
    auto head = juce::Rectangle<float> (8.0f, 8.0f, (float) getWidth() - 16.0f, 46.0f);
    njo::theme::paintCard (g, head, 6.0f);
    g.setColour (red);
    g.setFont (logo (24.0f).withExtraKerningFactor (0.12f));
    g.drawText ("CETANU", 22, 12, 190, 38, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (mono (9.0f, true));
    g.drawText ("KICK BUILDER", 24, 40, 120, 12, juce::Justification::centredLeft);

    if (page == 0)
    {
        // cards of the sound page
        auto k = kickCard.toFloat();
        paintCard (g, k, "Kick");
        paintCard (g, analysisCard.toFloat(), "Analysis");
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.setFont (condensed (11.0f));
        int x = slotsHeaderArea.getX();
        const int y = slotsHeaderArea.getY();
        auto col = [&] (const char* t, int w) { g.drawText (t, x, y, w, slotsHeaderArea.getHeight(), juce::Justification::centred); x += w + kfui::gap; };
        col ("", kfui::wActive); col ("PART", kfui::wRole); col ("VOLUME", kfui::wVol); col ("PITCH", kfui::wPitch);
        col ("STRETCH", kfui::wStretch); col ("FADE IN", kfui::wFin); col ("FADE OUT", kfui::wFout); col ("LENGTH", kfui::wLen); col ("CURVE", kfui::wCurve);
        col ("SOURCE", kfui::wSrc); col ("FX", kfui::wFx); col ("", kfui::wBtn); col ("L", kfui::wBtn); col ("M", kfui::wBtn); col ("S", kfui::wBtn);
    }
    else if (page == 2 && rackBox.getSelectedId() == 1)
    {
        paintCard (g, cardDist.toFloat(), "Distortion");
        paintCard (g, cardEq.toFloat(), "EQ");
        paintCard (g, cardDyn.toFloat(), "Dynamics");
        paintCard (g, cardFin.toFloat(), "Finalizer");
        paintCard (g, cardChain.toFloat(), "Chain");
    }
}

void CetanuEditor::resized()
{
    auto area = getLocalBounds().reduced (10);
    auto header = area.removeFromTop (46).reduced (12, 6);
    area.removeFromTop (6);

    // header: [logo] tabs ... preset bar, meter
    header.removeFromLeft (190);
    for (auto& t : tabs) { t.setBounds (header.removeFromLeft (78).reduced (0, 3)); header.removeFromLeft (4); }
    meter.setBounds (header.removeFromRight (110).reduced (0, 12));
    header.removeFromRight (8);
    vaultBtn.setBounds (header.removeFromRight (62).reduced (0, 3)); header.removeFromRight (4);
    bankBtn.setBounds (header.removeFromRight (58).reduced (0, 3)); header.removeFromRight (4);
    saveBtn.setBounds (header.removeFromRight (58).reduced (0, 3)); header.removeFromRight (4);
    nextBtn.setBounds (header.removeFromRight (28).reduced (0, 3)); header.removeFromRight (2);
    presetName.setBounds (header.removeFromRight (170).reduced (0, 3)); header.removeFromRight (2);
    prevBtn.setBounds (header.removeFromRight (28).reduced (0, 3));

    // control strip
    auto bar1 = area.removeFromTop (28);
    area.removeFromTop (4);
    auto bar2 = area.removeFromTop (56);
    area.removeFromTop (4);

    styleBox.setBounds (bar1.removeFromLeft (150)); bar1.removeFromLeft (8);
    randomBtn.setBounds (bar1.removeFromLeft (120)); bar1.removeFromLeft (8);
    undoBtn.setBounds (bar1.removeFromLeft (56)); bar1.removeFromLeft (4);
    redoBtn.setBounds (bar1.removeFromLeft (56)); bar1.removeFromLeft (8);
    playBtn.setBounds (bar1.removeFromLeft (70)); bar1.removeFromLeft (8);
    viewBox.setBounds (bar1.removeFromLeft (80));
    dragSource.setBounds (bar1.removeFromRight (150)); bar1.removeFromRight (8);
    stemsBtn.setBounds (bar1.removeFromRight (110)); bar1.removeFromRight (4);
    exportBtn.setBounds (bar1.removeFromRight (100));

    auto place = [] (Knob& k, juce::Rectangle<int> r)
    {
        k.label.setBounds (r.removeFromTop (12));
        k.slider.setBounds (r);
    };
    place (chaos, bar2.removeFromLeft (64)); bar2.removeFromLeft (4);
    place (bpm, bar2.removeFromLeft (64)); bar2.removeFromLeft (4);
    place (root, bar2.removeFromLeft (64)); bar2.removeFromLeft (12);
    {
        auto rg = bar2.removeFromLeft (120);
        manualRender.setBounds (rg.removeFromTop (28));
        renderBtn.setBounds (rg.removeFromTop (26).reduced (0, 2));
        bar2.removeFromLeft (10);
    }
    auto tg = bar2.removeFromLeft (120);
    hostSync.setBounds (tg.removeFromTop (28));
    keyTrack.setBounds (tg.removeFromTop (28));
    bar2.removeFromLeft (10);
    infoLabel.setBounds (bar2.removeFromLeft (360));

    auto bottom = area.removeFromBottom (58);
    keyboard.setBounds (bottom);
    area.removeFromBottom (6);

    for (auto* pg : { &soundPage, &samplerPage, &fxPage, &synthPage, &modPage }) pg->setBounds (area);
    const int W = area.getWidth(), H = area.getHeight();

    // ---- sound page (coordinates are page-local; cards are painted in editor space, so remember their global rects)
    const int leftW = kfui::rowW + 14;
    wave.setBounds (0, 0, leftW, 190);
    slotsHeaderArea = juce::Rectangle<int> (area.getX(), area.getY() + 196, leftW, 18);
    viewport.setBounds (0, 216, leftW, H - 216);
    for (int i = 0; i < kf::kMaxSlots; ++i)
        rows[(size_t) i]->setBounds (0, i * kfui::rowH, kfui::rowW, kfui::rowH);

    const int rx = leftW + 10, rw = W - rx;
    kickCard = juce::Rectangle<int> (area.getX() + rx, area.getY(), rw, 250);
    analysisCard = juce::Rectangle<int> (area.getX() + rx, area.getY() + 258, rw, 130);
    {
        auto c = juce::Rectangle<int> (rx, 0, rw, 250).reduced (14, 32);
        auto r1 = c.removeFromTop (22);
        alignOn.setBounds (r1.removeFromLeft (r1.getWidth() / 2)); phaseOn.setBounds (r1);
        c.removeFromTop (4);
        auto r2 = c.removeFromTop (22);
        cutBeat.setBounds (r2.removeFromLeft (r2.getWidth() / 2)); autoGain.setBounds (r2);
        c.removeFromTop (4);
        auto r3 = c.removeFromTop (24);
        stretchCrunch.setBounds (r3.removeFromLeft (r3.getWidth() / 2)); blendBox.setBounds (r3.reduced (4, 0));
        c.removeFromTop (6);
        place (out, c.withSizeKeepingCentre (90, c.getHeight()));
    }
    analysis.setBounds (juce::Rectangle<int> (rx, 258, rw, 130).reduced (16, 34));

    // ---- sampler page
    {
        sampler->setBounds (0, 0, W, H);
    synthPanel->setBounds (0, 0, W, H);
    modPanel->setBounds (0, 0, W, H);
    }

    // ---- fx page: selector on top; master cards in editor space for painting, controls in masterFx space
    {
        const auto fxArea = area.withTrimmedTop (36);
        rackBox.setBounds (0, 0, 220, 28);
        masterFx.setBounds (0, 36, W, H - 36);
        rackPanel->setBounds (0, 36, W, H - 36);
        const int gx = 12, cwL = 540, cwR = W - cwL - gx, rh1 = 190, rh2 = 190;
        cardDist = juce::Rectangle<int> (fxArea.getX(), fxArea.getY(), cwL, rh1);
        cardEq = juce::Rectangle<int> (fxArea.getX() + cwL + gx, fxArea.getY(), cwR, rh1);
        cardDyn = juce::Rectangle<int> (fxArea.getX(), fxArea.getY() + rh1 + 10, cwL, rh2);
        cardFin = juce::Rectangle<int> (fxArea.getX() + cwL + gx, fxArea.getY() + rh1 + 10, cwR, rh2);
        cardChain = juce::Rectangle<int> (fxArea.getX(), fxArea.getY() + rh1 + rh2 + 20, W, 70);

        auto local = [&] (juce::Rectangle<int> c) { return c.translated (-fxArea.getX(), -fxArea.getY()).reduced (14, 34); };
        auto d = local (cardDist);
        distOn.setBounds (cardDist.translated (-fxArea.getX(), -fxArea.getY()).getRight() - 70, cardDist.getY() - fxArea.getY() + 6, 56, 20);
        distMode.setBounds (d.removeFromLeft (170).removeFromTop (28));
        d.removeFromLeft (10);
        place (distDrive, d.removeFromLeft (110)); place (distMix, d.removeFromLeft (110));
        auto e = local (cardEq);
        const int ew = e.getWidth() / 3;
        place (eqLow, e.removeFromLeft (ew)); place (eqMid, e.removeFromLeft (ew)); place (eqHigh, e);
        auto y = local (cardDyn);
        place (trans, y.removeFromLeft (130)); place (shaper, y.removeFromLeft (130));
        auto f = local (cardFin);
        const int fw = f.getWidth() / 3;
        place (boost, f.removeFromLeft (fw)); place (clipDrive, f.removeFromLeft (fw)); place (ceiling, f);
        auto ch = local (cardChain).withHeight (28).withY (cardChain.getY() - fxArea.getY() + 32);
        fxLock.setBounds (ch.removeFromLeft (300));
        fxDice.setBounds (ch.removeFromLeft (160));
    }

    if (overlay != nullptr) overlay->setBounds (getLocalBounds());
    wtEditor.setBounds (getLocalBounds());
    ftEditor.setBounds (getLocalBounds());
    ftEditor.setBounds (getLocalBounds());
}
