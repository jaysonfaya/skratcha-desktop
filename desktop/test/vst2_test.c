/* SKRATCHA Desktop: VST2 test with its own, independently typed description of the VST 2.4 ABI (not the headers the
 * plug-in was built with), so a wrong number in vst2abi/ shows up here. Loads the .so like a host (MPC 2 does the same with the
 * Windows .dll): magic, flags, IDs, names, category, MIDI, processing, chunk save/load. Usage: skr_vst2_test <plugin.so> [feed|mpc]
 * mpc: as in the MPC software (MPC 2): the parameters Touch X / Touch Y (287, 288) = the XY pad over the platter
 * in the MPC 2 skin; a finger circling on it must scratch the stopped record. */
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct Fx Fx;
typedef intptr_t (*HostCb) (Fx*, int32_t op, int32_t idx, intptr_t val, void* ptr, float opt);
struct Fx {
    int32_t magic;
    intptr_t (*dispatch) (Fx*, int32_t, int32_t, intptr_t, void*, float);
    void (*oldProcess) (Fx*, float**, float**, int32_t);
    void (*setParam) (Fx*, int32_t, float);
    float (*getParam) (Fx*, int32_t);
    int32_t programs, params, ins, outs, flags;
    intptr_t r1, r2;
    int32_t delay, rq, oq;
    float ratio;
    void* obj;
    void* usr;
    int32_t id, ver;
    void (*process) (Fx*, float**, float**, int32_t);
    void (*processD) (Fx*, double**, double**, int32_t);
    char fut[56];
};
typedef struct { int32_t type, size, delta, flags, len, off; char data[4]; char det, offvel, r1, r2; } MidiEv;
typedef struct { int32_t n; intptr_t res; void* ev[2]; } Events;
typedef struct { double samplePos, sampleRate, nanos, ppq, tempo, bar, c0, c1; int32_t num, den, smpte, rate, clk, flags; } TimeInfo;

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (! (c)) { fails++; printf ("FAIL %d  ", __LINE__); printf (__VA_ARGS__); printf ("\n"); } } while (0)
static TimeInfo ti;
static intptr_t host (Fx* f, int32_t op, int32_t idx, intptr_t val, void* ptr, float opt)
{
    (void) f; (void) idx; (void) val; (void) opt;
    if (op == 1) return 2400;                              /* audioMasterVersion */
    if (op == 7) { ti.sampleRate = 48000; ti.tempo = 95; ti.flags = (1 << 9) | (1 << 10); return (intptr_t) &ti; }   /* GetTime */
    if (op == 32) { strcpy ((char*) ptr, "TestHost"); return 1; }   /* vendor */
    if (op == 33) { strcpy ((char*) ptr, "skr_vst2_test"); return 1; }
    if (op == 37) return 0;                                /* canDo */
    return 0;
}
#define CC(a, b, c, d) (((int32_t) (a) << 24) | ((int32_t) (b) << 16) | ((int32_t) (c) << 8) | (int32_t) (d))

