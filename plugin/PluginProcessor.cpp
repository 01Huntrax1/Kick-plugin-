#include "PluginProcessor.h"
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

juce::AudioProcessorValueTreeState::ParameterLayout KickForgeProcessor::createLayout()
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

KickForgeProcessor::KickForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KICKFORGE", createLayout()),
      keyboardState()
{
    for (auto& v : paramValue) v = 0.0f;
    for (auto& d : paramDirty) d = false;

    auto bind = [this] (const char* id, std::function<void (kf::KickPatch&, float)> set,
                        std::function<float (const kf::KickPatch&)> get)
    {
        bindings.push_back ({ id, std::move (set), std::move (get) });
    };
    bind ("out",       [] (auto& p, float v) { p.outGainDb = v; },            [] (auto& p) { return p.outGainDb; });
    bind ("bpm",       [] (auto& p, float v) { p.bpm = v; },                  [] (auto& p) { return p.bpm; });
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

    patch = kf::makeStylePatch (1, seedCounter);
    seedCounter = 2;
    pushPatchToParams();
}

KickForgeProcessor::~KickForgeProcessor()
{
    cancelPendingUpdate();
    for (auto& b : bindings) apvts.removeParameterListener (b.id, this);
    apvts.removeParameterListener ("hostSync", this);
}

// ---------------------------------------------------------------- params ----
void KickForgeProcessor::parameterChanged (const juce::String& id, float newValue)
{
    if (applyingToParams) return;
    if (id == "hostSync") { triggerAsyncUpdate(); return; }
    for (size_t i = 0; i < bindings.size(); ++i)
        if (bindings[i].id == id)
        {
            paramValue[i] = newValue;
            paramDirty[i] = true;
            triggerAsyncUpdate();
            return;
        }
}

void KickForgeProcessor::pushPatchToParams()
{
    const juce::ScopedValueSetter<bool> guard (applyingToParams, true);
    for (auto& b : bindings)
        if (auto* p = apvts.getParameter (b.id))
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                rp->setValueNotifyingHost (rp->convertTo0to1 (b.get (patch)));
}

void KickForgeProcessor::handleAsyncUpdate()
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
    if (changed)
    {
        rerender();
        notifyChanged();
    }
}

// ------------------------------------------------------------- patch edits --
void KickForgeProcessor::checkpoint()
{
    undoStack.push_back (kf::serializePatch (patch));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void KickForgeProcessor::edit (const std::function<void (kf::KickPatch&)>& fn, bool undoable)
{
    if (undoable) checkpoint();
    fn (patch);
    pushPatchToParams();
    rerender();
    notifyChanged();
}

void KickForgeProcessor::randomizeAll()
{
    const float chaos = apvts.getRawParameterValue ("chaos")->load();
    edit ([&] (kf::KickPatch& p) { kf::randomize (p, seedCounter++ * 2654435761u + 12345u, chaos); });
}

void KickForgeProcessor::randomizeSlot (int slot)
{
    edit ([&] (kf::KickPatch& p) { kf::randomizeSlot (p, slot, seedCounter++ * 2246822519u + 7u); });
}

void KickForgeProcessor::randomizeFxOnly()
{
    edit ([&] (kf::KickPatch& p) { kf::randomizeFx (p, seedCounter++ * 3266489917u + 3u, 0.7f); });
}

void KickForgeProcessor::setStyle (int styleIndex, bool loadStartingPreset)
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

void KickForgeProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (kf::serializePatch (patch));
    kf::KickPatch p;
    if (kf::deserializePatch (undoStack.back(), p)) patch = p;
    undoStack.pop_back();
    pushPatchToParams(); rerender(); notifyChanged();
}

void KickForgeProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (kf::serializePatch (patch));
    kf::KickPatch p;
    if (kf::deserializePatch (redoStack.back(), p)) patch = p;
    redoStack.pop_back();
    pushPatchToParams(); rerender(); notifyChanged();
}

void KickForgeProcessor::notifyChanged()
{
    if (onPatchChanged) onPatchChanged();
}

// ---------------------------------------------------------------- presets ---
juce::File KickForgeProcessor::getPresetFolder() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("KickForge").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

juce::StringArray KickForgeProcessor::listUserPresets() const
{
    juce::StringArray names;
    for (auto& f : getPresetFolder().findChildFiles (juce::File::findFiles, false, "*.kfpreset"))
        names.add (f.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

bool KickForgeProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    return getPresetFolder().getChildFile (clean + ".kfpreset").replaceWithText (kf::serializePatch (patch));
}

bool KickForgeProcessor::loadUserPreset (const juce::String& name)
{
    const auto f = getPresetFolder().getChildFile (name + ".kfpreset");
    if (! f.existsAsFile()) return false;
    kf::KickPatch p;
    if (! kf::deserializePatch (f.loadFileAsString().toStdString(), p)) return false;
    edit ([&] (kf::KickPatch& dst) { dst = p; });
    return true;
}

// -------------------------------------------------------------- rendering ---
void KickForgeProcessor::rerender()
{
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

bool KickForgeProcessor::writeKickWav (const juce::File& file, bool stereo) const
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

bool KickForgeProcessor::writeStemWavs (const juce::File& folder) const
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
        const auto file = folder.getChildFile ("KickForge_part" + juce::String ((int) i + 1) + "_"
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

juce::File KickForgeProcessor::makeTempDragFile() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KickForge");
    dir.createDirectory();
    const auto name = juce::String ("KickForge_") + juce::String (kf::styleName (patch.styleIndex)).replaceCharacter (' ', '_')
                      + "_" + juce::String::toHexString ((int) patch.rollSeed) + ".wav";
    return dir.getChildFile (name);
}

// ------------------------------------------------------------------ audio ---
bool KickForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void KickForgeProcessor::prepareToPlay (double sr, int)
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

void KickForgeProcessor::startVoice (int note, float velocity)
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

void KickForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
}

// ------------------------------------------------------------------ state ---
void KickForgeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml == nullptr) return;
    xml->createNewChildElement ("KickPatch")->addTextElement (juce::String (kf::serializePatch (patch)));
    copyXmlToBinary (*xml, dest);
}

void KickForgeProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr) return;

    kf::KickPatch p;
    bool havePatch = false;
    if (auto* pe = xml->getChildByName ("KickPatch"))
        havePatch = kf::deserializePatch (pe->getAllSubText().toStdString(), p);
    xml->removeChildElement (xml->getChildByName ("KickPatch"), true);

    {
        const juce::ScopedValueSetter<bool> guard (applyingToParams, true);
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }
    if (havePatch) patch = p;
    undoStack.clear(); redoStack.clear();
    pushPatchToParams();
    rerender();
    notifyChanged();
}

juce::AudioProcessorEditor* KickForgeProcessor::createEditor()
{
    return new KickForgeEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KickForgeProcessor();
}
