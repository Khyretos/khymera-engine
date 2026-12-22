// The public khy::platform backend (khy/Platform.h): Windows, macOS,
// Linux, and the parts of Android and iOS that follow the POSIX branch.
// A console backend replaces this whole folder; see backend.cmake.
#include "khy/Platform.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "khy/Log.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <io.h> // _dup2, _fileno
#include <malloc.h>
#include <psapi.h>
#ifndef RRF_SUBKEY_WOW6464KEY // winreg.h only defines it for _WIN32_WINNT >= 0x0A00 (MSYS2 defaults lower)
#define RRF_SUBKEY_WOW6464KEY 0x00010000
#endif
#else
#include <sched.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <stdlib.h> // arc4random_buf
#elif defined(__EMSCRIPTEN__)
#include <sys/random.h> // getentropy: the browser's crypto.getRandomValues
#elif defined(__linux__)
#if defined(__ANDROID__)
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <jni.h>
#include <filesystem>
#include <sstream>
#include <vector>
#endif
#include <cerrno>
#include <cstring>
#include <sched.h>
#include <sys/random.h>
#endif

namespace khy::platform {

namespace {

#if defined(_WIN32) || defined(__linux__) // machineId() and firstLine() only
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\0')) s.pop_back();
    return s;
}
#endif

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v && *v ? std::string(v) : std::string();
}

#if !defined(__APPLE__) // macOS's secureRandom (arc4random_buf) cannot fail
void fail(std::string* error, const std::string& what) {
    if (error) *error = what;
}
#endif

#if defined(__linux__)
std::string firstLine(const char* path) {
    std::ifstream f(path);
    std::string s;
    if (f && std::getline(f, s)) return trim(s);
    return {};
}
#endif

#if defined(__APPLE__)
std::string hex(const unsigned char* data, size_t size) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(size * 2);
    for (size_t i = 0; i < size; ++i) {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 15];
    }
    return out;
}
#endif

} // namespace

const char* backendName() { return "desktop"; }

std::string machineId() {
#if defined(_WIN32)
    char buf[128] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", "MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf,
                     &size) == ERROR_SUCCESS)
        return trim(buf);
    return {};
#elif defined(__APPLE__)
    uuid_t id{};
    const timespec wait{ 1, 0 };
    if (gethostuuid(id, &wait) != 0) return {};
    return hex(reinterpret_cast<const unsigned char*>(id), sizeof(id));
#elif defined(__linux__)
    for (const char* path : { "/etc/machine-id", "/var/lib/dbus/machine-id" }) {
        if (std::string s = firstLine(path); !s.empty()) return s;
    }
    return {};
#else
    return {};
#endif
}

