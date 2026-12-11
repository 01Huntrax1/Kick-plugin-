#include "KickCore.h"
#include "KickFxExtra.h"
#include "KickWt.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <sstream>

namespace kf
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kMaxLayerSeconds = 4.0f;

inline float db2lin (float db) { return std::pow (10.0f, db / 20.0f); }
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float fadeShape (FadeCurve c, float u) // u: 0..1 rising
{
    u = clampf (u, 0.0f, 1.0f);
    switch (c)
    {
        case FadeCurve::Curve:  return u * u;
        case FadeCurve::SCurve: return u * u * (3.0f - 2.0f * u);
        case FadeCurve::Fast:   return 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
        case FadeCurve::Slow:   return u * u * u;
        default:                return u;
    }
}

// ------------------------------------------------------------- biquad ------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void set (int type, double sr, double freq, double gainDb, double q)
    {
        freq = std::min (std::max (freq, 10.0), sr * 0.49);
        q = std::max (q, 0.1);
        const double w0 = 2.0 * kPi * freq / sr, cw = std::cos (w0), sw = std::sin (w0);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double alpha = sw / (2.0 * q);
        double B0, B1, B2, A0, A1, A2;
        switch (type)
        {
            case EqBand::LowShelf:
            {
                const double sq = 2.0 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + sq);
                B1 = 2 * A * ((A - 1) - (A + 1) * cw);
                B2 = A * ((A + 1) - (A - 1) * cw - sq);
                A0 = (A + 1) + (A - 1) * cw + sq;
                A1 = -2 * ((A - 1) + (A + 1) * cw);
                A2 = (A + 1) + (A - 1) * cw - sq;
                break;
            }
            case EqBand::HighShelf:
            {
                const double sq = 2.0 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + sq);
                B1 = -2 * A * ((A - 1) + (A + 1) * cw);
                B2 = A * ((A + 1) + (A - 1) * cw - sq);
                A0 = (A + 1) - (A - 1) * cw + sq;
                A1 = 2 * ((A - 1) - (A + 1) * cw);
                A2 = (A + 1) - (A - 1) * cw - sq;
                break;
            }
            case EqBand::LowCut:
                B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2;
                A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha;
                break;
            case EqBand::HighCut:
                B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = (1 - cw) / 2;
                A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha;
                break;
            case EqBand::Notch:
                B0 = 1; B1 = -2 * cw; B2 = 1;
                A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha;
                break;
            default: // Bell
                B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A;
                A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A;
                break;
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }

    inline float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

// ------------------------------------------------------------- styles ------
struct R { float lo, hi; float pick (Rng& r) const { return r.range (lo, hi); } };

struct RoleSpec
{
    R f0, f1, sweep, atk, dec, drv, noise, color, harm, vol;
};

struct StyleSpec
{
    const char* name;
    float bpm;
    RoleSpec punch, crunch, rumble, transient, tail;
    bool hasTail;
    float extraCrunchP, extraRumbleP;
    DistMode dist;
    R distDrive, boost;
};

const StyleSpec kStyles[] =
{
    { "Climax", 150,
      { {170,230},{48,54},{28,48},{.5f,1.2f},{85,130},{1.5f,3},{0,.03f},{.2f,.4f},{0,.1f},{0,0} },
      { {350,550},{110,150},{14,26},{.4f,.9f},{55,95},{3,7},{.05f,.15f},{.3f,.6f},{.2f,.4f},{-10,-7} },
      { {70,88},{48,54},{60,100},{6,18},{160,250},{1.4f,2.6f},{0,0},{.2f,.3f},{0,.1f},{-5,-2} },
      { {2500,4200},{900,1500},{2,4},{.05f,.15f},{4,8},{1,1},{.4f,.7f},{.6f,.9f},{0,0},{-14,-10} },
      {}, false, 0.25f, 0.25f, DistMode::Soft, {4,10}, {0,2} },

    { "Rawstyle", 150,
      { {220,320},{52,60},{18,35},{.4f,1},{70,110},{3,6},{0,.05f},{.3f,.5f},{.1f,.3f},{0,0} },
      { {450,750},{150,230},{9,20},{.3f,.8f},{60,115},{7,14},{.1f,.3f},{.4f,.8f},{.3f,.6f},{-9,-5} },
      { {80,100},{50,58},{50,90},{10,28},{180,300},{2,4},{0,0},{.2f,.3f},{.05f,.2f},{-5,-1} },
      { {3000,5000},{1000,1800},{1.5f,3.5f},{.05f,.1f},{3,7},{1,1},{.5f,.8f},{.7f,1},{0,0},{-13,-8} },
      {}, false, 0.4f, 0.2f, DistMode::Hard, {8,16}, {0,3} },

    { "Reverse Bass", 150,
      { {180,250},{50,58},{20,40},{.5f,1.2f},{45,75},{2,4},{0,.03f},{.2f,.4f},{0,.1f},{-2,0} },
      { {350,600},{110,170},{12,24},{.4f,.9f},{50,90},{4,9},{.05f,.2f},{.3f,.6f},{.2f,.4f},{-12,-8} },
      { {58,72},{44,52},{20,50},{40,110},{200,320},{1.3f,2.4f},{0,0},{.2f,.3f},{0,.05f},{-2,2} },
      { {2500,4500},{900,1600},{2,4},{.05f,.15f},{4,8},{1,1},{.4f,.7f},{.6f,.9f},{0,0},{-15,-11} },
      {}, false, 0.2f, 0.3f, DistMode::Soft, {5,12}, {1,4} },

    { "Zaag", 152,
      { {200,280},{54,64},{20,38},{.4f,1},{70,115},{2.5f,5},{0,.04f},{.3f,.5f},{.1f,.3f},{0,0} },
      { {500,900},{160,260},{12,28},{.3f,.8f},{90,170},{8,16},{.15f,.4f},{.4f,.8f},{.4f,.8f},{-8,-4} },
      { {75,95},{52,62},{40,80},{8,24},{160,280},{2,3.5f},{0,0},{.2f,.3f},{.1f,.2f},{-6,-2} },
      { {3000,5000},{1100,1900},{1.5f,3},{.05f,.1f},{3,6},{1,1},{.5f,.8f},{.7f,1},{0,0},{-13,-9} },
      {}, false, 0.5f, 0.2f, DistMode::Fold, {8,18}, {0,3} },

    { "Uptempo", 190,
      { {240,340},{60,72},{12,26},{.3f,.8f},{45,72},{3,7},{0,.05f},{.3f,.5f},{.1f,.3f},{0,0} },
      { {500,900},{170,260},{8,18},{.3f,.7f},{40,75},{8,15},{.1f,.3f},{.4f,.8f},{.3f,.6f},{-9,-5} },
      { {85,105},{58,68},{30,60},{6,16},{100,170},{2,4},{0,0},{.2f,.3f},{0,.1f},{-6,-3} },
      { {3200,5200},{1200,2000},{1.2f,3},{.05f,.1f},{2.5f,5},{1,1},{.5f,.8f},{.7f,1},{0,0},{-12,-8} },
      {}, false, 0.35f, 0.15f, DistMode::Hard, {8,18}, {0,2} },

    { "Gabber", 180,
      { {260,400},{55,68},{12,25},{.3f,.8f},{100,170},{5,10},{0,.05f},{.3f,.5f},{.2f,.4f},{0,0} },
      { {400,800},{130,200},{8,18},{.3f,.8f},{80,140},{8,16},{.1f,.3f},{.4f,.8f},{.3f,.6f},{-8,-4} },
      { {80,100},{50,60},{30,60},{4,12},{80,140},{2,4},{0,0},{.2f,.3f},{0,.1f},{-9,-5} },
      { {2500,4500},{900,1600},{1.5f,3.5f},{.05f,.1f},{3,6},{1,1},{.4f,.7f},{.6f,.9f},{0,0},{-14,-10} },
      { {90,140},{50,60},{30,60},{2,8},{250,420},{3,8},{0,0},{.2f,.3f},{0,.1f},{-5,-2} },
      true, 0.4f, 0.0f, DistMode::Hard, {14,26}, {0,2} },

    { "Psy", 145,
      { {150,210},{45,52},{30,55},{.5f,1.5f},{60,100},{1.2f,2.5f},{0,.02f},{.2f,.4f},{0,.05f},{0,0} },
      { {300,500},{90,130},{14,28},{.4f,1},{35,65},{2,5},{.03f,.1f},{.3f,.5f},{.1f,.3f},{-14,-10} },
      { {55,70},{44,50},{40,90},{8,25},{80,160},{1.2f,2},{0,0},{.2f,.3f},{0,.05f},{-7,-3} },
      { {3500,6000},{1500,2600},{1.5f,3},{.05f,.1f},{3,7},{1,1},{.5f,.9f},{.7f,1},{0,0},{-12,-8} },
      {}, false, 0.2f, 0.2f, DistMode::Soft, {2,8}, {1,4} },

    { "Techno", 135,
      { {130,190},{42,52},{35,70},{.5f,2},{110,200},{1.2f,3},{0,.02f},{.2f,.4f},{0,.05f},{0,0} },
      { {250,450},{80,120},{15,35},{.5f,1.5f},{40,80},{2,5},{.03f,.1f},{.3f,.5f},{.05f,.2f},{-16,-11} },
      { {50,62},{40,48},{40,90},{10,35},{150,300},{1.2f,2},{0,0},{.2f,.3f},{0,.05f},{-8,-3} },
      { {2500,4500},{900,1500},{2,4},{.05f,.15f},{3,8},{1,1},{.3f,.6f},{.5f,.8f},{0,0},{-16,-11} },
      {}, false, 0.15f, 0.2f, DistMode::Soft, {1,6}, {0,3} },

    { "Metal", 170,
      { {200,300},{55,68},{15,30},{.3f,.8f},{50,90},{3,7},{0,.05f},{.3f,.5f},{.1f,.3f},{0,0} },
      { {800,1500},{200,350},{6,16},{.3f,.8f},{50,100},{8,16},{.4f,.6f},{.6f,.9f},{.3f,.6f},{-8,-4} },
      { {80,100},{52,62},{30,60},{6,18},{100,200},{2,4},{0,0},{.2f,.3f},{0,.1f},{-7,-3} },
      { {3500,6000},{1500,2600},{1,2.5f},{.05f,.1f},{3,6},{1,1},{.7f,.95f},{.8f,1},{0,0},{-11,-7} },
      {}, false, 0.5f, 0.15f, DistMode::Hard, {10,20}, {0,2} },
};
constexpr int kNumStyles = (int) (sizeof (kStyles) / sizeof (kStyles[0]));

