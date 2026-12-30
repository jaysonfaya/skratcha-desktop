/* SKRATCHA Desktop: the MPC skin on the desktop. See TuiView.h. */
#include "TuiView.h"
#include "EngineProcessor.h"
#include "SkinData.h"
#include <algorithm>
#include <cmath>

static const char* kFace = "TitilliumWeb-Bold.ttf";

TuiView::TuiView (EngineProcessor& p) : proc (p)
{
    setOpaque (true);
    for (int i = 0; i < SkinData::namedResourceListSize; ++i) resources[juce::String (SkinData::originalFilenames[i])] = i;
    if (auto it = resources.find (kFace); it != resources.end())
    {
        int sz = 0;
        if (auto* d = SkinData::getNamedResource (SkinData::namedResourceList[it->second], sz))
            face = juce::Typeface::createSystemTypefaceFor (d, (size_t) sz);
    }
    langParam = proc.paramIndex ("Language");
    jogParam = proc.paramIndex ("Platter");
    carryParam = proc.paramIndex ("Load Pad 1");
    scrollXParam = proc.paramIndex ("Browser X");
    load();
    startTimerHz (60);
}

TuiView::~TuiView() { stopTimer(); if (holdingRecord) proc.engine().desktopCommand (1, 0.0); }

juce::Font TuiView::font (float h) const
{
    if (face != nullptr) return juce::Font (juce::FontOptions (face).withHeight (h));
    return juce::Font (juce::FontOptions (h, juce::Font::bold));
}

const juce::Image& TuiView::image (const juce::String& name)
{
    auto it = images.find (name);
    if (it != images.end()) return it->second;
    juce::Image img;
    if (auto r = resources.find (name); r != resources.end())
    {
        int sz = 0;
        if (auto* d = SkinData::getNamedResource (SkinData::namedResourceList[r->second], sz))
            img = juce::ImageFileFormat::loadFrom (d, (size_t) sz);
    }
    return images[name] = img;
}

static juce::Rectangle<float> rectOf (const juce::var& b)
{
    auto t = juce::StringArray::fromTokens (b.toString(), " ", "");
    if (t.size() < 4) return {};
    return { t[0].getFloatValue(), t[1].getFloatValue(), t[2].getFloatValue(), t[3].getFloatValue() };
}
static int paramOf (const juce::String& handleValue)   /* "Parameter 112" -> 112 */
{
    return handleValue.startsWith ("Parameter ") ? handleValue.fromFirstOccurrenceOf (" ", false, false).getIntValue() : -1;
}
static juce::Justification justOf (const juce::String& j)
{
    int f = 0;
    if (j.contains ("left")) f |= juce::Justification::left;
    else if (j.contains ("right")) f |= juce::Justification::right;
    else f |= juce::Justification::horizontallyCentred;
    if (j.contains ("top")) f |= juce::Justification::top;
    else if (j.contains ("bottom")) f |= juce::Justification::bottom;
    else f |= juce::Justification::verticallyCentred;
    return juce::Justification (f);
}