bool secureRandom(uint8_t* out, size_t size, std::string* error) {
#if defined(_WIN32)
    if (BCryptGenRandom(nullptr, out, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        fail(error, "BCryptGenRandom failed");
        return false;
    }
    return true;
#elif defined(__APPLE__)
    (void)error;
    arc4random_buf(out, size);
    return true;
#elif defined(__EMSCRIPTEN__)
    // The browser's crypto.getRandomValues, 256 bytes at most per call.
    for (size_t got = 0; got < size; got += 256) {
        if (getentropy(out + got, std::min<size_t>(256, size - got)) != 0) {
            fail(error, "the browser gave no secure random numbers");
            return false;
        }
    }
    return true;
#elif defined(__linux__)
    size_t got = 0;
    while (got < size) {
        const ssize_t n = getrandom(out + got, size - got, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            fail(error, std::string("getrandom failed: ") + std::strerror(errno));
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
#else
    (void)out;
    (void)size;
    fail(error, "no secure random source on this platform");
    return false;
#endif
}

unsigned usableCpuCount() {
    unsigned n = std::thread::hardware_concurrency();
#if defined(__linux__)
    // hardware_concurrency() counts every core in the machine, ignoring
    // CPU affinity (taskset, container limits, the min-spec emulation in
    // docs/PERFORMANCE_NOTES.md).
    cpu_set_t affinity;
    if (sched_getaffinity(0, sizeof(affinity), &affinity) == 0) n = static_cast<unsigned>(CPU_COUNT(&affinity));
#endif
#ifdef __EMSCRIPTEN__
    // In a browser each thread is a Web Worker from a pool made with the page
    // (build-setup/cmake/web.cmake sizes it from KHY_WEB_CORES). A thread asked for when
    // the pool is empty only starts once the main thread hands control back
    // to the browser, so a main thread that waits for it never does: the page
    // hangs. Every thread count in the engine comes from here, capped.
    n = std::min(n, static_cast<unsigned>(KHY_WEB_CORES));
#endif
    return std::max(1u, n);
}

double peakResidentMemoryMb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return static_cast<double>(pmc.PeakWorkingSetSize) / (1024.0 * 1024.0);
    return 0.0;
#else
    struct rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0.0;
#if defined(__APPLE__)
    return static_cast<double>(usage.ru_maxrss) / (1024.0 * 1024.0); // bytes on macOS
#else
    return static_cast<double>(usage.ru_maxrss) / 1024.0;            // kilobytes on Linux
#endif
#endif
}

double residentMemoryMb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    return 0.0;
#elif defined(__linux__)
    // statm: size resident shared ... in pages.
    std::ifstream in("/proc/self/statm");
    unsigned long long size = 0, resident = 0;
    if (!(in >> size >> resident)) return 0.0;
    return static_cast<double>(resident) * static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
#else
    return 0.0;
#endif
}

bool windowHasArea([[maybe_unused]] void* nativeWindow) {
#if defined(_WIN32)
    RECT area{};
    if (nativeWindow && GetClientRect(static_cast<HWND>(nativeWindow), &area)) return area.right > 0 && area.bottom > 0;
#endif
    return true;
}

std::string osVersion() {
#if defined(_WIN32)
    // GetVersionEx reports what the manifest claims to support, not the
    // real version; RtlGetVersion doesn't.
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        auto fn = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")));
        RTL_OSVERSIONINFOW v{};
        v.dwOSVersionInfoSize = sizeof(v);
        if (fn && fn(&v) == 0) {
            // Windows 11 still says 10.0; its builds start at 22000.
            const char* name = v.dwMajorVersion == 10 && v.dwBuildNumber >= 22000 ? "Windows 11" : "Windows";
            return std::string(name) + " " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." +
                   std::to_string(v.dwBuildNumber);
        }
    }
    return "Windows";
#else
    std::string pretty;
#if defined(__linux__)
    std::ifstream in("/etc/os-release");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("PRETTY_NAME=", 0) != 0) continue;
        pretty = line.substr(12);
        if (pretty.size() >= 2 && pretty.front() == '"' && pretty.back() == '"') pretty = pretty.substr(1, pretty.size() - 2);
    }
#endif
    struct utsname u{};
    std::string kernel = uname(&u) == 0 ? std::string(u.sysname) + " " + u.release : SDL_GetPlatform();
#if defined(__ANDROID__)
    return "Android API " + std::to_string(SDL_GetAndroidSDKVersion()) + " (" + kernel + ")";
#else
    return pretty.empty() ? kernel : pretty + " (" + kernel + ")";
#endif
#endif
}

std::string hostName() {
#if defined(_WIN32)
    if (std::string n = env("COMPUTERNAME"); !n.empty()) return n;
#else
    char buf[256] = {};
    if (gethostname(buf, sizeof(buf) - 1) == 0 && buf[0]) return buf;
#endif
    return "unknown-host";
}

std::string userCacheDir() {
#if defined(__ANDROID__)
    // No HOME or XDG on Android: the app's cache folder, which the OS may
    // clear when space runs low (fine: everything cached here is rebuilt).
    if (const char* dir = SDL_GetAndroidCachePath()) return dir;
#endif
#if defined(_WIN32)
    if (std::string v = env("LOCALAPPDATA"); !v.empty()) return v;
#endif
    if (std::string v = env("XDG_CACHE_HOME"); !v.empty()) return v;
    if (std::string v = env("HOME"); !v.empty()) return v + "/.cache";
    return {};
}

