/* SKRATCHA Desktop: the window. A bar with the MPC's tabs (DECK, BROWSER, LIVE, SC6000M, LERNEN/LEARN, SETUP, INFO),
 * presets and the size, and below it the MPC screen (1280 x 628) drawn by TuiView, scalable from 75 to 200 %. */
#include "SkratchaEditor.h"
#include "EngineProcessor.h"
#include <cmath>
#include "skr_phone.h"
extern "C" {
#include "qrcodegen.h"
}

static constexpr int BAR = 46;
static const juce::Colour kAmber (0xffffb52e), kBg (0xff0c0c0e), kBar (0xff151518), kMuted (0xff8a8a90);

static juce::File settingsFile() { return skr::baseDir().getChildFile ("fenster.txt"); }

SkratchaEditor::SkratchaEditor (EngineProcessor& p) : juce::AudioProcessorEditor (&p), proc (p), view (p), phonePanel (p)
{
    setOpaque (true);
    addAndMakeVisible (view);
    addChildComponent (phonePanel);
    phonePanel.onClose = [this] { showPhone (false); };
    view.setTab (proc.uiTab.load());
    float sc = proc.uiScale.load();
    if (sc <= 0.0f) sc = (float) settingsFile().loadFileAsString().getDoubleValue();
    if (sc <= 0.0f)
    {   /* first time: the largest size that fits the screen */
        sc = 1.0f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto a = d->userArea;
            for (float s : { 1.5f, 1.25f, 1.0f, 0.75f })
                if (TuiView::W * s <= a.getWidth() * 0.95f && (TuiView::H + BAR) * s <= a.getHeight() * 0.92f) { sc = s; break; }
        }
    }
    sc = juce::jlimit (0.75f, 2.0f, sc);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) TuiView::W / (double) (TuiView::H + BAR));
    setResizeLimits (juce::roundToInt (TuiView::W * 0.75f), juce::roundToInt ((TuiView::H + BAR) * 0.75f),
                     TuiView::W * 2, (TuiView::H + BAR) * 2);
    setSize (juce::roundToInt (TuiView::W * sc), juce::roundToInt ((TuiView::H + BAR) * sc));
    startTimerHz (5);
}

SkratchaEditor::~SkratchaEditor() { stopTimer(); }

float SkratchaEditor::scale() const { return (float) getWidth() / (float) TuiView::W; }

void SkratchaEditor::resized()
{
    const float s = scale();
    view.setTransform (juce::AffineTransform::scale (s).translated (0.0f, BAR * s));
    view.setBounds (0, 0, TuiView::W, TuiView::H);
    phonePanel.setTransform (juce::AffineTransform::scale (s).translated (0.0f, BAR * s));
    phonePanel.setBounds (0, 0, TuiView::W, TuiView::H);
    proc.uiScale = s;
    settingsFile().getParentDirectory().createDirectory();
    settingsFile().replaceWithText (juce::String (s, 3));
    layoutBar();
}

void SkratchaEditor::layoutBar()
{
    tabRects.clear();
    const float s = scale();
    float x = 10.0f * s;
    auto f = barFont (s);
    for (int t = 0; t < view.numTabs(); ++t)
    {
        const float w = juce::GlyphArrangement::getStringWidth (f, view.tabName (t)) + 34.0f * s;
        tabRects.push_back ({ x, 6.0f * s, w, (BAR - 12.0f) * s });
        x += w + 6.0f * s;
    }
    const float bw = 118.0f * s;
    sizeRect = { getWidth() - 10.0f * s - 70.0f * s, 6.0f * s, 70.0f * s, (BAR - 12.0f) * s };
    presetRect = { sizeRect.getX() - 8.0f * s - bw, 6.0f * s, bw, (BAR - 12.0f) * s };
    phoneRect = { presetRect.getX() - 8.0f * s - bw, 6.0f * s, bw, (BAR - 12.0f) * s };
}

juce::Font SkratchaEditor::barFont (float s) const { return juce::Font (juce::FontOptions (17.0f * s, juce::Font::bold)); }