const RoleSpec& specFor (const StyleSpec& st, Role r)
{
    switch (r)
    {
        case Role::Crunch:    return st.crunch;
        case Role::Rumble:    return st.rumble;
        case Role::Transient: return st.transient;
        case Role::Tail:      return st.hasTail ? st.tail : st.rumble;
        default:              return st.punch;
    }
}

void rollSlotFromSpec (SlotParams& s, Role role, const RoleSpec& sp, Rng& rng, bool keepVolume)
{
    const float keepVol = s.volumeDb;
    const bool keepLock = s.lock, keepMute = s.mute, keepSolo = s.solo;
    const SlotParams old = s;

    s = SlotParams();
    s.rack = old.rack;                                   // the layer's effects are the user's, a roll keeps them
    s.ampMseg = old.ampMseg; s.pitchMseg = old.pitchMseg;
    s.mod = old.mod;
    s.sampleName = old.sampleName; s.sample = old.sample;
    s.wtName = old.wtName; s.wt = old.wt; s.wtFrameSize = old.wtFrameSize;
    s.sampleStart = old.sampleStart; s.sampleEnd = old.sampleEnd;
    s.active = true;
    s.role = role;
    s.seed = (uint32_t) (rng.next() & 0xFFFFFFFFu);
    s.f0 = sp.f0.pick (rng);
    s.f1 = sp.f1.pick (rng);
    if (s.f0 < s.f1) std::swap (s.f0, s.f1);
    s.sweepMs = sp.sweep.pick (rng);
    s.attackMs = sp.atk.pick (rng);
    s.decayMs = sp.dec.pick (rng);
    s.drive = sp.drv.pick (rng);
    s.noise = sp.noise.pick (rng);
    s.noiseColor = sp.color.pick (rng);
    s.harmonic = sp.harm.pick (rng);
    s.startPhase = rng.range (0.0f, 1.0f) < 0.5f ? 0.25f : rng.range (0.0f, 0.5f);
    s.volumeDb = keepVolume ? keepVol : sp.vol.pick (rng);
    s.lock = keepLock; s.mute = keepMute; s.solo = keepSolo;
}

void rollFxForStyle (FxParams& fx, const StyleSpec& st, Rng& rng)
{
    const bool keepLock = fx.lock;
    fx = FxParams();
    fx.lock = keepLock;
    fx.distOn = true;
    fx.distMode = st.dist;
    fx.distDriveDb = st.distDrive.pick (rng);
    fx.distMix = rng.range (0.7f, 1.0f);

    fx.eq[0].freq = rng.range (24.0f, 32.0f);
    fx.eq[1].on = true; fx.eq[1].freq = rng.range (90.0f, 160.0f); fx.eq[1].gainDb = rng.range (-1.5f, 3.0f);
    fx.eq[2].on = rng.chance (0.5f); fx.eq[2].freq = rng.range (500.0f, 2200.0f);
    fx.eq[2].gainDb = rng.range (-4.0f, 3.0f); fx.eq[2].q = rng.range (0.6f, 1.6f);
    fx.eq[3].on = rng.chance (0.4f); fx.eq[3].freq = rng.range (4000.0f, 9000.0f); fx.eq[3].gainDb = rng.range (-3.0f, 3.0f);

    fx.transOn = rng.chance (0.5f);
    fx.transAmount = rng.range (-0.2f, 0.7f);
    fx.shaperOn = false;
    fx.shaperAmount = 0.0f;
    fx.finalOn = true;
    fx.bassBoostDb = st.boost.pick (rng);
    fx.clipCeilingDb = -0.3f;
    fx.clipDriveDb = rng.range (0.0f, 4.0f);
}

const StyleSpec& styleSpecAt (int i)
{
    return kStyles[std::min (std::max (i, 0), kNumStyles - 1)];
}

bool isFreeBuild (int styleIndex) { return styleIndex >= kNumStyles; }

} // namespace

// ------------------------------------------------------------ names --------
const char* roleName (Role r)
{
    static const char* n[] = { "Punch", "Crunch", "Rumble", "Transient", "Tail" };
    const int i = (int) r;
    return (i >= 0 && i < 5) ? n[i] : "?";
}

const char* fadeCurveName (FadeCurve c)
{
    static const char* n[] = { "Linear", "Curve", "S-Curve", "Fast", "Slow" };
    const int i = (int) c;
    return (i >= 0 && i < 5) ? n[i] : "?";
}

const char* distModeName (DistMode m)
{
    static const char* n[] = { "Soft clip", "Hard clip", "Wavefold", "Rectify", "Asymmetric", "Crush" };
    const int i = (int) m;
    return (i >= 0 && i < 6) ? n[i] : "?";
}

int styleCount() { return kNumStyles + 1; }
int freeBuildIndex() { return kNumStyles; }
const char* styleName (int index)
{
    if (index == kNumStyles) return "Free Build";
    return styleSpecAt (index).name;
}

// ---------------------------------------------------------- randomiser -----
void randomizeFx (KickPatch& patch, uint32_t seed, float amount)
{
    if (patch.fx.lock) return;
    Rng rng (seed ^ 0xA5A5F00Du);
    FxParams& fx = patch.fx;
    amount = clampf (amount, 0.0f, 1.0f);

    fx.distOn = true;
    fx.distMode = (DistMode) rng.irange (0, (int) DistMode::Count - 1);
    fx.distDriveDb = rng.range (3.0f, 8.0f + 26.0f * amount);
    fx.distMix = rng.range (0.6f, 1.0f);
    fx.eq[1].on = true;
    fx.eq[1].freq = rng.range (80.0f, 180.0f);
    fx.eq[1].gainDb = rng.range (-2.0f, 4.0f) * (0.5f + amount);
    fx.eq[2].on = rng.chance (0.6f);
    fx.eq[2].freq = rng.range (400.0f, 2500.0f);
    fx.eq[2].gainDb = rng.range (-5.0f, 4.0f) * (0.5f + amount);
    fx.transOn = rng.chance (0.6f);
    fx.transAmount = rng.range (-0.3f, 0.8f);
    fx.bassBoostDb = rng.range (0.0f, 4.0f);
}

// A synth reset keeps what belongs to the layer's sample source (so Synth <-> Sample switching loses nothing).
static void resetSynthSlot (SlotParams& s)
{
    const SlotParams keep = s;
    s = SlotParams();
    s.mute = keep.mute; s.solo = keep.solo;
    s.sampleName = keep.sampleName; s.sample = keep.sample;
    s.wtName = keep.wtName; s.wt = keep.wt; s.wtFrameSize = keep.wtFrameSize;
    s.sampleStart = keep.sampleStart; s.sampleEnd = keep.sampleEnd;
    s.rack = keep.rack;
    s.ampMseg = keep.ampMseg; s.pitchMseg = keep.pitchMseg;
    s.mod = keep.mod;
}

void randomize (KickPatch& patch, uint32_t seed, float chaos)
{
    Rng rng (seed);
    chaos = clampf (chaos, 0.0f, 1.0f);
    patch.rollSeed = seed;

    if (isFreeBuild (patch.styleIndex))
    {
        for (int i = 0; i < kMaxSlots; ++i)
        {
            SlotParams& s = patch.slots[(size_t) i];
            if (s.lock || s.isSample) continue;
            const bool on = (i < 3) || rng.chance (i < 6 ? 0.7f : 0.25f);
            if (!on) { resetSynthSlot (s); continue; }
            const Role role = i == 0 ? Role::Punch : (Role) rng.irange (0, (int) Role::Count - 1);
            const StyleSpec& st = kStyles[rng.irange (0, kNumStyles - 1)];
            rollSlotFromSpec (s, role, specFor (st, role), rng, false);
        }
        if (!patch.fx.lock)
            rollFxForStyle (patch.fx, kStyles[rng.irange (0, kNumStyles - 1)], rng);
    }
    else
    {
        const StyleSpec& st = styleSpecAt (patch.styleIndex);
        auto layout = [&] (int i, Role role, float probability)
        {
            SlotParams& s = patch.slots[(size_t) i];
            if (s.lock || s.isSample) return;
            if (!rng.chance (probability))
            {
                resetSynthSlot (s);
                return;
            }
            rollSlotFromSpec (s, role, specFor (st, role), rng, false);
        };
        layout (0, Role::Punch, 1.0f);
        layout (1, Role::Crunch, 1.0f);
        layout (2, Role::Rumble, 1.0f);
        layout (3, Role::Transient, 1.0f);
        layout (4, Role::Crunch, st.extraCrunchP);
        if (st.hasTail) layout (5, Role::Tail, 1.0f);
        else            layout (5, Role::Rumble, st.extraRumbleP);

        // the second crunch / rumble sit a little lower than the first one
        if (patch.slots[4].active && !patch.slots[4].lock) patch.slots[4].volumeDb -= 3.0f;
        if (patch.slots[5].active && !patch.slots[5].lock && !st.hasTail) patch.slots[5].volumeDb -= 3.0f;

        for (int i = 6; i < kMaxSlots; ++i)
        {
            SlotParams& s = patch.slots[(size_t) i];
            if (!s.lock && !s.isSample) { resetSynthSlot (s); }
        }
        if (!patch.fx.lock)
            rollFxForStyle (patch.fx, st, rng);
    }

    // CHAOS: extra variations that only touch what CHAOS controls.
    if (chaos > 0.0f)
    {
        for (auto& s : patch.slots)
        {
            if (!s.active || s.lock) continue;
            if (rng.chance (chaos)) s.pitchSemis = rng.bipolar() * 3.0f;
            if (rng.chance (chaos)) s.stretch = std::pow (2.0f, rng.bipolar() * 0.6f);
        }
        if (rng.chance (chaos))
            randomizeFx (patch, (uint32_t) rng.next(), chaos);
    }
}