void TuiView::load()
{
    auto r = resources.find ("TUI.json");
    if (r == resources.end()) return;
    int sz = 0;
    auto* d = SkinData::getNamedResource (SkinData::namedResourceList[r->second], sz);
    auto root = juce::JSON::parse (juce::String::fromUTF8 (d, sz));
    auto page = root["pageData"];
    std::map<juce::String, juce::var> defs;
    if (auto* arr = page["componentDefinitions"]["localComponentDefinitions"].getArray())
        for (auto& x : *arr) defs[x["key"].toString()] = x["value"];
    const int nParams = proc.numEngineParams();
    auto validParam = [nParams] (int p) { return p >= 0 && p < nParams ? p : -1; };

    auto makePrim = [&] (const juce::var& cd, juce::Rectangle<float> r, const std::map<juce::String, int>& map, Prim& out) -> bool
    {
        const juce::String type = cd["type"].toString();
        auto data = cd["data"];
        auto hp = [&] (const juce::String& h) { auto it = map.find (h); return it != map.end() ? it->second : -1; };
        out.r = r;
        if (type == "Image") { out.kind = Kind::Image; out.image = data["image"].toString(); return out.image.isNotEmpty(); }
        if (type == "XYPad")
        {
            const int px = hp (data["xPositionHandle"].toString()), py = hp (data["yPositionHandle"].toString());
            if (px >= 0 && py >= 0 && proc.engine().param (px).name != "Touch X")
            {   /* a finger field of the browser: the position itself goes to the engine */
                out.kind = Kind::Knob; out.frames = 1; out.drag = Drag::XY; out.param = px; out.param2 = py;
                return true;
            }
            /* the finger field over the record: the mouse turns the platter (exact angle, held until let go) */
            out.kind = Kind::Knob; out.image = {}; out.frames = 1; out.drag = Drag::Rotary; out.param = proc.paramIndex ("Platter");
            return true;
        }
        if (type == "Knob")
        {
            out.kind = Kind::Knob; out.image = data["filmStrip"].toString(); out.frames = juce::jmax (1, (int) data["numFrames"]);
            out.param = hp (data["handleName"].toString());
            const juce::String o = data["dragOrientation"].toString();
            out.drag = o == "Horizontal" ? Drag::Horizontal : o == "AbsoluteRotaryKnob" ? Drag::Rotary : Drag::Vertical;
            return true;
        }
        if (type == "Button")
        {
            out.kind = Kind::Button; out.onImage = data["onImage"].toString(); out.offImage = data["offImage"].toString();
            out.buttonId = (int) data["buttonId"]; out.buttonGroup = juce::jmax (1, (int) data["numButtonsInGroup"]);
            out.param = hp (data["handleName"].toString());
            return true;
        }
        if (type == "Label")
        {
            out.kind = Kind::Label; out.param = hp (data["handleName"].toString());
            out.nameLabel = data["type"].toString() == "Name";
            auto ts = data["textStyle"];
            out.fontHeight = (float) (double) ts["font"]["height"];
            out.bold = ts["font"]["style"].toString() != "Regular";
            out.colour = juce::Colour ((juce::uint32) ts["colour"].toString().getHexValue64());
            out.just = justOf (ts["justification"].toString());
            return true;
        }
        return false;   /* Focus: nothing to draw on the desktop */
    };

    if (auto* tarr = page["tabs"].getArray())
        for (auto& t : *tarr)
        {
            Tab tab;
            tab.name = t["tabName"].toString();
            auto top = defs[t["componentName"].toString()];
            if (auto* comps = top["componentsData"].getArray())
                for (auto& c : *comps)
                {
                    Node n;
                    auto b = c["bounds"];
                    n.r = rectOf (b["bounds"]);
                    if (auto* inv = b["additionalInvalidatingHandles"].getArray())
                        for (auto& h : *inv)
                        {
                            auto parts = juce::StringArray::fromTokens (h.toString(), "/", "");
                            if (parts.size() == 4 && parts[0] == "IndexedEnabling")
                                n.conds.push_back ({ validParam (paramOf (parts[3])), parts[1].getIntValue(), juce::jmax (1, parts[2].getIntValue()) });
                        }
                    std::map<juce::String, int> map;
                    if (auto* m = c["handle remapping"]["map"].getArray())
                        for (auto& kv : *m) map[kv["key"].toString()] = validParam (paramOf (kv["value"].toString()));
                    const bool hideInvalid = b["showWhenDataModelInvalid"].toString() == "Hide";
                    auto cd = c["componentData"];
                    const juce::String type = cd["type"].toString();
                    n.key = type;
                    auto def = defs.find (type);
                    if (def == defs.end())
                    {
                        Prim p;
                        if (makePrim (cd, n.r, map, p)) n.prims.push_back (p);
                    }
                    else
                    {
                        auto v = def->second;
                        n.ignoreMouse = (bool) v["ignoreMousePresses"];
                        if (auto* acts = v["actions"].getArray())
                            for (auto& a : *acts)
                                if (a["handler"].toString() == "Toggle Switch" && a["handleName"].toString() == "Tap")
                                    if (auto it = map.find ("Tap"); it != map.end()) n.tapParam = it->second;
                        if (auto* sub = v["componentsData"].getArray())
                            for (auto& sc : *sub)
                            {
                                Prim p;
                                auto rr = rectOf (sc["bounds"]["bounds"]);
                                if (sc["bounds"]["whenVisible"].toString() == "WhenFocussed") continue;
                                if (makePrim (sc["componentData"], rr.translated (n.r.getX(), n.r.getY()), map, p)) n.prims.push_back (p);
                            }
                    }
                    if (n.prims.empty()) continue;
                    bool valid = true;
                    for (auto& p : n.prims) if (p.kind != Kind::Image && p.param < 0) valid = false;
                    if (! valid && hideInvalid) continue;
                    /* desktop: the record labels (A/B/centre, 10 eras, two strips of 48 positions each) */
                    if (n.prims.size() == 1 && n.prims[0].kind == Kind::Knob && n.prims[0].param >= 0 && n.key.startsWith ("skLabel"))
                    {
                        const juce::String nm = proc.engine().param (n.prims[0].param).name;
                        const bool second = nm.contains ("Label2");
                        n.labelDeck = nm.startsWith ("A ") ? 0 : nm.startsWith ("B ") ? 1 : 2;
                        n.labelSecond = second;
                        const juce::String style = nm.fromLastOccurrenceOf (" ", false, false);
                        const juce::String prefix = nm.upToFirstOccurrenceOf ("Label", false, false);
                        n.labelP1 = proc.paramIndex ((prefix + "Label " + style).toStdString());
                        n.labelP2 = proc.paramIndex ((prefix + "Label2 " + style).toStdString());
                        const juce::String fs = n.prims[0].image;   /* sk_label3_f49.png / sk_label3o_f49.png */
                        n.strip1 = second ? fs.replace ("o_f", "_f") : fs;
                        n.strip2 = second ? fs : fs.replace ("_f", "o_f");
                    }
                    for (auto& cnd : n.conds)
                        if (cnd.param >= 0 && std::find (condParams.begin(), condParams.end(), cnd.param) == condParams.end()) condParams.push_back (cnd.param);
                    tab.nodes.push_back (std::move (n));
                }
            tabs.push_back (std::move (tab));
        }
    condLast.assign (condParams.size(), -1.0f);
}

