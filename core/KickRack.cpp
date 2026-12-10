// Cetanu layer FX rack: eight small, deterministic effects that run per layer.
// Every effect has up to six normalised (0..1) parameters, an optional mode, and the
// common Mix / Trim controls. The meaning and the range of the knobs live in one place
// (fxTypeInfo, mapping helpers, fxParamText) so the UI can stay generic.
#include "KickCore.h"
#include <atomic>
#include <thread>
#include "KickFxExtra.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kf
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float db2lin (float db) { return std::pow (10.0f, db / 20.0f); }
inline float logmap (float p, float lo, float hi) { return lo * std::pow (hi / lo, clampf (p, 0.0f, 1.0f)); }
inline float lin (float p, float lo, float hi) { return lo + (hi - lo) * clampf (p, 0.0f, 1.0f); }
inline float bip (float p, float range) { return (clampf (p, 0.0f, 1.0f) - 0.5f) * 2.0f * range; }   // 0.5 = 0

const FxTypeInfo kTypes[(int) FxType::Delay] =
{
    { "Distortion", "Distortion", 5, { "DRIVE", "TONE", "BIAS", "PRE HP", "LEVEL", "" },
      6, { "Soft", "Hard", "Fold", "Rectify", "Asym", "Tube" } },
    { "Bit Crush",  "Distortion", 3, { "BITS", "RATE", "TONE", "", "", "" }, 0, {} },
    { "Filter",     "Legacy", 5, { "CUTOFF", "RESO", "DRIVE", "SWEEP", "SWEEP TIME", "" },
      5, { "LP 12", "LP 24", "HP 12", "BP", "Notch" } },
    { "EQ",         "Legacy", 6, { "LOW", "LOW FREQ", "MID", "MID FREQ", "MID Q", "HIGH" }, 0, {} },
    { "Transient",  "Legacy", 3, { "ATTACK", "SUSTAIN", "SPEED", "", "", "" }, 0, {} },
    { "Compressor", "Dynamics", 5, { "THRESH", "RATIO", "ATTACK", "RELEASE", "MAKEUP", "" }, 0, {} },
    { "Comb",       "Legacy", 3, { "FREQ", "FEEDBACK", "DAMP", "", "", "" }, 2, { "Positive", "Negative" } },
    { "Clipper",    "Distortion", 2, { "DRIVE", "CEILING", "", "", "", "" }, 3, { "Tanh", "Hard", "Cubic" } },
};

// ------------------------------------------------------------ one pole -----
struct OnePole
{
    float a = 1.0f, z = 0.0f;
    void setLp (double sr, float fc) { a = 1.0f - (float) std::exp (-2.0 * kPi * fc / sr); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
};

// ---------------------------------------------------------------- biquad ---
struct Bq
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    enum { Bell, Low, High };
    void set (int type, double sr, double f, double gainDb, double q)
    {
        f = std::min (std::max (f, 10.0), sr * 0.49);
        q = std::max (q, 0.1);
        const double w0 = 2.0 * kPi * f / sr, cw = std::cos (w0), sw = std::sin (w0);
        const double A = std::pow (10.0, gainDb / 40.0), al = sw / (2.0 * q);
        double B0, B1, B2, A0, A1, A2;
        if (type == Low)
        {
            const double sq = 2.0 * std::sqrt (A) * al;
            B0 = A * ((A + 1) - (A - 1) * cw + sq); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sq);
            A0 = (A + 1) + (A - 1) * cw + sq; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sq;
        }
        else if (type == High)
        {
            const double sq = 2.0 * std::sqrt (A) * al;
            B0 = A * ((A + 1) + (A - 1) * cw + sq); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sq);
            A0 = (A + 1) - (A - 1) * cw + sq; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sq;
        }
        else
        {
            B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A;
            A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

// ------------------------------------------------------- state variable ----
struct Svf   // zero-delay-feedback (TPT) state variable filter
{
    float s1 = 0, s2 = 0;
    // returns lp, bp, hp
    void run (float x, float g, float k, float& lp, float& bp, float& hp)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float hpv = (x - (g + k) * s1 - s2) * a1;
        const float bpv = g * hpv + s1;
        s1 = g * hpv + bpv;
        const float lpv = g * bpv + s2;
        s2 = g * bpv + lpv;
        lp = lpv; bp = bpv; hp = hpv;
    }
};