void* alignedAlloc(size_t size, size_t alignment) {
    // std::aligned_alloc wants the size to be a multiple of the alignment.
    const size_t rounded = ((size + alignment - 1) / alignment) * alignment;
#if defined(_WIN32)
    return _aligned_malloc(rounded, alignment); // no std::aligned_alloc in the Windows C runtime
#else
    return std::aligned_alloc(alignment, rounded);
#endif
}

void alignedFree(void* ptr) {
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

#if defined(__ANDROID__)
namespace {

// The APK's assets/ folder, through the activity's AssetManager. SDL's own
// file functions look in private storage first, which would read the old
// unpacked copy of a file instead of the new one in an updated APK.
class ApkAssets {
public:
    ApkAssets() {
        m_env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!m_env || !activity) return;
        jclass cls = m_env->GetObjectClass(activity);
        jmethodID getAssets = m_env->GetMethodID(cls, "getAssets", "()Landroid/content/res/AssetManager;");
        jobject assets = getAssets ? m_env->CallObjectMethod(activity, getAssets) : nullptr;
        if (assets) {
            m_assets = m_env->NewGlobalRef(assets); // the manager lives only as long as this reference
            m_manager = AAssetManager_fromJava(m_env, m_assets);
            m_env->DeleteLocalRef(assets);
        }
        m_env->DeleteLocalRef(cls);
        m_env->DeleteLocalRef(activity);
    }
    ~ApkAssets() {
        if (m_assets) m_env->DeleteGlobalRef(m_assets);
    }
    ApkAssets(const ApkAssets&) = delete;
    ApkAssets& operator=(const ApkAssets&) = delete;

    bool ok() const { return m_manager != nullptr; }

    bool read(const std::string& name, std::string& out) const {
        AAsset* a = AAssetManager_open(m_manager, name.c_str(), AASSET_MODE_STREAMING);
        if (!a) return false;
        out.resize(static_cast<size_t>(AAsset_getLength64(a)));
        size_t done = 0;
        while (done < out.size()) {
            const int n = AAsset_read(a, out.data() + done, out.size() - done);
            if (n <= 0) break;
            done += static_cast<size_t>(n);
        }
        AAsset_close(a);
        return done == out.size();
    }

private:
    JNIEnv* m_env = nullptr;
    jobject m_assets = nullptr;
    AAssetManager* m_manager = nullptr;
};

// "khy_bundle.txt" in the APK lists every bundled file, one "size path"
// per line after a first "bundle <build id>" line (build-setup/android/build_apk.py
// writes it). Once unpacked, the list is kept as "khy_bundle.unpacked":
// the same text means this build is already in place.
std::vector<std::string> bundlePaths(const std::string& manifest) {
    std::vector<std::string> paths;
    std::istringstream in(manifest);
    std::string line;
    std::getline(in, line); // "bundle <build id>"
    while (std::getline(in, line)) {
        const size_t space = line.find(' ');
        if (space != std::string::npos && space + 1 < line.size()) paths.push_back(line.substr(space + 1));
    }
    return paths;
}

} // namespace
#endif

