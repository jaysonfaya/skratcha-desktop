/* SKRATCHA Desktop: host test. Loads the built VST3s like a DAW (JUCE's VST3 host) and checks:
 *   SKRATCHA: description, 579 parameters with the MPC names, display parameters not automatable; at 44.1k/64,
 *   48k/512, 96k/333 and 48k/8192 (larger than the engine's 4096: the shell splits) a pad note sounds at its own
 *   sample and the output stays clean; host automation reaches the engine; the state (MPC chunk) survives a round trip;
 *   the editor opens and closes twice.
 *   SKRATCHA FEED: passes the track through unchanged; SKRATCHA sees it (FEED 1: OK) through the shared memory.
 * Usage: skr_host_test <SKRATCHA.vst3> <SKRATCHA FEED.vst3> */
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <cstdio>

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (! (c)) { fails++; printf ("FAIL %d  ", __LINE__); } else printf ("ok    "); printf (__VA_ARGS__); printf ("\n"); fflush (stdout); } while (0)

static juce::AudioProcessorParameter* param (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* x : p.getParameters()) if (x->getName (64) == name) return x;
    return nullptr;
}

static std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioPluginFormatManager& fm, const juce::String& path, double sr, int bs)
{
    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (found, path);
    if (found.isEmpty()) return nullptr;
    juce::String err;
    auto inst = fm.createPluginInstance (*found[0], sr, bs, err);
    if (inst == nullptr) printf ("load error: %s\n", err.toRawUTF8());
    return inst;
}

