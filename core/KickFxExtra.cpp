// Cetanu: extra layer effects. All of them work on a mono buffer, are deterministic and
// keep their tails inside the buffer length. Parameters are normalised (0..1) and mapped
// through one table per effect, so the DSP and the value text always agree.
#include "KickFxExtra.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>

namespace kf
{
namespace fxextra
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float db2lin (float db) { return std::pow (10.0f, db / 20.0f); }

// --------------------------------------------------------- parameter specs -
struct PS { const char* name; char kind; float a, b; const char* unit; float def; };
// kinds: l = linear a..b (unit), h = log a..b (Hz), m = log a..b (ms), p = 0..100 %, f = 0..a*100 %, d = linear dB a..b

struct XType
{
    const char* name;
    const char* category;
    int n;
    PS p[kFxParams];
    int nm;
    const char* modes[48];
    float mix;
};

const XType kX[kCount] =
{
    { "Delay", "Delay / Reverb", 6,
      { { "TIME", 'm', 10, 1000, "", 0.787f }, { "FEEDBACK", 'f', 0.95f, 0, "", 0.37f }, { "DAMP", 'h', 500, 18000, "", 1.0f },
        { "PING-PONG", 'p', 0, 0, "", 0.0f }, { "MOD", 'p', 0, 0, "", 0.0f }, { "LOW CUT", 'h', 20, 1000, "", 0.0f } },
      6, { "Digital", "Tape", "Dual", "Ducking", "Reverse", "Multi-tap" }, 0.35f },
    { "Chorus", "Modulation", 4,
      { { "RATE", 'h', 0.05f, 5, "", 0.602f }, { "DEPTH", 'p', 0, 0, "", 0.5f }, { "FEEDBACK", 'f', 0.9f, 0, "", 0.0f },
        { "WIDTH", 'f', 2.0f, 0, "", 0.5f }, {}, {} },
      5, { "Classic", "Dimension", "Vibrato", "Ensemble", "Wide" }, 0.5f },
    { "Flanger", "Modulation", 4,
      { { "RATE", 'h', 0.05f, 5, "", 0.389f }, { "DEPTH", 'p', 0, 0, "", 0.6f }, { "FEEDBACK", 'f', 0.95f, 0, "", 0.53f },
        { "WIDTH", 'f', 2.0f, 0, "", 0.5f }, {}, {} },
      4, { "Positive", "Negative", "Through-Zero", "Stereo" }, 0.5f },
    { "Phaser", "Modulation", 4,
      { { "RATE", 'h', 0.05f, 8, "", 0.41f }, { "DEPTH", 'p', 0, 0, "", 0.5f }, { "FEEDBACK", 'f', 0.9f, 0, "", 0.55f },
        { "WIDTH", 'f', 2.0f, 0, "", 0.5f }, {}, {} },
      8, { "2 Stages", "4 Stages", "6 Stages", "8 Stages", "10 Stages", "12 Stages", "Inverted 4", "Inverted 8" }, 0.5f },
    { "Tremolo", "Modulation", 5,
      { { "RATE", 'h', 0.1f, 20, "", 0.738f }, { "DEPTH", 'p', 0, 0, "", 0.7f }, { "PHASE", 'p', 0, 0, "", 0.0f },
        { "SMOOTH", 'm', 0.3f, 40, "", 0.3f }, { "SWING", 'f', 0.5f, 0, "", 0.0f }, {} },
      9, { "Sin", "Tri", "Sqr", "Saw Dn", "Saw Up", "Trance Gate", "Auto-Pan", "Random S&H", "Smooth Random" }, 1.0f },
    { "Reverb", "Delay / Reverb", 5,
      { { "SIZE", 'p', 0, 0, "", 0.5f }, { "DAMP", 'p', 0, 0, "", 0.5f }, { "DIFFUSE", 'p', 0, 0, "", 1.0f },
        { "LOW CUT", 'h', 20, 800, "", 0.0f }, { "HIGH CUT", 'h', 1500, 20000, "", 1.0f }, {} },
      9, { "Hall", "Room", "Plate", "Cathedral", "Chamber", "Ambience", "Dark", "Bright", "Infinite" }, 0.3f },
    { "Saturator", "Distortion", 6,
      { { "DRIVE", 'l', 0, 36, "dB", 0.3f }, { "TONE", 'l', -100, 100, "%", 0.5f }, { "BIAS", 'l', -100, 100, "%", 0.5f },
        { "OUTPUT", 'd', -12, 12, "", 0.5f }, { "LOW CUT", 'h', 10, 800, "", 0.0f }, { "SAG", 'p', 0, 0, "", 0.0f } },
      12, { "Tube", "Tape", "Transformer", "Diode", "Fuzz", "Soft Clip", "Hard Clip", "Rectifier", "Sine Fold", "Rational", "Exciter", "Arctan" }, 1.0f },
    { "Waveshaper", "Distortion", 5,
      { { "DRIVE", 'l', 0, 30, "dB", 0.3f }, { "BIAS", 'l', -100, 100, "%", 0.5f }, { "OUTPUT", 'd', -12, 12, "", 0.5f },
        { "TONE", 'h', 500, 20000, "", 1.0f }, { "LOW CUT", 'h', 10, 800, "", 0.0f }, {} },
      3, { "Curve", "Mirror", "Rectified" }, 1.0f },
    { "Unison", "Modulation", 6,
      { { "VOICES", 'l', 2, 8, "", 0.5f }, { "DETUNE", 'l', 0, 100, "ct", 0.25f }, { "BLEND", 'p', 0, 0, "", 0.7f },
        { "DRIFT", 'l', 0, 12, "ct", 0.2f }, { "WINDOW", 'l', 10, 60, "ms", 0.5f }, { "TONE", 'h', 800, 20000, "", 1.0f } },
      4, { "Classic", "Super", "Hyper", "Octaves" }, 0.5f },
    { "Plasma", "Distortion", 5,
      { { "DRIVE", 'l', 0, 40, "dB", 0.4f }, { "ASYM", 'l', -100, 100, "%", 0.5f }, { "GIRTH", 'p', 0, 0, "", 0.0f },
        { "FREQ", 'h', 20, 20000, "", 1.0f }, { "RESO", 'p', 0, 0, "", 0.0f }, {} },
      12, { "Soft", "Hard", "Fold", "Half", "Fuzz", "Diode", "Arctan", "Rational", "Soft Exp", "Ripple", "Tri Fold", "Cubic" }, 1.0f },
    { "Granular", "Creative", 6,
      { { "POSITION", 'p', 0, 0, "", 0.3f }, { "SIZE", 'm', 20, 600, "", 0.592f }, { "PITCH", 'l', -24, 24, "st", 0.5f },
        { "DENSITY", 'p', 0, 0, "", 0.5f }, { "TEXTURE", 'p', 0, 0, "", 0.5f }, { "FEEDBACK", 'p', 0, 0, "", 0.0f } },
      4, { "Granular", "Freeze", "Pitch Shifter", "Looping Delay" }, 0.5f },
    { "Warp", "Creative", 5,
      { { "AMOUNT", 'p', 0, 0, "", 0.5f }, { "PITCH", 'h', 20, 4000, "", 0.4526f }, { "SHAPE", 'p', 0, 0, "", 0.0f },
        { "DRIVE", 'd', -12, 12, "", 0.5f }, { "RELEASE", 'p', 0, 0, "", 0.3f }, {} },
      4, { "Analog RM", "Digital RM", "Vocoder", "Freq Shift" }, 1.0f },
    { "Filterbank", "Filter / EQ", 6,
      { { "FREQ", 'h', 20, 20000, "", 0.5f }, { "RESO", 'p', 0, 0, "", 0.4f }, { "RESPONSE", 'p', 0, 0, "", 0.5f },
        { "ANTI-MIX", 'p', 0, 0, "", 0.0f }, { "DRIVE", 'p', 0, 0, "", 0.1f }, { "F2 OFFSET", 'l', -24, 24, "st", 0.5f } },
      6, { "Parallel", "Series", "Blend", "Parallel Mirror", "Series Mirror", "Blend Mirror" }, 1.0f },
    { "Console", "Analog / Console", 6,
      { { "LO-MID FREQ", 'h', 45, 3000, "", 0.45f }, { "LO-MID GAIN", 'd', -15, 15, "", 0.5f }, { "HI-MID FREQ", 'h', 500, 18000, "", 0.55f },
        { "HI-MID GAIN", 'd', -15, 15, "", 0.5f }, { "DRIVE", 'p', 0, 0, "", 0.2f }, { "AGE", 'p', 0, 0, "", 0.0f } },
      8, { "Wide", "Medium", "Narrow", "Surgical", "Wide, EQ first", "Medium, EQ first", "Narrow, EQ first", "Surgical, EQ first" }, 1.0f },
    { "Convolution", "Delay / Reverb", 6,
      { { "SIZE", 'p', 0, 0, "", 0.5f }, { "DECAY", 'p', 0, 0, "", 0.5f }, { "DAMP", 'p', 0, 0, "", 0.4f },
        { "PREDLY", 'l', 0, 200, "ms", 0.0f }, { "DIFFUSE", 'p', 0, 0, "", 0.5f }, { "TONE", 'l', -100, 100, "%", 0.5f } },
      9, { "Room", "Hall", "Plate", "Cathedral", "Chamber", "Reverse", "Gated", "Ambience", "User IR" }, 0.3f },
    { "CloudSeed", "Delay / Reverb", 6,
      { { "DECAY", 'm', 200, 30000, "", 0.45f }, { "SIZE", 'p', 0, 0, "", 0.5f }, { "DAMP", 'p', 0, 0, "", 0.4f },
        { "PREDLY", 'l', 0, 80, "ms", 0.1f }, { "MOD", 'p', 0, 0, "", 0.3f }, { "EARLY", 'p', 0, 0, "", 0.3f } },
      8, { "Dark Plate", "Hall", "Room", "Chamber", "Cathedral", "Cloud", "Ambience", "Echo Space" }, 0.3f },
    { "Waveguide", "Creative", 6,
      { { "PITCH", 'h', 30, 2000, "", 0.45f }, { "DECAY", 'm', 50, 8000, "", 0.5f }, { "DAMP", 'h', 500, 16000, "", 0.7f },
        { "DETUNE", 'l', 0, 50, "ct", 0.1f }, { "EXCITE", 'p', 0, 0, "", 0.5f }, { "DRIVE", 'p', 0, 0, "", 0.0f } },
      5, { "String", "Tube", "Dual Strings", "Fifth Drone", "Octave Drone" }, 0.5f },
    { "Spectral", "Creative", 6,
      { { "AMOUNT", 'p', 0, 0, "", 0.5f }, { "TILT", 'l', -100, 100, "%", 0.5f }, { "SHIFT", 'l', -12, 12, "st", 0.5f },
        { "LO CUT", 'p', 0, 0, "", 0.0f }, { "HI CUT", 'p', 0, 0, "", 0.0f }, { "FLOOR", 'p', 0, 0, "", 0.0f } },
      5, { "Shape", "Freeze", "Gate", "Robot", "Whisper" }, 1.0f },
    { "Equalizer", "Filter / EQ", 4,
      { { "OUT", 'd', -18, 18, "dB", 0.5f }, { "GAIN", 'f', 2, 0, "", 0.5f }, { "FREQ", 'l', -1, 1, "oct", 0.5f }, { "Q", 'm', 0.25f, 4, "", 0.5f }, {}, {} },
      0, {}, 1.0f },
    { "Filters", "Filter / EQ", 5,
      { { "CUTOFF", 'h', 20, 20000, "", 0.55f }, { "RESO", 'p', 0, 0, "", 0.3f }, { "DRIVE", 'p', 0, 0, "", 0.0f },
        { "SWEEP", 'l', -4, 4, "oct", 0.5f }, { "SWEEP TIME", 'm', 5, 500, "", 0.4f }, {} },
      46, { "LP24", "LP12", "HP12", "BP12", "LP6", "LP18", "HP6", "HP18", "HP24", "BP24", "Notch12", "Notch24", "Peak", "LowShelf", "HighShelf", "Allpass",
            "Ladder", "Diode", "Acid", "Dirty LP", "Comb+", "Comb-", "Phaser", "Vowel", "MG Low 6", "MG Low 12", "MG Low 18", "MG Low 24", "Flange+", "Flange-",
            "Korg35 LP", "Korg35 HP", "Scream", "Polivoks LP", "Polivoks BP", "Polivoks HP", "OTA LP24 (Jupiter)", "CEM LP24 (Prophet)", "SSM LP24",
            "SEM LP", "SEM BP", "SEM Notch", "SEM HP", "Diode LP (303)", "Steiner LP", "Steiner HP" }, 1.0f },
    { "Transient Shaper", "Dynamics", 3,
      { { "ATTACK", 'p', 0, 0, "", 0.4f }, { "DUCK", 'p', 0, 0, "", 0.0f }, { "SPEED", 'p', 0, 0, "", 0.5f }, {}, {}, {} },
      0, {}, 1.0f },
    { "Curve Shaper", "Dynamics", 1, { { "AMOUNT", 'p', 0, 0, "", 1.0f }, {}, {}, {}, {}, {} }, 0, {}, 1.0f },
    { "Finisher", "Dynamics", 3,
      { { "BASS FREQ", 'h', 20, 200, "", 0.477f }, { "BASS BOOST", 'd', -12, 12, "", 0.625f }, { "CLIP", 'p', 0, 0, "", 0.2f }, {}, {}, {} },
      0, {}, 1.0f },
    { "Multiband", "Dynamics", 4,
      { { "DEPTH", 'p', 0, 0, "", 0.35f }, { "TIME", 'p', 0, 0, "", 1.0f }, { "X-LOW", 'h', 40, 400, "", 0.477f },
        { "X-HIGH", 'h', 1000, 10000, "", 0.398f }, {}, {} },
      0, {}, 1.0f },
    { "Filter Table", "Filter / EQ", 6,
      { { "CUTOFF", 'h', 20, 20000, "", 0.4f }, { "RESO", 'p', 0, 0, "", 0.0f }, { "FRAME", 'p', 0, 0, "", 0.0f },
        { "RANGE", 'l', 2, 14, "oct", 0.5833f }, { "TILT", 'l', -100, 100, "%", 0.5f }, { "GAIN", 'd', -12, 12, "", 0.5f } },
      2, { "Linear", "dB" }, 1.0f },
};

// the 16 trance gate patterns of the tremolo (# open, + 45 %, . closed)
const char* const kGateNames[16] = { "Eighths", "Quarters", "Off-beat", "Accented 16ths", "3-3-2", "Dotted", "Rolling", "Syncopated",
                                     "Stutter", "Half time", "Gallop", "Trance", "Double", "Ghost notes", "Build", "Break" };
const char* const kGatePat[16] = { "#.#.#.#.#.#.#.#.", "#...#...#...#...", "..#...#...#...#.", "#+#+#+#+#+#+#+#+", "#..#..#.#..#..#.", "#..#..#...#..#..",
                                   "#.##.#.##.##.#.#", "#..#.#..#..#.#..", "####............", "#.......#.......", "#.###.#.###.#.##", "#.##.##.#.##.##.",
                                   "##..##..##..##..", "#+.+#+.+#+.+#+.+", "#...#...#.#.####", "#.#.#.#.##..##.." };

const XType& X (FxType t) { return kX[std::min (std::max ((int) t - kFirst, 0), kCount - 1)]; }

float val (const PS& s, float n)
{
    n = clampf (n, 0.0f, 1.0f);
    switch (s.kind)
    {
        case 'l': case 'd': return s.a + n * (s.b - s.a);
        case 'h': case 'm': return s.a * std::pow (s.b / s.a, n);
        case 'p': return n;
        case 'f': return n * s.a;
    }
    return n;
}

std::string fmt (const char* f, double v)
{
    char buf[48];
    std::snprintf (buf, sizeof (buf), f, v);
    return buf;
}

std::string hzText (double f) { return f >= 1000.0 ? fmt ("%.2f kHz", f / 1000.0) : fmt ("%.0f Hz", f); }
std::string msText (double v) { return v >= 1000.0 ? fmt ("%.2f s", v / 1000.0) : (v < 10.0 ? fmt ("%.1f ms", v) : fmt ("%.0f ms", v)); }

// ------------------------------------------------------------- helpers -----
struct Param
{
    const XType& t;
    const FxSlot& s;
    float operator() (int i) const { return val (t.p[(size_t) i], s.p[(size_t) i]); }
    float n (int i) const { return clampf (s.p[(size_t) i], 0.0f, 1.0f); }
};

struct OnePole
{
    float a = 1.0f, z = 0.0f;
    void setLp (double sr, float fc) { fc = clampf (fc, 5.0f, (float) sr * 0.45f); a = 1.0f - (float) std::exp (-2.0 * kPi * fc / sr); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
};

struct Svf
{
    float s1 = 0, s2 = 0, g = 0, k = 1;
    void set (double sr, float fc, float q)
    {
        fc = clampf (fc, 10.0f, (float) sr * 0.45f);
        g = (float) std::tan (kPi * fc / sr);
        k = 1.0f / std::max (0.3f, q);
    }
    void run (float x, float& lp, float& bp, float& hp)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        hp = (x - (g + k) * s1 - s2) * a1;
        bp = g * hp + s1;
        s1 = g * hp + bp;
        lp = g * bp + s2;
        s2 = g * bp + lp;
    }
};

struct Bell
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double sr, double f, double gainDb, double q)
    {
        f = std::min (std::max (f, 10.0), sr * 0.45);
        const double w0 = 2.0 * kPi * f / sr, cw = std::cos (w0), al = std::sin (w0) / (2.0 * std::max (q, 0.1));
        const double A = std::pow (10.0, gainDb / 40.0);
        const double a0 = 1 + al / A;
        b0 = (1 + al * A) / a0; b1 = -2 * cw / a0; b2 = (1 - al * A) / a0; a1 = -2 * cw / a0; a2 = (1 - al / A) / a0;
    }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

