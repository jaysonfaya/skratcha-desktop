/* SKRATCHA Desktop: the window (tab bar, presets, size) around the MPC screen (TuiView). */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TuiView.h"
#include <array>
#include <vector>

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

/* MIDI: the last scratches as MIDI - drag them into the DAW, save them, what is what */
class MidiPanel : public juce::Component, private juce::Timer
{
public:
    explicit MidiPanel (EngineProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void visibilityChanged() override;
    std::function<void()> onClose;
private:
    EngineProcessor& proc;
    int scratches = 0, points = 0;
    double seconds = 0.0;
    juce::String portName;
    int sent = 0, back = 0;
    bool port = false, any = false, dragging = false, over = false;
    juce::String note;
    std::vector<std::array<float, 3>> curve;                    /* time, way (turns), 1 = hand on / 0 = off */
    std::vector<std::array<float, 2>> cuts;
    size_t lastSize = 0;
    void timerCallback() override;
    void refresh();
};

class SkratchaEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit SkratchaEditor (EngineProcessor&);
    ~SkratchaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    TuiView& screen() { return view; }
    void showPhone (bool on);
    void showMidi (bool on);
    float scale() const;

private:
    EngineProcessor& proc;
    TuiView view;
    PhonePanel phonePanel;
    MidiPanel midiPanel;
    std::vector<juce::Rectangle<float>> tabRects;
    juce::Rectangle<float> presetRect, sizeRect, phoneRect, midiRect;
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
