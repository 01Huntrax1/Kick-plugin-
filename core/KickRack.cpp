// Cetanu layer FX rack: eight small, deterministic effects that run per layer.
// Every effect has up to six normalised (0..1) parameters, an optional mode, and the
// common Mix / Trim controls. The meaning and the range of the knobs live in one place
// (fxTypeInfo, mapping helpers, fxParamText) so the UI can stay generic.
#include "KickCore.h"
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
    { "Filter",     "Filter / EQ", 5, { "CUTOFF", "RESO", "DRIVE", "SWEEP", "SWEEP TIME", "" },
      5, { "LP 12", "LP 24", "HP 12", "BP", "Notch" } },
    { "EQ",         "Filter / EQ", 6, { "LOW", "LOW FREQ", "MID", "MID FREQ", "MID Q", "HIGH" }, 0, {} },
    { "Transient",  "Dynamics", 3, { "ATTACK", "SUSTAIN", "SPEED", "", "", "" }, 0, {} },
    { "Compressor", "Dynamics", 5, { "THRESH", "RATIO", "ATTACK", "RELEASE", "MAKEUP", "" }, 0, {} },
    { "Comb",       "Creative", 3, { "FREQ", "FEEDBACK", "DAMP", "", "", "" }, 2, { "Positive", "Negative" } },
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

void fxFilter (const FxSlot& s, std::vector<float>& b, double sr)
{
    const float base = logmap (s.p[0], 20.0f, 20000.0f);
    const float q = lin (s.p[1], 0.55f, 14.0f);
    const float k = 1.0f / q;
    const float drive = db2lin (lin (s.p[2], 0.0f, 24.0f));
    const float octs = bip (s.p[3], 4.0f);
    const float tau = logmap (s.p[4], 5.0f, 500.0f) * 0.001f * (float) sr;
    const float decay = std::exp (-1.0f / std::max (1.0f, tau));
    Svf f1, f2;
    float env = 1.0f;
    const bool sweep = std::fabs (octs) > 0.02f;
    float g = 0.0f;
    for (size_t i = 0; i < b.size(); ++i)
    {
        if (sweep || i == 0)
        {
            const float fc = clampf (base * std::pow (2.0f, octs * env), 15.0f, (float) sr * 0.45f);
            g = (float) std::tan (kPi * fc / sr);
        }
        env *= decay;
        float x = b[i];
        if (drive > 1.001f) x = std::tanh (x * drive) / std::tanh (drive * 0.7f + 0.3f);
        float lp, bp, hp;
        f1.run (x, g, k, lp, bp, hp);
        float y;
        switch (s.mode)
        {
            case 1: { float l2, b2, h2; f2.run (lp, g, k, l2, b2, h2); y = l2; break; }
            case 2: y = hp; break;
            case 3: y = bp * k; break;
            case 4: y = x - bp * k; break;
            default: y = lp; break;
        }
        b[i] = y;
    }
}

void fxEq (const FxSlot& s, std::vector<float>& b, double sr)
{
    Bq lo, mid, hi;
    lo.set (Bq::Low, sr, logmap (s.p[1], 30.0f, 300.0f), bip (s.p[0], 15.0f), 0.7);
    mid.set (Bq::Bell, sr, logmap (s.p[3], 100.0f, 8000.0f), bip (s.p[2], 15.0f), logmap (s.p[4], 0.3f, 6.0f));
    hi.set (Bq::High, sr, 5000.0, bip (s.p[5], 15.0f), 0.7);
    for (float& v : b) v = hi.process (mid.process (lo.process (v)));
}

