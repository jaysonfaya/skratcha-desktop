/* SKRATCHA Desktop: the window (tab bar, presets, size) around the MPC screen (TuiView). */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TuiView.h"

class EngineProcessor;

class SkratchaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SkratchaEditor (EngineProcessor&);
    ~SkratchaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    TuiView& screen() { return view; }
    float scale() const;

private:
    EngineProcessor& proc;
    TuiView view;
    std::vector<juce::Rectangle<float>> tabRects;
    juce::Rectangle<float> presetRect, sizeRect;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastLang = -1;
    void layoutBar();
    juce::Font barFont (float s) const;
    void showSizeMenu();
    void showPresetMenu();
    void timerCallback() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SkratchaEditor)
};
