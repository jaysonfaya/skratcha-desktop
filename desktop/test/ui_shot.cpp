/* SKRATCHA Desktop: renders every tab in DEUTSCH and ENGLISH to PNGs (no window needed), with the record turning, and
 * opens/closes the editor twice. The message loop runs while the editor is open (in CI with _GLIBCXX_ASSERTIONS).
 *   skr_ui_shot <dir> */
#include "../Source/EngineProcessor.h"
#include "../Source/SkratchaEditor.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File out (argc > 1 ? argv[1] : "/tmp/skr_shots");
    out.createDirectory();
    auto proc = std::make_unique<EngineProcessor>();
    proc->prepareToPlay (48000, 512);
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer m;
    int fails = 0;
    auto run = [&] (int blocks) { for (int k = 0; k < blocks; k++) { b.clear(); m.clear(); proc->processBlock (b, m); juce::Thread::sleep (2); } };
    run (40);
    /* deck A plays */
    auto& e = proc->engine();
    const int play = proc->paramIndex ("A Start/Stop"), lang = proc->paramIndex ("Language"), layout = proc->paramIndex ("Layout");
    proc->setFromUi (play, 1.0f);
    run (60);
    const juce::String rec = proc->text (proc->paramIndex ("A Record"));
    printf ("Platte A: %s\n", rec.toRawUTF8());
    if (rec.isEmpty() || rec.contains ("FEHLT")) { printf ("FAIL: keine Platte geladen\n"); fails++; }
    for (int pass = 0; pass < 2; ++pass)
    {
        auto* ed = dynamic_cast<SkratchaEditor*> (proc->createEditor());
        ed->setSize (1280, 628 + 46);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        auto& v = ed->screen();
        if (! v.loaded()) { printf ("FAIL: skin not loaded\n"); fails++; }
        if (pass == 1) { delete ed; break; }
        for (int lg = 0; lg < 2; ++lg)
        {
            proc->setFromUi (lang, (float) lg);
            run (10);
            for (int t = 0; t < v.numTabs(); t++)
            {
                const int layouts = (t == 0) ? 3 : 1;
                for (int l = 0; l < layouts; ++l)
                {
                    if (t == 0) proc->setFromUi (layout, l / 2.0f);
                    v.setTab (t);
                    run (12);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
                    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                    juce::PNGImageFormat png;
                    const juce::String nm = juce::String (t + 1) + "_" + v.tabName (t).replaceCharacters ("/ ", "__") + (t == 0 ? "_" + juce::String (l) : juce::String()) + (lg ? "_EN" : "_DE") + ".png";
                    juce::FileOutputStream os (out.getChildFile (nm));
                    os.setPosition (0); os.truncate();
                    png.writeImageToStream (img, os);
                }
            }
        }
        proc->setFromUi (layout, 0.0f);
        /* a smaller window renders too */
        ed->setSize (960, juce::roundToInt ((628 + 46) * 0.75));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream os (out.getChildFile ("small_75.png"));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (img, os);
        delete ed;
    }
    (void) e;
    printf ("Bilder in %s%s\n", out.getFullPathName().toRawUTF8(), fails ? "  (SELBSTTEST FEHLGESCHLAGEN)" : "");
    return fails ? 1 : 0;
}