juce::String TuiView::tabName (int t) const
{
    if (t < 0 || t >= (int) tabs.size()) return {};
    const bool en = langParam >= 0 && proc.engine().getInt (langParam) == 1;
    const juce::String n = tabs[(size_t) t].name;   /* "LERNEN / LEARN": the desktop shows the language's half */
    if (n.contains (" / ")) return en ? n.fromFirstOccurrenceOf (" / ", false, false) : n.upToFirstOccurrenceOf (" / ", false, false);
    return n;
}

void TuiView::setTab (int t)
{
    current = juce::jlimit (0, juce::jmax (0, numTabs() - 1), t);
    for (auto& n : tabs[(size_t) current].nodes) { n.last.clear(); n.lastText = {}; }
    repaint();
}

float TuiView::value (int param) const { return param >= 0 ? proc.engine().getNormalised (param) : 0.0f; }

bool TuiView::visible (const Node& n) const
{
    for (auto& c : n.conds)
    {
        if (c.param < 0) return false;
        const int pos = c.n > 1 ? juce::roundToInt (value (c.param) * (float) (c.n - 1)) : 0;
        if (pos != c.idx) return false;
    }
    return true;
}

void TuiView::drawLabel (juce::Graphics& g, const Node& n, const Prim& p)
{
    /* the shown era turns: its label parameters are non-zero; draw the exact angle between two of the 96 positions */
    if (n.labelSecond) return;
    if (value (n.labelP1) <= 0.0f && value (n.labelP2) <= 0.0f) return;
    int deck = n.labelDeck;
    if (deck == 2) deck = juce::jlimit (0, 1, (int) std::lround (proc.engine().desktopValue (2)));
    const double revs = proc.engine().desktopValue (deck);
    double fr = revs - std::floor (revs);
    const double pos = fr * 96.0;
    const int k0 = ((int) std::floor (pos)) % 96, k1 = (k0 + 1) % 96;
    const float t = (float) (pos - std::floor (pos));
    auto drawPos = [&] (int k, float alpha)
    {
        const bool even = (k % 2) == 0;
        const juce::Image& img = image (even ? n.strip1 : n.strip2);
        if (! img.isValid()) return;
        const int frame = (even ? k / 2 : (k - 1) / 2) + 1;   /* frame 0 = empty */
        const int fh = img.getHeight() / juce::jmax (1, p.frames);
        g.setOpacity (alpha);
        g.drawImage (img, p.r.getX(), p.r.getY(), p.r.getWidth(), p.r.getHeight(), 0, frame * fh, img.getWidth(), fh);
    };
    drawPos (k0, 1.0f);
    if (t > 0.02f) drawPos (k1, t);
    g.setOpacity (1.0f);
}