int main (int argc, char** argv)
{
    if (argc < 3) { printf ("usage: skr_host_test <SKRATCHA.vst3> <SKRATCHA FEED.vst3>\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());

    struct Cfg { double sr; int bs; };
    for (Cfg c : { Cfg { 48000, 512 }, Cfg { 44100, 64 }, Cfg { 96000, 333 }, Cfg { 48000, 8192 } })
    {
        printf ("--- SKRATCHA %.0f Hz, Block %d\n", c.sr, c.bs);
        auto p = load (fm, argv[1], c.sr, c.bs);
        CHECK (p != nullptr, "VST3 geladen");
        if (! p) return 1;
        auto d = p->getPluginDescription();
        CHECK (d.name == "SKRATCHA" && d.manufacturerName == "JJ DA PLUG" && d.isInstrument, "%s von %s, Instrument %d", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(), (int) d.isInstrument);
        int own = 0;   /* JUCE adds MIDI CC helper parameters to VST3 instruments (so CC 1 / mod wheel arrives) */
        for (auto* x : p->getParameters()) if (! x->getName (64).startsWith ("MIDI CC") && x->getName (64) != "Bypass" && x->getName (64) != "Program") ++own;
        CHECK (own == 579, "%d eigene Parameter (wie auf der MPC), %d mit den MIDI-CC-Helfern", own, p->getParameters().size());
        auto* lang = param (*p, "Language"); auto* pitch = param (*p, "A Pitch"); auto* xf = param (*p, "Crossfader");
        CHECK (lang && ! lang->isAutomatable() && pitch && pitch->isAutomatable(), "Anzeige-Parameter nicht automatisierbar, Klang-Parameter schon");
        p->enableAllBuses();
        p->setPlayConfigDetails (0, 2, c.sr, c.bs);
        p->prepareToPlay (c.sr, c.bs);
        juce::AudioBuffer<float> b (2, c.bs);
        juce::MidiBuffer m;
        /* settle (the first loads happen in prepare) */
        for (int k = 0; k * c.bs < (int) (0.5 * c.sr); ++k) { b.clear(); m.clear(); p->processBlock (b, m); }
        const int off = juce::jmin (c.bs - 1, 37);
        b.clear(); m.clear(); m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 110), off); m.addEvent (juce::MidiMessage::noteOn (1, 47, (juce::uint8) 110), off);   /* 3.2: sample 1, then START (pad 12) */
        p->processBlock (b, m);
        int first = -1;
        for (int i = 0; i < c.bs && first < 0; ++i) if (std::fabs (b.getSample (0, i)) > 1e-7f) first = i;
        double e = 0; bool clean = true;
        for (int k = 0; k * c.bs < (int) (2.0 * c.sr); ++k)
        {
            b.clear(); m.clear(); p->processBlock (b, m);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < c.bs; ++i) { const float v = b.getSample (ch, i); if (! std::isfinite (v) || std::fabs (v) > 1.0f) clean = false; e += v * v; }
        }
        CHECK (first < 0 || first >= off, "Pad-Note bei Sample %d, erster Ton bei %d", off, first);
        CHECK (e > 10.0 && clean, "Pad C1 + START spielt Slot 1 (Energie %.0f), Ausgang sauber", e);
        /* host automation reaches the engine: the crossfader to B mutes deck A */
        xf->setValueNotifyingHost (1.0f);
        double e2 = 0;
        for (int k = 0; k * c.bs < (int) (0.6 * c.sr); ++k) { b.clear(); m.clear(); p->processBlock (b, m); if (k * c.bs > (int) (0.3 * c.sr)) for (int i = 0; i < c.bs; ++i) e2 += b.getSample (0, i) * b.getSample (0, i); }
        CHECK (e2 < 1e-3, "Automation: Crossfader auf B, Deck A stumm (%.5f)", e2);
        /* state */
        pitch->setValueNotifyingHost (0.8f);
        juce::MemoryBlock st;
        p->getStateInformation (st);
        CHECK (st.getSize() > 1000, "State %d Bytes", (int) st.getSize());
        auto q = load (fm, argv[1], c.sr, c.bs);
        q->setStateInformation (st.getData(), (int) st.getSize());
        auto* qp = param (*q, "A Pitch");
        CHECK (qp && std::fabs (qp->getValue() - 0.8f) < 1e-3f, "State zurueck: A Pitch %s", qp ? qp->getCurrentValueAsText().toRawUTF8() : "-");
        if (c.bs == 512)
        {
            for (int k = 0; k < 2; ++k)
            {
                std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
                CHECK (ed != nullptr && ed->getWidth() >= 900, "Editor %d offen (%dx%d)", k + 1, ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (250);
                for (int j = 0; j < 10; ++j) { b.clear(); m.clear(); p->processBlock (b, m); }
                if (ed) p->editorBeingDeleted (ed.get());
            }
        }
        p->releaseResources();
    }

    printf ("--- SKRATCHA FEED + SKRATCHA\n");
    {
        const double sr = 48000; const int bs = 256;
        auto f = load (fm, argv[2], sr, bs);
        CHECK (f != nullptr, "FEED VST3 geladen");
        if (! f) return 1;
        auto d = f->getPluginDescription();
        int own = 0;
        for (auto* x : f->getParameters()) if (x->getName (64) != "Bypass" && x->getName (64) != "Program") ++own;
        CHECK (d.name == "SKRATCHA FEED" && ! d.isInstrument && own == 5, "%s, Effekt, %d eigene Parameter", d.name.toRawUTF8(), own);
        f->enableAllBuses(); f->setPlayConfigDetails (2, 2, sr, bs); f->prepareToPlay (sr, bs);
        auto s = load (fm, argv[1], sr, bs);
        s->enableAllBuses(); s->setPlayConfigDetails (0, 2, sr, bs); s->prepareToPlay (sr, bs);
        juce::AudioBuffer<float> fb (2, bs), sb (2, bs);
        juce::MidiBuffer m;
        double ph = 0, diff = 0;
        auto* info = param (*s, "Feed Info");
        juce::String seen;
        for (int k = 0; k * bs < (int) (2.5 * sr); ++k)
        {
            for (int i = 0; i < bs; ++i) { const float v = 0.3f * (float) std::sin (ph); ph += 2 * juce::MathConstants<double>::pi * 440.0 / sr; fb.setSample (0, i, v); fb.setSample (1, i, v); }
            juce::AudioBuffer<float> dry (fb);
            m.clear(); f->processBlock (fb, m);
            for (int i = 0; i < bs; ++i) diff += std::fabs (fb.getSample (0, i) - dry.getSample (0, i));
            sb.clear(); m.clear(); s->processBlock (sb, m);
            if (k * bs > (int) (1.5 * sr)) seen = info->getCurrentValueAsText();
            juce::Thread::sleep (2);
        }
        CHECK (diff < 1e-3, "FEED gibt die Spur unveraendert durch (%.6f)", diff);
        CHECK (seen.contains ("OK"), "SKRATCHA sieht FEED: \"%s\"", seen.toRawUTF8());
        f->releaseResources(); s->releaseResources();
    }
    printf ("%s: %d Pruefungen, %d fehlgeschlagen\n", fails ? "FEHLER" : "BESTANDEN", checks, fails);
    return fails ? 1 : 0;
}
