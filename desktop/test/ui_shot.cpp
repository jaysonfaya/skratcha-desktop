/* SKRATCHA Desktop: renders every tab in DEUTSCH and ENGLISH to PNGs (no window needed), with the record turning, and
 * opens/closes the editor twice. The message loop runs while the editor is open (in CI with _GLIBCXX_ASSERTIONS).
 *   skr_ui_shot <dir> */
#include "../Source/EngineProcessor.h"
#include "../Source/SkratchaEditor.h"
#include <cmath>
#include <cstdio>
#include <cstring>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File out (argc > 1 ? argv[1] : "/tmp/skr_shots");
    out.createDirectory();
    auto proc = std::make_unique<EngineProcessor>();
    proc->prepareToPlay (48000, 512);
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer m;
    int fails = 0, midiSeen = 0;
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
        /* the browser with a real mouse: open a folder, carry a sound onto pad 6, cut it in the editor */
        {
            proc->setFromUi (lang, 0.0f); v.setTab (1); proc->setFromUi (play, 0.0f);
            auto wait = [&] (int ms) { for (int k = 0; k < ms / 20; ++k) { run (2); juce::MessageManager::getInstance()->runDispatchLoopUntil (15); } };
            auto shot = [&] (const char* nm) { auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (nm)); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os); };
            juce::Point<float> from;
            auto mouse = [&] (int what, float x, float y) {
                if (what == 0) from = { x, y };
                const auto now = juce::Time::getCurrentTime();
                juce::MouseEvent e2 (juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &v, &v, now, from, now, 1, what == 1);
                if (what == 0) v.mouseDown (e2); else if (what == 1) v.mouseDrag (e2); else v.mouseUp (e2); };
            wait (400); shot ("browser_1_laufwerke.png");
            mouse (0, 200, 160); wait (60); mouse (2, 200, 160); wait (900); shot ("browser_2_ordner.png");
            const int nm6 = proc->paramIndex ("A Slot 6 Name"), row3 = proc->paramIndex ("List 3");
            const juce::String what = proc->text (row3);
            mouse (0, 200, 66 + 2 * 62 + 30); wait (40);
            for (int k = 1; k <= 10; ++k) { mouse (1, 200 + k * 71.0f, 220 - k * 4.0f); wait (20); }
            wait (60); shot ("browser_3_ziehen.png"); mouse (2, 910, 180); wait (1500); shot ("browser_4_geladen.png");
            printf ("Ziehen: '%s' -> Pad 6 '%s'\n", what.toRawUTF8(), proc->text (nm6).toRawUTF8());
            if (what.isEmpty() || ! what.startsWith (proc->text (nm6).substring (0, 6))) { printf ("FAIL: Ziehen auf ein Pad\n"); fails++; }
            if (e.getBool (play)) { printf ("FAIL: Laden startet die Platte\n"); fails++; }
            proc->setFromUi (proc->paramIndex ("Edit"), 1.0f); wait (1500);
            const juce::String len0 = proc->text (proc->paramIndex ("Edit Length"));
            mouse (0, 46, 200); wait (40); for (int k = 1; k <= 10; ++k) { mouse (1, 46 + k * 30.0f, 200); wait (20); } mouse (2, 346, 200); wait (900);
            shot ("browser_5_editor.png");
            const juce::String len1 = proc->text (proc->paramIndex ("Edit Length"));
            printf ("Editor: %s -> %s\n", len0.toRawUTF8(), len1.toRawUTF8());
            if (len0 == len1) { printf ("FAIL: Editor\n"); fails++; }
            proc->setFromUi (proc->paramIndex ("Edit"), 0.0f); wait (200);
        }
        /* HANDY: one tap = the server is on, the QR code shows */
        for (int lg = 0; lg < 2; ++lg)
        {
            proc->setFromUi (lang, (float) (1 - lg));
            ed->showPhone (true); run (10);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
            if (! proc->phoneOn() || proc->phonePort() == 0) { printf ("FAIL: HANDY\n"); fails++; }
            juce::StreamingSocket c;
            if (! c.connect ("127.0.0.1", proc->phonePort(), 2000)) { printf ("FAIL: HANDY Port\n"); fails++; }
            else { const char* q = "GET / HTTP/1.1\r\nHost: x\r\n\r\n"; c.write (q, (int) strlen (q)); char b[64] = {}; c.waitUntilReady (true, 2000); c.read (b, 60, false); printf ("HANDY: %.15s, Port %d\n", b, proc->phonePort()); if (strncmp (b, "HTTP/1.1 200", 12) != 0) fails++; }
            auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            juce::FileOutputStream os (out.getChildFile (lg ? "HANDY_DE.png" : "HANDY_EN.png"));
            os.setPosition (0); os.truncate(); png.writeImageToStream (im, os);
            ed->showPhone (false);
        }
        proc->setPhone (false);
        /* MIDI: a scratch with the mouse hand becomes a take with a curve */
        {
            const int jog = proc->paramIndex ("Platter"), cutP = proc->paramIndex ("Cut Latch");
            run (400);
            proc->engine().desktopCommand (1, 1.0);
            for (int k = 0; k < 500; ++k)
            {
                proc->setFromUi (jog, (float) std::fmod (1.5 + 0.12 * std::sin (k * 0.12), 1.0));
                if (cutP >= 0) proc->setFromUi (cutP, (k / 25) % 3 == 1 ? 1.0f : 0.0f);
                b.clear(); m.clear(); proc->processBlock (b, m); juce::Thread::sleep (10);
                for (const auto md : m) if (md.numBytes == 3) ++midiSeen;
            }
            if (cutP >= 0) proc->setFromUi (cutP, 0.0f);
            proc->engine().desktopCommand (1, 0.0); run (60);
            const auto t = proc->take();
            printf ("MIDI: %d messages from the plug-in's MIDI output, take %.1f s, %d scratches, %d bytes\n", midiSeen, t.seconds, t.scratches, (int) t.mid.size());
            if (midiSeen < 100 || t.scratches < 1) { printf ("FAIL: MIDI\n"); fails++; }
            const auto f = proc->writeTake(); if (! f.existsAsFile()) { printf ("FAIL: take file\n"); fails++; }
            for (int lg = 0; lg < 2; ++lg)
            {
                proc->setFromUi (lang, (float) lg); ed->showMidi (true); run (5);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
                auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (lg ? "MIDI_EN.png" : "MIDI_DE.png"));
                os.setPosition (0); os.truncate(); png.writeImageToStream (im, os);
            }
            ed->showMidi (false); proc->setFromUi (lang, 0.0f);
        }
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
