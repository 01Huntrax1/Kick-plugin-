#include "PluginProcessor.h"
#include "KickWt.h"
#include "KickFxExtra.h"
#include "PluginFactory.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace
{
const juce::StringArray kDistModes { "Soft clip", "Hard clip", "Wavefold", "Rectify", "Asymmetric", "Crush" };

juce::String floatText (float v, int decimals, const juce::String& suffix)
{
    return juce::String (v, decimals) + suffix;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CetanuProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using C = juce::AudioParameterChoice;
    using I = juce::AudioParameterInt;
    using Range = juce::NormalisableRange<float>;

    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (const juce::String& id, const juce::String& name, float lo, float hi, float def)
    {
        return std::make_unique<F> (juce::ParameterID { id, 1 }, name, Range (lo, hi, 0.01f), def,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                                        [] (float v, int) { return floatText (v, 1, " dB"); }));
    };
    auto amount = [] (const juce::String& id, const juce::String& name, float lo, float hi, float def)
    {
        return std::make_unique<F> (juce::ParameterID { id, 1 }, name, Range (lo, hi, 0.001f), def);
    };

    l.add (db ("out", "Output", -24.0f, 12.0f, 0.0f));
    l.add (std::make_unique<F> (juce::ParameterID { "bpm", 1 }, "BPM", Range (60.0f, 250.0f, 0.1f), 150.0f));
    l.add (std::make_unique<B> (juce::ParameterID { "hostSync", 1 }, "Follow Host BPM", false));
    l.add (amount ("chaos", "Chaos", 0.0f, 1.0f, 0.0f));
    l.add (std::make_unique<B> (juce::ParameterID { "keyTrack", 1 }, "Key Track", false));
    l.add (std::make_unique<I> (juce::ParameterID { "root", 1 }, "Root Note", 24, 96, 60));
    l.add (std::make_unique<F> (juce::ParameterID { "lengthMs", 1 }, "Length", Range (0.0f, 2000.0f, 1.0f, 0.5f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                                    [] (float v, int) { return v < 0.5f ? juce::String ("Auto") : juce::String ((int) std::lround (v)) + " ms"; })));
    l.add (std::make_unique<B> (juce::ParameterID { "manualRender", 1 }, "Manual Render", false));
    l.add (std::make_unique<B> (juce::ParameterID { "cutAtBeat", 1 }, "Cut At One Beat", true));
    l.add (std::make_unique<B> (juce::ParameterID { "autoGain", 1 }, "Auto Gain", true));
    l.add (std::make_unique<B> (juce::ParameterID { "alignOn", 1 }, "Align", true));
    l.add (std::make_unique<B> (juce::ParameterID { "phaseOn", 1 }, "Phase Align", true));

    l.add (std::make_unique<C> (juce::ParameterID { "distMode", 1 }, "Distortion Mode", kDistModes, 0));
    l.add (db ("distDrive", "Distortion Drive", 0.0f, 40.0f, 6.0f));
    l.add (amount ("distMix", "Distortion Mix", 0.0f, 1.0f, 1.0f));
    l.add (db ("eq1Gain", "EQ Low Bell", -12.0f, 12.0f, 0.0f));
    l.add (db ("eq2Gain", "EQ Mid Bell", -12.0f, 12.0f, 0.0f));
    l.add (db ("eq3Gain", "EQ High Shelf", -12.0f, 12.0f, 0.0f));
    l.add (amount ("transAmt", "Transient", -1.0f, 1.0f, 0.0f));
    l.add (amount ("shaperAmt", "Kick Shaper", 0.0f, 1.0f, 0.0f));
    l.add (db ("boost", "Bass Boost", -12.0f, 12.0f, 0.0f));
    l.add (db ("clipDrive", "Clip Drive", 0.0f, 24.0f, 0.0f));
    l.add (db ("ceiling", "Ceiling", -12.0f, 0.0f, -0.3f));
    return l;
}

CetanuProcessor::CetanuProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "CETANU", createLayout()),
      keyboardState()
{
    liveTimer.owner = this;
    formats.registerBasicFormats();
    if (juce::SystemStats::getEnvironmentVariable ("CETANU_NO_FACTORY", {}).isEmpty())
    {
        const auto root = getRoot();
        factoryThread = std::thread ([root] { cetanu::installFactory (root); });
    }
    for (auto& v : paramValue) v = 0.0f;
    for (auto& d : paramDirty) d = false;

    auto bind = [this] (const char* id, std::function<void (kf::KickPatch&, float)> set,
                        std::function<float (const kf::KickPatch&)> get)
    {
        bindings.push_back ({ id, std::move (set), std::move (get) });
    };
    bind ("out",       [] (auto& p, float v) { p.outGainDb = v; },            [] (auto& p) { return p.outGainDb; });
    bind ("bpm",       [] (auto& p, float v) { p.bpm = v; },                  [] (auto& p) { return p.bpm; });
    bind ("lengthMs",  [] (auto& p, float v) { p.lengthMs = v; },             [] (auto& p) { return p.lengthMs; });
    bind ("cutAtBeat", [] (auto& p, float v) { p.cutAtBeat = v > 0.5f; },     [] (auto& p) { return p.cutAtBeat ? 1.0f : 0.0f; });
    bind ("autoGain",  [] (auto& p, float v) { p.autoGain = v > 0.5f; },      [] (auto& p) { return p.autoGain ? 1.0f : 0.0f; });
    bind ("alignOn",   [] (auto& p, float v) { p.alignOn = v > 0.5f; },       [] (auto& p) { return p.alignOn ? 1.0f : 0.0f; });
    bind ("phaseOn",   [] (auto& p, float v) { p.phaseAlignOn = v > 0.5f; },  [] (auto& p) { return p.phaseAlignOn ? 1.0f : 0.0f; });
    bind ("distMode",  [] (auto& p, float v) { p.fx.distMode = (kf::DistMode) std::clamp ((int) std::lround (v), 0, (int) kf::DistMode::Count - 1); },
                       [] (auto& p) { return (float) (int) p.fx.distMode; });
    bind ("distDrive", [] (auto& p, float v) { p.fx.distDriveDb = v; },       [] (auto& p) { return p.fx.distDriveDb; });
    bind ("distMix",   [] (auto& p, float v) { p.fx.distMix = v; },           [] (auto& p) { return p.fx.distMix; });
    bind ("eq1Gain",   [] (auto& p, float v) { p.fx.eq[1].gainDb = v; p.fx.eq[1].on = std::fabs (v) > 0.05f; }, [] (auto& p) { return p.fx.eq[1].gainDb; });
    bind ("eq2Gain",   [] (auto& p, float v) { p.fx.eq[2].gainDb = v; p.fx.eq[2].on = std::fabs (v) > 0.05f; }, [] (auto& p) { return p.fx.eq[2].gainDb; });
    bind ("eq3Gain",   [] (auto& p, float v) { p.fx.eq[3].gainDb = v; p.fx.eq[3].on = std::fabs (v) > 0.05f; }, [] (auto& p) { return p.fx.eq[3].gainDb; });
    bind ("transAmt",  [] (auto& p, float v) { p.fx.transAmount = v; p.fx.transOn = std::fabs (v) > 0.005f; },  [] (auto& p) { return p.fx.transOn ? p.fx.transAmount : 0.0f; });
    bind ("shaperAmt", [] (auto& p, float v) { p.fx.shaperAmount = v; p.fx.shaperOn = v > 0.005f; },           [] (auto& p) { return p.fx.shaperOn ? p.fx.shaperAmount : 0.0f; });
    bind ("boost",     [] (auto& p, float v) { p.fx.bassBoostDb = v; },       [] (auto& p) { return p.fx.bassBoostDb; });
    bind ("clipDrive", [] (auto& p, float v) { p.fx.clipDriveDb = v; },       [] (auto& p) { return p.fx.clipDriveDb; });
    bind ("ceiling",   [] (auto& p, float v) { p.fx.clipCeilingDb = v; },     [] (auto& p) { return p.fx.clipCeilingDb; });
    jassert ((int) bindings.size() <= kMaxBindings);

    for (auto& b : bindings) apvts.addParameterListener (b.id, this);
    apvts.addParameterListener ("hostSync", this);
    apvts.addParameterListener ("manualRender", this);

    patch = kf::makeStylePatch (1, seedCounter);
    seedCounter = 2;
    pushPatchToParams();
}

