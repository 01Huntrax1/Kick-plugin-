#include "KickWt.h"
#include "KickCore.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <map>
#include <mutex>

namespace kf
{
const int kWtFrameSizes[kWtFrameSizeCount] = { 256, 512, 1024, 2048, 4096 };

const char* wtWarpName (int m)
{
    static const char* n[kWtWarpModes] = { "Off", "Bend +", "Bend -", "Sync", "PWM", "Mirror", "Flip", "Quantize", "Fold", "Smear", "Ripple", "Stairs", "Fold Phase", "Clip",
                                            "Rectify", "Wrap", "Asym", "Drive", "Pinch", "Spread", "Slice", "Twin", "Cheby 3", "Cheby 5", "Deadzone", "Expand", "Compress" };
    return m >= 0 && m < kWtWarpModes ? n[m] : "";
}

const char* wtMorphName (int m)
{
    static const char* n[3] = { "Fade", "Smooth", "Stepped" };
    return m >= 0 && m < 3 ? n[m] : "";
}

bool wtIsPhaseWarp (int m)
{
    return (m >= 1 && m <= 6) || (m >= 9 && m <= 12) || (m >= 18 && m <= 21);
}

namespace
{
using cd = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

void fft (std::vector<cd>& a, int sign)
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
        const double ang = sign * 2.0 * kPi / (double) len;
        const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            cd w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k, w *= wl)
            {
                const cd u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
        }
    }
}

float warpPhase (int mode, float amt, float ph)
{
    switch (mode)
    {
        case 1: return std::pow (ph, 1.0f + 3.0f * amt);
        case 2: return 1.0f - std::pow (1.0f - ph, 1.0f + 3.0f * amt);
        case 3: { const float x = ph * (1.0f + 7.0f * amt); return x - std::floor (x); }
        case 4: { const float w = 0.5f - 0.45f * amt; return ph < w ? ph * 0.5f / w : 0.5f + (ph - w) * 0.5f / (1.0f - w); }
        case 5: { float x = ph * (1.0f + amt); if (x > 1.0f) x = 2.0f - x; return std::min (1.0f, std::max (0.0f, x)); }
        case 6: return ph * (1.0f - amt) + (1.0f - ph) * amt;
        case 9: return ph + amt * 0.159155f * std::sin (6.2831853f * ph);
        case 10: return ph + amt * 0.05f * std::sin (31.415927f * ph);
        case 11:
        {
            const float x = ph * 4.0f, i = std::floor (x), f = x - i, s = f * f * (3.0f - 2.0f * f);
            return (i + f + (s - f) * amt) * 0.25f;
        }
        case 12:
        {
            const float x = ph * (1.0f + 3.0f * amt) * 0.5f, t = (x - std::floor (x)) * 2.0f;
            return t < 1.0f ? t : 2.0f - t;
        }
        case 18: { const float x = ph * 2.0f - 1.0f, a = std::pow (std::fabs (x), 1.0f + 3.0f * amt); return 0.5f + 0.5f * (x < 0.0f ? -a : a); }
        case 19: { const float x = ph * 2.0f - 1.0f, a = std::pow (std::fabs (x), 1.0f / (1.0f + 3.0f * amt)); return 0.5f + 0.5f * (x < 0.0f ? -a : a); }
        case 20: return std::min (1.0f, std::max (0.0f, ph / (1.0f - 0.9f * amt)));
        case 21: { const float x = ph * 2.0f; return ph + (x - std::floor (x) - ph) * amt; }
        default: return ph;
    }
}

float warpAmp (int mode, float amt, float y)
{
    switch (mode)
    {
        case 7: { const float s = 2.0f + (1.0f - amt) * 254.0f; return std::floor (y * s + 0.5f) / s; }
        case 8: return y * (1.0f - amt) + amt * std::sin (y * (1.0f + 4.0f * amt) * 1.5708f);
        case 13: return std::min (1.0f, std::max (-1.0f, y * (1.0f + 6.0f * amt)));
        case 14: return y + (std::fabs (y) - y) * amt;
        case 15: { const float z = y * (1.0f + 3.0f * amt); return z - 2.0f * std::floor ((z + 1.0f) * 0.5f); }
        case 16: return y > 0.0f ? y : y * (1.0f - 0.9f * amt);
        case 17: { const float d = 1.0f + 6.0f * amt; return std::tanh (y * d) / std::tanh (d); }
        case 22: return y + (4.0f * y * y * y - 3.0f * y - y) * amt;
        case 23: { const float y2 = y * y; return y + (y * (16.0f * y2 * y2 - 20.0f * y2 + 5.0f) - y) * amt; }
        case 24: { const float d = amt * 0.5f, a = std::max (std::fabs (y) - d, 0.0f) / (1.0f - d); return y < 0.0f ? -a : a; }
        case 25: { const float a = std::pow (std::fabs (y), 1.0f + 2.0f * amt); return y < 0.0f ? -a : a; }
        case 26: { const float a = std::pow (std::fabs (y), 1.0f / (1.0f + 2.0f * amt)); return y < 0.0f ? -a : a; }
        default: return y;
    }
}