void randomizeSlot (KickPatch& patch, int slot, uint32_t seed)
{
    if (slot < 0 || slot >= kMaxSlots) return;
    SlotParams& s = patch.slots[(size_t) slot];
    if (s.lock || s.isSample) return;
    Rng rng (seed);
    const Role role = s.active ? s.role : (slot == 0 ? Role::Punch : Role::Crunch);
    const StyleSpec& st = isFreeBuild (patch.styleIndex) ? kStyles[rng.irange (0, kNumStyles - 1)]
                                                         : styleSpecAt (patch.styleIndex);
    rollSlotFromSpec (s, role, specFor (st, role), rng, s.active);
}

KickPatch makeStylePatch (int styleIndex, uint32_t seed)
{
    KickPatch p;
    p.styleIndex = std::min (std::max (styleIndex, 0), kNumStyles);
    p.bpm = isFreeBuild (p.styleIndex) ? 150.0f : styleSpecAt (p.styleIndex).bpm;
    randomize (p, seed, 0.0f);
    return p;
}

// ------------------------------------------------------------ synthesis ----
const char* synthSourceName (SynthSource m)
{
    static const char* names[kNumSynthSources] = { "Classic", "Wavetable", "808 Kick", "909 Kick", "707 Kick", "606 Kick", "Punch Kick",
                                                   "Hardstyle Kick", "Trap Sub", "Acoustic Kick", "Gabber Kick" };
    const int i = (int) m;
    return i >= 0 && i < kNumSynthSources ? names[i] : "";
}

void applySourceDefaults (SlotParams& s, SynthSource m)
{
    struct D { float f0, f1, sweep, atk, dec, drive, noise, color, harm; };
    static const D d[kNumSynthSources] = {
        { 220.0f, 50.0f, 40.0f, 1.0f, 200.0f, 1.0f, 0.0f, 0.5f, 0.0f },        // Classic (unchanged below)
        { 200.0f, 55.0f, 40.0f, 0.5f, 240.0f, 1.0f, 0.0f, 0.5f, 0.0f },        // Wavetable
        { 140.0f, 48.0f, 22.0f, 0.8f, 420.0f, 1.6f, 0.25f, 0.35f, 0.15f },     // 808
        { 180.0f, 52.0f, 9.0f, 0.3f, 180.0f, 2.2f, 0.5f, 0.7f, 0.3f },         // 909
        { 210.0f, 70.0f, 7.0f, 0.3f, 110.0f, 1.5f, 0.4f, 0.8f, 0.5f },         // 707
        { 230.0f, 85.0f, 5.0f, 0.2f, 70.0f, 1.2f, 0.55f, 0.9f, 0.1f },         // 606
        { 260.0f, 55.0f, 28.0f, 0.5f, 230.0f, 2.5f, 0.3f, 0.5f, 0.35f },       // Punch
        { 480.0f, 52.0f, 55.0f, 0.5f, 320.0f, 9.0f, 0.2f, 0.4f, 0.5f },        // Hardstyle
        { 75.0f, 45.0f, 60.0f, 4.0f, 900.0f, 1.8f, 0.1f, 0.3f, 0.2f },         // Trap sub
        { 110.0f, 70.0f, 30.0f, 0.6f, 260.0f, 1.0f, 0.5f, 0.55f, 0.6f },       // Acoustic
        { 300.0f, 60.0f, 35.0f, 0.4f, 280.0f, 11.0f, 0.25f, 0.5f, 0.7f } };    // Gabber
    s.source = m;
    if (m == SynthSource::Classic) return;
    const D& x = d[(int) m];
    s.f0 = x.f0; s.f1 = x.f1; s.sweepMs = x.sweep; s.attackMs = x.atk; s.decayMs = x.dec;
    s.drive = x.drive; s.noise = x.noise; s.noiseColor = x.color; s.harmonic = x.harm;
    s.startPhase = 0.25f;
}

namespace
{
std::vector<float> sampleSlot (const SlotParams& s, double sr);
std::vector<float> synthSlot (const SlotParams& s, double sr)
{
    const float ratio = std::pow (2.0f, s.pitchSemis / 12.0f);
    const float stretch = clampf (s.stretch, 0.25f, 8.0f);
    const double tcSweep = std::max (0.0005, (double) s.sweepMs * stretch / 1000.0);
    const double tcDecay = std::max (0.001, (double) s.decayMs * stretch / 1000.0);
    const double atk = std::max (0.00005, (double) s.attackMs / 1000.0);

    const double seconds = std::min ((double) kMaxLayerSeconds, std::max (0.02, tcDecay * 7.0 + atk));
    const int n = (int) (seconds * sr);
    std::vector<float> out ((size_t) n, 0.0f);

    Rng rng (s.seed);
    double phase = s.startPhase;
    float lp = 0.0f;
    const float color = clampf (s.noiseColor, 0.0f, 1.0f);
    const float a = 0.03f + 0.95f * color * color;
    const float nzNorm = 1.0f / std::sqrt (a / (2.0f - a));
    const float drive = std::max (1.0f, s.drive);
    const float driveNorm = drive > 1.001f ? 1.0f / std::tanh (drive) : 1.0f;
    const float noiseMix = clampf (s.noise, 0.0f, 1.0f);
    const float harm = clampf (s.harmonic, 0.0f, 1.0f);

    // modulation: the values that the envelopes move are looked up every 16 samples
    const bool modded = s.mod.enabled && ! s.mod.synth.empty();
    constexpr int kBlk = 16;
    float modSemis = 0.0f, modLevel = 1.0f;
    float curDrive = drive, curNoise = noiseMix, curHarm = harm, curA = a, curNorm = nzNorm, curDriveNorm = driveNorm;

    const bool isWt = s.source == SynthSource::Wavetable;
    const SynthSource model = isWt ? SynthSource::Classic : s.source;
    const bool classic = model == SynthSource::Classic;
    std::unique_ptr<WtOsc> wtOsc;
    float wtPos = clampf (s.wtPos, 0.0f, 1.0f), wtAmt[3] = { clampf (s.wtAmt[0], 0.0f, 1.0f), clampf (s.wtAmt[1], 0.0f, 1.0f), clampf (s.wtAmt[2], 0.0f, 1.0f) };
    float curPos = wtPos, curAmt[3] = { wtAmt[0], wtAmt[1], wtAmt[2] };
    if (isWt)
    {
        WtParams wp;
        wp.morph = std::min (std::max (s.wtMorph, 0), 2);
        wp.tone = s.wtTone; wp.uni = s.wtUni; wp.detune = s.wtDetune; wp.blend = s.wtBlend;
        for (int w = 0; w < 3; ++w) wp.mode[w] = std::min (std::max (s.wtMode[w], 0), kWtWarpModes - 1);
        wtOsc = std::make_unique<WtOsc> (wtPrepare (s.wt, s.wtFrameSize), wp, s.startPhase);
    }
    // click / beater length per model (the NOISE knob is the amount of that click for every model but Classic, where it is a noise tail)
    float clickTc = 0.004f;
    switch (model)
    {
        case SynthSource::K808:      clickTc = 0.006f; break;
        case SynthSource::K909:      clickTc = 0.0035f; break;
        case SynthSource::K707:      clickTc = 0.0045f; break;
        case SynthSource::K606:      clickTc = 0.0025f; break;
        case SynthSource::Hardstyle: clickTc = 0.003f; break;
        case SynthSource::Gabber:    clickTc = 0.004f; break;
        case SynthSource::Acoustic:  clickTc = 0.012f; break;
        case SynthSource::TrapSub:   clickTc = 0.008f; break;
        default: break;
    }
    // the membrane modes of the acoustic drum: frequency ratios and how fast they die away compared with the fundamental
    static const double kAcRatio[5] = { 1.0, 1.59, 2.14, 2.30, 2.65 };
    static const double kAcAmp[5]   = { 1.0, 0.55, 0.38, 0.28, 0.20 };
    double acPhase[5] = { s.startPhase, s.startPhase, s.startPhase, s.startPhase, s.startPhase };

    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        if (modded && i % kBlk == 0)
        {
            float add[SynCount] = {};
            const float ms = (float) ((t + 0.5 * kBlk / sr) * 1000.0);
            for (const auto& m : s.mod.synth)
                if (m.src >= 0 && m.src < kModEnvs && m.param >= 0 && m.param < SynCount) add[m.param] += m.amount * s.mod.env[(size_t) m.src].eval (ms);
            modSemis = add[SynPitch] * 24.0f;
            curDrive = std::max (1.0f, drive + add[SynDrive] * 12.0f);
            curDriveNorm = curDrive > 1.001f ? 1.0f / std::tanh (curDrive) : 1.0f;
            curNoise = clampf (noiseMix + add[SynNoise], 0.0f, 1.0f);
            curHarm = clampf (harm + add[SynHarmonic], 0.0f, 1.0f);
            const float col = clampf (color + add[SynColor], 0.0f, 1.0f);
            curA = 0.03f + 0.95f * col * col;
            curNorm = 1.0f / std::sqrt (curA / (2.0f - curA));
            modLevel = std::max (0.0f, 1.0f + add[SynLevel] * (add[SynLevel] > 0.0f ? 3.0f : 1.0f));
            curPos = clampf (wtPos + add[SynWtPos], 0.0f, 1.0f);
            for (int w = 0; w < 3; ++w) curAmt[w] = clampf (wtAmt[w] + add[SynWarp1 + w], 0.0f, 1.0f);
        }
        const double eDecay = std::exp (-t / tcDecay);
        double sweepShape = std::exp (-t / tcSweep);
        if (model == SynthSource::Punch) sweepShape = 0.6 * std::exp (-t / (0.25 * tcSweep)) + 0.4 * sweepShape;
        double f = ((double) s.f1 + ((double) s.f0 - (double) s.f1) * sweepShape) * ratio
                   * (modSemis != 0.0f ? (double) std::pow (2.0f, modSemis / 12.0f) : 1.0);
        if (model == SynthSource::K808) f *= 1.0 + 0.08 * eDecay * eDecay;                 // the pitch of the resonator follows its level
        else if (model == SynthSource::TrapSub) f *= 1.0 - 0.06 * (1.0 - eDecay);          // a slow bend down
        phase += f / sr;
        const double ph = 2.0 * kPi * phase;
        float x;
        switch (model)
        {
            case SynthSource::K808:
            {
                const float k = 1.0f + 2.5f * curHarm;
                x = std::tanh (k * (float) std::sin (ph)) / std::tanh (k);
                break;
            }
            case SynthSource::K909:
            {
                const float k = 1.2f + 1.6f * curHarm;
                x = std::tanh (k * (float) std::sin (ph)) / std::tanh (k);
                break;
            }
            case SynthSource::K707:
            {
                const float sn = (float) std::sin (ph), tri = 0.63662f * std::asin (sn);
                x = sn * (1.0f - curHarm) + tri * curHarm;
                break;
            }
            case SynthSource::K606:   x = (float) std::sin (ph) + 0.15f * curHarm * (float) std::sin (2.0 * ph); break;
            case SynthSource::Punch:  x = (float) std::sin (ph) + curHarm * (0.6f * (float) std::sin (2.0 * ph + 0.5) + 0.25f * (float) std::sin (3.0 * ph + 1.0)); break;
            case SynthSource::Hardstyle:
                x = (float) std::sin (ph) + 0.5f * curHarm * (float) std::sin (2.0 * ph);
                x = clampf (1.8f * x, -1.0f, 1.0f);
                break;
            case SynthSource::TrapSub: x = (float) std::sin (ph) + 0.25f * curHarm * (float) std::sin (3.0 * ph); break;
            case SynthSource::Gabber:
                x = (float) std::sin (ph) + 0.4f * curHarm * (float) std::sin (2.0 * ph);
                x = clampf (2.2f * x, -0.75f, 1.0f) / 0.9f;
                break;
            case SynthSource::Acoustic:
            {
                const double bend = 1.0 - 0.25 * (1.0 - std::exp (-t / 0.03));           // the head relaxes a little
                const float h = 0.3f + 0.7f * curHarm;
                float sum = 0.0f;
                for (int k = 0; k < 5; ++k)
                {
                    acPhase[k] += f * bend * kAcRatio[k] / sr;
                    const float amp = k == 0 ? 1.0f : h * (float) kAcAmp[k] * (float) std::exp (-t * (double) k * 2.2 / tcDecay);
                    sum += amp * (float) std::sin (2.0 * kPi * acPhase[k]);
                }
                x = sum * 0.6f;
                break;
            }
            default:
                if (wtOsc) { x = wtOsc->step (sr, f, curPos, curAmt); break; }
                x = (float) std::sin (ph);
                if (curHarm > 0.0f) x += curHarm * (float) std::sin (2.0 * ph + 0.5);
                break;
        }
        if (classic && curNoise > 0.0f)
        {
            lp += curA * (rng.bipolar() - lp);
            x = x * (1.0f - curNoise) + curNoise * lp * curNorm * 1.2f;
        }
        if (curDrive > 1.001f) x = std::tanh (curDrive * x) * curDriveNorm;

        const double att = t >= atk ? 1.0 : (t / atk);
        double shape = 1.0;
        if (model == SynthSource::K909) shape = 1.0 + 0.6 * std::exp (-t / 0.010);       // the punch at the start
        else if (model == SynthSource::TrapSub) shape = 1.0 - 0.12 * std::exp (-t / 0.02);
        float env = (float) ((att * att * (3.0 - 2.0 * att)) * eDecay * shape);
        if (model == SynthSource::Acoustic) env = (float) ((att * att * (3.0 - 2.0 * att)) * std::exp (-t / (0.6 * tcDecay)));
        x *= env * modLevel;
        if (! classic && curNoise > 0.0f)
        {
            lp += curA * (rng.bipolar() - lp);
            x += curNoise * lp * curNorm * (float) std::exp (-t / (double) clickTc) * 0.9f * modLevel;
        }
        out[(size_t) i] = x;
    }
    return out;
}

