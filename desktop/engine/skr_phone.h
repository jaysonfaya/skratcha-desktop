// skr_phone.h - the phone web app's connection: a small web server inside the plug-in (HTTP + WebSocket, one TCP port).
// Plain C++ and sockets, no JUCE, so it is tested on its own (test/phone_test.cpp, Linux and Windows).
//   - answers only addresses of the local network; the WebSocket needs the 6-digit code (it is in the QR code)
//   - every finger sample carries the phone's time; the server maps it to a play time: phone clock + offset + delay.
//     offset = the fastest message of the last seconds, delay = one finger interval + the jitter really measured
//   - a finger whose connection dies is lifted (the record is never stuck)
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace skrdesk {

struct PhoneFile { std::string path, type; const void* data = nullptr; size_t size = 0; };   // e.g. "/", "text/html", ...

struct PhoneHooks
{
    std::function<void(int kind, double value, double playNs)> event;   // PhoneKind, from the connection threads (serialised)
    std::function<std::string()> state;                                 // the live line for the phone (30-60 / s)
    std::function<std::string()> names;                                 // the slow part (record names ...), sent when it changes
};

std::string mainAddress();        // this computer's address in the home network ("" = none)

class PhoneServer
{
public:
    PhoneServer();
    ~PhoneServer();
    bool start(const std::string& code, int firstPort, int ports, const PhoneFile* files, int numFiles, PhoneHooks hooks);
    void stop();
    bool running() const;
    int port() const;
    int phones() const;             // connected right now
    double delayMs() const;         // the delay the last finger got (network + finger interval), 0 = none yet
    double jitterMs() const;
    std::string lastPhone() const;  // address of the phone
private:
    struct Impl;
    std::unique_ptr<Impl> im;
};

} // namespace skrdesk
