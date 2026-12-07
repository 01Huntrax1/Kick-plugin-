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
void WaveformView::setData (KickForgeProcessor::Rendered::Ptr r, const kf::KickPatch& p)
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
SlotRow::SlotRow (KickForgeProcessor& p, int index, std::function<void (int)> ov, std::function<void (int)> os)
    : proc (p), idx (index), openVault (std::move (ov)), openSampler (std::move (os))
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

    for (auto* b : { &dice, &lock, &mute, &solo })
    {
        addAndMakeVisible (*b);
        if (b != &dice) b->setClickingTogglesState (true);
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

    source.onChange = [this]
    {
        if (updating) return;
        const bool smp = source.getSelectedId() == 2;
        if (! proc.setSlotSource (idx, smp) && openVault) openVault (idx); // no sample yet: pick one
        refresh (proc.getPatch().slots[(size_t) idx]);
    };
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
    lock.setToggleState (s.lock, juce::dontSendNotification);
    mute.setToggleState (s.mute, juce::dontSendNotification);
    solo.setToggleState (s.solo, juce::dontSendNotification);
    source.setSelectedId (s.isSample ? 2 : 1, juce::dontSendNotification);
    source.setTooltip (s.isSample ? juce::String ("Sample: ") + s.sampleName : juce::String ("Sound source of this layer: the synth, or a sample from the Sound Vault (drop an audio file on the row to load one)"));
    dice.setButtonText (s.isSample ? "E" : "R");
    dice.setTooltip (s.isSample ? "Edit this sample (trim, pitch, stretch)" : "Re-roll this part (keeps its volume)");
    const float a = s.active ? 1.0f : 0.4f;
    for (auto* c : std::initializer_list<juce::Component*> { &role, &curve, &vol, &pitch, &stretch, &fin, &fout, &dice, &lock, &mute, &solo, &source })
        c->setAlpha (a);
    role.setColour (juce::ComboBox::textColourId, roleColour (s.role));
    repaint();
}

void SlotRow::resized()
{
    auto r = getLocalBounds().reduced (0, 3);
    auto put = [&r] (juce::Component& c, int w) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); };
    put (active, wActive); put (role, wRole); put (vol, wVol); put (pitch, wPitch); put (stretch, wStretch);
    put (fin, wFin); put (fout, wFout); put (curve, wCurve);
    put (source, wSrc); put (dice, wBtn); put (lock, wBtn); put (mute, wBtn); put (solo, wBtn);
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

