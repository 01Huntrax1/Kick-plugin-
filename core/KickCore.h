// Cetanu core: JUCE-free kick synthesis, layering, alignment and FX.
// Everything in here is deterministic for a given patch + sample rate, which
// keeps it testable from the command line and reusable outside the plugin.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kf
{
constexpr int kMaxSlots = 12;
constexpr int kDefaultSlots = 6;
constexpr int kEqBands = 4;

// ---------------------------------------------------------------- random ---
struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed = 1) : s (seed ? seed : 0x9E3779B97F4A7C15ull) {}
    uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    float uni() { return (float) ((next() >> 11) * (1.0 / 9007199254740992.0)); }
    float range (float a, float b) { return a + (b - a) * uni(); }
    int irange (int a, int b) { return a + (int) (next() % (uint64_t) (b - a + 1)); }
    bool chance (float p) { return uni() < p; }
    float bipolar() { return uni() * 2.0f - 1.0f; }
};

// ----------------------------------------------------------------- slots ---
enum class Role : int { Punch = 0, Crunch, Rumble, Transient, Tail, Count };
enum class FadeCurve : int { Linear = 0, Curve, SCurve, Fast, Slow, Count };

const char* roleName (Role r);
const char* fadeCurveName (FadeCurve c);

// Mono audio used by sampler layers (decoded from the Sound Vault).
struct SampleData
{
    std::vector<float> mono;
    int rate = 44100;
};

// ------------------------------------------------------------- MSEG ------
// Multi-stage envelope (like njohrr's modulation MSEG): up to 8 nodes, each with a time (ms from the start of the layer),
// a level (0..1) and the curve of the segment before it (-1..1, shape x^exp(curve*2.5)). Before the first node the level of
// the first node holds, after the last node the level of the last node holds.
constexpr int kMsegNodes = 8;
constexpr float kMsegPitchRangeSemis = 24.0f;      // pitch MSEG: level 0.5 = no change, 0 / 1 = -24 / +24 semitones
struct MsegNode { float timeMs = 0.0f; float level = 1.0f; float curve = 0.0f; };
struct Mseg
{
    bool on = false;
    int count = 0;
    std::array<MsegNode, kMsegNodes> n;
    float eval (float tMs) const;
    void sort();                                    // keeps the nodes in time order
};

// ------------------------------------------------------- modulation ------
// Every layer owns 10 node envelopes (up to 16 nodes, like the MSEG, optionally looping). An envelope is assigned to a knob of the
// layer's effects (FxSlot::mods) or to a synth parameter (ModBank::synth) with an amount from -1 to +1: the value of the knob becomes
// knob + amount * envelope(t), t = time since the start of the layer.
constexpr int kModEnvs = 10;
constexpr int kModNodes = 16;
constexpr int kMaxModAssign = 24;                    // per effect slot and for the synth
constexpr int kModParamMix = 6, kModParamTrim = 7;   // effect targets: 0..5 knobs, then MIX and TRIM
// What a synth layer is built from. Classic is the original sine kick; the others are complete kick models that use the same ten
// knobs in their own way (START / END FREQ and SWEEP shape the pitch fall, ATTACK / DECAY the amplitude, DRIVE the saturation, NOISE
// the click or beater, NOISE COLOR its brightness, HARMONIC the character of the body, e.g. the clip or the triangle mix).
enum class SynthSource : int { Classic = 0, Wavetable, K808, K909, K707, K606, Punch, Hardstyle, TrapSub, Acoustic, Gabber, Count };
const char* synthSourceName (SynthSource);
constexpr int kNumSynthSources = (int) SynthSource::Count;