// ------------------------------------------------------------ the effects --
float distShape (int mode, float x)
{
    switch (mode)
    {
        case 1: return clampf (x, -1.0f, 1.0f);
        case 2: { float f = x; for (int k = 0; k < 8 && std::fabs (f) > 1.0f; ++k) f = f > 1.0f ? 2.0f - f : (f < -1.0f ? -2.0f - f : f); return clampf (f, -1.0f, 1.0f); }
        case 3: return 0.5f * std::tanh (x) + 0.5f * (std::tanh (std::fabs (x) * 1.2f) - 0.5f);
        case 4: return std::tanh (x + 0.35f) - std::tanh (0.35f);
        case 5: return x >= 0.0f ? std::tanh (x) : 0.8f * std::tanh (x * 1.3f);
        default: return std::tanh (x);
    }
}

void fxDistortion (const FxSlot& s, std::vector<float>& b, double sr)
{
    const float drive = db2lin (lin (s.p[0], 0.0f, 36.0f));
    const float bias = bip (s.p[2], 0.5f) * 1.0f;
    const float level = db2lin (lin (s.p[4], -24.0f, 12.0f));
    const bool tone = s.p[1] < 0.999f, hp = s.p[3] > 0.01f;
    OnePole lpf, hpf;
    if (tone) lpf.setLp (sr, logmap (s.p[1], 500.0f, 20000.0f));
    if (hp)   hpf.setLp (sr, logmap (s.p[3], 20.0f, 500.0f));
    const float dc = distShape (s.mode, bias);
    for (float& v : b)
    {
        float x = hp ? hpf.hp (v) : v;
        x = distShape (s.mode, x * drive + bias) - dc;
        if (tone) x = lpf.lp (x);
        v = x * level;
    }
}

void fxBitCrush (const FxSlot& s, std::vector<float>& b, double sr)
{
    const float bits = 16.0f - 14.0f * clampf (s.p[0], 0.0f, 1.0f);       // 16 .. 2
    const float steps = std::pow (2.0f, bits - 1.0f);
    const int hold = std::max (1, (int) std::lround (logmap (s.p[1], 1.0f, 32.0f)));
    OnePole lpf;
    const bool tone = s.p[2] < 0.999f;
    if (tone) lpf.setLp (sr, logmap (s.p[2], 800.0f, 20000.0f));
    float held = 0.0f;
    int cnt = 0;
    for (float& v : b)
    {
        if (cnt++ % hold == 0) held = std::round (clampf (v, -1.0f, 1.0f) * steps) / steps;
        v = tone ? lpf.lp (held) : held;
    }
}




void fxCompressor (const FxSlot& s, std::vector<float>& b, double sr)
{
    const float thr = lin (s.p[0], -48.0f, 0.0f);
    const float ratio = logmap (s.p[1], 1.0f, 20.0f);
    const float atk = (float) std::exp (-1.0 / (logmap (s.p[2], 0.1f, 50.0f) * 0.001 * sr));
    const float rel = (float) std::exp (-1.0 / (logmap (s.p[3], 5.0f, 500.0f) * 0.001 * sr));
    const float makeup = db2lin (lin (s.p[4], 0.0f, 24.0f));
    float envDb = -120.0f;
    for (float& v : b)
    {
        const float lvl = 20.0f * std::log10 (std::max (1e-6f, std::fabs (v)));
        const float c = lvl > envDb ? atk : rel;
        envDb = c * envDb + (1.0f - c) * lvl;
        const float over = envDb - thr;
        const float gr = over > 0.0f ? over * (1.0f / ratio - 1.0f) : 0.0f;
        v *= db2lin (gr) * makeup;
    }
}


