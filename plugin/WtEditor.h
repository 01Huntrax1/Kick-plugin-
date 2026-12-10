// Cetanu: the wavetable editor, ported from njohrr (GPL-3.0): waterfall of all frames, freehand drawing of the selected frame, 64 harmonic bars,
// frame operations, spectral tools (FFT), the Razor and file drop. The table is handed in and out as frames of 2048 samples.
#pragma once
#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace kfui
{
class WtEditor : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    WtEditor();
    ~WtEditor() override;
    void open (const std::vector<std::vector<float>>& frames, const juce::String& name);
    std::function<void (const std::vector<std::vector<float>>&)> onCommit;   // after every edit: the new frames
    std::function<void (const juce::String&)> onSave;                        // SAVE AS...: name chosen, the host writes the vault file
    std::function<void()> onClose;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    int frameCount() const;
    void selectFrame (int);
    void showRazor (bool);
    struct Impl;

private:
    std::unique_ptr<Impl> impl;
};
} // namespace kfui