enum SynthTarget : int { SynPitch = 0, SynDrive, SynNoise, SynColor, SynHarmonic, SynLevel, SynWtPos, SynWarp1, SynWarp2, SynWarp3, SynCount };
const char* synthTargetName (int t);
struct ModEnv
{
    int count = 2;
    bool loop = false;                               // repeats after its last node
    std::array<MsegNode, kModNodes> n;
    ModEnv() { n[0] = { 0.0f, 1.0f, 0.0f }; n[1] = { 300.0f, 0.0f, 0.0f }; }
    float eval (float tMs) const;                    // 0..1
    void sort();
    bool isDefault() const;
};
struct ModAssign { int src = 0; int param = 0; float amount = 0.5f; };
struct ModBank
{
    std::array<ModEnv, kModEnvs> env;
    std::vector<ModAssign> synth;                    // targets: SynthTarget
    bool enabled = true;                             // false: every envelope is ignored when rendering (fast, static sound); the assignments stay
    int quality = 1;                                 // effect modulation: 0 draft (4 renders), 1 normal (12), 2 fine (24) per modulated effect
    bool uses (int src) const;                       // not only synth: the effect slots are asked by the caller
    float amountFor (int target) const;              // sum of the amounts assigned to a synth target (for the knob rings)
};
bool modAssign (std::vector<ModAssign>& list, int src, int param, float amount);   // adds or replaces; false when the list is full
void modRemove (std::vector<ModAssign>& list, int src, int param);

// Factory synth sounds: the layers of the style patches, sorted by role (Punch, Crunch, Rumble, Transient, Tail)
// ------------------------------------------------------------- layer FX ---
// Every layer owns a rack of effects (processed in order, before the layer is levelled).
constexpr int kRackSlots = 16;
constexpr int kFxParams = 6;
enum class FxType : int
{
    Distortion = 0, BitCrush, Filter, Eq, Transient, Compressor, Comb, Clipper,
    Delay, Chorus, Flanger, Phaser, Tremolo, Reverb, Saturator, Waveshaper, Unison, Plasma,
    Granular, Warp, Filterbank, Console, Convolution, CloudSeed, Waveguide, Spectral,
    Equalizer, Filters, TransientShaper, CurveShaper, Finisher, Multiband, FilterTable,
    Count
};

struct FxTypeInfo
{
    const char* name;
    const char* category;
    int numParams;
    const char* paramNames[kFxParams];
    int numModes;
    const char* modeNames[48];
};
const FxTypeInfo& fxTypeInfo (FxType t);
std::string fxParamText (FxType t, int mode, int param, float normalised);   // e.g. "12.0 dB"

struct FxSlot
{
    FxType type = FxType::Distortion;
    bool on = true;
    int mode = 0;
    std::array<float, kFxParams> p { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };   // all 0..1
    float mix = 1.0f;       // 0..1 dry/wet
    float trimDb = 0.0f;    // -24..+12 on the wet signal
    std::vector<ModAssign> mods;   // envelopes of the layer that move the knobs of this effect
    std::vector<float> data; // extra payload of some effects (Equalizer bands, Curve Shaper table, Multiband band settings, Finisher switches)
    std::string irName;     // Convolution, mode User IR: the impulse response (a Sound Vault file); only the name is serialised
    std::shared_ptr<const SampleData> ir;
};
FxSlot makeFxSlot (FxType t);

struct Rack
{
    std::array<FxSlot, kRackSlots> slots;
    int count = 0;          // slots[0..count) are in use
    bool add (FxType t) { if (count >= kRackSlots) return false; slots[(size_t) count++] = makeFxSlot (t); return true; }
    void remove (int i);
    void move (int i, int delta);
};
// Processes a buffer in place through the rack.
// With a bank, the envelopes assigned to the effects move their knobs over time.
void processRack (const Rack& rack, std::vector<float>& buf, double sampleRate, const ModBank* bank = nullptr);
void randomizeRack (Rack& rack, uint32_t seed);

struct SlotParams
{
    bool active = false;
    Role role = Role::Punch;
    uint32_t seed = 1;          // noise seed, so a slot always renders identically

    // Sampler layer: when isSample, `sample` replaces the synthesis below.
    // Only the name is serialised; the host resolves the audio via the vault.
    bool isSample = false;
    std::string sampleName;
    std::shared_ptr<const SampleData> sample;
    float sampleStart = 0.0f;   // trim markers, fractions of the file (0..1)
    float sampleEnd = 1.0f;

    Rack rack;                  // this layer's effects
    Mseg ampMseg, pitchMseg;    // sample layers: amplitude and pitch over time
    ModBank mod;                // the layer's modulation envelopes and what they move