CetanuProcessor::~CetanuProcessor()
{
    liveTimer.stopTimer();
    waitForFactoryInstall();
    cancelPendingUpdate();
    for (auto& b : bindings) apvts.removeParameterListener (b.id, this);
    apvts.removeParameterListener ("hostSync", this);
    apvts.removeParameterListener ("manualRender", this);
}

// ---------------------------------------------------------------- params ----
void CetanuProcessor::parameterChanged (const juce::String& id, float newValue)
{
    if (applyingToParams) return;
    if (id == "hostSync" || id == "manualRender") { triggerAsyncUpdate(); return; }
    for (size_t i = 0; i < bindings.size(); ++i)
        if (bindings[i].id == id)
        {
            paramValue[i] = newValue;
            paramDirty[i] = true;
            triggerAsyncUpdate();
            return;
        }
}

void CetanuProcessor::pushPatchToParams()
{
    const juce::ScopedValueSetter<bool> guard (applyingToParams, true);
    for (auto& b : bindings)
        if (auto* p = apvts.getParameter (b.id))
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                rp->setValueNotifyingHost (rp->convertTo0to1 (b.get (patch)));
}

void CetanuProcessor::handleAsyncUpdate()
{
    bool changed = false;
    for (size_t i = 0; i < bindings.size(); ++i)
        if (paramDirty[i].exchange (false))
        {
            bindings[i].set (patch, paramValue[i].load());
            changed = true;
        }

    const bool sync = apvts.getRawParameterValue ("hostSync")->load() > 0.5f;
    const float hb = hostBpm.load();
    if (sync && hb > 20.0f && std::fabs (hb - patch.bpm) > 0.05f)
    {
        patch.bpm = std::clamp (hb, 60.0f, 250.0f);
        pushPatchToParams();
        changed = true;
    }
    if (renderDirty && ! isManualRender()) changed = true;   // manual render was just switched off: catch up
    if (changed)
    {
        rerender();
        notifyChanged();
    }
}

// ------------------------------------------------------------- patch edits --
void CetanuProcessor::checkpoint()
{
    undoStack.push_back (kf::serializePatch (patch));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void CetanuProcessor::edit (const std::function<void (kf::KickPatch&)>& fn, bool undoable)
{
    flushLive();
    if (undoable) checkpoint();
    fn (patch);
    pushPatchToParams();
    rerender();
    notifyChanged();
}

void CetanuProcessor::editLive (const std::function<void (kf::KickPatch&)>& fn)
{
    fn (patch);
    pushPatchToParams();
    liveDirty = true;
    const auto now = juce::Time::getMillisecondCounter();
    const auto since = (juce::int64) now - lastLiveRender;
    if (since >= 45) flushLive();
    else if (! liveTimer.isTimerRunning()) liveTimer.startTimer ((int) (45 - since));
}

void CetanuProcessor::flushLive()
{
    liveTimer.stopTimer();
    if (! liveDirty) return;
    liveDirty = false;
    rerender();
    lastLiveRender = (juce::int64) juce::Time::getMillisecondCounter();
    notifyChanged();
}

void CetanuProcessor::randomizeAll()
{
    const float chaos = apvts.getRawParameterValue ("chaos")->load();
    edit ([&] (kf::KickPatch& p) { kf::randomize (p, seedCounter++ * 2654435761u + 12345u, chaos); });
}

void CetanuProcessor::randomizeSlot (int slot)
{
    edit ([&] (kf::KickPatch& p) { kf::randomizeSlot (p, slot, seedCounter++ * 2246822519u + 7u); });
}

void CetanuProcessor::randomizeFxOnly()
{
    edit ([&] (kf::KickPatch& p) { kf::randomizeFx (p, seedCounter++ * 3266489917u + 3u, 0.7f); });
}

void CetanuProcessor::setStyle (int styleIndex, bool loadStartingPreset)
{
    edit ([&] (kf::KickPatch& p)
    {
        p.styleIndex = std::clamp (styleIndex, 0, kf::styleCount() - 1);
        if (loadStartingPreset)
        {
            kf::KickPatch fresh = kf::makeStylePatch (p.styleIndex, seedCounter++ * 668265263u + 1u);
            // keep user-level settings across style changes
            fresh.outGainDb = p.outGainDb;
            fresh.cutAtBeat = p.cutAtBeat; fresh.autoGain = p.autoGain;
            fresh.alignOn = p.alignOn; fresh.alignBlend = p.alignBlend; fresh.phaseAlignOn = p.phaseAlignOn;
            if (p.fx.lock) fresh.fx = p.fx;
            for (int i = 0; i < kf::kMaxSlots; ++i)
                if (p.slots[(size_t) i].lock) fresh.slots[(size_t) i] = p.slots[(size_t) i];
            p = fresh;
        }
    });
}

void CetanuProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (kf::serializePatch (patch));
    kf::KickPatch p;
    if (kf::deserializePatch (undoStack.back(), p)) { resolveSamples (p); patch = p; }
    undoStack.pop_back();
    pushPatchToParams(); rerender(); notifyChanged();
}

void CetanuProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (kf::serializePatch (patch));
    kf::KickPatch p;
    if (kf::deserializePatch (redoStack.back(), p)) { resolveSamples (p); patch = p; }
    redoStack.pop_back();
    pushPatchToParams(); rerender(); notifyChanged();
}

void CetanuProcessor::notifyChanged()
{
    if (onPatchChanged) onPatchChanged();
}

// ------------------------------------------------------------ synth sounds ---
std::vector<juce::String> CetanuProcessor::listUserSynthSounds() const
{
    std::vector<juce::String> out;
    for (auto& f : getSynthFolder().findChildFiles (juce::File::findFiles, false, "*.njosynth")) out.push_back (f.getFileNameWithoutExtension());
    std::sort (out.begin(), out.end(), [] (const juce::String& a, const juce::String& b) { return a.compareNatural (b) < 0; });
    return out;
}

bool CetanuProcessor::saveUserSynthSound (const juce::String& name, int slot)
{
    if (slot < 0 || slot >= kf::kMaxSlots) return false;
    const auto safe = njo::mgr::safeFile (name.trim());
    if (safe.isEmpty() || ! getSynthFolder().createDirectory()) return false;
    kf::KickPatch tmp;
    tmp.slots[0] = patch.slots[(size_t) slot];
    tmp.slots[0].active = true;
    tmp.slots[0].isSample = false; tmp.slots[0].sample.reset(); tmp.slots[0].sampleName.clear();
    tmp.slots[0].rack = kf::Rack(); tmp.slots[0].ampMseg = kf::Mseg(); tmp.slots[0].pitchMseg = kf::Mseg(); tmp.slots[0].mod = kf::ModBank();
    return getSynthFolder().getChildFile (safe + ".njosynth").replaceWithText (juce::String (kf::serializePatch (tmp)));
}

bool CetanuProcessor::loadUserSynthSound (const juce::String& name, kf::SlotParams& out) const
{
    const auto f = getSynthFolder().getChildFile (name + ".njosynth");
    if (! f.existsAsFile()) return false;
    kf::KickPatch tmp;
    if (! kf::deserializePatch (f.loadFileAsString().toStdString(), tmp)) return false;
    out = tmp.slots[0];
    return true;
}

bool CetanuProcessor::deleteUserSynthSound (const juce::String& name)
{
    return getSynthFolder().getChildFile (name + ".njosynth").deleteFile();
}

// ------------------------------------------------------------ curve shapes ---
std::vector<juce::String> CetanuProcessor::listUserShapes() const
{
    std::vector<juce::String> out;
    for (auto& f : getShapeFolder().findChildFiles (juce::File::findFiles, false, "*.njoshape")) out.push_back (f.getFileNameWithoutExtension());
    std::sort (out.begin(), out.end(), [] (const juce::String& a, const juce::String& b) { return a.compareNatural (b) < 0; });
    return out;
}

bool CetanuProcessor::saveUserShape (const juce::String& name, const std::vector<float>& table)
{
    const auto safe = njo::mgr::safeFile (name.trim());
    if (safe.isEmpty() || (int) table.size() != kf::fxextra::kCurvePoints || ! getShapeFolder().createDirectory()) return false;
    juce::String txt;
    for (float v : table) txt << juce::String (v, 4) << "\n";
    return getShapeFolder().getChildFile (safe + ".njoshape").replaceWithText (txt);
}

bool CetanuProcessor::loadUserShape (const juce::String& name, std::vector<float>& out) const
{
    const auto f = getShapeFolder().getChildFile (name + ".njoshape");
    if (! f.existsAsFile()) return false;
    juce::StringArray lines; lines.addLines (f.loadFileAsString());
    std::vector<float> t;
    for (auto& l : lines) if (l.trim().isNotEmpty()) t.push_back (juce::jlimit (0.0f, 1.0f, l.getFloatValue()));
    if ((int) t.size() != kf::fxextra::kCurvePoints) return false;
    out = std::move (t);
    return true;
}

bool CetanuProcessor::deleteUserShape (const juce::String& name)
{
    return getShapeFolder().getChildFile (name + ".njoshape").deleteFile();
}

void CetanuProcessor::applySynthSound (int slot, const kf::SlotParams& snd)
{
    if (slot < 0 || slot >= kf::kMaxSlots) return;
    edit ([slot, snd] (kf::KickPatch& p)
    {
        auto& s = p.slots[(size_t) slot];
        s.active = true; s.isSample = false;
        s.role = snd.role; s.seed = snd.seed;
        s.f0 = snd.f0; s.f1 = snd.f1; s.sweepMs = snd.sweepMs; s.attackMs = snd.attackMs; s.decayMs = snd.decayMs;
        s.drive = snd.drive; s.noise = snd.noise; s.noiseColor = snd.noiseColor; s.harmonic = snd.harmonic; s.startPhase = snd.startPhase;
        s.source = snd.source;
        s.wtName = snd.wtName; s.wt = snd.wt; s.wtFrameSize = snd.wtFrameSize; s.wtPos = snd.wtPos; s.wtTone = snd.wtTone; s.wtMorph = snd.wtMorph;
        for (int w = 0; w < 3; ++w) { s.wtMode[w] = snd.wtMode[w]; s.wtAmt[w] = snd.wtAmt[w]; }
        s.wtUni = snd.wtUni; s.wtDetune = snd.wtDetune; s.wtBlend = snd.wtBlend;
    });
}

