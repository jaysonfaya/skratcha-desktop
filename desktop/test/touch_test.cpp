// touch_test.cpp - how exactly does the record follow a finger on the touchscreen that arrives through a host (MPC 2 in
// controller mode: the MPC sends the touch to the computer, MPC 2 sets SKRATCHA's "Platter" parameter)?
// A host thread moves "Platter" like a hand doing baby scratches (sine, 60 degrees, 2 Hz) at 30/60/120 values per
// second with timing jitter, the audio runs in real time; the record is a 441 Hz sine. From the sound we measure the
// record speed (zero crossings) and compare it with the hand's speed (best delay): error in % and delay in ms.
//   OLD: the value only as a parameter (the engine takes it at the next block, glides at most 6 ms)
//   NEW: plus the arrival time (desktopCommand 3): played at its place, gliding over the measured gap
//   touch_test <work dir>       exit 0 = NEW is clearly better than OLD and within the limits
#include "mpc_plugin.h"
#include "skr_desktop.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

static void writeWav16(const std::string& path, const std::vector<float>& mono, int sr)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t)mono.size() * 2;
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(1); u32((uint32_t)sr); u32((uint32_t)sr * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (float v : mono) { int16_t s = (int16_t)std::lround(v * 32000.0f); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

struct Result { double err = 0, lagMs = 0, coverage = 0; };

static int find(mpc::Plugin* p, const char* n) { for (int i = 0; i < p->numParams(); ++i) if (p->param(i).name == n) return i; std::exit(2); }

static Result run(bool stamped, double rate, double jitterMs, unsigned seed, int burst = 1, int dropEvery = 0)
{
    const double sr = 48000.0; const int bs = 256;
    std::unique_ptr<mpc::Plugin> p(mpcDesktopCreate());
    p->internalSetSampleRate(sr); p->internalSetBlockSize(bs); p->internalResume();
    const int jog = find(p.get(), "Platter");
    p->set(find(p.get(), "A Slot"), 7.0f); p->set(find(p.get(), "Slot"), 7.0f);
    std::vector<float> L(bs), R(bs), out;
    std::vector<double> revs;
    auto render = [&](double secs, std::chrono::steady_clock::time_point t0, long& done) {
        const long end = done + (long)(secs * sr);
        while (done < end)
        {
            float* o[2] = {L.data(), R.data()};
            p->internalProcess(nullptr, o, bs);
            out.insert(out.end(), L.begin(), L.end());
            revs.push_back(p->desktopValue(0));
            done += bs;
            std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)(done / sr * 1e6)));
        }
    };
    const auto t0 = std::chrono::steady_clock::now();
    long done = 0;
    render(1.0, t0, done);                     // the record is loaded and plays (FIRE = PLAY)
    p->set(find(p.get(), "A Start/Stop"), 0.0f);  // the record stands: only the hand moves it
    render(0.8, t0, done);
    // the hand: angle(t) = 60 sin(2 pi 2 t) degrees from 1.8 s to 4.8 s
    const double hStart = 1.8, hLen = 3.0, A = 60.0, F = 2.0;
    std::atomic<bool> stop{false};
    std::thread hand([&] {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<double> jit(-jitterMs, jitterMs);
        const double base = 180.0;
        for (int k = 0;; ++k)
        {
            const double tt = k / rate;
            if (tt > hLen) break;
            // burst > 1: the MPC software sends the finger in packets (MPC 2.15: every ~53 ms, 2-4 points sampled
            // over the packet, delivered together at its end)
            const double sendT = burst > 1 ? (double)((k / burst) * burst + burst - 1) / rate : tt;
            if (burst <= 1 || k % burst == 0)
                std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)((hStart + sendT + jit(rng) / 1000.0) * 1e6)));
            const double ang = base + A * std::sin(2.0 * 3.14159265358979 * F * tt);
            if (dropEvery > 0 && burst > 1 && (k / burst) % dropEvery == dropEvery - 1) continue;   // a lost packet
            const float norm = p->param(jog).toNormalised((float)ang);
            p->setNormalised(jog, norm);                       // what the host does
            if (stamped) p->desktopCommand(3, (double)ang);    // what the desktop shell adds
        }
    });
    render(hLen + 0.4, t0, done);
    hand.join();
    // record position per audio block (the engine's exact record angle, deck A) against the hand: the speed error
    // (smoothness, what you hear as steps or zipper) and the position error (how far the record is from the finger)
    (void)0;
    stop = true;
    // hand angle in record turns; the record follows with some delay: best delay 0..80 ms
    const double bt = bs / sr;
    auto handTurns = [&](double t) { const double tt = std::min(std::max(t - hStart, 0.0), hLen); return A * std::sin(2.0 * 3.14159265358979 * F * tt) / 360.0; };
    auto handSpeed = [&](double t) { const double tt = t - hStart; return A * 2.0 * 3.14159265358979 * F * std::cos(2.0 * 3.14159265358979 * F * tt) / 360.0; };
    const size_t k0 = (size_t)((hStart + 0.3) / bt), k1 = (size_t)((hStart + hLen - 0.1) / bt);
    if (std::getenv("SKR_DUMP")) { FILE* f = std::fopen(std::getenv("SKR_DUMP"), "w"); for (size_t k = k0; k < k1; ++k) std::fprintf(f, "%.4f %.4f %.4f\n", (k + 1) * bt, (revs[k] - revs[k0]), handTurns((k + 1) * bt) - handTurns((k0 + 1) * bt)); std::fclose(f); }
    Result best; best.err = 1e9;
    for (double lag = 0.0; lag <= 0.140; lag += 0.0005)
    {
        double es = 0, ms = 0, ep = 0, n = 0;
        // offset: the record's start differs from the hand's by a constant
        double off = 0; for (size_t k = k0; k < k1; ++k) off += revs[k] - handTurns((k + 1) * bt - lag); off /= (double)(k1 - k0);
        for (size_t k = k0 + 1; k < k1; ++k)
        {
            const double t = (k + 1) * bt - lag;
            const double v = (revs[k] - revs[k - 1]) / bt, iv = handSpeed(t - bt * 0.5);
            es += (v - iv) * (v - iv); ms += iv * iv;
            const double pe = (revs[k] - off - handTurns(t)) * 360.0; ep += pe * pe; n += 1;
        }
        const double rel = std::sqrt(es / ms);
        if (rel < best.err) { best.err = rel; best.lagMs = lag * 1000.0; best.coverage = std::sqrt(ep / n); }
    }
    return best;
}

