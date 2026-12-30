/* SKRATCHA Desktop: draws the MPC skin (plugin/skins/TUI.json + PNGs) 1:1 and operates it with the mouse.
 * The MPC touch UI vocabulary that SKRATCHA uses:
 *   Image          a picture
 *   Knob/FilmStrip frame = value; Vertical / Horizontal drag, AbsoluteRotaryKnob (the on-screen record) or a display
 *   Button         on/off picture; groups (n > 1): this button sets the value to its id; single: a toggle
 *   Label          Value = the engine's value text (translated in ENGLISH), Name = the parameter name
 *   IndexedEnabling/i/n/Parameter p   shown only while parameter p is on position i of n (layout, deck, era, language)
 * Desktop extras: the record labels turn continuously at the screen's frame rate (from the engine's exact record angle,
 * cross-faded between the 96 pre-rendered positions, so the light stays right); drag on the record = the hand (the record
 * stops under the mouse and follows it), release = the motor catches it; mouse wheel on the record = nudge; double click
 * on a knob = default value; the mouse wheel moves knobs and lists. */
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <vector>

class EngineProcessor;

class TuiView : public juce::Component, private juce::Timer
{
public:
    explicit TuiView (EngineProcessor& p);
    ~TuiView() override;
    static constexpr int W = 1280, H = 628;

    int numTabs() const { return (int) tabs.size(); }
    juce::String tabName (int t) const;
    void setTab (int t);
    int tab() const { return current; }
    void refresh() { repaint(); }
    bool loaded() const { return ! tabs.empty(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    struct Cond { int param, idx, n; };
    enum class Kind { Image, Knob, Button, Label };
    enum class Drag { None, Vertical, Horizontal, Rotary, XY };
    struct Prim
    {
        Kind kind = Kind::Image;
        juce::Rectangle<float> r;
        int param = -1, param2 = -1;                /* XY: param2 = the vertical one */
        juce::String image, onImage, offImage;
        int frames = 1;
        Drag drag = Drag::None;
        int buttonId = 0, buttonGroup = 1;
        bool nameLabel = false;
        float fontHeight = 14.0f;
        bool bold = true;
        juce::Colour colour { 0xffffffff };
        juce::Justification just { juce::Justification::centred };
    };
    struct Node
    {
        juce::Rectangle<float> r;
        std::vector<Cond> conds;
        bool ignoreMouse = false;
        int tapParam = -1;
        std::vector<Prim> prims;
        juce::String key;
        /* desktop: continuous record labels */
        int labelDeck = -1;          /* 0 A, 1 B, 2 the active deck; -1: not a label */
        int labelP1 = -1, labelP2 = -1;
        bool labelSecond = false;    /* the "O" strip: drawn by its first-strip partner */
        juce::String strip1, strip2;
        /* change tracking */
        std::vector<float> last;
        juce::String lastText;
    };
    struct Tab { juce::String name; std::vector<Node> nodes; };

    EngineProcessor& proc;
    std::vector<Tab> tabs;
    int current = 0;
    std::map<juce::String, juce::Image> images;
    std::map<juce::String, int> resources;   /* file name -> BinaryData index */
    juce::Typeface::Ptr face;
    int langParam = -1, jogParam = -1;
    std::vector<int> condParams;
    std::vector<float> condLast;
    uint32_t lastChanges = 0;
    int tick = 0;
    double labelAngle[3] = { -1, -1, -1 };

    /* the gesture in progress */
    int dragNode = -1, dragPrim = -1;
    float dragStartValue = 0, dragStartAngle = 0;
    juce::Point<float> dragStart;
    bool dragMoved = false, holdingRecord = false;
    float wheelRows = 0.0f;                         /* mouse wheel on a list: what is left of a row */
    int carryParam = -1, scrollXParam = -1;         /* browser: a pad shows that something is being carried */
    juce::String carryText;
    juce::String bubble;
    juce::Point<float> bubbleAt;

    void load();
    const juce::Image& image (const juce::String& name);
    bool visible (const Node& n) const;
    float value (int param) const;
    void drawPrim (juce::Graphics& g, const Node& n, const Prim& p);
    void drawLabel (juce::Graphics& g, const Node& n, const Prim& p);
    int hit (juce::Point<float> pos, int& primOut) const;
    void sendXY (const Prim& p, juce::Point<float> pos);
    juce::String textUnder (juce::Point<float> pos) const;
    float angleAt (const Prim& p, juce::Point<float> pos) const;
    juce::Font font (float h) const;
    void timerCallback() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuiView)
};
