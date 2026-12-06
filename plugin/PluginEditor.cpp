#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace kfui
{
juce::Colour roleColour (kf::Role r)
{
    switch (r)
    {
        case kf::Role::Punch:     return juce::Colour (0xffff8a3d);
        case kf::Role::Crunch:    return juce::Colour (0xffe5484d);
        case kf::Role::Rumble:    return juce::Colour (0xff4d8dff);
        case kf::Role::Transient: return juce::Colour (0xffffd23f);
        case kf::Role::Tail:      return juce::Colour (0xffb26bff);
        default:                  return juce::Colours::grey;
    }
}

LookAndFeel::LookAndFeel()
{
    const juce::Colour bg (0xff14161a), panel (0xff1d2026), accent (0xffff7a2f);
    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::TextButton::buttonColourId, panel.brighter (0.12f));
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, panel);
    setColour (juce::ComboBox::outlineColourId, panel.brighter (0.3f));
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::thumbColourId, juce::Colours::white);
    setColour (juce::Slider::trackColourId, accent.withAlpha (0.55f));
    setColour (juce::Slider::backgroundColourId, panel.darker (0.3f));
    setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
}

// ----------------------------------------------------------------- wave ----
void WaveformView::setData (KickForgeProcessor::Rendered::Ptr r, const kf::KickPatch& p)
{
    data = r;
    for (int i = 0; i < kf::kMaxSlots; ++i) roles[(size_t) i] = p.slots[(size_t) i].role;
    repaint();
}

void WaveformView::drawTrace (juce::Graphics& g, const std::vector<float>& v, juce::Rectangle<float> r,
                              juce::Colour c, float alpha, float thickness)
{
    if (v.empty()) return;
    g.setColour (c.withAlpha (alpha));
    const int w = (int) r.getWidth();
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f;
    const double per = (double) v.size() / std::max (1, w);
    for (int x = 0; x < w; ++x)
    {
        const size_t a = (size_t) (x * per), b = std::min (v.size(), (size_t) ((x + 1) * per) + 1);
        float lo = 0, hi = 0;
        for (size_t i = a; i < b; ++i) { lo = std::min (lo, v[i]); hi = std::max (hi, v[i]); }
        g.drawLine (r.getX() + (float) x, mid - hi * half, r.getX() + (float) x, mid - lo * half, thickness);
    }
}

void WaveformView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0e1013));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    if (data == nullptr) return;

    auto area = r.reduced (4.0f);
    const bool parts = mode != Sum;
    if (parts)
        for (size_t i = 0; i < data->stems.size(); ++i)
            drawTrace (g, data->stems[i], area, roleColour (roles[i]), mode == Focus ? 0.28f : 0.7f, 1.0f);
    if (mode != Parts)
        drawTrace (g, data->kick, area, juce::Colours::white, 0.95f, 1.0f);
    else
        drawTrace (g, data->kick, area, juce::Colours::white, 0.22f, 1.0f);

    if (data->stats.clippedSamples > 0)
    {
        g.setColour (juce::Colour (0xffe5484d));
        g.setFont (12.0f);
        g.drawText ("CLIP " + juce::String (data->stats.clippedSamples), getLocalBounds().reduced (8, 4),
                    juce::Justification::topRight);
    }
}

