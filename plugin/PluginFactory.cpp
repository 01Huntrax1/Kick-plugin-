#include "PluginFactory.h"

#include "KickCore.h"
#include "KickFxExtra.h"
#include "NjoFactorySamples.h"
#include "NjoFactoryWavetables.h"
#include "NjoManagerStore.h"

#include <algorithm>
#include <cmath>

namespace cetanu
{
namespace
{
constexpr double kRate = 44100.0;
constexpr int kKicksPerStyle = 4;      // also the number of factory presets per style
constexpr int kLayerSeeds = 2;

struct Entry { juce::String folder, name; std::vector<float> audio; };

std::vector<float> normalised (std::vector<float> v, float peak = 0.9f)
{
    float m = 0.0f;
    for (float x : v) m = std::max (m, std::fabs (x));
    if (m > 1e-5f) for (float& x : v) x *= peak / m;
    return v;
}

juce::String two (int n) { return n < 10 ? "0" + juce::String (n) : juce::String (n); }

// Cetanu's own factory samples: whole kicks per style and the single layers of those kicks per role
std::vector<Entry> makeCetanuSamples()
{
    std::vector<Entry> out;
    for (int s = 0; s < kf::styleCount(); ++s)
    {
        if (s == kf::freeBuildIndex()) continue;
        const juce::String style (kf::styleName (s));
        for (int k = 1; k <= kKicksPerStyle; ++k)
            out.push_back ({ "Kicks/" + style, style + " " + two (k), normalised (kf::renderKick (kf::makeStylePatch (s, (uint32_t) k), kRate)) });
    }
    for (int s = 0; s < kf::styleCount(); ++s)
    {
        if (s == kf::freeBuildIndex()) continue;
        const juce::String style (kf::styleName (s));
        int counter[(int) kf::Role::Count] = {};
        for (int k = 1; k <= kLayerSeeds; ++k)
        {
            auto patch = kf::makeStylePatch (s, (uint32_t) k);
            const auto stems = kf::renderStems (patch, kRate);
            for (size_t i = 0; i < stems.size(); ++i)
            {
                const auto& slot = patch.slots[i];
                if (! slot.active || slot.mute || stems[i].empty()) continue;
                float m = 0.0f;
                for (float x : stems[i]) m = std::max (m, std::fabs (x));
                if (m < 1e-4f) continue;
                const int r = (int) slot.role;
                const juce::String role (kf::roleName (slot.role));
                out.push_back ({ "Layers/" + role, style + " " + role + " " + two (++counter[r]), normalised (stems[i]) });
            }
        }
    }
    // impulse responses for the Convolution effect (appended: older installs get them on the next start)
    static const char* const roomNames[8] = { "Room", "Hall", "Plate", "Cathedral", "Chamber", "Reverse", "Gated", "Ambience" };
    static const char* const sizeNames[3] = { "Small", "Medium", "Large" };
    for (int m = 0; m < 8; ++m)
        for (int z = 0; z < 3; ++z)
        {
            const float size = 0.2f + 0.35f * (float) z;
            out.push_back ({ "Impulses", juce::String (roomNames[m]) + " " + sizeNames[z],
                             normalised (kf::fxextra::generateIr (m, size, 0.35f + 0.25f * (float) z, 0.55f - 0.2f * (float) z, 0.8f, kRate)) });
        }
    return out;
}

int installCetanuSamples (const juce::File& root)
{
    auto dir = root.getChildFile ("Samples").getChildFile ("Factory");
    auto marker = dir.getChildFile (".cetanu-1");
    const size_t covered = marker.existsAsFile() ? (size_t) marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : 0u;
    auto all = makeCetanuSamples();
    if (covered >= all.size() || ! dir.createDirectory()) return 0;
    int n = 0;
    for (size_t i = covered; i < all.size(); ++i)
    {
        auto d = dir.getChildFile (all[i].folder);
        auto f = d.getChildFile (all[i].name + ".wav");
        if (d.createDirectory() && ! f.existsAsFile() && kf::writeWav24 (f.getFullPathName().toStdString(), all[i].audio, (int) kRate)) ++n;
    }
    marker.replaceWithText (juce::String ((int) all.size()) + "\nnumber of Cetanu factory samples installed; delete this file to install them again\n");
    return n;
}

int installCetanuPresets (const juce::File& root)
{
    auto dir = root.getChildFile ("Presets").getChildFile ("Factory");
    auto marker = dir.getChildFile (".cetanu-1");
    int total = 0;
    for (int s = 0; s < kf::styleCount(); ++s) if (s != kf::freeBuildIndex()) total += kKicksPerStyle;
    const int covered = marker.existsAsFile() ? marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : 0;
    if (covered >= total || ! dir.createDirectory()) return 0;

    njo::mgr::Store store (root);
    int index = 0, n = 0;
    for (int s = 0; s < kf::styleCount(); ++s)
    {
        if (s == kf::freeBuildIndex()) continue;
        const juce::String style (kf::styleName (s));
        for (int k = 1; k <= kKicksPerStyle; ++k, ++index)
        {
            if (index < covered) continue;
            njo::mgr::PresetRec r;
            r.name = style + " " + two (k);
            r.folder = "Factory/" + style;
            r.saved = (juce::int64) juce::Time::currentTimeMillis();
            r.kf = juce::String (kf::serializePatch (kf::makeStylePatch (s, (uint32_t) k)));
            if (store.presetSave (r, {}).isNotEmpty()) ++n;
        }
    }
    marker.replaceWithText (juce::String (total) + "\nnumber of Cetanu factory presets installed; delete this file to install them again\n");
    return n;
}
} // namespace

int installFactory (const juce::File& root)
{
    int n = 0;
    n += njo::installFactorySamples (root);
    n += njo::installFactoryWavetables (root);
    n += installCetanuSamples (root);
    n += installCetanuPresets (root);
    root.getChildFile ("Samples").getChildFile ("User").createDirectory();   // the place for your own files
    root.getChildFile ("Presets").getChildFile ("User").createDirectory();
    return n;
}
} // namespace cetanu
