// Vendored from github.com/01Huntrax1/njohrr (native_ui/NjoFactory.*), GPL-3.0: the factory samples (drums, bass, tonal, pads, FX),
// synthesised in code (no recordings, no licences), mono 16 bit / 44.1 kHz. Only the sample part of the original file is kept.
#include "NjoFactorySamples.h"
#include <cmath>
#include <functional>

namespace njo
{
    namespace
    {
        constexpr double PI = 3.14159265358979323846;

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

    // ------------------------------------------------------------------ factory samples: synthesised here (no recordings, no licences), mono 16 bit / 44.1 kHz
    namespace
    {
        constexpr double SR = 44100.0;
        struct Rng { uint32_t s = 2463534242u; double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) s / 2147483648.0 - 1.0; } };

        struct OnePole { double a = 0, z = 0; void lp (double hz) { a = 1.0 - std::exp (-2.0 * PI * hz / SR); } double run (double x) { z += a * (x - z); return z; } };
        struct Reso   // state variable filter: lp / bp / hp
        {
            double f = 0, q = 1, lo = 0, bd = 0;
            void set (double hz, double res) { f = 2.0 * std::sin (PI * std::min (hz, SR * 0.17) / SR);   // above that the filter is not stable
            q = 1.0 / std::max (res, 0.5); }
            void run (double x, double& l, double& b, double& h) { lo += f * bd; h = x - lo - q * bd; bd += f * h; l = lo; b = bd; }
        };

        using Sig = std::vector<float>;
        Sig blank (double sec) { return Sig ((size_t) (sec * SR), 0.0f); }
        double ex (double t, double tau) { return std::exp (-t / tau); }
        double midiHz (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

        Sig finish (Sig x, double peak = 0.89, double fadeSec = -1.0)
        {
            if (fadeSec < 0) fadeSec = std::min (0.25, std::max (0.006, 0.1 * (double) x.size() / SR));   // a longer fade-out for longer samples: nothing ends with a click
            double m = 0; for (float v : x) m = std::max (m, (double) std::abs (v));
            if (m > 1e-9) for (auto& v : x) v = (float) (v / m * peak);
            const size_t f = std::min (x.size(), (size_t) (fadeSec * SR));
            for (size_t i = 0; i < f; ++i) { const float g = (float) i / (float) f; x[x.size() - 1 - i] *= g * g; }
            return x;
        }

        // kick: sine with a pitch drop; click = noise burst, drive = soft clip
        Sig kick (double f0, double f1, double pitchTau, double ampTau, double drive, double click, double len = 0.9)
        {
            Sig x = blank (len); Rng r; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR, f = f1 + (f0 - f1) * ex (t, pitchTau);
                ph += 2.0 * PI * f / SR;
                double v = std::sin (ph) * ex (t, ampTau) + click * r.next() * ex (t, 0.002);
                x[i] = (float) std::tanh (v * drive);
            }
            return finish (x);
        }