void SkratchaEditor::paint (juce::Graphics& g)
{
    const float s = scale();
    g.fillAll (kBg);
    g.setColour (kBar);
    g.fillRect (0.0f, 0.0f, (float) getWidth(), BAR * s);
    g.setColour (juce::Colour (0xff2a2a30));
    g.fillRect (0.0f, BAR * s - 1.0f, (float) getWidth(), 1.0f);
    auto f = barFont (s);
    g.setFont (f);
    if (tabRects.size() != (size_t) view.numTabs()) layoutBar();
    for (int t = 0; t < view.numTabs(); ++t)
    {
        const auto r = tabRects[(size_t) t];
        const bool on = t == view.tab();
        g.setColour (on ? kAmber : juce::Colour (0xff222227));
        g.fillRoundedRectangle (r, 6.0f * s);
        g.setColour (on ? juce::Colour (0xff111111) : juce::Colour (0xffe8e9ec));
        g.drawText (view.tabName (t), r, juce::Justification::centred);
    }
    auto button = [&] (juce::Rectangle<float> r, const juce::String& txt)
    {
        g.setColour (juce::Colour (0xff222227)); g.fillRoundedRectangle (r, 6.0f * s);
        g.setColour (kAmber.withAlpha (0.8f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f * s, 1.0f);
        g.setColour (juce::Colour (0xffe8e9ec)); g.drawText (txt, r, juce::Justification::centred);
    };
    const bool en = proc.paramIndex ("Language") >= 0 && proc.engine().getInt (proc.paramIndex ("Language")) == 1;
    button (presetRect, "PRESETS");
    {   /* green: a phone is connected; amber: waiting for one */
        const bool con = proc.phonesConnected() > 0;
        if (proc.phoneOn() || phonePanel.isVisible())
        {
            g.setColour (con ? juce::Colour (0xff2fbf63) : kAmber); g.fillRoundedRectangle (phoneRect, 6.0f * s);
            g.setColour (juce::Colour (0xff111111)); g.drawText (en ? "PHONE" : "HANDY", phoneRect, juce::Justification::centred);
        }
        else button (phoneRect, en ? "PHONE" : "HANDY");
    }
    button (sizeRect, juce::String (juce::roundToInt (s * 100.0f)) + " %");
    g.setColour (kMuted);
    g.setFont (juce::Font (juce::FontOptions (12.0f * s)));
    const float tx = tabRects.empty() ? 0.0f : tabRects.back().getRight() + 12.0f * s;
    g.drawText (juce::String ("SKRATCHA ") + JucePlugin_VersionString + (en ? "  DESKTOP" : "  DESKTOP"),
                juce::Rectangle<float> (tx, 0.0f, phoneRect.getX() - tx - 8.0f * s, BAR * s), juce::Justification::centredRight);
}

void SkratchaEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    for (int t = 0; t < (int) tabRects.size(); ++t)
        if (tabRects[(size_t) t].contains (pos)) { showPhone (false); view.setTab (t); proc.uiTab = t; repaint(); return; }
    if (phoneRect.contains (pos)) { showPhone (! phonePanel.isVisible()); return; }
    if (sizeRect.contains (pos)) { showSizeMenu(); return; }
    if (presetRect.contains (pos)) { showPresetMenu(); return; }
}

void SkratchaEditor::showSizeMenu()
{
    juce::PopupMenu m;
    const int cur = juce::roundToInt (scale() * 100.0f);
    for (int pct : { 75, 100, 125, 150, 175, 200 }) m.addItem (pct, juce::String (pct) + " %", true, pct == cur);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (sizeRect.toNearestInt())),
        [safe = juce::Component::SafePointer<SkratchaEditor> (this)] (int r)
        {
            if (r > 0 && safe != nullptr) safe->setSize (juce::roundToInt (TuiView::W * r / 100.0f), juce::roundToInt ((TuiView::H + BAR) * r / 100.0f));
        });
}

void SkratchaEditor::showPresetMenu()
{
    const bool en = proc.paramIndex ("Language") >= 0 && proc.engine().getInt (proc.paramIndex ("Language")) == 1;
    juce::PopupMenu m, factory;
    for (int i = 0; i < proc.getNumPrograms(); ++i) factory.addItem (1000 + i, proc.getProgramName (i), true, i == proc.getCurrentProgram());
    m.addSubMenu (en ? "Factory presets" : "Werks-Presets", factory);
    auto files = proc.presetDir().findChildFiles (juce::File::findFiles, false, "*.skratcha");
    files.sort();
    if (! files.isEmpty()) m.addSeparator();
    for (int i = 0; i < files.size(); ++i) m.addItem (2000 + i, files[i].getFileNameWithoutExtension());
    m.addSeparator();
    m.addItem (1, en ? "Save preset ..." : "Preset speichern ...");
    m.addItem (2, en ? "Open presets folder" : "Preset-Ordner zeigen");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (presetRect.toNearestInt())),
        [safe = juce::Component::SafePointer<SkratchaEditor> (this), files, en] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& pr = safe->proc;
            if (r >= 2000 && r - 2000 < files.size()) { pr.loadPreset (files[r - 2000]); safe->view.refresh(); return; }
            if (r >= 1000) { pr.setCurrentProgram (r - 1000); safe->view.refresh(); return; }
            if (r == 2) { pr.presetDir().createDirectory(); pr.presetDir().revealToUser(); return; }
            if (r == 1)
            {
                pr.presetDir().createDirectory();
                safe->chooser = std::make_unique<juce::FileChooser> (en ? "Save preset" : "Preset speichern", pr.presetDir().getChildFile ("MEIN PRESET.skratcha"), "*.skratcha");
                safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                    [safe] (const juce::FileChooser& fc)
                    {
                        if (safe == nullptr) return;
                        auto f = fc.getResult();
                        if (f != juce::File()) safe->proc.savePreset (f.withFileExtension ("skratcha"));
                    });
            }
        });
}

