// skr_desktop.cpp - the computer side of skr_desktop.h (std::filesystem; Windows: wide-string APIs).
#include "skr_desktop.h"
#include "skr_desktop_shm.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <vector>

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <shlobj.h>
  #include <knownfolders.h>
#else
  #include <fcntl.h>
  #include <sys/mman.h>
  #include <sys/stat.h>
  #include <pthread.h>
  #include <sys/resource.h>
  #include <unistd.h>
  #if defined(__linux__)
    #include <sys/syscall.h>
  #endif
#endif

namespace fs = std::filesystem;

namespace skrdesk {

namespace {
#if defined(_WIN32)
std::wstring wide(const std::string& s)
{
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
std::string narrow(const std::wstring& w)
{
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
fs::path P(const std::string& u8) { return fs::path(wide(u8)); }
std::string U(const fs::path& p) { return slashes(narrow(p.wstring())); }
#else
fs::path P(const std::string& u8) { return fs::path(u8); }
std::string U(const fs::path& p) { return p.string(); }
#endif
std::atomic<MidiPortsFactory> gFactory{nullptr};
std::atomic<LogSink> gLog{nullptr};
std::atomic<TakePortFactory> gTake{nullptr};
} // namespace

FILE* u8fopen(const char* path, const char* mode)
{
    if (path == nullptr || mode == nullptr) return nullptr;
#if defined(_WIN32)
    FILE* f = nullptr;
    if (_wfopen_s(&f, wide(path).c_str(), wide(mode).c_str()) != 0) return nullptr;
    return f;
#else
    return std::fopen(path, mode);
#endif
}

bool isDir(const std::string& path)
{
    if (path.empty()) return false;
    std::error_code ec;
#if defined(_WIN32)
    if (path.size() == 2 && path[1] == ':') return fs::is_directory(P(path + "/"), ec);   // "C:" -> "C:/"
#endif
    return fs::is_directory(P(path), ec);
}

bool exists(const std::string& path)
{
    std::error_code ec;
    return !path.empty() && fs::exists(P(path), ec);
}

bool makeDirs(const std::string& path)
{
    if (path.empty()) return false;
    std::error_code ec;
    fs::create_directories(P(path), ec);
    return isDir(path);
}

std::vector<DirItem> listDir(const std::string& path)
{
    std::vector<DirItem> out;
    std::error_code ec;
    std::string p = path;
#if defined(_WIN32)
    if (p.size() == 2 && p[1] == ':') p += "/";
#endif
    fs::directory_iterator it(P(p), fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec))
    {
        DirItem d;
        d.name = U(it->path().filename());
        if (d.name.empty() || d.name == "." || d.name == "..") continue;
        std::error_code e2;
        d.dir = it->is_directory(e2);
#if defined(_WIN32)
        // hidden / system folders (AppData, $Recycle.Bin, System Volume Information ...) are noise
        const DWORD a = GetFileAttributesW(it->path().wstring().c_str());
        if (a != INVALID_FILE_ATTRIBUTES && (a & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) continue;
#endif
        out.push_back(std::move(d));
    }
    return out;
}

std::string homeFolder()
{
#if defined(_WIN32)
    PWSTR w = nullptr;
    std::string r;
    if (SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &w) == S_OK && w != nullptr) r = U(fs::path(w));
    if (w != nullptr) CoTaskMemFree(w);
    return r;
#else
    const char* h = std::getenv("HOME");
    return h != nullptr ? std::string(h) : std::string();
#endif
}

std::string documentsFolder()
{
#if defined(_WIN32)
    PWSTR w = nullptr;
    std::string r;
    if (SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &w) == S_OK && w != nullptr) r = U(fs::path(w));
    if (w != nullptr) CoTaskMemFree(w);
    if (r.empty()) r = homeFolder() + "/Documents";
    return r;
#else
    const std::string h = homeFolder();
    if (h.empty()) return h;
    if (isDir(h + "/Documents")) return h + "/Documents";
    return h + "/Documents";   // made on first use
#endif
}

#if defined(_WIN32)
static std::string knownFolder(REFKNOWNFOLDERID id)
{
    PWSTR w = nullptr;
    std::string r;
    if (SHGetKnownFolderPath(id, 0, nullptr, &w) == S_OK && w != nullptr) r = U(fs::path(w));
    if (w != nullptr) CoTaskMemFree(w);
    return r;
}
#endif

std::vector<std::pair<std::string, std::string>> browserRoots()
{
    std::vector<std::pair<std::string, std::string>> r;
    auto add = [&](const std::string& label, const std::string& path) {
        if (path.empty() || !isDir(path)) return;
        for (auto& e : r) if (e.second == path) return;
        r.push_back({label, path});
    };
#if defined(_WIN32)
    add("DOKUMENTE", knownFolder(FOLDERID_Documents));
    add("MUSIK", knownFolder(FOLDERID_Music));
    add("SCHREIBTISCH", knownFolder(FOLDERID_Desktop));
    add("DOWNLOADS", knownFolder(FOLDERID_Downloads));
    const DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i)
    {
        if (!(mask & (1u << i))) continue;
        const char root[4] = {(char)('A' + i), ':', '\\', 0};
        const UINT t = GetDriveTypeA(root);
        if (t == DRIVE_NO_ROOT_DIR || t == DRIVE_UNKNOWN) continue;
        const std::string drv = std::string(1, (char)('A' + i)) + ":";
        add("LAUFWERK " + drv, drv);
    }
#else
    const std::string h = homeFolder();
  #if defined(__APPLE__)
    add("MUSIK", h + "/Music");
    add("DOKUMENTE", h + "/Documents");
    add("SCHREIBTISCH", h + "/Desktop");
    add("DOWNLOADS", h + "/Downloads");
    for (const DirItem& d : listDir("/Volumes")) if (d.dir) add("LAUFWERK " + d.name, "/Volumes/" + d.name);
  #else
    add("HOME", h);
    add("MUSIK", h + "/Music");
    add("DOKUMENTE", h + "/Documents");
    add("DOWNLOADS", h + "/Downloads");
    for (const char* base : {"/media", "/mnt", "/run/media"})
        for (const DirItem& d : listDir(base))
        {
            if (!d.dir) continue;
            const std::string p = std::string(base) + "/" + d.name;
            if (std::strcmp(base, "/media") == 0 || std::strcmp(base, "/run/media") == 0)
            {
                bool sub = false;   // /media/<user>/<drive>
                for (const DirItem& e : listDir(p)) if (e.dir) { add("LAUFWERK " + e.name, p + "/" + e.name); sub = true; }
                if (sub) continue;
            }
            add("LAUFWERK " + d.name, p);
        }
  #endif
#endif
    return r;
}