// ---------------------------------------------------------------- folders ---
juce::File CetanuProcessor::getRoot() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Cetanu");
}

juce::File CetanuProcessor::getPresetFolder() const
{
    auto d = getRoot().getChildFile ("Presets");
    d.createDirectory();
    return d;
}

juce::File CetanuProcessor::getSamplesFolder() const
{
    auto d = getRoot().getChildFile ("Samples");
    d.createDirectory();
    return d;
}

// ------------------------------------------------------------ preset bank ---
std::vector<njo::mgr::PresetRec> CetanuProcessor::listPresets() const
{
    getPresetFolder();
    std::vector<njo::mgr::PresetRec> out;
    for (auto& r : store.presetsList()) if (r.kf.isNotEmpty()) out.push_back (r); // presets of other tools are ignored
    return out;
}

juce::String CetanuProcessor::savePreset (const juce::String& name, const juce::String& folder, const juce::String& prevId)
{
    njo::mgr::PresetRec r;
    r.name = name.trim();
    r.folder = folder;
    r.saved = (juce::int64) juce::Time::currentTimeMillis();
    r.kf = juce::String (kf::serializePatch (patch));
    if (r.name.isEmpty()) return {};
    getPresetFolder();
    const auto id = store.presetSave (r, prevId);
    if (id.isNotEmpty()) { currentPresetId = id; currentPresetName = r.name; }
    return id;
}

bool CetanuProcessor::loadPreset (const juce::String& id)
{
    const auto f = getPresetFolder().getChildFile (id);
    if (! f.existsAsFile()) return false;
    njo::mgr::PresetRec rec;
    if (! njo::mgr::Store::fromJson (f.loadFileAsString(), rec) || rec.kf.isEmpty()) return false;
    kf::KickPatch p;
    if (! kf::deserializePatch (rec.kf.toStdString(), p)) return false;
    lastMissing = resolveSamples (p);
    edit ([&] (kf::KickPatch& dst) { dst = p; });
    currentPresetId = id;
    currentPresetName = rec.name.isNotEmpty() ? rec.name : f.getFileNameWithoutExtension();
    return true;
}

bool CetanuProcessor::deletePreset (const juce::String& id)
{
    const bool ok = store.presetDelete (id);
    if (ok && currentPresetId == id) { currentPresetId = {}; currentPresetName = "Init"; }
    return ok;
}

juce::String CetanuProcessor::renamePreset (const juce::String& id, const juce::String& newName)
{
    const auto f = getPresetFolder().getChildFile (id);
    njo::mgr::PresetRec rec;
    if (! f.existsAsFile() || ! njo::mgr::Store::fromJson (f.loadFileAsString(), rec)) return {};
    rec.folder = njo::mgr::parentRel (id);
    rec.name = newName.trim();
    if (rec.name.isEmpty()) return {};
    const auto target = njo::mgr::joinRel (rec.folder, njo::mgr::safeFile (rec.name) + njo::mgr::presetExt);
    if (target != id && getPresetFolder().getChildFile (target).exists()) return {};
    const auto nid = store.presetSave (rec, id);
    if (nid.isNotEmpty() && currentPresetId == id) { currentPresetId = nid; currentPresetName = rec.name; }
    return nid;
}

bool CetanuProcessor::movePreset (const juce::String& id, const juce::String& destFolder)
{
    const auto f = getPresetFolder().getChildFile (id);
    njo::mgr::PresetRec rec;
    if (! f.existsAsFile() || ! njo::mgr::Store::fromJson (f.loadFileAsString(), rec)) return false;
    rec.id = id; rec.folder = njo::mgr::parentRel (id);
    const auto nid = store.presetMove (rec, destFolder);
    if (nid.isNotEmpty() && currentPresetId == id) currentPresetId = nid;
    return nid.isNotEmpty();
}

void CetanuProcessor::stepPreset (int direction)
{
    const auto list = listPresets();
    if (list.empty()) return;
    int i = -1;
    for (size_t k = 0; k < list.size(); ++k) if (list[k].id == currentPresetId) i = (int) k;
    const int n = (int) list.size();
    i = i < 0 ? (direction > 0 ? 0 : n - 1) : (i + direction + n) % n;
    loadPreset (list[(size_t) i].id);
}

bool CetanuProcessor::toggleFavourite (const juce::String& key)
{
    auto f = store.favLoad();
    const bool now = f.insert (key).second;
    if (! now) f.erase (key);
    store.favSave (f);
    return now;
}

// ------------------------------------------------------------ sound vault ---
juce::File CetanuProcessor::fileForVaultId (const juce::String& id) const
{
    return getSamplesFolder().getChildFile (id.startsWith ("samples/") ? id.fromFirstOccurrenceOf ("samples/", false, false) : id);
}

std::vector<njo::mgr::LibRec> CetanuProcessor::listVault()
{
    getSamplesFolder();
    if (durCache.empty()) durCache = store.durLoad();
    auto list = store.libList (durCache);
    std::vector<njo::mgr::LibRec> out;
    for (auto& r : list) if (r.kind == 1) out.push_back (r);
    return out;
}

juce::String CetanuProcessor::importToVault (const juce::File& source, const juce::String& folder)
{
    if (! source.existsAsFile()) return {};
    getSamplesFolder();
    // a file that already lives in the vault is just referenced
    const auto rel = source.getRelativePathFrom (getSamplesFolder()).replace ("\\", "/");
    if (source.isAChildOf (getSamplesFolder()) && ! rel.startsWith ("..")) return "samples/" + rel;
    const auto existing = listVault();
    bool dup = false;
    return store.libAdd (1, folder, source, existing, dup);
}

bool CetanuProcessor::deleteVaultFile (const juce::String& id)
{
    sampleCache.erase (id.toStdString());
    njo::mgr::LibRec r;
    r.id = id; r.kind = 1; r.folder = njo::mgr::parentRel (id.fromFirstOccurrenceOf ("samples/", false, false));
    r.fname = njo::mgr::leafRel (id);
    return store.libDelete (r);
}