void fxClipper (const FxSlot& s, std::vector<float>& b, double)
{
    const float drive = db2lin (lin (s.p[0], 0.0f, 24.0f));
    const float ceil = db2lin (lin (s.p[1], -24.0f, 0.0f));
    for (float& v : b)
    {
        const float x = v * drive;
        float y;
        switch (s.mode)
        {
            case 1: y = clampf (x, -1.0f, 1.0f); break;
            case 2: { const float c = clampf (x, -1.5f, 1.5f); y = c - c * c * c / 6.75f; break; }
            default: y = std::tanh (x); break;
        }
        v = y * ceil;
    }
}

void runEffect (const FxSlot& s, std::vector<float>& b, double sr)
{
    switch (s.type)
    {
        case FxType::Distortion:  fxDistortion (s, b, sr); break;
        case FxType::BitCrush:    fxBitCrush (s, b, sr); break;
        case FxType::Compressor:  fxCompressor (s, b, sr); break;
        case FxType::Clipper:     fxClipper (s, b, sr); break;
        default:                  fxextra::run (s, b, sr); break;
    }
}

std::string fmt (const char* f, double v)
{
    char buf[48];
    std::snprintf (buf, sizeof (buf), f, v);
    return buf;
}

std::string hz (float f) { return f >= 1000.0f ? fmt ("%.2f kHz", f / 1000.0) : fmt ("%.0f Hz", f); }
std::string dbs (float d) { return fmt ("%+.1f dB", d); }
} // namespace

const FxTypeInfo& fxTypeInfo (FxType t)
{
    if ((int) t >= (int) FxType::Delay) return fxextra::info (t);
    return kTypes[std::max ((int) t, 0)];
}

std::string fxParamText (FxType t, int mode, int i, float p)
{
    if ((int) t >= (int) FxType::Delay) return fxextra::paramText (t, mode, i, p);
    switch (t)
    {
        case FxType::Distortion:
            switch (i)
            {
                case 0: return fmt ("%.1f dB", lin (p, 0.0f, 36.0f));
                case 1: return p >= 0.999f ? "off" : hz (logmap (p, 500.0f, 20000.0f));
                case 2: return fmt ("%+.2f", bip (p, 0.5f));
                case 3: return p <= 0.01f ? "off" : hz (logmap (p, 20.0f, 500.0f));
                default: return dbs (lin (p, -24.0f, 12.0f));
            }
        case FxType::BitCrush:
            switch (i)
            {
                case 0: return fmt ("%.1f bit", 16.0 - 14.0 * clampf (p, 0.0f, 1.0f));
                case 1: return fmt ("1/%.0f", (double) std::max (1l, std::lround (logmap (p, 1.0f, 32.0f))));
                default: return p >= 0.999f ? "off" : hz (logmap (p, 800.0f, 20000.0f));
            }
        case FxType::Compressor:
            switch (i)
            {
                case 0: return fmt ("%.1f dB", lin (p, -48.0f, 0.0f));
                case 1: return fmt ("%.1f:1", logmap (p, 1.0f, 20.0f));
                case 2: return fmt ("%.1f ms", logmap (p, 0.1f, 50.0f));
                case 3: return fmt ("%.0f ms", logmap (p, 5.0f, 500.0f));
                default: return fmt ("%.1f dB", lin (p, 0.0f, 24.0f));
            }
        case FxType::Clipper:
            return i == 0 ? fmt ("%.1f dB", lin (p, 0.0f, 24.0f)) : dbs (lin (p, -24.0f, 0.0f));
        default: break;
    }
    return {};
}

