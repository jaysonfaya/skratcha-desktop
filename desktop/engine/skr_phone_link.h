// skr_phone_link.h - connects the phone web app (skr_phone.h) with one SKRATCHA engine
#pragma once
#include "mpc_plugin.h"
#include "skr_phone.h"
#include "skr_phone_page.h"
#include <cstdio>

namespace skrdesk {

class PhoneLink
{
public:
    explicit PhoneLink(mpc::Plugin& e) : eng(e)
    {
        auto f = [&](const char* n) { for (int i = 0; i < e.numParams(); ++i) if (e.param(i).name == n) return i; return 0; };
        play[0] = f("A Start/Stop"); play[1] = f("B Start/Stop"); rev[0] = f("A Reverse"); rev[1] = f("B Reverse"); slot[0] = f("A Slot"); slot[1] = f("B Slot");
        spd[0] = f("A Speed"); spd[1] = f("B Speed"); deck = f("Deck"); fader = f("Crossfader"); slip = f("Slip"); cut = f("Pad Cut"); lang = f("Language"); style[0] = f("A Style"); style[1] = f("B Style");
    }
    ~PhoneLink() { srv.stop(); }
    bool start(const std::string& code)
    {
        PhoneHooks h;
        h.event = [this](int k, double v, double ns) { eng.desktopPhone(k, v, ns); };
        h.state = [this] {
            const int d = eng.getInt(deck) ? 1 : 0; char b[160];
            std::snprintf(b, sizeof(b), "%d %.5f %.5f %d %d %.4f %d %d %d %d %d %d %d", d, eng.desktopValue(0), eng.desktopValue(1), eng.getBool(play[0]) ? 1 : 0, eng.getBool(play[1]) ? 1 : 0,
                          (double)eng.get(fader) * 0.01, eng.getBool(rev[d]) ? 1 : 0, eng.getBool(slip) ? 1 : 0, eng.getInt(slot[0]), eng.getInt(slot[1]), eng.getBool(cut) ? 1 : 0, eng.getInt(spd[d]), eng.getInt(style[d]));
            return std::string(b);
        };
        h.names = [this] {
            std::string j = "{\"n\":[";
            for (int i = 0; i < 16; ++i)
            {
                j += i ? ",\"" : "\"";
                for (char c : eng.desktopText(i)) { if (c == '"' || c == '\\') j += '\\'; if ((unsigned char)c >= 32) j += c; }
                j += '"';
            }
            return j + "],\"l\":" + std::to_string(eng.getInt(lang)) + "}";
        };
        return srv.start(code, 8390, 10, kPhoneFiles, kPhoneFileCount, h);
    }
    PhoneServer srv;
private:
    mpc::Plugin& eng;
    int style[2], play[2], rev[2], slot[2], spd[2], deck, fader, slip, cut, lang;
};

} // namespace skrdesk