struct DL   // delay line with a linearly interpolated tap
{
    std::vector<float> buf;
    int w = 0;
    void init (int n) { buf.assign ((size_t) std::max (n, 4) + 4, 0.0f); w = 0; }
    void push (float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    float tap (float d) const   // d samples back, 0 = the newest sample
    {
        const int n = (int) buf.size();
        d = clampf (d, 0.0f, (float) (n - 3));
        const int i = (int) d;
        const float f = d - (float) i;
        int i0 = w - 1 - i; if (i0 < 0) i0 += n;
        int i1 = i0 - 1;    if (i1 < 0) i1 += n;
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * f;
    }
};

struct Allpass
{
    DL d; float len = 1, g = 0.5f;
    void init (int n, float gain) { d.init (n + 2); len = (float) n; g = gain; }
    float process (float x)
    {
        const float z = d.tap (len - 1.0f);
        const float v = x - g * z;
        d.push (v);
        return z + g * v;
    }
};

void dcBlock (std::vector<float>& b)
{
    float x1 = 0, y1 = 0;
    for (auto& v : b) { const float y = v - x1 + 0.995f * y1; x1 = v; y1 = y; v = y; }
}

inline float softLimit (float x) { return std::tanh (x); }

// two-tap crossfaded pitch shifter; ratio may change per sample
struct PitchShifter
{
    DL d; float ph = 0.0f; float window = 1024.0f;
    void init (float win) { window = std::max (win, 32.0f); d.init ((int) window * 2 + 8); ph = 0.0f; }
    float process (float x, float ratio)
    {
        d.push (x);
        ph += (1.0f - ratio) / window;
        ph -= std::floor (ph);
        const float p2 = ph + 0.5f - std::floor (ph + 0.5f);
        const float w1 = 0.5f - 0.5f * std::cos (kTwoPi * ph);
        return w1 * d.tap (ph * window + 2.0f) + (1.0f - w1) * d.tap (p2 * window + 2.0f);
    }
};

// radix 2 FFT
using Cx = std::complex<double>;
void fft (std::vector<Cx>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * kPi / (double) len * (inverse ? 1.0 : -1.0);
        const Cx wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            Cx w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const Cx u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    if (inverse) for (auto& v : a) v /= (double) n;
}

// ------------------------------------------------------------- the effects --
void fxDelay (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int N = (int) b.size();
    const float timeS = P (0) * 0.001f * (float) sr;
    const float fb = P (1);
    const float pp = P (3), modAmt = P (4);
    OnePole damp, lc;
    damp.setLp (sr, P (2));
    lc.setLp (sr, P (5));
    const int maxD = (int) (1.2 * sr) + 64;
    const int mode = s.mode;
    DL a, c;
    a.init (maxD); c.init (maxD);
    std::vector<float> out ((size_t) N, 0.0f);
    float env = 0.0f, ph = 0.0f;
    const float envRel = std::exp (-1.0f / (0.12f * (float) sr));
    std::vector<float> rev;
    if (mode == 4) rev.assign ((size_t) std::max (16.0f, timeS) + 4, 0.0f);
    int rw = 0;
    for (int i = 0; i < N; ++i)
    {
        const float x = b[(size_t) i];
        ph += 0.7f / (float) sr; ph -= std::floor (ph);
        const float mod = std::sin (kTwoPi * ph) * modAmt * (mode == 1 ? 0.004f : 0.0015f) * (float) sr;
        float y = 0.0f;
        if (mode == 0 || mode == 1 || mode == 3)
        {
            const float d = a.tap (timeS + mod);
            float in = x + damp.lp (d) * fb;
            if (mode == 1) in = softLimit (in * 1.2f);
            a.push (in);
            y = d;
            env = std::max (std::fabs (x), env * envRel);
            if (mode == 3) y *= 1.0f - clampf (env * 3.0f, 0.0f, 1.0f) * 0.9f;
        }
        else if (mode == 2)   // dual: two lines that feed each other
        {
            const float d1 = a.tap (timeS + mod), d2 = c.tap (timeS * 0.75f + mod);
            a.push (x + damp.lp (d2) * fb * (0.5f + 0.5f * pp));
            c.push (d1 * fb + (1.0f - pp) * 0.0f + d2 * fb * (1.0f - pp) * 0.5f);
            y = 0.5f * (d1 + d2);
        }
        else if (mode == 4)   // reverse: play the last chunk backwards, crossfaded
        {
            const int L = (int) rev.size();
            rev[(size_t) rw] = x + damp.lp (y) * 0.0f;
            const float pos = (float) rw / (float) L;
            const int rd = (L - 1 - rw + L) % L;
            const float w1 = std::sin ((float) kPi * pos);
            y = rev[(size_t) rd] * w1;
            if (++rw >= L) rw = 0;
            y += damp.lp (out[(size_t) std::max (0, i - L)]) * fb * 0.5f;
        }
        else   // multi tap
        {
            float acc = 0.0f;
            for (int k = 1; k <= 4; ++k) acc += a.tap (timeS * 0.25f * (float) k + mod) * (1.0f - 0.2f * (float) (k - 1));
            a.push (x + damp.lp (a.tap (timeS + mod)) * fb);
            y = acc * 0.5f;
        }
        out[(size_t) i] = lc.hp (y);
    }
    b = out;
}

void fxChorus (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int N = (int) b.size();
    const float rate = P (0), depth = P (1), fb = P (2), width = P (3);
    const int mode = s.mode;
    const int voices = mode == 3 ? 3 : (mode == 0 || mode == 2 ? 1 : 2);
    const float base = (mode == 1 ? 8.0f : mode == 3 ? 15.0f : 12.0f) * 0.001f * (float) sr;
    const float span = depth * (mode == 2 ? 0.006f : 0.005f) * (float) sr;
    DL d; d.init ((int) (0.06 * sr));
    float fbS = 0.0f;
    std::vector<float> out ((size_t) N);
    float ph[3] = { 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < N; ++i)
    {
        const float x = b[(size_t) i];
        d.push (x + fbS * fb);
        float acc = 0.0f;
        for (int v = 0; v < voices; ++v)
        {
            const float off = voices == 1 ? 0.0f : (mode == 1 ? 0.5f * (float) v : (float) v / (float) voices) * std::min (width, 1.0f) + (width > 1.0f ? (width - 1.0f) * 0.1f * (float) v : 0.0f);
            const float r = rate * (mode == 4 && v == 1 ? 1.37f : 1.0f);
            ph[v] += r / (float) sr; ph[v] -= std::floor (ph[v]);
            acc += d.tap (base + span * std::sin (kTwoPi * (ph[v] + off)));
        }
        acc /= (float) voices;
        fbS = acc;
        out[(size_t) i] = mode == 2 ? acc : acc;
    }
    b = out;
}

void fxFlanger (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int N = (int) b.size();
    const float rate = P (0), depth = P (1), width = P (3);
    const int mode = s.mode;
    float fb = P (2) * (mode == 1 ? -1.0f : 1.0f);
    const float lo = 0.0001f * (float) sr;
    const float hi = (0.0015f + 0.0055f * clampf (width * 0.5f + 0.25f, 0.0f, 1.0f) + 0.0f) * (float) sr;
    DL d; d.init ((int) (0.02 * sr));
    float ph = 0.0f, fbS = 0.0f;
    std::vector<float> out ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        const float x = b[(size_t) i];
        ph += rate / (float) sr; ph -= std::floor (ph);
        const float l1 = 0.5f + 0.5f * std::sin (kTwoPi * ph);
        const float l2 = 0.5f + 0.5f * std::sin (kTwoPi * (ph + 0.25f));
        const float lfo = mode == 3 ? 0.5f * (l1 + l2) : l1;
        const float dly = lo + (hi - lo) * (1.0f - depth + depth * lfo) * (mode == 2 ? 1.0f : 1.0f);
        d.push (x + fbS * fb);
        const float m = d.tap (dly);
        fbS = m;
        out[(size_t) i] = mode == 2 ? 0.5f * (d.tap (hi * 0.5f) + m) : 0.5f * (x + m);
    }
    b = out;
}

void fxPhaser (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    static const int stagesFor[8] = { 2, 4, 6, 8, 10, 12, 4, 8 };
    const int N = (int) b.size();
    const int st = stagesFor[std::min (std::max (s.mode, 0), 7)];
    const bool inv = s.mode >= 6;
    const float rate = P (0), depth = P (1), fb = P (2), width = P (3);
    float z1[12] = {}; float fbS = 0.0f, ph = 0.0f;
    std::vector<float> out ((size_t) N);
    const float fLo = 150.0f, fHi = 150.0f * std::pow (28.0f, clampf (0.35f + width * 0.35f, 0.0f, 1.0f));
    for (int i = 0; i < N; ++i)
    {
        const float x = b[(size_t) i];
        ph += rate / (float) sr; ph -= std::floor (ph);
        const float lfo = 0.5f + 0.5f * std::sin (kTwoPi * ph);
        const float f = fLo * std::pow (fHi / fLo, 1.0f - depth + depth * lfo);
        const float t = std::tan ((float) kPi * std::min (f, (float) sr * 0.4f) / (float) sr);
        const float c = (t - 1.0f) / (t + 1.0f);
        float v = x + fbS * fb;
        for (int k = 0; k < st; ++k)
        {
            const float y = c * v + z1[k];
            z1[k] = v - c * y;
            v = y;
        }
        fbS = v;
        out[(size_t) i] = 0.5f * (x + (inv ? -v : v));
    }
    b = out;
}

void fxTremolo (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int N = (int) b.size();
    const float rate = P (0), depth = P (1), phase0 = s.p[2], smoothMs = P (3), swing = P (4);
    const int mode = s.mode;
    OnePole sm; sm.setLp (sr, 1000.0f / (kTwoPi * std::max (smoothMs, 0.3f)));
    Rng rng (0x7e3a1u + (uint32_t) mode);
    float ph = phase0, rndA = rng.uni(), rndB = rng.uni(), g = 1.0f;
    const char* pat = kGatePat[std::min (15, (int) (phase0 * 15.999f))];
    sm.z = 1.0f;
    for (int i = 0; i < N; ++i)
    {
        ph += rate / (float) sr;
        bool wrapped = false;
        if (ph >= 1.0f) { ph -= std::floor (ph); wrapped = true; }
        if (wrapped) { rndA = rndB; rndB = rng.uni(); }
        float x = ph;
        if (swing > 0.0f) x = ph < 0.5f ? ph / 0.5f * (0.5f + swing) : 0.5f + swing + (ph - 0.5f) / 0.5f * (0.5f - swing);
        float l;   // 0..1, 1 = full level
        switch (mode)
        {
            case 0: l = 0.5f + 0.5f * std::cos (kTwoPi * x); break;
            case 1: l = 1.0f - std::fabs (2.0f * x - 1.0f) * 1.0f; l = 1.0f - l; l = 1.0f - l; l = x < 0.5f ? 1.0f - 2.0f * x : 2.0f * x - 1.0f; break;
            case 2: l = x < 0.5f ? 1.0f : 0.0f; break;
            case 3: l = 1.0f - x; break;
            case 4: l = x; break;
            case 5:
            {
                const int step = std::min (15, (int) (x * 16.0f));
                const char c = pat[step];
                l = c == '#' ? 1.0f : (c == '+' ? 0.45f : 0.0f);
                break;
            }
            case 6: l = 0.5f + 0.5f * std::cos (kTwoPi * x); l = std::sqrt (l); break;
            case 7: l = rndA; break;
            default: l = rndA + (rndB - rndA) * (0.5f - 0.5f * std::cos ((float) kPi * x)); break;
        }
        const float target = 1.0f - depth * (1.0f - l);
        g = sm.lp (target);
        b[(size_t) i] *= g;
    }
}

// feedback delay network used by Reverb and CloudSeed
struct Fdn
{
    static constexpr int K = 8;
    DL line[K];
    float len[K] {}, gain[K] {};
    OnePole damp[K];
    Allpass diff[4];
    DL pre; float preLen = 0;
    DL early; float tapT[10] {}, tapG[10] {};
    float earlyLevel = 0.0f;
    float modDepth = 0.0f, modPh[K] {};
    float modRate = 0.3f;
    int diffN = 4;

    void init (double sr, float sizeMul, float rt60, float dampHz, float diffuse, float preMs, float earlyLvl, float modAmt, uint32_t seed)
    {
        static const float base[K] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.7f, 67.3f, 79.1f };
        for (int i = 0; i < K; ++i)
        {
            len[i] = base[i] * 0.001f * (float) sr * sizeMul;
            line[i].init ((int) len[i] + 64);
            gain[i] = std::min (0.9996f, std::pow (10.0f, -3.0f * len[i] / ((float) sr * std::max (rt60, 0.05f))));
            damp[i].setLp (sr, dampHz);
            modPh[i] = (float) i / (float) K;
        }
        static const float dl[4] = { 5.0f, 6.9f, 10.3f, 13.1f };
        for (int i = 0; i < 4; ++i) diff[i].init (std::max (2, (int) (dl[i] * 0.001f * (float) sr * (0.6f + 0.4f * sizeMul))), 0.25f + 0.45f * diffuse);
        preLen = preMs * 0.001f * (float) sr;
        pre.init ((int) preLen + 8);
        Rng rng (seed);
        early.init ((int) (0.12 * sr));
        for (int i = 0; i < 10; ++i) { tapT[i] = rng.range (3.0f, 90.0f) * 0.001f * (float) sr * (0.5f + 0.5f * sizeMul); tapG[i] = rng.range (-1.0f, 1.0f) * (1.0f - (float) i * 0.07f); }
        earlyLevel = earlyLvl;
        modDepth = modAmt * 0.0012f * (float) sr;
        (void) sr;
    }

    float process (float x, double sr)
    {
        pre.push (x);
        float v = pre.tap (preLen);
        early.push (v);
        float e = 0.0f;
        if (earlyLevel > 0.0f) for (int i = 0; i < 10; ++i) e += early.tap (tapT[i]) * tapG[i];
        for (int i = 0; i < diffN; ++i) v = diff[i].process (v);
        float o[K];
        for (int i = 0; i < K; ++i)
        {
            float d = len[i];
            if (modDepth > 0.0f) { modPh[i] += modRate * (0.7f + 0.1f * (float) i) / (float) sr; modPh[i] -= std::floor (modPh[i]); d += modDepth * std::sin (kTwoPi * modPh[i]); }
            o[i] = line[i].tap (d);
        }
        // Hadamard mix
        float h[K];
        for (int i = 0; i < K; ++i) h[i] = o[i];
        for (int step = 1; step < K; step <<= 1)
            for (int i = 0; i < K; i += step * 2)
                for (int j = i; j < i + step; ++j) { const float a = h[j], c = h[j + step]; h[j] = a + c; h[j + step] = a - c; }
        const float norm = 0.35355339f;
        float out = 0.0f;
        for (int i = 0; i < K; ++i)
        {
            const float fbv = damp[i].lp (h[i] * norm) * gain[i];
            line[i].push (v * 0.35f * ((i & 1) ? -1.0f : 1.0f) + fbv);
            out += o[i] * ((i & 1) ? -1.0f : 1.0f);
        }
        return out * 0.35f + e * earlyLevel * 0.35f;
    }
};

