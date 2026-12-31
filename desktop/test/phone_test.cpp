// phone_test.cpp - how exactly does the record follow a finger on the phone web app?
// A pretend phone speaks to the real server over a real TCP connection (WebSocket, code, time stamps from a clock that
// differs from the computer's), its messages held up by a jittery "Wi-Fi". The audio runs in real time. Measured: the
// record's angle in the sound against the finger's true angle (best constant delay), and whether CUT falls on the
// same spot of the record as on the phone.
//   phone_test <work dir>     exit 0 = all within the limits
#include "mpc_plugin.h"
#include "skr_desktop.h"
#include "skr_phone.h"
#include "skr_phonecurve.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>
#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  using sock_t = SOCKET;
  static void closeSock(sock_t s) { closesocket(s); }
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  #include <sys/socket.h>
  #include <unistd.h>
  using sock_t = int;
  static void closeSock(sock_t s) { ::close(s); }
#endif
static const double PI = 3.14159265358979;
static int fails = 0, oks = 0;
static void check(bool ok, const std::string& what, const std::string& info = "") { ok ? ++oks : ++fails; std::printf("%s %s  %s\n", ok ? "ok  " : "FAIL", what.c_str(), info.c_str()); std::fflush(stdout); }
static std::string f1(double v, const char* f = "%.1f") { char b[64]; std::snprintf(b, sizeof(b), f, v); return b; }
// CI machines are shared and stall now and then: SKR_RELAX=4 there
static double relax() { const char* r = std::getenv("SKR_RELAX"); return r != nullptr ? std::atof(r) : 1.0; }
static double nowMs() { return (double)skrdesk::steadyNs() / 1e6; }

static void writeSine(const std::string& path)
{
    const int sr = 44100, n = sr * 12; FILE* f = std::fopen(path.c_str(), "wb");
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + n * 2); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(1); u32(sr); u32(sr * 2); u16(2); u16(16); std::fwrite("data", 1, 4, f); u32(n * 2);
    for (int i = 0; i < n; ++i) u16((uint16_t)(int16_t)(12000 * std::sin(2 * PI * 1000.0 * i / sr)));
    std::fclose(f);
}

struct Phone                                                     // a WebSocket client with its own clock and bad Wi-Fi
{
    sock_t s{}; double skew = 123456.7; std::mt19937 rng{7};
    double jitter = 0, spikeEvery = 0, spike = 0; double base = 1.0;
    struct Out { double at; std::string m; };
    std::deque<Out> q; std::mutex m; std::atomic<bool> quit{false}; std::thread th, rd; std::string got; double lastAt = 0;
    std::atomic<int> states{0};
    double t() const { return nowMs() + skew; }
    static sock_t dial(int port)
    {
        const sock_t s = ::socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a; std::memset(&a, 0, sizeof(a)); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::connect(s, (sockaddr*)&a, sizeof(a)); int one = 1; ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one)); return s;
    }
    static std::string http(int port, const std::string& req)
    { const sock_t s = dial(port); ::send(s, req.data(), (int)req.size(), 0); std::string r; char b[4096]; for (;;) { const auto n = ::recv(s, b, sizeof(b), 0); if (n <= 0) break; r.append(b, (size_t)n); if (r.size() > 400000) break; } closeSock(s); return r; }
    bool open(int port, const std::string& code)
    {
        s = dial(port);
        const std::string r = "GET /ws?k=" + code + " HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
        ::send(s, r.data(), (int)r.size(), 0);
        std::string h; char c; while (h.find("\r\n\r\n") == std::string::npos) { if (::recv(s, &c, 1, 0) != 1) return false; h += c; }
        if (h.find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == std::string::npos) return false;       // the RFC's own example
        rd = std::thread([this] { char b[4096]; for (;;) { const auto n = ::recv(s, b, sizeof(b), 0); if (n <= 0) break; std::lock_guard<std::mutex> g(m); got.append(b, (size_t)n); if (got.size() > 65536) got.erase(0, 32768); ++states; } });
        th = std::thread([this] { while (!quit) { std::string o; { std::lock_guard<std::mutex> g(m); if (!q.empty() && q.front().at <= nowMs()) { o = q.front().m; q.pop_front(); } } if (o.empty()) { std::this_thread::sleep_for(std::chrono::microseconds(300)); continue; } raw(o); } });
        return true;
    }
    void raw(const std::string& t0)
    { std::string f; f += (char)0x81; if (t0.size() < 126) f += (char)(0x80 | t0.size()); else { f += (char)(0x80 | 126); f += (char)(t0.size() >> 8); f += (char)(t0.size() & 255); } const char k[4] = {1, 2, 3, 4}; f.append(k, 4); for (size_t i = 0; i < t0.size(); ++i) f += (char)(t0[i] ^ k[i & 3]); ::send(s, f.data(), (int)f.size(), 0); }
    int cnt = 0;
    void say(const std::string& x)                                // TCP: late, but in order
    {
        double d = base + std::uniform_real_distribution<double>(0, jitter)(rng);
        if (spikeEvery > 0 && std::uniform_real_distribution<double>(0, 1)(rng) < 1.0 / spikeEvery) d += spike;
        std::lock_guard<std::mutex> g(m); lastAt = std::max(lastAt, nowMs() + d); q.push_back({lastAt, x});
    }
    void close() { quit = true; if (th.joinable()) th.join();
#if defined(_WIN32)
        ::shutdown(s, SD_BOTH);
#else
        ::shutdown(s, SHUT_RDWR);
#endif
        if (rd.joinable()) rd.join(); closeSock(s); quit = false; q.clear(); lastAt = 0; }
};