void finishSlot (std::vector<float>& out, const SlotParams& s, double sr)
{
    // the layer's own effects come first; fades, declick and levelling follow
    if (s.rack.count > 0) processRack (s.rack, out, sr, &s.mod);
    if (s.lengthMs > 0.5f)
    {
        const size_t len = (size_t) std::max (16.0, (double) s.lengthMs * 0.001 * sr);
        if (out.size() > len)
        {
            out.resize (len);
            const int cf = (int) std::min ((double) len, 0.004 * sr);
            for (int i = 0; i < cf; ++i)
                out[len - 1 - (size_t) i] *= 0.5f - 0.5f * std::cos ((float) kPi * (float) i / (float) std::max (1, cf));
        }
    }
    const int n = (int) out.size();

    // user fades
    const int fin = (int) (s.fadeInMs * 0.001 * sr);
    for (int i = 0; i < fin && i < n; ++i)
        out[(size_t) i] *= fadeShape (s.fadeCurve, (float) i / (float) fin);
    const int fout = std::min (n, (int) (s.fadeOutMs * 0.001 * sr));
    for (int i = 0; i < fout; ++i)
        out[(size_t) (n - 1 - i)] *= fadeShape (s.fadeCurve, (float) i / (float) fout);
    // always declick the very end
    const int dc = std::min (n, (int) (0.002 * sr));
    for (int i = 0; i < dc; ++i)
        out[(size_t) (n - 1 - i)] *= (float) i / (float) std::max (1, dc);

    // normalise, then apply the slot volume
    float pk = 0.0f;
    for (float v : out) pk = std::max (pk, std::fabs (v));
    const float g = (pk > 1e-9f ? 1.0f / pk : 0.0f) * db2lin (clampf (s.volumeDb, -60.0f, 10.0f));
    for (float& v : out) v *= g;
}
} // namespace

std::vector<float> renderSlot (const SlotParams& s, double sr)
{
    std::vector<float> out = (s.isSample && s.sample) ? sampleSlot (s, sr) : synthSlot (s, sr);
    finishSlot (out, s, sr);
    return out;
}


namespace
{
int onsetIndex (const std::vector<float>& v)
{
    float pk = 0.0f;
    for (float x : v) pk = std::max (pk, std::fabs (x));
    const float thr = pk * 0.05f;
    for (size_t i = 0; i < v.size(); ++i)
        if (std::fabs (v[i]) >= thr) return (int) i;
    return 0;
}

std::vector<float> lowpass150 (const std::vector<float>& in, double sr)
{
    std::vector<float> out (in.size());
    const float a = 1.0f - std::exp (-2.0f * (float) kPi * 150.0f / (float) sr);
    float s1 = 0, s2 = 0;
    for (size_t i = 0; i < in.size(); ++i)
    {
        s1 += a * (in[i] - s1);
        s2 += a * (s1 - s2);
        out[i] = s2;
    }
    return out;
}

struct Mixed
{
    std::vector<float> mix;
    std::vector<std::vector<float>> stems; // per slot, empty when not used
    float scale = 1.0f;
};

Mixed mixLayers (const std::array<SlotParams, kMaxSlots>& slots, const KickPatch& p, double sr,
                 int beatLen, bool wantStems)
{
    Mixed res;
    res.stems.assign (kMaxSlots, {});

    bool anySolo = false;
    for (auto& s : slots) if (s.active && s.solo) anySolo = true;

    std::vector<int> used;
    for (int i = 0; i < kMaxSlots; ++i)
    {
        const auto& s = slots[(size_t) i];
        if (!s.active) continue;
        if (anySolo ? !s.solo : s.mute) continue;
        used.push_back (i);
    }
    if (used.empty()) { res.mix.assign ((size_t) std::max (1, beatLen), 0.0f); return res; }

    std::vector<std::vector<float>> layers (kMaxSlots);
    for (int i : used) layers[(size_t) i] = renderSlot (slots[(size_t) i], sr);

    // reference = first punch, otherwise first used slot
    int ref = used.front();
    for (int i : used) if (slots[(size_t) i].role == Role::Punch) { ref = i; break; }
    const int refOnset = onsetIndex (layers[(size_t) ref]);

    std::array<int, kMaxSlots> offset{};
    std::array<bool, kMaxSlots> flip{};
    const float blend = p.alignBlend == 0 ? 0.5f : 1.0f;
    const int nudge = (int) (sr * (p.alignBlend == 0 ? 0.00075 : (p.alignBlend == 1 ? 0.0015 : 0.003)));

    for (int i : used)
    {
        const auto& s = slots[(size_t) i];
        flip[(size_t) i] = s.flip;
        if (s.manualOffset) { offset[(size_t) i] = (int) std::lround (s.offsetMs * 0.001 * sr); continue; }
        if (p.alignOn && i != ref && (s.role == Role::Crunch || s.role == Role::Rumble || s.role == Role::Tail))
            offset[(size_t) i] = (int) std::lround (blend * (float) (refOnset - onsetIndex (layers[(size_t) i])));
    }

    int length = beatLen;
    if (!p.cutAtBeat)
    {
        length = 0;
        for (int i : used)
            length = std::max (length, (int) layers[(size_t) i].size() + std::max (0, offset[(size_t) i]));
        length = std::min (length, (int) (kMaxLayerSeconds * sr));
    }
    length = std::max (length, 16);

    std::vector<float> acc ((size_t) length, 0.0f);

    auto place = [&] (int i, std::vector<float>* dst)
    {
        const auto& src = layers[(size_t) i];
        const float sign = flip[(size_t) i] ? -1.0f : 1.0f;
        const int off = offset[(size_t) i];
        for (int k = 0; k < (int) src.size(); ++k)
        {
            const int d = k + off;
            if (d < 0 || d >= length) continue;
            (*dst)[(size_t) d] += sign * src[(size_t) k];
        }
    };

    // phase alignment: pick polarity + tiny nudge that maximises low-end summing
    std::vector<int> order { ref };
    for (int i : used) if (i != ref) order.push_back (i);

    place (ref, &acc);
    for (size_t oi = 1; oi < order.size(); ++oi)
    {
        const int i = order[oi];
        const auto& s = slots[(size_t) i];
        if (p.phaseAlignOn && !s.manualOffset)
        {
            const int searchLen = std::min (length, (int) (0.25 * sr));
            const std::vector<float> a (acc.begin(), acc.begin() + searchLen);
            const auto accLp = lowpass150 (a, sr);
            const auto candLp = lowpass150 (layers[(size_t) i], sr);

            double best = -1e30;
            int bestShift = 0;
            bool bestFlip = false;
            for (int sh = -nudge; sh <= nudge; ++sh)
            {
                double dot = 0.0;
                const int off = offset[(size_t) i] + sh;
                for (int k = 0; k < (int) candLp.size(); ++k)
                {
                    const int d = k + off;
                    if (d < 0) continue;
                    if (d >= searchLen) break;
                    dot += (double) accLp[(size_t) d] * candLp[(size_t) k];
                }
                if (dot > best)  { best = dot;  bestShift = sh; bestFlip = false; }
                if (-dot > best) { best = -dot; bestShift = sh; bestFlip = true; }
            }
            offset[(size_t) i] += bestShift;
            flip[(size_t) i] = bestFlip;
        }
        place (i, &acc);
    }

    if (wantStems)
        for (int i : used)
        {
            res.stems[(size_t) i].assign ((size_t) length, 0.0f);
            place (i, &res.stems[(size_t) i]);
        }

    // normalise the sum so the FX see a consistent level
    float pk = 0.0f;
    for (float v : acc) pk = std::max (pk, std::fabs (v));
    res.scale = pk > 1e-9f ? 0.9f / pk : 1.0f;
    for (float& v : acc) v *= res.scale;
    if (wantStems)
        for (auto& st : res.stems) for (float& v : st) v *= res.scale;

    res.mix = std::move (acc);
    return res;
}

float tailLevel (const std::vector<float>& v)
{
    if (v.size() < 64) return 1.0f;
    const size_t start = (size_t) ((double) v.size() * 0.8);
    double e = 0.0;
    for (size_t i = start; i < v.size(); ++i) e += (double) v[i] * v[i];
    return (float) std::sqrt (e / (double) (v.size() - start));
}

float peakOf (const std::vector<float>& v)
{
    float pk = 0.0f;
    for (float x : v) pk = std::max (pk, std::fabs (x));
    return pk;
}

} // namespace