void TuiView::drawPrim (juce::Graphics& g, const Node& n, const Prim& p)
{
    switch (p.kind)
    {
        case Kind::Image:
        {
            const juce::Image& img = image (p.image);
            if (img.isValid()) g.drawImage (img, p.r);
            break;
        }
        case Kind::Knob:
        {
            if (n.labelDeck >= 0) { drawLabel (g, n, p); break; }
            const juce::Image& img = image (p.image);
            if (! img.isValid()) break;
            const int fh = img.getHeight() / p.frames;
            const int frame = juce::jlimit (0, p.frames - 1, juce::roundToInt (value (p.param) * (float) (p.frames - 1)));
            g.drawImage (img, p.r.getX(), p.r.getY(), p.r.getWidth(), p.r.getHeight(), 0, frame * fh, img.getWidth(), fh);
            break;
        }
        case Kind::Button:
        {
            const float v = value (p.param);
            const bool on = p.buttonGroup > 1 ? juce::roundToInt (v * (float) (p.buttonGroup - 1)) == p.buttonId : v >= 0.5f;
            const juce::Image& img = image (on ? p.onImage : p.offImage);
            if (img.isValid()) g.drawImage (img, p.r);
            break;
        }
        case Kind::Label:
        {
            if (p.param < 0) break;
            const juce::String s = p.nameLabel ? juce::String::fromUTF8 (proc.engine().param (p.param).name.c_str()) : proc.text (p.param);
            g.setColour (p.colour);
            g.setFont (font (p.fontHeight));
            g.drawFittedText (s, p.r.toNearestInt(), p.just, 1, 0.6f);
            break;
        }
    }
}

void TuiView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0c0c0e));
    if (tabs.empty()) { g.setColour (juce::Colours::white); g.drawText ("Skin fehlt", getLocalBounds(), juce::Justification::centred); return; }
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    const auto clip = g.getClipBounds().toFloat();
    for (auto& n : tabs[(size_t) current].nodes)
    {
        if (! n.r.intersects (clip) || ! visible (n)) continue;
        for (auto& p : n.prims) drawPrim (g, n, p);
    }
    if (bubble.isNotEmpty())
    {
        auto f = font (17.0f);
        const float w = juce::GlyphArrangement::getStringWidth (f, bubble) + 24.0f;
        juce::Rectangle<float> r (bubbleAt.x - w * 0.5f, bubbleAt.y - 48.0f, w, 32.0f);
        r = r.constrainedWithin (getLocalBounds().toFloat().reduced (4));
        g.setColour (juce::Colour (0xee141416)); g.fillRoundedRectangle (r, 7.0f);
        g.setColour (juce::Colour (0xffffb52e)); g.drawRoundedRectangle (r, 7.0f, 1.5f);
        g.setColour (juce::Colours::white); g.setFont (f); g.drawText (bubble, r, juce::Justification::centred);
    }
}