struct Audio                                                      // a DAW: real time, block size, callback jitter, bursts
{
    std::unique_ptr<mpc::Plugin> p; int bs = 256, burst = 1; double sr = 48000;
    std::atomic<bool> quit{false}; std::thread th;
    struct Pt { double ms, rev; float rms; int hand; }; std::vector<Pt> log; std::mutex m; std::vector<float> wav;
    void go()
    {
        th = std::thread([this] {
            std::vector<float> L(bs), R(bs); float* o[2] = {L.data(), R.data()}; const auto t0 = std::chrono::steady_clock::now(); long long n = 0; std::mt19937 rng(3);
            while (!quit)
            {
                for (int b = 0; b < burst; ++b)
                {
                    const double at = nowMs();
                    p->internalProcess(nullptr, o, bs); n += bs; double e = 0; for (float v : L) e += v * v;
                    std::lock_guard<std::mutex> g(m); log.push_back({at, p->desktopValue(0), (float)std::sqrt(e / bs), 0}); wav.insert(wav.end(), L.begin(), L.end());
                }
                std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)(n / sr * 1e6) + (long long)(rng() % 700)));
            }
        });
    }
    void end() { quit = true; if (th.joinable()) th.join(); quit = false; }
    size_t mark() { std::lock_guard<std::mutex> g(m); return log.size(); }
    float rms(double secs) { std::lock_guard<std::mutex> g(m); const size_t k = std::min(log.size(), (size_t)(secs * sr / bs)); double e = 0; for (size_t i = log.size() - k; i < log.size(); ++i) e += log[i].rms * log[i].rms; return (float)std::sqrt(e / std::max<size_t>(1, k)); }
    double freq(double secs) { std::lock_guard<std::mutex> g(m); const size_t k = std::min(wav.size() - 2, (size_t)(secs * sr)); int z = 0; for (size_t i = wav.size() - k; i < wav.size(); ++i) if (wav[i - 1] < 0 && wav[i] >= 0) ++z; return z / (k / sr); }
};
static int find(mpc::Plugin* p, const char* n) { for (int i = 0; i < p->numParams(); ++i) if (p->param(i).name == n) return i; std::exit(2); }
static void nap(double ms) { std::this_thread::sleep_for(std::chrono::microseconds((long long)(ms * 1000))); }

// baby scratches: 2.5 per second, 70 degrees, amplitude slowly changing
static double finger(double s) { return (70.0 / 360.0) * std::sin(2 * PI * 2.5 * s) * (0.75 + 0.25 * std::sin(2 * PI * 0.31 * s)) * (1.0 - std::exp(-s * 12)); }

