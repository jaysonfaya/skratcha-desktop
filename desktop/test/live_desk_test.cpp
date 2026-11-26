// live_desk_test.cpp - SKRATCHA FEED + SKRATCHA (desktop engines, shared memory) in one process: FEED is an insert on
// a "track" playing a 1 kHz tone, SKRATCHA records it (REC, GRAB) and scratches it LIVE; the scratched sound must
// come back out of FEED (REPLACE). Real time, like a DAW.
//   live_desk_test <work dir> [sample rate] [block]
#include "mpc_plugin.h"
#include "skr_desktop.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

mpc::Plugin* mpcDesktopCreateFeed();   // FEED is compiled with -DmpcDesktopCreate=mpcDesktopCreateFeed

static int g_fail = 0, g_pass = 0;
#define CHECK(c, ...) do { if (c) { ++g_pass; std::printf("  ok   "); } else { ++g_fail; std::printf("  FAIL "); } std::printf(__VA_ARGS__); std::printf("\n"); std::fflush(stdout); } while (0)
static int find(mpc::Plugin* p, const char* n) { for (int i = 0; i < p->numParams(); ++i) if (p->param(i).name == n) return i; std::printf("no %s\n", n); std::exit(2); }

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    const std::string work = argc > 1 ? argv[1] : "/tmp/skr_live";
    const double sr = argc > 2 ? std::atof(argv[2]) : 48000.0;
    const int bs = argc > 3 ? std::atoi(argv[3]) : 512;
    std::error_code ec; fs::remove_all(work, ec); fs::create_directories(work + "/Content/Samples");
    mpc::desktop::setPluginFolder(work);
    for (int c = 1; c <= 4; ++c) { /* fresh links */ }
    std::unique_ptr<mpc::Plugin> sk(mpcDesktopCreate()), fe(mpcDesktopCreateFeed());
    for (mpc::Plugin* p : {sk.get(), fe.get()}) { p->internalSetSampleRate(sr); p->internalSetBlockSize(bs); p->internalResume(); }
    const int pLive = find(sk.get(), "Live"), pRec = find(sk.get(), "Rec Tap"), pGrab = find(sk.get(), "Grab");
    const int pFeedInfo = find(sk.get(), "Feed Info"), pRecInfo = find(sk.get(), "Rec Info"), pFStatus = find(fe.get(), "Status");
    std::printf("LIVE / REC / GRAB bei %.0f Hz, Block %d\n", sr, bs);
    std::vector<float> inL((size_t)bs), inR((size_t)bs), so0((size_t)bs), so1((size_t)bs);
    std::vector<float> F, S;
    double ph = 0.0;
    const auto t0 = std::chrono::steady_clock::now();
    const double total = 7.0;
    std::string feedSeen, recSeen;
    for (long b = 0; b * bs < (long)(total * sr); ++b)
    {
        const double t = b * bs / sr;
        for (int i = 0; i < bs; ++i) { inL[(size_t)i] = inR[(size_t)i] = 0.4f * (float)std::sin(ph); ph += 2.0 * 3.14159265358979 * 1000.0 / sr; }
        auto at = [&](double when) { return t <= when && when < t + bs / sr; };
        if (at(1.0)) sk->set(pLive, 1.0f);
        if (t >= 2.0 && t < 2.4)
        {
            const double v = -0.6 * std::sin((t - 2.0) / 0.4 * 3.14159265358979);
            const int val = std::max(0, std::min(16383, (int)std::lround(8192 + v * 8191)));
            mpc::MidiEvent e; e.size = 3; e.data[0] = 0xE0; e.data[1] = (uint8_t)(val & 127); e.data[2] = (uint8_t)(val >> 7); sk->internalAddMidi(e);
        }
        if (at(2.4)) { mpc::MidiEvent e; e.size = 3; e.data[0] = 0xE0; e.data[1] = 0; e.data[2] = 64; sk->internalAddMidi(e); }
        if (at(3.5)) sk->set(pLive, 0.0f);
        if (at(4.0)) sk->set(pRec, 1.0f);
        if (at(5.0)) sk->set(pRec, 0.0f);
        if (at(5.5)) sk->set(pGrab, 1.0f);
        float* fio[2] = {inL.data(), inR.data()};     // FEED processes in place (insert)
        float* sout[2] = {so0.data(), so1.data()};
        fe->internalProcess(fio, fio, bs);
        sk->internalProcess(nullptr, sout, bs);
        for (int i = 0; i < bs; ++i) { F.push_back(inL[(size_t)i]); S.push_back(so0[(size_t)i]); }
        if (t > 1.5 && t < 3.4) feedSeen = sk->displayText(pFeedInfo);
        if (t > 4.2 && t < 5.0) recSeen = sk->displayText(pRecInfo);
        std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)((b + 1) * bs / sr * 1e6)));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    const std::string recEnd = sk->displayText(pRecInfo);
    std::printf("  Feed Info: %s | FEED Status: %s\n  Rec waehrend: %s | Rec am Ende: %s\n", feedSeen.c_str(), fe->displayText(pFStatus).c_str(), recSeen.c_str(), recEnd.c_str());
    // the FEED output during the scratch (2.0 .. 2.4 s) is not the dry 1 kHz tone any more
    auto dev = [&](double a, double len) {
        double d = 0; size_t n = 0; double p = 2.0 * 3.14159265358979 * 1000.0 / sr;
        for (size_t i = (size_t)(a * sr); i < (size_t)((a + len) * sr) && i < F.size(); ++i, ++n) d += std::fabs(F[i] - 0.4f * (float)std::sin(p * (double)i));
        return n ? d / n : 0.0; };
    CHECK(dev(0.2, 0.6) < 1e-4, "vor LIVE: FEED gibt die Spur trocken durch (Abweichung %.5f)", dev(0.2, 0.6));
    CHECK(dev(2.05, 0.3) > 0.05, "waehrend LIVE-Scratch: FEED spielt den Scratch zurueck (Abweichung %.3f)", dev(2.05, 0.3));
    CHECK(dev(4.2, 0.6) < 1e-3, "nach LIVE: wieder trocken (Abweichung %.5f)", dev(4.2, 0.6));
    int wavs = 0;
    for (auto& e : fs::directory_iterator(work + "/My Samples/SKRATCHA REC", ec)) if (e.path().extension() == ".wav") ++wavs;
    CHECK(wavs >= 2, "REC und GRAB als WAV gespeichert (%d Dateien in My Samples/SKRATCHA REC)", wavs);
    std::printf("\n%d ok, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