void fxReverb (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    static const float rt[9]   = { 2.8f, 0.7f, 1.8f, 7.0f, 1.4f, 0.4f, 2.2f, 2.2f, 40.0f };
    static const float szm[9]  = { 1.0f, 0.6f, 0.8f, 1.7f, 0.85f, 0.45f, 1.0f, 1.0f, 1.2f };
    static const float dmp[9]  = { 0.0f, 0.0f, -0.2f, 0.1f, 0.0f, 0.0f, 0.35f, -0.35f, 0.1f };
    static const float erl[9]  = { 0.3f, 0.5f, 0.0f, 0.2f, 0.4f, 1.0f, 0.2f, 0.2f, 0.0f };
    const int m = std::min (std::max (s.mode, 0), 8);
    const float size = P (0), damp = clampf (P (1) + dmp[m], 0.0f, 1.0f), diffuse = P (2);
    OnePole lc, hc; lc.setLp (sr, P (3)); hc.setLp (sr, P (4));
    Fdn f;
    const float dampHz = 16000.0f * std::pow (900.0f / 16000.0f, damp);
    f.init (sr, szm[m] * (0.5f + size), rt[m] * (0.4f + size * 1.2f), dampHz, diffuse, 0.0f, erl[m], 0.0f, 0x5eed1u + (uint32_t) m);
    const int tail = (int) (std::min (rt[m] * 1.4f, 3.0f) * (float) sr);
    std::vector<float> out (b.size());
    for (size_t i = 0; i < b.size(); ++i)
    {
        const float y = f.process (b[i], sr);
        out[i] = hc.lp (lc.hp (y));
    }
    (void) tail;
    b = out;
}

void fxCloudSeed (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    static const float szm[8] = { 1.1f, 1.3f, 0.7f, 0.9f, 1.8f, 1.5f, 0.5f, 1.9f };
    static const float dmp[8] = { 0.25f, 0.0f, 0.0f, 0.05f, 0.1f, -0.1f, 0.0f, 0.1f };
    static const float dif[8] = { 1.0f, 0.8f, 0.5f, 0.7f, 0.9f, 1.0f, 0.4f, 0.3f };
    const int m = std::min (std::max (s.mode, 0), 7);
    const float decayS = P (0) * 0.001f, size = P (1), damp = clampf (P (2) + dmp[m], 0.0f, 1.0f);
    Fdn f;
    const float dampHz = 16000.0f * std::pow (800.0f / 16000.0f, damp);
    f.init (sr, szm[m] * (0.5f + size), decayS, dampHz, dif[m], P (3), P (5) * 1.5f, P (4), 0xc10d5u + (uint32_t) m);
    f.modRate = 0.4f;
    std::vector<float> out (b.size());
    for (size_t i = 0; i < b.size(); ++i) out[i] = f.process (b[i], sr);
    b = out;
}

// Convolution: a generated room, or an impulse response from the Sound Vault (mode 8)
constexpr int kUserIr = 8;

std::vector<float> makeIr (int m, float size, float decay, float damp, float diffuse, double sr)
{
    static const float lenS[8]  = { 0.5f, 1.6f, 1.2f, 3.0f, 0.9f, 0.45f, 1.0f, 0.3f };
    static const float dens[8]  = { 0.9f, 0.9f, 1.0f, 0.8f, 0.85f, 0.9f, 0.9f, 0.6f };
    m = std::min (std::max (m, 0), 7);
    const float seconds = std::min (3.0f, lenS[m] * (0.35f + 1.3f * size) * (0.4f + 1.2f * decay));
    const int L = std::max (64, (int) (seconds * (float) sr));
    std::vector<float> ir ((size_t) L);
    Rng rng (0xc0a1u + (uint32_t) m);
    const float tau = seconds / 6.9f;     // -60 dB at the end
    float lp = 0.0f;
    const float density = clampf (dens[m] * (0.25f + 0.75f * diffuse), 0.02f, 1.0f);
    for (int i = 0; i < L; ++i)
    {
        const float t = (float) i / (float) sr;
        float env = std::exp (-t / tau);
        if (m == 5) env = std::exp (-(seconds - t) / tau);          // reverse: rises
        if (m == 6) env = t < seconds * 0.45f ? 1.0f : 0.0f;         // gated
        if (m == 2) env *= 1.0f + 0.5f * std::sin (t * 60.0f);       // plate shimmer
        const float n = rng.chance (density) ? rng.bipolar() : 0.0f;
        const float c = clampf (1.0f - damp * (0.15f + 0.8f * (t / seconds)), 0.03f, 1.0f);   // darker with time
        lp += c * (n - lp);
        ir[(size_t) i] = lp * env;
    }
    return ir;
}

// the vault file, cut to Size, faded by Decay, darkened by Damp, resampled to the session rate
std::vector<float> userIr (const SampleData& d, float size, float decay, float damp, double sr)
{
    if (d.mono.empty()) return {};
    const double step = (double) std::max (d.rate, 1000) / sr;
    const size_t cap = (size_t) (3.0 * sr);
    size_t L = (size_t) ((double) d.mono.size() / step);
    L = std::min (L, cap);
    L = std::max<size_t> (32, (size_t) ((double) L * (0.05 + 0.95 * (double) size)));
    std::vector<float> ir (L);
    const float tau = (0.15f + 3.0f * decay * decay) * (float) L / (float) sr / 3.0f;
    float lp = 0.0f;
    for (size_t i = 0; i < L; ++i)
    {
        const double pos = (double) i * step;
        const size_t i0 = (size_t) pos;
        if (i0 + 1 >= d.mono.size()) { ir[i] = 0.0f; continue; }
        const float f = (float) (pos - (double) i0);
        float v = d.mono[i0] * (1.0f - f) + d.mono[i0 + 1] * f;
        const float t = (float) i / (float) sr;
        if (decay < 0.999f) v *= std::exp (-t / std::max (tau, 0.01f));
        const float c = clampf (1.0f - damp * (0.15f + 0.8f * ((float) i / (float) L)), 0.03f, 1.0f);
        lp += c * (v - lp);
        ir[i] = damp > 0.01f ? lp : v;
    }
    return ir;
}

void fxConvolution (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float size = P (0), decay = P (1), damp = P (2), preMs = P (3), diffuse = P (4), tone = P (5) / 100.0f;
    std::vector<float> ir;
    if (s.mode == kUserIr)
    {
        if (s.ir == nullptr) return;                      // no file chosen yet: the layer stays dry
        ir = userIr (*s.ir, size, decay, damp, sr);
    }
    else ir = makeIr (s.mode, size, decay, damp, diffuse, sr);
    const int L = (int) ir.size();
    if (L < 2) return;
    // tone: simple tilt on the IR
    if (std::fabs (tone) > 0.01f)
    {
        OnePole t; t.setLp (sr, 1500.0f);
        for (auto& v : ir) { const float l = t.lp (v); v = l * (1.0f - tone * 0.8f) + (v - l) * (1.0f + tone * 0.8f); }
    }
    // normalise the energy
    double e = 0.0;
    for (float v : ir) e += (double) v * v;
    const float g = (float) (0.35 / std::sqrt (std::max (e, 1e-9)) * 1.8);
    const int pre = (int) (preMs * 0.001f * (float) sr);
    const int N = (int) b.size();
    size_t sz = 1;
    while (sz < (size_t) (N + L + 8)) sz <<= 1;
    std::vector<Cx> A (sz), B (sz);
    for (int i = 0; i < N; ++i) A[(size_t) i] = b[(size_t) i];
    for (int i = 0; i < L; ++i) B[(size_t) i] = ir[(size_t) i] * g;
    fft (A, false); fft (B, false);
    for (size_t i = 0; i < sz; ++i) A[i] *= B[i];
    fft (A, true);
    for (int i = 0; i < N; ++i) b[(size_t) i] = i - pre >= 0 ? (float) A[(size_t) (i - pre)].real() : 0.0f;
}

// ------------------------------------------------------ saturation family ---
float satShape (int mode, float x)
{
    switch (mode)
    {
        case 0:  return std::tanh (x + 0.15f * x * x) - 0.0f;                                   // tube: even harmonics
        case 1:  return std::tanh (x * 0.9f);                                                    // tape (the roll off is done outside)
        case 2:  return x / (1.0f + std::fabs (x * 0.6f));                                       // transformer
        case 3:  return x >= 0.0f ? 1.0f - std::exp (-x) : -0.6f * (1.0f - std::exp (x));        // diode
        case 4:  { const float y = std::tanh (x * 4.0f); return y * (0.8f + 0.2f * y); }         // fuzz
        case 5:  { const float c = clampf (x, -1.5f, 1.5f); return c - c * c * c / 6.75f; }      // soft clip
        case 6:  return clampf (x, -1.0f, 1.0f);                                                 // hard clip
        case 7:  return 0.5f * x + 0.5f * std::fabs (x) * 0.9f;                                  // rectifier
        case 8:  return std::sin (x * 1.5707963f * 1.4f);                                        // sine fold
        case 9:  return x / std::sqrt (1.0f + x * x);                                            // rational
        case 11: return 0.63662f * std::atan (x * 1.5707963f);                                   // arctan
    }
    return std::tanh (x);
}

void fxSaturator (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float drive = db2lin (P (0)), tone = P (1) / 100.0f, bias = P (2) / 100.0f * 0.5f, outG = db2lin (P (3)), sag = P (5);
    OnePole lc, tl, ex, ro; lc.setLp (sr, P (4)); tl.setLp (sr, 1800.0f); ex.setLp (sr, 3000.0f); ro.setLp (sr, 9000.0f);
    const int mode = s.mode;
    float env = 0.0f;
    const float rel = std::exp (-1.0f / (0.08f * (float) sr));
    for (auto& v : b)
    {
        float x = P (4) > 12.0f ? lc.hp (v) : v;
        env = std::max (std::fabs (x * drive), env * rel);
        const float g = drive / (1.0f + sag * 2.0f * env);
        float y;
        if (mode == 10)   // exciter: distort only the highs and add them back
        {
            const float hi = x - ex.lp (x);
            y = x + satShape (9, hi * g * 2.0f) * 0.7f;
        }
        else
        {
            y = satShape (mode, x * g + bias) - satShape (mode, bias);
            if (mode == 1) y = ro.lp (y);
        }
        // tone: tilt around 1.8 kHz
        const float l = tl.lp (y);
        y = l * (1.0f - tone * 0.7f) + (y - l) * (1.0f + tone * 0.7f);
        v = y * outG * (mode == 10 ? 1.0f : 0.8f);
    }
    dcBlock (b);
}

void fxWaveshaper (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float drive = db2lin (P (0)), bias = P (1) / 100.0f * 0.6f, outG = db2lin (P (2));
    OnePole lp, lc; lp.setLp (sr, P (3)); lc.setLp (sr, P (4));
    for (auto& v : b)
    {
        float x = (P (4) > 12.0f ? lc.hp (v) : v) * drive + bias;
        float y;
        switch (s.mode)
        {
            case 0: y = std::tanh (x) + 0.2f * std::sin (3.0f * x) * 0.0f; y = 1.5f * (x - x * x * x / 3.0f) * (std::fabs (x) < 1.0f ? 1.0f : 0.0f) + (std::fabs (x) >= 1.0f ? (x > 0 ? 1.0f : -1.0f) : 0.0f); break;
            case 1:   // mirror: fold back into -1..1
            {
                float t = std::fmod (x + 1.0f, 4.0f); if (t < 0.0f) t += 4.0f;
                y = t < 2.0f ? t - 1.0f : 3.0f - t;
                break;
            }
            default: y = std::fabs (std::tanh (x)) * 2.0f - 0.5f; break;
        }
        v = lp.lp (y) * outG * 0.8f;
    }
    dcBlock (b);
}

void fxPlasma (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float drive = db2lin (P (0)), asym = P (1) / 100.0f, girth = P (2), reso = P (4);
    Svf f; const float fc = P (3);
    f.set (sr, fc, 0.6f + reso * 9.0f);
    OnePole low; low.setLp (sr, 180.0f);
    const bool filt = fc < 19000.0f;
    float lastRipple = 0.0f;
    for (auto& v : b)
    {
        float x = v * drive;
        x += asym * 0.6f * std::fabs (x) + asym * 0.15f;
        float y;
        switch (s.mode)
        {
            case 0: y = std::tanh (x); break;
            case 1: y = clampf (x, -1.0f, 1.0f); break;
            case 2: y = std::sin (x * 1.2f); break;
            case 3: y = std::max (0.0f, std::tanh (x)); break;
            case 4: y = std::tanh (x * 3.0f) * (0.85f + 0.15f * std::tanh (x * 3.0f)); break;
            case 5: y = x >= 0.0f ? 1.0f - std::exp (-x) : -0.5f * (1.0f - std::exp (x)); break;
            case 6: y = 0.63662f * std::atan (x); break;
            case 7: y = x / std::sqrt (1.0f + x * x); break;
            case 8: y = x >= 0.0f ? 1.0f - std::exp (-x) : std::exp (x) - 1.0f; break;
            case 9: y = std::tanh (x) + 0.25f * std::sin (x * 9.0f) * std::tanh (std::fabs (x)); lastRipple = y; break;
            case 10: { float t = std::fmod (x + 1.0f, 4.0f); if (t < 0.0f) t += 4.0f; y = t < 2.0f ? t - 1.0f : 3.0f - t; break; }
            default: { const float c = clampf (x, -1.2f, 1.2f); y = c - c * c * c / 5.76f; break; }
        }
        y -= 0.0f;
        if (girth > 0.0f) y += low.lp (y) * girth * 1.5f;
        if (filt) { float lp, bp, hp; f.run (y, lp, bp, hp); y = lp; }
        v = y * 0.7f;
    }
    (void) lastRipple;
    dcBlock (b);
}

// ----------------------------------------------------------- unison & co ----
void fxUnison (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int voices = (int) std::lround (P (0));
    const float detune = P (1), blend = P (2), drift = P (3), win = P (4) * 0.001f * (float) sr;
    OnePole tone; tone.setLp (sr, P (5));
    const int N = (int) b.size();
    std::vector<float> out ((size_t) N, 0.0f);
    Rng rng (0x4a1u + (uint32_t) s.mode * 31u);
    float norm = 1.0f;
    for (int v = 0; v < voices; ++v)
    {
        float cents;
        const float pos = voices > 1 ? (float) v / (float) (voices - 1) * 2.0f - 1.0f : 0.0f;   // -1..1
        switch (s.mode)
        {
            case 1:  cents = pos * detune * 1.0f * (1.0f + 0.3f * std::fabs (pos)); break;
            case 2:  cents = (pos < 0 ? -1.0f : 1.0f) * detune * std::pow (std::fabs (pos), 0.6f) * 2.0f; break;
            case 3:  { static const float oc[8] = { 0, 1200, -1200, 2400, -2400, 700, 0, 1900 }; cents = oc[v % 8] + pos * detune * 0.2f; break; }
            default: cents = pos * detune; break;
        }
        if (voices % 2 == 1 && v == voices / 2) cents = 0.0f;
        const float lvl = (std::fabs (pos) < 0.001f) ? 1.0f : blend;
        PitchShifter ps; ps.init (win);
        ps.ph = rng.uni();
        float dph = rng.uni() * 6.28f;
        const float drate = 0.3f + rng.uni() * 0.7f;
        for (int i = 0; i < N; ++i)
        {
            dph += kTwoPi * drate / (float) sr;
            const float c = cents + drift * std::sin (dph);
            out[(size_t) i] += ps.process (b[(size_t) i], std::pow (2.0f, c / 1200.0f)) * lvl;
        }
        norm += (std::fabs (pos) < 0.001f) ? 0.0f : blend;
    }
    for (int i = 0; i < N; ++i) b[(size_t) i] = tone.lp (out[(size_t) i] / std::max (1.0f, norm * 0.7f));
}