/* where the mouse is on a finger field (0 / 0 means "nobody there", so a touch never sends that) */
void TuiView::sendXY (const Prim& p, juce::Point<float> pos)
{
    const float x = (pos.x - p.r.getX()) / p.r.getWidth(), y = 1.0f - (pos.y - p.r.getY()) / p.r.getHeight();
    proc.setFromUi (p.param, juce::jlimit (0.001f, 1.0f, x));
    proc.setFromUi (p.param2, juce::jlimit (0.001f, 1.0f, y));
}

/* the name of the row / the pad under the mouse: it travels with the mouse while it is carried */
juce::String TuiView::textUnder (juce::Point<float> pos) const
{
    for (auto& n : tabs[(size_t) current].nodes)
    {
        const bool row = n.key == "skBrT", pad = n.key == "skBpN";
        if ((! row && ! pad) || ! visible (n)) continue;
        const auto r = row ? n.r.withTop (n.r.getY() - 5).withBottom (n.r.getY() + 53).withLeft (0).withRight (650) : n.r.withTop (n.r.getY() - 66).withBottom (n.r.getY() + 54);
        if (r.contains (pos)) for (auto& p : n.prims) if (p.kind == Kind::Label) return proc.text (p.param);
    }
    return {};
}

/* ---- the mouse ----------------------------------------------------------------------------------------------- */
int TuiView::hit (juce::Point<float> pos, int& primOut) const
{
    if (tabs.empty()) return -1;
    const auto& nodes = tabs[(size_t) current].nodes;
    for (int i = (int) nodes.size() - 1; i >= 0; --i)
    {
        const auto& n = nodes[(size_t) i];
        if (n.ignoreMouse || ! n.r.contains (pos) || ! visible (n)) continue;
        for (int k = (int) n.prims.size() - 1; k >= 0; --k)
        {
            const auto& p = n.prims[(size_t) k];
            if (p.param < 0 || ! p.r.contains (pos)) continue;
            if (p.kind == Kind::Button || p.kind == Kind::Knob) { primOut = k; return i; }
        }
    }
    return -1;
}

float TuiView::angleAt (const Prim& p, juce::Point<float> pos) const
{
    /* the record is seen at an angle: measure around its centre in its own (round) plane, clockwise = forward */
    const auto c = p.r.getCentre();
    const float k = p.r.getWidth() / juce::jmax (1.0f, p.r.getHeight());
    const float dx = pos.x - c.x, dy = (pos.y - c.y) * k;
    float a = std::atan2 (dx, -dy) * 180.0f / juce::MathConstants<float>::pi;
    if (a < 0) a += 360.0f;
    return a;
}

void TuiView::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    int pk = -1;
    dragNode = hit (pos, pk); dragPrim = pk; dragMoved = false; dragStart = pos;
    if (dragNode < 0) return;
    auto& n = tabs[(size_t) current].nodes[(size_t) dragNode];
    auto& p = n.prims[(size_t) pk];
    if (p.kind == Kind::Button)
    {
        if (p.buttonGroup > 1) proc.setFromUi (p.param, (float) p.buttonId / (float) (p.buttonGroup - 1));
        else proc.setFromUi (p.param, value (p.param) >= 0.5f ? 0.0f : 1.0f);
        dragNode = -1;
        repaint (n.r.toNearestInt().expanded (2));
        return;
    }
    if (p.drag == Drag::XY)
    {
        carryText = textUnder (pos);
        proc.engine().desktopCommand (9, 1.0);      /* the button is down */
        sendXY (p, pos);
        return;
    }
    dragStartValue = value (p.param);
    proc.gestureBegin (p.param);
    if (p.drag == Drag::Rotary)
    {
        dragStartAngle = angleAt (p, pos);
        proc.engine().desktopCommand (1, 1.0);   /* the hand on the record */
        holdingRecord = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
}