// ------------------------------------------------------------------ slots ---
SlotRow::SlotRow (KickForgeProcessor& p, int index) : proc (p), idx (index)
{
    addAndMakeVisible (active);
    for (int i = 0; i < (int) kf::Role::Count; ++i) role.addItem (kf::roleName ((kf::Role) i), i + 1);
    for (int i = 0; i < (int) kf::FadeCurve::Count; ++i) curve.addItem (kf::fadeCurveName ((kf::FadeCurve) i), i + 1);
    addAndMakeVisible (role);
    addAndMakeVisible (curve);

    addBar (vol, -24.0, 10.0, 0.1, " dB");
    addBar (pitch, -24.0, 24.0, 0.01, " st");
    addBar (stretch, 0.25, 8.0, 0.01, "x", 1.0);
    addBar (fin, 0.0, 400.0, 0.5, " ms");
    addBar (fout, 0.0, 400.0, 0.5, " ms");

    for (auto* b : { &dice, &lock, &mute, &solo })
    {
        addAndMakeVisible (*b);
        if (b != &dice) { b->setClickingTogglesState (true); }
    }
    lock.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffc83d));
    mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5484d));
    solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3ecf8e));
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
            if (on && s.f0 == kf::SlotParams().f0 && s.seed == 1)
                kf::randomizeSlot (k, idx, (uint32_t) juce::Random::getSystemRandom().nextInt());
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
            if (!s.active) s.active = true;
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

    dice.onClick = [this] { proc.randomizeSlot (idx); };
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
    s.setColour (juce::Slider::trackColourId, juce::Colour (0xffff7a2f).withAlpha (0.45f));
    s.setDoubleClickReturnValue (true, (lo <= 0.0 && hi >= 0.0 && mid == 0.0) ? 0.0 : (mid > 0.0 ? mid : lo));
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
    const float a = s.active ? 1.0f : 0.4f;
    for (auto* c : std::initializer_list<juce::Component*> { &role, &curve, &vol, &pitch, &stretch, &fin, &fout, &dice, &lock, &mute, &solo })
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
    put (dice, wBtn); put (lock, wBtn); put (mute, wBtn); put (solo, wBtn);
}

// ------------------------------------------------------------------- drag ---
void DragSource::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xffff7a2f).withAlpha (hover ? 0.9f : 0.6f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (juce::Colours::black);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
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
} // namespace kfui