void fxGranular (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int N = (int) b.size();
    const float pos = P (0), sizeMs = P (1), pitch = P (2), dens = P (3), tex = P (4), fb = P (5);
    const float ratio = std::pow (2.0f, pitch / 12.0f);
    const int grain = std::max (16, (int) (sizeMs * 0.001f * (float) sr));
    std::vector<float> out ((size_t) N, 0.0f);
    const std::vector<float> src = b;
    Rng rng (0x61a2u + (uint32_t) s.mode);
    if (s.mode == 2)   // pitch shifter
    {
        PitchShifter ps; ps.init ((float) grain);
        for (int i = 0; i < N; ++i) out[(size_t) i] = ps.process (src[(size_t) i], ratio);
    }
    else if (s.mode == 3)   // looping delay with a pitch drift per pass
    {
        const int D = std::max (64, grain * 2);
        DL d; d.init (D + 8);
        OnePole dp; dp.setLp (sr, 18000.0f - tex * 15000.0f);
        for (int i = 0; i < N; ++i)
        {
            const float y = d.tap ((float) D);
            d.push (src[(size_t) i] + dp.lp (y) * (0.2f + 0.78f * fb));
            out[(size_t) i] = y;
        }
    }
    else
    {
        const bool freeze = s.mode == 1;
        const int freezeAt = freeze ? std::min (N - 1, (int) (pos * (float) N * 0.5f)) : 0;
        const float interval = std::max (4.0f, (float) grain / (0.5f + dens * 7.5f));
        float nextG = 0.0f;
        const int lookback = (int) (pos * 0.25f * (float) sr);
        for (float t = 0.0f; t < (float) N; t += interval)
        {
            nextG = t;
            const int start = (int) nextG;
            const float jitter = (rng.bipolar() * tex);
            const float gr = ratio * std::pow (2.0f, jitter * 0.5f * (std::fabs (pitch) < 0.01f ? 1.0f : 0.3f));
            float readStart = freeze ? (float) freezeAt + jitter * (float) grain * 2.0f : (float) (start - lookback) + jitter * (float) grain;
            for (int k = 0; k < grain && start + k < N; ++k)
            {
                const float w = 0.5f - 0.5f * std::cos (kTwoPi * (float) k / (float) grain);
                const float rp = readStart + (float) k * gr;
                const int i0 = (int) std::floor (rp);
                if (i0 < 0 || i0 + 1 >= N) continue;
                const float fr = rp - (float) i0;
                out[(size_t) (start + k)] += (src[(size_t) i0] * (1.0f - fr) + src[(size_t) i0 + 1] * fr) * w;
            }
        }
        const float norm = 1.0f / std::max (1.0f, (float) grain / interval * 0.6f);
        for (auto& v : out) v *= norm * 1.2f;
    }
    if (fb > 0.0f && s.mode != 3)
    {
        const int D = std::max (16, grain);
        for (int i = D; i < N; ++i) out[(size_t) i] += out[(size_t) (i - D)] * fb * 0.7f;
    }
    b = out;
}

// 63 tap Hilbert transformer for the frequency shifter
void hilbert (const std::vector<float>& in, std::vector<float>& quad, std::vector<float>& delayed)
{
    constexpr int T = 63, H = T / 2;
    float h[T];
    for (int n = 0; n < T; ++n)
    {
        const int k = n - H;
        const float w = 0.54f - 0.46f * std::cos (kTwoPi * (float) n / (float) (T - 1));
        h[n] = (k % 2 == 0) ? 0.0f : (2.0f / ((float) kPi * (float) k)) * w;
    }
    const int N = (int) in.size();
    quad.assign ((size_t) N, 0.0f); delayed.assign ((size_t) N, 0.0f);
    for (int i = 0; i < N; ++i)
    {
        float a = 0.0f;
        for (int n = 0; n < T; ++n) { const int j = i - n; if (j >= 0) a += h[n] * in[(size_t) j]; }
        quad[(size_t) i] = a;
        delayed[(size_t) i] = i - H >= 0 ? in[(size_t) (i - H)] : 0.0f;
    }
}

void fxWarp (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const int N = (int) b.size();
    const float amount = P (0), freq = P (1), shape = P (2), drive = db2lin (P (3)), release = P (4);
    float ph = 0.0f;
    if (s.mode == 3)   // frequency shifter (single sideband)
    {
        std::vector<float> q, d;
        hilbert (b, q, d);
        for (int i = 0; i < N; ++i)
        {
            ph += freq / (float) sr; ph -= std::floor (ph);
            const float c = std::cos (kTwoPi * ph), sn = std::sin (kTwoPi * ph);
            const float up = d[(size_t) i] * c - q[(size_t) i] * sn;
            b[(size_t) i] = d[(size_t) i] * (1.0f - amount) + up * amount * drive;
        }
        return;
    }
    if (s.mode == 2)   // vocoder: the layer modulates a saw carrier
    {
        constexpr int B = 12;
        Svf mod[B], car[B];
        float env[B] = {};
        const float rel = std::exp (-1.0f / ((0.002f + release * 0.08f) * (float) sr));
        for (int k = 0; k < B; ++k)
        {
            const float f = 90.0f * std::pow (9000.0f / 90.0f, (float) k / (float) (B - 1));
            mod[k].set (sr, f, 6.0f); car[k].set (sr, f, 6.0f);
        }
        std::vector<float> out ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            ph += freq / (float) sr; ph -= std::floor (ph);
            const float saw = 2.0f * ph - 1.0f, sq = ph < 0.5f ? 1.0f : -1.0f;
            const float carrier = saw * (1.0f - shape) + sq * shape;
            float acc = 0.0f;
            for (int k = 0; k < B; ++k)
            {
                float l, bp, h;
                mod[k].run (b[(size_t) i] * drive, l, bp, h);
                env[k] = std::max (std::fabs (bp), env[k] * rel);
                float l2, bp2, h2;
                car[k].run (carrier, l2, bp2, h2);
                acc += bp2 * env[k];
            }
            out[(size_t) i] = acc * 0.22f;
        }
        for (int i = 0; i < N; ++i) b[(size_t) i] = b[(size_t) i] * (1.0f - amount) + out[(size_t) i] * amount;
        return;
    }
    for (int i = 0; i < N; ++i)
    {
        ph += freq / (float) sr; ph -= std::floor (ph);
        float c = std::sin (kTwoPi * ph);
        c = c * (1.0f - shape) + (c >= 0.0f ? 1.0f : -1.0f) * shape;
        const float x = b[(size_t) i] * drive;
        float y;
        if (s.mode == 0)   // analog: diode ring modulator
        {
            const float a = x + c * 0.5f, d = x - c * 0.5f;
            auto diode = [] (float v) { return v >= 0.0f ? v * v * 0.5f : 0.0f; };
            y = (diode (a) - diode (d)) * 2.0f;
        }
        else y = x * c;
        b[(size_t) i] = b[(size_t) i] * (1.0f - amount) + y * amount;
    }
}

void fxFilterbank (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float f1 = P (0), reso = P (1), resp = P (2), anti = P (3), drive = P (4);
    const float f2 = f1 * std::pow (2.0f, P (5) / 12.0f);
    const float q = 0.55f + reso * 11.0f;
    const bool mirror = s.mode >= 3;
    const int kind = s.mode % 3;   // 0 parallel, 1 series, 2 blend
    Svf a, c; a.set (sr, f1, q); c.set (sr, f2, q);
    const float pre = 1.0f + drive * 5.0f;
    for (auto& v : b)
    {
        const float x = v;
        const float xd = drive > 0.0f ? std::tanh (x * pre) / std::max (1.0f, pre * 0.6f) : x;
        float l1, b1, h1, l2, b2, h2;
        a.run (xd, l1, b1, h1);
        float y;
        if (kind == 1)
        {
            c.run (l1, l2, b2, h2);
            y = mirror ? h2 : l2;
        }
        else
        {
            c.run (xd, l2, b2, h2);
            const float second = mirror ? h2 : l2;
            y = kind == 0 ? (l1 * (1.0f - resp) + second * resp) * 1.4f : (l1 + (second - l1) * resp);
        }
        v = (y - x * anti) / (1.0f + reso * 2.5f);
    }
}

void fxConsole (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    static const float qs[4] = { 0.5f, 1.0f, 2.2f, 5.0f };
    const float q = qs[s.mode % 4];
    const bool eqFirst = s.mode >= 4;
    Bell lo, hi;
    lo.set (sr, P (0), P (1), q); hi.set (sr, P (2), P (3), q);
    const float drive = 1.0f + P (4) * 4.0f, age = P (5);
    OnePole ag; ag.setLp (sr, 16000.0f * std::pow (0.35f, age));
    auto sat = [&] (float x) { return std::tanh (x * drive + 0.05f * age) / drive * (1.0f + 0.3f * (drive - 1.0f)); };
    for (auto& v : b)
    {
        float y = v;
        if (eqFirst) { y = hi.process (lo.process (y)); y = sat (y); }
        else { y = sat (y); y = hi.process (lo.process (y)); }
        v = ag.lp (y);
    }
    dcBlock (b);
}

void fxWaveguide (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float pitch = P (0), decayMs = P (1), dampHz = P (2), detune = P (3), excite = P (4), drive = P (5);
    const int N = (int) b.size();
    struct Res { DL d; OnePole damp; float len = 100, g = 0.9f, level = 1.0f; float sign = 1.0f; };
    std::vector<Res> rs;
    auto add = [&] (float hz, float level, float sign)
    {
        Res r;
        r.len = std::max (4.0f, (float) sr / std::max (hz, 20.0f));
        r.d.init ((int) r.len + 8);
        r.damp.setLp (sr, dampHz);
        r.g = std::min (0.9995f, std::pow (10.0f, -3.0f * r.len / ((float) sr * decayMs * 0.001f)));
        r.level = level; r.sign = sign;
        rs.push_back (std::move (r));
    };
    const float dt = std::pow (2.0f, detune / 1200.0f);
    switch (s.mode)
    {
        case 0: add (pitch, 1.0f, 1.0f); break;
        case 1: add (pitch, 1.0f, -1.0f); break;
        case 2: add (pitch / dt, 0.7f, 1.0f); add (pitch * dt, 0.7f, 1.0f); break;
        case 3: add (pitch, 1.0f, 1.0f); add (pitch * 1.5f / dt, 0.7f, 1.0f); break;
        default: add (pitch, 1.0f, 1.0f); add (pitch * 2.0f * dt, 0.7f, 1.0f); break;
    }
    std::vector<float> out ((size_t) N, 0.0f);
    for (int i = 0; i < N; ++i)
    {
        const float x = b[(size_t) i] * (0.2f + excite * 1.8f);
        float acc = 0.0f;
        for (auto& r : rs)
        {
            const float y = r.d.tap (r.len - 1.0f);
            float fbv = r.damp.lp (y) * r.g * r.sign;
            if (drive > 0.0f) fbv = std::tanh (fbv * (1.0f + drive * 3.0f)) / (1.0f + drive * 3.0f * 0.5f) * (1.0f + drive);
            r.d.push (x + fbv);
            acc += y * r.level;
        }
        out[(size_t) i] = acc * 0.3f;
    }
    b = out;
}

void fxSpectral (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    constexpr int W = 1024, HOP = 256, BINS = W / 2 + 1;
    const float amount = P (0), tilt = P (1) / 100.0f, shift = P (2), lo = P (3), hi = P (4), floorv = P (5);
    const int N = (int) b.size();
    std::vector<float> in ((size_t) N + 2 * W, 0.0f), out ((size_t) N + 2 * W, 0.0f);
    for (int i = 0; i < N; ++i) in[(size_t) i + W] = b[(size_t) i];
    std::vector<float> win (W);
    for (int i = 0; i < W; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) W);
    Rng rng (0x59ec7u);
    std::vector<Cx> fr (W);
    std::vector<double> frozen (BINS, 0.0);
    bool haveFrozen = false;
    const int freezeFrame = (int) ((0.05f + amount * 0.5f) * (float) N / HOP);
    const float ratio = std::pow (2.0f, shift / 12.0f);
    const int loBin = (int) (std::pow (clampf (lo, 0.0f, 1.0f), 2.0f) * 0.25f * BINS);
    const int hiBin = BINS - (int) (std::pow (clampf (hi, 0.0f, 1.0f), 2.0f) * 0.9f * BINS);
    int frame = 0;
    for (int pos = 0; pos + W <= (int) in.size(); pos += HOP, ++frame)
    {
        for (int i = 0; i < W; ++i) fr[(size_t) i] = in[(size_t) (pos + i)] * win[(size_t) i];
        fft (fr, false);
        std::vector<double> mag (BINS), ph (BINS);
        double mx = 1e-9;
        for (int k = 0; k < BINS; ++k) { mag[(size_t) k] = std::abs (fr[(size_t) k]); ph[(size_t) k] = std::arg (fr[(size_t) k]); mx = std::max (mx, mag[(size_t) k]); }
        std::vector<double> nm (BINS, 0.0), np = ph;
        // magnitude processing
        for (int k = 0; k < BINS; ++k)
        {
            const double f = (double) k * sr / W;
            double m = mag[(size_t) k];
            if (s.mode == 0)
            {
                const int src = (int) std::lround ((double) k / ratio);
                m = (src >= 0 && src < BINS) ? mag[(size_t) src] : 0.0;
                m *= std::pow (2.0, tilt * 4.0 * std::log2 (std::max (f, 20.0) / 1000.0) * 0.5);
                if (k < loBin || k > hiBin) m = 0.0;
                m = mag[(size_t) k] * (1.0 - amount) + m * amount;
            }
            else if (s.mode == 1)
            {
                if (frame <= freezeFrame || ! haveFrozen) frozen[(size_t) k] = mag[(size_t) k];
                m = frame >= freezeFrame ? frozen[(size_t) k] : mag[(size_t) k];
            }
            else if (s.mode == 2)
            {
                const double th = mx * (0.002 + amount * amount * 0.25);
                m = m < th ? 0.0 : m;
            }
            if (floorv > 0.0f && m < mx * floorv * 0.1) m = 0.0;
            nm[(size_t) k] = m;
        }
        if (s.mode == 1 && frame >= freezeFrame) haveFrozen = true;
        // phase processing
        for (int k = 0; k < BINS; ++k)
        {
            if (s.mode == 3) np[(size_t) k] = 0.0;                                    // robot
            else if (s.mode == 4) np[(size_t) k] = (rng.uni() * 2.0 - 1.0) * kPi;     // whisper
            else if (s.mode == 1 && frame >= freezeFrame) np[(size_t) k] = (rng.uni() * 2.0 - 1.0) * kPi;
        }
        if (s.mode == 3 || s.mode == 4)
            for (int k = 0; k < BINS; ++k) nm[(size_t) k] = mag[(size_t) k] * amount + (s.mode == 4 ? mag[(size_t) k] * (1.0 - amount) * 0.0 : 0.0) + nm[(size_t) k] * 0.0;
        for (int k = 0; k < BINS; ++k)
        {
            const Cx c = std::polar (nm[(size_t) k], np[(size_t) k]);
            fr[(size_t) k] = c;
            if (k > 0 && k < W / 2) fr[(size_t) (W - k)] = std::conj (c);
        }
        fr[0] = Cx (fr[0].real(), 0.0); fr[(size_t) W / 2] = Cx (fr[(size_t) W / 2].real(), 0.0);
        fft (fr, true);
        for (int i = 0; i < W; ++i) out[(size_t) (pos + i)] += (float) fr[(size_t) i].real() * win[(size_t) i];
    }
    const float norm = 1.0f / 1.5f;
    for (int i = 0; i < N; ++i)
    {
        float y = out[(size_t) i + W] * norm;
        if (s.mode == 3 || s.mode == 4) y = y * amount + b[(size_t) i] * (1.0f - amount);
        b[(size_t) i] = y;
    }
}


// ============================================================ the newer set ==
double dataOr (const FxSlot& s, size_t i, double def) { return i < s.data.size() ? (double) s.data[i] : def; }

// general biquad (RBJ) for the equalizer, the finisher and the multiband crossovers
struct Sec
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    double mag (double w) const
    {
        const Cx e1 = std::polar (1.0, -w), e2 = std::polar (1.0, -2.0 * w);
        return std::abs ((b0 + b1 * e1 + b2 * e2) / (1.0 + a1 * e1 + a2 * e2));
    }
};

enum Kind { kPeak, kLowShelf, kHighShelf, kLowPass, kHighPass, kNotch, kLowPass1, kHighPass1 };

Sec makeSec (int kind, double sr, double f, double gainDb, double q)
{
    f = std::min (std::max (f, 8.0), sr * 0.49);
    q = std::max (q, 0.1);
    Sec s;
    if (kind == kLowPass1 || kind == kHighPass1)
    {
        const double K = std::tan (kPi * f / sr);
        const double a = (K - 1.0) / (K + 1.0);
        if (kind == kLowPass1) { s.b0 = K / (1.0 + K); s.b1 = s.b0; }
        else { s.b0 = 1.0 / (1.0 + K); s.b1 = -s.b0; }
        s.a1 = a;
        return s;
    }
    const double w0 = 2.0 * kPi * f / sr, cw = std::cos (w0), sw = std::sin (w0);
    const double A = std::pow (10.0, gainDb / 40.0), al = sw / (2.0 * q);
    double B0, B1, B2, A0, A1, A2;
    switch (kind)
    {
        case kLowShelf:
        {
            const double sq = 2.0 * std::sqrt (A) * al;
            B0 = A * ((A + 1) - (A - 1) * cw + sq); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sq);
            A0 = (A + 1) + (A - 1) * cw + sq; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sq; break;
        }
        case kHighShelf:
        {
            const double sq = 2.0 * std::sqrt (A) * al;
            B0 = A * ((A + 1) + (A - 1) * cw + sq); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sq);
            A0 = (A + 1) - (A - 1) * cw + sq; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sq; break;
        }
        case kLowPass:  B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = (1 - cw) / 2; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        case kHighPass: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        case kNotch:    B0 = 1; B1 = -2 * cw; B2 = 1; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        default:        B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A; break;
    }
    s.b0 = B0 / A0; s.b1 = B1 / A0; s.b2 = B2 / A0; s.a1 = A1 / A0; s.a2 = A2 / A0;
    return s;
}