namespace
{
void retarget (std::array<kf::SlotParams, kf::kMaxSlots>& slots, std::array<std::array<juce::String, 8>, 2>& cells,
               std::map<std::string, std::shared_ptr<const kf::SampleData>>& cache, const juce::String& from, const juce::String& to)
{
    for (auto& s : slots)
    {
        if (s.isSample && s.sampleName == from.toStdString()) s.sampleName = to.toStdString();
        if (s.wtName == from.toStdString()) s.wtName = to.toStdString();
        for (int j = 0; j < s.rack.count; ++j) if (s.rack.slots[(size_t) j].irName == from.toStdString()) s.rack.slots[(size_t) j].irName = to.toStdString();
    }
    for (auto& row : cells) for (auto& c : row) if (c == from) c = to;
    auto it = cache.find (from.toStdString());
    if (it != cache.end()) { cache[to.toStdString()] = it->second; cache.erase (from.toStdString()); }
}
} // namespace

juce::String CetanuProcessor::renameVaultFile (const juce::String& id, const juce::String& newLabel)
{
    njo::mgr::LibRec r;
    r.id = id; r.kind = 1;
    const auto rel = id.fromFirstOccurrenceOf ("samples/", false, false);
    r.folder = njo::mgr::parentRel (rel);
    r.fname = njo::mgr::leafRel (rel);
    const auto nid = store.libRename (r, newLabel);
    if (nid.isNotEmpty() && nid != id)
    {
        retarget (patch.slots, samplerCells, sampleCache, id, nid);
        for (int j = 0; j < patch.masterRack.count; ++j) if (patch.masterRack.slots[(size_t) j].irName == id.toStdString()) patch.masterRack.slots[(size_t) j].irName = nid.toStdString();
    }
    return nid;
}

juce::String CetanuProcessor::moveVaultFile (const juce::String& id, const juce::String& destFolderPath)
{
    njo::mgr::LibRec r;
    r.id = id; r.kind = 1;
    const auto rel = id.fromFirstOccurrenceOf ("samples/", false, false);
    r.folder = njo::mgr::parentRel (rel);
    r.fname = njo::mgr::leafRel (rel);
    const auto nid = store.libMove (r, destFolderPath);
    if (nid.isNotEmpty() && nid != id)
    {
        retarget (patch.slots, samplerCells, sampleCache, id, nid);
        for (int j = 0; j < patch.masterRack.count; ++j) if (patch.masterRack.slots[(size_t) j].irName == id.toStdString()) patch.masterRack.slots[(size_t) j].irName = nid.toStdString();
    }
    return nid;
}

std::shared_ptr<const kf::SampleData> CetanuProcessor::loadSampleData (const juce::File& file) const
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0) return nullptr;
    const int n = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 15.0));
    juce::AudioBuffer<float> buf ((int) std::max (1u, reader->numChannels), n);
    reader->read (&buf, 0, n, 0, true, true);
    auto d = std::make_shared<kf::SampleData>();
    d->rate = (int) std::lround (reader->sampleRate);
    d->mono.assign ((size_t) n, 0.0f);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const float* r = buf.getReadPointer (ch);
        for (int i = 0; i < n; ++i) d->mono[(size_t) i] += r[i] / (float) buf.getNumChannels();
    }
    return d;
}

std::shared_ptr<const kf::SampleData> CetanuProcessor::getVaultSample (const juce::String& id)
{
    const auto key = id.toStdString();
    auto it = sampleCache.find (key);
    if (it != sampleCache.end()) return it->second;
    auto d = loadSampleData (fileForVaultId (id));
    if (d) sampleCache[key] = d;
    return d;
}

int CetanuProcessor::resolveSamples (kf::KickPatch& p)
{
    int missing = 0;
    for (auto& s : p.slots)
    {
        if (s.wt == nullptr && ! s.wtName.empty()) s.wt = getVaultSample (juce::String (s.wtName));   // an unresolved table falls back to the built-in one
        if (s.sample != nullptr || s.sampleName.empty()) continue;
        s.sample = getVaultSample (juce::String (s.sampleName));
        if (s.sample == nullptr && s.isSample) { ++missing; s.active = false; } // keep the settings, silence the layer
    }
    auto resolveRack = [&] (kf::Rack& rk)
    {
        for (int j = 0; j < rk.count; ++j)
        {
            auto& x = rk.slots[(size_t) j];
            if (x.ir != nullptr || x.irName.empty()) continue;
            x.ir = getVaultSample (juce::String (x.irName));
            if (x.ir == nullptr) ++missing;
        }
    };
    for (auto& s : p.slots) resolveRack (s.rack);
    resolveRack (p.masterRack);
    return missing;
}

// ---------------------------------------------------------- sampler layers ---
void CetanuProcessor::rememberInSamplerCells (int, const juce::String& name)
{
    auto& cells = samplerCells[0]; // one shared memory bank for all layers
    for (auto& c : cells) if (c == name) return;
    for (auto& c : cells) if (c.isEmpty()) { c = name; return; }
    cells[0] = name; // all full: replace the first
}

void CetanuProcessor::setSamplerCell (int sampler, int cell, const juce::String& vaultName)
{
    if (sampler < 0 || sampler > 1 || cell < 0 || cell >= kSamplerCells) return;
    samplerCells[(size_t) sampler][(size_t) cell] = vaultName;
    notifyChanged();
}

bool CetanuProcessor::loadVaultFileIntoSlot (int slot, const juce::String& vaultName)
{
    if (slot < 0 || slot >= kf::kMaxSlots) return false;
    auto data = getVaultSample (vaultName);
    if (data == nullptr) return false;
    edit ([&] (kf::KickPatch& p)
    {
        auto& s = p.slots[(size_t) slot];
        if (! s.active) s.role = slot == 0 ? kf::Role::Punch : kf::Role::Crunch;
        if (s.sampleName != vaultName.toStdString()) { s.sampleStart = 0.0f; s.sampleEnd = 1.0f; }
        s.isSample = true;
        s.active = true;
        s.sampleName = vaultName.toStdString();
        s.sample = data;
        s.seed = 1;
    });
    rememberInSamplerCells (slot, vaultName);
    return true;
}

bool CetanuProcessor::setRackIr (int layer, int fxIndex, const juce::String& vaultName)
{
    if (layer < -1 || layer >= kf::kMaxSlots) return false;
    std::shared_ptr<const kf::SampleData> data;
    if (vaultName.isNotEmpty())
    {
        data = getVaultSample (vaultName);
        if (data == nullptr) return false;
    }
    bool ok = false;
    edit ([&] (kf::KickPatch& p)
    {
        auto& rk = layer < 0 ? p.masterRack : p.slots[(size_t) layer].rack;
        if (fxIndex < 0 || fxIndex >= rk.count || rk.slots[(size_t) fxIndex].type != kf::FxType::Convolution) return;
        auto& x = rk.slots[(size_t) fxIndex];
        x.irName = vaultName.toStdString();
        x.ir = data;
        if (data != nullptr) x.mode = 8;     // User IR
        ok = true;
    });
    return ok;
}