// ----------------------------------------------------------------- editor ---
KickForgeEditor::KickForgeEditor (KickForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p), dragSource (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&laf);

    for (int i = 0; i < kf::styleCount(); ++i) styleBox.addItem (kf::styleName (i), i + 1);
    styleBox.onChange = [this] { if (! refreshing) proc.setStyle (styleBox.getSelectedId() - 1, true); };
    addAndMakeVisible (styleBox);

    blendBox.addItemList ({ "Gentle", "Normal", "Tight" }, 1);
    blendBox.onChange = [this]
    {
        if (refreshing) return;
        const int v = blendBox.getSelectedId() - 1;
        proc.edit ([v] (kf::KickPatch& k) { k.alignBlend = v; });
    };
    addAndMakeVisible (blendBox);

    viewBox.addItemList ({ "Parts", "Focus", "Sum" }, 1);
    viewBox.setSelectedId (1, juce::dontSendNotification);
    viewBox.onChange = [this] { wave.setMode ((kfui::WaveformView::Mode) viewBox.getSelectedId()); };
    addAndMakeVisible (viewBox);

    randomBtn.onClick = [this] { proc.randomizeAll(); };
    randomBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffff7a2f));
    randomBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::black);
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    presetBtn.onClick = [this] { showPresetMenu(); };
    exportBtn.onClick = [this] { exportKick(); };
    stemsBtn.onClick = [this] { exportStems(); };
    playBtn.onStateChange = [this]
    {
        const int note = (int) proc.apvts.getRawParameterValue ("root")->load();
        if (playBtn.isDown() && ! playing) { playing = true; proc.keyboardState.noteOn (1, note, 1.0f); }
        else if (! playBtn.isDown() && playing) { playing = false; proc.keyboardState.noteOff (1, note, 0.0f); }
    };
    for (auto* b : { &randomBtn, &undoBtn, &redoBtn, &presetBtn, &exportBtn, &stemsBtn, &playBtn }) addAndMakeVisible (*b);
    addAndMakeVisible (dragSource);

    addKnob (chaos, "CHAOS", "chaos", "");
    addKnob (bpm, "BPM", "bpm", "");
    addKnob (root, "ROOT", "root", "");
    chaos.slider.setTooltip ("Adds random pitch, stretch and FX variations on top of each roll");
    bpm.slider.setTextValueSuffix ("");

    addToggle (hostSync, hostSyncAtt, "Host BPM", "hostSync");
    addToggle (keyTrack, keyTrackAtt, "Key track", "keyTrack");
    addToggle (alignOn, alignAtt, "Align", "alignOn");
    addToggle (phaseOn, phaseAtt, "Phase", "phaseOn");
    addToggle (cutBeat, cutAtt, "Cut at 1 beat", "cutAtBeat");
    addToggle (autoGain, autoAtt, "Auto gain", "autoGain");

    addAndMakeVisible (wave);
    infoLabel.setFont (juce::FontOptions (12.0f));
    infoLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.6f));
    addAndMakeVisible (infoLabel);

    for (int i = 0; i < kf::kMaxSlots; ++i)
    {
        rows[(size_t) i] = std::make_unique<kfui::SlotRow> (proc, i);
        slotPanel.addAndMakeVisible (*rows[(size_t) i]);
    }
    slotPanel.setSize (kfui::rowW, kf::kMaxSlots * kfui::rowH);
    viewport.setViewedComponent (&slotPanel, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    for (int i = 0; i < (int) kf::DistMode::Count; ++i) distMode.addItem (kf::distModeName ((kf::DistMode) i), i + 1);
    addAndMakeVisible (distMode);
    distModeAtt = std::make_unique<kfui::ComboAtt> (proc.apvts, "distMode", distMode);
    addKnob (distDrive, "Drive", "distDrive", " dB");
    addKnob (distMix, "Mix", "distMix", "");
    addKnob (eqLow, "Low", "eq1Gain", " dB");
    addKnob (eqMid, "Mid", "eq2Gain", " dB");
    addKnob (eqHigh, "High", "eq3Gain", " dB");
    addKnob (trans, "Transient", "transAmt", "");
    addKnob (shaper, "Shaper", "shaperAmt", "");
    addKnob (boost, "Bass", "boost", " dB");
    addKnob (clipDrive, "Clip", "clipDrive", " dB");
    addKnob (ceiling, "Ceiling", "ceiling", " dB");
    addKnob (out, "OUT", "out", " dB");

    distOn.setButtonText ("On");
    distOn.onClick = [this] { if (! refreshing) { const bool v = distOn.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.fx.distOn = v; }); } };
    addAndMakeVisible (distOn);
    fxLock.setButtonText ("Lock FX chain");
    fxLock.onClick = [this] { if (! refreshing) { const bool v = fxLock.getToggleState(); proc.edit ([v] (kf::KickPatch& k) { k.fx.lock = v; }); } };
    addAndMakeVisible (fxLock);
    fxDice.onClick = [this] { proc.randomizeFxOnly(); };
    addAndMakeVisible (fxDice);

    keyboard.setAvailableRange (36, 84);
    keyboard.setKeyWidth (22.0f);
    addAndMakeVisible (keyboard);

    proc.onPatchChanged = [this]
    {
        juce::Component::SafePointer<KickForgeEditor> safe (this);
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) refreshFromPatch();
        else juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->refreshFromPatch(); });
    };
    setSize (1200, 690); // last: resized() touches every child
    refreshFromPatch();
    startTimerHz (10);
}

KickForgeEditor::~KickForgeEditor()
{
    proc.onPatchChanged = nullptr;
    stopTimer();
    setLookAndFeel (nullptr);
}

void KickForgeEditor::addKnob (Knob& k, const juce::String& name, const juce::String& id, const juce::String& suffix)
{
    k.slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 14);
    juce::ignoreUnused (suffix); // the parameter's own text already carries the unit
    k.slider.onDragStart = [this] { proc.checkpoint(); };
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (11.0f));
    k.label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
    k.att = std::make_unique<kfui::SliderAtt> (proc.apvts, id, k.slider);
}

void KickForgeEditor::addToggle (juce::ToggleButton& b, std::unique_ptr<kfui::ButtonAtt>& att,
                                 const juce::String& text, const juce::String& id)
{
    b.setButtonText (text);
    addAndMakeVisible (b);
    att = std::make_unique<kfui::ButtonAtt> (proc.apvts, id, b);
}