// ---- Equalizer: the band model, sections and combs
struct EqBandV { bool on = false; int type = 0; double hz = 1000.0, db = 0.0, q = 1.0, fall = 0.5; int harm = 0, hset = 0; };
struct ESec { int kind; double f, g, q; };   // 0 peak, 1 low shelf, 2 high shelf, 3 high pass, 4 low pass, 5 band pass, 6 notch, 7 all-pass, 8 / 9 low / high pass 6 dB, 10 / 11 low / high shelf 6 dB

// the sections of the old two-band-per-type layout were replaced; data of the first version has 8 bands of 6 values
std::vector<float> eqNewLayout (const std::vector<float>& d)
{
    const size_t need = (size_t) kEqBands * kEqStride;
    if (d.size() == 48)    // first version: on, type (0 bell, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut, 5 notch), freq, gain, q, slope (0 auto, 1 = 6, 2 = 12, 3 = 18, 4 = 24 dB)
    {
        std::vector<float> v (need, 0.0f);
        for (int b = 0; b < 24; ++b) { v[(size_t) (b * kEqStride + 2)] = 1000.0f; v[(size_t) (b * kEqStride + 4)] = 1.0f; v[(size_t) (b * kEqStride + 6)] = 0.5f; }
        for (int b = 0; b < 8; ++b)
        {
            const float* o = &d[(size_t) (b * 6)];
            const int ty = (int) std::lround (o[1]), sl = (int) std::lround (o[5]);
            int nt = EqBell;
            if (ty == 1) nt = EqLowShelf; else if (ty == 2) nt = EqHighShelf; else if (ty == 5) nt = EqNotch;
            else if (ty == 3) nt = sl == 1 ? EqLowCut6 : (sl >= 3 ? EqLowCut24 : EqLowCut12);
            else if (ty == 4) nt = sl == 1 ? EqHighCut6 : (sl >= 3 ? EqHighCut24 : EqHighCut12);
            float* n = &v[(size_t) (b * kEqStride)];
            n[0] = o[0]; n[1] = (float) nt; n[2] = o[2]; n[3] = o[3]; n[4] = o[4];
        }
        return v;
    }
    std::vector<float> v = d;
    v.resize (need, 0.0f);
    return v;
}

std::vector<EqBandV> eqBandsOf (const std::vector<float>& data)
{
    const auto d = eqNewLayout (data);
    std::vector<EqBandV> out;
    for (int b = 0; b < kEqBands; ++b)
    {
        const float* o = &d[(size_t) (b * kEqStride)];
        EqBandV x;
        x.on = o[0] > 0.5f;
        x.type = std::min (std::max ((int) std::lround (o[1]), 0), kEqTypes - 1);
        x.hz = clampf (o[2], 20.0f, 20000.0f); x.db = clampf (o[3], -24.0f, 24.0f); x.q = clampf (o[4], 0.1f, 30.0f);
        x.harm = std::min (std::max ((int) std::lround (o[5]), 0), 16); x.fall = clampf (o[6], 0.0f, 1.0f); x.hset = std::min (std::max ((int) std::lround (o[7]), 0), 2);
        out.push_back (x);
    }
    return out;
}

std::vector<ESec> eqSections (const EqBandV& b, const EqScale& sc, double sr)
{
    std::vector<ESec> s;
    const double f = std::min (std::max (b.hz * sc.shift, 10.0), sr * 0.45), g = std::min (std::max (b.db * sc.gain, -36.0), 36.0), q = std::min (std::max (b.q * sc.q, 0.05), 40.0);
    const double qq = q * 1.4142;
    switch (b.type)
    {
        case 0: s.push_back ({ 0, f, g, q }); break;
        case 1: s.push_back ({ 1, f, g, q }); break;
        case 2: s.push_back ({ 2, f, g, q }); break;
        case 3: s.push_back ({ 3, f, 0, q }); break;
        case 4: s.push_back ({ 3, f, 0, qq * 0.5412 }); s.push_back ({ 3, f, 0, qq * 1.3066 }); break;
        case 5: s.push_back ({ 4, f, 0, q }); break;
        case 6: s.push_back ({ 4, f, 0, qq * 0.5412 }); s.push_back ({ 4, f, 0, qq * 1.3066 }); break;
        case 7: s.push_back ({ 5, f, g, q }); break;
        case 8: s.push_back ({ 6, f, 0, q }); break;
        case 9: s.push_back ({ 1, f, -g * 0.5, 0.5 }); s.push_back ({ 2, f, g * 0.5, 0.5 }); break;
        case 10: s.push_back ({ 7, f, 0, q }); break;
        case 13: for (double k : { 0.5098, 0.6013, 0.9, 2.5629 }) s.push_back ({ 3, f, 0, qq * k }); break;
        case 14: for (double k : { 0.5098, 0.6013, 0.9, 2.5629 }) s.push_back ({ 4, f, 0, qq * k }); break;
        case 15: s.push_back ({ 9, f, 0, q }); break;
        case 16: s.push_back ({ 8, f, 0, q }); break;
        case 17: s.push_back ({ 10, f, g, q }); break;
        case 18: s.push_back ({ 11, f, g, q }); break;
        case 19: s.push_back ({ 1, f, g * 0.5, q }); s.push_back ({ 1, f, g * 0.5, q }); break;
        case 20: s.push_back ({ 2, f, g * 0.5, q }); s.push_back ({ 2, f, g * 0.5, q }); break;
        case 21: s.push_back ({ 6, f, 0, q }); s.push_back ({ 6, f, 0, q }); break;
        case 22: s.push_back ({ 5, f, g * 0.5, q }); s.push_back ({ 5, f, g * 0.5, q }); break;
        case 23: { const double r = std::min (std::max (std::pow (2.0, 0.5 / q), 1.01), 8.0); s.push_back ({ 3, std::max (10.0, f / r), 0, 0.7071 }); s.push_back ({ 4, std::min (sr * 0.45, f * r), 0, 0.7071 }); break; }
        case 24: { double hg = g; for (double k : { 1.0, 2.5, 3.6 }) { if (f * k <= sr * 0.45) s.push_back ({ 0, f * k, hg, q }); hg *= 0.8; } break; }
        default: break;     // the combs have no sections
    }
    if (eqHasHarmonics (b.type) && b.harm > 0)
    {
        const double fall = 0.4 + 0.6 * b.fall;
        double hg = g;
        for (int h = 1; h <= b.harm; ++h)
        {
            int k = h + 1;
            if (b.hset == 1) k = 2 * h + 1;
            if (b.hset == 2) k = 2 * h;
            hg *= fall;
            const double hf = f * k;
            if (hf > sr * 0.45) break;
            s.push_back (b.type == 8 ? ESec { 6, hf, 0, q } : ESec { b.type == 7 ? 5 : 0, hf, hg, q });
        }
    }
    return s;
}

Sec eqMakeSec (const ESec& e, double sr)
{
    Sec o;
    const double w0 = 2.0 * kPi * e.f / sr, cw = std::cos (w0), sw = std::sin (w0), al = sw / (2.0 * e.q), A = std::pow (10.0, e.g / 40.0);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (e.kind)
    {
        case 0: b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; break;
        case 1: { const double t = 2 * std::sqrt (A) * al; b0 = A * ((A + 1) - (A - 1) * cw + t); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - t);
                  a0 = (A + 1) + (A - 1) * cw + t; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - t; break; }
        case 2: { const double t = 2 * std::sqrt (A) * al; b0 = A * ((A + 1) + (A - 1) * cw + t); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - t);
                  a0 = (A + 1) - (A - 1) * cw + t; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - t; break; }
        case 3: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
        case 4: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
        case 5: { const double gl = std::pow (10.0, e.g / 20.0); b0 = al * gl; b2 = -al * gl; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break; }
        case 6: b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
        case 8: case 9: case 10: case 11:
        {
            const double K = std::tan (w0 * 0.5), V = std::pow (10.0, e.g / 20.0);
            a0 = 1 + K; a1 = K - 1;
            if (e.kind == 8) { b0 = K; b1 = K; } else if (e.kind == 9) { b0 = 1; b1 = -1; }
            else if (e.kind == 10) { b0 = 1 + V * K; b1 = V * K - 1; } else { b0 = V + K; b1 = K - V; }
            break;
        }
        default: b0 = 1 - al; b1 = -2 * cw; b2 = 1 + al; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
    }
    o.b0 = b0 / a0; o.b1 = b1 / a0; o.b2 = b2 / a0; o.a1 = a1 / a0; o.a2 = a2 / a0;
    return o;
}

struct CombV { double gain, delay; bool feedback; };
CombV eqComb (const EqBandV& b, const EqScale& sc, double sr)
{
    const double g = std::min (std::max (b.db * sc.gain, -36.0), 36.0), amt = 1.0 - std::pow (10.0, -std::fabs (g) / 20.0);
    const double f = std::min (std::max (b.hz * sc.shift, 10.0), sr * 0.45);
    return { (g < 0.0 ? -amt : amt) * (b.type == EqCombFb ? 0.97 : 1.0), std::min (std::max (sr / f, 2.0), 4000.0), b.type == EqCombFb };
}

void fxEqualizer (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    EqScale sc = eqScale (s);
    (void) P;
    const auto bands = eqBandsOf (s.data);
    std::vector<Sec> secs;
    std::vector<CombV> combs;
    for (auto& x : bands)
    {
        if (! x.on) continue;
        if (eqIsComb (x.type)) { combs.push_back (eqComb (x, sc, sr)); continue; }
        for (auto& e : eqSections (x, sc, sr)) secs.push_back (eqMakeSec (e, sr));
    }
    if (! secs.empty()) for (auto& v : b) { float y = v; for (auto& c : secs) y = c.process (y); v = y; }
    for (auto& c : combs)
    {
        std::vector<float> line (4096, 0.0f);
        int w = 0;
        for (auto& v : b)
        {
            const double rp = (double) w - c.delay;
            const double rp0 = std::floor (rp), fr = rp - rp0;
            const int i0 = ((int) rp0 % 4096 + 4096) % 4096, i1 = (i0 + 1) % 4096;
            const float d = (float) (line[(size_t) i0] * (1.0 - fr) + line[(size_t) i1] * fr);
            const float y = v + (float) c.gain * d;
            line[(size_t) w] = c.feedback ? y : v;
            w = (w + 1) % 4096;
            v = y;
        }
    }
    const float og = (float) sc.out;
    if (og != 1.0f) for (auto& v : b) v *= og;
}

// ---- filters: the 46 models of njohrr's filter effect (modes 0..29 are the synth filters, 30..45 the analog models), one mono channel
inline float sclip (float x) { return x / (1.0f + std::fabs (x)); }

struct FilterCore
{
    float F[16] = {};
    std::vector<float> line = std::vector<float> (2048, 0.0f);
    int w = 0;
    double ph = 0.0;
    double sr = 44100.0;
    float scream = 0.0f;