void lowerThreadPriority()
{
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 4);
#elif defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#endif
}

uint64_t steadyNs()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---- shared memory -----------------------------------------------------------------------------------------
#if defined(_WIN32)
// The handle stays open while the view is mapped: Windows removes the NAME of a mapping when its last handle closes
// (even if views remain), and then the other plug-in could not open it.
static std::mutex gShmMutex;
static std::vector<std::pair<void*, HANDLE>> gShmHandles;
void* shmMap(int channel, size_t size, bool create)
{
    const std::wstring name = L"Local\\skratcha_desk_" + std::to_wstring(channel);
    HANDLE h = nullptr;
    if (create)
        h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, (DWORD)((uint64_t)size >> 32), (DWORD)(size & 0xffffffffu), name.c_str());
    else
        h = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
    if (h == nullptr) return nullptr;
    void* p = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, size);
    if (p == nullptr) { CloseHandle(h); return nullptr; }
    std::lock_guard<std::mutex> lk(gShmMutex);
    gShmHandles.push_back({p, h});
    return p;
}
void shmUnmap(void* p, size_t)
{
    if (p == nullptr) return;
    UnmapViewOfFile(p);
    std::lock_guard<std::mutex> lk(gShmMutex);
    for (size_t i = 0; i < gShmHandles.size(); ++i)
        if (gShmHandles[i].first == p) { CloseHandle(gShmHandles[i].second); gShmHandles.erase(gShmHandles.begin() + (long)i); break; }
}
void shmRemove(int) {}
#else
static std::string shmName(int channel) { return "/skratcha_desk_" + std::to_string(channel); }
void* shmMap(int channel, size_t size, bool create)
{
    int fd = shm_open(shmName(channel).c_str(), O_RDWR | (create ? O_CREAT : 0), 0666);
    if (fd < 0) return nullptr;
    struct stat st;
    if (fstat(fd, &st) != 0) { ::close(fd); return nullptr; }
    if ((size_t)st.st_size < size)
    {
        if (!create || ftruncate(fd, (off_t)size) != 0) { ::close(fd); return nullptr; }
    }
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close(fd);
    return p == MAP_FAILED ? nullptr : p;
}
void shmUnmap(void* p, size_t size) { if (p != nullptr) munmap(p, size); }
void shmRemove(int channel) { shm_unlink(shmName(channel).c_str()); }
#endif

void setMidiPortsFactory(MidiPortsFactory f) { gFactory.store(f); }
MidiPorts* createMidiPorts() { MidiPortsFactory f = gFactory.load(); return f != nullptr ? f() : nullptr; }

void setTakePortFactory(TakePortFactory f) { gTake.store(f); }
TakePort* createTakePort() { TakePortFactory f = gTake.load(); return f != nullptr ? f() : nullptr; }

void setLogSink(LogSink s) { gLog.store(s); }
void logLine(const char* line)
{
    if (LogSink s = gLog.load()) s(line);
    else std::fprintf(stderr, "[SKRATCHA] %s\n", line);
}

} // namespace skrdesk
