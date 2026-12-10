#include "WtView.h"
#include "njo/NjoTheme.h"
#include <cmath>

namespace kfui
{
void WtPreview::setTable (const std::shared_ptr<const kf::SampleData>& data, int frameSizeIndex)
{
    if (data == source && frameSizeIndex == fsIndex) return;
    source = data; fsIndex = frameSizeIndex;
    frames = data != nullptr && ! data->mono.empty() ? kf::wtFramesFromFile (data->mono, frameSizeIndex) : kf::wtDefaultFrames();
    repaint();
}

void WtPreview::drag (const juce::MouseEvent& e)
{
    const float p = juce::jlimit (0.0f, 1.0f, (float) e.x / (float) std::max (1, getWidth()));
    pos = p;
    if (onPos) onPos (p);
    repaint();
}

void WtPreview::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b0404));
    g.fillRoundedRectangle (b, 4.0f);
    g.setColour (njo::theme::line);
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 1.0f);
    const int n = (int) frames.size();
    if (n == 0) return;
    auto area = b.reduced (8.0f, 8.0f);
    const int shown = std::min (n, 40);
    const float depth = std::min (area.getHeight() * 0.45f, 8.0f * (float) shown);
    const float h = area.getHeight() - depth, w = area.getWidth() - depth * 0.6f;
    const int pts = 96;
    const float activeF = pos * (float) (n - 1);
    const int activeIdx = (int) std::lround (activeF);
    for (int k = 0; k < shown; ++k)
    {
        const int f = shown == n ? k : (int) std::lround ((float) k * (float) (n - 1) / (float) (shown - 1));
        const float z = shown > 1 ? (float) k / (float) (shown - 1) : 0.0f;   // 0 = back
        const float ox = area.getX() + (1.0f - z) * depth * 0.6f, oy = area.getY() + (1.0f - z) * depth;
        juce::Path p;
        const auto& fr = frames[(size_t) f];
        for (int i = 0; i < pts; ++i)
        {
            const float v = fr[(size_t) (i * (int) fr.size() / pts)];
            const float x = ox + w * (float) i / (float) (pts - 1), y = oy + h * 0.5f - v * h * 0.42f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        const bool active = std::abs (f - activeIdx) <= (n > shown ? n / shown / 2 : 0);
        g.setColour (active ? njo::theme::orange : njo::theme::dim.withAlpha (0.25f + 0.5f * z));
        g.strokePath (p, juce::PathStrokeType (active ? 1.8f : 1.0f));
    }
    g.setColour (njo::theme::dim);
    g.setFont (njo::theme::mono (10.0f));
    g.drawText (juce::String (n) + (n == 1 ? " FRAME" : " FRAMES"), getLocalBounds().reduced (6, 3), juce::Justification::bottomRight);
}
} // namespace kfui