    float onePole (int i, float x, float g)
    {
        const float gg = g / (1.0f + g), v = (x - F[i]) * gg, lp = v + F[i];
        F[i] = lp + v;
        return lp;
    }
    float svf (int i, float x, float g, float k, int mode)      // 0 LP, 1 BP, 2 HP, 3 notch, 4 allpass
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - F[i + 1], v1 = a1 * F[i] + a2 * v3, v2 = F[i + 1] + a2 * F[i] + a3 * v3;
        F[i] = 2.0f * v1 - F[i]; F[i + 1] = 2.0f * v2 - F[i + 1];
        if (mode == 1) return v1 * k;
        if (mode == 2) return x - k * v1 - v2;
        if (mode == 3) return x - k * v1;
        if (mode == 4) return x - 2.0f * k * v1;
        return v2;
    }
    float satSvf (int i, float x, float g, float kr, float sat, int mode)      // Korg35: the damping grows with the band level
    {
        const float a = std::fabs (F[i]) * sat;
        const float k = 2.0f - kr + kr * (1.0f - 1.0f / std::sqrt (1.0f + a * a));
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - F[i + 1], v1 = a1 * F[i] + a2 * v3, v2 = F[i + 1] + a2 * F[i] + a3 * v3;
        F[i] = 2.0f * v1 - F[i]; F[i + 1] = 2.0f * v2 - F[i + 1];
        if (mode == 1) return x - k * v1 - v2;
        if (mode == 2) return v1;
        return v2;
    }
    static float ota (float d) { return sclip (d * 0.5f) * 2.0f; }
    float otaPole (int i, float x, float g)
    {
        const float gg = g / (1.0f + g), v = ota (x - F[i]) * gg, lp = v + F[i];
        F[i] = lp + v;
        return lp;
    }
    float limSvf (int i, float x, float g, float k, float lim, float asym, int mode)   // integrators are limited (Polivoks, SEM, Steiner-Parker)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - F[i + 1], v1 = a1 * F[i] + a2 * v3, v2 = F[i + 1] + a2 * F[i] + a3 * v3;
        float n1 = 2.0f * v1 - F[i], n2 = 2.0f * v2 - F[i + 1];
        n1 = sclip (n1 / lim + asym * n1 * n1 / (lim * lim)) * lim;
        n2 = sclip (n2 / (lim * 1.6f)) * lim * 1.6f;
        F[i] = n1; F[i + 1] = n2;
        if (mode == 1) return v1 * k;
        if (mode == 2) return x - k * v1 - v2;
        if (mode == 3) return x - k * v1;
        return v2;
    }
    static float vowel (int v, int f)
    {
        static const float t[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        return t[std::min (std::max (v, 0), 4)][f];
    }
    float combRead (float dly)
    {
        const int di = (int) dly;
        const float fr = dly - (float) di;
        return line[(size_t) ((w - di) & 2047)] * (1.0f - fr) + line[(size_t) ((w - di - 1) & 2047)] * fr;
    }

    // one sample: g = tan(pi fc / sr), k = 2 - 1.96 res
    float process (float x, float g, float k, float res, float fc, int ft)
    {
        const float srf = (float) sr;
        switch (ft)
        {
            case 0:  return svf (2, svf (0, x, g, k, 0), g, 1.2f, 0);
            case 1:  return svf (0, x, g, k, 0);
            case 2:  return svf (0, x, g, k, 2);
            case 3:  return svf (0, x, g, k, 1);
            case 4:  return onePole (0, x, g);
            case 5:  return svf (2, onePole (0, x, g), g, k, 0);
            case 6:  return x - onePole (0, x, g);
            case 7:  return svf (2, x - onePole (0, x, g), g, k, 2);
            case 8:  return svf (2, svf (0, x, g, k, 2), g, 1.2f, 2);
            case 9:  return svf (2, svf (0, x, g, k, 1), g, k, 1);
            case 10: return svf (0, x, g, k, 3);
            case 11: return svf (2, svf (0, x, g, k, 3), g, k, 3);
            case 12: return x + res * 4.0f * svf (0, x, g, 0.6f, 1);
            case 13: return x + res * 3.0f * svf (0, x, g, 1.4f, 0);
            case 14: return x + res * 3.0f * svf (0, x, g, 1.4f, 2);
            case 15: return svf (0, x, g, k, 4);
            case 16: case 17: case 18:
            {
                float kr = res * 3.9f;
                if (ft == 17) kr = res * 3.2f;
                if (ft == 18) kr = res * 3.6f;
                const float u = sclip (x - kr * F[4]);
                const float y1 = onePole (0, u, g), y2 = onePole (1, y1, g), y3 = onePole (2, y2, g);
                if (ft == 18) { F[4] = y3; return y3 * (1.0f + res); }
                const float y4 = onePole (3, y3, g);
                F[4] = y4;
                if (ft == 17) return (y3 + y4) * 0.5f;
                return y4 * (1.0f + 0.4f * kr);
            }
            case 19: { const float t = svf (0, sclip (x * 2.0f), g, k, 0); return svf (2, sclip (t * 1.5f), g, 1.2f, 0) * 1.3f; }
            case 20: case 21:
            {
                const float d = combRead (std::min (std::max (srf / std::max (fc, 20.0f), 2.0f), 2040.0f));
                float fb = res * 0.97f;
                if (ft == 21) fb = -fb;
                const float yc = x + fb * d;
                line[(size_t) w] = yc;
                return yc * 0.7f;
            }
            case 22:
            {
                float a = x + res * 0.85f * F[8];
                for (int n = 0; n < 4; ++n) a = 2.0f * onePole (n, a, g) - a;
                F[8] = a;
                return 0.5f * (x + a);
            }
            case 23:
            {
                const float p = clampf (std::log (std::max (fc, 100.0f) / 100.0f) / std::log (30.0f), 0.0f, 1.0f) * 4.0f;
                const int v0 = std::min (std::max ((int) p, 0), 3);
                const float vf = p - (float) v0;
                const float kq = 2.0f - 1.96f * clampf (0.5f + res * 0.45f, 0.0f, 0.98f);
                float acc = 0.0f;
                const float amp[3] = { 1.0f, 0.7f, 0.5f };
                for (int f = 0; f < 3; ++f)
                {
                    const float hz = vowel (v0, f) * (1.0f - vf) + vowel (v0 + 1, f) * vf;
                    acc += svf (f * 2, x, (float) std::tan (kPi * (double) hz / sr), kq, 1) * amp[f];
                }
                return acc * 1.4f;
            }
            case 24: case 25: case 26: case 27:
            {
                const float kr = res * 3.9f;
                const float u = sclip (x * 1.2f - kr * F[4]);
                const float y1 = onePole (0, u, g), y2 = onePole (1, y1, g), y3 = onePole (2, y2, g), y4 = onePole (3, y3, g);
                F[4] = y4;
                const float mk = 1.1f * (1.0f + 0.4f * kr);
                return (ft == 24 ? y1 : (ft == 25 ? y2 : (ft == 26 ? y3 : y4))) * mk;
            }
            case 28: case 29:
            {
                const float sweep = 1.0f + 0.5f * (float) std::sin (ph * 2.0 * kPi);
                const float d = combRead (std::min (std::max (srf / std::max (fc, 20.0f) * sweep, 2.0f), 2040.0f));
                float fb = res * 0.95f;
                if (ft == 29) fb = -fb;
                const float yc = x + fb * d;
                line[(size_t) w] = yc;
                return yc * 0.7f;
            }
            case 30: case 31: return satSvf (0, x, g, res * 1.96f, 1.4f, ft == 31 ? 1 : 0);
            case 32:
            {
                const float sc = scream, yp = F[4];
                const float fb = sclip (yp * 2.0f + 0.25f * yp * yp);
                const float u = sclip (x * (1.0f + 0.6f * sc) - sc * 3.0f * fb);
                const float y1 = satSvf (0, u, g, res * 1.5f, 1.4f, 0);
                const float y2 = svf (2, y1, g, 1.2f, 0);
                F[4] = y2;
                return y2 * (1.0f + 0.3f * sc);
            }
            case 33: case 34: case 35:
            {
                const float xi = x * 1.3f + 0.04f * x * x;
                const float kp = std::max (0.03f, 2.0f - 1.97f * res);
                return limSvf (0, xi, g, kp, 0.9f, 0.18f, ft == 33 ? 0 : (ft == 34 ? 1 : 2)) * 1.25f;
            }
            case 36: case 37: case 38:
            {
                const float y4p = F[4], y3p = F[5];
                const float kr = res * (ft == 37 ? 4.2f : 4.0f);
                float fbv = y4p;
                if (ft == 37) fbv = y4p + 0.15f * (y3p - y4p);
                if (ft == 38) fbv = y4p - onePole (8, y4p, g * 0.15f);
                const float u = ota (x * (ft == 37 ? 1.1f : 1.0f) - kr * fbv);
                const float y1 = otaPole (0, u, g), y2 = otaPole (1, y1, g), y3 = otaPole (2, y2, g), y4 = otaPole (3, y3, g);
                F[4] = y4; F[5] = y3;
                if (ft == 37) return y4 * (1.0f + 0.5f * kr);
                if (ft == 38) return y4 * (1.0f + 0.15f * kr);
                return y4 * (1.0f + 0.3f * kr);
            }
            case 39: case 40: case 41: case 42:
                return limSvf (0, x, g, 2.0f - 1.8f * res, 3.0f, 0.0f, ft == 39 ? 0 : (ft == 40 ? 1 : (ft == 41 ? 3 : 2)));
            case 43:
            {
                const float kr = res * 3.4f;
                const float y1p = F[4], y2p = F[5], y3p = F[6], y4p = F[7];
                const float xi = x * 1.3f - kr * y4p;
                const float u = sclip (xi + 0.12f * xi * xi);
                const float y1 = onePole (0, u + 0.3f * (y2p - y1p), g);
                const float y2 = onePole (1, y1 + 0.3f * (y3p - y2p), g * 0.9f);
                const float y3 = onePole (2, y2 + 0.3f * (y4p - y3p), g * 0.8f);
                const float y4 = onePole (3, y3, g * 0.7f);
                F[4] = y1; F[5] = y2; F[6] = y3; F[7] = y4;
                return y4 * (1.0f + 0.35f * kr);
            }
            default:
            {
                const float kq = std::max (0.04f, 2.0f - 1.96f * res);
                return limSvf (0, x * 1.1f, g, kq, 1.4f, 0.0f, ft == 44 ? 0 : 2) * 1.1f;
            }
        }
    }
    void advance() { w = (w + 1) & 2047; ph += 0.3 / sr; if (ph >= 1.0) ph -= 1.0; }
};

void fxFilters (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float base = P (0), reso = clampf (P (1), 0.0f, 1.0f), drive = clampf (P (2), 0.0f, 1.0f), octs = P (3);
    const float tau = P (4) * 0.001f * (float) sr;
    const float decay = std::exp (-1.0f / std::max (1.0f, tau));
    const int ft = std::min (std::max (s.mode, 0), kFilterModes - 1);
    const bool inv = dataOr (s, 0, 0.0) > 0.5;
    const float gd = 1.0f + 8.0f * drive, k = 2.0f - 1.96f * reso;
    const bool sweep = std::fabs (octs) > 0.02f;
    FilterCore core;
    core.sr = sr;
    core.scream = drive;
    float env = 1.0f, g = 0.0f, fc = base;
    for (size_t i = 0; i < b.size(); ++i)
    {
        if (sweep || i == 0)
        {
            fc = clampf (base * std::pow (2.0f, octs * env), 15.0f, (float) sr * 0.45f);
            g = (float) std::tan (kPi * (double) fc / sr);
        }
        env *= decay;
        float x = b[i];
        if (gd > 1.01f && ft != 32) x = sclip (x * gd);
        const float y = core.process (x, g, k, reso, fc, ft);
        core.advance();
        b[i] = inv ? -y : y;
    }
}

void fxTransientShaper (const FxSlot&, const Param& P, std::vector<float>& b, double sr)
{
    const float speed = 0.4f * std::pow (10.0f, P.n (2));
    auto coef = [&] (double ms) { return (float) std::exp (-1.0 / (ms * speed * 0.001 * sr)); };
    const float fa = coef (0.5), fr = coef (15.0), sa = coef (20.0), sr_ = coef (120.0);
    const float atk = P (0) * 12.0f, duck = P (1) * 20.0f;
    float ef = 0, es = 0;
    for (float& v : b)
    {
        const float ax = std::fabs (v);
        ef = ax > ef ? fa * ef + (1 - fa) * ax : fr * ef + (1 - fr) * ax;
        es = ax > es ? sa * es + (1 - sa) * ax : sr_ * es + (1 - sr_) * ax;
        const float d = clampf ((ef - es) / (es + 1e-4f), -1.0f, 1.0f);
        v *= db2lin ((atk - duck) * std::max (0.0f, d));
    }
}

// ---- curve shaper
void fxCurveShaper (const FxSlot& s, const Param& P, std::vector<float>& b, double)
{
    const float amount = P (0);
    const int N = (int) b.size();
    if (N < 2) return;
    const bool pts = curveHasNodes (s.data);
    const auto nodes = pts ? curveNodes (s.data) : std::vector<CurveNode>();
    for (int i = 0; i < N; ++i)
    {
        const float x = (float) i / (float) (N - 1);
        const float gain = 2.0f * (pts ? curveNodesAt (nodes, x) : curveAt (s.data, x));
        b[(size_t) i] *= 1.0f + amount * (gain - 1.0f);
    }
}

// ---- finisher: bass boost and clipper
void fxFinisher (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float freq = P (0), boostDb = P (1), clip = P (2);
    if (dataOr (s, 0, 1.0) > 0.5 && std::fabs (boostDb) > 0.01f)
    {
        Sec sh = makeSec (kLowShelf, sr, freq, boostDb, 0.707);
        for (auto& v : b) v = sh.process (v);
    }
    if (dataOr (s, 1, 1.0) > 0.5 && clip > 0.001f)
    {
        float pk = 0.0f;
        for (float v : b) pk = std::max (pk, std::fabs (v));
        if (pk < 1e-6f) return;
        const float ceiling = pk * (1.0f - 0.85f * clip);
        const float makeup = pk / ceiling;
        for (auto& v : b) v = clampf (v, -ceiling, ceiling) * makeup;
    }
}

// ---- multiband upward / downward compressor
void fxMultiband (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    const float depth = P (0), time = P (1);
    const float xl = P (2), xh = std::max (P (3), P (2) * 1.5f);
    const float gain[3] = { (float) dataOr (s, 0, 0.0), (float) dataOr (s, 1, 0.0), (float) dataOr (s, 2, 0.0) };
    const float up[3] = { (float) dataOr (s, 3, 1.0), (float) dataOr (s, 4, 1.0), (float) dataOr (s, 5, 1.0) };
    const float dn[3] = { (float) dataOr (s, 6, 1.0), (float) dataOr (s, 7, 1.0), (float) dataOr (s, 8, 1.0) };
    const bool linear = dataOr (s, 9, 0.0) > 0.5;
    const int N = (int) b.size();
    std::vector<float> band[3];
    for (auto& v : band) v.assign ((size_t) N, 0.0f);
    if (linear)
    {
        size_t sz = 1;
        while (sz < (size_t) N + 16) sz <<= 1;
        std::vector<Cx> X (sz);
        for (int i = 0; i < N; ++i) X[(size_t) i] = b[(size_t) i];
        fft (X, false);
        std::vector<Cx> L (sz), M (sz), H (sz);
        for (size_t k = 0; k < sz; ++k)
        {
            const double f = (double) std::min (k, sz - k) * sr / (double) sz;
            const double a = std::pow (f / xl, 4.0), c = std::pow (f / xh, 4.0);
            const double wl = 1.0 / (1.0 + a), wh = c / (1.0 + c);
            L[k] = X[k] * wl; H[k] = X[k] * wh; M[k] = X[k] * std::max (0.0, 1.0 - wl - wh);
        }
        fft (L, true); fft (M, true); fft (H, true);
        for (int i = 0; i < N; ++i) { band[0][(size_t) i] = (float) L[(size_t) i].real(); band[1][(size_t) i] = (float) M[(size_t) i].real(); band[2][(size_t) i] = (float) H[(size_t) i].real(); }
    }
    else
    {
        Sec l1 = makeSec (kLowPass, sr, xl, 0, 0.7071), l2 = l1, h1 = makeSec (kHighPass, sr, xh, 0, 0.7071), h2 = h1;
        for (int i = 0; i < N; ++i)
        {
            const float x = b[(size_t) i];
            const float lo = l2.process (l1.process (x)), hi = h2.process (h1.process (x));
            band[0][(size_t) i] = lo; band[2][(size_t) i] = hi; band[1][(size_t) i] = x - lo - hi;
        }
    }
    const float tR = 0.010f + 0.190f * time, tA = std::max (0.0005f, tR / 8.0f);
    const float ca = std::exp (-1.0f / (tA * (float) sr)), cr = std::exp (-1.0f / (tR * (float) sr));
    std::fill (b.begin(), b.end(), 0.0f);
    for (int bd = 0; bd < 3; ++bd)
    {
        auto& v = band[bd];
        float pk = 1e-9f;
        for (float x : v) pk = std::max (pk, std::fabs (x));
        const float peakDb = 20.0f * std::log10 (pk);
        const float thD = peakDb - 10.0f, thU = peakDb - 32.0f;
        const float rD = 1.0f - 1.0f / (1.0f + dn[bd] * 6.0f), rU = 1.0f - 1.0f / (1.0f + up[bd] * 3.0f);
        const float bandGain = db2lin (gain[bd]);
        float env = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const float ax = std::fabs (v[(size_t) i]);
            env = ax > env ? ca * env + (1.0f - ca) * ax : cr * env + (1.0f - cr) * ax;
            const float L = 20.0f * std::log10 (std::max (env, 1e-7f));
            float g = 0.0f;
            if (L > thD) g -= (L - thD) * rD;
            else if (L < thU && L > peakDb - 70.0f) g += std::min (18.0f, (thU - L) * rU);
            b[(size_t) i] += v[(size_t) i] * db2lin (g * depth) * bandGain;
        }
    }
}

} // namespace

// ---- helpers for the pages (graphs)
const char* eqTypeName (int t)
{
    static const char* const n[kEqTypes] = { "Bell", "Low Shelf", "High Shelf", "Low Cut 12", "Low Cut 24", "High Cut 12", "High Cut 24", "Band Pass", "Notch", "Tilt", "All-Pass",
        "Comb (feed-forward)", "Comb (feedback)", "Low Cut 48", "High Cut 48", "Low Cut 6", "High Cut 6", "Low Shelf 6", "High Shelf 6", "Low Shelf 24", "High Shelf 24",
        "Notch 24", "Band Pass 24", "Band Pass Flat", "Formant" };
    return n[t < 0 ? 0 : (t >= kEqTypes ? kEqTypes - 1 : t)];
}
bool eqHasGain (int t) { return t == 0 || t == 1 || t == 2 || t == 7 || t == 9 || t == 11 || t == 12 || t == 17 || t == 18 || t == 19 || t == 20 || t == 22 || t == 24; }
bool eqHasHarmonics (int t) { return t == 0 || t == 7 || t == 8; }
bool eqIsComb (int t) { return t == EqCombFf || t == EqCombFb; }

EqScale eqScale (const FxSlot& s)
{
    const auto& x = kX[(int) FxType::Equalizer - kFirst];
    EqScale c;
    c.out = std::pow (10.0, (double) val (x.p[0], s.p[0]) / 20.0);
    c.gain = val (x.p[1], s.p[1]);
    c.shift = std::pow (2.0, (double) val (x.p[2], s.p[2]));
    c.q = val (x.p[3], s.p[3]);
    return c;
}

void eqSetBand (std::vector<float>& d, int band, int type, float hz, float db, float q, int harm, float fall, int hset)
{
    if ((int) d.size() < kEqBands * kEqStride) d.resize ((size_t) kEqBands * kEqStride, 0.0f);
    if (band < 0 || band >= kEqBands) return;
    float* o = &d[(size_t) (band * kEqStride)];
    o[0] = 1.0f; o[1] = (float) type; o[2] = hz; o[3] = db; o[4] = q; o[5] = (float) harm; o[6] = fall; o[7] = (float) hset;
}

void eqUpgrade (FxSlot& s)
{
    if (s.type != FxType::Equalizer || s.data.size() != 48) return;
    s.data = eqNewLayout (s.data);
    for (int i = 0; i < 4; ++i) s.p[(size_t) i] = 0.5f;
}

const char* eqPresetName (int i)
{
    static const char* const n[kEqPresets] = { "Clear all bands", "Kick punch", "Sub clean-up", "Box cut", "Smile curve", "Telephone", "Warm harmonic bass", "Comb flange", "Tilt darker" };
    return n[i < 0 ? 0 : (i >= kEqPresets ? kEqPresets - 1 : i)];
}

