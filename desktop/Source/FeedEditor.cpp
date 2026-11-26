/* SKRATCHA FEED Desktop: a small window in the SKRATCHA look. Channel FEED 1..4, Live Mode (REPLACE / ALWAYS DRY),
 * Feed Level, status and input meter. Put FEED as an insert on any track (or the master); SKRATCHA's LIVE tab records,
 * grabs or scratches it. Both find each other through shared memory, also across DAWs on the same computer. */
#include "EngineProcessor.h"
#include <cmath>

namespace
{
const juce::Colour kAmber (0xffffb52e), kBg (0xff121214), kPanel (0xff1c1c20), kText (0xffe8e9ec), kMuted (0xff8a8a90);

class FeedEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FeedEditor (EngineProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
    {
        pLevel = proc.paramIndex ("Feed Level"); pChan = proc.paramIndex ("Channel"); pMode = proc.paramIndex ("Live Mode");
        pStatus = proc.paramIndex ("Status"); pMeter = proc.paramIndex ("Input");
        setResizable (true, true);
        getConstrainer()->setFixedAspectRatio (560.0 / 300.0);
        setResizeLimits (420, 225, 1120, 600);
        float sc = juce::jlimit (0.75f, 2.0f, proc.uiScale.load() > 0 ? proc.uiScale.load() : 1.0f);
        setSize (juce::roundToInt (560 * sc), juce::roundToInt (300 * sc));
        startTimerHz (30);
    }
    ~FeedEditor() override { stopTimer(); }

    void resized() override { proc.uiScale = getWidth() / 560.0f; }

    juce::Rectangle<float> R (float x, float y, float w, float h) const { const float s = getWidth() / 560.0f; return { x * s, y * s, w * s, h * s }; }
    juce::Font F (float h, bool bold = true) const { return juce::Font (juce::FontOptions (h * getWidth() / 560.0f, bold ? juce::Font::bold : juce::Font::plain)); }

    void paint (juce::Graphics& g) override
    {
        const float s = getWidth() / 560.0f;
        g.fillAll (kBg);
        g.setColour (kAmber); g.setFont (F (28)); g.drawText ("SKRATCHA FEED", R (24, 14, 360, 36), juce::Justification::centredLeft);
        g.setColour (kMuted); g.setFont (F (12, false)); g.drawText ("JJ DA PLUG", R (24, 46, 200, 16), juce::Justification::centredLeft);
        /* channel */
        g.setColour (kMuted); g.setFont (F (13)); g.drawText ("KANAL / CHANNEL", R (24, 78, 300, 18), juce::Justification::centredLeft);
        const int ch = proc.engine().getInt (pChan);
        for (int i = 0; i < 4; ++i)
        {
            auto r = R (24 + i * 92.0f, 98, 84, 46);
            g.setColour (i == ch ? kAmber : kPanel); g.fillRoundedRectangle (r, 8 * s);
            g.setColour (i == ch ? juce::Colour (0xff111111) : kText); g.setFont (F (18)); g.drawText ("FEED " + juce::String (i + 1), r, juce::Justification::centred);
        }
        /* live mode */
        g.setColour (kMuted); g.setFont (F (13)); g.drawText ("LIVE MODE", R (24, 156, 300, 18), juce::Justification::centredLeft);
        const int md = proc.engine().getInt (pMode);
        const char* modes[2] = { "REPLACE", "ALWAYS DRY" };
        for (int i = 0; i < 2; ++i)
        {
            auto r = R (24 + i * 184.0f, 176, 176, 40);
            g.setColour (i == md ? kAmber : kPanel); g.fillRoundedRectangle (r, 8 * s);
            g.setColour (i == md ? juce::Colour (0xff111111) : kText); g.setFont (F (16)); g.drawText (modes[i], r, juce::Justification::centred);
        }
        /* level */
        g.setColour (kMuted); g.setFont (F (13)); g.drawText ("FEED LEVEL", R (404, 78, 132, 18), juce::Justification::centred);
        auto lr = R (444, 100, 52, 116);
        g.setColour (kPanel); g.fillRoundedRectangle (lr, 8 * s);
        const float v = proc.engine().getNormalised (pLevel);
        auto knob = lr.reduced (6 * s); knob.setHeight (16 * s); knob.setY (lr.getBottom() - 6 * s - 16 * s - v * (lr.getHeight() - 28 * s));
        g.setColour (kAmber); g.fillRoundedRectangle (knob, 4 * s);
        g.setColour (kText); g.setFont (F (15)); g.drawText (proc.text (pLevel) + " dB", R (404, 218, 132, 20), juce::Justification::centred);
        /* status + meter */
        auto sr = R (24, 236, 512, 48);
        g.setColour (kPanel); g.fillRoundedRectangle (sr, 8 * s);
        g.setColour (kText); g.setFont (F (15)); g.drawText (proc.text (pStatus), sr.reduced (12 * s, 0).withTrimmedRight (150 * s), juce::Justification::centredLeft);
        const float m = juce::jlimit (0.0f, 1.0f, proc.engine().getNormalised (pMeter));
        auto mr = juce::Rectangle<float> (sr.getRight() - 150 * s, sr.getCentreY() - 6 * s, 136 * s, 12 * s);
        g.setColour (juce::Colour (0xff2a2a30)); g.fillRoundedRectangle (mr, 3 * s);
        g.setColour (m > 0.9f ? juce::Colours::red : kAmber); g.fillRoundedRectangle (mr.withWidth (mr.getWidth() * m), 3 * s);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        for (int i = 0; i < 4; ++i) if (R (24 + i * 92.0f, 98, 84, 46).contains (p)) { proc.setFromUi (pChan, i / 3.0f); repaint(); return; }
        for (int i = 0; i < 2; ++i) if (R (24 + i * 184.0f, 176, 176, 40).contains (p)) { proc.setFromUi (pMode, (float) i); repaint(); return; }
        if (R (444, 100, 52, 116).contains (p)) { dragLevel = true; startV = proc.engine().getNormalised (pLevel); startY = p.y; proc.gestureBegin (pLevel); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragLevel) return;
        proc.setFromUi (pLevel, juce::jlimit (0.0f, 1.0f, startV + (startY - e.position.y) / (90.0f * getWidth() / 560.0f)));
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragLevel) proc.gestureEnd (pLevel); dragLevel = false; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (R (444, 100, 52, 116).contains (e.position)) { const auto& pr = proc.engine().param (pLevel); proc.setFromUi (pLevel, pr.toNormalised (pr.def)); repaint(); }
    }
    void timerCallback() override
    {
        const juce::String t = proc.text (pStatus);
        const float m = proc.engine().getNormalised (pMeter);
        if (t != lastStatus || std::fabs (m - lastMeter) > 0.004f) { lastStatus = t; lastMeter = m; repaint(); }
    }

private:
    EngineProcessor& proc;
    int pLevel = -1, pChan = -1, pMode = -1, pStatus = -1, pMeter = -1;
    bool dragLevel = false;
    float startV = 0, startY = 0, lastMeter = -1;
    juce::String lastStatus;
};
}

juce::AudioProcessorEditor* createSkrEditor (EngineProcessor& p) { return new FeedEditor (p); }