void TuiView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragNode < 0) return;
    auto& n = tabs[(size_t) current].nodes[(size_t) dragNode];
    auto& p = n.prims[(size_t) dragPrim];
    const auto pos = e.position;
    if (pos.getDistanceFrom (dragStart) > 2.0f) dragMoved = true;
    if (p.drag == Drag::XY)
    {
        sendXY (p, pos);
        const int st = carryParam >= 0 ? juce::roundToInt (value (carryParam) * 4.0f) : 0;
        const juce::String was = bubble;
        bubble = p.param == scrollXParam && dragMoved && (st == 2 || st == 4) ? carryText : juce::String();
        bubbleAt = pos;
        if (bubble.isNotEmpty() || was.isNotEmpty()) repaint();
        return;
    }
    const auto& prm = proc.engine().param (p.param);
    if (p.drag == Drag::Rotary)
    {
        float a = angleAt (p, pos);
        float d = a - dragStartAngle;
        while (d > 180.0f) d -= 360.0f;
        while (d < -180.0f) d += 360.0f;
        dragStartAngle = a;
        float v = value (p.param) + d / 360.0f;
        v -= std::floor (v);
        proc.setFromUi (p.param, v);
        return;
    }
    const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
    float v;
    if (p.drag == Drag::Horizontal) v = dragStartValue + (pos.x - dragStart.x) / juce::jmax (120.0f, p.r.getWidth()) * fine;
    else
    {
        /* lists (2-frame swipe areas): one row per row height; knobs and faders: 250 px for the whole range */
        const float range = p.frames <= 2 ? 960.0f : (p.r.getHeight() > 200.0f ? p.r.getHeight() : 250.0f);
        v = dragStartValue + (dragStart.y - pos.y) / range * fine;
    }
    v = juce::jlimit (0.0f, 1.0f, v);
    proc.setFromUi (p.param, v);
    if (p.frames > 2)
    {
        bubble = juce::String::fromUTF8 (prm.name.c_str()) + ": " + proc.text (p.param) + (prm.unit.empty() ? juce::String() : " " + juce::String (prm.unit));
        bubbleAt = { p.r.getCentreX(), p.r.getY() };
    }
    repaint();
}

void TuiView::mouseUp (const juce::MouseEvent&)
{
    if (dragNode >= 0)
    {
        auto& p = tabs[(size_t) current].nodes[(size_t) dragNode].prims[(size_t) dragPrim];
        if (p.drag == Drag::XY) proc.engine().desktopCommand (9, 0.0);
        else proc.gestureEnd (p.param);
    }
    if (holdingRecord) { proc.engine().desktopCommand (1, 0.0); holdingRecord = false; setMouseCursor (juce::MouseCursor::NormalCursor); }
    dragNode = -1;
    if (bubble.isNotEmpty()) { bubble = {}; repaint(); }
}

void TuiView::mouseDoubleClick (const juce::MouseEvent& e)
{
    int pk = -1;
    const int ni = hit (e.position, pk);
    if (ni < 0) return;
    auto& n = tabs[(size_t) current].nodes[(size_t) ni];
    if (n.tapParam >= 0) { proc.setFromUi (n.tapParam, value (n.tapParam) >= 0.5f ? 0.0f : 1.0f); return; }   /* list: open / load */
    auto& p = n.prims[(size_t) pk];
    if (p.kind == Kind::Knob && p.drag != Drag::Rotary && p.drag != Drag::XY && p.frames > 2)
    {
        const auto& prm = proc.engine().param (p.param);
        proc.gestureBegin (p.param); proc.setFromUi (p.param, prm.toNormalised (prm.def)); proc.gestureEnd (p.param);
    }
}