        Sig snare (double body, double noiseAmt, double noiseTau, double hp, double len = 0.5)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (hp, 0.9); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2.0 * PI * (body + 70.0 * ex (t, 0.02)) / SR;
                double l, b, h; f.run (r.next(), l, b, h);
                x[i] = (float) (0.7 * std::sin (ph) * ex (t, 0.07) + noiseAmt * h * ex (t, noiseTau));
            }
            return finish (x);
        }

        Sig clap (int bursts, double tail, double bpHz)
        {
            Sig x = blank (0.45); Rng r; Reso f; f.set (bpHz, 3.0);
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double e = 0;
                for (int k = 0; k < bursts; ++k) { const double tk = t - k * 0.011; if (tk >= 0) e += ex (tk, 0.004); }
                e += ex (std::max (0.0, t - bursts * 0.011), tail) * (t >= bursts * 0.011 ? 1.0 : 0.0);
                double l, b, h; f.run (r.next(), l, b, h);
                x[i] = (float) (b * e);
            }
            return finish (x);
        }

        // hi-hat: six detuned square oscillators (the classic metallic cluster) + noise through a high pass
        Sig hat (double tau, double len, double bright = 1.0)
        {
            static const double F[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
            Sig x = blank (len); Rng r; Reso f; f.set (7000.0 * bright, 1.0); double ph[6] = {};
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double m = 0;
                for (int k = 0; k < 6; ++k) { ph[k] += F[k] * 2.0 / SR; m += (std::fmod (ph[k], 1.0) < 0.5 ? 1.0 : -1.0); }
                double l, b, h; f.run (m * 0.2 + r.next() * 0.5, l, b, h);
                x[i] = (float) (h * ex (t, tau));
            }
            return finish (x);
        }

        Sig tom (double f0)
        {
            Sig x = blank (0.7); Rng r; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2.0 * PI * (f0 * (1.0 + 0.6 * ex (t, 0.03))) / SR;
                x[i] = (float) (std::sin (ph) * ex (t, 0.17) + 0.15 * r.next() * ex (t, 0.004));
            }
            return finish (x);
        }

        Sig rim()
        {
            Sig x = blank (0.15); Rng r;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; x[i] = (float) (0.6 * std::sin (2 * PI * 1750 * t) * ex (t, 0.006) + 0.5 * std::sin (2 * PI * 480 * t) * ex (t, 0.012) + 0.2 * r.next() * ex (t, 0.002)); }
            return finish (x);
        }

        Sig cowbell()
        {
            Sig x = blank (0.6);
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; auto sq = [&] (double f) { return std::fmod (t * f, 1.0) < 0.5 ? 1.0 : -1.0; }; x[i] = (float) ((sq (562) + sq (845)) * 0.5 * (0.35 * ex (t, 0.4) + 0.65 * ex (t, 0.03))); }
            Reso f; f.set (1500, 2.5); for (auto& v : x) { double l, b, h; f.run (v, l, b, h); v = (float) b; }
            return finish (x);
        }

        Sig shaker (double len, double attack)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (6500, 1.2);
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; double l, b, h; f.run (r.next(), l, b, h); x[i] = (float) (b * (t / attack) * ex (t, len * 0.28) * (t < attack ? 1.0 : ex (t - attack, len * 0.22) / ex (0.0, 1.0))); }
            return finish (x);
        }

        Sig crash (double len)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (5500, 0.8);
            static const double F[8] = { 340, 520, 765, 1120, 1670, 2290, 3300, 4100 }; double ph[8] = {};
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double m = 0;
                for (int k = 0; k < 8; ++k) { ph[k] += F[k] * 2.0 / SR; m += (std::fmod (ph[k], 1.0) < 0.5 ? 1.0 : -1.0) * 0.12; }
                double l, b, h; f.run (r.next() * 0.6 + m, l, b, h);
                x[i] = (float) (h * (0.55 * ex (t, len * 0.45) + 0.45 * ex (t, 0.05)));
            }
            return finish (x);
        }

        // sine-based bass hit with a few harmonics, optional FM
        Sig bassHit (double hz, double tau, double harm, double fm)
        {
            Sig x = blank (1.2); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2.0 * PI * hz / SR;
                const double m = std::sin (ph * 2.0) * fm * ex (t, tau * 0.5);
                x[i] = (float) (std::tanh ((std::sin (ph + m) + harm * std::sin (2 * ph + m)) * 1.4) * ex (t, tau));
            }
            return finish (x);
        }

        // Karplus-Strong string
        Sig pluck (double hz, double damp, double len, double bright)
        {
            const int N = std::max (2, (int) std::lround (SR / hz)); std::vector<double> d ((size_t) N); Rng r; OnePole lp; lp.lp (bright);
            for (auto& v : d) v = lp.run (r.next());
            Sig x = blank (len); double prev = 0; size_t p = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double cur = d[p]; d[p] = damp * 0.5 * (cur + prev); prev = cur; x[i] = (float) cur; p = (p + 1) % (size_t) N; }
            return finish (x);
        }

        // two operator FM voice (bells, electric pianos, kalimba)
        Sig fmVoice (double hz, double ratio, double idx, double idxTau, double ampTau, double len, double fb = 0.0)
        {
            Sig x = blank (len); double pc = 0, pm = 0, last = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; pm += 2.0 * PI * hz * ratio / SR; pc += 2.0 * PI * hz / SR;
                const double m = std::sin (pm + fb * last) * idx * ex (t, idxTau); last = m;
                x[i] = (float) (std::sin (pc + m) * ex (t, ampTau) * (1.0 - std::exp (-t / 0.002)));
            }
            return finish (x);
        }

        // detuned saw stack through a resonant low pass with a slow filter movement (pads, strings, brass)
        Sig sawStack (double hz, int voices, double detuneCents, double cutLo, double cutHi, double attack, double len, double res = 0.9)
        {
            Sig x = blank (len); std::vector<double> ph ((size_t) voices), fr ((size_t) voices); Reso f1, f2;
            for (int v = 0; v < voices; ++v) { fr[(size_t) v] = hz * std::pow (2.0, (voices > 1 ? (v / (double) (voices - 1) - 0.5) * detuneCents : 0.0) / 1200.0); ph[(size_t) v] = v * 0.137; }
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double m = 0;
                for (int v = 0; v < voices; ++v) { ph[(size_t) v] += fr[(size_t) v] / SR; m += 2.0 * std::fmod (ph[(size_t) v], 1.0) - 1.0; }
                const double cut = cutLo + (cutHi - cutLo) * std::sin (PI * std::min (1.0, t / len)); double l, b, h;
                f1.set (cut, res); f1.run (m / voices, l, b, h); f2.set (cut, res); double l2; f2.run (l, l2, b, h);
                x[i] = (float) (l2 * (1.0 - std::exp (-t / attack)));
            }
            return finish (x);
        }

        // formant "aah / ooh" choir: pulse train through three band passes
        Sig choir (double hz, const double (&F)[3], double len)
        {
            Sig x = blank (len); Reso f[3]; double ph = 0; Rng r;
            static const double G[3] = { 1.0, 0.7, 0.4 };
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; const double vib = 1.0 + 0.006 * std::sin (2 * PI * 5.2 * t) * std::min (1.0, t * 2);
                ph += hz * vib / SR; const double src = (2.0 * std::fmod (ph, 1.0) - 1.0) * 0.6 + r.next() * 0.05; double o = 0;
                for (int k = 0; k < 3; ++k) { double l, b, h; f[k].set (F[k], 9.0); f[k].run (src, l, b, h); o += b * G[k]; }
                x[i] = (float) (o * (1.0 - std::exp (-t / 0.25)));
            }
            return finish (x);
        }

        Sig noiseSweep (double len, bool up, double q, double fLo, double fHi, bool swell)
        {
            Sig x = blank (len); Rng r; Reso f;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / len / SR, u = up ? t : 1.0 - t; double l, b, h;
                f.set (fLo * std::pow (fHi / fLo, u), q); f.run (r.next(), l, b, h);
                x[i] = (float) (b * (swell ? std::pow (u, 1.5) : std::sin (PI * std::min (1.0, t))));
            }
            return finish (x, 0.8);
        }

        Sig laser (double f0, double f1, double len)
        {
            Sig x = blank (len); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * (f1 + (f0 - f1) * ex (t, len * 0.2)) / SR; x[i] = (float) (std::sin (ph + 2.0 * std::sin (ph * 0.5)) * ex (t, len * 0.5)); }
            return finish (x);
        }

        Sig impact()
        {
            Sig x = blank (2.4); Rng r; Reso f; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2 * PI * (38.0 + 90.0 * ex (t, 0.06)) / SR; double l, b, h; f.set (400.0 + 6000.0 * ex (t, 0.25), 0.8); f.run (r.next(), l, b, h);
                x[i] = (float) (std::tanh (1.6 * std::sin (ph) * ex (t, 0.9)) * 0.9 + l * ex (t, 0.5) * 0.6);
            }
            return finish (x);
        }

        Sig vinyl (double len)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (2500, 0.7);
            for (size_t i = 0; i < x.size(); ++i) { double l, b, h; f.run (r.next(), l, b, h); const double pop = std::abs (r.next()) > 0.9995 ? r.next() * 1.5 : 0.0; x[i] = (float) (0.04 * h + pop + 0.02 * l * 0.3); }
            return finish (x, 0.7);
        }

        Sig windNoise (double len)
        {
            Sig x = blank (len); Rng r; Reso f; double lfo = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; lfo = 600.0 + 350.0 * std::sin (2 * PI * 0.31 * t) + 200.0 * std::sin (2 * PI * 0.77 * t + 1.0); double l, b, h; f.set (lfo, 2.2); f.run (r.next(), l, b, h); x[i] = (float) (b * (0.6 + 0.4 * std::sin (2 * PI * 0.23 * t))); }
            return finish (x, 0.8);
        }

        Sig clave (double hz, double tau) { Sig x = blank (0.3); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; x[i] = (float) (std::sin (2 * PI * hz * t) * ex (t, tau)); } return finish (x); }

        Sig conga (double hz)
        {
            Sig x = blank (0.6); Rng r; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * hz * (1.0 + 0.25 * ex (t, 0.012)) / SR; x[i] = (float) (std::sin (ph) * ex (t, 0.09) + 0.3 * r.next() * ex (t, 0.003)); }
            return finish (x);
        }

        Sig snap()
        {
            Sig x = blank (0.25); Rng r; Reso f; f.set (1800, 4.0); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * 900 * (1.0 + 0.5 * ex (t, 0.01)) / SR; double l, b, h; f.run (r.next(), l, b, h); x[i] = (float) (b * ex (t, 0.012) + 0.5 * std::sin (ph) * ex (t, 0.02)); }
            return finish (x);
        }

        // coloured noise: 0 white, 1 pink (Paul Kellet), 2 brown
        Sig colourNoise (int type, double len)
        {
            Sig x = blank (len); Rng r; double b0 = 0, b1 = 0, b2 = 0, br = 0;
            for (auto& v : x)
            {
                const double w = r.next();
                if (type == 0) v = (float) w;
                else if (type == 1) { b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913; v = (float) (b0 + b1 + b2 + w * 0.1848); }
                else { br = (br + 0.02 * w) / 1.02; v = (float) (br * 3.5); }
            }
            return finish (x, 0.8, 0.05);
        }

        Sig rain (double len)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (5200, 0.8); Reso g; g.set (1400, 0.8);
            for (auto& v : x) { double l, b, h, l2, b2, h2; const double w = r.next(); f.run (w, l, b, h); g.run (w, l2, b2, h2); const double drop = std::abs (r.next()) > 0.9985 ? r.next() * 1.2 : 0.0; v = (float) (0.5 * h + 0.3 * b2 + drop); }
            return finish (x, 0.8, 0.05);
        }

        Sig rumble (double len)
        {
            Sig x = blank (len); Rng r; Reso f; double lfo = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; lfo = 70.0 + 30.0 * std::sin (2 * PI * 0.4 * t) + 15.0 * std::sin (2 * PI * 1.3 * t); double l, b, h; f.set (lfo, 1.6); f.run (r.next(), l, b, h); x[i] = (float) (l * (0.7 + 0.3 * std::sin (2 * PI * 0.17 * t))); }
            return finish (x, 0.85, 0.2);
        }

        Sig siren (double len)
        {
            Sig x = blank (len); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * (900.0 + 350.0 * std::sin (2 * PI * 1.6 * t)) / SR; x[i] = (float) (std::tanh (2.0 * std::sin (ph)) * std::min (1.0, t * 20.0)); }
            return finish (x, 0.8);
        }

        Sig tapeStop (double len)
        {
            Sig x = blank (len); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR, u = t / len; ph += 2 * PI * 330.0 * std::pow (1.0 - u, 2.0) / SR; x[i] = (float) ((2.0 * std::fmod (ph / (2 * PI), 1.0) - 1.0) * 0.6 + 0.4 * std::sin (ph)); }
            return finish (x, 0.85, 0.05);
        }

        Sig glitch (double len)
        {
            Sig x = blank (len); Rng r; size_t pos = 0;
            while (pos < x.size())
            {
                const size_t seg = (size_t) (SR * (0.01 + 0.04 * std::abs (r.next()))), reps = 1 + (size_t) (3 * std::abs (r.next())); Sig b (seg);
                const double hz = 200.0 + 3000.0 * std::abs (r.next()); const bool noisy = r.next() > 0.3;
                for (size_t i = 0; i < seg; ++i) b[i] = (float) ((noisy ? r.next() : std::sin (2 * PI * hz * (double) i / SR)) * (1.0 - (double) i / (double) seg));
                for (size_t k = 0; k < reps && pos < x.size(); ++k) for (size_t i = 0; i < seg && pos < x.size(); ++i) x[pos++] = b[i];
                pos += (size_t) (SR * 0.02 * std::abs (r.next()));
            }
            return finish (x, 0.85, 0.02);
        }
    }

    std::vector<FactorySample> makeFactorySamples()
    {
        std::vector<FactorySample> o;
        auto add = [&] (const char* folder, const char* name, Sig s) { o.push_back ({ folder, name, std::move (s) }); };
        const double C3 = midiHz (48), C4 = midiHz (60);
        static const double AH[3] = { 800, 1150, 2900 }, OO[3] = { 325, 700, 2530 }, EE[3] = { 400, 1600, 2700 };

        add ("Drums/Kick", "808 Kick",    kick (150, 44, 0.035, 0.45, 1.3, 0.0, 1.2));
        add ("Drums/Kick", "Punch Kick",  kick (220, 52, 0.02, 0.22, 2.2, 0.35, 0.5));
        add ("Drums/Kick", "Deep Kick",   kick (110, 38, 0.06, 0.55, 1.1, 0.0, 1.4));
        add ("Drums/Kick", "Click Kick",  kick (300, 58, 0.012, 0.16, 2.8, 0.8, 0.4));
        add ("Drums/Snare", "Tight Snare", snare (190, 0.7, 0.07, 1800));
        add ("Drums/Snare", "Fat Snare",   snare (150, 0.9, 0.16, 1200, 0.7));
        add ("Drums/Snare", "Snap Snare",  snare (250, 0.8, 0.045, 3000, 0.3));
        add ("Drums/Clap", "Clap 909",  clap (4, 0.12, 1250));
        add ("Drums/Clap", "Clap Room", clap (6, 0.22, 900));
        add ("Drums/Hat", "Closed Hat", hat (0.03, 0.2));
        add ("Drums/Hat", "Open Hat",   hat (0.22, 0.9));
        add ("Drums/Hat", "Pedal Hat",  hat (0.07, 0.35, 0.8));
        add ("Drums/Hat", "Bright Hat", hat (0.045, 0.3, 1.2));
        add ("Drums/Tom", "Tom Low",  tom (82));
        add ("Drums/Tom", "Tom Mid",  tom (120));
        add ("Drums/Tom", "Tom High", tom (175));
        add ("Drums/Percussion", "Rimshot",  rim());
        add ("Drums/Percussion", "Cowbell",  cowbell());
        add ("Drums/Percussion", "Shaker",   shaker (0.28, 0.02));
        add ("Drums/Percussion", "Tambourine", shaker (0.5, 0.004));
        add ("Drums/Percussion", "Crash",    crash (2.2));
        add ("Bass", "Sub Hit",   bassHit (C3 / 2, 0.8, 0.0, 0.0));
        add ("Bass", "Round Bass", bassHit (C3, 0.5, 0.5, 0.0));
        add ("Bass", "FM Bass",   bassHit (C3, 0.35, 0.3, 2.5));
        add ("Bass", "Reese Bass", sawStack (C3, 3, 40, 300, 1400, 0.01, 1.6, 1.4));
        add ("Tonal", "Pluck C4",     pluck (C4, 0.996, 2.0, 7000));
        add ("Tonal", "Harp C4",      pluck (C4, 0.9985, 3.0, 4500));
        add ("Tonal", "Bell C4",      fmVoice (C4, 3.5, 3.0, 1.2, 1.6, 2.6));
        add ("Tonal", "Glass C5",     fmVoice (C4 * 2, 5.04, 1.6, 0.8, 1.1, 2.0));
        add ("Tonal", "Marimba C4",   fmVoice (C4, 4.0, 1.4, 0.06, 0.45, 1.2));
        add ("Tonal", "Kalimba C5",   fmVoice (C4 * 2, 5.4, 1.1, 0.04, 0.7, 1.6));
        add ("Tonal", "Electric Piano C4", fmVoice (C4, 1.0, 1.8, 0.55, 1.5, 2.4, 0.2));
        add ("Tonal", "Organ C4",     fmVoice (C4, 2.0, 0.6, 100.0, 100.0, 2.0));
        add ("Pads", "Saw Pad C3",    sawStack (C3, 5, 24, 500, 3000, 0.5, 3.5));
        add ("Pads", "Warm Strings C3", sawStack (C3, 7, 30, 700, 2400, 0.35, 3.0, 0.7));
        add ("Pads", "Brass Stab C3", sawStack (C3, 3, 10, 400, 4200, 0.03, 1.1, 0.9));
        add ("Pads", "Choir Ah C3",   choir (C3, AH, 3.5));
        add ("Pads", "Choir Oo C3",   choir (C3, OO, 3.5));
        add ("Pads", "Choir Ee C3",   choir (C3, EE, 3.5));
        add ("FX", "Riser",       noiseSweep (3.0, true, 2.5, 200, 9000, true));
        add ("FX", "Downlifter",  noiseSweep (3.0, false, 2.5, 200, 9000, false));
        add ("FX", "Sweep",       noiseSweep (2.0, true, 6.0, 300, 6000, false));
        add ("FX", "Impact",      impact());
        add ("FX", "Laser",       laser (4200, 300, 0.5));
        add ("FX", "Zap",         laser (2600, 120, 0.25));
        add ("FX", "Wind",        windNoise (6.0));
        add ("FX", "Vinyl Crackle", vinyl (5.0));
        const size_t firstSet = o.size();   // 47: the first set; later sets are appended
        (void) firstSet;

        // ---- second set (appended: installations that have the first 47 get these on the next start)
        add ("Drums/Kick", "Boom Kick",  kick (90, 35, 0.08, 0.7, 1.0, 0.0, 1.8));
        add ("Drums/Kick", "Tight Kick", kick (260, 60, 0.015, 0.12, 1.8, 0.2, 0.3));
        add ("Drums/Kick", "Dist Kick",  kick (180, 50, 0.03, 0.3, 4.0, 0.4, 0.6));
        add ("Drums/Snare", "Rim Snare",   snare (220, 0.5, 0.05, 2500, 0.35));
        add ("Drums/Snare", "Brush Snare", snare (180, 0.5, 0.2, 900, 0.6));
        add ("Drums/Snare", "Gated Snare", snare (170, 0.9, 0.1, 1500, 0.25));
        add ("Drums/Snare", "Lo-Fi Snare", snare (140, 0.6, 0.09, 600, 0.4));
        add ("Drums/Clap", "Clap Tight", clap (3, 0.06, 1600));
        add ("Drums/Clap", "Clap Big",   clap (8, 0.3, 800));
        add ("Drums/Hat", "Hat Short",     hat (0.015, 0.12));
        add ("Drums/Hat", "Hat Sizzle",    hat (0.35, 1.4, 1.1));
        add ("Drums/Hat", "Hat Dark",      hat (0.04, 0.25, 0.6));
        add ("Drums/Hat", "Hat Dark Open", hat (0.2, 0.8, 0.6));
        add ("Drums/Tom", "Tom Floor",   tom (65));
        add ("Drums/Tom", "Tom Rack",    tom (140));
        add ("Drums/Tom", "Tom Electro", tom (200));
        add ("Drums/Percussion", "Clave",     clave (2500, 0.03));
        add ("Drums/Percussion", "Woodblock", clave (1100, 0.05));
        add ("Drums/Percussion", "Conga Low",  conga (190));
        add ("Drums/Percussion", "Conga High", conga (300));
        add ("Drums/Percussion", "Bongo",      conga (450));
        add ("Drums/Percussion", "Triangle",   fmVoice (3100, 2.76, 0.6, 1.0, 1.4, 2.0));
        add ("Drums/Percussion", "Finger Snap", snap());
        add ("Drums/Percussion", "Ride",       crash (1.3));
        add ("Bass", "Long Sub",    bassHit (C3 / 2, 1.4, 0.0, 0.0));
        add ("Bass", "808 Bass C2", bassHit (midiHz (36), 1.0, 0.15, 0.0));
        add ("Bass", "Slap Bass",   bassHit (C3, 0.2, 0.6, 4.0));
        add ("Bass", "Pluck Bass",  pluck (C3, 0.994, 1.0, 2500));
        add ("Bass", "Acid Pluck",  sawStack (C3, 1, 0, 200, 2500, 0.002, 0.6, 2.2));
        add ("Tonal", "Pluck C3",   pluck (C3, 0.996, 2.5, 6000));
        add ("Tonal", "Pluck C5",   pluck (C4 * 2, 0.995, 1.5, 8000));
        add ("Tonal", "Harp C5",    pluck (C4 * 2, 0.998, 2.5, 5000));
        add ("Tonal", "Guitar Pluck E2", pluck (82.41, 0.998, 3.0, 3500));
        add ("Tonal", "Bell C3",    fmVoice (C3, 3.5, 3.0, 1.2, 1.8, 3.0));
        add ("Tonal", "Bell C5",    fmVoice (C4 * 2, 3.5, 2.5, 1.0, 1.2, 2.2));
        add ("Tonal", "Church Bell C3", fmVoice (C3, 1.41, 2.5, 2.0, 3.0, 5.0));
        add ("Tonal", "Vibraphone C4",  fmVoice (C4, 4.0, 0.8, 1.5, 3.0, 4.0));
        add ("Tonal", "Music Box C5",   fmVoice (C4 * 2, 3.0, 0.5, 0.3, 1.2, 2.2));
        add ("Tonal", "Xylophone C5",   fmVoice (C4 * 2, 3.9, 1.0, 0.03, 0.3, 0.8));
        add ("Tonal", "EP Tine C3",     fmVoice (C3, 1.0, 2.2, 0.6, 1.8, 3.0, 0.25));
        add ("Tonal", "EP Soft C4",     fmVoice (C4, 1.0, 0.8, 0.8, 1.6, 2.4));
        add ("Tonal", "Clav C4",        fmVoice (C4, 1.0, 3.0, 0.08, 0.6, 1.2, 0.5));
        add ("Tonal", "Organ Drawbar C3", fmVoice (C3, 1.5, 0.9, 100.0, 100.0, 2.0));
        add ("Tonal", "Synth Pluck C4", sawStack (C4, 2, 10, 300, 5000, 0.001, 0.8));
        add ("Tonal", "Saw Lead C4",    sawStack (C4, 3, 12, 2500, 2500, 0.01, 1.5, 0.7));
        add ("Pads", "Soft Pad C4",   sawStack (C4, 6, 18, 800, 1800, 0.6, 3.5, 0.6));
        add ("Pads", "Dark Pad C2",   sawStack (midiHz (36), 5, 20, 250, 900, 0.8, 4.0, 0.8));
        add ("Pads", "Bright Pad C4", sawStack (C4, 7, 28, 1500, 5000, 0.4, 3.0));
        add ("Pads", "Super Saw C3",  sawStack (C3, 9, 60, 1500, 6000, 0.02, 2.0, 0.6));
        add ("Pads", "Choir Ah C4",   choir (C4, AH, 3.5));
        add ("Pads", "Choir Oo C4",   choir (C4, OO, 3.5));
        add ("Pads", "Male Choir Ah C2", choir (midiHz (36), AH, 4.0));
        add ("FX/Noise", "White Noise", colourNoise (0, 3.0));
        add ("FX/Noise", "Pink Noise",  colourNoise (1, 3.0));
        add ("FX/Noise", "Brown Noise", colourNoise (2, 3.0));
        add ("FX/Noise", "Rain",        rain (6.0));
        add ("FX/Noise", "Rumble",      rumble (5.0));
        add ("FX", "Riser Short",  noiseSweep (1.0, true, 2.5, 300, 8000, true));
        add ("FX", "Riser Long",   noiseSweep (6.0, true, 3.0, 150, 9000, true));
        add ("FX", "Downlifter Short", noiseSweep (1.2, false, 2.5, 300, 8000, false));
        add ("FX", "Sweep Down",   noiseSweep (2.0, false, 6.0, 300, 6000, false));
        add ("FX", "Sweep Narrow", noiseSweep (2.5, true, 12.0, 200, 7000, false));
        add ("FX", "Whoosh",       noiseSweep (1.2, true, 1.5, 400, 8000, false));
        add ("FX", "Boom",         bassHit (45.0, 1.8, 0.3, 0.0));
        add ("FX", "Laser Down",   laser (6000, 500, 0.8));
        add ("FX", "Siren",        siren (3.0));
        add ("FX", "Tape Stop",    tapeStop (1.5));
        add ("FX", "Glitch",       glitch (1.5));
        return o;
    }

    int installFactorySamples (const juce::File& root)
    {
        auto dir = root.getChildFile ("Samples").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-2"), oldMarker = dir.getChildFile (".factory-1");
        // the marker says how many samples of the list were installed: later versions append samples and install only those (what you deleted stays deleted)
        size_t covered = marker.existsAsFile() ? (size_t) marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : (oldMarker.existsAsFile() ? 47u : 0u);
        auto all = makeFactorySamples();
        if (covered >= all.size()) return 0;
        if (! dir.createDirectory()) return 0;
        int n = 0;
        for (size_t i = covered; i < all.size(); ++i)
        {
            auto d = dir.getChildFile (all[i].folder);
            auto f = d.getChildFile (all[i].name + ".wav");
            if (d.createDirectory() && ! f.existsAsFile() && writeWav (f, all[i].samples)) ++n;
        }
        root.getChildFile ("Samples").getChildFile ("User").createDirectory();   // the place for your own files
        marker.replaceWithText (juce::String ((int) all.size()) + "\nnumber of factory samples installed; delete this file to install them again\n");
        return n;
    }
}
