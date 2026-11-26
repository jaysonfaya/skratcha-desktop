/* SKRATCHA Desktop: the window. A bar with the MPC's tabs (DECK, BROWSER, LIVE, SC6000M, LERNEN/LEARN, SETUP, INFO),
 * presets and the size, and below it the MPC screen (1280 x 628) drawn by TuiView, scalable from 75 to 200 %. */
#include "SkratchaEditor.h"
#include "EngineProcessor.h"
#include <cmath>

static constexpr int BAR = 46;
static const juce::Colour kAmber (0xffffb52e), kBg (0xff0c0c0e), kBar (0xff151518), kMuted (0xff8a8a90);

static juce::File settingsFile() { return skr::baseDir().getChildFile ("fenster.txt"); }

SkratchaEditor::SkratchaEditor (EngineProcessor& p) : juce::AudioProcessorEditor (&p), proc (p), view (p)
{
    setOpaque (true);
    addAndMakeVisible (view);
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
    button (sizeRect, juce::String (juce::roundToInt (s * 100.0f)) + " %");
    g.setColour (kMuted);
    g.setFont (juce::Font (juce::FontOptions (12.0f * s)));
    const float tx = tabRects.empty() ? 0.0f : tabRects.back().getRight() + 12.0f * s;
    g.drawText (juce::String ("SKRATCHA ") + JucePlugin_VersionString + (en ? "  DESKTOP" : "  DESKTOP"),
                juce::Rectangle<float> (tx, 0.0f, presetRect.getX() - tx - 8.0f * s, BAR * s), juce::Justification::centredRight);
}

void SkratchaEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    for (int t = 0; t < (int) tabRects.size(); ++t)
        if (tabRects[(size_t) t].contains (pos)) { view.setTab (t); proc.uiTab = t; repaint(); return; }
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
    if (lang != lastLang) { lastLang = lang; layoutBar(); repaint (0, 0, getWidth(), juce::roundToInt (BAR * scale())); }
}

juce::AudioProcessorEditor* createSkrEditor (EngineProcessor& p) { return new SkratchaEditor (p); }