// ---------------------------------------------------------------- sampler ---
SamplerPanel::SamplerPanel (KickForgeProcessor& p, std::function<void (int)> ov)
    : proc (p), openVault (std::move (ov))
{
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

    for (int i = 0; i < KickForgeProcessor::kSamplerCells; ++i)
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
    for (int i = 0; i < KickForgeProcessor::kSamplerCells; ++i)
    {
        const auto name = proc.getSamplerCell (0, i);
        auto& c = cells[(size_t) i];
        c.setToggleState (s.isSample && name.isNotEmpty() && name.toStdString() == s.sampleName, juce::dontSendNotification);
        c.setTooltip (name.isEmpty() ? "Empty memory: click to pick a file" : name + " (right-click to clear)");
        c.setAlpha (name.isEmpty() ? 0.45f : 1.0f);
    }
    layerBox.setSelectedId (slot + 1, juce::dontSendNotification);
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
    zone = r.removeFromTop (230);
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
    const int cw = (cellRow.getWidth() - 7 * 4) / KickForgeProcessor::kSamplerCells;
    for (auto& c : cells) { c.setBounds (cellRow.removeFromLeft (cw)); cellRow.removeFromLeft (4); }
    r.removeFromTop (14);

    auto kr = r.removeFromTop (110);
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
ManagerOverlay::ManagerOverlay (KickForgeProcessor& p, Kind k, int target, std::function<void()> close)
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

    if (kind == Bank)
    {
        addButton ("LOAD", [this] { if (auto* r = selected()) loadRow (*r, -1); else setStatus ("SELECT A PRESET FIRST"); });
        addButton ("SAVE AS NEW", [this]
        {
            const auto folder = currentFolderPath().fromFirstOccurrenceOf ("presets", false, false).trimCharactersAtStart ("/");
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
    return area();
}

void ManagerOverlay::rescan()
{
    const auto keepId = selected() != nullptr ? selected()->id : juce::String();
    const auto fav = proc.getFavourites();
    const auto q = search.getText().trim().toLowerCase();
    const bool onlyFav = favOnly.getToggleState();
    const auto prefix = kind == Bank ? "p:" : "s:";

    struct Item { juce::String id, label, folder; double dur = 0; juce::int64 size = 0; };
    std::vector<Item> items;
    if (kind == Bank)
        for (auto& p : proc.listPresets()) items.push_back ({ p.id, p.name.isNotEmpty() ? p.name : njo::mgr::stemOf (njo::mgr::leafRel (p.id)), p.folder, 0, 0 });
    else
        for (auto& r : proc.listVault()) items.push_back ({ r.id, r.label, r.folder, r.dur, r.size });

    auto folders = proc.getStore().folders (area());
    std::sort (folders.begin(), folders.end(), [] (const juce::String& a, const juce::String& b) { return a.compareNatural (b) < 0; });

    rows.clear();
    auto addItemsOf = [&] (const juce::String& folder, int depth)
    {
        for (auto& it : items)
        {
            if (it.folder != folder) continue;
            const bool isFav = fav.count (prefix + it.id) > 0;
            if (onlyFav && ! isFav) continue;
            if (q.isNotEmpty() && ! (it.label.toLowerCase().contains (q) || it.folder.toLowerCase().contains (q))) continue;
            Row r; r.id = it.id; r.label = it.label; r.folder = it.folder; r.depth = depth; r.fav = isFav; r.dur = it.dur; r.size = it.size;
            rows.push_back (r);
        }
    };
    addItemsOf ({}, 0);
    for (auto& f : folders)
    {
        Row hdr; hdr.isFolder = true; hdr.id = area() + "/" + f; hdr.label = njo::mgr::leafRel (f);
        hdr.depth = f.contains ("/") ? f.retainCharacters ("/").length() + 1 : 1;
        const size_t before = rows.size();
        addItemsOf (f, hdr.depth);
        if (q.isNotEmpty() || onlyFav) { if (rows.size() == before) continue; } // hide empty folders while filtering
        rows.insert (rows.begin() + (long) before, hdr);
    }
    list.updateContent();
    int sel = -1;
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].id == keepId) sel = (int) i;
    if (sel >= 0) list.selectRow (sel);
    else if (! rows.empty() && selected() == nullptr) list.selectRow (0);
    list.repaint();
    updatePreview();
    repaint();
}

void ManagerOverlay::loadRow (const Row& r, int slot)
{
    if (r.isFolder) { setStatus ("SELECT A FILE, NOT A FOLDER"); return; }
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
    if (slot < 0) { setStatus ("PICK LOAD TO LAYER"); return; }
    if (proc.loadVaultFileIntoSlot (slot, r.id))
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
}

void ManagerOverlay::moveMenu()
{
    auto* r = selected();
    if (r == nullptr || r->isFolder) { setStatus ("SELECT A FILE FIRST"); return; }
    const auto id = r->id;
    juce::PopupMenu m;
    m.addItem (1, "(top level)");
    auto folders = proc.getStore().folders (area());
    for (size_t i = 0; i < folders.size(); ++i) m.addItem ((int) i + 2, folders[i]);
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
    g.drawText ((r.fav ? juce::String::charToString (0x2605) + " " : juce::String ("  ")) + name, x, 0, w - x - 90, h, juce::Justification::centredLeft);
    if (kind == Vault)
    {
        g.setColour (isSelected ? juce::Colours::white.withAlpha (0.8f) : dim);
        g.setFont (mono (10.0f));
        g.drawText (njo::mgr::fmtBytes (r.size), w - 84, 0, 76, h, juce::Justification::centredRight);
    }
}

void ManagerOverlay::resized()
{
    panelRect = getLocalBounds().withSizeKeepingCentre (760, 500);
    auto r = panelRect.reduced (14);
    r.removeFromTop (30);
    closeBtn.setBounds (panelRect.getRight() - 38, panelRect.getY() + 6, 26, 22);

    auto right = r.removeFromRight (190);
    r.removeFromRight (12);
    status.setBounds (r.removeFromBottom (18));
    auto bar = r.removeFromTop (26);
    favOnly.setBounds (bar.removeFromRight (110));
    search.setBounds (bar);
    r.removeFromTop (6);
    list.setBounds (r);

    if (kind == Vault) { previewRect = right.removeFromTop (70); right.removeFromTop (8); }
    for (auto& b : buttons)
    {
        b->setBounds (right.removeFromTop (28));
        right.removeFromTop (5);
    }
}

void ManagerOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (! panelRect.contains (e.getPosition()) && onClose) onClose(); // click on the scrim closes
}