// cubic (Catmull-Rom) read of one cycle of len samples, x in samples
float readCycle (const float* c, int len, float x)
{
    const int mask = len - 1, i = (int) x;
    const float t = x - (float) i;
    const float p0 = c[(i - 1) & mask], p1 = c[i & mask], p2 = c[(i + 1) & mask], p3 = c[(i + 2) & mask];
    return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
}
} // namespace

std::vector<WtFrame> wtFramesFromFile (const std::vector<float>& mono, int frameSizeIndex)
{
    std::vector<WtFrame> out;
    if (mono.empty()) return out;
    const int fs = kWtFrameSizes[std::min (std::max (frameSizeIndex, 0), kWtFrameSizeCount - 1)];
    const size_t len = mono.size();
    const size_t nf = len >= (size_t) fs ? std::min<size_t> (kWtMaxFrames, len / (size_t) fs) : 1;
    const size_t flen = len >= (size_t) fs ? (size_t) fs : len;
    for (size_t f = 0; f < nf; ++f)
    {
        WtFrame q ((size_t) kWtLen);
        const float* src = mono.data() + f * flen;
        for (int i = 0; i < kWtLen; ++i)
        {
            const double p = (double) i * (double) flen / (double) kWtLen;
            const size_t i0 = (size_t) p;
            const double fr = p - (double) i0;
            const float a = src[i0 % flen], b = src[(i0 + 1) % flen];
            q[(size_t) i] = a + (b - a) * (float) fr;
        }
        double mean = 0.0;
        for (float v : q) mean += v;
        mean /= kWtLen;
        for (float& v : q) v -= (float) mean;
        out.push_back (std::move (q));
    }
    return out;
}

int wtAutoFrameSizeIndex (size_t length)
{
    if (length >= 2048 && length % 2048 == 0) return 3;
    if (length >= 4096 && length % 4096 == 0) return 4;
    if (length >= 1024 && length % 1024 == 0) return 2;
    if (length >= 512 && length % 512 == 0) return 1;
    if (length >= 256 && length % 256 == 0) return 0;
    return 3;
}

std::shared_ptr<const WtTable> wtBuild (const std::vector<WtFrame>& frames)
{
    auto t = std::make_shared<WtTable>();
    t->frames = (int) std::min<size_t> (frames.size(), kWtMaxFrames);
    for (int l = 0; l < kWtLevels; ++l) t->level[(size_t) l].assign ((size_t) t->frames * (size_t) (kWtLen >> l), 0.0f);
    std::vector<cd> spec ((size_t) kWtLen);
    for (int f = 0; f < t->frames; ++f)
    {
        const auto& fr = frames[(size_t) f];
        for (int i = 0; i < kWtLen; ++i) spec[(size_t) i] = cd ((double) (i < (int) fr.size() ? fr[(size_t) i] : 0.0f), 0.0);
        fft (spec, -1);
        std::copy (fr.begin(), fr.begin() + std::min<size_t> (fr.size(), (size_t) kWtLen), t->level[0].begin() + (long) ((size_t) f * kWtLen));
        for (int l = 1; l < kWtLevels; ++l)
        {
            const int len = kWtLen >> l;
            std::vector<cd> c ((size_t) len, cd (0.0, 0.0));
            for (int k = 1; k < len / 2; ++k) { c[(size_t) k] = spec[(size_t) k]; c[(size_t) (len - k)] = std::conj (spec[(size_t) k]); }
            fft (c, +1);
            float* dst = t->level[(size_t) l].data() + (size_t) f * (size_t) len;
            for (int i = 0; i < len; ++i) dst[i] = (float) (c[(size_t) i].real() / (double) kWtLen);
        }
    }
    return t;
}

std::vector<WtFrame> wtDefaultFrames()
{
    std::vector<WtFrame> out;
    auto mk = [] (int shape)
    {
        WtFrame q ((size_t) kWtLen);
        for (int i = 0; i < kWtLen; ++i)
        {
            const double p = (double) i / kWtLen;
            double v = 0.0;
            if (shape == 0) v = std::sin (2.0 * kPi * p);
            else if (shape == 1) v = p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;
            else if (shape == 2) v = 1.0 - 2.0 * p;
            else v = p < 0.5 ? 1.0 : -1.0;
            q[(size_t) i] = (float) v;
        }
        return q;
    };
    // band limited versions of the saw and the square come from the mip levels, so the raw shapes are fine here
    for (int s = 0; s < 4; ++s) out.push_back (mk (s));
    return out;
}

std::shared_ptr<const SampleData> wtToSample (const std::vector<WtFrame>& frames)
{
    auto d = std::make_shared<SampleData>();
    d->rate = 44100;
    for (const auto& f : frames) d->mono.insert (d->mono.end(), f.begin(), f.end());
    return d;
}

