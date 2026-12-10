// Cetanu: the wavetable views of the synth page. WtPreview draws the table as a waterfall with the playing position; drag in it to move the position.
#pragma once
#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "KickCore.h"
#include "KickWt.h"

namespace kfui
{
class WtPreview : public juce::Component
{
public:
    std::function<void (float)> onPos;                 // dragged position 0..1
    std::function<void()> onOpen;                      // double click: open the editor
    void setTable (const std::shared_ptr<const kf::SampleData>& data, int frameSizeIndex);
    void setPos (float p) { if (std::fabs (p - pos) > 1e-4f) { pos = p; repaint(); } }
    int frameCount() const { return (int) frames.size(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { drag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { drag (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onOpen) onOpen(); }

private:
    void drag (const juce::MouseEvent&);
    std::shared_ptr<const kf::SampleData> source;
    int fsIndex = -1;
    std::vector<kf::WtFrame> frames;
    float pos = 0.0f;
};
} // namespace kfui