void KickForgeEditor::refreshFromPatch()
{
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    const auto& p = proc.getPatch();
    styleBox.setSelectedId (p.styleIndex + 1, juce::dontSendNotification);
    blendBox.setSelectedId (p.alignBlend + 1, juce::dontSendNotification);
    distOn.setToggleState (p.fx.distOn, juce::dontSendNotification);
    fxLock.setToggleState (p.fx.lock, juce::dontSendNotification);
    for (int i = 0; i < kf::kMaxSlots; ++i) rows[(size_t) i]->refresh (p.slots[(size_t) i]);
    wave.setData (proc.getRendered(), p);
    if (auto r = proc.getRendered())
        infoLabel.setText (juce::String (r->kick.size() * 1000.0 / r->sampleRate, 0) + " ms   peak "
                               + juce::String (20.0 * std::log10 (std::max (1e-6f, r->stats.peak)), 1) + " dB   gain "
                               + juce::String (r->stats.gainAppliedDb, 1) + " dB",
                           juce::dontSendNotification);
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
}

void KickForgeEditor::timerCallback()
{
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
}

void KickForgeEditor::showPresetMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Save current kick as preset...");
    const auto names = proc.listUserPresets();
    if (names.size() > 0) { m.addSeparator(); m.addSectionHeader ("User presets"); }
    for (int i = 0; i < names.size(); ++i) m.addItem (100 + i, names[i]);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [this, names] (int id)
    {
        if (id == 1)
        {
            auto* aw = new juce::AlertWindow ("Save preset", "Name:", juce::MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("name", juce::String (kf::styleName (proc.getPatch().styleIndex)) + " kick");
            aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<KickForgeEditor> safe (this);
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe, aw] (int r)
            {
                if (r == 1 && safe != nullptr) safe->proc.saveUserPreset (aw->getTextEditorContents ("name"));
                delete aw;
            }), false);
        }
        else if (id >= 100 && id - 100 < names.size())
            proc.loadUserPreset (names[id - 100]);
    });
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
    g.fillAll (juce::Colour (0xff14161a));
    g.setColour (juce::Colour (0xff1d2026));
    g.fillRoundedRectangle (fxArea.toFloat(), 8.0f);

    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.setFont (juce::FontOptions (11.0f));
    int x = slotsHeaderArea.getX();
    const int y = slotsHeaderArea.getY();
    auto col = [&] (const char* t, int w) { g.drawText (t, x, y, w, slotsHeaderArea.getHeight(), juce::Justification::centred); x += w + kfui::gap; };
    col ("", kfui::wActive); col ("PART", kfui::wRole); col ("VOLUME", kfui::wVol); col ("PITCH", kfui::wPitch);
    col ("STRETCH", kfui::wStretch); col ("FADE IN", kfui::wFin); col ("FADE OUT", kfui::wFout); col ("CURVE", kfui::wCurve);
    col ("", kfui::wBtn); col ("L", kfui::wBtn); col ("M", kfui::wBtn); col ("S", kfui::wBtn);

    g.setColour (juce::Colour (0xffff7a2f));
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    auto head = [&] (const char* t, juce::Rectangle<int> r) { g.drawText (t, r, juce::Justification::centredLeft); };
    const int fx0 = fxArea.getX() + 12;
    head ("DISTORTION", { fx0, fxArea.getY() + 8, 160, 20 });
    head ("EQ", { fx0, fxArea.getY() + 120, 100, 20 });
    head ("DYNAMICS", { fx0, fxArea.getY() + 216, 100, 20 });
    head ("FINALIZER", { fx0, fxArea.getY() + 312, 100, 20 });
}

