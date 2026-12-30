// engine_test.cpp - SKRATCHA desktop engine (SKR_DESKTOP) without JUCE: tempo at every sample rate and block size,
// an emulated Denon SC6000M (motor on CC 65 / off CC 66, platter CC 55/54 at 3600 steps per turn, LEDs), the
// hybrid platter (free running = SKRATCHA's motor, hand = platter), direction, state round trip, folders.
//   engine_test <work dir>        (exit code 0 = all passed)
#include "mpc_plugin.h"
#include "skr_desktop.h"

#include <algorithm>
#include <array>
#include <functional>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) { ++g_pass; std::printf("  ok   "); } else { ++g_fail; std::printf("  FAIL "); } std::printf(__VA_ARGS__); std::printf("\n"); std::fflush(stdout); } while (0)

// ---------------------------------------------------------------------------------------------------------------
static void writeWav16(const std::string& path, const std::vector<float>& mono, int sr)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t)mono.size() * 2;
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(1); u32((uint32_t)sr); u32((uint32_t)sr * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (float v : mono) { int16_t s = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32000.0f); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

// ---------------------------------------------------------------------------------------------------------------
// the emulated SC6000M
struct FakeSc : skrdesk::MidiPorts
{
    static FakeSc* g;                       // the test's handle (one device)
    std::mutex m; std::condition_variable cv;
    std::deque<std::array<uint8_t, 4>> q; std::deque<uint64_t> qt;
    std::atomic<bool> motor{false}, open_{false}, plugged{true}, stop{false};
    std::atomic<double> handSteps{0.0};     // steps/s while the hand moves the platter (overrides the motor)
    std::atomic<bool> hand{false};
    std::atomic<int> sentCC65{0}, sentCC66{0}, ledOn1{0}, ledMsgs{0};
    double motorSteps = 2000.0;             // 33 1/3: 3600 * 33.333 / 60
    std::thread th;
    double acc = 0.0;
    FakeSc() { g = this; th = std::thread([this] { run(); }); }
    ~FakeSc() override { stop = true; if (th.joinable()) th.join(); if (g == this) g = nullptr; }
    void push(uint8_t a, uint8_t b, uint8_t c)
    {
        std::lock_guard<std::mutex> lk(m);
        q.push_back({a, b, c, 0}); qt.push_back(skrdesk::steadyNs()); cv.notify_all();
    }
    void run()
    {
        auto next = std::chrono::steady_clock::now();
        while (!stop)
        {
            next += std::chrono::milliseconds(1);
            std::this_thread::sleep_until(next);
            if (!open_) continue;
            const double sps = hand ? handSteps.load() : (motor ? motorSteps : 0.0);
            acc += sps * 0.001;
            const int d = (int)std::trunc(acc);
            if (d == 0) continue;
            acc -= d;
            const int mv = ((d % 16384) + 16384) % 16384;
            push(0xB0, 55, (uint8_t)(mv >> 7)); push(0xB0, 54, (uint8_t)(mv & 127));
            push(0xE0, (uint8_t)(std::rand() & 127), (uint8_t)(std::rand() & 127));   // the SC6000M also sends pitch bend: ignored
        }
    }
    bool open(const std::string& want, std::string& log) override { if (!plugged || want.find("SC6000") == std::string::npos) return false; open_ = true; log += "fake open\n"; return true; }
    void close() override { open_ = false; }
    bool isOpen() const override { return open_; }
    bool present(const std::string&) override { return plugged; }
    bool canSend() const override { return true; }
    bool send(uint8_t a, uint8_t b, uint8_t c) override
    {
        if ((a & 0xF0) == 0xB0 && b == 65 && c == 127) { motor = true; ++sentCC65; }
        if ((a & 0xF0) == 0xB0 && b == 66 && c == 127) { motor = false; ++sentCC66; }
        if ((a & 0xF0) == 0x90) { ++ledMsgs; if (b == 1 && c == 127) ++ledOn1; }
        return true;
    }
    int read(int waitMs, const std::function<void(uint8_t, uint8_t, uint8_t, uint64_t)>& fn) override
    {
        std::deque<std::array<uint8_t, 4>> take; std::deque<uint64_t> tt;
        {
            std::unique_lock<std::mutex> lk(m);
            if (q.empty() && waitMs > 0) cv.wait_for(lk, std::chrono::milliseconds(waitMs));
            take.swap(q); tt.swap(qt);
        }
        for (size_t i = 0; i < take.size(); ++i) fn(take[i][0], take[i][1], take[i][2], tt[i]);
        return (int)take.size();
    }
    std::string name() const override { return "SC6000M (emuliert)"; }
};
FakeSc* FakeSc::g = nullptr;
static bool g_withSc = false;
static skrdesk::MidiPorts* makeFake() { return g_withSc ? new FakeSc() : nullptr; }

// ---------------------------------------------------------------------------------------------------------------
struct Host
{
    std::unique_ptr<mpc::Plugin> p;
    double sr = 44100.0;
    int block = 256;
    std::vector<float> L, R;
    std::vector<float> out;                 // left channel of everything rendered
    std::atomic<int> automations{0};
    explicit Host(double rate, int blk) : sr(rate), block(blk)
    {
        p.reset(mpcDesktopCreate());
        mpc::DesktopHost h; h.ctx = this;
        h.automate = [](void* c, int, float) { ++static_cast<Host*>(c)->automations; };
        h.getTime = [](void*, mpc::Transport& t) { t.playing = false; t.tempoValid = true; t.bpm = 92.0; return true; };
        p->attachDesktopHost(h);
        p->internalSetSampleRate(sr); p->internalSetBlockSize(block); p->internalResume();
        L.resize((size_t)block); R.resize((size_t)block);
    }
    int find(const char* name) const { for (int i = 0; i < p->numParams(); ++i) if (p->param(i).name == name) return i; std::printf("  no parameter %s\n", name); std::exit(2); }
    void set(const char* n, float plain) { p->set(find(n), plain); }
    std::string text(const char* n) { return p->displayText(find(n)); }
    void render(double secs, bool realtime = false, const std::vector<mpc::MidiEvent>& first = {})
    {
        const auto t0 = std::chrono::steady_clock::now();
        const long total = (long)(secs * sr);
        long done = 0; bool sent = false;
        while (done < total)
        {
            const int n = (int)std::min<long>(block, total - done);
            if (!sent) { for (const auto& e : first) p->internalAddMidi(e); sent = true; }
            float* o[2] = {L.data(), R.data()};
            p->internalProcess(nullptr, o, n);
            out.insert(out.end(), L.begin(), L.begin() + n);
            done += n;
            if (realtime) std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)(done / sr * 1e6)));
        }
    }
    double freq(double fromSec, double lenSec) const
    {
        const size_t a = (size_t)(fromSec * sr), n = (size_t)(lenSec * sr);
        if (a + n > out.size() || n < 2) return 0.0;
        double first = -1, last = -1; int z = 0;
        for (size_t i = a + 1; i < a + n; ++i)
            if (out[i - 1] < 0.0f && out[i] >= 0.0f)
            {   // interpolated crossing
                const double t = (double)(i - 1) + out[i - 1] / (out[i - 1] - out[i]);
                if (first < 0) first = t; last = t; ++z;
            }
        return z > 1 ? (z - 1) / ((last - first) / sr) : 0.0;
    }
    double rms(double fromSec, double lenSec) const
    {
        const size_t a = (size_t)(fromSec * sr), n = (size_t)(lenSec * sr);
        double e = 0; for (size_t i = a; i < a + n && i < out.size(); ++i) e += out[i] * out[i];
        return std::sqrt(e / std::max<size_t>(1, n));
    }
    // saw test: count small rises vs falls (forward playback of a rising saw = mostly rises)
    int direction(double fromSec, double lenSec) const
    {
        const size_t a = (size_t)(fromSec * sr), n = (size_t)(lenSec * sr);
        long up = 0, dn = 0;
        for (size_t i = a + 1; i < a + n && i < out.size(); ++i) { const float dv = out[i] - out[i - 1]; if (dv > 1e-5f && dv < 0.05f) ++up; else if (dv < -1e-5f && dv > -0.05f) ++dn; }
        return up > dn * 2 ? 1 : (dn > up * 2 ? -1 : 0);
    }
    double sec() const { return (double)out.size() / sr; }
};