void SkratchaEditor::timerCallback()
{
    /* the tab names follow the language */
    const int lp = proc.paramIndex ("Language");
    const int lang = lp >= 0 ? proc.engine().getInt (lp) : 0;
    const int ph = (proc.phoneOn() ? 1 : 0) + 2 * juce::jmin (1, proc.phonesConnected());
    if (ph != lastPhones) { lastPhones = ph; repaint (0, 0, getWidth(), juce::roundToInt (BAR * scale())); }
    if (lang != lastLang) { lastLang = lang; layoutBar(); repaint (0, 0, getWidth(), juce::roundToInt (BAR * scale())); }
}

void SkratchaEditor::showPhone (bool on)
{
    if (on && ! proc.phoneOn()) proc.setPhone (true);        /* one tap: on, and the code is there to scan */
    phonePanel.setVisible (on);
    if (on) phonePanel.toFront (false);
    repaint();
}

/* ---- PhonePanel (drawn in the MPC screen's 1280 x 628) ---- */
static const juce::Rectangle<float> kQr { 60, 90, 440, 440 }, kSwitch { 560, 90, 310, 64 }, kDone { 1010, 90, 210, 64 };
static juce::Rectangle<float> addrRect (int i) { return { 560.0f, 236.0f + 58.0f * (float) i, 660.0f, 50.0f }; }