void fxTransient (const FxSlot& s, std::vector<float>& b, double sr)
{
    const float speed = logmap (s.p[2], 0.4f, 4.0f);   // scales the follower times
    auto coef = [&] (double ms) { return (float) std::exp (-1.0 / (ms * speed * 0.001 * sr)); };
    const float fa = coef (0.5), fr = coef (15.0), sa = coef (20.0), sr_ = coef (120.0);
    const float atk = bip (s.p[0], 12.0f), sus = bip (s.p[1], 12.0f);
    float ef = 0, es = 0;
    for (float& v : b)
    {
        const float ax = std::fabs (v);
        ef = ax > ef ? fa * ef + (1 - fa) * ax : fr * ef + (1 - fr) * ax;
        es = ax > es ? sa * es + (1 - sa) * ax : sr_ * es + (1 - sr_) * ax;
        const float d = clampf ((ef - es) / (es + 1e-4f), -1.0f, 1.0f);
        v *= db2lin (atk * std::max (0.0f, d) + sus * std::max (0.0f, -d));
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

void fxComb (const FxSlot& s, std::vector<float>& b, double sr)
{
    const float f = logmap (s.p[0], 30.0f, 1500.0f);
    const float fb = clampf (s.p[1], 0.0f, 1.0f) * 0.95f * (s.mode == 1 ? -1.0f : 1.0f);
    const float damp = clampf (s.p[2], 0.0f, 1.0f) * 0.9f;
    const int cap = (int) (sr / 30.0) + 4;
    std::vector<float> line ((size_t) cap, 0.0f);
    const float delay = (float) (sr / f);
    const float comp = 1.0f - std::fabs (fb) * 0.7f;
    float lpz = 0.0f;
    int w = 0;
    for (float& v : b)
    {
        float rp = (float) w - delay;
        while (rp < 0.0f) rp += (float) cap;
        const int i0 = (int) rp, i1 = (i0 + 1) % cap;
        const float fr = rp - (float) i0;
        const float d = line[(size_t) i0] * (1.0f - fr) + line[(size_t) i1] * fr;
        lpz = d * (1.0f - damp) + lpz * damp;
        line[(size_t) w] = v + lpz * fb;
        w = (w + 1) % cap;
        v = (v + lpz * fb) * comp;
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
        case FxType::Filter:      fxFilter (s, b, sr); break;
        case FxType::Eq:          fxEq (s, b, sr); break;
        case FxType::Transient:   fxTransient (s, b, sr); break;
        case FxType::Compressor:  fxCompressor (s, b, sr); break;
        case FxType::Comb:        fxComb (s, b, sr); break;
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
        case FxType::Filter:
            switch (i)
            {
                case 0: return hz (logmap (p, 20.0f, 20000.0f));
                case 1: return fmt ("Q %.2f", lin (p, 0.55f, 14.0f));
                case 2: return fmt ("%.1f dB", lin (p, 0.0f, 24.0f));
                case 3: return fmt ("%+.1f oct", bip (p, 4.0f));
                default: return fmt ("%.0f ms", logmap (p, 5.0f, 500.0f));
            }
        case FxType::Eq:
            switch (i)
            {
                case 0: return dbs (bip (p, 15.0f));
                case 1: return hz (logmap (p, 30.0f, 300.0f));
                case 2: return dbs (bip (p, 15.0f));
                case 3: return hz (logmap (p, 100.0f, 8000.0f));
                case 4: return fmt ("Q %.2f", logmap (p, 0.3f, 6.0f));
                default: return dbs (bip (p, 15.0f));
            }
        case FxType::Transient:
            switch (i)
            {
                case 0: case 1: return dbs (bip (p, 12.0f));
                default: return fmt ("%.2fx", logmap (p, 0.4f, 4.0f));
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
        case FxType::Comb:
            switch (i)
            {
                case 0: return hz (logmap (p, 30.0f, 1500.0f));
                case 1: return fmt ("%.0f %%", clampf (p, 0.0f, 1.0f) * 95.0);
                default: return fmt ("%.0f %%", clampf (p, 0.0f, 1.0f) * 100.0);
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
        case FxType::Filter:     s.p = { 0.75f, 0.2f, 0.0f, 0.5f, 0.4f, 0.5f }; break;
        case FxType::Eq:         s.p = { 0.5f, 0.35f, 0.5f, 0.45f, 0.5f, 0.5f }; break;
        case FxType::Transient:  s.p = { 0.7f, 0.5f, 0.45f, 0.5f, 0.5f, 0.5f }; break;
        case FxType::Compressor: s.p = { 0.6f, 0.4f, 0.25f, 0.4f, 0.2f, 0.5f }; break;
        case FxType::Comb:       s.p = { 0.3f, 0.6f, 0.3f, 0.5f, 0.5f, 0.5f }; s.mix = 0.5f; break;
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

void processRack (const Rack& rack, std::vector<float>& buf, double sr)
{
    if (buf.empty()) return;
    std::vector<float> wet;
    for (int i = 0; i < rack.count; ++i)
    {
        const FxSlot& s = rack.slots[(size_t) i];
        if (! s.on || s.mix <= 0.0f) continue;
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
    static const FxType pool[] = { FxType::Distortion, FxType::Distortion, FxType::Clipper, FxType::Filter, FxType::Eq,
                                   FxType::Transient, FxType::Compressor, FxType::Comb, FxType::BitCrush,
                                   FxType::Saturator, FxType::Waveshaper, FxType::Plasma };
    for (int i = 0; i < n; ++i)
    {
        FxSlot s = makeFxSlot (pool[rng.irange (0, (int) (sizeof (pool) / sizeof (pool[0])) - 1)]);
        const auto& info = fxTypeInfo (s.type);
        for (int k = 0; k < info.numParams; ++k) s.p[(size_t) k] = clampf (s.p[(size_t) k] + rng.range (-0.25f, 0.25f), 0.0f, 1.0f);
        if (info.numModes > 0) s.mode = rng.irange (0, info.numModes - 1);
        if (s.type == FxType::Comb) s.mix = rng.range (0.2f, 0.5f);
        rack.add (s.type);
        rack.slots[(size_t) rack.count - 1] = s;
    }
}
} // namespace kf
