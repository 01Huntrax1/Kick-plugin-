#include "FtEditor.h"
#include "njo/NjoTheme.h"
#include "KickFxExtra.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <juce_audio_formats/juce_audio_formats.h>

namespace kfui
{
using namespace njo::theme;
namespace
{
constexpr int P = kf::fxextra::kFtPoints, MAXF = kf::fxextra::kFtMaxFrames;
using Frame = std::vector<float>;

struct Btn : public juce::Component
{
    juce::String text; bool accent = false, over = false; std::function<void()> click;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        paintButton (g, r, accent, over, false, 3.0f);
        g.setColour (accent ? juce::Colours::white : ink); g.setFont (font (9.0f, true).withExtraKerningFactor (0.05f));
        g.drawText (text, r.toNearestInt(), juce::Justification::centred);
    }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && click) click(); }
};

const char* const kGen[12] = { "LOW PASS", "HIGH PASS", "BAND PASS", "NOTCH", "COMB", "FORMANT", "RESO LP", "LOW SHELF", "HIGH SHELF", "DUAL PEAK", "SAW COMB", "VOWEL" };

void generate (const juce::String& n, Frame& v)
{
    const float pi = juce::MathConstants<float>::pi;
    v.assign ((size_t) P, 0.0f);
    for (int i = 0; i < P; ++i)
    {
        const float x = (float) i / (float) (P - 1);
        auto bump = [&] (float c, float w) { return std::exp (-(x - c) * (x - c) / (2.0f * w * w)); };
        auto step = [&] (float c, float w) { return 1.0f / (1.0f + std::exp (-(x - c) / w)); };
        float y;
        if (n == "LOW PASS")        y = 1.0f / (1.0f + std::exp ((x - 0.5f) * 24.0f)) * 2.0f - 1.0f;
        else if (n == "HIGH PASS")  y = 2.0f / (1.0f + std::exp (-(x - 0.5f) * 24.0f)) - 1.0f;
        else if (n == "BAND PASS")  y = bump (0.5f, 0.06f) * 2.0f - 1.0f;
        else if (n == "NOTCH")      y = 1.0f - bump (0.5f, 0.05f) * 2.0f;
        else if (n == "COMB")       y = std::cos (2.0f * pi * 8.0f * x);
        else if (n == "FORMANT")    y = juce::jmax (bump (0.30f, 0.025f), juce::jmax (bump (0.52f, 0.03f), bump (0.72f, 0.025f))) * 2.0f - 1.0f;
        else if (n == "RESO LP")    y = juce::jlimit (-1.0f, 1.0f, (1.0f / (1.0f + std::exp ((x - 0.5f) * 24.0f))) * 1.6f - 0.8f + bump (0.46f, 0.035f) * 0.9f);
        else if (n == "LOW SHELF")  y = 0.6f - 0.9f * step (0.5f, 0.05f);
        else if (n == "HIGH SHELF") y = -0.6f + 0.9f * step (0.5f, 0.05f);
        else if (n == "DUAL PEAK")  y = juce::jmax (bump (0.3f, 0.03f), bump (0.7f, 0.03f)) * 2.0f - 1.0f;
        else if (n == "SAW COMB")   y = (x * 8.0f - std::floor (x * 8.0f)) * 2.0f - 1.0f;
        else                        y = juce::jmax (bump (0.18f, 0.02f), juce::jmax (bump (0.42f, 0.02f), bump (0.82f, 0.02f))) * 2.0f - 1.0f;   // VOWEL
        v[(size_t) i] = juce::jlimit (-1.0f, 1.0f, y);
    }
}
} // namespace