void captureConsoleOutput() {
#if defined(_WIN32)
    // Windows games and demos are built as GUI programs (one window, no console), so there is nowhere for the log to go:
    // by default it goes to logs/<program>-<date>.log next to the program. With --console on the command line,
    // KHY_CONSOLE=1, or a file called console in runtime/ (the export's "Show debug console"), a console window is
    // used instead: the one the program was started from, else a new one. When the program already has somewhere to
    // write (started from a terminal with a redirect, a pipe, a console build) nothing changes.
    static std::once_flag once;
    std::call_once(once, [] {
        namespace fs = std::filesystem;
        const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (out && out != INVALID_HANDLE_VALUE) return;
        std::wstring command = GetCommandLineW();
        command.push_back(L' ');
        bool wantConsole = command.find(L" --console ") != std::wstring::npos;
        if (const char* e = SDL_getenv("KHY_CONSOLE"); e && *e && std::string(e) != "0") wantConsole = true;
        wchar_t exe[4096] = {};
        const DWORD n = GetModuleFileNameW(nullptr, exe, DWORD(sizeof exe / sizeof *exe));
        const fs::path dir = n ? fs::path(std::wstring(exe, n)).parent_path() : fs::path();
        std::error_code ec;
        if (!wantConsole && !dir.empty()) wantConsole = fs::exists(dir / "runtime" / "console", ec);
        FILE* f = nullptr;
        if (wantConsole) {
            if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
            freopen_s(&f, "CONOUT$", "w", stdout);
            freopen_s(&f, "CONOUT$", "w", stderr);
            freopen_s(&f, "CONIN$", "r", stdin);
            return;
        }
        if (dir.empty()) return;
        const fs::path logs = dir / "logs";
        fs::create_directories(logs, ec);
        if (ec) return;
        // The newest ten logs stay; the name sorts by time.
        std::vector<fs::path> old;
        for (const fs::directory_entry& e : fs::directory_iterator(logs, ec))
            if (e.path().extension() == ".log") old.push_back(e.path());
        std::sort(old.begin(), old.end());
        for (size_t i = 0; old.size() > 9 && i + 9 < old.size(); ++i) fs::remove(old[i], ec);
        const std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &t);
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
        const fs::path file = logs / (fs::path(std::wstring(exe, n)).stem().string() + "-" + stamp + ".log");
        if (freopen_s(&f, file.string().c_str(), "ab", stdout) != 0 || !f) return;
        _dup2(_fileno(stdout), _fileno(stderr));
        setvbuf(stdout, nullptr, _IOLBF, 4096);
        setvbuf(stderr, nullptr, _IONBF, 0);
        // A GUI program starts with no standard handles at all: the log library writes to the Win32 handle, not to the
        // C stream, so the file becomes that handle too.
        SetStdHandle(STD_OUTPUT_HANDLE, reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stdout))));
        SetStdHandle(STD_ERROR_HANDLE, reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stderr))));
    });
#elif defined(__ANDROID__)
    static std::once_flag once;
    std::call_once(once, [] {
        int fds[2];
        if (pipe(fds) != 0) return;
        setvbuf(stdout, nullptr, _IOLBF, 0);
        setvbuf(stderr, nullptr, _IONBF, 0);
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[1]);
        std::FILE* file = nullptr;
        if (const char* path = SDL_getenv("KHY_LOG_FILE"); path && *path) file = std::fopen(path, "ab");
        std::thread([fd = fds[0], file] {
            char buf[1024];
            std::string line;
            ssize_t n;
            while ((n = read(fd, buf, sizeof(buf))) > 0) {
                for (ssize_t i = 0; i < n; ++i) {
                    if (buf[i] != '\n') {
                        line += buf[i];
                        continue;
                    }
                    // The engine's lines carry their level: "...][warning]: ".
                    int priority = ANDROID_LOG_INFO;
                    if (line.find("][warning]") != std::string::npos) priority = ANDROID_LOG_WARN;
                    else if (line.find("][error]") != std::string::npos || line.find("][critical]") != std::string::npos ||
                             line.find("Fatal error") != std::string::npos)
                        priority = ANDROID_LOG_ERROR;
                    __android_log_write(priority, "khy", line.c_str());
                    if (file) {
                        line += '\n';
                        std::fwrite(line.data(), 1, line.size(), file);
                        std::fflush(file); // the process may be killed at any moment (a hang)
                    }
                    line.clear();
                }
            }
        }).detach();
    });
#endif
}