void ManagerOverlay::filesDropped (const juce::StringArray& files, int, int)
{
    const auto folder = currentFolderPath().fromFirstOccurrenceOf ("samples", false, false).trimCharactersAtStart ("/");
    int n = 0;
    for (auto& f : files) if (isAudioFile (f) && proc.importToVault (juce::File (f), folder).isNotEmpty()) ++n;
    setStatus (juce::String (n) + " FILE(S) ADDED");
    rescan();
}

bool ManagerOverlay::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}
} // namespace kfui

// ----------------------------------------------------------------- editor ---
namespace theme = kfui::theme;

KickForgeEditor::KickForgeEditor (KickForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p), dragSource (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&laf);
    auto openVaultFor = [this] (int slot) { openOverlay (kfui::ManagerOverlay::Vault, slot); };

    // header
    static const char* tabNames[3] = { "SOUND", "SAMPLE", "FX" };
    for (int i = 0; i < 3; ++i)
    {
        tabs[i].setButtonText (tabNames[i]);
        tabs[i].setClickingTogglesState (false);
        tabs[i].onClick = [this, i] { showPage (i); };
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
    vaultBtn.setTooltip ("Sound Vault: your samples (Documents/KickForge/Samples)");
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
    chaos.slider.setTooltip ("Adds random pitch, stretch and FX variations on top of each roll");
    addToggle (hostSync, hostSyncAtt, "Host BPM", "hostSync", *this);
    addToggle (keyTrack, keyTrackAtt, "Key track", "keyTrack", *this);
    infoLabel.setFont (theme::mono (11.0f));
    infoLabel.setColour (juce::Label::textColourId, theme::red);
    addAndMakeVisible (infoLabel);

    for (auto* pg : { &soundPage, &samplerPage, &fxPage }) addAndMakeVisible (*pg);

    // ---- sound page
    soundPage.addAndMakeVisible (wave);
    for (int i = 0; i < kf::kMaxSlots; ++i)
    {
        rows[(size_t) i] = std::make_unique<kfui::SlotRow> (proc, i, openVaultFor, [this] (int slot) { sampler->setSlot (slot); showPage (1); });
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

    // ---- fx page
    for (int i = 0; i < (int) kf::DistMode::Count; ++i) distMode.addItem (kf::distModeName ((kf::DistMode) i), i + 1);
    fxPage.addAndMakeVisible (distMode);
    distModeAtt = std::make_unique<kfui::ComboAtt> (proc.apvts, "distMode", distMode);
    addKnob (distDrive, "DRIVE", "distDrive", fxPage);
    addKnob (distMix, "MIX", "distMix", fxPage);
    addKnob (eqLow, "LOW", "eq1Gain", fxPage);
    addKnob (eqMid, "MID", "eq2Gain", fxPage);
    addKnob (eqHigh, "HIGH", "eq3Gain", fxPage);
    addKnob (trans, "TRANSIENT", "transAmt", fxPage);
    addKnob (shaper, "SHAPER", "shaperAmt", fxPage);
    addKnob (boost, "BASS", "boost", fxPage);
    addKnob (clipDrive, "CLIP", "clipDrive", fxPage);
    addKnob (ceiling, "CEILING", "ceiling", fxPage);
    distOn.setButtonText ("On");
    distOn.onClick = [this] { if (! refreshing) { const bool v = distOn.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.fx.distOn = v; }); } };
    fxPage.addAndMakeVisible (distOn);
    fxLock.setButtonText ("Lock FX chain through Randomize");
    fxLock.onClick = [this] { if (! refreshing) { const bool v = fxLock.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.fx.lock = v; }); } };
    fxPage.addAndMakeVisible (fxLock);
    fxDice.onClick = [this] { proc.randomizeFxOnly(); };
    fxPage.addAndMakeVisible (fxDice);

    keyboard.setAvailableRange (36, 84);
    keyboard.setKeyWidth (22.0f);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, theme::red.withAlpha (0.8f));
    addAndMakeVisible (keyboard);

    proc.onPatchChanged = [this]
    {
        juce::Component::SafePointer<KickForgeEditor> safe (this);
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) refreshFromPatch();
        else juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->refreshFromPatch(); });
    };
    setSize (1200, 760); // last: resized() touches every child
    showPage (0);
    refreshFromPatch();
    startTimerHz (30);
}