void eqPreset (int i, std::vector<float>& d)
{
    d.assign ((size_t) kEqBands * kEqStride, 0.0f);
    for (int b = 0; b < kEqBands; ++b) { d[(size_t) (b * kEqStride + 2)] = 1000.0f; d[(size_t) (b * kEqStride + 4)] = 1.0f; d[(size_t) (b * kEqStride + 6)] = 0.5f; }
    switch (i)
    {
        case 1: eqSetBand (d, 0, EqLowCut12, 28.0f, 0.0f, 0.707f); eqSetBand (d, 1, EqBell, 58.0f, 4.0f, 1.2f); eqSetBand (d, 2, EqBell, 330.0f, -3.0f, 1.0f); eqSetBand (d, 3, EqBell, 3500.0f, 3.0f, 0.9f); break;
        case 2: eqSetBand (d, 0, EqLowCut24, 24.0f, 0.0f, 0.707f); eqSetBand (d, 1, EqBell, 150.0f, -2.0f, 1.5f); break;
        case 3: eqSetBand (d, 0, EqBell, 380.0f, -5.0f, 1.8f); eqSetBand (d, 1, EqNotch, 900.0f, 0.0f, 4.0f); break;
        case 4: eqSetBand (d, 0, EqLowShelf, 120.0f, 5.0f, 0.7f); eqSetBand (d, 1, EqBell, 900.0f, -3.0f, 0.8f); eqSetBand (d, 2, EqHighShelf, 7500.0f, 5.0f, 0.7f); break;
        case 5: eqSetBand (d, 0, EqLowCut24, 450.0f, 0.0f, 0.9f); eqSetBand (d, 1, EqHighCut24, 3400.0f, 0.0f, 0.7071f); eqSetBand (d, 2, EqBell, 1500.0f, 5.0f, 1.0f); break;
        case 6: eqSetBand (d, 0, EqBell, 70.0f, 6.0f, 3.0f, 6, 0.75f, 0); eqSetBand (d, 1, EqLowCut12, 30.0f, 0.0f, 0.7071f); break;
        case 7: eqSetBand (d, 0, EqCombFf, 220.0f, 8.0f, 1.0f); break;
        case 8: eqSetBand (d, 0, EqTilt, 800.0f, -6.0f, 0.5f); break;
        default: break;
    }
}

float eqResponseDb (const FxSlot& s, float hz, double sr)
{
    const EqScale sc = eqScale (s);
    double db = 0.0;
    const double w = 2.0 * kPi * std::min ((double) hz, sr * 0.49) / sr;
    for (auto& x : eqBandsOf (s.data))
    {
        if (! x.on) continue;
        if (eqIsComb (x.type))
        {
            const auto c = eqComb (x, sc, sr);
            const Cx e = std::polar (1.0, -w * c.delay);
            db += 20.0 * std::log10 (std::max (c.feedback ? 1.0 / std::max (std::abs (1.0 - c.gain * e), 1e-9) : std::abs (1.0 + c.gain * e), 1e-9));
        }
        else for (auto& e : eqSections (x, sc, sr)) db += 20.0 * std::log10 (std::max (eqMakeSec (e, sr).mag (w), 1e-9));
    }
    return (float) (db + 20.0 * std::log10 (sc.out));
}

std::vector<float> eqResponseCurve (const FxSlot& s, int points, double sr, int onlyBand)
{
    const EqScale sc = eqScale (s);
    struct Chain { std::vector<Sec> secs; std::vector<CombV> combs; };
    Chain ch;
    const auto bands = eqBandsOf (s.data);
    for (int i = 0; i < (int) bands.size(); ++i)
    {
        const auto& x = bands[(size_t) i];
        if (! x.on || (onlyBand >= 0 && i != onlyBand)) continue;
        if (eqIsComb (x.type)) { ch.combs.push_back (eqComb (x, sc, sr)); continue; }
        for (auto& e : eqSections (x, sc, sr)) ch.secs.push_back (eqMakeSec (e, sr));
    }
    std::vector<float> out ((size_t) std::max (points, 2));
    const double outDb = onlyBand >= 0 ? 0.0 : 20.0 * std::log10 (sc.out);
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (double) (out.size() - 1));
        const double w = 2.0 * kPi * std::min (f, sr * 0.49) / sr;
        double db = outDb;
        for (auto& c : ch.secs) db += 20.0 * std::log10 (std::max (c.mag (w), 1e-9));
        for (auto& c : ch.combs)
        {
            const Cx e = std::polar (1.0, -w * c.delay);
            db += 20.0 * std::log10 (std::max (c.feedback ? 1.0 / std::max (std::abs (1.0 - c.gain * e), 1e-9) : std::abs (1.0 + c.gain * e), 1e-9));
        }
        out[i] = (float) db;
    }
    return out;
}

const char* filterGroupAt (int mode)
{
    static const struct { int at; const char* name; } g[] = { { 0, "Basic" }, { 4, "6 / 18 dB" }, { 8, "24 dB / Notch" }, { 12, "Peak / Shelf / Allpass" }, { 16, "Ladder / Dirty" },
        { 20, "Comb / Phaser / Vowel" }, { 24, "MG Low" }, { 28, "Flange" }, { 30, "Korg / Scream" }, { 33, "Polivoks" }, { 36, "OTA / CEM / SSM" }, { 39, "Oberheim SEM" }, { 43, "Diode / Steiner-Parker" } };
    for (auto& e : g) if (e.at == mode) return e.name;
    return nullptr;
}

void filtersUpgrade (FxSlot& s)
{
    if (s.type != FxType::Filters || s.data.size() != 1) return;
    const int old = s.mode, slope = (int) std::lround (clampf (s.p[5], 0.0f, 1.0f) * 3.0f);    // old layout: 0 phaser, 1 comb, 2 notch, 3 LP, 4 HP, 5 band; slope 0..3 = 6..24 dB
    const bool inv = s.data[0] > 0.5f;
    static const int lp[4] = { 4, 1, 5, 0 }, hp[4] = { 6, 2, 7, 8 };
    int m = 1;
    switch (old)
    {
        case 0: m = 22; break;
        case 1: m = inv ? 21 : 20; break;
        case 2: m = slope >= 2 ? 11 : 10; break;
        case 3: m = lp[slope]; break;
        case 4: m = hp[slope]; break;
        default: m = slope <= 1 ? 3 : 9; break;
    }
    s.mode = m;
    s.data = { old == 1 ? 0.0f : (inv ? 1.0f : 0.0f), 2.0f };
}

// the response is measured: a small click goes through the filter itself (the models are close to linear at that level)
std::vector<float> filtersResponseDb (const FxSlot& s, int points, double sr)
{
    std::vector<float> out ((size_t) std::max (points, 2), 0.0f);
    FxSlot t = s;
    t.p[3] = 0.5f;                                    // no sweep: the display shows the cutoff
    t.data = { 0.0f, 2.0f };
    const size_t N = 16384;
    std::vector<float> imp (N, 0.0f);
    const float amp = 0.001f;
    imp[0] = amp;
    const Param P { X (FxType::Filters), t };
    fxFilters (t, P, imp, sr);
    std::vector<Cx> X (N);
    for (size_t i = 0; i < N; ++i) X[i] = (double) imp[i] / amp;
    fft (X, false);
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (double) (out.size() - 1));
        const double pos = std::min (f / sr * (double) N, (double) N / 2 - 1.0);
        const size_t k0 = (size_t) pos;
        const double fr = pos - (double) k0;
        const double m = std::abs (X[k0]) * (1.0 - fr) + std::abs (X[k0 + 1]) * fr;
        out[i] = (float) clampf ((float) (20.0 * std::log10 (std::max (m, 1e-5))), -48.0f, 24.0f);
    }
    return out;
}

std::vector<float> spectrumAbsDb (const std::vector<float>& buf, double sr, int points)
{
    std::vector<float> out ((size_t) std::max (points, 2), -90.0f);
    const size_t N = std::min<size_t> (buf.size(), 1u << 16);
    if (N < 32) return out;
    size_t sz = 1024;
    while (sz < N) sz <<= 1;
    std::vector<Cx> X (sz);
    for (size_t i = 0; i < N; ++i) X[i] = (double) buf[i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) (N - 1)));
    fft (X, false);
    const double binHz = sr / (double) sz;
    const double ratio = std::pow (1000.0, 1.0 / (double) (out.size() - 1));
    for (size_t p = 0; p < out.size(); ++p)
    {
        const double f = 20.0 * std::pow (1000.0, (double) p / (double) (out.size() - 1));
        const double lo = f / std::sqrt (ratio) / binHz, hi = f * std::sqrt (ratio) / binHz;
        const size_t k0 = (size_t) std::max (1.0, std::floor (lo)), k1 = std::min (sz / 2, (size_t) std::max (std::ceil (hi), (double) k0));
        double pw = 0.0;
        for (size_t k = k0; k <= k1; ++k) pw += std::norm (X[k]);
        pw /= (double) (k1 - k0 + 1);
        out[p] = (float) (10.0 * std::log10 (std::max (pw, 1e-20)));
    }
    return out;
}

std::vector<float> spectrumDb (const std::vector<float>& buf, double sr, int points)
{
    auto out = spectrumAbsDb (buf, sr, points);
    float peak = -200.0f;
    for (float v : out) peak = std::max (peak, v);
    for (auto& v : out) v = std::max (-90.0f, v - peak);
    return out;
}

const char* const kCurveNames[kCurvePresets] = { "Flat", "Punch", "Soft attack", "Pump", "Fade out", "Gate half", "Scoop", "Stutter" };
const char* curvePresetName (int i) { return kCurveNames[std::min (std::max (i, 0), kCurvePresets - 1)]; }

bool curveHasNodes (const std::vector<float>& d)
{
    if ((int) d.size() < kCurvePoints + 1) return false;
    const int n = (int) std::lround (d[(size_t) kCurvePoints]);
    return n >= 2 && n <= kCurveMaxNodes && (int) d.size() >= kCurvePoints + 1 + 3 * n;
}

float curveNodesAt (const std::vector<CurveNode>& nd, float x)
{
    if (nd.empty()) return 0.5f;
    if (x <= nd.front().x) return nd.front().y;
    for (size_t i = 0; i + 1 < nd.size(); ++i)
    {
        if (x > nd[i + 1].x) continue;
        const float dx = nd[i + 1].x - nd[i].x;
        const float u = dx > 1e-6f ? clampf ((x - nd[i].x) / dx, 0.0f, 1.0f) : 1.0f;
        const float k = std::exp2 (clampf (nd[i].t, -1.0f, 1.0f) * 2.5f);
        return nd[i].y + (nd[i + 1].y - nd[i].y) * std::pow (u, k);
    }
    return nd.back().y;
}

void curveBake (std::vector<CurveNode> nd, std::vector<float>& d)
{
    std::sort (nd.begin(), nd.end(), [] (const CurveNode& a, const CurveNode& b) { return a.x < b.x; });
    if ((int) nd.size() > kCurveMaxNodes) nd.resize ((size_t) kCurveMaxNodes);
    while (nd.size() < 2) nd.push_back (nd.empty() ? CurveNode { 0.0f, 0.5f, 0.0f } : CurveNode { 1.0f, nd.back().y, 0.0f });
    nd.front().x = 0.0f;
    nd.back().x = 1.0f;
    for (size_t i = 1; i + 1 < nd.size(); ++i) nd[i].x = clampf (nd[i].x, nd[i - 1].x + 0.004f, 0.996f);
    for (auto& n : nd) { n.y = clampf (n.y, 0.0f, 1.0f); n.t = clampf (n.t, -1.0f, 1.0f); }
    d.assign ((size_t) (kCurvePoints + 1 + 3 * (int) nd.size()), 0.0f);
    for (int i = 0; i < kCurvePoints; ++i) d[(size_t) i] = curveNodesAt (nd, (float) i / (float) (kCurvePoints - 1));
    d[(size_t) kCurvePoints] = (float) nd.size();
    for (size_t i = 0; i < nd.size(); ++i)
    {
        d[(size_t) (kCurvePoints + 1) + i * 3] = nd[i].x;
        d[(size_t) (kCurvePoints + 1) + i * 3 + 1] = nd[i].y;
        d[(size_t) (kCurvePoints + 1) + i * 3 + 2] = nd[i].t;
    }
}

std::vector<CurveNode> curveNodes (const std::vector<float>& d)
{
    if (curveHasNodes (d))
    {
        const int n = (int) std::lround (d[(size_t) kCurvePoints]);
        std::vector<CurveNode> nd ((size_t) n);
        for (int i = 0; i < n; ++i)
            nd[(size_t) i] = { d[(size_t) (kCurvePoints + 1 + 3 * i)], d[(size_t) (kCurvePoints + 2 + 3 * i)], d[(size_t) (kCurvePoints + 3 + 3 * i)] };
        return nd;
    }
    return curveFit (d);
}

std::vector<CurveNode> curveFit (const std::vector<float>& tIn)
{
    std::vector<float> t (tIn.begin(), tIn.begin() + std::min ((int) tIn.size(), kCurvePoints));
    t.resize ((size_t) kCurvePoints, 0.5f);
    const int n = kCurvePoints;
    std::vector<CurveNode> out;
    for (float tol = 0.012f; tol < 1.0f; tol *= 1.4f)
    {
        std::vector<char> keep ((size_t) n, 0);
        keep[0] = keep[(size_t) n - 1] = 1;
        std::vector<std::pair<int, int>> stack { { 0, n - 1 } };
        while (! stack.empty())                                   // Ramer-Douglas-Peucker on the values
        {
            const auto [a, b] = stack.back(); stack.pop_back();
            float worst = 0.0f; int wi = -1;
            for (int i = a + 1; i < b; ++i)
            {
                const float lin = t[(size_t) a] + (t[(size_t) b] - t[(size_t) a]) * (float) (i - a) / (float) (b - a);
                const float e = std::fabs (t[(size_t) i] - lin);
                if (e > worst) { worst = e; wi = i; }
            }
            if (wi >= 0 && worst > tol) { keep[(size_t) wi] = 1; stack.push_back ({ a, wi }); stack.push_back ({ wi, b }); }
        }
        out.clear();
        for (int i = 0; i < n; ++i) if (keep[(size_t) i]) out.push_back ({ (float) i / (float) (n - 1), t[(size_t) i], 0.0f });
        if ((int) out.size() <= kCurveMaxNodes) break;
    }
    return out;
}

float curveAt (const std::vector<float>& t, float x)
{
    const int n = kCurvePoints;
    const float pos = clampf (x, 0.0f, 1.0f) * (float) (n - 1);
    const int i1 = std::min ((int) pos, n - 2);
    const float f = pos - (float) i1;
    auto at = [&] (int i) { i = std::min (std::max (i, 0), n - 1); return i < (int) t.size() ? t[(size_t) i] : 0.5f; };
    const float p0 = at (i1 - 1), p1 = at (i1), p2 = at (i1 + 1), p3 = at (i1 + 2);
    const float v = 0.5f * (2.0f * p1 + (p2 - p0) * f + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * f * f + (3.0f * p1 - p0 - 3.0f * p2 + p3) * f * f * f);
    return clampf (v, 0.0f, 1.0f);
}

void curvePreset (int index, std::vector<float>& t)
{
    t.assign ((size_t) kCurvePoints, 0.5f);
    auto smooth = [] (float a, float b, float x) { const float u = clampf ((x - a) / (b - a), 0.0f, 1.0f); return u * u * (3.0f - 2.0f * u); };
    for (int i = 0; i < kCurvePoints; ++i)
    {
        const float x = (float) i / (float) (kCurvePoints - 1);
        float g = 1.0f;
        switch (index)
        {
            case 1: g = 0.8f + 0.8f * std::exp (-x / 0.06f); break;
            case 2: g = 0.2f + 0.8f * smooth (0.0f, 0.08f, x); break;
            case 3: g = 0.35f + 0.65f * smooth (0.0f, 0.5f, x); break;
            case 4: g = 1.0f - 0.85f * std::pow (x, 1.5f); break;
            case 5: g = 1.0f - smooth (0.46f, 0.52f, x); break;
            case 6: g = 1.0f - 0.7f * std::pow (std::sin ((float) kPi * x), 2.0f); break;
            case 7: g = 0.4f + 0.6f * smooth (-0.15f, 0.15f, std::sin (kTwoPi * 6.0f * x)); break;
            default: break;
        }
        t[(size_t) i] = clampf (g * 0.5f, 0.0f, 1.0f);
    }
}
// ------------------------------------------------------------------ public --
const FxTypeInfo& info (FxType t)
{
    struct Cache { FxTypeInfo c[kCount]; Cache()
    {
        for (int i = 0; i < kCount; ++i)
        {
            const auto& x = kX[i];
            auto& c = this->c[i];
            c.name = x.name; c.category = x.category; c.numParams = x.n;
            for (int k = 0; k < kFxParams; ++k) c.paramNames[k] = x.p[k].name ? x.p[k].name : "";
            c.numModes = x.nm;
            for (int k = 0; k < 48; ++k) c.modeNames[k] = x.modes[k] ? x.modes[k] : "";
        }
    } };
    static const Cache cache;   // thread safe: modulated effects render on several threads
    return cache.c[std::min (std::max ((int) t - kFirst, 0), kCount - 1)];
}