std::string bundledFilesDir(std::string* note) {
#if defined(__ANDROID__)
    namespace fs = std::filesystem;
    auto say = [&](const std::string& s) {
        if (note) *note = s;
    };
    const char* storage = SDL_GetAndroidInternalStoragePath();
    if (!storage) {
        say(std::string("no private storage folder: ") + SDL_GetError());
        return {};
    }
    const fs::path root(storage);
    const ApkAssets apk;
    std::string manifest;
    if (!apk.ok() || !apk.read("khy_bundle.txt", manifest)) {
        say("the APK has no khy_bundle.txt: no game files were unpacked");
        return storage;
    }
    const fs::path stamp = root / "khy_bundle.unpacked";
    std::string previous;
    {
        std::ifstream in(stamp, std::ios::binary);
        previous.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    if (previous == manifest) {
        say("game files already unpacked in " + root.string());
        return storage;
    }

    // Files the previous build had and this one doesn't go; the player's
    // own files (settings, saves) were never in the list and stay.
    std::error_code ec;
    const std::vector<std::string> paths = bundlePaths(manifest);
    for (const std::string& old : bundlePaths(previous)) {
        if (std::find(paths.begin(), paths.end(), old) == paths.end()) fs::remove(root / old, ec);
    }
    fs::remove(stamp, ec); // an interrupted unpack starts over next time
    std::string data;
    size_t failed = 0; // one bad file must not leave the rest of the game behind
    std::string firstFailed;
    for (const std::string& rel : paths) {
        ec.clear();
        const fs::path target = root / rel;
        fs::create_directories(target.parent_path(), ec);
        const fs::path part = target.string() + ".part";
        bool written = apk.read(rel, data);
        if (written) {
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            out.write(data.data(), static_cast<std::streamsize>(data.size()));
            written = static_cast<bool>(out);
        }
        if (written) fs::rename(part, target, ec);
        if (!written || ec) {
            fs::remove(part, ec);
            if (failed++ == 0) firstFailed = "; could not unpack " + rel + (ec ? ": " + ec.message() : std::string());
        }
    }
    if (failed == 0) std::ofstream(stamp, std::ios::binary) << manifest; // else the next start tries again
    say("unpacked " + std::to_string(paths.size() - failed) + " of " + std::to_string(paths.size()) + " game files to " + root.string() + firstFailed);
    return storage;
#else
    (void)note;
    return {};
#endif
}

unsigned cgroupCpuLimit(const std::string& text) {
    unsigned long long quota = 0, period = 0;
    if (text.rfind("max", 0) == 0 || std::sscanf(text.c_str(), "%llu %llu", &quota, &period) != 2 || quota == 0 || period == 0) return 0;
    return static_cast<unsigned>((quota + period - 1) / period);
}

int cgroupMemoryLimitMb(const std::string& text) {
    unsigned long long bytes = 0;
    if (text.rfind("max", 0) == 0 || std::sscanf(text.c_str(), "%llu", &bytes) != 1 || bytes == 0) return 0;
    return static_cast<int>(std::min<unsigned long long>(bytes / (1024ull * 1024ull), 0x7fffffffull));
}

DeviceHints deviceHints() {
    DeviceHints h;
    h.os = SDL_GetPlatform();
    h.logicalCores = static_cast<unsigned>(std::max(0, SDL_GetNumLogicalCPUCores()));
    h.systemRamMb = SDL_GetSystemRAM();
#if defined(__linux__)
    {
        // What this program may use, not what the machine has (taskset, a cpuset, cgroup limits).
        cpu_set_t set;
        CPU_ZERO(&set);
        if (sched_getaffinity(0, sizeof(set), &set) == 0) {
            const unsigned pinned = static_cast<unsigned>(CPU_COUNT(&set));
            if (pinned > 0 && (h.logicalCores == 0 || pinned < h.logicalCores)) h.logicalCores = pinned;
        }
        // The cgroup this process is in (v2: "0::/path"), else the root's.
        std::string group;
        if (std::ifstream in("/proc/self/cgroup"); in) {
            std::string line;
            while (std::getline(in, line))
                if (line.rfind("0::", 0) == 0) group = line.substr(3);
        }
        const std::string bases[2] = {"/sys/fs/cgroup" + group, "/sys/fs/cgroup"};
        for (const std::string& base : bases) {
            const unsigned cores = cgroupCpuLimit(firstLine((base + "/cpu.max").c_str()));
            if (cores > 0 && (h.logicalCores == 0 || cores < h.logicalCores)) h.logicalCores = cores;
            const int mb = cgroupMemoryLimitMb(firstLine((base + "/memory.max").c_str()));
            if (mb > 0 && (h.systemRamMb == 0 || mb < h.systemRamMb)) h.systemRamMb = mb;
            if (cores > 0 || mb > 0) break;
        }
    }
#endif
    h.steamDeckMode = env("SteamDeck") == "1";
#if defined(__linux__)
    h.productName = firstLine("/sys/devices/virtual/dmi/id/product_name");
    h.vendor = firstLine("/sys/devices/virtual/dmi/id/sys_vendor");
#endif
    return h;
}

std::string environment(const char* name) {
    const char* v = SDL_getenv(name); // UTF-8 on every OS
    return v ? v : "";
}

bool openUrl(const std::string& url, std::string* error) {
    if (SDL_OpenURL(url.c_str())) return true;
    if (error) *error = SDL_GetError();
    log::get("Platform")->warn("could not open {}: {}", url, SDL_GetError()); // most callers are a button with nothing more to do
    return false;
}

std::string clipboardText() {
    char* text = SDL_GetClipboardText();
    std::string out = text ? text : "";
    SDL_free(text);
    return out;
}

void setClipboardText(const std::string& text) { SDL_SetClipboardText(text.c_str()); }

bool isTouchDevice() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return true;
#else
    return false;
#endif
}