// ------------------------------------------------------------------ FX ----
void processFx (const FxParams& fx, std::vector<float>& buf, double sr, double bpm, RenderStats* stats)
{
    const int n = (int) buf.size();
    if (n == 0) return;

    // 1. distortion
    if (fx.distOn && fx.distMix > 0.0f)
    {
        const float drive = db2lin (clampf (fx.distDriveDb, 0.0f, 48.0f));
        const float mix = clampf (fx.distMix, 0.0f, 1.0f);
        for (float& v : buf)
        {
            const float x = v * drive;
            float y;
            switch (fx.distMode)
            {
                case DistMode::Hard:    y = clampf (x, -1.0f, 1.0f); break;
                case DistMode::Fold:
                {
                    float f = x;
                    for (int k = 0; k < 8 && std::fabs (f) > 1.0f; ++k)
                        f = f > 1.0f ? 2.0f - f : (f < -1.0f ? -2.0f - f : f);
                    y = clampf (f, -1.0f, 1.0f);
                    break;
                }
                case DistMode::Rectify: y = 0.5f * std::tanh (x) + 0.5f * (std::tanh (std::fabs (x) * 1.2f) - 0.5f); break;
                case DistMode::Asym:    y = std::tanh (x + 0.35f) - std::tanh (0.35f); break;
                case DistMode::Crush:
                {
                    const float steps = 24.0f;
                    y = std::round (clampf (x, -1.0f, 1.0f) * steps) / steps;
                    break;
                }
                default:                y = std::tanh (x); break;
            }
            v = v * (1.0f - mix) * 1.0f + y * mix;
        }
        // keep the stage from changing the overall level too much
        const float pk = peakOf (buf);
        if (pk > 1e-9f) for (float& v : buf) v *= 0.9f / pk;
    }

    // 2. EQ
    if (fx.eqOn)
    {
        for (const auto& b : fx.eq)
        {
            if (!b.on) continue;
            Biquad bq;
            bq.set (b.type, sr, b.freq, b.gainDb, b.q);
            for (float& v : buf) v = bq.process (v);
        }
    }

    // 3. kick shaper: one-beat volume envelope
    if (fx.shaperOn && fx.shaperAmount > 0.0f)
    {
        const double beat = 60.0 / std::max (20.0, bpm) * sr;
        for (int i = 0; i < n; ++i)
        {
            const float u = clampf ((float) ((double) i / beat), 0.0f, 1.0f);
            buf[(size_t) i] *= 1.0f - clampf (fx.shaperAmount, 0.0f, 1.0f) * std::pow (u, std::max (0.1f, fx.shaperCurve));
        }
    }

    // 4. transient shaper
    if (fx.transOn && std::fabs (fx.transAmount) > 1e-4f)
    {
        auto coef = [&] (double ms) { return (float) std::exp (-1.0 / (ms * 0.001 * sr)); };
        const float fa = coef (0.5), fr = coef (15.0), sa = coef (20.0), sr_ = coef (120.0);
        float ef = 0, es = 0;
        const float amt = clampf (fx.transAmount, -1.0f, 1.0f);
        for (float& v : buf)
        {
            const float ax = std::fabs (v);
            ef = ax > ef ? fa * ef + (1 - fa) * ax : fr * ef + (1 - fr) * ax;
            es = ax > es ? sa * es + (1 - sa) * ax : sr_ * es + (1 - sr_) * ax;
            const float d = clampf ((ef - es) / (es + 1e-4f), -1.0f, 1.0f);
            v *= db2lin (amt * 9.0f * std::max (0.0f, d));
        }
    }

    // 5. finalizer: low shelf boost + clipper
    int clipped = 0;
    float ceilLin = 1.0f;
    if (fx.finalOn)
    {
        if (std::fabs (fx.bassBoostDb) > 0.01f)
        {
            Biquad bq;
            bq.set (EqBand::LowShelf, sr, 70.0, fx.bassBoostDb, 0.7);
            for (float& v : buf) v = bq.process (v);
        }
        ceilLin = db2lin (clampf (fx.clipCeilingDb, -24.0f, 0.0f));
        const float pre = db2lin (clampf (fx.clipDriveDb, 0.0f, 24.0f));
        const float knee = 0.7f * ceilLin, span = 0.3f * ceilLin;
        for (float& v : buf)
        {
            float x = v * pre;
            const float ax = std::fabs (x);
            if (ax > knee)
            {
                x = (x < 0 ? -1.0f : 1.0f) * (knee + span * std::tanh ((ax - knee) / span));
                if (ax > ceilLin) ++clipped;
            }
            v = x;
        }
    }
    if (stats) { stats->clippedSamples = clipped; stats->peak = peakOf (buf); }
}

// --------------------------------------------------------------- render ----
namespace
{
std::vector<float> buildKick (const KickPatch& patch, double sr, RenderStats* stats, bool wantStems,
                              std::vector<std::vector<float>>* stemsOut)
{
    const int beatLen = (int) std::lround (60.0 / std::max (20.0f, patch.bpm) * sr);
    auto slots = patch.slots;

    Mixed m = mixLayers (slots, patch, sr, beatLen, wantStems);

    // Stretch crunch: if the beat would empty early, lengthen the crunch layers.
    if (patch.stretchCrunch && patch.cutAtBeat)
    {
        for (int iter = 0; iter < 4; ++iter)
        {
            const float pk = peakOf (m.mix);
            if (pk < 1e-6f || tailLevel (m.mix) >= 0.02f * pk) break;
            bool changed = false;
            for (auto& s : slots)
                if (s.active && s.role == Role::Crunch && !s.lock && s.stretch < 7.0f)
                { s.stretch *= 1.3f; changed = true; }
            if (!changed) break;
            m = mixLayers (slots, patch, sr, beatLen, wantStems);
        }
    }

    std::vector<float> out = std::move (m.mix);
    if (stemsOut) *stemsOut = std::move (m.stems);

    RenderStats local;
    processFx (patch.fx, out, sr, patch.bpm, &local);
    if (patch.masterRack.count > 0) processRack (patch.masterRack, out, sr);

    // auto gain: level to the clipper ceiling (or 0 dBFS when the finalizer is off)
    const float target = patch.fx.finalOn ? db2lin (clampf (patch.fx.clipCeilingDb, -24.0f, 0.0f)) : 1.0f;
    float gainDb = 0.0f;
    if (patch.autoGain)
    {
        const float pk = peakOf (out);
        if (pk > 1e-9f)
        {
            const float g = target / pk;
            for (float& v : out) v *= g;
            gainDb = 20.0f * std::log10 (g);
        }
    }
    if (std::fabs (patch.outGainDb) > 1e-4f)
    {
        const float g = db2lin (patch.outGainDb);
        for (float& v : out) v *= g;
        gainDb += patch.outGainDb;
    }
    // declick the end last: the FX (EQ ringing after clipping) would otherwise leave a step
    {
        const int fade = std::min ((int) out.size(), (int) ((patch.cutAtBeat ? 0.005 : 0.002) * sr));
        for (int k = 0; k < fade; ++k)
            out[out.size() - 1 - (size_t) k] *= 0.5f - 0.5f * std::cos ((float) kPi * (float) k / (float) std::max (1, fade));
    }
    if (stats)
    {
        local.peak = peakOf (out);
        local.gainAppliedDb = gainDb;
        local.lengthSamples = (int) out.size();
        *stats = local;
    }
    return out;
}
} // namespace

std::vector<float> renderKick (const KickPatch& patch, double sr, RenderStats* stats)
{
    return buildKick (patch, sr, stats, false, nullptr);
}