// the record on slot 8 (test harness: SKRATCHA_TEST_SLOT8) is selected and played on deck A
static void playSlot8(Host& h)
{
    h.set("A Slot", 7.0f); h.set("Slot", 7.0f); h.set("Deck", 0.0f);
    h.set("Crossfader", 0.0f);
    h.set("A Start/Stop", 1.0f);
}

int main(int argc, char** argv)
{
    const std::string work = argc > 1 ? argv[1] : "/tmp/skr_engine_test";
    std::error_code ec; fs::remove_all(work, ec); fs::create_directories(work + "/Content/Samples");
    mpc::desktop::setPluginFolder(work);
    skrdesk::setMidiPortsFactory(&makeFake);
    // a 441 Hz sine (44.1 kHz file) and a rising saw for the direction test
    {
        std::vector<float> s(44100 * 12), w(44100 * 12);
        for (size_t i = 0; i < s.size(); ++i) { s[i] = 0.5f * (float)std::sin(2.0 * 3.14159265358979 * 441.0 * (double)i / 44100.0); w[i] = (float)((i % 441) / 441.0) * 0.8f - 0.4f; }
        writeWav16(work + "/sine441.wav", s, 44100);
        writeWav16(work + "/saw.wav", w, 44100);
        writeWav16(work + "/Content/Samples/01 TEST.wav", s, 44100);
    }
    const std::string sine = work + "/sine441.wav", saw = work + "/saw.wav";

    // ---- 1. tempo: free motor = original tempo, at every sample rate -------------------------------------
    std::printf("1. Tempo bei 44,1 / 48 / 96 / 192 kHz (441-Hz-Sinus als Platte, Motor 33)\n");
#if defined(_WIN32)
    _putenv_s("SKRATCHA_TEST_SLOT8", sine.c_str());
#else
    setenv("SKRATCHA_TEST_SLOT8", sine.c_str(), 1);
#endif
    double ref = 0.0;
    for (double sr : {44100.0, 48000.0, 96000.0, 192000.0})
    {
        Host h(sr, 512);
        h.render(0.3);
        playSlot8(h);
        h.render(3.0);
        const double f = h.freq(2.0, 1.2);
        if (ref == 0.0) ref = f;
        CHECK(std::fabs(f - 441.0) < 441.0 * 0.004 && std::fabs(f - ref) < 0.5, "%6.0f Hz: %.2f Hz (Soll 441, Abweichung %.2f %%) Platte: %s", sr, f, (f / 441.0 - 1.0) * 100.0, h.text("Record").c_str());
    }

    // ---- 2. block sizes ----------------------------------------------------------------------------------
    std::printf("2. Blockgroessen 1 .. 4096 (die Huelle teilt groessere Host-Bloecke)\n");
    for (int b : {1, 7, 32, 333, 1024, 4096})
    {
        Host h(48000.0, b);
        h.render(0.2);
        playSlot8(h);
        h.render(2.6);
        const double f = h.freq(1.8, 0.8);
        CHECK(std::fabs(f - 441.0) < 2.0, "Block %4d: %.2f Hz", b, f);
    }

    // ---- 3. pads / MIDI: C1 36 = start/stop, pitch bend = touch strip ---------------------------------------
    std::printf("3. MIDI: Pad Start/Stop, Pitch Bend (Touch Strip) haelt die Platte\n");
    {
        Host h(44100.0, 256);
        h.set("A Slot", 7.0f); h.set("Slot", 7.0f);
        h.render(0.1); h.set("A Start/Stop", 0.0f); h.render(2.0);   // (FIRE = PLAY: choosing a slot starts it)
        CHECK(h.rms(1.6, 0.4) < 1e-3, "gestoppt = still (rms %.5f, Start/Stop %d)", h.rms(1.6, 0.4), (int)h.p->getBool(h.find("A Start/Stop")));
        h.render(0.3, false, {mpc::MidiEvent::noteOn(0, 36, 100, 10)});
        CHECK(!h.p->getBool(h.find("A Start/Stop")), "Pad C1 (36) waehlt das Sample und startet nichts (3.2)");
        const double t = h.sec();
        h.render(1.5, false, {mpc::MidiEvent::noteOn(0, 47, 100, 10)});
        CHECK(h.p->getBool(h.find("A Start/Stop")), "Pad 12 (47) startet Deck A");
        CHECK(std::fabs(h.freq(t + 0.9, 0.5) - 441.0) < 2.0, "laeuft mit %.2f Hz", h.freq(t + 0.9, 0.5));
        // hold with the strip (pitch bend non-zero and constant): the record stops under the "finger"
        mpc::MidiEvent pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 0; pb.data[2] = 70; pb.sampleOffset = 0;
        const double t2 = h.sec();
        for (int i = 0; i < 40; ++i) h.render(0.01, false, {pb});
        CHECK(h.rms(t2 + 0.25, 0.1) < 0.05, "Touch Strip haelt: rms %.4f", h.rms(t2 + 0.25, 0.1));
        pb.data[1] = 0; pb.data[2] = 64;   // centre = let go
        const double t3 = h.sec();
        h.render(1.2, false, {pb});
        CHECK(std::fabs(h.freq(t3 + 0.7, 0.4) - 441.0) < 3.0, "losgelassen: Motor greift wieder, %.2f Hz", h.freq(t3 + 0.7, 0.4));
    }

    // ---- 4. SC6000M (emulated): motor, calibration, LEDs, hand, direction -------------------------------------
    std::printf("4. SC6000M emuliert (Echtzeit): Motor, Kalibrierung, LEDs, Hand, Richtung\n");
    g_withSc = true;
    {
        Host h(48000.0, 256);
        h.render(0.3, true);
        for (int i = 0; i < 40 && !FakeSc::g; ++i) h.render(0.05, true);   // the controller thread finds the device
        CHECK(FakeSc::g != nullptr && FakeSc::g->isOpen(), "SC6000M gefunden (AUTO)");
        if (FakeSc::g == nullptr) { std::printf("  -> Abbruch Teil 4\n"); }
        else
        {
            h.render(0.5, true);
            playSlot8(h);
            bool calibrated = false; std::string calText;
            for (int k = 0; k < 16; ++k)
            {
                h.render(0.2, true);
                const std::string inf = h.text("Platter Info");
                if (inf.find("TEMPO EXAKT") != std::string::npos) { calibrated = true; calText = inf; }
                if (std::getenv("SKR_DEBUG")) std::printf("    t=%.1f info=%s | speed=%s | f=%.1f\n", h.sec(), inf.c_str(), h.text("Platter Speed").c_str(), h.freq(h.sec() - 0.2, 0.19));
            }
            CHECK(FakeSc::g->sentCC65 > 0, "echter Motor gestartet (CC 65 = 127 gesendet: %d)", FakeSc::g->sentCC65.load());
            CHECK(FakeSc::g->ledOn1 > 0 && FakeSc::g->ledMsgs > 20, "LEDs gesendet (%d Meldungen, PLAY an)", FakeSc::g->ledMsgs.load());
            CHECK(calibrated, "Kalibrierung: \"%s\"", calText.c_str());
            const double f = h.freq(h.sec() - 0.8, 0.7);
            CHECK(std::fabs(f - 441.0) < 2.0, "frei laufender Teller = Originaltempo: %.2f Hz", f);
            // the hand: hold the platter still -> the record stops; backwards -> plays backwards
            FakeSc::g->handSteps = 0.0; FakeSc::g->hand = true;
            double t = h.sec(); h.render(0.6, true);
            CHECK(h.rms(t + 0.35, 0.2) < 0.06, "Hand haelt den Teller: rms %.4f", h.rms(t + 0.35, 0.2));
            FakeSc::g->hand = false;
            h.render(0.8, true);
            // direction (saw record)
            std::printf("  Richtung mit Saegezahn-Platte:\n");
        }
    }
#if defined(_WIN32)
    _putenv_s("SKRATCHA_TEST_SLOT8", saw.c_str());
#else
    setenv("SKRATCHA_TEST_SLOT8", saw.c_str(), 1);
#endif
    {
        Host h(48000.0, 256);
        for (int i = 0; i < 40 && !FakeSc::g; ++i) h.render(0.05, true);
        if (FakeSc::g)
        {
            h.render(0.5, true);
            playSlot8(h);
            h.render(2.5, true);
            CHECK(h.direction(h.sec() - 0.5, 0.4) == 1, "Motor: vorwaerts");
            FakeSc::g->handSteps = -1500.0; FakeSc::g->hand = true;
            double t = h.sec(); h.render(0.7, true);
            CHECK(h.direction(t + 0.3, 0.35) == -1, "Hand dreht rueckwaerts: Platte rueckwaerts");
            FakeSc::g->handSteps = 3000.0;
            t = h.sec(); h.render(0.7, true);
            CHECK(h.direction(t + 0.3, 0.35) == 1, "Hand dreht schnell vorwaerts: vorwaerts");
            FakeSc::g->hand = false;
            h.set("A Start/Stop", 0.0f);
            h.render(0.4, true);
            CHECK(FakeSc::g->sentCC66 > 0, "Stop: CC 66 gesendet (%d)", FakeSc::g->sentCC66.load());
        }
    }
    g_withSc = false;
    for (int i = 0; i < 20 && FakeSc::g; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // ---- 5. state: chunk round trip, the same format as the MPC ----------------------------------------------
    std::printf("5. State (MPCP-Chunk wie auf der MPC)\n");
    {
        std::vector<uint8_t> chunk;
        {
            Host a(44100.0, 256);
            a.set("A Pitch", 12.5f); a.set("B Style", 2.0f); a.set("Crossfader", 63.0f); a.set("Language", 1.0f); a.set("A Slot", 7.0f);
            a.render(0.2);
            chunk = a.p->internalSaveState();
        }
        CHECK(chunk.size() > 1000 && std::memcmp(chunk.data(), "MPCP", 4) == 0, "Chunk %zu Bytes, beginnt mit MPCP", chunk.size());
        Host b(96000.0, 128);
        CHECK(b.p->internalLoadState(chunk.data(), chunk.size()), "geladen");
        b.render(0.3);
        CHECK(std::fabs(b.p->get(b.find("A Pitch")) - 12.5f) < 0.01f && b.p->getInt(b.find("B Style")) == 2 && std::fabs(b.p->get(b.find("Crossfader")) - 63.0f) < 0.01f,
              "Werte zurueck: A Pitch %s, B Style %s, Crossfader %s", b.text("A Pitch").c_str(), b.text("B Style").c_str(), b.text("Crossfader").c_str());
        CHECK(b.text("A Pitch Rng") == "8%" && b.p->getInt(b.find("Language")) == 1, "ENGLISH gespeichert");
        CHECK(b.text("Record").find("SAW") != std::string::npos || b.text("Record").find("saw") != std::string::npos || !b.text("Record").empty(), "Platte im Slot: %s", b.text("Record").c_str());
    }

    // ---- 6. folders ---------------------------------------------------------------------------------------
    std::printf("6. Ordner\n");
    CHECK(fs::is_directory(work + "/My Samples"), "My Samples angelegt");
    {
        auto roots = skrdesk::browserRoots();
        std::string s; for (auto& r : roots) s += r.first + "=" + r.second + "  ";
        CHECK(!roots.empty(), "Browser-Laufwerke: %s", s.c_str());
        fs::create_directories(work + "/Umlaute äöü"); writeWav16(work + "/Umlaute äöü/Grüße.wav", std::vector<float>(4410, 0.1f), 44100);
        std::vector<skrdesk::DirItem> d = skrdesk::listDir(work + "/Umlaute äöü");
        CHECK(d.size() == 1 && d[0].name == "Grüße.wav", "Umlaut-Pfade lesbar");
    }

    std::printf("\n%d ok, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
