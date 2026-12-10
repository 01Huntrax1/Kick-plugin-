// Vendored from github.com/01Huntrax1/njohrr (native_ui/NjoFactory.cpp), GPL-3.0: the generated factory wavetables (sets 1 and 2; the
// recorded AKWF set is left out). Every table is built additively (band-limited, DC free), mono, frames of 2048 samples.
// Written once into <root>/Samples/Wavetables/Factory/<Folder>/ so that they show up in the Sound Vault.
#include "NjoFactoryWavetables.h"
#include <cmath>
#include <complex>
#include <functional>

namespace njo
{
    namespace
    {
        using cd = std::complex<double>;
        constexpr int N = 2048, H = N / 2;       // harmonics 1 .. H-1 are used
        constexpr double PEAK = 0.97, PI = 3.14159265358979323846;
        using Vec = std::vector<double>;

        // in-place radix-2 FFT, sign -1 forward / +1 inverse (not normalized)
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
                const double ang = sign * 2.0 * PI / (double) len;
                const cd wl (std::cos (ang), std::sin (ang));
                for (size_t i = 0; i < n; i += len)
                {
                    cd w (1.0, 0.0);
                    for (size_t k = 0; k < len / 2; ++k, w *= wl)
                    {
                        cd u = a[i + k], v = a[i + k + len / 2] * w;
                        a[i + k] = u + v; a[i + k + len / 2] = u - v;
                    }
                }
            }
        }

        Vec normalized (Vec x)
        {
            double m = 0; for (double v : x) m = std::max (m, std::abs (v));
            if (m > 1e-9) for (double& v : x) v = v / m * PEAK;
            return x;
        }

        // one cycle = sum over h of amp[h] * sin (2 pi h n / N + ph[h]); band-limited, normalized
        Vec frame (const Vec& amp, const Vec* ph = nullptr)
        {
            std::vector<cd> c ((size_t) N, cd (0, 0));
            for (int k = 1; k < H; ++k) c[(size_t) k] = std::polar (amp[(size_t) k], ph ? (*ph)[(size_t) k] : 0.0);
            fft (c, +1);
            Vec x ((size_t) N);
            for (int n = 0; n < N; ++n) x[(size_t) n] = c[(size_t) n].imag();
            return normalized (x);
        }

        // spectrum (amplitude / phase) of a one-cycle waveform of any length that is a power of two
        void analyse (const Vec& w, Vec& a, Vec& p)
        {
            std::vector<cd> c (w.size());
            for (size_t i = 0; i < w.size(); ++i) c[i] = cd (w[i], 0.0);
            fft (c, -1);
            a.assign ((size_t) H + 1, 0.0); p.assign ((size_t) H + 1, 0.0);
            for (int k = 1; k < H; ++k)
            {
                a[(size_t) k] = std::abs (c[(size_t) k]) / ((double) w.size() / 2.0);
                p[(size_t) k] = std::arg (c[(size_t) k]) + PI / 2;
            }
        }

        Vec fromWave (const Vec& w) { Vec a, p; analyse (w, a, p); return frame (a, &p); }


        // amplitude recipes (index = harmonic number)
        Vec ampSaw()  { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k < H; ++k) a[(size_t) k] = 1.0 / k; return a; }
        Vec ampSq()   { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k < H; k += 2) a[(size_t) k] = 1.0 / k; return a; }
        Vec ampTri()  { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k < H; k += 2) a[(size_t) k] = 1.0 / ((double) k * k); return a; }
        Vec phTri()   { Vec p ((size_t) H + 1, 0.0); for (int k = 1; k <= H; ++k) p[(size_t) k] = ((k - 1) / 2) % 2 == 0 ? 0.0 : PI; return p; }
        Vec ampSine() { Vec a ((size_t) H + 1, 0.0); a[1] = 1.0; return a; }

        Vec pulse (double w)
        {
            Vec a ((size_t) H + 1, 0.0), p ((size_t) H + 1, 0.0);
            for (int k = 1; k < H; ++k) { a[(size_t) k] = std::sin (PI * k * w) / k; p[(size_t) k] = PI / 2 - PI * k * w; }
            return frame (a, &p);
        }

        std::vector<Vec> morph (const Vec& f0, const Vec& f1, int n)
        {
            std::vector<Vec> out;
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / (n - 1);
                Vec x (f0.size());
                for (size_t j = 0; j < x.size(); ++j) x[j] = (1 - t) * f0[j] + t * f1[j];
                out.push_back (normalized (x));
            }
            return out;
        }

        // frames with 1, 2, ... 64 harmonics (the fractional top harmonic fades in)
        std::vector<Vec> grow (const Vec& amp, int n)
        {
            std::vector<Vec> out;
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / (n - 1), nh = 1 + t * 63;
                Vec a (amp);
                for (int k = 0; k <= H; ++k) a[(size_t) k] *= std::min (1.0, std::max (0.0, nh - (k - 1)));
                out.push_back (frame (a));
            }
            return out;
        }

        Vec cyc2 (const std::function<double (double, double)>& fn, double k) { Vec x ((size_t) N); for (int n = 0; n < N; ++n) x[(size_t) n] = fn (2 * PI * n / N, k); return x; }
        Vec cyc (double (*fn) (double)) { Vec x ((size_t) N); for (int n = 0; n < N; ++n) x[(size_t) n] = fn (2 * PI * n / N); return x; }

        Vec syncFrame (double r)
        {
            const int M = N * 16;
            Vec x ((size_t) M);
            for (int n = 0; n < M; ++n) { double ph = std::fmod ((double) n / M * r, 1.0); x[(size_t) n] = 2 * ph - 1; }
            return fromWave (x);
        }

        Vec fmFrame (double idx)
        {
            Vec x ((size_t) N);
            for (int n = 0; n < N; ++n) { double t = 2 * PI * n / N; x[(size_t) n] = std::sin (t + idx * std::sin (t)); }
            return fromWave (x);
        }

        Vec resoFrame (double pos)
        {
            const double c = 1 + pos * 40, q = 6.0;
            Vec a = ampSaw();
            for (int k = 0; k <= H; ++k)
            {
                double res = 1 + q * std::exp (-0.5 * std::pow ((k - c) / 1.2, 2.0));
                double env = k < c * 3 + 8 ? 1.0 : std::exp (-(k - c * 3 - 8) / 6.0);
                a[(size_t) k] *= res * env;
            }
            return frame (a);
        }

        Vec vowelAmp (int v)
        {
            static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };   // A E I O U
            static const double BW[3] = { 80, 90, 120 }, G[3] = { 1.0, 0.6, 0.35 };
            Vec a = ampSaw();
            for (int k = 0; k <= H; ++k)
            {
                double f = k * 130.0, e = 0;
                for (int j = 0; j < 3; ++j) e += G[j] * std::exp (-0.5 * std::pow ((f - F[v][j]) / BW[j], 2.0));
                a[(size_t) k] *= e + 0.02;
            }
            return a;
        }

        void add (std::vector<FactoryTable>& out, const char* name, const std::vector<Vec>& frames)
        {
            FactoryTable t; t.name = name;
            for (auto& f : frames) for (double v : f) t.samples.push_back ((float) v);
            out.push_back (std::move (t));
        }

        bool writeWav (const juce::File& f, const std::vector<float>& s)
        {
            juce::MemoryOutputStream o;
            const int bytes = (int) s.size() * 2;
            auto u32 = [&] (int v) { o.writeInt (v); };
            o.write ("RIFF", 4); u32 (36 + bytes); o.write ("WAVE", 4); o.write ("fmt ", 4); u32 (16);
            o.writeShort (1); o.writeShort (1); u32 (44100); u32 (44100 * 2); o.writeShort (2); o.writeShort (16);
            o.write ("data", 4); u32 (bytes);
            for (float v : s) o.writeShort ((short) juce::jlimit (-32768, 32767, (int) std::lround (v * 32767.0f)));
            return f.replaceWithData (o.getData(), o.getDataSize());
        }
    }

    std::vector<FactoryTable> makeFactoryWavetables()
    {
        std::vector<FactoryTable> out;
        const Vec sine = frame (ampSine()), triP = phTri(), tri = frame (ampTri(), &triP), saw = frame (ampSaw()), sq = frame (ampSq());

        add (out, "Basic Shapes", { sine, tri, saw, sq, pulse (0.25), pulse (0.125),
            fromWave (cyc ([] (double t) { return std::max (std::sin (t), 0.0); })),
            fromWave (cyc ([] (double t) { return std::abs (std::sin (t)); })) });
        add (out, "Sine to Saw",      grow (ampSaw(), 64));
        add (out, "Sine to Square",   grow (ampSq(), 64));
        add (out, "Triangle to Saw",  morph (tri, saw, 64));
        add (out, "Saw to Square",    morph (saw, sq, 64));
        add (out, "Sine to Triangle", morph (sine, tri, 32));

        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (pulse (0.5 - 0.47 * i / 63)); add (out, "PWM", f); }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (syncFrame (1 + 7.0 * i / 63)); add (out, "Hard Sync", f); }
        { std::vector<Vec> f; for (int k = 1; k <= 32; ++k) { Vec a ((size_t) H + 1, 0.0); a[(size_t) k] = 1.0; f.push_back (frame (a)); } add (out, "Harmonics", f); }
        {
            Vec a ((size_t) H + 1, 0.0); for (int k = 1; k <= H; k += 2) a[(size_t) k] = 1.0 / std::sqrt ((double) k);
            add (out, "Odd Harmonics", grow (a, 32));   // 32 frames
        }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (fmFrame (8.0 * i / 63)); add (out, "FM Sine", f); }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (resoFrame ((double) i / 63)); add (out, "Resonant Saw", f); }
        {
            std::vector<Vec> f;
            for (int v = 0; v < 4; ++v)
                for (int i = 0; i < 8; ++i)
                {
                    const double t = i / 8.0; Vec a = vowelAmp (v), b = vowelAmp (v + 1);
                    for (size_t k = 0; k < a.size(); ++k) a[k] = (1 - t) * a[k] + t * b[k];
                    f.push_back (frame (a));
                }
            f.push_back (frame (vowelAmp (4)));
            add (out, "Vowels", f);
        }
        {
            static const int bars[9] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
            static const double w[8][9] = { { 1, 0, 0, 0, 0, 0, 0, 0, 0 }, { 1, 1, 0, 0, 0, 0, 0, 0, 0 }, { 1, 1, 1, 0, 0, 0, 0, 0, 0 }, { 1, .8, .6, .8, 0, 0, 0, 0, 0 },
                                            { 1, .8, .6, .8, .5, .4, .3, .2, .2 }, { .8, 1, 1, 1, .8, .6, .5, .4, .3 }, { .5, 1, .3, .8, .2, .6, .1, .4, .1 }, { 0, 1, 0, 1, 0, 1, 0, 1, 0 } };
            std::vector<Vec> f;
            for (auto& row : w) { Vec a ((size_t) H + 1, 0.0); for (int j = 0; j < 9; ++j) a[(size_t) bars[j]] = row[j]; f.push_back (frame (a)); }
            add (out, "Organ", f);
        }
        // ---- set 2 (appended: a start installs only the tables after those the marker counts)
        using Fn = std::function<double (double, double)>;   // (t in 0..2pi, k in 0..1) -> value
        auto sweep = [&] (const char* name, int frames, Fn fn) { std::vector<Vec> f; for (int i = 0; i < frames; ++i) f.push_back (fromWave (cyc2 (fn, (double) i / (frames - 1)))); add (out, name, f); };
        auto sawf = [] (double t) { return 2.0 * (t / (2 * PI) - std::floor (t / (2 * PI))) - 1.0; };
        const Vec pul2 = pulse (0.2);
        add (out, "Triangle to Square", morph (tri, sq, 32));
        add (out, "Sine to Pulse",      morph (sine, pul2, 32));
        sweep ("Saw Stack", 64, [&] (double t, double k) { double a = 0; for (int j = 0; j < 4; ++j) a += sawf (t + j * k * 1.2); return a; });
        { Vec hr = fromWave (cyc ([] (double t) { return std::max (std::sin (t), 0.0) * 2 - 0.6; })); add (out, "Half Wave", morph (sine, hr, 32)); }
        sweep ("Staircase", 32, [&] (double t, double k) { const double n = 2 + 30 * k; return std::floor (sawf (t) * n * 0.5 + 0.5) / (n * 0.5); });
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (pulse (0.5 * std::pow (0.04, (double) i / 63))); add (out, "Pulse Trail", f); }

        sweep ("Ring Mod",   32, [] (double t, double k) { return std::sin (t) * std::sin (t * (1 + std::round (k * 15))); });
        sweep ("Phase Distortion", 64, [&] (double t, double k) { const double p = t / (2 * PI), a = 0.5 - 0.46 * k; const double q = p < a ? 0.5 * p / a : 0.5 + 0.5 * (p - a) / (1 - a); return std::sin (2 * PI * q); });
        sweep ("Wavefold",   64, [] (double t, double k) { double x = std::sin (t) * (1 + 6 * k); x = std::fmod (x + 1, 4.0); if (x < 0) x += 4.0; return x < 2 ? x - 1 : 3 - x; });
        sweep ("Bit Crush",  32, [] (double t, double k) { const double l = std::max (1.0, std::round (32 * std::pow (0.06, k))); return std::round (std::sin (t) * l) / l; });
        sweep ("FM 2 to 1",  64, [] (double t, double k) { return std::sin (t + 6 * k * std::sin (2 * t)); });
        sweep ("FM 3 to 1",  64, [] (double t, double k) { return std::sin (t + 5 * k * std::sin (3 * t)); });
        sweep ("Feedback FM", 64, [] (double t, double k) { double y = 0; for (int it = 0; it < 24; ++it) y = std::sin (t + 2.6 * k * y); return y; });
        sweep ("AM Sweep",   32, [] (double t, double k) { return std::sin (t) * (1 + std::sin (t * (2 + std::round (k * 10)))) * 0.5; });
        { std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec a = ampSaw(); const double c = 1 + 7.0 * i / 31; for (int k = 1; k < H; ++k) a[(size_t) k] *= 0.5 + 0.5 * std::cos (2 * PI * k / c); f.push_back (frame (a)); } add (out, "Comb Saw", f); }

        { std::vector<Vec> f; for (int i = 0; i < 48; ++i) { Vec a = ampSaw(); const double c = 130.0 + 2400.0 * i / 47; for (int k = 0; k <= H; ++k) a[(size_t) k] *= 0.04 + std::exp (-0.5 * std::pow ((k * 110.0 - c) / 260.0, 2.0)) * 1.5; f.push_back (frame (a)); } add (out, "Formant Sweep", f); }
        { Vec a ((size_t) H + 1, 0.0); for (int k = 2; k <= H; k += 2) a[(size_t) k] = 1.0 / k; Vec b = a; b[1] = 1.0; std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec c = a; c[1] = 1.0 - (double) i / 31; for (int k = 2; k <= H; k += 2) c[(size_t) k] *= std::min (1.0, (i + 1) / 32.0 * 3); f.push_back (frame (c)); } add (out, "Even Harmonics", f); }
        { std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec a ((size_t) H + 1, 0.0); const double pw = 2.2 * i / 31; for (int k = 1; k < H; ++k) a[(size_t) k] = std::pow ((double) k, -pw); f.push_back (frame (a)); } add (out, "Spectral Tilt", f); }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) { Vec a = ampSaw(); const double c = 2 + 60.0 * i / 63; for (int k = 0; k <= H; ++k) a[(size_t) k] /= std::sqrt (1 + std::pow (k / c, 8.0)); f.push_back (frame (a)); } add (out, "Filtered Saw", f); }
        { std::vector<Vec> f; static const int P[8] = { 1, 2, 3, 5, 7, 9, 11, 14 }; for (int i = 0; i < 32; ++i) { Vec a ((size_t) H + 1, 0.0); for (int j = 0; j < 8; ++j) a[(size_t) P[j]] = std::exp (-(double) j * (0.1 + 0.5 * (1 - i / 31.0))) * (j % 2 ? 0.8 : 1.0); f.push_back (frame (a)); } add (out, "Bell Partials", f); }
        { std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec a ((size_t) H + 1, 0.0); const int sp = 1 + i / 4; for (int k = sp; k < H; k += sp) a[(size_t) k] = 1.0 / std::sqrt ((double) (k / sp)); f.push_back (frame (a)); } add (out, "Harmonic Comb", f); }
        { std::vector<Vec> f; for (int i = 0; i < 48; ++i) { Vec a = ampSq(); const double c = 1 + 40.0 * i / 47; for (int k = 0; k <= H; ++k) a[(size_t) k] /= std::sqrt (1 + std::pow (k / c, 6.0)); f.push_back (frame (a)); } add (out, "Soft Square", f); }
        {
            uint32_t seed = 12345u; auto rnd = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (double) (seed & 0xffff) / 65535.0; };
            std::vector<Vec> keys; for (int j = 0; j < 8; ++j) { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k <= 24; ++k) a[(size_t) k] = rnd() * rnd() / std::sqrt ((double) k); keys.push_back (frame (a)); }
            std::vector<Vec> f; for (int j = 0; j < 7; ++j) { auto m = morph (keys[(size_t) j], keys[(size_t) j + 1], 9); f.insert (f.end(), m.begin(), j == 6 ? m.end() : m.end() - 1); } add (out, "Random Spectra", f);
            std::vector<Vec> g; Vec ph ((size_t) H + 1, 0.0); const Vec sa = ampSaw(); for (int i = 0; i < 32; ++i) { for (int k = 1; k < H; ++k) ph[(size_t) k] += (rnd() - 0.5) * 0.9; g.push_back (frame (sa, &ph)); } add (out, "Random Phases", g);
            std::vector<Vec> h; for (int i = 0; i < 16; ++i) { std::vector<double> lv; const int n = 4 + i; for (int j = 0; j < n; ++j) lv.push_back (rnd() * 2 - 1); h.push_back (fromWave (cyc2 ([&] (double t, double) { return lv[(size_t) (std::min (0.9999, t / (2 * PI)) * n)]; }, 0))); } add (out, "Glitch Steps", h);
            std::vector<Vec> nz; for (int i = 0; i < 16; ++i) { Vec a ((size_t) H + 1, 0.0), p ((size_t) H + 1, 0.0); for (int k = 1; k < H; ++k) { a[(size_t) k] = 1.0 / std::pow ((double) k, 0.35); p[(size_t) k] = rnd() * 2 * PI; } nz.push_back (frame (a, &p)); } add (out, "Noise Cycles", nz);
        }
        return out;
    }

    // folder of a factory wavetable inside Wavetables/Factory
    juce::String factoryTableFolder (const juce::String& name)
    {
        for (auto n : { "PWM", "Hard Sync", "FM Sine", "Resonant Saw", "Ring Mod", "Phase Distortion", "Wavefold", "Bit Crush", "FM 2 to 1", "FM 3 to 1", "Feedback FM", "AM Sweep", "Comb Saw" })
            if (name == n) return "Modulated";
        for (auto n : { "Harmonics", "Odd Harmonics", "Organ", "Vowels", "Formant Sweep", "Even Harmonics", "Spectral Tilt", "Filtered Saw", "Bell Partials", "Harmonic Comb", "Soft Square" })
            if (name == n) return "Harmonic";
        for (auto n : { "Random Spectra", "Random Phases", "Glitch Steps", "Noise Cycles" })
            if (name == n) return "Digital";
        return "Basic";
    }

    int installFactoryWavetables (const juce::File& root)
    {
        auto dir = root.getChildFile ("Samples").getChildFile ("Wavetables").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-2"), oldMarker = dir.getChildFile (".factory-1");
        // the marker says how many tables of the list were installed: later versions append tables and install only those (what you deleted stays deleted)
        // (the first version of the marker has no number: it stood for the first 14 tables)
        size_t covered = 0;
        if (marker.existsAsFile())
        {
            const auto first = marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).trim();
            covered = first.containsOnly ("0123456789") && first.isNotEmpty() ? (size_t) first.getIntValue() : 14u;
        }
        auto tables = makeFactoryWavetables();
        if (covered >= tables.size()) return 0;
        if (! dir.createDirectory()) return 0;
        const bool upgrade = oldMarker.existsAsFile() && ! marker.existsAsFile();   // version 1 wrote the files flat into Factory: they move into the folders, deleted ones stay deleted
        int n = 0;
        for (size_t i = covered; i < tables.size(); ++i)
        {
            auto& t = tables[i];
            auto d = dir.getChildFile (factoryTableFolder (t.name));
            auto f = d.getChildFile (t.name + ".wav"), old = dir.getChildFile (t.name + ".wav");
            if (! d.createDirectory() || f.existsAsFile()) continue;
            if (old.existsAsFile()) old.moveFileTo (f);
            else if ((! upgrade || i >= 14) && writeWav (f, t.samples)) ++n;
        }
        root.getChildFile ("Samples").getChildFile ("Wavetables").getChildFile ("User").createDirectory();   // the place for your own files
        marker.replaceWithText (juce::String ((int) tables.size()) + "\nnumber of factory wavetables installed; delete this file to install them again\n");
        return n;
    }


}