KickForgeEditor::~KickForgeEditor()
{
    proc.onPatchChanged = nullptr;
    stopTimer();
    setLookAndFeel (nullptr);
}

void KickForgeEditor::addKnob (Knob& k, const juce::String& name, const juce::String& id, juce::Component& parent)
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

void KickForgeEditor::addToggle (juce::ToggleButton& b, std::unique_ptr<kfui::ButtonAtt>& att,
                                 const juce::String& text, const juce::String& id, juce::Component& parent)
{
    b.setButtonText (text);
    parent.addAndMakeVisible (b);
    att = std::make_unique<kfui::ButtonAtt> (proc.apvts, id, b);
}

void KickForgeEditor::showPage (int p)
{
    page = p;
    soundPage.setVisible (p == 0);
    samplerPage.setVisible (p == 1);
    fxPage.setVisible (p == 2);
    for (int i = 0; i < 3; ++i) tabs[i].setToggleState (i == p, juce::dontSendNotification);
    repaint();
}

void KickForgeEditor::openOverlay (kfui::ManagerOverlay::Kind kind, int targetSlot)
{
    closeOverlay();
    overlay = std::make_unique<kfui::ManagerOverlay> (proc, kind, targetSlot, [this]
    {
        juce::Component::SafePointer<KickForgeEditor> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeOverlay(); });
    });
    addAndMakeVisible (*overlay);
    overlay->setBounds (getLocalBounds());
    overlay->toFront (true);
}

void KickForgeEditor::closeOverlay()
{
    if (overlay == nullptr) return;
    removeChildComponent (overlay.get());
    overlay.reset();
    refreshFromPatch();
}

void KickForgeEditor::savePreset()
{
    if (proc.getCurrentPresetId().isNotEmpty())
    {
        const auto id = proc.getCurrentPresetId();
        proc.savePreset (proc.getCurrentPresetName(), njo::mgr::parentRel (id), id);
        refreshFromPatch();
    }
    else openOverlay (kfui::ManagerOverlay::Bank, -1); // no name yet: the Bank asks for one
}

void KickForgeEditor::refreshFromPatch()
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
}