struct Res { double errDeg, delay, peakDeg; };
static Res scratch(Phone& ph, Audio& au, double rate, double secs, bool noise)
{
    char b[96];
    for (int i = 0; i < 40; ++i) { std::snprintf(b, sizeof(b), "h %.2f", ph.t()); ph.say(b); nap(20); }   // the app's heartbeat
    const size_t m0 = au.mark(); const double t0 = nowMs();
    std::snprintf(b, sizeof(b), "d %.2f 0", ph.t()); ph.say(b);
    std::normal_distribution<double> nz(0, noise ? 0.12 / 360 : 0);
    for (int k = 1;; ++k)
    {
        const double due = k * 1000.0 / rate; if (due > secs * 1000) break;
        while (nowMs() < t0 + due) nap(0.2);
        std::snprintf(b, sizeof(b), "m %.2f %.6f", t0 + due + ph.skew, finger(due / 1000) + nz(ph.rng)); ph.say(b);
    }
    std::snprintf(b, sizeof(b), "u %.2f 0", ph.t()); ph.say(b); nap(150);
    std::lock_guard<std::mutex> g(au.m);
    std::vector<Audio::Pt> L(au.log.begin() + (long)m0, au.log.end());
    Res best{1e9, 0, 0};
    const double blk = au.bs / au.sr * 1000;
    // host time of a block = its place at the sample rate (bursts!), taken from the first block
    for (double d = 0; d < 130; d += 0.25)
    {
        double e = 0, pk = 0, off = 0; int n = 0;
        for (int pass = 0; pass < 2; ++pass)
        {
            double sum = 0; e = 0; pk = 0; n = 0;
            for (size_t i = 0; i < L.size(); ++i)
            {
                const double s = (L[0].ms + (double)i * blk - t0 - d) / 1000; if (s < 0.4 || s > secs - 0.1) continue;
                const double x = (L[i].rev - off - finger(s)) * 360; sum += x; e += x * x; pk = std::max(pk, std::fabs(x)); ++n;
            }
            if (pass == 0) off = sum / std::max(1, n) / 360;
        }
        e = std::sqrt(e / std::max(1, n)); if (e < best.errDeg) best = {e, d, pk};
    }
    return best;
}

