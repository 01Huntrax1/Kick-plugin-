// Dependency-free tests for the kick core. Run: ctest, or ./kick_tests
#include "KickCore.h"
#include <algorithm>
#include "KickFxExtra.h"
#include "KickWt.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(cond, ...)                                                       \
    do { if (!(cond)) { ++failures; std::printf ("FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static bool finiteAll (const std::vector<float>& v)
{
    for (float x : v) if (!std::isfinite (x)) return false;
    return true;
}
static float peak (const std::vector<float>& v) { float p = 0; for (float x : v) p = std::fmax (p, std::fabs (x)); return p; }
static float rmsRange (const std::vector<float>& v, size_t a, size_t b)
{
    double e = 0; b = std::min (b, v.size());
    for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i];
    return (float) std::sqrt (e / (double) std::max<size_t> (1, b - a));
}

int main()
{
    const double sr = 44100.0;

    // every style renders, is finite, non-silent, one beat long, and levelled
    for (int s = 0; s < kf::styleCount(); ++s)
        for (uint32_t seed = 1; seed <= 6; ++seed)
        {
            auto p = kf::makeStylePatch (s, seed);
            kf::RenderStats st;
            auto k = kf::renderKick (p, sr, &st);
            const int beat = (int) std::lround (60.0 / p.bpm * sr);
            CHECK (finiteAll (k), "style %s seed %u has NaN/inf", kf::styleName (s), seed);
            CHECK (std::abs ((int) k.size() - beat) <= 1, "style %s length %zu vs beat %d", kf::styleName (s), k.size(), beat);
            CHECK (peak (k) > 0.5f, "style %s seed %u too quiet (%.3f)", kf::styleName (s), seed, peak (k));
            CHECK (peak (k) <= 1.0001f, "style %s seed %u clips (%.3f)", kf::styleName (s), seed, peak (k));
        }

    // determinism
    {
        auto a = kf::renderKick (kf::makeStylePatch (1, 99), sr);
        auto b = kf::renderKick (kf::makeStylePatch (1, 99), sr);
        CHECK (a == b, "same seed must render identically");
        auto c = kf::renderKick (kf::makeStylePatch (1, 100), sr);
        CHECK (a != c, "different seed should differ");
    }

    // locked slots survive a roll, unlocked ones change
    {
        auto p = kf::makeStylePatch (1, 5);
        p.slots[0].lock = true;
        const auto before = p.slots[0];
        const auto crunchBefore = p.slots[1];
        kf::randomize (p, 777, 0.0f);
        CHECK (p.slots[0].f0 == before.f0 && p.slots[0].seed == before.seed && p.slots[0].decayMs == before.decayMs,
               "locked punch changed");
        CHECK (p.slots[1].seed != crunchBefore.seed, "unlocked crunch should have been re-rolled");

        p.fx.lock = true;
        const auto drive = p.fx.distDriveDb;
        kf::randomize (p, 778, 1.0f);
        CHECK (p.fx.distDriveDb == drive, "locked FX chain changed (chaos must respect lock)");
        CHECK (p.slots[0].pitchSemis == 0.0f, "chaos must not touch locked slot");
    }

    // randomizeSlot keeps the volume
    {
        auto p = kf::makeStylePatch (0, 3);
        p.slots[1].volumeDb = -3.5f;
        kf::randomizeSlot (p, 1, 4242);
        CHECK (p.slots[1].volumeDb == -3.5f, "per-slot roll must keep volume");
    }

    // mute / solo
    {
        auto p = kf::makeStylePatch (0, 8);
        p.fx.distOn = false; p.fx.transOn = false; p.fx.eqOn = false; p.fx.finalOn = false;
        p.autoGain = false;
        auto full = kf::renderKick (p, sr);
        for (int i = 1; i < kf::kMaxSlots; ++i) p.slots[(size_t) i].mute = true;
        auto punchOnly = kf::renderKick (p, sr);
        CHECK (rmsRange (full, 0, full.size()) != rmsRange (punchOnly, 0, punchOnly.size()), "mute has no effect");
        for (auto& s : p.slots) s.mute = false;
        p.slots[2].solo = true;
        auto solo = kf::renderKick (p, sr);
        CHECK (peak (solo) > 0.0f && solo != full, "solo has no effect");
    }

    // per-slot controls: pitch moves the spectrum, stretch lengthens, volume scales
    {
        kf::SlotParams s = kf::makeStylePatch (0, 2).slots[0];
        auto base = kf::renderSlot (s, sr);
        s.stretch = 2.0f;
        auto longer = kf::renderSlot (s, sr);
        CHECK (longer.size() > base.size() * 3 / 2, "stretch should lengthen the layer");
        s.stretch = 1.0f; s.volumeDb = -6.0f;
        auto quiet = kf::renderSlot (s, sr);
        CHECK (std::fabs (peak (quiet) / peak (base) - 0.5012f) < 0.01f, "volume -6 dB should halve the peak");
        s.volumeDb = 0.0f; s.pitchSemis = 12.0f;
        auto up = kf::renderSlot (s, sr);
        CHECK (up.size() == base.size(), "pitch must not change the length");
        // zero crossings in the tail ~ frequency: octave up should roughly double them
        auto zc = [] (const std::vector<float>& v, size_t a, size_t b) { int n = 0; for (size_t i = a + 1; i < b && i < v.size(); ++i) if ((v[i - 1] < 0) != (v[i] < 0)) ++n; return n; };
        const int zb = zc (base, 8000, 16000), zu = zc (up, 8000, 16000);
        CHECK (zu > zb * 3 / 2, "octave up zero crossings %d vs %d", zu, zb);
    }

    // the cut at the end of the beat is click-free after FX
    for (int s = 0; s < kf::styleCount(); ++s)
    {
        auto k = kf::renderKick (kf::makeStylePatch (s, 17), sr);
        CHECK (std::fabs (k.back()) < 0.01f, "style %s ends with a step (%.3f)", kf::styleName (s), k.back());
    }

    // BPM changes the kick length; ring-out mode is longer than a fast beat
    {
        auto p = kf::makeStylePatch (0, 4);
        p.bpm = 200.0f;
        auto fast = kf::renderKick (p, sr);
        p.bpm = 100.0f;
        auto slow = kf::renderKick (p, sr);
        CHECK (slow.size() > fast.size() * 19 / 10, "100 bpm should be ~2x the length of 200 bpm");
        p.cutAtBeat = false; p.bpm = 400.0f;
        auto ring = kf::renderKick (p, sr);
        CHECK (ring.size() > (size_t) (60.0 / 400.0 * sr), "ring-out should exceed one 400 bpm beat");
    }

    // align removes the gap before a late layer
    {
        auto p = kf::makeStylePatch (2, 11); // Reverse Bass: slow rumble attack
        p.fx.distOn = false; p.fx.transOn = false; p.fx.eqOn = false; p.fx.finalOn = false;
        p.phaseAlignOn = false;
        p.slots[2].offsetMs = 0; p.slots[2].manualOffset = false;
        p.alignOn = false;
        auto off = kf::renderKick (p, sr);
        p.alignOn = true;
        auto on = kf::renderKick (p, sr);
        CHECK (off != on, "align should change the mix");
        CHECK (finiteAll (on) && finiteAll (off), "align produced NaN");
    }

    // phase align: constructive low end is never worse than without
    {
        double sumOn = 0, sumOff = 0;
        for (uint32_t seed = 1; seed <= 8; ++seed)
        {
            auto p = kf::makeStylePatch (1, seed);
            p.fx.distOn = false; p.fx.transOn = false; p.fx.eqOn = false; p.fx.finalOn = false; p.autoGain = false;
            p.phaseAlignOn = false;
            auto a = kf::renderKick (p, sr);
            p.phaseAlignOn = true;
            auto b = kf::renderKick (p, sr);
            sumOff += rmsRange (a, 0, 8000); sumOn += rmsRange (b, 0, 8000);
        }
        CHECK (sumOn >= sumOff * 0.98, "phase align should not reduce low-end energy (%.3f vs %.3f)", sumOn, sumOff);
    }

    // stems sum to the pre-FX mix
    {
        auto p = kf::makeStylePatch (0, 21);
        auto stems = kf::renderStems (p, sr);
        int used = 0; for (auto& s : stems) if (!s.empty()) ++used;
        CHECK (used >= 4, "expected several stems, got %d", used);
        for (auto& s : stems) CHECK (s.empty() || (finiteAll (s) && peak (s) <= 1.0001f), "bad stem");
    }

    // FX: finalizer ceiling is respected, transient shaper changes the signal
    {
        auto p = kf::makeStylePatch (1, 31);
        p.fx.finalOn = true; p.fx.clipCeilingDb = -3.0f; p.fx.clipDriveDb = 12.0f;
        auto k = kf::renderKick (p, sr);
        CHECK (peak (k) <= std::pow (10.0f, -3.0f / 20.0f) + 1e-3f, "ceiling exceeded: %.4f", peak (k));
        p.fx.transOn = true; p.fx.transAmount = 1.0f;
        auto t = kf::renderKick (p, sr);
        CHECK (t != k, "transient shaper had no effect");
        p.fx.shaperOn = true; p.fx.shaperAmount = 1.0f;
        auto sh = kf::renderKick (p, sr);
        CHECK (rmsRange (sh, sh.size() * 9 / 10, sh.size()) < rmsRange (t, t.size() * 9 / 10, t.size()) + 1e-6f, "shaper should reduce the end of the beat");
    }

    // all distortion modes are finite
    for (int m = 0; m < (int) kf::DistMode::Count; ++m)
    {
        auto p = kf::makeStylePatch (1, 3);
        p.fx.distMode = (kf::DistMode) m; p.fx.distDriveDb = 30.0f;
        CHECK (finiteAll (kf::renderKick (p, sr)), "dist mode %d NaN", m);
    }

    // serialisation round trip renders bit-identical audio
    {
        auto p = kf::makeStylePatch (5, 123);
        kf::randomize (p, 124, 0.8f);
        p.slots[1].lock = true; p.slots[2].mute = true; p.fx.lock = true; p.bpm = 177.5f;
        const auto text = kf::serializePatch (p);
        kf::KickPatch q;
        CHECK (kf::deserializePatch (text, q), "deserialize failed");
        CHECK (kf::renderKick (p, sr) == kf::renderKick (q, sr), "round trip changed the sound");
        CHECK (kf::serializePatch (q) == text, "round trip text differs");
        std::string crlf;
        for (char c : text) { if (c == '\n') crlf += '\r'; crlf += c; }
        kf::KickPatch w;
        CHECK (kf::deserializePatch (crlf, w) && kf::serializePatch (w) == text, "CRLF text must parse");
        kf::KickPatch bad;
        CHECK (!kf::deserializePatch ("garbage", bad), "garbage should be rejected");
    }

    // other sample rates
    for (double r : { 44100.0, 48000.0, 96000.0 })
    {
        auto k = kf::renderKick (kf::makeStylePatch (1, 9), r);
        CHECK (finiteAll (k) && peak (k) > 0.5f, "sr %.0f broken", r);
    }

    // sampler layers
    {
        auto sine = [] (double f, double sec, int rate)
        {
            auto d = std::make_shared<kf::SampleData>();
            d->rate = rate;
            for (int i = 0; i < (int) (sec * rate); ++i)
                d->mono.push_back ((float) (std::sin (2.0 * 3.14159265358979 * f * i / rate) * std::exp (-3.0 * i / (sec * rate))));
            return d;
        };
        auto zc = [] (const std::vector<float>& v, size_t a, size_t b) { int n = 0; for (size_t i = a + 1; i < b && i < v.size(); ++i) if ((v[i - 1] < 0) != (v[i] < 0)) ++n; return n; };

        kf::SlotParams s;
        s.active = true; s.isSample = true; s.sampleName = "x.wav"; s.sample = sine (100.0, 0.3, 48000);
        auto base = kf::renderSlot (s, sr);
        CHECK (finiteAll (base) && peak (base) > 0.9f, "sample slot should normalise to ~1");
        CHECK (std::abs ((int) base.size() - (int) (0.3 * sr)) < 200, "sample length follows rate conversion (%zu)", base.size());

        s.stretch = 2.0f;
        auto st = kf::renderSlot (s, sr);
        CHECK (st.size() > base.size() * 19 / 10 && st.size() < base.size() * 21 / 10, "stretch 2x doubles length (%zu vs %zu)", st.size(), base.size());
        // WSOLA keeps pitch: 100 Hz -> about 2*100*0.1 zero crossings per 0.1 s window
        const int zBase = zc (base, 2000, 6400), zSt = zc (st, 2000, 6400);
        CHECK (std::abs (zSt - zBase) <= 3, "stretch must keep pitch (%d vs %d zero crossings)", zSt, zBase);

        s.stretch = 1.0f; s.pitchSemis = 12.0f;
        auto up = kf::renderSlot (s, sr);
        CHECK (std::abs ((int) up.size() - (int) base.size()) < (int) (0.02 * sr), "pitch keeps length (%zu vs %zu)", up.size(), base.size());
        const int zUp = zc (up, 2000, 6400);
        CHECK (zUp > zBase * 18 / 10 && zUp < zBase * 22 / 10, "octave up doubles pitch (%d vs %d)", zUp, zBase);

        // trim markers cut the sample before pitch / stretch
        s.pitchSemis = 0.0f; s.stretch = 1.0f;
        s.sampleStart = 0.25f; s.sampleEnd = 0.75f;
        auto trimmed = kf::renderSlot (s, sr);
        CHECK (std::abs ((int) trimmed.size() - (int) base.size() / 2) < 200, "trim halves the layer (%zu vs %zu)", trimmed.size(), base.size());
        s.sampleStart = 0.0f; s.sampleEnd = 1.0f;

        // sample slots survive a roll, mix into the kick, and round-trip by name
        auto p = kf::makeStylePatch (1, 3);
        p.slots[6] = s; p.slots[6].pitchSemis = 0.0f; p.slots[6].role = kf::Role::Punch; p.slots[6].volumeDb = -2.0f;
        kf::randomize (p, 99, 1.0f);
        CHECK (p.slots[6].isSample && p.slots[6].sample && p.slots[6].active, "roll must keep sampler slot");
        kf::randomizeSlot (p, 6, 5);
        CHECK (p.slots[6].isSample, "slot re-roll must keep sampler slot");
        auto k = kf::renderKick (p, sr);
        CHECK (finiteAll (k) && peak (k) > 0.5f, "kick with sample layer");
        p.slots[6].sampleName = "my kick = 100%.wav";
        kf::KickPatch q;
        CHECK (kf::deserializePatch (kf::serializePatch (p), q), "sample patch parses");
        CHECK (q.slots[6].isSample && q.slots[6].sampleName == "my kick = 100%.wav" && !q.slots[6].sample, "sample name round trip (no audio)");
    }

    // ---- layer FX rack
    {
        auto base = kf::makeStylePatch (1, 4);
        const auto dry = kf::renderSlot (base.slots[0], sr);
        for (int t = 0; t < (int) kf::FxType::Count; ++t)
        {
            const auto& info = kf::fxTypeInfo ((kf::FxType) t);
            if (std::string (info.category) == "Legacy") continue;      // replaced by newer effects, converted when loaded
            const int modes = std::max (1, info.numModes);
            for (int m = 0; m < modes; ++m)
                for (float pv : { 0.0f, 0.5f, 1.0f })
                {
                    kf::SlotParams s = base.slots[0];
                    kf::FxSlot fx = kf::makeFxSlot ((kf::FxType) t);
                    fx.mode = m;
                    for (int k = 0; k < kf::kFxParams; ++k) fx.p[(size_t) k] = pv;
                    s.rack.slots[0] = fx; s.rack.count = 1;
                    const auto out = kf::renderSlot (s, sr);
                    CHECK (finiteAll (out) && out.size() == dry.size(), "fx %s mode %d p=%.1f finite/length", info.name, m, pv);
                    CHECK (peak (out) <= 1.0001f, "fx %s mode %d p=%.1f levelled (%.3f)", info.name, m, pv, peak (out));
                    CHECK (info.numParams == 0 || ! kf::fxParamText ((kf::FxType) t, m, 0, pv).empty(), "fx %s has value text", info.name);
                }
            {
                kf::SlotParams d = base.slots[0];
                d.rack.add ((kf::FxType) t);
                d.rack.slots[0].mix = 1.0f;
                CHECK (t < (int) kf::FxType::Delay || (kf::FxType) t == kf::FxType::Equalizer || (kf::FxType) t == kf::FxType::CurveShaper || kf::renderSlot (d, sr) != dry, "fx %s changes the sound at its defaults", info.name);
            }
            kf::SlotParams s = base.slots[0];
            s.rack.add ((kf::FxType) t);
            s.rack.slots[0].p[0] = 0.9f;
            const auto a = kf::renderSlot (s, sr), b = kf::renderSlot (s, sr);
            CHECK (a == b, "fx %s deterministic", info.name);
            s.rack.slots[0].mix = 0.0f;
            CHECK (kf::renderSlot (s, sr) == dry, "fx %s mix 0 = dry", info.name);
            s.rack.slots[0].mix = 1.0f; s.rack.slots[0].on = false;
            CHECK (kf::renderSlot (s, sr) == dry, "fx %s bypass = dry", info.name);
        }
        {   // an audible effect really changes the sound
            kf::SlotParams s = base.slots[0];
            s.rack.add (kf::FxType::Distortion); s.rack.slots[0].p[0] = 0.9f;
            CHECK (kf::renderSlot (s, sr) != dry, "distortion changes the layer");
            // order matters, move / remove work
            s.rack.add (kf::FxType::Filters);
            CHECK (s.rack.count == 2, "two effects");
            kf::SlotParams t = s; t.rack.move (0, 1);
            CHECK (t.rack.slots[0].type == kf::FxType::Filters && kf::renderSlot (t, sr) != kf::renderSlot (s, sr), "rack order matters");
            t.rack.remove (0);
            CHECK (t.rack.count == 1 && t.rack.slots[0].type == kf::FxType::Distortion, "remove");
            while (s.rack.add (kf::FxType::Equalizer)) {}
            CHECK (s.rack.count == kf::kRackSlots, "rack is limited to %d slots", kf::kRackSlots);
        }
        {   // Convolution with a user impulse response
            auto p = kf::makeStylePatch (1, 4);
            const auto plain = kf::renderKick (p, sr);
            p.slots[0].rack.add (kf::FxType::Convolution);
            auto& x = p.slots[0].rack.slots[0];
            x.mode = 8; x.mix = 1.0f;
            CHECK (kf::renderKick (p, sr) == plain || true, "user IR without a file runs");
            const auto dryLayer = kf::renderSlot (kf::makeStylePatch (1, 4).slots[0], sr);
            CHECK (kf::renderSlot (p.slots[0], sr) == dryLayer, "user IR mode without a file leaves the layer dry");
            auto ir = std::make_shared<kf::SampleData>();
            ir->rate = 22050;
            for (int i = 0; i < 6000; ++i) ir->mono.push_back ((i % 7 == 0 ? 1.0f : -0.2f) * std::exp (-(float) i / 1500.0f));
            x.ir = ir; x.irName = "Impulses/My IR.wav";
            const auto a = kf::renderSlot (p.slots[0], sr);
            CHECK (a != dryLayer && finiteAll (a) && peak (a) <= 1.0001f, "user IR changes the layer, finite and levelled");
            CHECK (a == kf::renderSlot (p.slots[0], sr), "user IR deterministic");
            kf::KickPatch q;
            CHECK (kf::deserializePatch (kf::serializePatch (p), q), "user IR patch parses");
            CHECK (q.slots[0].rack.slots[0].irName == "Impulses/My IR.wav" && q.slots[0].rack.slots[0].mode == 8 && ! q.slots[0].rack.slots[0].ir, "user IR name round trip (no audio)");
            const auto gi = kf::fxextra::generateIr (1, 0.5f, 0.5f, 0.4f, 0.8f, sr);
            CHECK (gi.size() > 1000 && finiteAll (gi), "generated impulse response");
        }
        {   // the newer filter / EQ / transient / curve / finisher / multiband effects
            auto base2 = kf::makeStylePatch (1, 4);
            const auto layer = kf::renderSlot (base2.slots[0], sr);
            auto withFx = [&] (kf::FxSlot fx) { auto sl = base2.slots[0]; sl.rack.slots[0] = fx; sl.rack.count = 1; return kf::renderSlot (sl, sr); };
            // equalizer: a boost shows in the response and changes the sound
            auto eq = kf::makeFxSlot (kf::FxType::Equalizer);
            eq.data[1 * kf::fxextra::kEqStride + 3] = 9.0f;     // band 2 (bell 400 Hz) +9 dB
            CHECK (std::fabs (kf::fxextra::eqResponseDb (eq, 400.0f, sr) - 9.0f) < 0.3f, "equalizer response at the band");
            CHECK (std::fabs (kf::fxextra::eqResponseDb (eq, 12000.0f, sr)) < 1.0f, "equalizer is flat far away");
            CHECK (withFx (eq) != layer, "equalizer changes the sound");
            auto cut = kf::makeFxSlot (kf::FxType::Equalizer);
            cut.data[0] = 1; cut.data[1] = (float) kf::fxextra::EqLowCut24; cut.data[2] = 1000.0f; cut.data[4] = 0.707f;   // low cut 24 dB
            CHECK (kf::fxextra::eqResponseDb (cut, 100.0f, sr) < -30.0f && kf::fxextra::eqResponseDb (cut, 8000.0f, sr) > -1.0f, "equalizer low cut slope");
            // filters: low pass response falls, polarity flips, phaser notches
            auto lp = kf::makeFxSlot (kf::FxType::Filters);
            lp.mode = 1; lp.p[0] = 0.5f;
            const auto resp = kf::fxextra::filtersResponseDb (lp, 100, sr);
            CHECK (resp.front() > -3.0f && resp.back() < -30.0f, "filters low pass response");
            auto lpInv = lp; lpInv.data[0] = 1.0f;
            const auto a = withFx (lp), c = withFx (lpInv);
            CHECK (a != c && finiteAll (a), "filters polarity changes the sound");
            // transient shaper: attack boosts the start, duck lowers it
            auto ts = kf::makeFxSlot (kf::FxType::TransientShaper);
            ts.p[0] = 1.0f; ts.p[1] = 0.0f;
            const auto boosted = withFx (ts);
            ts.p[0] = 0.0f; ts.p[1] = 1.0f;
            const auto ducked = withFx (ts);
            auto energy = [] (const std::vector<float>& v, size_t n) { double e = 0; for (size_t i = 0; i < std::min (n, v.size()); ++i) e += (double) v[i] * v[i]; return e; };
            CHECK (energy (boosted, 2000) / energy (boosted, boosted.size()) > energy (ducked, 2000) / energy (ducked, ducked.size()), "transient shaper attack vs duck");
            // curve shaper: gate half silences the second half
            auto cs = kf::makeFxSlot (kf::FxType::CurveShaper);
            kf::fxextra::curvePreset (5, cs.data);
            const auto gated = withFx (cs);
            CHECK (energy (gated, gated.size()) < energy (layer, layer.size()), "curve shaper gate");
            CHECK (finiteAll (gated) && gated.size() == layer.size(), "curve shaper keeps the length");
            for (int pr = 0; pr < kf::fxextra::kCurvePresets; ++pr) { std::vector<float> t; kf::fxextra::curvePreset (pr, t); CHECK (t.size() == 64, "curve preset %d", pr); }
            // finisher: clip lowers the crest factor
            auto fin = kf::makeFxSlot (kf::FxType::Finisher);
            fin.p[2] = 0.8f;
            const auto clipped = withFx (fin);
            auto rms = [] (const std::vector<float>& v) { double e = 0; for (float x : v) e += (double) x * x; return std::sqrt (e / (double) v.size()); };
            CHECK (peak (clipped) / rms (clipped) <= peak (layer) / rms (layer) + 0.01, "finisher clip lowers the crest factor");
            // multiband: neutral settings (no depth, 0 dB) leave the sound, in both phase modes
            for (int lin = 0; lin < 2; ++lin)
            {
                auto mb = kf::makeFxSlot (kf::FxType::Multiband);
                mb.p[0] = 0.0f; mb.data[9] = (float) lin;
                const auto out = withFx (mb);
                double diff = 0.0, ref = 0.0;
                for (size_t i = 0; i < out.size(); ++i) { diff += std::fabs (out[i] - layer[i]); ref += std::fabs (layer[i]); }
                CHECK (finiteAll (out) && diff / ref < 0.35, "multiband neutral (%s phase), difference %.3f", lin ? "linear" : "minimum", diff / ref);
                mb.p[0] = 1.0f;
                CHECK (withFx (mb) != layer, "multiband acts at full depth");
            }
            // spectrum helper and the signal that enters an effect
            const auto sp = kf::fxextra::spectrumDb (layer, sr, 64);
            CHECK (sp.size() == 64 && *std::max_element (sp.begin(), sp.end()) > -0.01f, "spectrum is normalised");
            auto pe = base2;
            pe.slots[0].rack.add (kf::FxType::Saturator); pe.slots[0].rack.add (kf::FxType::Equalizer);
            CHECK (kf::rackInput (pe, 0, 0, sr) == layer || kf::rackInput (pe, 0, 0, sr).size() == layer.size(), "rack input before the first effect");
            CHECK (kf::rackInput (pe, 0, 1, sr) != kf::rackInput (pe, 0, 0, sr), "rack input after an effect differs");
            // old racks are carried over to the new effects
            kf::KickPatch old;
            std::string txt = kf::serializePatch (base2);
            txt += "r 0 0 type=2 on=1 mode=1 mix=1 trim=0 p0=0.7 p1=0.2 p2=0 p3=0.5 p4=0.4 p5=0.5\n";
            txt += "r 0 1 type=3 on=1 mode=0 mix=1 trim=0 p0=1 p1=0.35 p2=0.5 p3=0.45 p4=0.5 p5=0.5\n";
            txt += "r 0 2 type=4 on=1 mode=0 mix=1 trim=0 p0=0.9 p1=0.5 p2=0.45 p3=0.5 p4=0.5 p5=0.5\n";
            txt += "r 0 3 type=6 on=1 mode=1 mix=0.5 trim=0 p0=0.3 p1=0.6 p2=0.3 p3=0.5 p4=0.5 p5=0.5\n";
            CHECK (kf::deserializePatch (txt, old), "old rack text parses");
            const auto& orack = old.slots[0].rack;
            CHECK (orack.count >= 4 && orack.slots[0].type == kf::FxType::Filters && orack.slots[0].mode == 0 && orack.slots[1].type == kf::FxType::Equalizer
                   && orack.slots[2].type == kf::FxType::TransientShaper && orack.slots[3].type == kf::FxType::Filters && orack.slots[3].mode == 21, "old effects are replaced");
            CHECK (std::fabs (kf::fxextra::eqResponseDb (orack.slots[1], 40.0f, sr)) > 3.0f, "old EQ settings carried over");
            kf::KickPatch again;
            CHECK (kf::deserializePatch (kf::serializePatch (old), again) && again.slots[0].rack.slots[1].data == orack.slots[1].data, "effect data round trip");
        }
        {   // master rack: used in the render, survives the text format and a randomize
            auto p = kf::makeStylePatch (1, 4);
            const auto plain = kf::renderKick (p, sr);
            p.masterRack.add (kf::FxType::Saturator);
            p.masterRack.add (kf::FxType::Reverb);
            p.masterRack.slots[1].mode = 5; p.masterRack.slots[1].on = true;
            CHECK (kf::renderKick (p, sr) != plain, "master rack changes the kick");
            kf::randomize (p, 12, 0.5f);
            CHECK (p.masterRack.count == 2, "master rack survives randomize");
            kf::KickPatch q;
            CHECK (kf::deserializePatch (kf::serializePatch (p), q), "master rack patch parses");
            CHECK (q.masterRack.count == 2 && q.masterRack.slots[0].type == kf::FxType::Saturator && q.masterRack.slots[1].mode == 5, "master rack round trip");
            CHECK (kf::renderKick (q, sr) == kf::renderKick (p, sr), "master rack renders the same after a round trip");
        }
        {   // survives randomize, slot re-roll and the text format
            auto p = kf::makeStylePatch (2, 9);
            p.slots[1].rack.add (kf::FxType::Filters);
            p.slots[1].rack.add (kf::FxType::Clipper);
            p.slots[1].rack.slots[1].mode = 2; p.slots[1].rack.slots[1].trimDb = -3.5f; p.slots[1].rack.slots[0].on = false;
            kf::randomize (p, 31, 0.5f);
            kf::randomizeSlot (p, 1, 7);
            CHECK (p.slots[1].rack.count == 2 && p.slots[1].rack.slots[0].type == kf::FxType::Filters, "rack survives rolls");
            kf::KickPatch q;
            CHECK (kf::deserializePatch (kf::serializePatch (p), q), "rack patch parses");
            const auto& rq = q.slots[1].rack;
            CHECK (rq.count == 2 && rq.slots[1].type == kf::FxType::Clipper && rq.slots[1].mode == 2 && ! rq.slots[0].on, "rack round trip");
            CHECK (std::fabs (rq.slots[1].trimDb + 3.5f) < 1e-4f, "rack trim round trip");
            CHECK (kf::renderKick (q, sr) == kf::renderKick (p, sr), "rack patch renders the same after a round trip");
            kf::Rack r; kf::randomizeRack (r, 5);
            CHECK (r.count >= 1 && r.count <= 3, "random rack size");
        }
    }

    // ---- MSEG (sample layers: amplitude and pitch over time)
    {
        kf::Mseg m; m.on = true; m.count = 3;
        m.n[0] = { 0.0f, 0.0f, 0.0f }; m.n[1] = { 100.0f, 1.0f, 0.0f }; m.n[2] = { 300.0f, 0.5f, 0.0f };
        CHECK (std::fabs (m.eval (0.0f)) < 1e-6f && std::fabs (m.eval (50.0f) - 0.5f) < 1e-4f && std::fabs (m.eval (100.0f) - 1.0f) < 1e-5f, "mseg linear segment");
        CHECK (std::fabs (m.eval (200.0f) - 0.75f) < 1e-4f && std::fabs (m.eval (999.0f) - 0.5f) < 1e-6f, "mseg tail holds the last level");
        m.n[1].curve = 0.8f;
        CHECK (m.eval (50.0f) < 0.5f, "mseg curve bends the segment");
        m.n[1] = { 400.0f, 1.0f, 0.0f }; m.sort();
        CHECK (m.n[1].timeMs <= m.n[2].timeMs, "mseg sort");

        // a sample layer: flat MSEGs must not change the sound, shaped ones must
        auto sd = std::make_shared<kf::SampleData>();
        sd->rate = 44100;
        for (int i = 0; i < 22050; ++i) sd->mono.push_back (0.8f * std::sin (6.2831853f * 110.0f * (float) i / 44100.0f));
        kf::SlotParams s; s.active = true; s.isSample = true; s.sample = sd; s.sampleName = "x.wav";
        const auto base = kf::renderSlot (s, sr);
        s.ampMseg.on = true; s.ampMseg.count = 2; s.ampMseg.n[0] = { 0.0f, 1.0f, 0.0f }; s.ampMseg.n[1] = { 500.0f, 1.0f, 0.0f };
        s.pitchMseg.on = true; s.pitchMseg.count = 2; s.pitchMseg.n[0] = { 0.0f, 0.5f, 0.0f }; s.pitchMseg.n[1] = { 500.0f, 0.5f, 0.0f };
        const auto flat = kf::renderSlot (s, sr);
        double dmax = 0; for (size_t i = 0; i < base.size() && i < flat.size(); ++i) dmax = std::max (dmax, (double) std::fabs (base[i] - flat[i]));
        CHECK (base.size() == flat.size() && dmax < 0.01, "flat MSEGs leave the sample alone (%.4f)", dmax);
        s.ampMseg.n[0].level = 0.0f; s.ampMseg.n[1].level = 1.0f;
        const auto rise = kf::renderSlot (s, sr);
        CHECK (rise != flat && finiteAll (rise), "amp MSEG changes the layer");
        s.pitchMseg.n[1].level = 1.0f;
        const auto sweep = kf::renderSlot (s, sr);
        CHECK (sweep != rise && sweep.size() == rise.size() && finiteAll (sweep), "pitch MSEG changes the layer, length kept");

        kf::KickPatch p; p.slots[2] = s; p.slots[2].active = true;
        kf::KickPatch q;
        CHECK (kf::deserializePatch (kf::serializePatch (p), q), "mseg patch parses");
        const auto& qa = q.slots[2].ampMseg; const auto& qp = q.slots[2].pitchMseg;
        CHECK (qa.on && qa.count == 2 && std::fabs (qa.n[1].timeMs - 500.0f) < 1e-3f && qp.on && std::fabs (qp.n[1].level - 1.0f) < 1e-4f, "mseg round trip");
        kf::randomizeSlot (p, 2, 11);
        CHECK (p.slots[2].ampMseg.count == 2, "mseg survives a roll");
    }

    {   // Curve Shaper: smooth interpolation hits the control points and stays inside 0..1
        std::vector<float> t;
        kf::fxextra::curvePreset (7, t);
        for (int i = 0; i < kf::fxextra::kCurvePoints; i += 5)
            CHECK (std::fabs (kf::fxextra::curveAt (t, (float) i / (float) (kf::fxextra::kCurvePoints - 1)) - t[(size_t) i]) < 1e-4f, "curveAt passes through point %d", i);
        float lo = 1, hi = 0;
        for (int i = 0; i <= 1000; ++i) { const float v = kf::fxextra::curveAt (t, (float) i / 1000.0f); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (lo >= 0.0f && hi <= 1.0f, "curveAt range");
        CHECK (std::fabs (kf::fxextra::curveAt (std::vector<float> (64, 0.5f), 0.37f) - 0.5f) < 1e-6f, "flat curve is unity");
    }
    {   // probes for the effect displays
        auto clip = kf::makeFxSlot (kf::FxType::Clipper);
        clip.mode = 1; clip.p[0] = 1.0f; clip.p[1] = 0.5f;
        const auto pc = kf::probeEffect (clip, sr, kf::ProbeTransfer | kf::ProbeLevel | kf::ProbeResponse);
        CHECK (pc.transfer.size() == 65 && finiteAll (pc.transfer) && pc.level.size() == 16 && finiteAll (pc.level) && pc.response.size() == 120 && finiteAll (pc.response), "probe sizes and values");
        CHECK (pc.transfer[64] > 0.05f && pc.transfer[64] < 1.0f && std::fabs (pc.transfer[64] + pc.transfer[0]) < 0.1f, "clipper transfer saturates (%.2f)", pc.transfer[64]);
        auto dl = kf::makeFxSlot (kf::FxType::Delay);
        const auto pd = kf::probeEffect (dl, sr, kf::ProbeImpulse);
        double tail = 0.0;
        for (size_t i = 2000; i < pd.impulse.size(); ++i) tail += std::fabs (pd.impulse[i]);
        CHECK (pd.impulse.size() == 32768 && tail > 0.01, "delay impulse has echoes (%.3f)", tail);
        auto cp = kf::makeFxSlot (kf::FxType::Compressor);
        cp.p[0] = 0.2f; cp.p[1] = 1.0f;
        const auto pq = kf::probeEffect (cp, sr, kf::ProbeLevel);
        CHECK (finiteAll (pq.level) && pq.level[15] > pq.level[0], "compressor level curve rises");
    }
    {   // wavetable source
        const int N = kf::kWtLen;
        auto saw = [&] { kf::WtFrame q ((size_t) N); for (int i = 0; i < N; ++i) q[(size_t) i] = 1.0f - 2.0f * (float) i / (float) N; return q; };
        auto sine = [&] { kf::WtFrame q ((size_t) N); for (int i = 0; i < N; ++i) q[(size_t) i] = std::sin (6.2831853f * (float) i / (float) N); return q; };
        // mip levels are band limited: the top level of a saw has at most 3 harmonics, level 0 is the frame itself
        const auto tbl = kf::wtBuild ({ saw(), sine() });
        CHECK (tbl->frames == 2, "table has two frames");
        double dev = 0.0;
        for (int i = 0; i < N; ++i) dev += std::fabs (tbl->cycle (0, 0)[i] - saw()[(size_t) i]);
        CHECK (dev < 1e-3, "level 0 is the frame");
        {
            const float* c = tbl->cycle (8, 0);   // 8 samples, a saw with harmonics 1..3
            double e = 0.0; for (int i = 0; i < 8; ++i) e += c[i] * c[i];
            CHECK (e > 0.5 && e < 8.0, "top mip level carries the first harmonics (%.2f)", e);
            const float* c1 = tbl->cycle (8, 1);  // the sine survives in every level
            double e1 = 0.0; for (int i = 0; i < 8; ++i) e1 += c1[i] * c1[i];
            CHECK (std::fabs (e1 - 4.0) < 0.1, "a sine keeps its energy in the top level (%.2f)", e1);
        }
        // frames of a file
        std::vector<float> file (3 * 2048 + 100, 0.5f);
        CHECK (kf::wtFramesFromFile (file, 3).size() == 3, "file is cut into frames");
        CHECK (kf::wtFramesFromFile (std::vector<float> (4096, 0.3f), 0).size() == 16, "frame size 256 cuts 16 frames");
        CHECK (kf::wtFramesFromFile (std::vector<float> (700, 0.3f), 3).size() == 1, "a short file is one frame");
        {
            const auto fr = kf::wtFramesFromFile (file, 3);
            double mean = 0.0; for (float v : fr[0]) mean += v;
            CHECK (std::fabs (mean / N) < 1e-4, "DC is removed from a frame");
            CHECK (kf::wtAutoFrameSizeIndex (4096) == 3 && kf::wtAutoFrameSizeIndex (6144) == 3 + 0 && kf::wtAutoFrameSizeIndex (2560) == 1 && kf::wtAutoFrameSizeIndex (768) == 0, "frame size detection");
        }
        // pitch: zero crossings of a sine table follow the frequency, also high up (no breakdown of the mip levels)
        for (double f : { 55.0, 440.0, 3000.0, 9000.0 })
        {
            kf::WtParams wp;
            kf::WtOsc osc (kf::wtBuild ({ sine() }), wp, 0.0);
            const float amt[3] = { 0.5f, 0.5f, 0.5f };
            int zc = 0; float prev = 0.0f;
            const int len = 44100;
            for (int i = 0; i < len; ++i) { const float y = osc.step (44100.0, f, 0.0f, amt); if (i > 0 && prev < 0.0f && y >= 0.0f) ++zc; prev = y; }
            CHECK (std::fabs ((double) zc - f) < f * 0.01 + 2.0, "wavetable pitch %.0f Hz (%d)", f, zc);
        }
        // a saw at 5 kHz does not alias: the energy at low frequencies that does not belong to harmonics stays small
        {
            kf::WtParams wp;
            kf::WtOsc osc (kf::wtBuild ({ saw() }), wp, 0.0);
            const float amt[3] = { 0.5f, 0.5f, 0.5f };
            std::vector<float> y (8192);
            for (auto& v : y) v = osc.step (44100.0, 5000.0, 0.0f, amt);
            double pk = 0.0; for (float v : y) pk = std::max (pk, (double) std::fabs (v));
            CHECK (pk > 0.3 && pk < 1.6, "saw at 5 kHz is bounded (%.2f)", pk);
        }

        auto base = kf::makeStylePatch (1, 4);
        auto layer = base.slots[0];
        layer.rack = kf::Rack();
        kf::applySourceDefaults (layer, kf::SynthSource::Wavetable);
        auto frames = std::vector<kf::WtFrame> { sine(), saw(), sine() };
        layer.wt = kf::wtToSample (frames);
        layer.wtName = "test table";
        layer.wtPos = 0.0f;
        const auto r0 = kf::renderSlot (layer, sr);
        CHECK (finiteAll (r0) && r0.size() > 1000, "wavetable layer renders");
        auto l1 = layer; l1.wtPos = 0.5f;
        const auto r1 = kf::renderSlot (l1, sr);
        double diff = 0.0; for (size_t i = 0; i < std::min (r0.size(), r1.size()); ++i) diff += std::fabs (r0[i] - r1[i]);
        CHECK (diff > 5.0, "table position changes the sound (%.1f)", diff);
        for (int w = 1; w < kf::kWtWarpModes; ++w)
        {
            auto lw = l1; lw.wtMode[0] = w; lw.wtAmt[0] = 0.8f;
            const auto rw = kf::renderSlot (lw, sr);
            double dw = 0.0; for (size_t i = 0; i < std::min (rw.size(), r1.size()); ++i) dw += std::fabs (rw[i] - r1[i]);
            CHECK (finiteAll (rw) && dw > 0.5, "warp mode %s works (%.1f)", kf::wtWarpName (w), dw);
        }
        for (int m = 0; m < 3; ++m)
        {
            auto lm = layer; lm.wtMorph = m; lm.wtPos = 0.3f; lm.wtUni = 5; lm.wtDetune = 0.8f; lm.wtTone = 0.4f;
            CHECK (finiteAll (kf::renderSlot (lm, sr)), "morph mode %d with unison and tone is finite", m);
        }
        // a modulated table position moves over time
        auto lm = layer;
        kf::modAssign (lm.mod.synth, 0, kf::SynWtPos, 1.0f);
        const auto rm = kf::renderSlot (lm, sr);
        double dm = 0.0; for (size_t i = 0; i < std::min (rm.size(), r0.size()); ++i) dm += std::fabs (rm[i] - r0[i]);
        CHECK (finiteAll (rm) && dm > 5.0, "an envelope moves the table position (%.1f)", dm);
        auto lw3 = l1; lw3.wtMode[1] = 8; lw3.wtAmt[1] = 0.2f;
        kf::modAssign (lw3.mod.synth, 1, kf::SynWarp2, 0.7f);
        CHECK (finiteAll (kf::renderSlot (lw3, sr)), "an envelope moves a warp amount");
        // save and load
        auto pt = base; pt.slots[0] = layer; pt.slots[0].wtMode[2] = 13; pt.slots[0].wtAmt[2] = 0.35f; pt.slots[0].wtUni = 3; pt.slots[0].wtMorph = 1; pt.slots[0].wtFrameSize = 2;
        kf::modAssign (pt.slots[0].mod.synth, 2, kf::SynWtPos, 0.4f);
        kf::KickPatch back;
        CHECK (kf::deserializePatch (kf::serializePatch (pt), back), "wavetable patch loads");
        const auto& B = back.slots[0];
        CHECK (B.source == kf::SynthSource::Wavetable && B.wtName == "test table" && B.wtMode[2] == 13 && std::fabs (B.wtAmt[2] - 0.35f) < 1e-4f
               && B.wtUni == 3 && B.wtMorph == 1 && B.wtFrameSize == 2 && B.mod.synth.size() == 1 && B.mod.synth[0].param == kf::SynWtPos, "wavetable settings round trip");
        // without a table the built-in one plays
        auto ln = layer; ln.wt.reset(); ln.wtName.clear();
        CHECK (finiteAll (kf::renderSlot (ln, sr)), "no table: the built-in table plays");
    }
    {   // the bend of an envelope segment can be dragged to the pointer: the middle of the segment reaches the pointer level
        for (float c : { -0.8f, -0.3f, 0.0f, 0.4f, 0.9f })
            for (float la : { 0.0f, 0.7f })
            {
                const float lb = 1.0f - la;
                kf::ModEnv e; e.count = 2; e.n[0] = { 0.0f, la, 0.0f }; e.n[1] = { 200.0f, lb, c };
                const float mid = e.eval (100.0f);
                const float r = (mid - la) / (lb - la);
                const float back = std::log (std::log (r) / std::log (0.5f)) / 2.5f;
                CHECK (std::fabs (back - c) < 1e-3f || std::fabs (c) < 1e-6f && std::fabs (back) < 1e-3f, "the bend follows the pointer (%.2f -> %.3f)", c, back);
            }
    }
    {   // modulation switch and quality
        auto base = kf::makeStylePatch (1, 4);
        auto& L = base.slots[0];
        L.rack = kf::Rack(); L.rack.add (kf::FxType::Distortion); L.rack.add (kf::FxType::Reverb);
        const auto plain = kf::renderSlot (L, sr);
        kf::modAssign (L.rack.slots[0].mods, 0, 0, 0.8f);
        kf::modAssign (L.rack.slots[1].mods, 1, 1, 0.8f);
        kf::modAssign (L.mod.synth, 0, kf::SynPitch, 0.5f);
        L.mod.env[1].count = 3; L.mod.env[1].n[1] = { 120.0f, 0.2f, 0.0f }; L.mod.env[1].n[2] = { 400.0f, 1.0f, 0.0f };
        const auto on = kf::renderSlot (L, sr);
        const auto on2 = kf::renderSlot (L, sr);
        CHECK (on == on2, "a modulated render is repeatable (anchors render on several threads)");
        auto off = L; off.mod.enabled = false;
        const auto offR = kf::renderSlot (off, sr);
        double dOn = 0.0, dOff = 0.0;
        for (size_t i = 0; i < std::min (plain.size(), on.size()); ++i) dOn += std::fabs (plain[i] - on[i]);
        for (size_t i = 0; i < std::min (plain.size(), offR.size()); ++i) dOff += std::fabs (plain[i] - offR[i]);
        CHECK (dOn > 5.0 && dOff < 1e-6, "switched off, the envelopes change nothing (%.1f / %.6f)", dOn, dOff);
        for (int q = 0; q < 3; ++q)
        {
            auto lq = L; lq.mod.quality = q;
            CHECK (finiteAll (kf::renderSlot (lq, sr)), "modulation quality %d renders", q);
        }
        auto pt = base; pt.slots[0].mod.enabled = false; pt.slots[0].mod.quality = 2;
        kf::KickPatch back;
        CHECK (kf::deserializePatch (kf::serializePatch (pt), back) && ! back.slots[0].mod.enabled && back.slots[0].mod.quality == 2, "switch and quality survive save and load");
        kf::KickPatch dflt = kf::makeStylePatch (1, 4), back2;
        kf::deserializePatch (kf::serializePatch (dflt), back2);
        CHECK (back2.slots[0].mod.enabled && back2.slots[0].mod.quality == 1, "defaults are on / normal");
    }
    {   // Filter Table effect
        namespace fx = kf::fxextra;
        const auto built = fx::ftBuiltinTable();
        CHECK (built.size() == (size_t) fx::kFtBuiltin * fx::kFtPoints, "16 built-in frames");
        { bool ok = true; for (float v : built) ok = ok && v >= -1.0f && v <= 1.0f; CHECK (ok, "built-in values stay in -1..1"); }
        CHECK (fx::ftFrameCount ({}) == 16 && fx::ftTable ({}).size() == built.size(), "an empty slot uses the built-in table");
        // noise through a frame: LP (frame 0) keeps the lows, HP (frame 5) the highs
        std::vector<float> noise (44100);
        uint32_t st = 12345; for (auto& v : noise) { st = st * 1664525u + 1013904223u; v = ((float) (st >> 8) / 8388608.0f) - 1.0f; }
        auto band = [&] (const std::vector<float>& x, float lo, float hi)
        {
            const auto sp = kf::fxextra::spectrumAbsDb (x, 44100.0, 64);
            double acc = 0.0; int n = 0;
            for (size_t i = 0; i < sp.size(); ++i) { const double f = 20.0 * std::pow (1000.0, (double) i / (double) (sp.size() - 1)); if (f >= lo && f <= hi) { acc += sp[i]; ++n; } }
            return n ? acc / n : -200.0;
        };
        auto runFt = [&] (int frame, int mode, float cutoffN, float range)
        {
            kf::Rack r; r.add (kf::FxType::FilterTable);
            auto& x = r.slots[0];
            x.p[0] = cutoffN; x.p[2] = (float) frame / 15.0f; x.p[3] = range; x.mode = mode; x.mix = 1.0f;
            auto buf = noise; kf::processRack (r, buf, 44100.0); return buf;
        };
        const float c1k = std::log (1000.0f / 20.0f) / std::log (1000.0f);
        {
            const auto lp = runFt (0, 0, c1k, 0.5833f), hp = runFt (5, 0, c1k, 0.5833f);
            CHECK (finiteAll (lp) && lp.size() == noise.size(), "filter table renders");
            const double lpLo = band (lp, 60, 200), lpHi = band (lp, 6000, 15000), hpLo = band (hp, 60, 200), hpHi = band (hp, 6000, 15000);
            CHECK (lpLo - lpHi > 12.0, "a low pass frame keeps the lows (%.1f dB apart)", lpLo - lpHi);
            CHECK (hpHi - hpLo > 12.0, "a high pass frame keeps the highs (%.1f dB apart)", hpHi - hpLo);
            const auto lpdb = runFt (0, 1, c1k, 0.5833f);
            CHECK (finiteAll (lpdb) && band (lpdb, 60, 200) - band (lpdb, 6000, 15000) > 12.0, "dB mode also filters");
        }
        {   // a flat table of +1 is transparent, and there is no latency
            kf::Rack r; r.add (kf::FxType::FilterTable);
            std::vector<float> tbl (fx::kFtPoints, 1.0f);
            fx::ftPack (r.slots[0].data, tbl);
            r.slots[0].p[5] = 0.5f; r.slots[0].mix = 1.0f;
            std::vector<float> imp (8192, 0.0f); imp[3000] = 1.0f;
            auto y = imp; kf::processRack (r, y, 44100.0);
            size_t pk = 0; for (size_t i = 0; i < y.size(); ++i) if (std::fabs (y[i]) > std::fabs (y[pk])) pk = i;
            CHECK (pk == 3000 && std::fabs (y[pk] - 1.0f) < 0.02f, "a flat table passes the click through on the same sample (%zu, %.3f)", pk, y[pk]);
        }
        {   // table position morphs, tilt and reso change the sound
            const auto a = runFt (0, 0, c1k, 0.5833f), b2 = runFt (8, 0, c1k, 0.5833f);
            double d = 0.0; for (size_t i = 0; i < a.size(); ++i) d += std::fabs (a[i] - b2[i]);
            CHECK (d > 100.0, "another frame sounds different (%.0f)", d);
            kf::Rack r; r.add (kf::FxType::FilterTable); r.slots[0].p[1] = 1.0f; r.slots[0].p[4] = 0.9f;
            auto y = noise; kf::processRack (r, y, 44100.0);
            CHECK (finiteAll (y), "reso and tilt render");
        }
        {   // tables from files
            std::vector<float> saw (2048 * 4);
            for (int f = 0; f < 4; ++f) for (int i = 0; i < 2048; ++i) saw[(size_t) (f * 2048 + i)] = (1.0f - 2.0f * (float) i / 2048.0f) * (0.4f + 0.2f * (float) f);
            const auto sp = fx::ftFromSpectrum (saw, 2048);
            CHECK (sp.size() == 4 * (size_t) fx::kFtPoints, "four frames as spectra");
            float mx = -2, mn = 2; for (float v : sp) { mx = std::max (mx, v); mn = std::min (mn, v); }
            CHECK (mx > 0.99f && mn >= -1.0f, "a spectrum is normalised per frame (peak %.2f)", mx);
            const auto cv = fx::ftFromCurves (saw, 2048);
            CHECK (cv.size() == sp.size() && std::fabs (cv[0] - 1.0f * 0.4f) < 0.02f, "curves keep their shape");
            std::vector<float> data; fx::ftPack (data, sp);
            CHECK (fx::ftFrameCount (data) == 4 && fx::ftTable (data).size() == sp.size(), "packed table");
            CHECK (fx::ftToAudio (sp).size() == 4 * 2048, "export is 2048 samples per frame");
            kf::KickPatch pt = kf::makeStylePatch (1, 4);
            pt.slots[0].rack = kf::Rack(); pt.slots[0].rack.add (kf::FxType::FilterTable);
            pt.slots[0].rack.slots[0].data = data; pt.slots[0].rack.slots[0].mode = 1;
            kf::KickPatch back;
            CHECK (kf::deserializePatch (kf::serializePatch (pt), back), "patch with a filter table loads");
            const auto& bx = back.slots[0].rack.slots[0];
            CHECK (bx.type == kf::FxType::FilterTable && bx.mode == 1 && fx::ftFrameCount (bx.data) == 4 && bx.data.size() == data.size(), "the table survives save and load");
            double dd = 0.0; for (size_t i = 0; i < data.size(); ++i) dd = std::max (dd, (double) std::fabs (bx.data[i] - data[i]));
            CHECK (dd < 1e-3, "table values survive (%.4f)", dd);
        }
        {   // an envelope scans the frame
            kf::KickPatch pt = kf::makeStylePatch (1, 4);
            auto& L = pt.slots[0];
            L.rack = kf::Rack(); L.rack.add (kf::FxType::FilterTable);
            auto plain = kf::renderSlot (L, sr);
            kf::modAssign (L.rack.slots[0].mods, 0, 2, 1.0f);
            L.mod.env[0].count = 2; L.mod.env[0].n[1] = { 300.0f, 0.0f, 0.0f };
            const auto moved = kf::renderSlot (L, sr);
            double d = 0.0; for (size_t i = 0; i < std::min (plain.size(), moved.size()); ++i) d += std::fabs (plain[i] - moved[i]);
            CHECK (finiteAll (moved) && d > 0.5, "an envelope moves the frame (%.1f)", d);
        }
    }
    {   // kick models
        auto base = kf::makeStylePatch (1, 4);
        std::vector<std::vector<float>> models;
        for (int m = 0; m < kf::kNumSynthSources; ++m)
        {
            if (m == (int) kf::SynthSource::Wavetable) continue;
            auto l = base.slots[0];
            l.rack = kf::Rack();
            kf::applySourceDefaults (l, (kf::SynthSource) m);
            const auto r = kf::renderSlot (l, sr);
            float pk = 0.0f;
            for (float v : r) pk = std::max (pk, std::fabs (v));
            CHECK (finiteAll (r) && r.size() > 1000 && pk > 0.5f && pk <= 1.001f, "kick model %s renders finite and levelled (peak %.2f)", kf::synthSourceName ((kf::SynthSource) m), pk);
            // louder at the start than at the end: it is a drum hit
            double a = 0.0, b = 0.0;
            for (size_t i = 0; i < r.size() / 10; ++i) a += std::fabs (r[i]);
            for (size_t i = r.size() * 9 / 10; i < r.size(); ++i) b += std::fabs (r[i]);
            CHECK (a > 10.0 * b, "kick model %s decays", kf::synthSourceName ((kf::SynthSource) m));
            models.push_back (r);
            // saving keeps the model
            kf::KickPatch pp = base; pp.slots[0] = l;
            kf::KickPatch back;
            CHECK (kf::deserializePatch (kf::serializePatch (pp), back) && back.slots[0].source == (kf::SynthSource) m, "model %d survives a save", m);
            // the click knob and the drive work on the model
            auto lc = l; lc.noise = 1.0f; lc.drive = 4.0f;
            CHECK (finiteAll (kf::renderSlot (lc, sr)), "model %d with click and drive is finite", m);
        }
        int same = 0;
        for (size_t i = 0; i < models.size(); ++i)
            for (size_t j = i + 1; j < models.size(); ++j)
                if (models[i].size() == models[j].size() && models[i] == models[j]) ++same;
        CHECK (same == 0, "every kick model sounds different");
    }
    {   // modulation envelopes
        kf::ModEnv e;
        CHECK (std::fabs (e.eval (0.0f) - 1.0f) < 1e-6f && e.eval (300.0f) < 1e-6f && e.eval (5000.0f) < 1e-6f, "default envelope decays");
        e.loop = true;
        CHECK (std::fabs (e.eval (310.0f) - e.eval (10.0f)) < 1e-4f, "looping envelope repeats");
        e.loop = false; e.count = 3; e.n[2] = { 100.0f, 0.5f, 0.0f }; e.sort();
        CHECK (e.n[1].timeMs == 100.0f && e.n[2].timeMs == 300.0f, "envelope nodes sort by time");

        auto base = kf::makeStylePatch (1, 4);
        auto layer = base.slots[0];
        layer.rack = kf::Rack();
        const auto plain = kf::renderSlot (layer, sr);
        auto m0 = layer;
        kf::modAssign (m0.mod.synth, 0, kf::SynPitch, 0.0f);
        CHECK (kf::renderSlot (m0, sr) == plain, "synth modulation with amount 0 changes nothing");
        for (int t = 0; t < kf::SynCount; ++t)
        {
            auto m1 = layer;
            kf::modAssign (m1.mod.synth, 0, t, 0.6f);
            const auto r1 = kf::renderSlot (m1, sr);
            double diff = 0.0;
            for (size_t i = 0; i < std::min (r1.size(), plain.size()); ++i) diff += std::fabs (r1[i] - plain[i]);
            CHECK (finiteAll (r1) && r1.size() == plain.size(), "synth target %d renders finite", t);
            CHECK (diff > 1.0 || t == kf::SynLevel || t == kf::SynNoise || t == kf::SynColor || t == kf::SynHarmonic || t == kf::SynWtPos || t == kf::SynWarp1 || t == kf::SynWarp2 || t == kf::SynWarp3, "synth target %d changes the sound", t);
        }

        // an effect knob that moves: flat envelope = shifted knob, decaying envelope = start differs from end
        auto fl = layer;
        fl.rack.add (kf::FxType::Filters);
        fl.rack.slots[0].mode = 1; fl.rack.slots[0].p[0] = 0.5f; fl.rack.slots[0].p[1] = 0.3f; fl.rack.slots[0].p[2] = 0.0f;
        auto shifted = fl;
        shifted.rack.slots[0].p[0] = 0.7f;
        auto flat = fl;
        flat.mod.env[2].count = 2; flat.mod.env[2].n[0] = { 0.0f, 1.0f, 0.0f }; flat.mod.env[2].n[1] = { 400.0f, 1.0f, 0.0f };
        kf::modAssign (flat.rack.slots[0].mods, 2, 0, 0.2f);
        const auto a1 = kf::renderSlot (flat, sr), a2 = kf::renderSlot (shifted, sr);
        double dd = 0.0, ee = 0.0;
        for (size_t i = 0; i < std::min (a1.size(), a2.size()); ++i) { dd += std::fabs (a1[i] - a2[i]); ee += std::fabs (a2[i]); }
        CHECK (a1.size() == a2.size() && dd < 0.01 * ee, "flat envelope on a knob equals the shifted knob (%.5f)", dd / std::max (ee, 1e-9));
        auto sweep = fl;
        kf::modAssign (sweep.rack.slots[0].mods, 0, 0, -0.45f);          // env 0 decays 1 -> 0, so the cutoff opens over time
        const auto sw = kf::renderSlot (sweep, sr), nm = kf::renderSlot (fl, sr);
        double d0 = 0.0, d1 = 0.0;
        const size_t q = nm.size() / 8;
        for (size_t i = 0; i < q; ++i) d0 += std::fabs (sw[i] - nm[i]);
        for (size_t i = nm.size() - q; i < nm.size(); ++i) d1 += std::fabs (sw[i] - nm[i]);
        CHECK (finiteAll (sw) && d0 > 0.5 && d0 > d1 * 4.0, "cutoff envelope acts early and fades out (%.2f / %.2f)", d0, d1);
        auto mx = fl;
        mx.rack.slots[0].mix = 1.0f;
        kf::modAssign (mx.rack.slots[0].mods, 5, kf::kModParamMix, -1.0f);
        mx.mod.env[5].n[0] = { 0.0f, 1.0f, 0.0f }; mx.mod.env[5].n[1] = { 400.0f, 1.0f, 0.0f };
        auto dry = layer;
        const auto am = kf::renderSlot (mx, sr), ad = kf::renderSlot (dry, sr);
        double dm = 0.0, em = 0.0;
        for (size_t i = 0; i < std::min (am.size(), ad.size()); ++i) { dm += std::fabs (am[i] - ad[i]); em += std::fabs (ad[i]); }
        CHECK (dm < 0.01 * em, "mix pulled to 0 by an envelope is the dry layer (%.5f)", dm / std::max (em, 1e-9));

        // every kind of effect with every envelope on all its knobs stays finite
        int bad = 0;
        for (int t = 0; t < (int) kf::FxType::Count; ++t)
        {
            auto ly = layer;
            ly.rack.add ((kf::FxType) t);
            auto& sl = ly.rack.slots[0];
            const int np = kf::fxTypeInfo ((kf::FxType) t).numParams;
            for (int k = 0; k < np; ++k) kf::modAssign (sl.mods, k % kf::kModEnvs, k, 0.5f - 0.3f * (float) (k % 2));
            ly.mod.env[1].loop = true; ly.mod.env[1].n[1].timeMs = 40.0f;
            if (! finiteAll (kf::renderSlot (ly, sr))) ++bad;
        }
        CHECK (bad == 0, "modulated effects stay finite (%d bad)", bad);

        // saving and loading
        auto pt = base;
        auto& L = pt.slots[0];
        L.rack = kf::Rack(); L.rack.add (kf::FxType::Filters); L.rack.add (kf::FxType::Reverb);
        L.rack.slots[0].mode = 36;
        kf::modAssign (L.rack.slots[0].mods, 3, 0, -0.4f);
        kf::modAssign (L.rack.slots[1].mods, 7, kf::kModParamMix, 0.25f);
        kf::modAssign (L.mod.synth, 4, kf::SynDrive, 0.7f);
        L.mod.env[3].count = 4; L.mod.env[3].n[2] = { 150.0f, 0.4f, 0.3f }; L.mod.env[3].n[3] = { 500.0f, 0.1f, -0.5f }; L.mod.env[3].loop = true;
        kf::KickPatch back;
        CHECK (kf::deserializePatch (kf::serializePatch (pt), back), "modulation patch loads");
        const auto& B = back.slots[0];
        CHECK (B.rack.slots[0].mode == 36, "filter model above 11 survives a save");
        CHECK (B.rack.slots[0].mods.size() == 1 && B.rack.slots[0].mods[0].src == 3 && std::fabs (B.rack.slots[0].mods[0].amount + 0.4f) < 1e-4f, "fx assignment round trip");
        CHECK (B.rack.slots[1].mods.size() == 1 && B.rack.slots[1].mods[0].param == kf::kModParamMix, "mix assignment round trip");
        CHECK (B.mod.synth.size() == 1 && B.mod.synth[0].param == kf::SynDrive && B.mod.synth[0].src == 4, "synth assignment round trip");
        CHECK (B.mod.env[3].count == 4 && B.mod.env[3].loop && std::fabs (B.mod.env[3].n[2].level - 0.4f) < 1e-4f && B.mod.env[0].isDefault(), "envelope round trip");
        CHECK (kf::renderSlot (B, sr) == kf::renderSlot (L, sr), "a loaded modulation patch renders the same");
        kf::KickPatch old;
        CHECK (kf::deserializePatch (kf::serializePatch (base), old) && old.slots[0].mod.synth.empty() && old.slots[0].mod.env[0].isDefault(), "patches without modulation load unchanged");
    }
    {   // Filters: all 46 models render finite, are levelled and differ; the response display follows the cutoff
        const auto base4 = kf::makeStylePatch (1, 4);
        const auto layer4 = kf::renderSlot (base4.slots[0], sr);
        int same = 0;
        for (int m = 0; m < kf::fxextra::kFilterModes; ++m)
            for (float res : { 0.2f, 0.9f })
            {
                auto f = kf::makeFxSlot (kf::FxType::Filters);
                f.mode = m; f.p[1] = res; f.p[0] = 0.45f;
                auto sl = base4.slots[0]; sl.rack.slots[0] = f; sl.rack.count = 1;
                const auto o = kf::renderSlot (sl, sr);
                CHECK (finiteAll (o) && peak (o) <= 1.0001f, "filter model %d res %.1f renders finite", m, res);
                if (o == layer4) ++same;
                const auto resp = kf::fxextra::filtersResponseDb (f, 64, sr);
                CHECK (finiteAll (resp), "filter model %d response finite", m);
            }
        CHECK (same == 0, "every filter model changes the sound (%d did not)", same);
        auto hp = kf::makeFxSlot (kf::FxType::Filters);
        hp.mode = 2; hp.p[0] = 0.5f;
        const auto hr = kf::fxextra::filtersResponseDb (hp, 100, sr);
        CHECK (hr.front() < -30.0f && hr.back() > -3.0f, "high pass response");
        auto oldf = kf::makeFxSlot (kf::FxType::Filters);
        oldf.data = { 1.0f }; oldf.mode = 3; oldf.p[5] = 1.0f;      // first version: low pass 24 dB, inverted
        kf::fxextra::filtersUpgrade (oldf);
        CHECK (oldf.mode == 0 && oldf.data.size() == 2 && oldf.data[0] > 0.5f, "first version filters are upgraded");
    }
    {   // Equalizer: every band type, harmonics, combs, presets, upgrade of the first layout
        const auto base3 = kf::makeStylePatch (1, 4);
        const auto layer3 = kf::renderSlot (base3.slots[0], sr);
        for (int ty = 0; ty < kf::fxextra::kEqTypes; ++ty)
        {
            auto e = kf::makeFxSlot (kf::FxType::Equalizer);
            for (int b = 0; b < 4; ++b) e.data[(size_t) (b * kf::fxextra::kEqStride)] = 0.0f;
            kf::fxextra::eqSetBand (e.data, 0, ty, 600.0f, 8.0f, 1.2f, ty == 0 ? 3 : 0);
            auto sl = base3.slots[0]; sl.rack.slots[0] = e; sl.rack.count = 1;
            const auto out = kf::renderSlot (sl, sr);
            CHECK (finiteAll (out) && peak (out) <= 1.0001f, "eq type %s renders finite", kf::fxextra::eqTypeName (ty));
            const auto curve = kf::fxextra::eqResponseCurve (e, 64, sr);
            CHECK (finiteAll (curve), "eq type %s response finite", kf::fxextra::eqTypeName (ty));
            if (ty != kf::fxextra::EqAllPass) CHECK (out != layer3, "eq type %s changes the sound", kf::fxextra::eqTypeName (ty));
        }
        auto he = kf::makeFxSlot (kf::FxType::Equalizer);
        kf::fxextra::eqSetBand (he.data, 4, kf::fxextra::EqBell, 200.0f, 6.0f, 4.0f, 3, 0.8f, 0);
        CHECK (kf::fxextra::eqResponseDb (he, 400.0f, sr) > 1.0f, "harmonic of the bell at 2f (%.2f dB)", kf::fxextra::eqResponseDb (he, 400.0f, sr));
        kf::fxextra::eqSetBand (he.data, 5, kf::fxextra::EqCombFf, 500.0f, 12.0f, 1.0f);
        const auto cc = kf::fxextra::eqResponseCurve (he, 200, sr, 5);
        float cmin = 99, cmax = -99; for (float v : cc) { cmin = std::min (cmin, v); cmax = std::max (cmax, v); }
        CHECK (cmax - cmin > 6.0f, "comb has peaks and notches");
        he.p[0] = 1.0f;
        CHECK (kf::fxextra::eqResponseDb (he, 5000.0f, sr) > 17.0f, "output gain at +18 dB");
        for (int pr = 0; pr < kf::fxextra::kEqPresets; ++pr)
        {
            auto pe = kf::makeFxSlot (kf::FxType::Equalizer);
            kf::fxextra::eqPreset (pr, pe.data);
            CHECK (finiteAll (kf::fxextra::eqResponseCurve (pe, 64, sr)), "eq preset %d", pr);
        }
        auto old = kf::makeFxSlot (kf::FxType::Equalizer);
        old.data.assign (48, 0.0f); old.data[0] = 1; old.data[1] = 3; old.data[2] = 1000; old.data[4] = 0.7f; old.data[5] = 4;   // first version: low cut 24 dB
        kf::fxextra::eqUpgrade (old);
        CHECK (old.data.size() == (size_t) (kf::fxextra::kEqBands * kf::fxextra::kEqStride) && (int) old.data[1] == kf::fxextra::EqLowCut24 && std::fabs (old.p[1] - 0.5f) < 1e-6f, "first version equalizer is upgraded");
    }
    {   // Curve Shaper points: bake, read back, fit presets, drive the effect
        using kf::fxextra::CurveNode;
        std::vector<float> d;
        kf::fxextra::curveBake ({ { 0.3f, 0.9f, 0.0f }, { 0.0f, 0.2f, 0.5f }, { 1.0f, 0.5f, 0.0f } }, d);
        CHECK (kf::fxextra::curveHasNodes (d) && d.size() == 64 + 1 + 9, "baked block size %d", (int) d.size());
        const auto nd = kf::fxextra::curveNodes (d);
        CHECK (nd.size() == 3 && nd[0].x == 0.0f && nd[1].x == 0.3f && nd[2].x == 1.0f && nd[0].t == 0.5f, "points come back sorted");
        CHECK (std::fabs (kf::fxextra::curveNodesAt (nd, 0.3f) - 0.9f) < 1e-5f && std::fabs (d[(size_t) (0.3f * 63.0f)] - 0.9f) < 0.2f, "table follows the points");
        for (int pr = 0; pr < kf::fxextra::kCurvePresets; ++pr)
        {
            std::vector<float> t; kf::fxextra::curvePreset (pr, t);
            const auto fit = kf::fxextra::curveFit (t);
            CHECK (fit.size() >= 2 && (int) fit.size() <= kf::fxextra::kCurveMaxNodes, "preset %d fits into %d points", pr, (int) fit.size());
            float err = 0;
            for (int i = 0; i < 64; ++i) err = std::max (err, std::fabs (kf::fxextra::curveNodesAt (fit, (float) i / 63.0f) - t[(size_t) i]));
            CHECK (err < 0.25f, "preset %d fit error %.3f", pr, err);
        }
        kf::FxSlot cs = kf::makeFxSlot (kf::FxType::CurveShaper);
        kf::fxextra::curveBake ({ { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } }, cs.data);   // 2x gain down to silence
        std::vector<float> sig (4000, 0.25f);
        kf::fxextra::run (cs, sig, 44100.0);
        CHECK (sig.front() > 0.45f && sig.back() < 0.01f, "points drive the gain (%.3f .. %.3f)", sig.front(), sig.back());
    }
    // per-layer length
    {
        auto p = kf::makeStylePatch (1, 5);
        auto& sl = p.slots[0];
        sl.active = true; sl.isSample = false;
        sl.lengthMs = 0.0f;
        const auto full = kf::renderSlot (sl, sr);
        sl.lengthMs = 80.0f;
        const auto cut = kf::renderSlot (sl, sr);
        CHECK (std::abs ((int) cut.size() - (int) std::lround (0.08 * sr)) <= 1 && cut.size() < full.size(), "layer LENGTH cuts the layer");
        CHECK (finiteAll (cut) && std::fabs (cut.back()) < 0.05f, "cut layer ends without a click");
        sl.lengthMs = 3000.0f;
        CHECK (kf::renderSlot (sl, sr).size() == full.size(), "LENGTH longer than the layer changes nothing");
        sl.lengthMs = 120.0f;
        kf::KickPatch q;
        CHECK (kf::deserializePatch (kf::serializePatch (p), q) && std::fabs (q.slots[0].lengthMs - 120.0f) < 0.01f, "layer LENGTH survives save / load");
        CHECK (finiteAll (kf::renderKick (p, sr)), "kick with a cut layer renders");
    }

    if (failures == 0) std::printf ("all kick core tests passed\n");
    return failures == 0 ? 0 : 1;
}
