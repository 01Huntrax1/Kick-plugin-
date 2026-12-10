// Cetanu: the table editor of the Filter Table effect, after the table editor of njohrr (GPL-3.0): the frames of the table (256 points, -1..1)
// are drawn with the mouse along the frequency axis around the cutoff. Frame strip, generators, edit tools, copy / paste, undo, all-frames switch,
// file drop (wavetable as spectrum, Shift: as plain curves).
#pragma once
#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace kfui
{
class FtEditor : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    FtEditor();
    ~FtEditor() override;
    // table: frames * 256 values; range = octaves the frame covers (for the grid), law 0 linear / 1 dB (for the gain curve drawn behind)
    void open (const std::vector<float>& table, float rangeOctaves, int law, const juce::String& title);
    std::function<void (const std::vector<float>&)> onCommit;       // after every edit
    std::function<void (const juce::String&)> onSave;               // SAVE AS...: the host writes the vault file
    std::function<void (bool asSpectrum)> onVault;                  // FILE > from the Sound Vault
    std::function<void (const std::vector<float>&)> onClose;
    void setPosition (float p);                                     // the FRAME knob of the effect: highlights that frame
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
    struct Impl;

private:
    std::unique_ptr<Impl> impl;
};
} // namespace kfui