struct FtEditor::Impl
{
    explicit Impl (FtEditor& o) : owner (o)
    {
        auto add = [this] (const juce::String& t, std::function<void()> fn, bool accent = false)
        {
            auto* b = buttons.add (new Btn()); b->text = t; b->click = std::move (fn); b->accent = accent; owner.addAndMakeVisible (b); return b;
        };
        closeBtn = add ("CLOSE", [this] { owner.setVisible (false); if (owner.onClose) owner.onClose (flat()); }, true);
        add ("SAVE AS...", [this] { askSave(); });
        add ("FILE", [this] { fileMenu(); });
        add ("GENERATE", [this] { generateMenu(); });
        add ("ADD", [this] { if ((int) fr.size() < MAXF) { push(); fr.insert (fr.begin() + sel + 1, cur()); ++sel; commit(); } });
        add ("DELETE", [this] { if (fr.size() > 1) { push(); fr.erase (fr.begin() + sel); sel = juce::jmin (sel, (int) fr.size() - 1); commit(); } });
        add ("PREV", [this] { sel = juce::jmax (0, sel - 1); owner.repaint(); });
        add ("NEXT", [this] { sel = juce::jmin ((int) fr.size() - 1, sel + 1); owner.repaint(); });
        add ("COPY", [this] { clip = cur(); });
        add ("PASTE", [this] { if (clip.size() == (size_t) P) { push(); each ([this] (Frame& q) { q = clip; }); commit(); } });
        add ("MORPH ALL", [this] { morphAll(); });
        add ("SMOOTH", [this] { tool ([] (Frame& q) { Frame o = q; for (int i = 0; i < P; ++i) q[(size_t) i] = 0.25f * o[(size_t) juce::jmax (0, i - 1)] + 0.5f * o[(size_t) i] + 0.25f * o[(size_t) juce::jmin (P - 1, i + 1)]; }); });
        add ("INVERT", [this] { tool ([] (Frame& q) { for (auto& x : q) x = -x; }); });
        add ("MIRROR", [this] { tool ([] (Frame& q) { std::reverse (q.begin(), q.end()); }); });
        add ("RANDOM", [this] { tool ([] (Frame& q) { static std::mt19937 rng (4242); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
                                                      std::fill (q.begin(), q.end(), 0.0f);
                                                      for (int h = 1; h <= 8; ++h) { const float a = u (rng) / (float) h, ph = u (rng) * 3.14159f; for (int i = 0; i < P; ++i) q[(size_t) i] += a * std::sin (6.2831853f * (float) (h * i) / (float) P + ph); }
                                                      float m = 0; for (float x : q) m = std::max (m, std::abs (x)); if (m > 1e-6f) for (auto& x : q) x /= m; }); });
        add ("NORMALIZE", [this] { tool ([] (Frame& q) { float lo = 2, hi = -2; for (float x : q) { lo = std::min (lo, x); hi = std::max (hi, x); } if (hi - lo > 1e-5f) for (auto& x : q) x = (x - lo) / (hi - lo) * 2.0f - 1.0f; }); });
        allBtn = add ("ALL FRAMES", [this] { allFrames = ! allFrames; allBtn->accent = allFrames; allBtn->repaint(); });
        add ("UNDO", [this] { if (! undoStack.empty()) { fr = undoStack.back(); undoStack.pop_back(); sel = juce::jmin (sel, (int) fr.size() - 1); commit(false); } });
    }

