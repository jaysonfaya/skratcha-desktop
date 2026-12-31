// phone_demo.cpp - SKRATCHA's engine and the phone web app without a DAW: for trying the page in a browser and for
// test/phone_page_test.py.   phone_demo <work dir> <seconds> <log.csv>      (code 424242; plays silently, in real time)
#include "skr_desktop.h"
#include "skr_phone_link.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <thread>
int main(int argc, char** argv)
{
    if (argc < 4) return 2;
    mpc::desktop::setPluginFolder(argv[1]);
    std::unique_ptr<mpc::Plugin> p(mpcDesktopCreate());
    const int bs = 128; const double sr = 48000;
    p->internalSetSampleRate(sr); p->internalSetBlockSize(bs); p->internalResume();
    skrdesk::PhoneLink link(*p);
    if (!link.start("424242", argc > 4 ? argv[4] : "00000001", argc > 5 ? argv[5] : "PC")) return 3;
    if (FILE* nf = std::fopen((std::string(argv[1]) + "/names.txt").c_str(), "w")) { for (int i = 0; i < p->numParams(); ++i) std::fprintf(nf, "%s\n", p->param(i).name.c_str()); std::fclose(nf); }
    std::printf("http://127.0.0.1:%d/?k=424242\n", link.srv.port()); std::fflush(stdout);
    FILE* log = std::fopen(argv[3], "w"); std::vector<float> L(bs), R(bs); float* o[2] = {L.data(), R.data()};
    const auto t0 = std::chrono::steady_clock::now(); const double secs = std::atof(argv[2]);
    for (long long n = 0; n < (long long)(secs * sr); n += bs)
    {
        const double at = (double)skrdesk::steadyNs() / 1e6; p->internalProcess(nullptr, o, bs);
        double e = 0; for (float v : L) e += v * v;
        std::fprintf(log, "%.3f,%.6f,%.6f,%.5f,%.3f\n", at, p->desktopValue(0), p->desktopValue(1), std::sqrt(e / bs), link.srv.delayMs());
        std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)((n + bs) / sr * 1e6)));
    }
    std::fclose(log); link.srv.stop();
    return 0;
}