uint64_t ticksMs() { return SDL_GetTicks(); }
uint64_t ticksNs() { return SDL_GetTicksNS(); }

std::string programFolder() {
    const char* base = SDL_GetBasePath();
    return base ? base : "";
}

struct Process::Impl {
    SDL_Process* process = nullptr;
};

Process::Process() : m(std::make_unique<Impl>()) {}

Process::~Process() {
    if (m && m->process) SDL_DestroyProcess(m->process); // a detached one keeps running
}

std::unique_ptr<Process> Process::start(const ProcessSpec& spec, std::string* error) {
    if (spec.args.empty()) {
        if (error) *error = "no program to start";
        return nullptr;
    }
    std::vector<const char*> argv;
    argv.reserve(spec.args.size() + 1);
    for (const std::string& a : spec.args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_Environment* env = nullptr;
    if (!spec.setEnvironment.empty() || !spec.unsetEnvironment.empty()) {
        env = SDL_CreateEnvironment(true);
        if (!env) {
            if (error) *error = SDL_GetError();
            return nullptr;
        }
        for (const auto& [name, value] : spec.setEnvironment) SDL_SetEnvironmentVariable(env, name.c_str(), value.c_str(), true);
        for (const std::string& name : spec.unsetEnvironment) SDL_UnsetEnvironmentVariable(env, name.c_str());
    }
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void*>(argv.data()));
    if (env) SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    if (!spec.workingFolder.empty()) SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, spec.workingFolder.c_str());
    if (spec.detached) SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    if (spec.captureOutput) {
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    }
    // A file for its output: it then survives the program, so an error at its end can be read afterwards.
    SDL_IOStream* log = nullptr;
    if (!spec.captureOutput && !spec.outputFile.empty()) {
        log = SDL_IOFromFile(spec.outputFile.c_str(), "wb");
        if (log) {
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
            SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_POINTER, log);
            SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
        } else {
            log::get("Platform")->warn("could not open {} for the program's output: {}", spec.outputFile, SDL_GetError());
        }
    }
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    if (log) SDL_CloseIO(log); // the program has its own handle now
    SDL_DestroyProperties(props);
    if (env) SDL_DestroyEnvironment(env);
    if (!process) {
        if (error) *error = SDL_GetError();
        return nullptr;
    }
    std::unique_ptr<Process> out(new Process());
    out->m->process = process;
    return out;
}

size_t Process::readOutput(char* out, size_t size) {
    SDL_IOStream* io = m->process ? SDL_GetProcessOutput(m->process) : nullptr;
    return io ? SDL_ReadIO(io, out, size) : 0;
}

void Process::stop() {
    if (m->process) SDL_KillProcess(m->process, false);
}

bool Process::finished(int* exitCode) {
    int code = 0;
    if (!m->process || !SDL_WaitProcess(m->process, false, &code)) return !m->process;
    if (exitCode) *exitCode = code;
    return true;
}

} // namespace khy::platform