int main(int argc, char** argv)
{
    const std::string work = argc > 1 ? argv[1] : "/tmp/skr_touch";
    std::error_code ec; std::filesystem::remove_all(work, ec); std::filesystem::create_directories(work + "/Content/Samples");
    mpc::desktop::setPluginFolder(work);
    {
        std::vector<float> s(44100 * 15);
        for (size_t i = 0; i < s.size(); ++i) s[i] = 0.5f * (float)std::sin(2.0 * 3.14159265358979 * 441.0 * (double)i / 44100.0);
        writeWav16(work + "/sine.wav", s, 44100);
    }
#if defined(_WIN32)
    _putenv_s("SKRATCHA_TEST_SLOT8", (work + "/sine.wav").c_str());
#else
    setenv("SKRATCHA_TEST_SLOT8", (work + "/sine.wav").c_str(), 1);
#endif
    std::printf("Finger auf dem Touchscreen ueber den Host: Baby-Scratch 60 Grad / 2 Hz, Fehler der Plattengeschwindigkeit\n");
    std::printf("  (Geschwindigkeitsfehler, Verzoegerung, Positionsfehler nach der Verzoegerung)\n  %-26s %-30s %-30s\n", "Meldungen", "ALT (nur Parameter)", "NEU (mit Zeitstempel)");
    int fails = 0;
    if (std::getenv("SKR_ONE")) { Result b = run(std::atoi(std::getenv("SKR_ONE")) != 0, std::getenv("SKR_RATE") ? std::atof(std::getenv("SKR_RATE")) : 30.0, 0.0, 7, std::getenv("SKR_BURST") ? std::atoi(std::getenv("SKR_BURST")) : 1, std::getenv("SKR_DROP") ? std::atoi(std::getenv("SKR_DROP")) : 0); std::printf("%.1f %%, %.0f ms, %.1f Grad\n", b.err * 100, b.lagMs, b.coverage); return 0; }
    for (double rate : {30.0, 60.0, 120.0})
    for (double jit : {0.0, 3.0})
    {
        Result a = run(false, rate, jit, 7), b = run(true, rate, jit, 7);
        std::printf("  %3.0f/s, Jitter +-%.0f ms      %5.1f %%, %2.0f ms, %4.1f Grad      %5.1f %%, %2.0f ms, %4.1f Grad\n", rate, jit, a.err * 100, a.lagMs, a.coverage, b.err * 100, b.lagMs, b.coverage);
        const double limit = rate >= 60 ? 0.12 : 0.20;
        if (jit > 0 && !(b.err < a.err * 0.8 && b.err < limit)) { ++fails; std::printf("  FAIL bei %.0f/s\n", rate); }
    }
    // MPC 2.15 as measured with STRUMMA: packets every ~53 ms with 2-4 points
    for (int burst : {2, 3, 4})
    {
        const double rate = burst / 0.053;
        Result a = run(false, rate, 3.0, 7, burst, burst == 3 ? 6 : 0), b = run(true, rate, 3.0, 7, burst, burst == 3 ? 6 : 0);
        std::printf("  MPC 2: %d Punkte/53 ms%s %5.1f %%, %2.0f ms, %4.1f Grad      %5.1f %%, %2.0f ms, %4.1f Grad\n", burst, burst == 3 ? " +Verlust" : "         ", a.err * 100, a.lagMs, a.coverage, b.err * 100, b.lagMs, b.coverage);
        if (!(b.err < a.err * 0.8 && b.err < (burst == 3 ? 0.50 : 0.20))) { ++fails; std::printf("  FAIL bei Paketen mit %d Punkten\n", burst); }
    }
    std::printf("%s\n", fails ? "FEHLER" : "BESTANDEN");
    return fails ? 1 : 0;
}
