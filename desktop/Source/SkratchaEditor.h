/* SKRATCHA Desktop: the window (tab bar, presets, size) around the MPC screen (TuiView). */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TuiView.h"

class EngineProcessor;

/* HANDY / PHONE: on/off, the QR code and the address of the phone web app */
class PhonePanel : public juce::Component, private juce::Timer
{
public:
    explicit PhonePanel (EngineProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void visibilityChanged() override;
    std::function<void()> onClose;
    juce::String url() const;
private:
    EngineProcessor& proc;
    juce::StringArray addrs;
    int pick = 0;
    bool failed = false;
    juce::Image qr;
    juce::String qrFor;
    void timerCallback() override;
    void refresh();
};

class SkratchaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SkratchaEditor (EngineProcessor&);
    ~SkratchaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    TuiView& screen() { return view; }
    void showPhone (bool on);
    float scale() const;

private:
    EngineProcessor& proc;
    TuiView view;
    PhonePanel phonePanel;
    std::vector<juce::Rectangle<float>> tabRects;
    juce::Rectangle<float> presetRect, sizeRect, phoneRect;
    int lastPhones = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastLang = -1;
    void layoutBar();
    juce::Font barFont (float s) const;
    void showSizeMenu();
    void showPresetMenu();
    void timerCallback() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SkratchaEditor)
};
