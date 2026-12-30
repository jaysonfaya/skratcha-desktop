// skr_desktop.h - what the MPC engine needs from the computer, for SKR_DESKTOP builds (Windows, macOS, Linux).
// Paths are UTF-8 with '/' everywhere; on Windows the functions convert to wide strings, so folders with
// umlauts work. No <windows.h> in here (it would break the engine's std::min/max): see skr_desktop.cpp.
#pragma once

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace skrdesk {

inline std::string slashes(std::string s) { for (char& c : s) if (c == '\\') c = '/'; return s; }

// files and folders
FILE* u8fopen(const char* utf8Path, const char* mode);
bool isDir(const std::string& path);
bool exists(const std::string& path);
bool makeDirs(const std::string& path);                 // like mkdir -p; true if it exists afterwards
struct DirItem { std::string name; bool dir = false; };
std::vector<DirItem> listDir(const std::string& path);  // without "." / ".."; empty if it cannot be read
std::string documentsFolder();                          // Windows: Documents (known folder), mac/Linux: ~/Documents
std::string homeFolder();

// the browser's start list for this computer: {label, path} (drives, Documents, Music, Desktop, Downloads, /Volumes)
std::vector<std::pair<std::string, std::string>> browserRoots();

// a thread a little below normal priority (scanner, loader)
void lowerThreadPriority();

uint64_t steadyNs();

// ---- MIDI ports for the SC6000M (the shell implements them with juce::MidiInput / juce::MidiOutput) ----------
// Everything here is called from SKRATCHA's controller thread, never from the audio thread.
struct MidiPorts
{
    virtual ~MidiPorts() = default;
    // open the first input+output whose name contains `want` (case-insensitive); keep them open
    virtual bool open(const std::string& want, std::string& log) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual bool present(const std::string& want) = 0;      // still plugged in?
    virtual bool canSend() const = 0;
    virtual bool send(uint8_t a, uint8_t b, uint8_t c) = 0;
    // wait up to ms for input; then hand every message received so far to fn (bytes + arrival time, steadyNs)
    virtual int read(int waitMs, const std::function<void(uint8_t, uint8_t, uint8_t, uint64_t)>& fn) = 0;
    virtual std::string name() const = 0;
};

// The recording output: a MIDI port whose name contains `name` (Windows: made with loopMIDI), or an own virtual port
// (macOS, Linux). Called from one background thread.
struct TakePort
{
    virtual ~TakePort() = default;
    virtual bool open(const char* name) = 0;
    virtual void close() = 0;
    virtual bool send(const uint8_t* b) = 0;
    virtual const char* name() const { return ""; }
};
using TakePortFactory = TakePort* (*)();
void setTakePortFactory(TakePortFactory f);
TakePort* createTakePort();

// The shell registers a factory once (process wide); tests register an emulated SC6000M.
using MidiPortsFactory = MidiPorts* (*)();
void setMidiPortsFactory(MidiPortsFactory f);
MidiPorts* createMidiPorts();                             // nullptr if no factory

// log line (desktop: Documents/JJ DA PLUG/SKRATCHA/log.txt, written by the shell)
using LogSink = void (*)(const char* line);
void setLogSink(LogSink s);
void logLine(const char* line);

} // namespace skrdesk