void KickForgeEditor::resized()
{
    auto area = getLocalBounds().reduced (10);
    auto bar1 = area.removeFromTop (28);
    area.removeFromTop (6);
    auto bar2 = area.removeFromTop (56);
    area.removeFromTop (4);

    styleBox.setBounds (bar1.removeFromLeft (150)); bar1.removeFromLeft (8);
    randomBtn.setBounds (bar1.removeFromLeft (120)); bar1.removeFromLeft (8);
    undoBtn.setBounds (bar1.removeFromLeft (56)); bar1.removeFromLeft (4);
    redoBtn.setBounds (bar1.removeFromLeft (56)); bar1.removeFromLeft (8);
    presetBtn.setBounds (bar1.removeFromLeft (80)); bar1.removeFromLeft (8);
    playBtn.setBounds (bar1.removeFromLeft (70)); bar1.removeFromLeft (8);
    viewBox.setBounds (bar1.removeFromLeft (80));
    dragSource.setBounds (bar1.removeFromRight (150)); bar1.removeFromRight (8);
    stemsBtn.setBounds (bar1.removeFromRight (100)); bar1.removeFromRight (4);
    exportBtn.setBounds (bar1.removeFromRight (100));

    auto place = [] (Knob& k, juce::Rectangle<int> r)
    {
        k.label.setBounds (r.removeFromTop (12));
        k.slider.setBounds (r);
    };
    place (chaos, bar2.removeFromLeft (64)); bar2.removeFromLeft (4);
    place (bpm, bar2.removeFromLeft (64)); bar2.removeFromLeft (4);
    place (root, bar2.removeFromLeft (64)); bar2.removeFromLeft (10);
    auto toggles = bar2.removeFromLeft (330);
    auto t1 = toggles.removeFromTop (28), t2 = toggles;
    hostSync.setBounds (t1.removeFromLeft (100)); keyTrack.setBounds (t1.removeFromLeft (100)); alignOn.setBounds (t1.removeFromLeft (70));
    phaseOn.setBounds (t1);
    cutBeat.setBounds (t2.removeFromLeft (120)); autoGain.setBounds (t2.removeFromLeft (100));
    blendBox.setBounds (t2.removeFromLeft (90).reduced (0, 2));
    infoLabel.setBounds (bar2);

    auto bottom = area.removeFromBottom (58);
    keyboard.setBounds (bottom);
    area.removeFromBottom (6);

    auto left = area.removeFromLeft (kfui::rowW + 14);
    area.removeFromLeft (10);
    wave.setBounds (left.removeFromTop (190));
    left.removeFromTop (6);
    slotsHeaderArea = left.removeFromTop (18);
    viewport.setBounds (left);
    slotPanel.setSize (kfui::rowW, kf::kMaxSlots * kfui::rowH);
    for (int i = 0; i < kf::kMaxSlots; ++i)
        rows[(size_t) i]->setBounds (0, i * kfui::rowH, kfui::rowW, kfui::rowH);

    fxArea = area;
    auto fx = fxArea.reduced (12, 8);
    const int kw = (fx.getWidth()) / 3;
    auto row = [&] (int top, int h) { return juce::Rectangle<int> (fx.getX(), fxArea.getY() + top, fx.getWidth(), h); };

    distMode.setBounds (fx.getX(), fxArea.getY() + 30, kw + 20, 24);
    place (distDrive, juce::Rectangle<int> (fx.getX() + kw + 24, fxArea.getY() + 28, 70, 92));
    place (distMix, juce::Rectangle<int> (fx.getX() + kw + 24 + 74, fxArea.getY() + 28, 70, 92));
    distOn.setBounds (fx.getX() + 140, fxArea.getY() + 8, 60, 20);

    auto r2 = row (140, 74);
    place (eqLow, r2.removeFromLeft (kw)); place (eqMid, r2.removeFromLeft (kw)); place (eqHigh, r2);
    auto r3 = row (236, 74);
    place (trans, r3.removeFromLeft (kw)); place (shaper, r3.removeFromLeft (kw));
    auto r4 = row (332, 74);
    place (boost, r4.removeFromLeft (kw)); place (clipDrive, r4.removeFromLeft (kw)); place (ceiling, r4);
    auto r5 = row (420, 74);
    place (out, r5.removeFromLeft (kw));
    fxLock.setBounds (fx.getX() + kw, fxArea.getY() + 426, kw * 2, 22);
    fxDice.setBounds (fx.getX() + kw, fxArea.getY() + 456, kw * 2 - 4, 26);
}