int main(int argc, char** argv)
{
#if defined(_WIN32)
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
#endif
    const std::string dir = argc > 1 ? argv[1] : "/tmp/skr_phone";
    std::filesystem::remove_all(dir); std::filesystem::create_directories(dir + "/Content/Samples"); std::filesystem::create_directories(dir + "/My Samples");
    writeSine(dir + "/sine.wav");
#if defined(_WIN32)
    _putenv_s("SKRATCHA_TEST_SLOT8", (dir + "/sine.wav").c_str());
#else
    setenv("SKRATCHA_TEST_SLOT8", (dir + "/sine.wav").c_str(), 1);
#endif
    mpc::desktop::setPluginFolder(dir);

    struct Case { const char* name; int bs, burst; double rate, jitter, spikeEvery, spike; bool noise; double limDeg, limMs; };
    const Case cs[] = {
        {"USB cable, 60/s, block 128", 128, 1, 60, 1, 0, 0, false, 0.7, 40},
        {"good Wi-Fi, 60/s, block 256", 256, 1, 60, 6, 0, 0, true, 0.9, 52},
        {"good Wi-Fi, 120/s, block 128", 128, 1, 120, 6, 0, 0, true, 0.6, 38},
        {"busy Wi-Fi with hiccups, 60/s, block 512", 512, 1, 60, 12, 40, 35, true, 3.0, 110},
        {"host renders 4 blocks at once", 128, 4, 60, 6, 0, 0, true, 0.9, 62},
        {"good Wi-Fi, block 1024", 1024, 1, 60, 6, 0, 0, true, 0.9, 85},
    };
    for (const auto& c : cs)
    {
        Audio au; au.bs = c.bs; au.burst = c.burst; au.p.reset(mpcDesktopCreate());
        au.p->internalSetSampleRate(au.sr); au.p->internalSetBlockSize(c.bs); au.p->internalResume();
        mpc::Plugin* p = au.p.get();
        p->set(find(p, "A Slot"), 7); p->set(find(p, "Slot"), 7); p->set(find(p, "Crossfader"), 0); p->set(find(p, "After Scratch"), 1);
        au.go(); nap(900);
        skrdesk::PhoneServer srv;
        skrdesk::PhoneHooks hk; hk.file = [](const std::string& n, std::string& d) { if (n != "index.html") return false; d = "<html>x</html>"; return true; };
        hk.event = [p](int k, double v, double ns) { p->desktopPhone(k, v, ns); };
        hk.state = [p] { char b[64]; std::snprintf(b, sizeof(b), "%.5f", p->desktopValue(0)); return std::string(b); };
        check(srv.start("424242", 18390, 10, "0000000a", "PC", hk), std::string("== ") + c.name);
        if (&c == cs)
        {
            check(Phone::http(srv.port(), "GET / HTTP/1.1\r\nHost: x\r\n\r\n").find("<html>x") != std::string::npos, "the page is served");
            check(Phone::http(srv.port(), "GET /../x HTTP/1.1\r\n\r\n").find("404") != std::string::npos, "nothing else is");
            check(Phone::http(srv.port(), "GET /ws?k=111111 HTTP/1.1\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n").find("\"code\":0") != std::string::npos, "a wrong code is refused");
            check(Phone::http(srv.port(), "POST / HTTP/1.1\r\n\r\n").find("405") != std::string::npos, "only GET");
        }
        Phone ph; ph.jitter = c.jitter; ph.spikeEvery = c.spikeEvery; ph.spike = c.spike;
        check(ph.open(srv.port(), "424242"), "connected with the code");
        ph.raw("k 23 0"); nap(300); if (p->get(find(p, "A Start/Stop")) > 0.5f) { ph.raw("k 23 0"); nap(900); }
        scratch(ph, au, c.rate, 0.8, c.noise);                               // the first touch: the server learns this phone's rate
        const Res r = scratch(ph, au, c.rate, 3.2, c.noise);
        check(r.errDeg < c.limDeg * relax() && r.delay < c.limMs * std::min(2.0, relax()), "record = finger", "error " + f1(r.errDeg, "%.2f") + " deg rms (peak " + f1(r.peakDeg, "%.1f") + "), delay finger -> audio block " + f1(r.delay) + " ms  [server: " + f1(srv.delayMs()) + " ms, jitter " + f1(srv.jitterMs()) + "]");
        if (&c == cs || &c == cs + 1)
        {
            char b[96]; nap(700);
            check(std::fabs(au.freq(0.2) - 1000) < 25, "finger off: the record runs on", f1(au.freq(0.2)) + " Hz");
            // hold
            std::snprintf(b, sizeof(b), "d %.2f 0", ph.t()); ph.say(b);
            for (int i = 0; i < 100; ++i) { nap(16.7); std::snprintf(b, sizeof(b), "m %.2f 0", ph.t()); ph.say(b); }
            check(au.rms(0.5) < 0.004, "the finger rests: the record stands", f1(au.rms(0.5), "%.4f"));
            // a pad while the finger holds: still held
            ph.say("k 20 7"); for (int i = 0; i < 30; ++i) { nap(16.7); std::snprintf(b, sizeof(b), "m %.2f 0", ph.t()); ph.say(b); }
            check(au.rms(0.2) < 0.004, "a sample key under the resting finger: still held", f1(au.rms(0.2), "%.4f"));
            // constant push = constant pitch
            const double tp = ph.t(); for (int i = 1; i < 60; ++i) { while (ph.t() < tp + i * 16.7) nap(0.3); std::snprintf(b, sizeof(b), "m %.2f %.6f", tp + i * 16.7, i * 0.0167 * 100.0 / 180.0); ph.say(b); }
            check(std::fabs(au.freq(0.4) - 1000) < 6 * relax(), "pushed at 33 1/3: the original pitch", f1(au.freq(0.4)) + " Hz");
            // CUT falls on the same spot of the record as on the phone
            const double tc = ph.t() + 5; double at = 0; const size_t m0 = au.mark(); int k = 60; bool cut = false; double cutTurns = 0;
            for (; k < 90; ++k) { while (ph.t() < tp + k * 16.7) nap(0.3); std::snprintf(b, sizeof(b), "m %.2f %.6f", tp + k * 16.7, k * 0.0167 * 100.0 / 180.0); ph.say(b); if (!cut && ph.t() > tc + 100) { cut = true; const double t = ph.t(); cutTurns = (t - tp) / 1000 * 100.0 / 180.0; std::snprintf(b, sizeof(b), "c %.2f 1", t); ph.say(b); } }
            for (int i = 0; i < 6; ++i) { nap(16.7); std::snprintf(b, sizeof(b), "m %.2f %.6f", ph.t(), 89 * 0.0167 * 100.0 / 180.0); ph.say(b); }
            { std::lock_guard<std::mutex> g(au.m); double r59 = 0; (void)r59; for (size_t i = m0 + 1; i < au.log.size(); ++i) if (au.log[i].rms < 0.6 * au.log[m0].rms) { at = au.log[i].rev; break; } }
            std::snprintf(b, sizeof(b), "c %.2f 0", ph.t()); ph.say(b); nap(30);
            // where was the finger's zero on the record? position = base + turns, base from the end of the push
            const double base = p->desktopValue(0) - (89 * 0.0167 * 100.0 / 180.0);
            const double dms = (at - base - cutTurns) * 1800.0;
            check(at != 0 && std::fabs(dms) < (2.0 + au.bs / 48.0) * relax(), "CUT sits where the finger was", f1(dms, "%+.1f") + " ms");
            ph.close(); nap(500);
            check(std::fabs(au.freq(0.2) - 1000) < 25 && srv.phones() == 0, "connection lost while holding: the record runs on", f1(au.freq(0.2)) + " Hz");
            if (&c == cs) { check(ph.open(srv.port(), "424242"), "the phone comes back"); nap(100); }
        }
        if (&c != cs + 1) { ph.raw(std::string(300, 'x')); ph.raw("m nan nan"); ph.raw("d"); ph.raw("k 999 1"); ph.close(); }
        srv.stop(); au.end();
    }
    std::printf("%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
