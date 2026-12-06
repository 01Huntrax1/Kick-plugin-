// kickgen: render kicks from the command line.
//   kickgen --style Rawstyle --seed 42 --bpm 150 --chaos 0.3 --out kick.wav [--stems dir]
//   kickgen --list
#include "KickCore.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

int main (int argc, char** argv)
{
    std::string style = "Rawstyle", out = "kick.wav", stemsDir;
    uint32_t seed = 1;
    float bpm = -1.0f, chaos = 0.0f;
    int sr = 44100;

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&] () -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--list")
        {
            for (int s = 0; s < kf::styleCount(); ++s) std::printf ("%s\n", kf::styleName (s));
            return 0;
        }
        else if (a == "--style") style = next();
        else if (a == "--seed") seed = (uint32_t) std::strtoul (next(), nullptr, 10);
        else if (a == "--bpm") bpm = (float) std::atof (next());
        else if (a == "--chaos") chaos = (float) std::atof (next());
        else if (a == "--sr") sr = std::atoi (next());
        else if (a == "--out") out = next();
        else if (a == "--stems") stemsDir = next();
        else { std::fprintf (stderr, "unknown argument: %s\n", a.c_str()); return 2; }
    }

    int idx = -1;
    for (int s = 0; s < kf::styleCount(); ++s)
        if (style == kf::styleName (s)) idx = s;
    if (idx < 0) { std::fprintf (stderr, "unknown style '%s' (try --list)\n", style.c_str()); return 2; }

    kf::KickPatch p = kf::makeStylePatch (idx, seed);
    if (chaos > 0.0f) kf::randomize (p, seed + 1, chaos);
    if (bpm > 0.0f) p.bpm = bpm;

    kf::RenderStats st;
    const auto kick = kf::renderKick (p, sr, &st);
    if (!kf::writeWav24 (out, kick, sr)) { std::fprintf (stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::printf ("%s: style=%s seed=%u bpm=%.1f len=%d samples peak=%.3f gain=%+.1f dB clipped=%d\n",
                 out.c_str(), kf::styleName (idx), seed, p.bpm, st.lengthSamples, st.peak, st.gainAppliedDb, st.clippedSamples);

    if (!stemsDir.empty())
    {
        const auto stems = kf::renderStems (p, sr);
        for (size_t i = 0; i < stems.size(); ++i)
        {
            if (stems[i].empty()) continue;
            const std::string path = stemsDir + "/part" + std::to_string (i + 1) + "_" + kf::roleName (p.slots[i].role) + ".wav";
            kf::writeWav24 (path, stems[i], sr);
            std::printf ("  stem %s\n", path.c_str());
        }
    }
    return 0;
}