FxSlot makeFxSlot (FxType t)
{
    FxSlot s;
    s.type = t;
    switch (t)
    {
        case FxType::Distortion: s.p = { 0.33f, 1.0f, 0.5f, 0.0f, 0.667f, 0.5f }; break;
        case FxType::BitCrush:   s.p = { 0.45f, 0.0f, 1.0f, 0.5f, 0.5f, 0.5f }; break;
        // the old filter, EQ, transient and comb are replaced by the newer effects
        case FxType::Filter:     return makeFxSlot (FxType::Filters);
        case FxType::Eq:         return makeFxSlot (FxType::Equalizer);
        case FxType::Transient:  return makeFxSlot (FxType::TransientShaper);
        case FxType::Comb:       { FxSlot c = makeFxSlot (FxType::Filters); c.mode = 1; return c; }
        case FxType::Compressor: s.p = { 0.6f, 0.4f, 0.25f, 0.4f, 0.2f, 0.5f }; break;
        case FxType::Clipper:    s.p = { 0.25f, 1.0f, 0.5f, 0.5f, 0.5f, 0.5f }; break;
        default: fxextra::setDefaults (s); break;
    }
    return s;
}

float Mseg::eval (float t) const
{
    if (count <= 0) return 1.0f;
    if (t <= n[0].timeMs || count == 1) return n[0].level;
    for (int i = 1; i < count; ++i)
    {
        const auto& a = n[(size_t) i - 1];
        const auto& b = n[(size_t) i];
        if (t > b.timeMs) continue;
        const float span = b.timeMs - a.timeMs;
        if (span <= 1e-6f) return b.level;
        const float f = clampf ((t - a.timeMs) / span, 0.0f, 1.0f);
        return a.level + (b.level - a.level) * std::pow (f, std::exp (clampf (b.curve, -1.0f, 1.0f) * 2.5f));
    }
    return n[(size_t) count - 1].level;
}

void Mseg::sort()
{
    std::stable_sort (n.begin(), n.begin() + count, [] (const MsegNode& a, const MsegNode& b) { return a.timeMs < b.timeMs; });
}

float ModEnv::eval (float t) const
{
    const int c = std::min (count, kModNodes);
    if (c <= 0) return 0.0f;
    if (loop && c >= 2)
    {
        const float len = n[(size_t) c - 1].timeMs - n[0].timeMs;
        if (len > 1.0f && t > n[0].timeMs) t = n[0].timeMs + std::fmod (t - n[0].timeMs, len);
    }
    if (t <= n[0].timeMs || c == 1) return clampf (n[0].level, 0.0f, 1.0f);
    for (int i = 1; i < c; ++i)
    {
        const auto& a = n[(size_t) i - 1];
        const auto& b = n[(size_t) i];
        if (t > b.timeMs) continue;
        const float span = b.timeMs - a.timeMs;
        if (span <= 1e-6f) return clampf (b.level, 0.0f, 1.0f);
        const float f = clampf ((t - a.timeMs) / span, 0.0f, 1.0f);
        return clampf (a.level + (b.level - a.level) * std::pow (f, std::exp (clampf (b.curve, -1.0f, 1.0f) * 2.5f)), 0.0f, 1.0f);
    }
    return clampf (n[(size_t) c - 1].level, 0.0f, 1.0f);
}

void ModEnv::sort()
{
    std::stable_sort (n.begin(), n.begin() + std::min (count, kModNodes), [] (const MsegNode& a, const MsegNode& b) { return a.timeMs < b.timeMs; });
}

bool ModEnv::isDefault() const
{
    const ModEnv d;
    if (count != d.count || loop != d.loop) return false;
    for (int i = 0; i < count; ++i)
        if (n[(size_t) i].timeMs != d.n[(size_t) i].timeMs || n[(size_t) i].level != d.n[(size_t) i].level || n[(size_t) i].curve != d.n[(size_t) i].curve) return false;
    return true;
}

