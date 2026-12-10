// Cetanu: the extra layer effects (delay, modulation, reverbs, saturators, granular, spectral, ...).
// Internal to the core: KickRack.cpp forwards every effect type after Clipper to this file.
#pragma once
#include "KickCore.h"

namespace kf
{
namespace fxextra
{
constexpr int kFirst = (int) FxType::Delay;                 // first extra type
constexpr int kCount = (int) FxType::Count - kFirst;

// ---- layout of FxSlot::data of the effects that need more than six knobs
// Equalizer (after a parametric EQ with 24 bands): per band on, type, freq (Hz), gain (dB), q, harmonics, falloff (0..1), harmonic set (0 all, 1 odd, 2 even).
// Slot parameters: OUT (dB), GAIN scale (0..2), FREQ shift (octaves), Q scale.
constexpr int kEqBands = 24, kEqStride = 8, kEqTypes = 25;
enum EqType { EqBell = 0, EqLowShelf, EqHighShelf, EqLowCut12, EqLowCut24, EqHighCut12, EqHighCut24, EqBandPass, EqNotch, EqTilt, EqAllPass,
              EqCombFf, EqCombFb, EqLowCut48, EqHighCut48, EqLowCut6, EqHighCut6, EqLowShelf6, EqHighShelf6, EqLowShelf24, EqHighShelf24,
              EqNotch24, EqBandPass24, EqBandPassFlat, EqFormant };
const char* eqTypeName (int type);
bool eqHasGain (int type);          // the gain of the band does something
bool eqHasHarmonics (int type);     // bell, band pass and notch can add harmonics
bool eqIsComb (int type);
struct EqScale { double out = 1.0, gain = 1.0, shift = 1.0, q = 1.0; };
EqScale eqScale (const FxSlot& s);                                                                  // from the four slot parameters
constexpr int kEqPresets = 9;
const char* eqPresetName (int index);
void eqPreset (int index, std::vector<float>& data);                                                // fills the band table
void eqSetBand (std::vector<float>& data, int band, int type, float hz, float db, float q, int harm = 0, float fall = 0.5f, int hset = 0);
void eqUpgrade (FxSlot& s);                                                                         // Equalizer of the first version (8 bands) -> 24 band layout
constexpr int kCurvePoints = 64;                // Curve Shaper: the gain curve over the whole kick (0..1, 0.5 = unchanged)
constexpr int kCurvePresets = 8;
constexpr int kMbData = 10;                     // Multiband: gain L/M/H (dB), up L/M/H, down L/M/H (0..1), linear phase
                                                // Finisher: data[0] = boost bass on, data[1] = clip on; Filters: data[0] = inverted polarity

const FxTypeInfo& info (FxType t);

// Filters: 46 filter models (after the synth filters of njohrr, GPLv3), the mode is the model
constexpr int kFilterModes = 46;
const char* filterGroupAt (int mode);          // heading of the group that starts at this mode, nullptr otherwise
void filtersUpgrade (FxSlot& s);               // Filters of the first version (6 modes with a slope knob) -> the 46 models
float eqResponseDb (const FxSlot& s, float hz, double sampleRate);                                      // magnitude of all enabled bands
std::vector<float> eqResponseCurve (const FxSlot& s, int points, double sampleRate, int onlyBand = -1);   // log spaced 20 Hz .. 20 kHz, in dB
std::vector<float> filtersResponseDb (const FxSlot& s, int points, double sampleRate);            // log spaced 20 Hz .. 20 kHz
std::vector<float> spectrumAbsDb (const std::vector<float>& buf, double sampleRate, int points);   // like spectrumDb, but not normalised (power in dB)
std::vector<float> spectrumDb (const std::vector<float>& buf, double sampleRate, int points);     // log spaced 20 Hz .. 20 kHz, 0 dB = loudest
// Curve Shaper as points: FxSlot::data = 64 baked values, then [count, (x, y, bend) * count]. The bend of a point shapes the line to
// the next point (0 straight, > 0 starts slow, < 0 starts fast). Data without the point block (presets, old patches) is fitted.
constexpr int kCurveMaxNodes = 24;
struct CurveNode { float x = 0.0f, y = 0.5f, t = 0.0f; };
bool curveHasNodes (const std::vector<float>& data);
std::vector<CurveNode> curveNodes (const std::vector<float>& data);                 // the points of a slot (fitted when it has none)
std::vector<CurveNode> curveFit (const std::vector<float>& table);                  // points that follow a 64 value table
float curveNodesAt (const std::vector<CurveNode>& nodes, float x01);
void curveBake (std::vector<CurveNode> nodes, std::vector<float>& data);            // sorts / clamps the points, writes table and block
float curveAt (const std::vector<float>& table, float x01);                                       // smooth (Catmull-Rom) value 0..1 at a position over the kick
void curvePreset (int index, std::vector<float>& table);                                           // 64 points
const char* curvePresetName (int index);
// Filter Table (after njohrr / Kilohearts): a frame of a table is the frequency response, applied by an FFT filter (zero phase).
// FxSlot::data = [frames (1..32), frames * 256 values -1..1]; empty = the 16 built-in frames. A value v is the gain along 'range' octaves
// around the cutoff (Linear: (v+1)/2, dB: -60 dB at -1 .. 0 dB at +1). Params: CUTOFF, RESO, FRAME, RANGE, TILT, GAIN.
constexpr int kFtPoints = 256, kFtMaxFrames = 32, kFtBuiltin = 16;
constexpr float kFtSpectrumRange = 9.0f;                      // octaves a spectrum loaded from a wavetable covers (harmonic 24 = cutoff)
int ftFrameCount (const std::vector<float>& data);            // frames of the table of a slot (16 for the built-in table)
std::vector<float> ftTable (const std::vector<float>& data);  // all frames, frames * 256 values (built-in when data is empty)
std::vector<float> ftBuiltinTable();
// a wavetable (mono, frames of frameLen samples) read as spectra, frame by frame: harmonic magnitudes along the log axis (Filter Table compatible)
std::vector<float> ftFromSpectrum (const std::vector<float>& mono, int frameLen, int maxFrames = kFtMaxFrames);
// a file read as plain curves: cut into frames of frameLen samples, each resampled to 256 points
std::vector<float> ftFromCurves (const std::vector<float>& mono, int frameLen, int maxFrames = kFtMaxFrames);
std::vector<float> ftToAudio (const std::vector<float>& table);   // frames * 256 -> frames of 2048 samples (stretched), for a wav file in the vault
void ftPack (std::vector<float>& data, const std::vector<float>& table);   // writes [frames, values] (rounded to 1/1000)
float ftGainAt (const std::vector<float>& table, int frames, int law, float pos, float x01);   // linear or dB gain of the table at a position (0..1) and along the axis (0..1)
std::string paramText (FxType t, int mode, int param, float normalised);
void setDefaults (FxSlot& s);
// Impulse response of one of the generated Convolution rooms (mode 0..7), peak normalised. Also used for the factory impulses.
std::vector<float> generateIr (int mode, float size, float decay, float damp, float diffuse, double sampleRate);
void run (const FxSlot& s, std::vector<float>& buf, double sampleRate);
} // namespace fxextra
} // namespace kf