void TuiView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int pk = -1;
    const int ni = hit (e.position, pk);
    if (ni < 0) return;
    auto& p = tabs[(size_t) current].nodes[(size_t) ni].prims[(size_t) pk];
    if (p.kind != Kind::Knob) return;
    const float dy = (w.isReversed ? -w.deltaY : w.deltaY);
    if (p.param == scrollXParam || p.param == proc.paramIndex ("Browser Pos"))
    {   /* lists: one notch = 3 rows, a touch pad scrolls smoothly */
        wheelRows -= dy * 12.0f;
        const int rows = (int) wheelRows;
        if (rows != 0) { wheelRows -= (float) rows; proc.engine().desktopCommand (8, (double) rows); }
        return;
    }
    if (p.drag == Drag::XY) return;
    if (p.drag == Drag::Rotary)
    {   /* nudge: a short push on the record */
        float v = value (p.param) + dy * 0.02f;
        v -= std::floor (v);
        proc.setFromUi (p.param, v);
        return;
    }
    const auto& prm = proc.engine().param (p.param);
    float step = p.frames <= 2 ? 0.0625f : 0.02f;
    if (prm.kind != mpc::Param::Kind::Float) step = 1.0f / juce::jmax (1.0f, prm.max - prm.min);
    float v = juce::jlimit (0.0f, 1.0f, value (p.param) + (dy > 0 ? step : -step));
    proc.gestureBegin (p.param); proc.setFromUi (p.param, v); proc.gestureEnd (p.param);
    repaint (tabs[(size_t) current].nodes[(size_t) ni].r.toNearestInt().expanded (2));
}

void TuiView::mouseMove (const juce::MouseEvent& e)
{
    int pk = -1;
    const int ni = hit (e.position, pk);
    juce::MouseCursor c = juce::MouseCursor::NormalCursor;
    if (ni >= 0)
    {
        auto& p = tabs[(size_t) current].nodes[(size_t) ni].prims[(size_t) pk];
        c = p.drag == Drag::Rotary || p.drag == Drag::XY ? juce::MouseCursor::PointingHandCursor
          : p.kind == Kind::Button ? juce::MouseCursor::PointingHandCursor
          : p.drag == Drag::Horizontal ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor;
    }
    setMouseCursor (c);
}

/* ---- refresh: only what changed (60 fps for values and the turning labels, 30 fps for texts) ------------------- */
void TuiView::timerCallback()
{
    if (tabs.empty()) return;
    ++tick;
    bool all = false;
    for (size_t i = 0; i < condParams.size(); ++i)
    {
        const float v = value (condParams[i]);
        if (v != condLast[i]) { condLast[i] = v; all = true; }
    }
    if (all) { for (auto& n : tabs[(size_t) current].nodes) n.last.clear(); repaint(); getParentComponent() != nullptr ? getParentComponent()->repaint() : void(); return; }
    const bool texts = (tick & 1) == 0;
    double angles[3] = { proc.engine().desktopValue (0), proc.engine().desktopValue (1), 0 };
    const int active = juce::jlimit (0, 1, (int) std::lround (proc.engine().desktopValue (2)));
    angles[2] = angles[active] + active * 1000.0;
    for (auto& n : tabs[(size_t) current].nodes)
    {
        if (! visible (n)) continue;
        bool changed = false;
        if (n.last.size() != n.prims.size() + 1) { n.last.assign (n.prims.size() + 1, -2.0f); changed = true; }
        for (size_t k = 0; k < n.prims.size(); ++k)
        {
            const auto& p = n.prims[k];
            if (p.kind == Kind::Image || p.kind == Kind::Label) continue;
            const float v = value (p.param);
            if (v != n.last[k]) { n.last[k] = v; changed = true; }
        }
        if (n.labelDeck >= 0 && ! n.labelSecond)
        {
            const float a = (float) angles[n.labelDeck];
            if (a != n.last.back()) { n.last.back() = a; changed = true; }
        }
        if (texts)
        {
            juce::String s;
            for (auto& p : n.prims) if (p.kind == Kind::Label && p.param >= 0 && ! p.nameLabel) s << proc.text (p.param) << "\x01";
            if (s != n.lastText) { n.lastText = s; changed = true; }
        }
        if (changed) repaint (n.r.toNearestInt().expanded (2));
    }
}