bool CetanuProcessor::loadFileIntoSlot (int slot, const juce::File& file)
{
    const auto name = importToVault (file);
    return name.isNotEmpty() && loadVaultFileIntoSlot (slot, name);
}

bool CetanuProcessor::setRackFilterTable (int layer, int fxIndex, const std::vector<float>& table, bool undoable)
{
    if (layer < -1 || layer >= kf::kMaxSlots) return false;
    bool ok = false;
    edit ([&] (kf::KickPatch& p)
    {
        auto& rk = layer < 0 ? p.masterRack : p.slots[(size_t) layer].rack;
        if (fxIndex < 0 || fxIndex >= rk.count || rk.slots[(size_t) fxIndex].type != kf::FxType::FilterTable) return;
        auto& x = rk.slots[(size_t) fxIndex];
        if (table.empty()) x.data.clear(); else kf::fxextra::ftPack (x.data, table);
        ok = true;
    }, undoable);
    return ok;
}

bool CetanuProcessor::loadRackFilterTableFromVault (int layer, int fxIndex, const juce::String& vaultName, bool asSpectrum)
{
    auto data = getVaultSample (vaultName);
    if (data == nullptr || data->mono.size() < 16) return false;
    const size_t n = data->mono.size();
    const int fl = n % 2048 == 0 ? 2048 : n % 4096 == 0 ? 4096 : n % 1024 == 0 ? 1024 : n % 512 == 0 ? 512 : n % 256 == 0 ? 256 : (int) std::min<size_t> (n, 2048);
    const auto t = asSpectrum ? kf::fxextra::ftFromSpectrum (data->mono, fl) : kf::fxextra::ftFromCurves (data->mono, fl);
    return ! t.empty() && setRackFilterTable (layer, fxIndex, t);
}

juce::String CetanuProcessor::saveRackFilterTableToVault (int layer, int fxIndex, const juce::String& label)
{
    if (layer < -1 || layer >= kf::kMaxSlots) return {};
    const auto& rk = layer < 0 ? patch.masterRack : patch.slots[(size_t) layer].rack;
    if (fxIndex < 0 || fxIndex >= rk.count || rk.slots[(size_t) fxIndex].type != kf::FxType::FilterTable) return {};
    const auto audio = kf::fxextra::ftToAudio (kf::fxextra::ftTable (rk.slots[(size_t) fxIndex].data));
    auto name = juce::File::createLegalFileName (label.trim());
    if (name.isEmpty()) name = "My filter table";
    auto dir = getSamplesFolder().getChildFile ("Wavetables").getChildFile ("User");
    dir.createDirectory();
    auto f = dir.getChildFile (name + ".wav");
    for (int i = 2; f.existsAsFile() && i < 1000; ++i) f = dir.getChildFile (name + " " + juce::String (i) + ".wav");
    if (! kf::writeWav24 (f.getFullPathName().toStdString(), audio, 44100)) return {};
    return "samples/Wavetables/User/" + f.getFileName();
}

bool CetanuProcessor::setSlotWavetable (int slot, const juce::String& vaultName)
{
    if (slot < 0 || slot >= kf::kMaxSlots) return false;
    std::shared_ptr<const kf::SampleData> data;
    if (vaultName.isNotEmpty())
    {
        data = getVaultSample (vaultName);
        if (data == nullptr || data->mono.size() < 64) return false;
    }
    const int fs = data != nullptr ? kf::wtAutoFrameSizeIndex (data->mono.size()) : 3;
    edit ([&] (kf::KickPatch& p)
    {
        auto& s = p.slots[(size_t) slot];
        if (s.source != kf::SynthSource::Wavetable || s.isSample) { kf::applySourceDefaults (s, kf::SynthSource::Wavetable); }
        s.isSample = false; s.active = true;
        s.wtName = vaultName.toStdString();
        s.wt = data;
        s.wtFrameSize = fs;
        s.wtPos = 0.0f;
    });
    return true;
}

void CetanuProcessor::setSlotWavetableFrames (int slot, const std::vector<std::vector<float>>& frames, bool checkpointFirst)
{
    if (slot < 0 || slot >= kf::kMaxSlots || frames.empty()) return;
    auto data = kf::wtToSample (frames);
    edit ([&] (kf::KickPatch& p)
    {
        auto& s = p.slots[(size_t) slot];
        if (s.source != kf::SynthSource::Wavetable || s.isSample) kf::applySourceDefaults (s, kf::SynthSource::Wavetable);
        s.isSample = false; s.active = true;
        s.wtName = "edited table";   // not a vault file (yet): the frames travel in the project
        s.wt = data;
        s.wtFrameSize = 3;
    }, checkpointFirst);
}

juce::String CetanuProcessor::saveSlotWavetableToVault (int slot, const juce::String& label)
{
    if (slot < 0 || slot >= kf::kMaxSlots) return {};
    const auto& s = patch.slots[(size_t) slot];
    if (s.wt == nullptr || s.wt->mono.empty()) return {};
    auto name = juce::File::createLegalFileName (label.trim());
    if (name.isEmpty()) name = "My table";
    auto dir = getSamplesFolder().getChildFile ("Wavetables").getChildFile ("User");
    dir.createDirectory();
    auto f = dir.getChildFile (name + ".wav");
    for (int i = 2; f.existsAsFile() && i < 1000; ++i) f = dir.getChildFile (name + " " + juce::String (i) + ".wav");
    if (! kf::writeWav24 (f.getFullPathName().toStdString(), s.wt->mono, s.wt->rate)) return {};
    const auto id = "samples/Wavetables/User/" + f.getFileName();
    const auto data = s.wt;
    sampleCache[id.toStdString()] = data;
    edit ([&] (kf::KickPatch& p) { p.slots[(size_t) slot].wtName = id.toStdString(); }, false);
    return id;
}

static bool synthUntouched (const kf::SlotParams& s) { return juce::exactlyEqual (s.f0, kf::SlotParams().f0) && s.seed == 1; }

