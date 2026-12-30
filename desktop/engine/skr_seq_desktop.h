// skr_seq_desktop.h - SKR_DESKTOP replacement for skr_seq.h (the MPC's ALSA sequencer client).
// Same interface (skrseq::Client), so SKRATCHA's controller thread, MOTOR SUCHEN and BEFEHLE SUCHEN run
// unchanged. Underneath: skrdesk::MidiPorts, which the shell implements with juce::MidiInput/MidiOutput
// straight to the SC6000M (independent of the DAW's MIDI routing). Every message keeps its arrival time
// (stampNs), so the platter frames land sample-accurately in the audio.
#pragma once

#include "skr_desktop.h"

#include <cstdint>
#include <memory>
#include <string>

namespace skrseq {

struct Client
{
    int fd = -1;                         // >= 0 while the ports are open (the MPC code tests fd >= 0)
    bool haveDev = false, listening = false;
    std::string log;
    int waitMs = 0;                      // the next readMidi() may wait this long for input (then 0 again)
    uint64_t stampNs = 0;                // arrival time of the message readMidi() is handing over
    std::unique_ptr<skrdesk::MidiPorts> ports;

    ~Client() { close(); }

    void close()
    {
        if (ports) ports->close();
        ports.reset();
        fd = -1; haveDev = listening = false;
    }

    bool open(const char* want)
    {
        close();
        ports.reset(skrdesk::createMidiPorts());
        if (!ports) { log += "keine MIDI-Anbindung (Host ohne MIDI-Geraete)\n"; return false; }
        fd = 1;
        return findDevice(want);
    }

    bool findDevice(const char* want, bool verbose = false)
    {
        (void)verbose;
        if (!ports) return false;
        if (ports->isOpen())
        {
            haveDev = listening = ports->present(want);
            if (!haveDev) ports->close();
            return haveDev;
        }
        haveDev = listening = ports->open(want, log);
        if (haveDev) log += "SC6000M: " + ports->name() + "\n";
        return haveDev;
    }

    bool send3(uint8_t a, uint8_t b, uint8_t c)
    {
        if (!ports || !haveDev || !ports->canSend()) return false;
        return ports->send(a, b, c);
    }
    bool note(int ch, int n, int vel) { return send3((uint8_t)(0x90 | (ch & 15)), (uint8_t)(n & 127), (uint8_t)(vel & 127)); }
    bool cc(int ch, int num, int val) { return send3((uint8_t)(0xB0 | (ch & 15)), (uint8_t)(num & 127), (uint8_t)(val & 127)); }

    template <class F> int readMidi(F&& fn)
    {
        if (!ports || !listening) return 0;
        const int w = waitMs; waitMs = 0;
        return ports->read(w, [&](uint8_t a, uint8_t b, uint8_t c, uint64_t t) { stampNs = t; fn(a, b, c); });
    }

    // signed platter movement (CC 55 high, CC 54 low, 14 bit two's complement) received since the last call
    int drainSigned()
    {
        int sum = 0, msb = 0;
        readMidi([&](uint8_t a, uint8_t d1, uint8_t d2) {
            if ((a & 0xF0) != 0xB0 || (a & 15) != 0) return;
            if (d1 == 55) msb = d2;
            else if (d1 == 54) { int v = msb * 128 + d2; if (v >= 8192) v -= 16384; sum += v; }
        });
        return sum;
    }

    // platter frames (controller 54/55) received since the last call
    int drainPlatter()
    {
        int frames = 0;
        readMidi([&](uint8_t a, uint8_t d1, uint8_t) { if ((a & 0xF0) == 0xB0 && (d1 == 54 || d1 == 55)) ++frames; });
        return frames;
    }
};

struct Out                                   // the recording output (skr_seq.h: Out)
{
    std::unique_ptr<skrdesk::TakePort> p;
    bool open(const char* name) { if (!p) p.reset(skrdesk::createTakePort()); return p && p->open(name); }
    void close() { if (p) p->close(); }
    bool send(const uint8_t* b) { return p && p->send(b); }
    int listeners() { return -1; }                        // not known here
    const char* name() const { return p ? p->name() : ""; }
};

} // namespace skrseq