std::string paramText (FxType t, int mode, int i, float n)
{
    const auto& x = X (t);
    if (i < 0 || i >= x.n) return {};
    const PS& p = x.p[(size_t) i];
    const float v = val (p, n);
    if (t == FxType::Tremolo && mode == 5 && i == 2) return kGateNames[std::min (15, (int) (clampf (n, 0.0f, 1.0f) * 15.999f))];
    if (t == FxType::Equalizer && i == 2) return fmt ("%+.2f oct", (double) v);
    if (t == FxType::Equalizer && i == 3) return fmt ("x%.2f", (double) v);
    if (t == FxType::Unison && i == 0) return fmt ("%.0f", (double) std::lround (v));
    switch (p.kind)
    {
        case 'l': { const bool dec = (p.b - p.a) <= 40.0f && std::string (p.unit) != "%"; std::string r = fmt (dec ? "%.1f" : "%.0f", v); if (p.unit[0]) r += std::string (" ") + p.unit; return r; }
        case 'd': return fmt ("%+.1f dB", v);
        case 'h': return hzText (v);
        case 'm': return msText (v);
        case 'p': return fmt ("%.0f %%", v * 100.0);
        case 'f': return fmt ("%.0f %%", v * 100.0);
    }
    return {};
}

std::vector<float> generateIr (int mode, float size, float decay, float damp, float diffuse, double sr)
{
    auto ir = makeIr (mode, size, decay, damp, diffuse, sr);
    float m = 0.0f;
    for (float v : ir) m = std::max (m, std::fabs (v));
    if (m > 1e-6f) for (auto& v : ir) v /= m;
    return ir;
}

void setDefaults (FxSlot& s)
{
    const auto& x = X (s.type);
    for (int i = 0; i < kFxParams; ++i) s.p[(size_t) i] = i < x.n ? x.p[(size_t) i].def : 0.5f;
    s.mix = x.mix;
    s.mode = 0;
    s.data.clear();
    switch (s.type)
    {
        case FxType::Equalizer:
        {
            s.data.assign ((size_t) kEqBands * kEqStride, 0.0f);
            for (int i = 0; i < kEqBands; ++i) eqSetBand (s.data, i, EqBell, 1000.0f, 0.0f, 1.0f);
            eqSetBand (s.data, 0, EqLowShelf, 80.0f, 0.0f, 0.707f);
            eqSetBand (s.data, 1, EqBell, 400.0f, 0.0f, 1.0f);
            eqSetBand (s.data, 2, EqBell, 2500.0f, 0.0f, 1.0f);
            eqSetBand (s.data, 3, EqHighShelf, 8000.0f, 0.0f, 0.707f);
            for (int i = 0; i < 4; ++i) s.data[(size_t) (i * kEqStride)] = 1.0f;
            break;
        }
        case FxType::Filters:    s.data = { 0.0f, 2.0f }; break;      // polarity; layout version 2 (46 models)
        case FxType::CurveShaper: curvePreset (0, s.data); break;
        case FxType::Finisher:   s.data = { 1.0f, 1.0f }; break;
        case FxType::Multiband:  s.data = { 0, 0, 0, 1, 1, 1, 1, 1, 1, 0 }; break;
        default: break;
    }
}


// ------------------------------------------------------------ Filter Table --
std::vector<float> ftBuiltinTable()
{
    std::vector<float> t ((size_t) kFtBuiltin * kFtPoints);
    auto sig = [] (float z) { return 1.0f / (1.0f + std::exp (z)); };
    auto gauss = [] (float o, float c) { return std::exp (-(o - c) * (o - c) * 2.0f); };
    for (int f = 0; f < kFtBuiltin; ++f)
        for (int i = 0; i < kFtPoints; ++i)
        {
            const float o = ((float) i / (float) (kFtPoints - 1) - 0.5f) * 8.0f;
            float g = 1.0f;
            switch (f)
            {
                case 0: g = sig (o * 2.0f); break;
                case 1: g = sig (o * 6.0f); break;
                case 2: g = std::exp (-o * o * 0.5f); break;
                case 3: g = std::exp (-o * o * 3.0f); break;
                case 4: g = sig (-o * 6.0f); break;
                case 5: g = sig (-o * 2.0f); break;
                case 6: g = 1.0f - std::exp (-o * o * 3.0f); break;
                case 7: g = std::min (1.0f, sig (o * 3.0f) + 0.9f * std::exp (-o * o * 8.0f)); break;
                case 8: g = 0.5f + 0.5f * std::cos (o * 6.2831853f); break;
                case 9: g = 0.5f + 0.5f * std::cos (o * 12.566371f); break;
                case 10: g = std::min (1.0f, gauss (o, -1.6f) + gauss (o, -0.3f)); break;
                case 11: g = std::min (1.0f, gauss (o, -1.9f) + gauss (o, 0.7f)); break;
                case 12: g = std::min (1.0f, gauss (o, -2.4f) + gauss (o, 1.0f)); break;
                case 13: g = std::min (1.0f, gauss (o, -1.5f) + gauss (o, -0.6f)); break;
                case 14: g = std::min (1.0f, gauss (o, -2.2f) + gauss (o, -0.9f)); break;
                default: g = sig (-o * 0.8f); break;
            }
            t[(size_t) (f * kFtPoints + i)] = clampf (g * 2.0f - 1.0f, -1.0f, 1.0f);
        }
    return t;
}

int ftFrameCount (const std::vector<float>& data)
{
    if (data.size() < 1 + (size_t) kFtPoints) return kFtBuiltin;
    const int n = (int) data[0];
    return n >= 1 && n <= kFtMaxFrames && data.size() >= 1 + (size_t) n * kFtPoints ? n : kFtBuiltin;
}

std::vector<float> ftTable (const std::vector<float>& data)
{
    if (data.size() >= 1 + (size_t) kFtPoints)
    {
        const int n = (int) data[0];
        if (n >= 1 && n <= kFtMaxFrames && data.size() >= 1 + (size_t) n * kFtPoints)
            return std::vector<float> (data.begin() + 1, data.begin() + 1 + (size_t) n * kFtPoints);
    }
    return ftBuiltinTable();
}

void ftPack (std::vector<float>& data, const std::vector<float>& table)
{
    const int n = std::min (kFtMaxFrames, std::max (1, (int) (table.size() / kFtPoints)));
    data.assign (1 + (size_t) n * kFtPoints, 0.0f);
    data[0] = (float) n;
    for (size_t i = 0; i < (size_t) n * kFtPoints; ++i) data[1 + i] = std::round (clampf (table[i], -1.0f, 1.0f) * 1000.0f) / 1000.0f;
}

std::vector<float> ftFromSpectrum (const std::vector<float>& mono, int frameLen, int maxFrames)
{
    const int total = (int) mono.size();
    const int fl = std::max (16, std::min (frameLen, total));
    const int nF = std::max (1, total / fl), take = std::min (std::min (nF, maxFrames), kFtMaxFrames);
    std::vector<float> out;
    for (int t = 0; t < take; ++t)
    {
        const int f = take == 1 ? 0 : (int) std::lround ((double) t * (nF - 1) / (take - 1));
        const int len = std::min (fl, total - f * fl);
        int n = 2048; while (n < len && n < 8192) n <<= 1;
        std::vector<Cx> a ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double p = (double) i * len / n; const int i0 = (int) p, i1 = std::min (i0 + 1, len - 1);
            const double x0 = mono[(size_t) (f * fl + i0)], x1 = mono[(size_t) (f * fl + i1)];
            a[(size_t) i] = Cx (x0 + (x1 - x0) * (p - i0), 0.0);
        }
        fft (a, false);
        const int nh = n / 2;
        std::vector<double> mag ((size_t) nh + 1, 0.0);
        for (int k = 1; k <= nh; ++k) mag[(size_t) k] = std::abs (a[(size_t) k]) * 2.0 / n;
        std::vector<double> g (kFtPoints, 0.0);
        const double halfBand = 0.2, center = 24.0;
        double peak = 0.0;
        for (int i = 0; i < kFtPoints; ++i)
        {
            const double o = ((double) i / (kFtPoints - 1) - 0.5) * kFtSpectrumRange;
            const double lo = center * std::pow (2.0, o - halfBand), hi = center * std::pow (2.0, o + halfBand), c0 = center * std::pow (2.0, o);
            const int k0 = std::max (1, (int) std::ceil (lo)), k1 = std::min (nh, (int) std::floor (hi));
            double v = 0.0;
            if (k1 >= k0) { for (int k = k0; k <= k1; ++k) v = std::max (v, mag[(size_t) k] * (1.0 - 0.7 * std::fabs (std::log2 (k / c0)) / halfBand)); }
            else { const int k = std::min (std::max ((int) c0, 1), nh - 1); const double fr = std::min (std::max (c0 - k, 0.0), 1.0); v = mag[(size_t) k] + (mag[(size_t) k + 1] - mag[(size_t) k]) * fr; }
            g[(size_t) i] = v; peak = std::max (peak, v);
        }
        for (int i = 0; i < kFtPoints; ++i) out.push_back (peak > 1.0e-9 ? (float) (2.0 * g[(size_t) i] / peak - 1.0) : -1.0f);
    }
    return out;
}

std::vector<float> ftFromCurves (const std::vector<float>& mono, int frameLen, int maxFrames)
{
    const int total = (int) mono.size();
    const int fl = std::max (16, std::min (frameLen, total));
    const int nF = std::max (1, total / fl), take = std::min (std::min (nF, maxFrames), kFtMaxFrames);
    std::vector<float> out;
    for (int t = 0; t < take; ++t)
    {
        const int f = take == 1 ? 0 : (int) std::lround ((double) t * (nF - 1) / (take - 1));
        const int len = std::min (fl, total - f * fl);
        for (int i = 0; i < kFtPoints; ++i)
        {
            const double p = (double) i * (len - 1) / (kFtPoints - 1); const int i0 = (int) p, i1 = std::min (i0 + 1, len - 1);
            const float x0 = mono[(size_t) (f * fl + i0)], x1 = mono[(size_t) (f * fl + i1)];
            out.push_back (clampf (x0 + (x1 - x0) * (float) (p - i0), -1.0f, 1.0f));
        }
    }
    return out;
}

std::vector<float> ftToAudio (const std::vector<float>& table)
{
    const int n = (int) (table.size() / kFtPoints);
    std::vector<float> out;
    for (int f = 0; f < n; ++f)
        for (int i = 0; i < 2048; ++i)
        {
            const double p = (double) i * (kFtPoints - 1) / 2047.0; const int i0 = (int) p, i1 = std::min (i0 + 1, kFtPoints - 1);
            const float x0 = table[(size_t) (f * kFtPoints + i0)], x1 = table[(size_t) (f * kFtPoints + i1)];
            out.push_back (x0 + (x1 - x0) * (float) (p - i0));
        }
    return out;
}

float ftGainAt (const std::vector<float>& table, int frames, int law, float pos, float x01)
{
    if (frames < 1) return 1.0f;
    const float fp = clampf (pos, 0.0f, 1.0f) * (float) (frames - 1);
    const int f0 = (int) fp, f1 = std::min (f0 + 1, frames - 1);
    const float ff = fp - (float) f0;
    const float x = clampf (x01, 0.0f, 1.0f) * (float) (kFtPoints - 1);
    const int i0 = (int) x, i1 = std::min (i0 + 1, kFtPoints - 1);
    const float xf = x - (float) i0;
    const float* A = table.data() + (size_t) f0 * kFtPoints;
    const float* B = table.data() + (size_t) f1 * kFtPoints;
    const float a = A[i0] + (A[i1] - A[i0]) * xf, c = B[i0] + (B[i1] - B[i0]) * xf;
    const float v = a + (c - a) * ff;
    return law == 0 ? v * 0.5f + 0.5f : std::pow (10.0f, (v - 1.0f) * 1.5f);
}

void fxFilterTable (const FxSlot& s, const Param& P, std::vector<float>& b, double sr)
{
    constexpr int W = 1024, HOP = 256, BINS = W / 2 + 1;
    const int N = (int) b.size();
    const float lfc = std::log2 (std::max (P (0), 1.0f));
    const float ex = std::pow (2.0f, P.n (1) * 3.0f);
    const float pos = P.n (2);
    const float width = P (3);
    const float tilt = P (4) / 100.0f;
    const float og = std::pow (10.0f, P (5) / 20.0f);
    const int law = s.mode == 1 ? 1 : 0;
    const auto table = ftTable (s.data);
    const int frames = (int) (table.size() / kFtPoints);
    // gain per bin: the frame is a curve along log2 (f / cutoff) / range around its middle
    std::vector<float> G (BINS);
    const float binHz = (float) sr / (float) W;
    for (int k = 0; k < BINS; ++k)
    {
        const float f = std::max ((float) k, 1.0f) * binHz;
        const float oct = std::log2 (f) - lfc;
        float g = std::max (ftGainAt (table, frames, law, pos, clampf (0.5f + oct / width, 0.0f, 1.0f)), 0.0f);
        if (ex > 1.001f) g = std::pow (g, ex);
        if (tilt != 0.0f) g *= std::pow (2.0f, tilt * oct);
        G[(size_t) k] = g * og;
    }
    // STFT (1024, hop 256, Hann, zero phase); the whole buffer is known, so there is no latency
    std::vector<float> in ((size_t) N + 2 * W, 0.0f), out ((size_t) N + 2 * W, 0.0f), win (W);
    for (int i = 0; i < N; ++i) in[(size_t) i + W] = b[(size_t) i];   // padded in front so that the start is covered by all four frames
    for (int i = 0; i < W; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * ((float) i + 0.5f) / (float) W);
    std::vector<Cx> fr (W);
    for (int pos0 = 0; pos0 + W <= (int) in.size(); pos0 += HOP)
    {
        for (int i = 0; i < W; ++i) fr[(size_t) i] = Cx (in[(size_t) (pos0 + i)] * win[(size_t) i], 0.0);
        fft (fr, false);
        for (int k = 0; k < W; ++k) fr[(size_t) k] *= G[(size_t) (k <= W / 2 ? k : W - k)];
        fft (fr, true);
        for (int i = 0; i < W; ++i) out[(size_t) (pos0 + i)] += (float) fr[(size_t) i].real() * win[(size_t) i];
    }
    const float norm = 1.0f / 1.5f;
    for (int i = 0; i < N; ++i) b[(size_t) i] = out[(size_t) i + W] * norm;
}

void run (const FxSlot& s, std::vector<float>& b, double sr)
{
    if (b.empty()) return;
    const XType& t = X (s.type);
    const Param P { t, s };
    switch (s.type)
    {
        case FxType::Delay:       fxDelay (s, P, b, sr); break;
        case FxType::Chorus:      fxChorus (s, P, b, sr); break;
        case FxType::Flanger:     fxFlanger (s, P, b, sr); break;
        case FxType::Phaser:      fxPhaser (s, P, b, sr); break;
        case FxType::Tremolo:     fxTremolo (s, P, b, sr); break;
        case FxType::Reverb:      fxReverb (s, P, b, sr); break;
        case FxType::Saturator:   fxSaturator (s, P, b, sr); break;
        case FxType::Waveshaper:  fxWaveshaper (s, P, b, sr); break;
        case FxType::Unison:      fxUnison (s, P, b, sr); break;
        case FxType::Plasma:      fxPlasma (s, P, b, sr); break;
        case FxType::Granular:    fxGranular (s, P, b, sr); break;
        case FxType::Warp:        fxWarp (s, P, b, sr); break;
        case FxType::Filterbank:  fxFilterbank (s, P, b, sr); break;
        case FxType::Console:     fxConsole (s, P, b, sr); break;
        case FxType::Convolution: fxConvolution (s, P, b, sr); break;
        case FxType::CloudSeed:   fxCloudSeed (s, P, b, sr); break;
        case FxType::Waveguide:   fxWaveguide (s, P, b, sr); break;
        case FxType::Spectral:    fxSpectral (s, P, b, sr); break;
        case FxType::Equalizer:   fxEqualizer (s, P, b, sr); break;
        case FxType::Filters:     fxFilters (s, P, b, sr); break;
        case FxType::TransientShaper: fxTransientShaper (s, P, b, sr); break;
        case FxType::CurveShaper: fxCurveShaper (s, P, b, sr); break;
        case FxType::Finisher:    fxFinisher (s, P, b, sr); break;
        case FxType::Multiband:   fxMultiband (s, P, b, sr); break;
        case FxType::FilterTable: fxFilterTable (s, P, b, sr); break;
        default: break;
    }
    for (auto& v : b) if (! std::isfinite (v)) v = 0.0f;
}
} // namespace fxextra
} // namespace kf