    // Synthesis shape (set by the randomizer / styles)
    SynthSource source = SynthSource::Classic;

    // Wavetable source: the table (a mono file with the frames one after the other, from the vault or edited here), how it is read and warped
    std::string wtName;
    std::shared_ptr<const SampleData> wt;
    int wtFrameSize = 3;                      // index into kWtFrameSizes: how the file is cut into frames
    float wtPos = 0.0f;                       // 0 .. 1 over the frames
    float wtTone = 1.0f;
    int wtMorph = 0;                          // 0 fade, 1 smooth, 2 stepped
    int wtMode[3] = { 0, 0, 0 };              // warp modes (kWtWarpModes)
    float wtAmt[3] = { 0.5f, 0.5f, 0.5f };    // warp amounts
    int wtUni = 1;
    float wtDetune = 0.25f, wtBlend = 0.5f;
    float f0 = 220.0f;          // start frequency (Hz)
    float f1 = 50.0f;           // end frequency (Hz)
    float sweepMs = 40.0f;      // pitch-sweep time constant
    float attackMs = 1.0f;
    float decayMs = 200.0f;     // amplitude decay time constant
    float drive = 1.0f;         // waveshaper drive inside the layer
    float noise = 0.0f;         // 0..1 noise mix
    float noiseColor = 0.5f;    // 0 = dark, 1 = bright
    float harmonic = 0.0f;      // 2nd harmonic amount
    float startPhase = 0.25f;   // oscillator start phase (0..1)

    // User controls, per slot
    float volumeDb = 0.0f;      // -60 .. +10
    float pitchSemis = 0.0f;    // -24 .. +24, does not change length
    float stretch = 1.0f;       // 0.25 .. 8
    float fadeInMs = 0.0f;
    float fadeOutMs = 0.0f;
    FadeCurve fadeCurve = FadeCurve::Linear;
    bool lock = false;
    bool mute = false;
    bool solo = false;
    bool flip = false;          // polarity flip (set by phase align or by hand)
    float offsetMs = 0.0f;      // timing offset (set by align or by hand)
    bool manualOffset = false;  // user-moved parts are never touched by align
};

// Typical settings of a source model (the ten synth knobs and the source itself); the rest of the layer stays as it is
void applySourceDefaults (SlotParams&, SynthSource);

struct SynthSound { std::string category, name; SlotParams params; };
const std::vector<SynthSound>& factorySynthSounds();   // built once, deterministic

// -------------------------------------------------------------------- FX ---
enum class DistMode : int { Soft = 0, Hard, Fold, Rectify, Asym, Crush, Count };
const char* distModeName (DistMode m);

struct EqBand
{
    enum Type : int { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch };
    bool on = false;
    int type = Bell;
    float freq = 100.0f;
    float gainDb = 0.0f;
    float q = 0.9f;
};

struct FxParams
{
    bool lock = false;                         // keep the chain through randomisation

    bool distOn = true;
    DistMode distMode = DistMode::Soft;
    float distDriveDb = 6.0f;                  // 0 .. 40
    float distMix = 1.0f;

    bool eqOn = true;
    std::array<EqBand, kEqBands> eq;

    bool shaperOn = false;                     // one-beat volume envelope
    float shaperAmount = 0.0f;                 // 0..1 decay across the beat
    float shaperCurve = 1.0f;                  // exponent

    bool transOn = false;
    float transAmount = 0.0f;                  // -1 .. +1 (duck .. boost attack)

    bool finalOn = true;
    float bassBoostDb = 0.0f;                  // low-shelf at 70 Hz
    float clipCeilingDb = -0.3f;               // hard ceiling of the clipper
    float clipDriveDb = 0.0f;                  // pushes the signal into the clipper

    FxParams()
    {
        eq[0] = { true, EqBand::LowCut, 28.0f, 0.0f, 0.7f };
        eq[1] = { false, EqBand::Bell, 120.0f, 0.0f, 0.9f };
        eq[2] = { false, EqBand::Bell, 1200.0f, 0.0f, 0.9f };
        eq[3] = { false, EqBand::HighShelf, 6000.0f, 0.0f, 0.7f };
    }
};