    Frame& cur() { return fr[(size_t) sel]; }
    std::vector<float> flat() const { std::vector<float> o; for (auto& q : fr) o.insert (o.end(), q.begin(), q.end()); return o; }
    void push() { undoStack.push_back (fr); if (undoStack.size() > 30) undoStack.erase (undoStack.begin()); }
    void commit (bool) { owner.repaint(); if (owner.onCommit) owner.onCommit (flat()); }
    void commit() { commit (true); }
    template <class F> void each (F f) { if (allFrames) for (auto& q : fr) f (q); else f (cur()); }
    template <class F> void tool (F f) { push(); each (f); for (auto& q : fr) for (auto& x : q) x = juce::jlimit (-1.0f, 1.0f, x); commit(); }
    void morphAll()   // crossfade all frames between the first and the last
    {
        if (fr.size() < 3) { if ((int) fr.size() < 2) return; }
        push();
        const int last = (int) fr.size() - 1;
        const Frame a = fr[0], b = fr[(size_t) last];
        for (int f = 1; f < last; ++f) { const float t = (float) f / (float) last; for (int i = 0; i < P; ++i) fr[(size_t) f][(size_t) i] = a[(size_t) i] * (1.0f - t) + b[(size_t) i] * t; }
        commit();
    }
    void generateMenu()
    {
        juce::PopupMenu m;
        for (int i = 0; i < 12; ++i) m.addItem (i + 1, kGen[i]);
        m.addSeparator();
        m.addItem (100, "Built-in table (16 frames)");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (owner), [this] (int id)
        {
            if (id <= 0) return;
            push();
            if (id == 100) { const auto t = kf::fxextra::ftBuiltinTable(); fr.clear(); for (size_t f = 0; f < t.size() / P; ++f) fr.emplace_back (t.begin() + (long) f * P, t.begin() + (long) (f + 1) * P); sel = 0; }
            else each ([id] (Frame& q) { generate (kGen[id - 1], q); });
            commit();
        });
    }
    void fileMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Load a wavetable as spectrum (Filter Table compatible)...");
        m.addItem (2, "Load a file as plain curves...");
        m.addSeparator();
        m.addItem (3, "From the Sound Vault, as spectrum...");
        m.addItem (4, "From the Sound Vault, as curves...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (owner), [this] (int id)
        {
            if (id == 1 || id == 2)
            {
                chooser = std::make_unique<juce::FileChooser> ("Pick a wavetable or wave file", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
                const bool spectrum = id == 1;
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, spectrum] (const juce::FileChooser& c)
                { if (c.getResult().existsAsFile()) loadFile (c.getResult(), spectrum); });
            }
            else if ((id == 3 || id == 4) && owner.onVault) owner.onVault (id == 3);
        });
    }
    bool loadFile (const juce::File& file, bool spectrum)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
        if (rd == nullptr || rd->lengthInSamples < 16 || rd->lengthInSamples > 40000000) return false;
        const int len = (int) rd->lengthInSamples, nch = (int) juce::jmin ((unsigned) 8, rd->numChannels);
        juce::AudioBuffer<float> buf (nch, len);
        if (! rd->read (&buf, 0, len, 0, true, nch > 1)) return false;
        std::vector<float> m ((size_t) len, 0.0f);
        for (int c = 0; c < nch; ++c) for (int i = 0; i < len; ++i) m[(size_t) i] += buf.getSample (c, i) / (float) nch;
        int fl = len % 2048 == 0 ? 2048 : len % 4096 == 0 ? 4096 : len % 1024 == 0 ? 1024 : len % 512 == 0 ? 512 : len % 256 == 0 ? 256 : len;
        if (fl > 4096) fl = 2048;
        const auto t = spectrum ? kf::fxextra::ftFromSpectrum (m, fl) : kf::fxextra::ftFromCurves (m, fl);
        if (t.empty()) return false;
        push();
        fr.clear(); for (size_t f = 0; f < t.size() / P; ++f) fr.emplace_back (t.begin() + (long) f * P, t.begin() + (long) (f + 1) * P);
        sel = 0; title = file.getFileNameWithoutExtension();
        commit();
        return true;
    }
    void askSave()
    {
        prompt = std::make_unique<juce::AlertWindow> ("Save filter table", "Name of the table (saved in the Sound Vault, Wavetables/User)", juce::MessageBoxIconType::NoIcon);
        prompt->addTextEditor ("n", title.isEmpty() ? juce::String ("My filter table") : title);
        prompt->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
        {
            if (r == 1 && prompt != nullptr && owner.onSave) owner.onSave (prompt->getTextEditorContents ("n"));
            prompt.reset();
        }), false);
    }

    void layout()
    {
        auto all = owner.getLocalBounds();
        closeBtn->setBounds (all.getRight() - 82, 7, 70, 20);
        int x = 12, y = 7; const int w = all.getRight() - 100;
        for (int i = 1; i < buttons.size(); ++i)
        {
            const int bw = buttons[i]->text.length() > 8 ? 92 : 62;
            if (x + bw > w) { x = 12; y += 24; }
            buttons[i]->setBounds (x, y, bw, 20); x += bw + 5;
        }
        const int top = y + 34;
        strip = { 12, all.getBottom() - 12 - 40, all.getWidth() - 24, 40 };
        draw = { 12, top, all.getWidth() - 24, strip.getY() - 22 - top };
    }
    void paintAll (juce::Graphics& g)
    {
        g.fillAll (panel);
        g.setColour (deep); g.fillRect (draw);
        g.setFont (font (9.0f, true)); g.setColour (dim);
        g.drawText ("FILTER TABLE  " + title.toUpperCase() + "  -  " + juce::String ((int) fr.size()) + " FRAMES  -  FRAME " + juce::String (sel + 1)
                    + "  -  DRAW THE GAIN ALONG THE FREQUENCY AXIS (CENTRE = CUTOFF)", draw.getX(), draw.getY() - 13, draw.getWidth(), 11, juce::Justification::left);
        g.drawText ("FRAMES  -  CLICK TO SELECT   -   ALL FRAMES: " + juce::String (allFrames ? "ON" : "OFF"), strip.getX(), strip.getY() - 13, strip.getWidth(), 11, juce::Justification::left);
        // octave grid
        const int steps = juce::jmax (1, (int) std::floor (range));
        for (int k = -steps; k <= steps; ++k)
        {
            const float x = (float) draw.getCentreX() + (float) k / range * (float) draw.getWidth();
            if (x < (float) draw.getX() || x > (float) draw.getRight()) continue;
            g.setColour (k == 0 ? orange.withAlpha (0.7f) : line.withAlpha (0.5f));
            g.drawVerticalLine ((int) x, (float) draw.getY(), (float) draw.getBottom());
            g.setColour (k == 0 ? orange : dim);
            g.drawText (k == 0 ? juce::String ("CUTOFF") : (k > 0 ? "+" : "") + juce::String (k) + " OCT", (int) x - 26, draw.getBottom() - 12, 52, 11, juce::Justification::centred);
        }
        g.setColour (line); g.drawHorizontalLine (draw.getCentreY(), (float) draw.getX(), (float) draw.getRight());
        auto path = [&] (const Frame& q)
        {
            juce::Path p;
            for (int i = 0; i < P; ++i)
            {
                const float x = (float) draw.getX() + (float) draw.getWidth() * (float) i / (float) (P - 1), y = (float) draw.getCentreY() - q[(size_t) i] * (float) draw.getHeight() * 0.45f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        for (int f = 0; f < (int) fr.size(); ++f) if (f != sel) { g.setColour (juce::Colour (0xffc9c2be).withAlpha (0.10f)); g.strokePath (path (fr[(size_t) f]), juce::PathStrokeType (0.8f)); }
        // the gain the effect makes of the frame
        {
            juce::Path gp;
            for (int i = 0; i < P; ++i)
            {
                const float v = cur()[(size_t) i], gain = law == 0 ? v * 0.5f + 0.5f : std::pow (10.0f, (v - 1.0f) * 1.5f);
                const float x = (float) draw.getX() + (float) draw.getWidth() * (float) i / (float) (P - 1), y = (float) draw.getBottom() - gain * (float) draw.getHeight();
                if (i == 0) gp.startNewSubPath (x, y); else gp.lineTo (x, y);
            }
            gp.lineTo ((float) draw.getRight(), (float) draw.getBottom()); gp.lineTo ((float) draw.getX(), (float) draw.getBottom()); gp.closeSubPath();
            g.setColour (juce::Colour (0xff7fd0ff).withAlpha (0.12f)); g.fillPath (gp);
        }
        g.setColour (juce::Colour (0xffff3e30)); g.strokePath (path (cur()), juce::PathStrokeType (1.6f));
        // strip
        g.setColour (panel2); g.fillRect (strip);
        const int nf = (int) fr.size();
        for (int f = 0; f < nf; ++f)
        {
            const float x0 = (float) strip.getX() + (float) strip.getWidth() * (float) f / (float) nf, x1 = (float) strip.getX() + (float) strip.getWidth() * (float) (f + 1) / (float) nf;
            auto cell = juce::Rectangle<float> (x0 + 0.5f, (float) strip.getY() + 1.0f, juce::jmax (1.0f, x1 - x0 - 1.0f), (float) strip.getHeight() - 2.0f);
            g.setColour (f == sel ? juce::Colour (0x40ff3e30) : deep); g.fillRect (cell);
            juce::Path p; const auto& q = fr[(size_t) f];
            for (int i = 0; i < P; i += 4) { const float x = cell.getX() + cell.getWidth() * (float) i / (float) (P - 1), y = cell.getCentreY() - q[(size_t) i] * cell.getHeight() * 0.4f; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            g.setColour (f == sel ? juce::Colour (0xffff3e30) : (f == posFrame ? orange : dim)); g.strokePath (p, juce::PathStrokeType (f == sel ? 1.2f : 0.8f));
        }
        if (dropOver) { g.setColour (juce::Colour (0xffff3e30)); g.drawRect (owner.getLocalBounds(), 2); g.setFont (font (11.0f, true)); g.drawText ("DROP A WAVETABLE (SHIFT: AS PLAIN CURVES)", owner.getLocalBounds(), juce::Justification::centred); }
    }
    void pointer (juce::Point<int> pt, bool first)
    {
        if (first)
        {
            mode = strip.expanded (0, 6).contains (pt) ? 1 : draw.contains (pt) ? 2 : 0;
            lastI = -1;
            if (mode == 2) push();
        }
        if (mode == 1) { sel = juce::jlimit (0, (int) fr.size() - 1, (pt.x - strip.getX()) * (int) fr.size() / juce::jmax (1, strip.getWidth())); owner.repaint(); }
        else if (mode == 2)
        {
            const int i = juce::jlimit (0, P - 1, juce::roundToInt ((float) (pt.x - draw.getX()) / (float) draw.getWidth() * (float) (P - 1)));
            const float v = juce::jlimit (-1.0f, 1.0f, (float) (draw.getCentreY() - pt.y) / ((float) draw.getHeight() * 0.45f));
            each ([&] (Frame& q)
            {
                if (lastI < 0) q[(size_t) i] = v;
                else { const int a = juce::jmin (i, lastI), b = juce::jmax (i, lastI); for (int j = a; j <= b; ++j) { const float t = b == a ? 1.0f : (float) (j - lastI) / (float) (i - lastI); q[(size_t) j] = lastV + (v - lastV) * juce::jlimit (0.0f, 1.0f, t); } }
            });
            lastI = i; lastV = v; dirty = true; owner.repaint();
        }
    }
    FtEditor& owner;
    juce::OwnedArray<Btn> buttons; Btn *closeBtn = nullptr, *allBtn = nullptr;
    std::vector<Frame> fr; std::vector<std::vector<Frame>> undoStack; Frame clip;
    int sel = 0, mode = 0, lastI = -1, law = 0, posFrame = -1; float lastV = 0, range = 9.0f;
    bool dirty = false, allFrames = false, dropOver = false;
    juce::String title;
    juce::Rectangle<int> draw, strip;
    std::unique_ptr<juce::AlertWindow> prompt;
    std::unique_ptr<juce::FileChooser> chooser;
};

FtEditor::FtEditor() : impl (new Impl (*this)) { setVisible (false); setName ("filterTableEditor"); }
FtEditor::~FtEditor() = default;
void FtEditor::open (const std::vector<float>& table, float rangeOctaves, int law, const juce::String& title)
{
    auto& I = *impl;
    I.fr.clear();
    for (size_t f = 0; f < table.size() / (size_t) P; ++f) I.fr.emplace_back (table.begin() + (long) f * P, table.begin() + (long) (f + 1) * P);
    if (I.fr.empty()) I.fr.emplace_back ((size_t) P, 1.0f);
    I.sel = 0; I.range = juce::jmax (1.0f, rangeOctaves); I.law = law; I.title = title; I.undoStack.clear(); I.allFrames = false; I.allBtn->accent = false;
    setVisible (true); toFront (false); resized(); repaint();
}
void FtEditor::setPosition (float p) { const int n = (int) impl->fr.size(); impl->posFrame = n > 0 ? juce::roundToInt (juce::jlimit (0.0f, 1.0f, p) * (float) (n - 1)) : -1; repaint(); }
int FtEditor::frameCount() const { return (int) impl->fr.size(); }
void FtEditor::selectFrame (int i) { impl->sel = juce::jlimit (0, (int) impl->fr.size() - 1, i); repaint(); }
void FtEditor::paint (juce::Graphics& g) { impl->paintAll (g); }
void FtEditor::resized() { impl->layout(); }
void FtEditor::mouseDown (const juce::MouseEvent& e) { impl->pointer (e.getPosition(), true); }
void FtEditor::mouseDrag (const juce::MouseEvent& e) { impl->pointer (e.getPosition(), false); }
void FtEditor::mouseUp (const juce::MouseEvent&) { if (impl->dirty) { impl->dirty = false; impl->commit(); } impl->mode = 0; }
bool FtEditor::isInterestedInFileDrag (const juce::StringArray& f) { for (auto& n : f) if (juce::File (n).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true; return false; }
void FtEditor::fileDragEnter (const juce::StringArray&, int, int) { impl->dropOver = true; repaint(); }
void FtEditor::fileDragExit (const juce::StringArray&) { impl->dropOver = false; repaint(); }
void FtEditor::filesDropped (const juce::StringArray& f, int, int)
{
    impl->dropOver = false;
    if (f.size() > 0) impl->loadFile (juce::File (f[0]), ! juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown());
    repaint();
}
} // namespace kfui
