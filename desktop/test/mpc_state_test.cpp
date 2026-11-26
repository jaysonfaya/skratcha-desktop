// mpc_state_test.cpp - a SKRATCHA project moves between the MPC and the desktop: the MPC build (native .so from the
// official SDK, VST2 ABI) and the desktop engine (SKR_DESKTOP) read each other's state chunk.
//   mpc_state_test <SKRATCHA MPC .so> <work dir>
#include "mpc_plugin.h"   // the desktop one
#include "skr_desktop.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// the few VST2 numbers this test needs (independent of the SDK headers)
struct AEff { int32_t magic; intptr_t (*dispatcher)(AEff*, int32_t, int32_t, intptr_t, void*, float); void* process;
              void (*setParameter)(AEff*, int32_t, float); float (*getParameter)(AEff*, int32_t); int32_t numPrograms, numParams, numInputs, numOutputs, flags;
              intptr_t r1, r2; int32_t initialDelay, rr1, rr2; float ioRatio; void* object; void* user; int32_t uniqueID, version;
              void (*processReplacing)(AEff*, float**, float**, int32_t); };
enum { effOpen = 0, effClose = 1, effGetParamName = 8, effSetSampleRate = 10, effSetBlockSize = 11, effMainsChanged = 12, effGetChunk = 23, effSetChunk = 24 };
static intptr_t host(AEff*, int32_t op, int32_t, intptr_t, void*, float) { return op == 1 ? 2400 : 0; }

static int g_fail = 0, g_pass = 0;
#define CHECK(c, ...) do { if (c) { ++g_pass; std::printf("  ok   "); } else { ++g_fail; std::printf("  FAIL "); } std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

int main(int argc, char** argv)
{
    if (argc < 3) { std::printf("usage: mpc_state_test <mpc .so> <work dir>\n"); return 2; }
    std::error_code ec; std::filesystem::create_directories(std::string(argv[2]) + "/Content/Samples", ec);
    mpc::desktop::setPluginFolder(argv[2]);
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::printf("dlopen: %s\n", dlerror()); return 2; }
    auto entry = (AEff* (*)(intptr_t (*)(AEff*, int32_t, int32_t, intptr_t, void*, float)))dlsym(lib, "VSTPluginMain");
    AEff* m = entry(host);
    m->dispatcher(m, effOpen, 0, 0, nullptr, 0); m->dispatcher(m, effSetSampleRate, 0, 0, nullptr, 44100.f);
    m->dispatcher(m, effSetBlockSize, 0, 256, nullptr, 0); m->dispatcher(m, effMainsChanged, 0, 1, nullptr, 0);
    std::unique_ptr<mpc::Plugin> d(mpcDesktopCreate());
    d->internalSetSampleRate(48000.0); d->internalSetBlockSize(256); d->internalResume();
    CHECK(m->numParams == d->numParams(), "gleiche Parameterzahl: MPC %d, Desktop %d", m->numParams, d->numParams());
    int sameNames = 0;
    for (int i = 0; i < m->numParams && i < d->numParams(); ++i) { char n[64] = {0}; m->dispatcher(m, effGetParamName, i, 0, n, 0); if (d->param(i).name.compare(0, 31, n) == 0) ++sameNames; }
    CHECK(sameNames == m->numParams, "gleiche Namen und Reihenfolge (%d/%d)", sameNames, m->numParams);

    // MPC -> desktop: change many parameters on the MPC, then load its chunk on the desktop
    for (int i = 1; i < m->numParams; ++i) if (i % 3 == 0) m->setParameter(m, i, std::fmod(0.137f * (float)i, 1.0f));
    void* data = nullptr; const intptr_t n = m->dispatcher(m, effGetChunk, 0, 0, &data, 0);
    CHECK(n > 100 && data != nullptr, "MPC-Chunk %ld Bytes", (long)n);
    CHECK(d->internalLoadState((const uint8_t*)data, (size_t)n), "Desktop laedt den MPC-Chunk");
    // the sound parameters must be equal; display / helper values (text counters, browser position, mirrors) are
    // moved by both engines' background threads all the time and are only counted
    auto compare = [&](const char* what) {
        int same = 0, diff = 0, live = 0;
        for (int i = 0; i < m->numParams; ++i)
        {
            // compare plain values (slot 5, 33 rpm ...): a choice set to an in-between raw value snaps on either side
            const float a = d->param(i).toPlain(m->getParameter(m, i)), b = d->param(i).toPlain(d->getNormalised(i));
            if (!d->param(i).automatable) { if (std::fabs(a - b) >= 1e-5f) ++live; continue; }
            if (std::fabs(a - b) <= 1e-4f * (1.0f + std::fabs(a))) ++same; else { ++diff; if (diff < 10) std::printf("    #%d %s MPC %.4f Desktop %.4f\n", i, d->param(i).name.c_str(), a, b); }
        }
        CHECK(diff == 0 && same >= 60, "%s: alle Klang-Parameter gleich (%d gleich, %d anders; %d Anzeige-Werte laufen)", what, same, diff, live);
    };
    compare("MPC -> Desktop");

    // desktop -> MPC
    for (int i = 1; i < d->numParams(); ++i) if (i % 4 == 1) d->setNormalised(i, std::fmod(0.311f * (float)i, 1.0f));
    const std::vector<uint8_t> dc = d->internalSaveState();
    CHECK(m->dispatcher(m, effSetChunk, 0, (intptr_t)dc.size(), (void*)dc.data(), 0) == 1, "MPC laedt den Desktop-Chunk (%zu Bytes)", dc.size());
    compare("Desktop -> MPC");
    m->dispatcher(m, effClose, 0, 0, nullptr, 0);
    std::printf("\n%d ok, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