// ----------------------------------------------------------------- patch ---
struct KickPatch
{
    std::array<SlotParams, kMaxSlots> slots;
    FxParams fx;
    Rack masterRack;           // extra effects on the whole kick, after the master chain

    int styleIndex = 0;        // index into styleNames(); last entry is Free Build
    uint32_t rollSeed = 1;
    float bpm = 150.0f;
    bool cutAtBeat = true;     // false: let samples ring out
    float lengthMs = 0.0f;     // 0 = automatic (one beat, or ring out); otherwise the kick is cut to exactly this length
    bool autoGain = true;
    float outGainDb = 0.0f;

    bool alignOn = true;
    int alignBlend = 1;        // 0 gentle, 1 normal, 2 tight
    bool phaseAlignOn = true;
    bool stretchCrunch = true; // refill a beat that would empty early
};

// ---------------------------------------------------------------- styles ---
int styleCount();
const char* styleName (int index);
int freeBuildIndex();
// Fresh patch that opens on a style's starting preset.
KickPatch makeStylePatch (int styleIndex, uint32_t seed);

// Roll new kick within the style's rules. Locked slots / locked FX stay.
// chaos in [0,1] adds pitch/stretch/FX variations on top.
void randomize (KickPatch& patch, uint32_t seed, float chaos = 0.0f);
// Re-roll one slot's synthesis, keeping its volume (and lock state). Sampler slots are left alone.
void randomizeSlot (KickPatch& patch, int slot, uint32_t seed);
// Re-roll only the FX chain.
void randomizeFx (KickPatch& patch, uint32_t seed, float amount = 1.0f);

// --------------------------------------------------------------- render ----
struct RenderStats
{
    float peak = 0.0f;
    float gainAppliedDb = 0.0f;
    int clippedSamples = 0;
    int lengthSamples = 0;
};

// Synthesises a single slot at its current user settings (no mute/solo logic,
// no offset). Peak-normalised to 1.0 before the slot volume is applied.
std::vector<float> renderSlot (const SlotParams& slot, double sampleRate);

// Renders the full kick (layers + align + FX + auto-gain). Mono.
std::vector<float> renderKick (const KickPatch& patch, double sampleRate,
                               RenderStats* stats = nullptr);

// The signal that enters effect `fxIndex` of a rack (layer -1 = the master rack): for the graphs of the effect pages.
// What an effect does, measured by running test signals through it (for the displays of the effect pages)
enum ProbeKind { ProbeTransfer = 1, ProbeLevel = 2, ProbeImpulse = 4, ProbeResponse = 8 };
struct FxProbe
{
    std::vector<float> transfer;    // 65 values: output for an input that goes from -1 to +1
    std::vector<float> level;       // 16 values: output level (dB) for input levels from -60 to 0 dB in 4 dB steps
    std::vector<float> impulse;     // the answer to a click (32768 samples)
    std::vector<float> response;    // 120 values: gain in dB from 20 Hz to 20 kHz (noise in, noise out)
};
FxProbe probeEffect (const FxSlot& slot, double sampleRate, int what);
std::vector<float> rackInput (const KickPatch& patch, int layer, int fxIndex, double sampleRate);

// Each slot rendered on its own (post offset, pre FX), for stem export / display.
std::vector<std::vector<float>> renderStems (const KickPatch& patch, double sampleRate);

// Applies only the FX chain to a buffer in place (used for stems and tests).
void processFx (const FxParams& fx, std::vector<float>& buf, double sampleRate, double bpm,
                RenderStats* stats = nullptr);

// ---------------------------------------------------------------- patch io --
std::string serializePatch (const KickPatch& patch);
bool deserializePatch (const std::string& text, KickPatch& patch);

// Time-stretch without changing pitch (WSOLA) and pitch-preserving helpers, exposed for tests.
std::vector<float> timeStretch (const std::vector<float>& in, double factor, double sampleRate);
std::vector<float> resample (const std::vector<float>& in, double step); // step 1 = unchanged, 2 = octave up

// Minimal 24-bit PCM mono/stereo WAV writer (used by the CLI + tests).
bool writeWav24 (const std::string& path, const std::vector<float>& mono, int sampleRate);

} // namespace kf