std::vector<std::vector<float>> renderStems (const KickPatch& patch, double sr)
{
    std::vector<std::vector<float>> stems;
    buildKick (patch, sr, nullptr, true, &stems);
    return stems;
}


// ------------------------------------------------------------- sampler -----
std::vector<float> resample (const std::vector<float>& in, double step)
{
    if (in.empty() || step <= 0.0) return {};
    if (std::fabs (step - 1.0) < 1e-9) return in;
    const size_t n = in.size();
    const size_t outN = (size_t) std::max (1.0, std::floor ((double) (n - 1) / step) + 1.0);
    std::vector<float> src;
    const std::vector<float>* p = &in;
    if (step > 1.25) // cheap anti-alias for big upward steps: moving average of ~step samples
    {
        const int w = std::min (16, (int) std::lround (step));
        src.resize (n);
        double acc = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            acc += in[i];
            if (i >= (size_t) w) acc -= in[i - (size_t) w];
            src[i] = (float) (acc / std::min ((size_t) w, i + 1));
        }
        p = &src;
    }
    const auto& x = *p;
    auto at = [&] (long i) { return i < 0 ? x[0] : (i >= (long) n ? x[n - 1] : x[(size_t) i]); };
    std::vector<float> out (outN);
    for (size_t k = 0; k < outN; ++k)
    {
        const double pos = (double) k * step;
        const long i = (long) pos;
        const float t = (float) (pos - (double) i);
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        out[k] = y1 + 0.5f * t * (y2 - y0 + t * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + t * (3.0f * (y1 - y2) + y3 - y0)));
    }
    return out;
}

std::vector<float> timeStretch (const std::vector<float>& in, double factor, double sr)
{
    if (in.empty()) return {};
    if (std::fabs (factor - 1.0) < 1e-3) return in;
    factor = std::min (std::max (factor, 0.1), 16.0);

    int N = (int) std::lround (0.04 * sr);
    N += N & 1;
    const int Hs = N / 2;
    const double Ha = (double) Hs / factor;
    const int tol = N / 4;
    const long inN = (long) in.size();
    const size_t outLen = (size_t) std::max (1.0, std::floor ((double) inN * factor));

    std::vector<float> win ((size_t) N), win0 ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) N);
        win0[(size_t) i] = i < Hs ? 1.0f : win[(size_t) i]; // keep the very first transient intact
    }
    auto at = [&] (long i) { return (i >= 0 && i < inN) ? in[(size_t) i] : 0.0f; };

    std::vector<float> out (outLen + (size_t) N, 0.0f);
    long prevPos = 0;
    for (size_t k = 0; k * (size_t) Hs < outLen; ++k)
    {
        long pos = 0;
        if (k > 0)
        {
            const long target = (long) std::lround ((double) k * Ha);
            if (target >= inN) break;
            const long lo = std::max (0L, target - tol), hi = std::min (inN - 1, target + tol);
            double best = -1e30;
            pos = std::min (hi, std::max (lo, target));
            for (long c = lo; c <= hi; ++c)
            {
                double dot = 0.0, e = 1e-9;
                for (int i = 0; i < N; i += 4)
                {
                    const float a = at (prevPos + Hs + i), b = at (c + i);
                    dot += (double) a * b; e += (double) b * b;
                }
                const double score = dot / std::sqrt (e);
                if (score > best) { best = score; pos = c; }
            }
        }
        const auto& w = k == 0 ? win0 : win;
        const size_t o = k * (size_t) Hs;
        for (int i = 0; i < N; ++i) out[o + (size_t) i] += w[(size_t) i] * at (pos + i);
        prevPos = pos;
    }
    out.resize (outLen);
    return out;
}

namespace
{
std::vector<float> sampleSlot (const SlotParams& s, double sr)
{
    const auto& d = *s.sample;
    if (d.mono.empty()) return std::vector<float> ((size_t) (0.02 * sr), 0.0f);

    const size_t n = d.mono.size();
    const size_t a = (size_t) (clampf (s.sampleStart, 0.0f, 1.0f) * (float) n);
    size_t b = (size_t) (clampf (s.sampleEnd, 0.0f, 1.0f) * (float) n);
    if (b < a + 16) b = std::min (n, a + 16);
    std::vector<float> x = resample (std::vector<float> (d.mono.begin() + (long) std::min (a, n - 1), d.mono.begin() + (long) std::max (b, std::min (a, n - 1) + 1)), (double) d.rate / sr);
    const double p = std::pow (2.0, (double) s.pitchSemis / 12.0);
    if (std::fabs (p - 1.0) > 1e-4) x = resample (x, p);
    const double f = (double) clampf (s.stretch, 0.25f, 8.0f) * p; // net length = stretch, pitch = p
    x = timeStretch (x, f, sr);
    const size_t cap = (size_t) (kMaxLayerSeconds * sr);
    if (x.size() > cap) x.resize (cap);
    if (x.size() < 16) x.resize (16, 0.0f);

    // MSEGs: pitch (varispeed read of the finished sample) and amplitude over time
    if (s.pitchMseg.on && s.pitchMseg.count > 0)
    {
        const std::vector<float> src = x;
        const int m = (int) src.size();
        double pos = 0.0;
        for (int i = 0; i < m; ++i)
        {
            const float semis = (s.pitchMseg.eval ((float) ((double) i * 1000.0 / sr)) - 0.5f) * 2.0f * kMsegPitchRangeSemis;
            if (pos >= (double) m - 1.0) { x[(size_t) i] = 0.0f; continue; }
            const int i1 = (int) pos;
            const float fr = (float) (pos - (double) i1);
            const float y0 = src[(size_t) std::max (0, i1 - 1)], y1 = src[(size_t) i1], y2 = src[(size_t) std::min (m - 1, i1 + 1)], y3 = src[(size_t) std::min (m - 1, i1 + 2)];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            x[(size_t) i] = ((c3 * fr + c2) * fr + c1) * fr + y1;
            pos += std::pow (2.0, (double) semis / 12.0);
        }
    }
    if (s.ampMseg.on && s.ampMseg.count > 0)
        for (size_t i = 0; i < x.size(); ++i)
            x[i] *= clampf (s.ampMseg.eval ((float) ((double) i * 1000.0 / sr)), 0.0f, 1.0f);
    return x;
}
} // namespace

// ---------------------------------------------------------------- patch io --
namespace
{
std::string encodeToken (const std::string& in)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : in)
    {
        if (c <= ' ' || c == '%' || c == '=' || c >= 127) { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
        else out += (char) c;
    }
    return out.empty() ? "%00" : out; // keep the token non-empty; %00 decodes to nothing
}

std::string decodeToken (const std::string& in)
{
    std::string out;
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (in[i] == '%' && i + 2 < in.size() + 0 && std::isxdigit ((unsigned char) in[i + 1]) && std::isxdigit ((unsigned char) in[i + 2]))
        {
            const int v = (int) std::strtol (in.substr (i + 1, 2).c_str(), nullptr, 16);
            if (v != 0) out += (char) v;
            i += 2;
        }
        else out += in[i];
    }
    return out;
}
} // namespace