PhonePanel::PhonePanel (EngineProcessor& p) : proc (p) { setOpaque (true); }
void PhonePanel::visibilityChanged() { if (isVisible()) { pick = 0; refresh(); startTimerHz (4); } else stopTimer(); }
void PhonePanel::timerCallback() { refresh(); repaint(); }
juce::String PhonePanel::url() const
{
    if (! proc.phoneOn() || ! juce::isPositiveAndBelow (pick, addrs.size())) return {};
    return "http://" + addrs[pick] + ":" + juce::String (proc.phonePort());
}
void PhonePanel::refresh()
{
    failed = ! proc.phoneOn() && failed;
    juce::StringArray a;
    const juce::String m (skrdesk::mainAddress());
    juce::StringArray cable, rest;
    for (auto& ip : juce::IPAddress::getAllAddresses (false))
    {
        const auto t = ip.toString();
        if (t == m || t.startsWith ("127.") || t.startsWith ("169.254.")) continue;
        if (t.startsWith ("172.20.10.")) cable.add (t); else if (t.startsWith ("192.168.") || t.startsWith ("10.") || t.startsWith ("172.")) rest.add (t);
    }
    if (m.isNotEmpty()) a.add (m);
    a.addArray (cable); a.addArray (rest);
    while (a.size() > 4) a.remove (4);
    if (a != addrs) { addrs = a; pick = 0; }
    const auto u = url();
    if (u == qrFor) return;
    qrFor = u; qr = {};
    if (u.isEmpty()) return;
    uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION (6)], out[qrcodegen_BUFFER_LEN_FOR_VERSION (6)];
    const auto full = u + "/?k=" + proc.phoneCode();
    if (! qrcodegen_encodeText (full.toRawUTF8(), tmp, out, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true)) return;
    const int n = qrcodegen_getSize (out);
    qr = juce::Image (juce::Image::RGB, n + 8, n + 8, true);
    qr.clear (qr.getBounds(), juce::Colours::white);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) if (qrcodegen_getModule (out, x, y)) qr.setPixelAt (x + 4, y + 4, juce::Colours::black);
}
void PhonePanel::paint (juce::Graphics& g)
{
    const bool en = proc.engine().getInt (juce::jmax (0, proc.paramIndex ("Language"))) == 1, on = proc.phoneOn();
    auto f = [&] (float h, bool b = true) { g.setFont (juce::Font (juce::FontOptions (h, b ? juce::Font::bold : juce::Font::plain))); };
    g.fillAll (kBg);
    g.setColour (juce::Colour (0xffe8e9ec)); f (30);
    g.drawText (en ? "SCRATCH WITH YOUR PHONE" : "MIT DEM HANDY SCRATCHEN", 60, 24, 800, 44, juce::Justification::centredLeft);
    auto key = [&] (juce::Rectangle<float> r, const juce::String& t, juce::Colour bg, juce::Colour fg)
    { g.setColour (bg); g.fillRoundedRectangle (r, 10.0f); g.setColour (fg); f (22); g.drawText (t, r, juce::Justification::centred); };
    key (kSwitch, on ? (en ? "PHONE IS ON" : "HANDY IST AN") : (en ? "TURN ON" : "EINSCHALTEN"), on ? kAmber : juce::Colour (0xff2a2b31), on ? juce::Colour (0xff111111) : juce::Colour (0xffe8e9ec));
    key (kDone, en ? "DONE" : "FERTIG", juce::Colour (0xff2a2b31), juce::Colour (0xffe8e9ec));
    if (qr.isValid()) { g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); g.drawImage (qr, kQr); }
    else { g.setColour (juce::Colour (0xff1b1c20)); g.fillRoundedRectangle (kQr, 12.0f); g.setColour (kMuted); f (22); g.drawFittedText (failed ? (en ? "No free port" : "Kein freier Port") : addrs.isEmpty() ? (en ? "No network found" : "Kein Netzwerk gefunden") : "", kQr.toNearestInt(), juce::Justification::centred, 2); }
    g.setColour (juce::Colour (0xffe8e9ec)); f (20);
    g.drawText (en ? "Scan with the phone's camera" : "Mit der Handy-Kamera scannen", kQr.withY (540).withHeight (34), juce::Justification::centred);
    if (on)
    {
        f (19, false); g.setColour (juce::Colour (0xffc9ccd2));
        g.drawText (en ? "Or type this address. If the phone finds nothing, tap another one:" : "Oder diese Adresse eintippen. Findet das Handy nichts, eine andere antippen:", 560, 186, 680, 40, juce::Justification::centredLeft);
        for (int i = 0; i < addrs.size(); ++i)
        {
            const auto r = addrRect (i); const bool sel = i == pick;
            g.setColour (sel ? juce::Colour (0xff33290f) : juce::Colour (0xff18191c)); g.fillRoundedRectangle (r, 8.0f);
            if (sel) { g.setColour (kAmber); g.drawRoundedRectangle (r.reduced (1), 8.0f, 2.0f); }
            g.setColour (juce::Colour (0xffffffff)); f (25);
            g.drawText (addrs[i] + ":" + juce::String (proc.phonePort()), r.reduced (18, 0), juce::Justification::centredLeft);
            f (18); g.setColour (kAmber);
            g.drawText (addrs[i].startsWith ("172.20.10.") ? (en ? "USB CABLE / HOTSPOT" : "USB-KABEL / HOTSPOT") : i == 0 ? (en ? "HOME NETWORK" : "HEIMNETZ") : "", r.reduced (18, 0), juce::Justification::centredRight);
        }
        const float y = addrRect (addrs.size()).getY() + 6.0f;
        g.setColour (juce::Colour (0xffffffff)); f (25); g.drawText ("CODE  " + proc.phoneCode(), 560, (int) y, 340, 40, juce::Justification::centredLeft);
        const int n = proc.phonesConnected();
        g.setColour (n > 0 ? juce::Colour (0xff38d66b) : kMuted); f (22);
        g.drawText (n > 0 ? (en ? "PHONE CONNECTED" : "HANDY VERBUNDEN") + (proc.phoneDelayMs() > 0 ? "  " + juce::String (juce::roundToInt (proc.phoneDelayMs())) + " ms" : juce::String())
                          : (en ? "WAITING FOR THE PHONE" : "WARTET AUF DAS HANDY"), 820, (int) y, 400, 40, juce::Justification::centredRight);
    }
    f (18, false); g.setColour (juce::Colour (0xffc9ccd2));
    g.drawFittedText (en ? "The phone must be in the same network as this computer. If Windows asks, allow access for private networks. Fastest: iPhone by USB cable with Personal Hotspot on."
                         : juce::String::fromUTF8 ("Das Handy muss im selben Netz sein wie dieser Computer. Fragt Windows nach, den Zugriff f\xc3\xbcr private Netzwerke zulassen. Am schnellsten: iPhone per USB-Kabel mit pers\xc3\xb6nlichem Hotspot."),
                      560, 540, 660, 70, juce::Justification::topLeft, 3);
}
void PhonePanel::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (kDone.contains (p)) { if (onClose) onClose(); return; }
    if (kSwitch.contains (p)) { failed = ! proc.setPhone (! proc.phoneOn()); refresh(); repaint(); return; }
    if (proc.phoneOn()) for (int i = 0; i < addrs.size(); ++i) if (addrRect (i).contains (p)) { pick = i; refresh(); repaint(); return; }
}

juce::AudioProcessorEditor* createSkrEditor (EngineProcessor& p) { return new SkratchaEditor (p); }