void KickForgeEditor::timerCallback()
{
    meter.setLevel (proc.outPeak.exchange (0.0f));
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
}

void KickForgeEditor::exportKick()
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

void KickForgeEditor::exportStems()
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

void KickForgeEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    njo::theme::paintBackground (g, getLocalBounds());

    // header plate
    auto head = juce::Rectangle<float> (8.0f, 8.0f, (float) getWidth() - 16.0f, 46.0f);
    njo::theme::paintCard (g, head, 6.0f);
    g.setColour (red);
    g.setFont (logo (24.0f).withExtraKerningFactor (0.12f));
    g.drawText ("KICKFORGE", 22, 12, 190, 38, juce::Justification::centredLeft);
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
        col ("STRETCH", kfui::wStretch); col ("FADE IN", kfui::wFin); col ("FADE OUT", kfui::wFout); col ("CURVE", kfui::wCurve);
        col ("SOURCE", kfui::wSrc); col ("", kfui::wBtn); col ("L", kfui::wBtn); col ("M", kfui::wBtn); col ("S", kfui::wBtn);
    }
    else if (page == 2)
    {
        paintCard (g, cardDist.toFloat(), "Distortion");
        paintCard (g, cardEq.toFloat(), "EQ");
        paintCard (g, cardDyn.toFloat(), "Dynamics");
        paintCard (g, cardFin.toFloat(), "Finalizer");
        paintCard (g, cardChain.toFloat(), "Chain");
    }
}

void KickForgeEditor::resized()
{
    auto area = getLocalBounds().reduced (10);
    auto header = area.removeFromTop (46).reduced (12, 6);
    area.removeFromTop (6);

    // header: [logo] tabs ... preset bar, meter
    header.removeFromLeft (190);
    for (auto& t : tabs) { t.setBounds (header.removeFromLeft (86).reduced (0, 3)); header.removeFromLeft (4); }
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
    auto tg = bar2.removeFromLeft (120);
    hostSync.setBounds (tg.removeFromTop (28));
    keyTrack.setBounds (tg.removeFromTop (28));
    bar2.removeFromLeft (10);
    infoLabel.setBounds (bar2.removeFromLeft (360));

    auto bottom = area.removeFromBottom (58);
    keyboard.setBounds (bottom);
    area.removeFromBottom (6);

    for (auto* pg : { &soundPage, &samplerPage, &fxPage }) pg->setBounds (area);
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
    }

    // ---- fx page: cards in editor space for painting, controls in page space
    {
        const int gx = 12, cwL = 540, cwR = W - cwL - gx, rh1 = 190, rh2 = 190;
        cardDist = juce::Rectangle<int> (area.getX(), area.getY(), cwL, rh1);
        cardEq = juce::Rectangle<int> (area.getX() + cwL + gx, area.getY(), cwR, rh1);
        cardDyn = juce::Rectangle<int> (area.getX(), area.getY() + rh1 + 10, cwL, rh2);
        cardFin = juce::Rectangle<int> (area.getX() + cwL + gx, area.getY() + rh1 + 10, cwR, rh2);
        cardChain = juce::Rectangle<int> (area.getX(), area.getY() + rh1 + rh2 + 20, W, 70);

        auto local = [&] (juce::Rectangle<int> c) { return c.translated (-area.getX(), -area.getY()).reduced (14, 34); };
        auto d = local (cardDist);
        distOn.setBounds (cardDist.translated (-area.getX(), -area.getY()).getRight() - 70, cardDist.getY() - area.getY() + 6, 56, 20);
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
        auto ch = local (cardChain).withHeight (28).withY (cardChain.getY() - area.getY() + 32);
        fxLock.setBounds (ch.removeFromLeft (300));
        fxDice.setBounds (ch.removeFromLeft (160));
    }

    if (overlay != nullptr) overlay->setBounds (getLocalBounds());
}