std::string serializePatch (const KickPatch& p)
{
    std::ostringstream o;
    o.precision (9);
    o << "KF1\n";
    o << "g style=" << p.styleIndex << " seed=" << p.rollSeed << " bpm=" << p.bpm
      << " cut=" << p.cutAtBeat << " auto=" << p.autoGain << " out=" << p.outGainDb
      << " align=" << p.alignOn << " blend=" << p.alignBlend << " phase=" << p.phaseAlignOn
      << " scrunch=" << p.stretchCrunch << "\n";
    for (int i = 0; i < kMaxSlots; ++i)
    {
        const auto& s = p.slots[(size_t) i];
        o << "s " << i << " active=" << s.active << " role=" << (int) s.role << " seed=" << s.seed
          << " f0=" << s.f0 << " f1=" << s.f1 << " sweep=" << s.sweepMs << " atk=" << s.attackMs
          << " dec=" << s.decayMs << " drv=" << s.drive << " noise=" << s.noise
          << " ssrc=" << (int) s.source << " wtn=" << encodeToken (s.wtName) << " wtfs=" << s.wtFrameSize << " wtpos=" << s.wtPos
          << " wttone=" << s.wtTone << " wtmor=" << s.wtMorph << " wtm1=" << s.wtMode[0] << " wtm2=" << s.wtMode[1] << " wtm3=" << s.wtMode[2]
          << " wta1=" << s.wtAmt[0] << " wta2=" << s.wtAmt[1] << " wta3=" << s.wtAmt[2] << " wtuni=" << s.wtUni << " wtdet=" << s.wtDetune << " wtbl=" << s.wtBlend << " color=" << s.noiseColor << " harm=" << s.harmonic << " sph=" << s.startPhase
          << " vol=" << s.volumeDb << " pitch=" << s.pitchSemis << " stretch=" << s.stretch
          << " fin=" << s.fadeInMs << " fout=" << s.fadeOutMs << " slen=" << s.lengthMs << " curve=" << (int) s.fadeCurve
          << " lock=" << s.lock << " mute=" << s.mute << " solo=" << s.solo << " flip=" << s.flip
          << " off=" << s.offsetMs << " man=" << s.manualOffset
          << " sst=" << s.sampleStart << " sen=" << s.sampleEnd << " smp=" << s.isSample << " sname=" << encodeToken (s.sampleName) << "\n";
    }
    for (int i = 0; i < kMaxSlots; ++i)
        for (int w = 0; w < 2; ++w)
        {
            const auto& m = w == 0 ? p.slots[(size_t) i].ampMseg : p.slots[(size_t) i].pitchMseg;
            if (m.count == 0 && ! m.on) continue;
            o << "m " << i << " " << w << " on=" << m.on << " n=" << m.count;
            for (int k = 0; k < m.count; ++k) o << " t" << k << "=" << m.n[(size_t) k].timeMs << " l" << k << "=" << m.n[(size_t) k].level << " c" << k << "=" << m.n[(size_t) k].curve;
            o << "\n";
        }
    for (int i = 0; i < kMaxSlots; ++i)
    {
        const auto& bk = p.slots[(size_t) i].mod;
        for (int e = 0; e < kModEnvs; ++e)
        {
            const auto& m = bk.env[(size_t) e];
            if (m.isDefault()) continue;
            o << "M " << i << " " << e << " loop=" << m.loop << " n=" << m.count;
            for (int k = 0; k < m.count; ++k) o << " t" << k << "=" << m.n[(size_t) k].timeMs << " l" << k << "=" << m.n[(size_t) k].level << " c" << k << "=" << m.n[(size_t) k].curve;
            o << "\n";
        }
        if (! bk.enabled || bk.quality != 1) o << "Q " << i << " on=" << bk.enabled << " q=" << bk.quality << "\n";
        for (const auto& a : bk.synth) o << "y " << i << " src=" << a.src << " par=" << a.param << " amt=" << a.amount << "\n";
        const auto& rk = p.slots[(size_t) i].rack;
        for (int j = 0; j < rk.count; ++j)
            for (const auto& a : rk.slots[(size_t) j].mods) o << "a " << i << " " << j << " src=" << a.src << " par=" << a.param << " amt=" << a.amount << "\n";
    }
    for (int j = 0; j < p.masterRack.count; ++j)
    {
        const auto& x = p.masterRack.slots[(size_t) j];
        o << "R " << j << " type=" << (int) x.type << " on=" << x.on << " mode=" << x.mode << " mix=" << x.mix << " trim=" << x.trimDb;
        for (int k = 0; k < kFxParams; ++k) o << " p" << k << "=" << x.p[(size_t) k];
        if (! x.irName.empty()) o << " ir=" << encodeToken (x.irName);
        if (! x.data.empty())
        {
            o << " d=";
            for (size_t di = 0; di < x.data.size(); ++di) o << (di ? "," : "") << x.data[di];
        }
        o << "\n";
    }
    for (int i = 0; i < kMaxSlots; ++i)
    {
        const auto& rk = p.slots[(size_t) i].rack;
        for (int j = 0; j < rk.count; ++j)
        {
            const auto& x = rk.slots[(size_t) j];
            o << "r " << i << " " << j << " type=" << (int) x.type << " on=" << x.on << " mode=" << x.mode
              << " mix=" << x.mix << " trim=" << x.trimDb;
            for (int k = 0; k < kFxParams; ++k) o << " p" << k << "=" << x.p[(size_t) k];
            if (! x.irName.empty()) o << " ir=" << encodeToken (x.irName);
            if (! x.data.empty())
            {
                o << " d=";
                for (size_t di = 0; di < x.data.size(); ++di) o << (di ? "," : "") << x.data[di];
            }
            o << "\n";
        }
    }
    const auto& f = p.fx;
    o << "f lock=" << f.lock << " dist=" << f.distOn << " dmode=" << (int) f.distMode
      << " ddrive=" << f.distDriveDb << " dmix=" << f.distMix << " eq=" << f.eqOn
      << " shaper=" << f.shaperOn << " shamt=" << f.shaperAmount << " shcurve=" << f.shaperCurve
      << " trans=" << f.transOn << " tamt=" << f.transAmount << " final=" << f.finalOn
      << " boost=" << f.bassBoostDb << " ceil=" << f.clipCeilingDb << " cdrive=" << f.clipDriveDb << "\n";
    for (int i = 0; i < kEqBands; ++i)
    {
        const auto& b = f.eq[(size_t) i];
        o << "e " << i << " on=" << b.on << " type=" << b.type << " freq=" << b.freq
          << " gain=" << b.gainDb << " q=" << b.q << "\n";
    }
    return o.str();
}

namespace
{
using KV = std::vector<std::pair<std::string, std::string>>;

KV parseKV (std::istringstream& line)
{
    KV out;
    std::string tok;
    while (line >> tok)
    {
        const auto eq = tok.find ('=');
        if (eq == std::string::npos) continue;
        out.emplace_back (tok.substr (0, eq), tok.substr (eq + 1));
    }
    return out;
}
} // namespace

