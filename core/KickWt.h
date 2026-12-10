// Cetanu: the wavetable oscillator of the synth layers. The tables, the reading (mip levels, three morph modes), the 27 warp modes, the
// tone control and the unison are ported from the Wavetable source of njohrr (GPL-3.0). A table is up to 256 frames of 2048 samples; for every frame
// there are band limited copies (mip levels) so that no pitch aliases. JUCE free.
#pragma once
#include <array>
#include <memory>
#include <vector>

namespace kf
{
struct SampleData;

constexpr int kWtLen = 2048, kWtMaxFrames = 256, kWtLevels = 9;
constexpr int kWtFrameSizeCount = 5;
extern const int kWtFrameSizes[kWtFrameSizeCount];           // 256, 512, 1024, 2048, 4096: how a file is cut into frames
constexpr int kWtWarpModes = 27;                              // 0 = off
const char* wtWarpName (int mode);
bool wtIsPhaseWarp (int mode);                                // acts on the read phase (else on the amplitude)
const char* wtMorphName (int mode);                           // 0 Fade, 1 Smooth, 2 Stepped

using WtFrame = std::vector<float>;                           // kWtLen samples

struct WtTable
{
    int frames = 0;
    std::array<std::vector<float>, kWtLevels> level;          // level[l]: frames * (kWtLen >> l) samples
    const float* cycle (int l, int f) const { return level[(size_t) l].data() + (size_t) f * (size_t) (kWtLen >> l); }
};

// frames of a mono file: its length / frame size frames (at most 256), each resampled to 2048 samples, DC removed; a file that is shorter
// than one frame becomes one frame
std::vector<WtFrame> wtFramesFromFile (const std::vector<float>& mono, int frameSizeIndex);
int wtAutoFrameSizeIndex (size_t length);                     // 3 (2048) or 4 (4096) when the length is a multiple of it, else the size that fits
std::shared_ptr<const WtTable> wtBuild (const std::vector<WtFrame>& frames);
std::vector<WtFrame> wtDefaultFrames();                       // sine - triangle - saw - square, used when a layer has no table
std::shared_ptr<const SampleData> wtToSample (const std::vector<WtFrame>& frames);   // frames one after the other, frame size index 3
// the table of a layer: built from the file data, remembered while the data stays alive
std::shared_ptr<const WtTable> wtPrepare (const std::shared_ptr<const SampleData>& data, int frameSizeIndex);

struct WtParams
{
    int morph = 0;                 // 0 fade, 1 smooth (cubic over four frames), 2 stepped
    float tone = 1.0f;             // 1 = full band, lower = the table is read from darker mip levels
    int uni = 1;                   // 1 .. 7 voices
    float detune = 0.25f;          // 0 .. 1 = 0 .. 50 cents between the outermost voices
    float blend = 0.5f;            // level of the outer voices against the middle one
    int mode[3] = { 0, 0, 0 };     // warp modes
};

class WtOsc
{
public:
    WtOsc (std::shared_ptr<const WtTable> t, const WtParams& p, double startPhase);
    // one sample at freq (Hz) with the table position pos (0..1) and the three warp amounts (0..1)
    float step (double sr, double freq, float pos, const float amount[3]);

private:
    std::shared_ptr<const WtTable> table;
    WtParams prm;
    std::array<double, 7> phase {}, ratio {};
    float dcIn = 0.0f, dcOut = 0.0f;
};
} // namespace kf