const char* synthTargetName (int t)
{
    static const char* names[SynCount] = { "PITCH", "DRIVE", "NOISE", "COLOR", "HARMONIC", "LEVEL", "TABLE POS", "WARP 1", "WARP 2", "WARP 3" };
    return t >= 0 && t < SynCount ? names[t] : "";
}

bool ModBank::uses (int src) const
{
    for (auto& a : synth) if (a.src == src) return true;
    return false;
}

float ModBank::amountFor (int target) const
{
    float sum = 0.0f;
    for (auto& a : synth) if (a.param == target) sum += a.amount;
    return sum;
}

bool modAssign (std::vector<ModAssign>& list, int src, int param, float amount)
{
    for (auto& a : list) if (a.src == src && a.param == param) { a.amount = clampf (amount, -1.0f, 1.0f); return true; }
    if ((int) list.size() >= kMaxModAssign) return false;
    list.push_back ({ src, param, clampf (amount, -1.0f, 1.0f) });
    return true;
}

void modRemove (std::vector<ModAssign>& list, int src, int param)
{
    list.erase (std::remove_if (list.begin(), list.end(), [&] (const ModAssign& a) { return a.src == src && a.param == param; }), list.end());
}

void Rack::remove (int i)
{
    if (i < 0 || i >= count) return;
    for (int k = i; k + 1 < count; ++k) slots[(size_t) k] = slots[(size_t) k + 1];
    slots[(size_t) --count] = FxSlot();
}

void Rack::move (int i, int delta)
{
    const int j = i + delta;
    if (i < 0 || i >= count || j < 0 || j >= count) return;
    std::swap (slots[(size_t) i], slots[(size_t) j]);
}

FxProbe probeEffect (const FxSlot& slot, double sr, int what)
{
    FxProbe pr;
    FxSlot t = slot;
    t.on = true; t.mix = 1.0f; t.trimDb = 0.0f;
    auto rms = [] (const std::vector<float>& v, size_t from)
    {
        double e = 0.0;
        for (size_t i = from; i < v.size(); ++i) e += (double) v[i] * v[i];
        return std::sqrt (e / (double) std::max<size_t> (1, v.size() - from));
    };
    if (what & ProbeTransfer)
    {
        const size_t N = (size_t) (sr / 40.0 * 6.0);
        std::vector<float> in (N), out;
        for (size_t i = 0; i < N; ++i) in[i] = (float) std::sin (2.0 * 3.14159265358979 * 40.0 * (double) i / sr);
        out = in;
        runEffect (t, out, sr);
        std::vector<double> sum (65, 0.0), cnt (65, 0.0);
        for (size_t i = N / 3; i < N; ++i)
        {
            const int bin = std::min (64, std::max (0, (int) std::lround ((in[i] * 0.5f + 0.5f) * 64.0f)));
            sum[(size_t) bin] += out[i]; cnt[(size_t) bin] += 1.0;
        }
        pr.transfer.assign (65, 0.0f);
        float last = -1.0f;
        for (int i = 0; i < 65; ++i)
        {
            if (cnt[(size_t) i] > 0.0) last = (float) (sum[(size_t) i] / cnt[(size_t) i]);
            else if (i > 0) last = pr.transfer[(size_t) i - 1];
            pr.transfer[(size_t) i] = std::isfinite (last) ? last : 0.0f;
        }
    }
    if (what & ProbeLevel)
    {
        pr.level.assign (16, -90.0f);
        const size_t N = 14000;
        for (int k = 0; k < 16; ++k)
        {
            const float a = std::pow (10.0f, (-60.0f + 4.0f * (float) k) / 20.0f);
            std::vector<float> v (N);
            for (size_t i = 0; i < N; ++i) v[i] = a * (float) std::sin (2.0 * 3.14159265358979 * 1000.0 * (double) i / sr);
            runEffect (t, v, sr);
            const double amp = rms (v, N - 3000) * 1.41421356;      // amplitude of the sine that comes out
            pr.level[(size_t) k] = (float) std::max (-90.0, 20.0 * std::log10 (std::max (amp, 1e-6)));
        }
    }
    if (what & ProbeImpulse)
    {
        pr.impulse.assign (32768, 0.0f);
        pr.impulse[0] = 1.0f;
        runEffect (t, pr.impulse, sr);
        for (auto& v : pr.impulse) if (! std::isfinite (v)) v = 0.0f;
    }
    if (what & ProbeResponse)
    {
        std::vector<float> in (16384);
        unsigned seed = 12345u;
        for (auto& v : in) { seed = seed * 1664525u + 1013904223u; v = ((float) (seed >> 8) / 8388608.0f - 1.0f) * 0.25f; }
        auto out = in;
        runEffect (t, out, sr);
        const auto a = fxextra::spectrumAbsDb (in, sr, 120), b = fxextra::spectrumAbsDb (out, sr, 120);
        pr.response.resize (120);
        for (size_t i = 0; i < 120; ++i) pr.response[i] = std::min (60.0f, std::max (-90.0f, b[i] - a[i]));
    }
    return pr;
}

