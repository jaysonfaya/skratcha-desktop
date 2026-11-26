// mpc_resources.h (DESKTOP) - same API as the MPC Plugin SDK's framework/mpc_resources.h (MIT), but the folders
// are the desktop ones:
//
//   mpc::pluginFolder()    Documents/JJ DA PLUG/<Plugin>      (recordings, logs, My Samples, Presets)
//   mpc::contentFolder()   pluginFolder() + "/Content"        (the shell unpacks the built-in samples here)
//   mpc::contentPath("Samples")
//
// The shell calls mpc::desktop::setPluginFolder() before it creates the plugin. Without that (tests) the
// environment variable MPC_PLUGIN_FOLDER is used, else Documents/JJ DA PLUG/SKRATCHA.
// Paths are UTF-8 with '/' on every system.

#ifndef MPC_RESOURCES_H
#define MPC_RESOURCES_H

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include "skr_desktop.h"

namespace mpc {
namespace desktop {

inline std::mutex& folderMutex() { static std::mutex m; return m; }
inline std::string& folderStore() { static std::string s; return s; }

inline void setPluginFolder(const std::string& utf8Path)
{
    std::lock_guard<std::mutex> lk(folderMutex());
    std::string p = skrdesk::slashes(utf8Path);
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    folderStore() = p;
}

inline std::string defaultFolder()
{
    if (const char* env = std::getenv("MPC_PLUGIN_FOLDER")) if (*env) return skrdesk::slashes(env);
    const std::string docs = skrdesk::documentsFolder();
    return docs.empty() ? std::string() : docs + "/JJ DA PLUG/SKRATCHA";
}

} // namespace desktop

inline std::string pluginFolder()
{
    std::lock_guard<std::mutex> lk(desktop::folderMutex());
    if (desktop::folderStore().empty()) desktop::folderStore() = desktop::defaultFolder();
    return desktop::folderStore();
}

inline std::string contentFolder()
{
    const std::string f = pluginFolder();
    return f.empty() ? f : f + "/Content";
}

inline std::string contentPath(const std::string& relative)
{
    std::string r = skrdesk::slashes(relative);
    while (!r.empty() && r[0] == '/') r.erase(0, 1);
    return contentFolder() + "/" + r;
}

inline bool readFile(const std::string& path, std::vector<uint8_t>& out)
{
    out.clear();
    FILE* f = skrdesk::u8fopen(path.c_str(), "rb");
    if (f == nullptr) return false;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + n);
    std::fclose(f);
    return true;
}

inline bool readTextFile(const std::string& path, std::string& out)
{
    std::vector<uint8_t> b;
    if (!readFile(path, b)) return false;
    out.assign(b.begin(), b.end());
    return true;
}

} // namespace mpc

#endif // MPC_RESOURCES_H