bool deserializePatch (const std::string& text, KickPatch& p)
{
    std::string clean;
    clean.reserve (text.size());
    for (char c : text) if (c != '\r') clean.push_back (c); // tolerate CRLF files
    std::istringstream in (clean);
    std::string header;
    if (!std::getline (in, header) || header != "KF1") return false;

    KickPatch r;
    std::string line;
    while (std::getline (in, line))
    {
        std::istringstream ls (line);
        std::string kind;
        ls >> kind;
        if (kind.empty()) continue;
        int idx = 0;
        int idx2 = 0;
        if (kind == "s" || kind == "e" || kind == "y" || kind == "Q") ls >> idx;
        if (kind == "r" || kind == "m" || kind == "M" || kind == "a") ls >> idx >> idx2;
        if (kind == "R") ls >> idx2;
        ModAssign pendingMod;
        bool isModLine = false;
        for (auto& [k, v] : parseKV (ls))
        {
            const double d = std::atof (v.c_str());
            const int iv = (int) std::lround (d);
            if (kind == "g")
            {
                if (k == "style") r.styleIndex = std::min (std::max (iv, 0), kNumStyles);
                else if (k == "seed") r.rollSeed = (uint32_t) std::strtoul (v.c_str(), nullptr, 10);
                else if (k == "bpm") r.bpm = clampf ((float) d, 20.0f, 400.0f);
                else if (k == "cut") r.cutAtBeat = iv != 0;
                else if (k == "auto") r.autoGain = iv != 0;
                else if (k == "out") r.outGainDb = clampf ((float) d, -24.0f, 12.0f);
                else if (k == "align") r.alignOn = iv != 0;
                else if (k == "blend") r.alignBlend = std::min (std::max (iv, 0), 2);
                else if (k == "phase") r.phaseAlignOn = iv != 0;
                else if (k == "scrunch") r.stretchCrunch = iv != 0;
            }
            else if (kind == "s" && idx >= 0 && idx < kMaxSlots)
            {
                auto& s = r.slots[(size_t) idx];
                if (k == "active") s.active = iv != 0;
                else if (k == "role") s.role = (Role) std::min (std::max (iv, 0), (int) Role::Count - 1);
                else if (k == "seed") s.seed = (uint32_t) std::strtoul (v.c_str(), nullptr, 10);
                else if (k == "f0") s.f0 = clampf ((float) d, 20.0f, 12000.0f);
                else if (k == "f1") s.f1 = clampf ((float) d, 20.0f, 12000.0f);
                else if (k == "sweep") s.sweepMs = clampf ((float) d, 0.1f, 1000.0f);
                else if (k == "atk") s.attackMs = clampf ((float) d, 0.01f, 500.0f);
                else if (k == "dec") s.decayMs = clampf ((float) d, 0.5f, 2000.0f);
                else if (k == "drv") s.drive = clampf ((float) d, 1.0f, 30.0f);
                else if (k == "noise") s.noise = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "color") s.noiseColor = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "harm") s.harmonic = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "sph") s.startPhase = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wtn") s.wtName = decodeToken (v);
                else if (k == "wtfs") s.wtFrameSize = std::min (std::max (iv, 0), kWtFrameSizeCount - 1);
                else if (k == "wtpos") s.wtPos = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wttone") s.wtTone = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wtmor") s.wtMorph = std::min (std::max (iv, 0), 2);
                else if (k == "wtm1") s.wtMode[0] = std::min (std::max (iv, 0), kWtWarpModes - 1);
                else if (k == "wtm2") s.wtMode[1] = std::min (std::max (iv, 0), kWtWarpModes - 1);
                else if (k == "wtm3") s.wtMode[2] = std::min (std::max (iv, 0), kWtWarpModes - 1);
                else if (k == "wta1") s.wtAmt[0] = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wta2") s.wtAmt[1] = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wta3") s.wtAmt[2] = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wtuni") s.wtUni = std::min (std::max (iv, 1), 7);
                else if (k == "wtdet") s.wtDetune = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "wtbl") s.wtBlend = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "ssrc") s.source = (SynthSource) std::min (std::max (iv, 0), kNumSynthSources - 1);
                else if (k == "vol") s.volumeDb = clampf ((float) d, -60.0f, 10.0f);
                else if (k == "pitch") s.pitchSemis = clampf ((float) d, -24.0f, 24.0f);
                else if (k == "stretch") s.stretch = clampf ((float) d, 0.25f, 8.0f);
                else if (k == "fin") s.fadeInMs = clampf ((float) d, 0.0f, 2000.0f);
                else if (k == "fout") s.fadeOutMs = clampf ((float) d, 0.0f, 2000.0f);
                else if (k == "slen") s.lengthMs = clampf ((float) d, 0.0f, 4000.0f);
                else if (k == "curve") s.fadeCurve = (FadeCurve) std::min (std::max (iv, 0), (int) FadeCurve::Count - 1);
                else if (k == "lock") s.lock = iv != 0;
                else if (k == "mute") s.mute = iv != 0;
                else if (k == "solo") s.solo = iv != 0;
                else if (k == "flip") s.flip = iv != 0;
                else if (k == "off") s.offsetMs = clampf ((float) d, -200.0f, 200.0f);
                else if (k == "man") s.manualOffset = iv != 0;
                else if (k == "smp") s.isSample = iv != 0;
                else if (k == "sst") s.sampleStart = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "sen") s.sampleEnd = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "sname") s.sampleName = decodeToken (v);
            }
            else if ((kind == "a" || kind == "y") && idx >= 0 && idx < kMaxSlots)
            {
                isModLine = true;
                if (k == "src") pendingMod.src = std::min (std::max (iv, 0), kModEnvs - 1);
                else if (k == "par") pendingMod.param = std::min (std::max (iv, 0), 7);
                else if (k == "amt") pendingMod.amount = clampf ((float) d, -1.0f, 1.0f);
            }
            else if (kind == "Q" && idx >= 0 && idx < kMaxSlots)
            {
                if (k == "on") r.slots[(size_t) idx].mod.enabled = iv != 0;
                else if (k == "q") r.slots[(size_t) idx].mod.quality = std::min (std::max (iv, 0), 2);
            }
            else if (kind == "M" && idx >= 0 && idx < kMaxSlots && idx2 >= 0 && idx2 < kModEnvs)
            {
                auto& m = r.slots[(size_t) idx].mod.env[(size_t) idx2];
                if (k == "loop") m.loop = iv != 0;
                else if (k == "n") m.count = std::min (std::max (iv, 0), kModNodes);
                else if (k.size() >= 2 && (k[0] == 't' || k[0] == 'l' || k[0] == 'c') && k.substr (1).find_first_not_of ("0123456789") == std::string::npos)
                {
                    const int ni = std::atoi (k.c_str() + 1);
                    if (ni >= 0 && ni < kModNodes)
                    {
                        auto& nd = m.n[(size_t) ni];
                        if (k[0] == 't') nd.timeMs = clampf ((float) d, 0.0f, 20000.0f);
                        else if (k[0] == 'l') nd.level = clampf ((float) d, 0.0f, 1.0f);
                        else nd.curve = clampf ((float) d, -1.0f, 1.0f);
                    }
                }
            }
            else if (kind == "m" && idx >= 0 && idx < kMaxSlots && idx2 >= 0 && idx2 < 2)
            {
                auto& m = idx2 == 0 ? r.slots[(size_t) idx].ampMseg : r.slots[(size_t) idx].pitchMseg;
                if (k == "on") m.on = iv != 0;
                else if (k == "n") m.count = std::min (std::max (iv, 0), kMsegNodes);
                else if (k.size() >= 2 && (k[0] == 't' || k[0] == 'l' || k[0] == 'c') && k.substr (1).find_first_not_of ("0123456789") == std::string::npos)
                {
                    const int ni = std::atoi (k.c_str() + 1);
                    if (ni >= 0 && ni < kMsegNodes)
                    {
                        auto& nd = m.n[(size_t) ni];
                        if (k[0] == 't') nd.timeMs = clampf ((float) d, 0.0f, 20000.0f);
                        else if (k[0] == 'l') nd.level = clampf ((float) d, 0.0f, 1.0f);
                        else nd.curve = clampf ((float) d, -1.0f, 1.0f);
                    }
                }
            }
            else if ((kind == "R" || (kind == "r" && idx >= 0 && idx < kMaxSlots)) && idx2 >= 0 && idx2 < kRackSlots)
            {
                auto& rk = kind == "R" ? r.masterRack : r.slots[(size_t) idx].rack;
                rk.count = std::max (rk.count, idx2 + 1);
                auto& x = rk.slots[(size_t) idx2];
                if (k == "type") x.type = (FxType) std::min (std::max (iv, 0), (int) FxType::Count - 1);
                else if (k == "on") x.on = iv != 0;
                else if (k == "ir") x.irName = decodeToken (v);
                else if (k == "d")
                {
                    x.data.clear();
                    std::stringstream ds (v);
                    std::string tok;
                    while (std::getline (ds, tok, ',') && x.data.size() < 9000) x.data.push_back (std::strtof (tok.c_str(), nullptr));
                }
                else if (k == "mode") x.mode = std::min (std::max (iv, 0), 47);
                else if (k == "mix") x.mix = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "trim") x.trimDb = clampf ((float) d, -24.0f, 12.0f);
                else if (k.size() == 2 && k[0] == 'p' && k[1] >= '0' && k[1] < '0' + kFxParams) x.p[(size_t) (k[1] - '0')] = clampf ((float) d, 0.0f, 1.0f);
            }
            else if (kind == "f")
            {
                auto& f = r.fx;
                if (k == "lock") f.lock = iv != 0;
                else if (k == "dist") f.distOn = iv != 0;
                else if (k == "dmode") f.distMode = (DistMode) std::min (std::max (iv, 0), (int) DistMode::Count - 1);
                else if (k == "ddrive") f.distDriveDb = clampf ((float) d, 0.0f, 48.0f);
                else if (k == "dmix") f.distMix = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "eq") f.eqOn = iv != 0;
                else if (k == "shaper") f.shaperOn = iv != 0;
                else if (k == "shamt") f.shaperAmount = clampf ((float) d, 0.0f, 1.0f);
                else if (k == "shcurve") f.shaperCurve = clampf ((float) d, 0.1f, 8.0f);
                else if (k == "trans") f.transOn = iv != 0;
                else if (k == "tamt") f.transAmount = clampf ((float) d, -1.0f, 1.0f);
                else if (k == "final") f.finalOn = iv != 0;
                else if (k == "boost") f.bassBoostDb = clampf ((float) d, -12.0f, 12.0f);
                else if (k == "ceil") f.clipCeilingDb = clampf ((float) d, -24.0f, 0.0f);
                else if (k == "cdrive") f.clipDriveDb = clampf ((float) d, 0.0f, 24.0f);
            }
            else if (kind == "e" && idx >= 0 && idx < kEqBands)
            {
                auto& b = r.fx.eq[(size_t) idx];
                if (k == "on") b.on = iv != 0;
                else if (k == "type") b.type = std::min (std::max (iv, 0), (int) EqBand::Notch);
                else if (k == "freq") b.freq = clampf ((float) d, 10.0f, 20000.0f);
                else if (k == "gain") b.gainDb = clampf ((float) d, -24.0f, 24.0f);
                else if (k == "q") b.q = clampf ((float) d, 0.1f, 18.0f);
            }
        }
        if (isModLine && idx >= 0 && idx < kMaxSlots)
        {
            if (kind == "y")
            {
                if (pendingMod.param < SynCount) modAssign (r.slots[(size_t) idx].mod.synth, pendingMod.src, pendingMod.param, pendingMod.amount);
            }
            else if (idx2 >= 0 && idx2 < kRackSlots)
                modAssign (r.slots[(size_t) idx].rack.slots[(size_t) idx2].mods, pendingMod.src, pendingMod.param, pendingMod.amount);
        }
    }
    // racks saved before the newer filter, EQ, transient and comb: carry them over to the new effects
    auto migrate = [] (Rack& rk)
    {
        for (int i = 0; i < rk.count; ++i)
        {
            FxSlot& x = rk.slots[(size_t) i];
            const FxSlot old = x;
            auto lg = [] (float v, float lo, float hi) { return lo * std::pow (hi / lo, clampf (v, 0.0f, 1.0f)); };
            auto inv = [] (float hz, float lo, float hi) { return clampf (std::log (hz / lo) / std::log (hi / lo), 0.0f, 1.0f); };
            if (old.type == FxType::Filter)
            {
                x = makeFxSlot (FxType::Filters);
                x.on = old.on; x.mix = old.mix; x.trimDb = old.trimDb;
                for (int k = 0; k < 5; ++k) x.p[(size_t) k] = old.p[(size_t) k];
                static const int mode[5] = { 3, 3, 4, 5, 2 };
                static const float slope[5] = { 1.0f / 3.0f, 1.0f, 1.0f / 3.0f, 0.0f, 0.0f };
                const int m = std::min (std::max (old.mode, 0), 4);
                x.mode = mode[m]; x.p[5] = slope[m];
                x.data = { 0.0f };
            }
            else if (old.type == FxType::Eq)
            {
                x = makeFxSlot (FxType::Equalizer);
                x.on = old.on; x.mix = old.mix; x.trimDb = old.trimDb;
                using namespace fxextra;
                for (int k = 0; k < fxextra::kEqBands; ++k) x.data[(size_t) (k * kEqStride)] = 0.0f;
                eqSetBand (x.data, 0, EqLowShelf, lg (old.p[1], 30.0f, 300.0f), (old.p[0] * 2.0f - 1.0f) * 15.0f, 0.7f);
                eqSetBand (x.data, 1, EqBell, lg (old.p[3], 100.0f, 8000.0f), (old.p[2] * 2.0f - 1.0f) * 15.0f, lg (old.p[4], 0.3f, 6.0f));
                eqSetBand (x.data, 2, EqHighShelf, 5000.0f, (old.p[5] * 2.0f - 1.0f) * 15.0f, 0.7f);
            }
            else if (old.type == FxType::Equalizer && old.data.size() == 48)
                fxextra::eqUpgrade (x);
            else if (old.type == FxType::Transient)
            {
                x = makeFxSlot (FxType::TransientShaper);
                x.on = old.on; x.mix = old.mix; x.trimDb = old.trimDb;
                const float a = old.p[0] * 2.0f - 1.0f;
                x.p[0] = std::max (0.0f, a); x.p[1] = std::max (0.0f, -a) * 0.6f; x.p[2] = old.p[2];
            }
            else if (old.type == FxType::Comb)
            {
                x = makeFxSlot (FxType::Filters);
                x.on = old.on; x.mix = old.mix; x.trimDb = old.trimDb;
                x.mode = 1;
                x.p[0] = inv (lg (old.p[0], 30.0f, 1500.0f), 20.0f, 20000.0f);
                x.p[1] = old.p[1]; x.p[2] = 0.0f;
                x.data = { old.mode == 1 ? 1.0f : 0.0f };
            }
            fxextra::filtersUpgrade (x);
        }
    };
    for (auto& sl : r.slots) migrate (sl.rack);
    migrate (r.masterRack);
    p = r;
    return true;
}

bool writeWav24 (const std::string& path, const std::vector<float>& mono, int sampleRate)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (!f) return false;
    const uint32_t dataBytes = (uint32_t) mono.size() * 3;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes);
    std::fwrite ("WAVE", 1, 4, f);
    std::fwrite ("fmt ", 1, 4, f); w32 (16); w16 (1); w16 (1);
    w32 ((uint32_t) sampleRate); w32 ((uint32_t) sampleRate * 3); w16 (3); w16 (24);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (float v : mono)
    {
        const int32_t s = (int32_t) std::lround (clampf (v, -1.0f, 1.0f) * 8388607.0f);
        const uint8_t b[3] = { (uint8_t) (s & 0xFF), (uint8_t) ((s >> 8) & 0xFF), (uint8_t) ((s >> 16) & 0xFF) };
        std::fwrite (b, 1, 3, f);
    }
    std::fclose (f);
    return true;
}

} // namespace kf