void CetanuProcessor::clearSlot (int slot) // unload the sample, back to the synth source
{
    if (slot < 0 || slot >= kf::kMaxSlots) return;
    edit ([slot] (kf::KickPatch& p)
    {
        auto& s = p.slots[(size_t) slot];
        s.isSample = false; s.sample.reset(); s.sampleName.clear(); s.sampleStart = 0.0f; s.sampleEnd = 1.0f;
        if (synthUntouched (s)) s.active = false;
    });
}

bool CetanuProcessor::setSlotSource (int slot, bool sample)
{
    if (slot < 0 || slot >= kf::kMaxSlots) return false;
    if (sample && patch.slots[(size_t) slot].sample == nullptr) return false;
    edit ([slot, sample] (kf::KickPatch& p)
    {
        auto& s = p.slots[(size_t) slot];
        s.isSample = sample;
        if (sample) s.active = true;
        else if (s.active && synthUntouched (s)) kf::randomizeSlot (p, slot, (uint32_t) juce::Random::getSystemRandom().nextInt());
    });
    return true;
}

int CetanuProcessor::nextSampleSlot() const
{
    for (int i = 0; i < kf::kMaxSlots; ++i)
        if (! patch.slots[(size_t) i].active && ! patch.slots[(size_t) i].lock) return i;
    return kf::kMaxSlots - 1;
}

// -------------------------------------------------------------- rendering ---
bool CetanuProcessor::isManualRender() const
{
    return apvts.getRawParameterValue ("manualRender")->load() > 0.5f;
}

void CetanuProcessor::renderNow()
{
    renderForced = true;
    rerender();
    renderForced = false;
    notifyChanged();
}

void CetanuProcessor::rerender()
{
    if (latest != nullptr && ! renderForced && isManualRender()) { renderDirty = true; return; }
    renderDirty = false;
    Rendered::Ptr r (new Rendered());
    r->sampleRate = sampleRate;
    r->kick = kf::renderKick (patch, sampleRate, &r->stats);
    r->stems = kf::renderStems (patch, sampleRate);

    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        pending = r;
    }
    if (latest != nullptr) retired.push_back (latest);
    latest = r;

    // only the message thread may drop the last reference to a kick
    retired.erase (std::remove_if (retired.begin(), retired.end(),
                                   [] (const Rendered::Ptr& p) { return p->getReferenceCount() == 1; }),
                   retired.end());
}

bool CetanuProcessor::writeKickWav (const juce::File& file, bool stereo) const
{
    if (latest == nullptr) return false;
    juce::WavAudioFormat wav;
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
    if (os == nullptr) return false;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (os.get(), latest->sampleRate, stereo ? 2u : 1u, 24, {}, 0));
    if (writer == nullptr) return false;
    os.release(); // the writer owns the stream now

    const int n = (int) latest->kick.size();
    juce::AudioBuffer<float> buf (stereo ? 2 : 1, n);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        buf.copyFrom (ch, 0, latest->kick.data(), n);
    return writer->writeFromAudioSampleBuffer (buf, 0, n);
}

bool CetanuProcessor::writeStemWavs (const juce::File& folder) const
{
    if (latest == nullptr) return false;
    folder.createDirectory();
    bool ok = true;
    int written = 0;
    for (size_t i = 0; i < latest->stems.size(); ++i)
    {
        const auto& s = latest->stems[i];
        if (s.empty()) continue;
        juce::WavAudioFormat wav;
        const auto file = folder.getChildFile ("Cetanu_part" + juce::String ((int) i + 1) + "_"
                                               + kf::roleName (patch.slots[i].role) + ".wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
        if (os == nullptr) { ok = false; continue; }
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (os.get(), latest->sampleRate, 1u, 24, {}, 0));
        if (writer == nullptr) { ok = false; continue; }
        os.release();
        juce::AudioBuffer<float> buf (1, (int) s.size());
        buf.copyFrom (0, 0, s.data(), (int) s.size());
        ok = writer->writeFromAudioSampleBuffer (buf, 0, (int) s.size()) && ok;
        ++written;
    }
    return ok && written > 0;
}

juce::File CetanuProcessor::makeTempDragFile() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Cetanu");
    dir.createDirectory();
    const auto name = juce::String ("Cetanu_") + juce::String (kf::styleName (patch.styleIndex)).replaceCharacter (' ', '_')
                      + "_" + juce::String::toHexString ((int) patch.rollSeed) + ".wav";
    return dir.getChildFile (name);
}

// ------------------------------------------------------------------ audio ---
bool CetanuProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void CetanuProcessor::prepareToPlay (double sr, int)
{
    const bool changed = std::fabs (sr - sampleRate) > 0.5 || latest == nullptr;
    sampleRate = sr;
    if (changed)
    {
        rerender();
        notifyChanged();
    }
    for (auto& v : voices) v = Voice();
    current = nullptr;
}

void CetanuProcessor::startVoice (int note, float velocity)
{
    if (current == nullptr || current->kick.empty()) return;

    for (auto& v : voices) if (v.active) v.releasing = true;

    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.active) { slot = &v; break; }
    if (slot == nullptr)
    {
        slot = &voices[0];
        for (auto& v : voices) if (v.age < slot->age) slot = &v;
    }
    const bool keyTrack = apvts.getRawParameterValue ("keyTrack")->load() > 0.5f;
    const int root = (int) apvts.getRawParameterValue ("root")->load();
    slot->kick = current;
    slot->pos = 0.0;
    slot->ratio = keyTrack ? std::pow (2.0, (note - root) / 12.0) : 1.0;
    slot->gain = juce::jlimit (0.0f, 1.0f, velocity) * 0.9f + 0.1f;
    slot->active = true;
    slot->releasing = false;
    slot->rel = 1.0f;
    slot->age = ++voiceCounter;
}

void CetanuProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();

    {
        const juce::SpinLock::ScopedTryLockType lock (swapLock);
        if (lock.isLocked() && pending != nullptr)
        {
            current = pending;
            pending = nullptr;
        }
    }

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                if (std::fabs ((float) *bpm - hostBpm.load()) > 0.01f)
                {
                    hostBpm = (float) *bpm;
                    if (apvts.getRawParameterValue ("hostSync")->load() > 0.5f)
                        triggerAsyncUpdate();
                }

    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    auto renderVoices = [&] (int start, int count)
    {
        if (count <= 0) return;
        for (auto& v : voices)
        {
            if (! v.active || v.kick == nullptr) continue;
            const auto& data = v.kick->kick;
            const double last = (double) data.size() - 1.0;
            for (int i = 0; i < count; ++i)
            {
                if (v.pos >= last) { v.active = false; break; }
                const int idx = (int) v.pos;
                const float frac = (float) (v.pos - idx);
                const float s = (data[(size_t) idx] * (1.0f - frac) + data[(size_t) idx + 1] * frac) * v.gain * v.rel;
                for (int ch = 0; ch < numCh; ++ch) buffer.addSample (ch, start + i, s);
                v.pos += v.ratio;
                if (v.releasing)
                {
                    v.rel -= 1.0f / 96.0f;
                    if (v.rel <= 0.0f) { v.active = false; break; }
                }
            }
            if (! v.active) v.kick = nullptr; // refs are also held by the message thread
        }
    };

    int pos = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int at = std::clamp (meta.samplePosition, 0, numSamples);
        renderVoices (pos, at - pos);
        pos = at;
        if (msg.isNoteOn()) startVoice (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            for (auto& v : voices) if (v.active) v.releasing = true;
    }
    renderVoices (pos, numSamples - pos);

    {
        const juce::SpinLock::ScopedTryLockType l (auditionLock);
        if (l.isLocked() && auditionData != nullptr)
        {
            const auto& d = auditionData->mono;
            const double ratio = (double) auditionData->rate / std::max (1.0, sampleRate);
            const double last = (double) d.size() - 1.0;
            for (int i = 0; i < numSamples; ++i)
            {
                if (auditionPos >= last) { auditionData = nullptr; break; }
                const int idx = (int) auditionPos;
                const float fr = (float) (auditionPos - idx);
                const float v = (d[(size_t) idx] * (1.0f - fr) + d[(size_t) idx + 1] * fr) * 0.8f;
                for (int ch = 0; ch < numCh; ++ch) buffer.addSample (ch, i, v);
                auditionPos += ratio;
            }
        }
    }

    float pk = 0.0f;
    for (int ch = 0; ch < numCh; ++ch) pk = std::max (pk, buffer.getMagnitude (ch, 0, numSamples));
    outPeak.store (std::max (pk, outPeak.load() * 0.9f));
}

// ------------------------------------------------------------------ state ---
void CetanuProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml == nullptr) return;
    xml->createNewChildElement ("KickPatch")->addTextElement (juce::String (kf::serializePatch (patch)));
    xml->setAttribute ("presetName", currentPresetName);

    // sampler audio travels with the project (16-bit mono), like a per-instance sound memory
    std::vector<std::string> done;
    auto embed = [&] (const std::string& name, const std::shared_ptr<const kf::SampleData>& smp)
    {
        if (smp == nullptr || std::find (done.begin(), done.end(), name) != done.end()) return;
        done.push_back (name);
        std::vector<juce::int16> pcm (smp->mono.size());
        for (size_t i = 0; i < pcm.size(); ++i)
            pcm[i] = (juce::int16) juce::jlimit (-32767, 32767, (int) std::lround (smp->mono[i] * 32767.0f));
        auto* e = xml->createNewChildElement ("Sample");
        e->setAttribute ("name", juce::String (name));
        e->setAttribute ("rate", smp->rate);
        e->addTextElement (juce::Base64::toBase64 (pcm.data(), pcm.size() * sizeof (juce::int16)));
    };
    for (const auto& s : patch.slots)
    {
        embed (s.sampleName, s.sample); // stashed samples of synth-source layers are kept too
        embed (s.wtName, s.wt);
        for (int j = 0; j < s.rack.count; ++j) embed (s.rack.slots[(size_t) j].irName, s.rack.slots[(size_t) j].ir);
    }
    for (int j = 0; j < patch.masterRack.count; ++j) embed (patch.masterRack.slots[(size_t) j].irName, patch.masterRack.slots[(size_t) j].ir);
    for (int sm = 0; sm < 2; ++sm)
        for (int i = 0; i < kSamplerCells; ++i)
            if (samplerCells[(size_t) sm][(size_t) i].isNotEmpty())
                xml->setAttribute ("cell" + juce::String (sm) + "_" + juce::String (i), samplerCells[(size_t) sm][(size_t) i]);
    copyXmlToBinary (*xml, dest);
}

void CetanuProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr) return;

    kf::KickPatch p;
    bool havePatch = false;
    if (auto* pe = xml->getChildByName ("KickPatch"))
        havePatch = kf::deserializePatch (pe->getAllSubText().toStdString(), p);
    xml->removeChildElement (xml->getChildByName ("KickPatch"), true);

    for (auto* e : xml->getChildWithTagNameIterator ("Sample"))
    {
        juce::MemoryOutputStream mo;
        if (! juce::Base64::convertFromBase64 (mo, e->getAllSubText())) continue;
        auto d = std::make_shared<kf::SampleData>();
        d->rate = e->getIntAttribute ("rate", 44100);
        const auto* pcm = static_cast<const juce::int16*> (mo.getData());
        d->mono.resize (mo.getDataSize() / sizeof (juce::int16));
        for (size_t i = 0; i < d->mono.size(); ++i) d->mono[i] = (float) pcm[i] / 32767.0f;
        sampleCache[e->getStringAttribute ("name").toStdString()] = d;
    }
    while (auto* e = xml->getChildByName ("Sample")) xml->removeChildElement (e, true);

    currentPresetName = xml->getStringAttribute ("presetName", "Init");
    for (int sm = 0; sm < 2; ++sm)
        for (int i = 0; i < kSamplerCells; ++i)
            samplerCells[(size_t) sm][(size_t) i] = xml->getStringAttribute ("cell" + juce::String (sm) + "_" + juce::String (i));

    {
        const juce::ScopedValueSetter<bool> guard (applyingToParams, true);
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }
    if (havePatch) { lastMissing = resolveSamples (p); patch = p; }
    undoStack.clear(); redoStack.clear();
    pushPatchToParams();
    rerender();
    notifyChanged();
}

juce::AudioProcessorEditor* CetanuProcessor::createEditor()
{
    return new CetanuEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CetanuProcessor();
}