namespace
{
// An effect whose knobs move: the effect is rendered at a few "anchor" settings along the way (more where the knobs move fast)
// and the renders are cross faded, so every effect can be modulated without changing its own code. MIX and TRIM move per sample.
void runModulated (const FxSlot& s, const ModBank& bank, std::vector<float>& buf, double sr, std::vector<float>& outWet,
                   std::vector<float>& outMix, std::vector<float>& outTrim)
{
    const size_t n = buf.size();
    constexpr size_t B = 32;
    const size_t nb = (n + B - 1) / B;
    std::array<std::vector<float>, 8> traj;
    std::array<bool, 8> moving {};
    for (int j = 0; j < 8; ++j)
    {
        const float base = j < kFxParams ? s.p[(size_t) j] : (j == kModParamMix ? s.mix : (s.trimDb + 24.0f) / 36.0f);
        traj[(size_t) j].assign (nb, base);
    }
    for (const auto& a : s.mods)
    {
        if (a.src < 0 || a.src >= kModEnvs || a.param < 0 || a.param > 7) continue;
        if (a.param < kFxParams && a.param >= fxTypeInfo (s.type).numParams) continue;
        moving[(size_t) a.param] = true;
        for (size_t b = 0; b < nb; ++b)
        {
            const float ms = (float) (((double) b + 0.5) * (double) B * 1000.0 / sr);
            traj[(size_t) a.param][b] += a.amount * bank.env[(size_t) a.src].eval (ms);
        }
    }
    for (int j = 0; j < 8; ++j)
        for (float& v : traj[(size_t) j]) v = clampf (v, 0.0f, 1.0f);

    // how far the knobs travel: anchors are spread evenly along that path
    std::vector<double> path (nb, 0.0);
    for (size_t b = 1; b < nb; ++b)
    {
        double step = 0.0;
        for (int j = 0; j < kFxParams; ++j) if (moving[(size_t) j]) step += std::fabs (traj[(size_t) j][b] - traj[(size_t) j][b - 1]);
        path[b] = path[b - 1] + step;
    }
    const bool heavy = s.type == FxType::Reverb || s.type == FxType::CloudSeed || s.type == FxType::Convolution
                       || s.type == FxType::Granular || s.type == FxType::Spectral || s.type == FxType::Warp || s.type == FxType::FilterTable;
    static const int kAnchorsHeavy[3] = { 3, 5, 8 }, kAnchorsLight[3] = { 4, 12, 24 };
    const int q = std::min (std::max (bank.quality, 0), 2);
    const int maxAnchors = heavy ? kAnchorsHeavy[q] : kAnchorsLight[q];
    int K = 1;
    if (path.back() > 1e-4 && nb > 1) K = std::min (maxAnchors, 2 + (int) std::ceil (path.back() / 0.08));
    std::vector<size_t> anchor;      // block indices
    if (K == 1) anchor.push_back (0);
    else
    {
        for (int k = 0; k < K; ++k)
        {
            const double target = path.back() * (double) k / (double) (K - 1);
            size_t b = (size_t) (std::lower_bound (path.begin(), path.end(), target - 1e-12) - path.begin());
            b = std::min (b, nb - 1);
            if (k == 0) b = 0;
            if (k == K - 1) b = nb - 1;
            if (anchor.empty() || b > anchor.back()) anchor.push_back (b);
        }
    }
    const size_t A = anchor.size();
    std::vector<std::vector<float>> renders (A);
    auto renderAnchor = [&] (size_t k)
    {
        FxSlot c = s;
        c.mods.clear();
        for (int j = 0; j < kFxParams; ++j) c.p[(size_t) j] = traj[(size_t) j][anchor[k]];
        renders[k] = buf;
        runEffect (c, renders[k], sr);
    };
    // the anchors do not depend on each other: they render on up to four threads
    const unsigned hw = std::max (1u, std::min (4u, std::thread::hardware_concurrency()));
    if (A >= 3 && hw > 1 && n > 4096)
    {
        std::atomic<size_t> next { 0 };
        auto worker = [&] { for (size_t k; (k = next.fetch_add (1)) < A;) renderAnchor (k); };
        std::vector<std::thread> pool;
        for (unsigned t = 1; t < std::min<unsigned> (hw, (unsigned) A); ++t) pool.emplace_back (worker);
        worker();
        for (auto& th : pool) th.join();
    }
    else
        for (size_t k = 0; k < A; ++k) renderAnchor (k);
    outWet.assign (n, 0.0f);
    std::vector<double> pos (A);
    for (size_t k = 0; k < A; ++k) pos[k] = ((double) anchor[k] + 0.5) * (double) B;
    size_t seg = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double x = (double) i;
        if (A == 1 || x <= pos[0]) outWet[i] = renders[0][i];
        else if (x >= pos[A - 1]) outWet[i] = renders[A - 1][i];
        else
        {
            while (seg + 2 < A && x > pos[seg + 1]) ++seg;
            const float f = (float) ((x - pos[seg]) / std::max (1.0, pos[seg + 1] - pos[seg]));
            outWet[i] = renders[seg][i] * (1.0f - f) + renders[seg + 1][i] * f;
        }
    }
    outMix.resize (n);
    outTrim.resize (n);
    auto at = [&] (int j, size_t i)
    {
        const double bf = std::max (0.0, (double) i / (double) B - 0.5);
        const size_t b0 = std::min (nb - 1, (size_t) bf), b1 = std::min (nb - 1, b0 + 1);
        const float f = (float) (bf - (double) b0);
        return traj[(size_t) j][b0] * (1.0f - f) + traj[(size_t) j][b1] * f;
    };
    for (size_t i = 0; i < n; ++i)
    {
        outMix[i] = at (kModParamMix, i);
        outTrim[i] = db2lin (clampf (at (kModParamTrim, i) * 36.0f - 24.0f, -24.0f, 12.0f));
    }
}
} // namespace