std::shared_ptr<const WtTable> wtPrepare (const std::shared_ptr<const SampleData>& data, int frameSizeIndex)
{
    static std::mutex m;
    struct Entry { std::weak_ptr<const SampleData> src; int fs; std::shared_ptr<const WtTable> table; };
    static std::vector<Entry> cache;
    if (data == nullptr || data->mono.empty())
    {
        static std::shared_ptr<const WtTable> def = wtBuild (wtDefaultFrames());
        return def;
    }
    std::lock_guard<std::mutex> lock (m);
    cache.erase (std::remove_if (cache.begin(), cache.end(), [] (const Entry& e) { return e.src.expired(); }), cache.end());
    for (auto& e : cache) if (e.fs == frameSizeIndex && e.src.lock() == data) return e.table;
    auto t = wtBuild (wtFramesFromFile (data->mono, frameSizeIndex));
    cache.push_back ({ data, frameSizeIndex, t });
    return t;
}

WtOsc::WtOsc (std::shared_ptr<const WtTable> t, const WtParams& p, double startPhase) : table (std::move (t)), prm (p)
{
    prm.uni = std::min (7, std::max (1, prm.uni));
    phase.fill (startPhase);
    for (int j = 0; j < prm.uni; ++j)
    {
        const float d = prm.uni == 1 ? 0.0f : 2.0f * (float) j / (float) (prm.uni - 1) - 1.0f;
        ratio[(size_t) j] = std::pow (2.0, (double) (prm.detune * 50.0f * d) / 1200.0);
    }
}

float WtOsc::step (double sr, double freq, float pos, const float amount[3])
{
    const WtTable& T = *table;
    const int nFr = std::max (1, T.frames);
    const float fp = std::min (1.0f, std::max (0.0f, pos)) * (float) (nFr - 1);
    int fa = std::min (nFr - 1, std::max (0, (int) fp)), fb = std::min (fa + 1, nFr - 1);
    float ff = fp - (float) fa;
    if (prm.morph == 2) { fa = std::min (nFr - 1, std::max (0, (int) (fp + 0.5f))); fb = fa; ff = 0.0f; }
    const int fm = std::max (fa - 1, 0), fc = std::min (fb + 1, nFr - 1);
    const int bias = (int) std::lround ((1.0f - std::min (1.0f, std::max (0.0f, prm.tone))) * 6.0f);
    const bool warped = prm.mode[0] != 0 || prm.mode[1] != 0 || prm.mode[2] != 0;
    const int n = prm.uni;

    float sum = 0.0f, gsum = 0.0f;
    for (int j = 0; j < n; ++j)
    {
        const float d = n == 1 ? 0.0f : 2.0f * (float) j / (float) (n - 1) - 1.0f;
        const double f = std::min (sr * 0.45, std::max (1.0, freq * ratio[(size_t) j]));
        const float g = n == 1 || std::fabs (d) < 0.01f ? 1.0f : prm.blend;
        float rp = (float) phase[(size_t) j];
        for (int w = 0; w < 3; ++w) if (wtIsPhaseWarp (prm.mode[w])) rp = warpPhase (prm.mode[w], amount[w], rp);
        rp = std::min (0.99999f, std::max (0.0f, rp));
        int lvl = 0;
        while (lvl < kWtLevels - 1 && (double) (kWtLen >> lvl) * f > sr) ++lvl;
        lvl = std::min (kWtLevels - 1, lvl + bias);
        const int len = kWtLen >> lvl;
        const float x = rp * (float) len;
        float y = readCycle (T.cycle (lvl, fa), len, x);
        if (fb != fa && ff > 0.0f)
        {
            const float vb = readCycle (T.cycle (lvl, fb), len, x);
            if (prm.morph == 1)
            {
                const float p0 = readCycle (T.cycle (lvl, fm), len, x), p3 = readCycle (T.cycle (lvl, fc), len, x), va = y;
                y = va + 0.5f * ff * (vb - p0 + ff * (2.0f * p0 - 5.0f * va + 4.0f * vb - p3 + ff * (3.0f * (va - vb) + p3 - p0)));
            }
            else y += (vb - y) * ff;
        }
        for (int w = 0; w < 3; ++w) if (prm.mode[w] != 0 && ! wtIsPhaseWarp (prm.mode[w])) y = warpAmp (prm.mode[w], amount[w], y);
        sum += y * g;
        gsum += g * g;
        phase[(size_t) j] += f / sr;
        if (phase[(size_t) j] >= 1.0) phase[(size_t) j] -= 1.0;
    }
    float y = sum / std::sqrt (std::max (gsum, 1e-6f));
    if (warped)   // warping moves the average of the cycle: take the DC out again
    {
        const float o = y - dcIn + 0.9995f * dcOut;
        dcIn = y; dcOut = o;
        y = o;
    }
    return y;
}
} // namespace kf