int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    const int feed = argc > 2 && strcmp (argv[2], "feed") == 0;
    const int mpc = argc > 2 && strcmp (argv[2], "mpc") == 0;
    if (mpc) setenv ("SKR_MPC_HOST", "1", 1);
    void* h = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    CHECK (h != NULL, "dlopen: %s", dlerror());
    if (! h) return 1;
    Fx* (*entry) (HostCb) = (Fx* (*) (HostCb)) dlsym (h, "VSTPluginMain");
    if (! entry) entry = (Fx* (*) (HostCb)) dlsym (h, "main");
    CHECK (entry != NULL, "entry point");
    Fx* fx = entry (host);
    CHECK (fx && fx->magic == CC ('V', 's', 't', 'P'), "magic");
    if (! fx) return 1;
    CHECK (sizeof (Fx) == (sizeof (void*) == 8 ? 192 : 144), "struct size %d", (int) sizeof (Fx));
    CHECK (fx->id == (feed ? CC ('J', 'J', 'k', 'F') : CC ('J', 'J', 's', 'K')), "unique id %x", fx->id);
    CHECK (fx->outs == 2 && fx->ins == (feed ? 2 : 0), "outs %d ins %d", fx->outs, fx->ins);
    CHECK (feed ? ! (fx->flags & (1 << 8)) : (fx->flags & (1 << 8)), "IsSynth = %d", ! feed);
    CHECK (fx->flags & (1 << 4), "CanReplacing");
    CHECK (fx->flags & (1 << 5), "ProgramChunks");
    CHECK (fx->flags & 1, "HasEditor");
    CHECK (fx->params == (feed ? 5 : 455), "params %d (as on the MPC)", fx->params);
    CHECK (feed ? fx->programs >= 1 : fx->programs == 10, "programs %d (INIT, 6 lessons, 3 setups)", fx->programs);
    CHECK (fx->process != NULL, "processReplacing");
    fx->dispatch (fx, 0, 0, 0, NULL, 0);                   /* effOpen */
    char s[256] = "";
    fx->dispatch (fx, 45, 0, 0, s, 0);                     /* effGetEffectName */
    CHECK (strcmp (s, feed ? "SKRATCHA FEED" : "SKRATCHA") == 0, "name '%s'", s);
    s[0] = 0; fx->dispatch (fx, 47, 0, 0, s, 0);           /* effGetVendorString */
    CHECK (strcmp (s, "JJ DA PLUG") == 0, "vendor '%s'", s);
    s[0] = 0; fx->dispatch (fx, 48, 0, 0, s, 0);           /* effGetProductString */
    CHECK (strcmp (s, feed ? "SKRATCHA FEED" : "SKRATCHA") == 0, "product '%s'", s);
    CHECK (fx->dispatch (fx, 35, 0, 0, NULL, 0) == (feed ? 1 : 2), "category (%d)", (int) fx->dispatch (fx, 35, 0, 0, NULL, 0));   /* effGetPlugCategory */
    CHECK (fx->dispatch (fx, 58, 0, 0, NULL, 0) == 2400, "VST version");   /* effGetVstVersion */
    if (! feed)
    {
        CHECK (fx->dispatch (fx, 51, 0, 0, (void*) "receiveVstMidiEvent", 0) == 1, "canDo receiveVstMidiEvent");   /* effCanDo */
        CHECK (fx->dispatch (fx, 51, 0, 0, (void*) "receiveVstEvents", 0) == 1, "canDo receiveVstEvents");
    }
    s[0] = 0; fx->dispatch (fx, 8, 0, 0, s, 0);            /* effGetParamName */
    CHECK (strcmp (s, feed ? "Feed Level" : "Level") == 0, "param 0 name '%s'", s);
    /* the MPC's display / helper parameters are not automatable, the sound parameters are */
    int lang = -1, pitch = -1;
    for (int i = 0; i < fx->params; i++) { char nm[64] = ""; fx->dispatch (fx, 8, i, 0, nm, 0); if (! strcmp (nm, feed ? "Status" : "Language")) lang = i; if (! strcmp (nm, feed ? "Channel" : "A Pitch")) pitch = i; }
    CHECK (lang >= 0 && pitch >= 0, "parameters found by name");
    CHECK (fx->dispatch (fx, 26, lang, 0, NULL, 0) == 0, "display parameter not automatable");   /* effCanBeAutomated */
    CHECK (fx->dispatch (fx, 26, pitch, 0, NULL, 0) == 1, "sound parameter automatable");
    const int tp = feed ? 0 : pitch;
    fx->setParam (fx, tp, 0.5f);
    CHECK (fabsf (fx->getParam (fx, tp) - 0.5f) < 1e-4f, "param set/get %f", fx->getParam (fx, tp));
    s[0] = 0; fx->dispatch (fx, 7, tp, 0, s, 0);            /* effGetParamDisplay */
    CHECK (s[0] != 0, "param display '%s'", s);
    fx->dispatch (fx, 10, 0, 0, NULL, 48000.0f);           /* effSetSampleRate */
    fx->dispatch (fx, 11, 0, 256, NULL, 0);                /* effSetBlockSize */
    fx->dispatch (fx, 12, 0, 1, NULL, 0);                  /* effMainsChanged on */
    float l[256], r[256], *outs[2] = { l, r };
    double energy = 0;
    MidiEv ev; memset (&ev, 0, sizeof ev);
    ev.type = 1; ev.size = sizeof ev; ev.delta = 10; ev.data[0] = (char) 0x90; ev.data[1] = 36; ev.data[2] = 100;
    MidiEv ev2 = ev; ev2.data[1] = 47;                      /* START (pad 12): since 3.2 a sample pad does not start the record */
    Events evs; memset (&evs, 0, sizeof evs);
    evs.n = 2; evs.ev[0] = &ev; evs.ev[1] = &ev2;
    if (! feed) CHECK (fx->dispatch (fx, 25, 0, 0, &evs, 0) == 1, "effProcessEvents");
    int ok = 1;
    for (int k = 0; k < 40; k++)
    {
        for (int i = 0; i < 256; i++) l[i] = r[i] = feed ? 0.3f * sinf (i * 0.1f) : 1e9f;
        fx->process (fx, outs, outs, 256);
        for (int i = 0; i < 256; i++) { if (! isfinite (l[i]) || fabsf (l[i]) > 1.0f) ok = 0; energy += l[i] * l[i]; }
    }
    CHECK (ok, "processReplacing writes clean output");
    CHECK (energy > 1.0, "sound (note 36 = slot 1 on deck A / FEED passes the track): energy %.1f", energy);
    if (mpc)
    {
        char nx[64] = "", ny[64] = "";
        fx->dispatch (fx, 8, 287, 0, nx, 0); fx->dispatch (fx, 8, 288, 0, ny, 0);
        CHECK (! strcmp (nx, "Touch X") && ! strcmp (ny, "Touch Y"), "touch pad parameters '%s' '%s'", nx, ny);
        CHECK (fx->dispatch (fx, 26, 287, 0, NULL, 0) == 1 && fx->dispatch (fx, 26, 288, 0, NULL, 0) == 1, "touch pad automatable");
        int ss = -1;
        for (int i = 0; i < 287; i++) { char nm[64] = ""; fx->dispatch (fx, 8, i, 0, nm, 0); if (! strcmp (nm, "A Start/Stop")) ss = i; }
        CHECK (ss >= 0, "A Start/Stop found");
        fx->setParam (fx, ss, 0.0f);                       /* the record stops: only the finger moves it */
        double still = 0, scratch = 0;
        for (int k = 0; k < 160; k++) { fx->process (fx, outs, outs, 256); if (k >= 120) for (int i = 0; i < 256; i++) still += l[i] * l[i]; }
        /* the finger: back and forth on a circle (baby scratch, 90 degrees), points in packets of 3 every 53 ms */
        int sent = 0;
        for (int k = 0; k < 120; k++)
        {
            if (k % 10 == 0)
                for (int j = 0; j < 3; j++, sent++)
                {
                    const double a = 1.5708 * sin (sent * 0.12);
                    fx->setParam (fx, 287, (float) (0.5 + 0.35 * sin (a)));
                    fx->setParam (fx, 288, (float) (0.5 + 0.35 * cos (a)));
                }
            fx->process (fx, outs, outs, 256);
            for (int i = 0; i < 256; i++) scratch += l[i] * l[i];
            usleep (5333);
        }
        printf ("touch pad: energy %.2f while scratching, %.4f standing\n", scratch, still);
        CHECK (scratch > 20.0 * still + 0.5, "finger on the XY pad scratches the stopped record: energy %.2f (still %.4f)", scratch, still);
    }
    void* chunk = NULL;
    intptr_t n = fx->dispatch (fx, 23, 0, 0, &chunk, 0);   /* effGetChunk */
    CHECK (n > 50 && chunk != NULL && memcmp (chunk, "MPCP", 4) == 0, "chunk %d bytes, the MPC's own format", (int) n);
    char* copy = malloc ((size_t) n);
    memcpy (copy, chunk, (size_t) n);
    fx->setParam (fx, tp, 0.0f);
    fx->dispatch (fx, 24, 0, n, copy, 0);                  /* effSetChunk */
    CHECK (fabsf (fx->getParam (fx, tp) - 0.5f) < 1e-2f, "chunk restores the parameter (%f)", fx->getParam (fx, tp));
    free (copy);
    short* rect = NULL;
    fx->dispatch (fx, 13, 0, 0, &rect, 0);                 /* effEditGetRect */
    CHECK (rect && rect[2] - rect[0] >= 200 && rect[3] - rect[1] >= 400, "editor size %dx%d", rect ? rect[3] - rect[1] : -1, rect ? rect[2] - rect[0] : -1);
    fx->dispatch (fx, 12, 0, 0, NULL, 0);                  /* mains off */
    fx->dispatch (fx, 1, 0, 0, NULL, 0);                   /* effClose */
    printf ("%s: %d checks, %d failed\n", fails ? "FAILED" : "PASSED", checks, fails);
    return fails ? 1 : 0;
}