void processRack (const Rack& rack, std::vector<float>& buf, double sr, const ModBank* bank)
{
    if (buf.empty()) return;
    if (bank != nullptr && ! bank->enabled) bank = nullptr;     // modulation switched off for this layer
    std::vector<float> wet, mixv, trimv;
    for (int i = 0; i < rack.count; ++i)
    {
        const FxSlot& s = rack.slots[(size_t) i];
        if (! s.on) continue;
        if (bank != nullptr && ! s.mods.empty())
        {
            runModulated (s, *bank, buf, sr, wet, mixv, trimv);
            for (size_t k = 0; k < buf.size(); ++k)
            {
                float y = wet[k] * trimv[k];
                if (! std::isfinite (y)) y = 0.0f;
                buf[k] = buf[k] * (1.0f - mixv[k]) + y * mixv[k];
            }
            continue;
        }
        if (s.mix <= 0.0f) continue;
        wet = buf;
        runEffect (s, wet, sr);
        const float trim = db2lin (clampf (s.trimDb, -24.0f, 12.0f));
        const float mix = clampf (s.mix, 0.0f, 1.0f);
        for (size_t k = 0; k < buf.size(); ++k)
        {
            float y = wet[k] * trim;
            if (! std::isfinite (y)) y = 0.0f;
            buf[k] = buf[k] * (1.0f - mix) + y * mix;
        }
    }
}

const std::vector<SynthSound>& factorySynthSounds()
{
    static const std::vector<SynthSound> list = []
    {
        std::vector<SynthSound> out;
        for (int st = 0; st < styleCount(); ++st)
        {
            if (st == freeBuildIndex()) continue;
            int counter[(int) Role::Count] = {};
            for (uint32_t seed = 1; seed <= 3; ++seed)
            {
                const KickPatch p = makeStylePatch (st, seed);
                for (const auto& s : p.slots)
                {
                    if (! s.active || s.isSample) continue;
                    const int r = (int) s.role;
                    SynthSound ss;
                    ss.category = roleName (s.role);
                    ss.name = std::string (styleName (st)) + " " + (++counter[r] < 10 ? "0" : "") + std::to_string (counter[r]);
                    ss.params = s;
                    ss.params.rack = Rack();
                    ss.params.ampMseg = Mseg(); ss.params.pitchMseg = Mseg();
                    ss.params.volumeDb = 0.0f; ss.params.pitchSemis = 0.0f; ss.params.stretch = 1.0f;
                    ss.params.mute = ss.params.solo = ss.params.lock = false;
                    out.push_back (std::move (ss));
                }
            }
        }
        return out;
    }();
    return list;
}

void randomizeRack (Rack& rack, uint32_t seed)
{
    Rng rng (seed);
    rack = Rack();
    const int n = rng.irange (1, 3);
    // kick friendly picks, weighted towards the useful ones
    static const FxType pool[] = { FxType::Distortion, FxType::Distortion, FxType::Clipper, FxType::Filters, FxType::Finisher,
                                   FxType::TransientShaper, FxType::Compressor, FxType::Multiband, FxType::BitCrush,
                                   FxType::Saturator, FxType::Waveshaper, FxType::Plasma };
    for (int i = 0; i < n; ++i)
    {
        FxSlot s = makeFxSlot (pool[rng.irange (0, (int) (sizeof (pool) / sizeof (pool[0])) - 1)]);
        const auto& info = fxTypeInfo (s.type);
        for (int k = 0; k < info.numParams; ++k) s.p[(size_t) k] = clampf (s.p[(size_t) k] + rng.range (-0.25f, 0.25f), 0.0f, 1.0f);
        if (info.numModes > 0) s.mode = rng.irange (0, info.numModes - 1);
        rack.add (s.type);
        rack.slots[(size_t) rack.count - 1] = s;
    }
}

std::vector<float> rackInput (const KickPatch& patch, int layer, int fxIndex, double sr)
{
    KickPatch p = patch;
    const Rack& src = layer < 0 ? patch.masterRack : patch.slots[(size_t) std::max (0, layer)].rack;
    Rack head;
    head.count = std::min (std::max (fxIndex, 0), src.count);
    for (int i = 0; i < head.count; ++i) head.slots[(size_t) i] = src.slots[(size_t) i];
    std::vector<float> buf;
    if (layer < 0)
    {
        p.masterRack = Rack();
        buf = renderKick (p, sr);
    }
    else
    {
        auto& sl = p.slots[(size_t) layer];
        sl.rack = Rack();
        buf = renderSlot (sl, sr);
    }
    processRack (head, buf, sr, layer < 0 ? nullptr : &patch.slots[(size_t) layer].mod);
    return buf;
}

} // namespace kf
