// The start-up CPU check (kke/CpuCheck.h, task 107).
//
// BUILT FOR BASELINE x86-64 (SSE2 only) AND WITHOUT LTO (engine/CMakeLists.txt,
// kke_cpu_check), so it runs on any 64-bit x86 CPU. Keep it that way:
//  - Call nothing of the engine from the start-up path, only the C library
//    and the operating system.
//  - No C++ templates or inline functions there either (std::string, the
//    inline helpers in kke/CpuCheck.h): the linker keeps ONE copy of each for
//    the whole program, and that copy can come from a file built for AVX2.
//    Found on an emulated Westmere: RmlUi's start-up code ran the program's
//    AVX copy of an inline Vector2 constructor. So the start-up path below is
//    plain C on fixed buffers, with internal linkage; the std::string
//    functions for the tests wrap it.
//  - On Linux it runs from .preinit_array, which the loader runs before the
//    start-up code of every shared library (RmlUi, spdlog, ...), not only
//    before the program's own static constructors.
//
// Sources. CPUID bits: Intel 64 and IA-32 Architectures Software Developer's
// Manual, Vol. 2A, "CPUID" (leaf 1 ECX, leaf 7 EBX, leaf 0x80000001 ECX), and
// Vol. 1, 13.3 "Enabling the XSAVE feature set" (XCR0 bits 1-2 for AVX, 5-7 for
// AVX-512). .preinit_array: System V gABI, "Initialization and Termination
// Functions" (DT_PREINIT_ARRAY, executables only, run before the shared
// objects' initializers). The priority constructor: GCC manual, "Common
// Function Attributes", constructor (priority). MSVC: "CRT initialization",
// the .CRT$XCA..XCZ sections; C++ static constructors go in XCU, so XCB runs
// before them.
#include "kke/CpuCheck.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#define KKE_CPU_CHECK_X86 1
#else
#define KKE_CPU_CHECK_X86 0
#endif

#if KKE_CPU_CHECK_X86
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#define KKE_CPU_CHECK_POSIX_WINDOW 1
#endif

extern "C" const uint32_t kke_cpu_built_features; // CpuBuiltFeatures.cpp
#if !defined(_WIN32)
extern "C" char** environ; // POSIX; macOS's <unistd.h> does not declare it
#endif

namespace {

// ---- The start-up path: plain C, internal linkage (see the top) ----------

constexpr const char* kDocsLink = "https://khyretos.github.io/kk-engine/PLATFORMS.html#cpus-without-avx2";
[[maybe_unused]] constexpr const char* kTitle = "Kreative Kompas Engine: this CPU is too old for this build";

struct FeatureName {
    uint32_t bit;
    const char* name;
};
constexpr FeatureName kNames[] = {
    {kke::cpu::SSE4_1, "SSE4.1"}, {kke::cpu::SSE4_2, "SSE4.2"}, {kke::cpu::POPCNT, "POPCNT"}, {kke::cpu::AVX, "AVX"},
    {kke::cpu::AVX2, "AVX2"},     {kke::cpu::FMA, "FMA"},       {kke::cpu::F16C, "F16C"},     {kke::cpu::LZCNT, "LZCNT"},
    {kke::cpu::BMI1, "BMI1"},     {kke::cpu::BMI2, "BMI2"},     {kke::cpu::MOVBE, "MOVBE"},   {kke::cpu::AVX512F, "AVX-512"},
};

// Appends `s` to the zero-ended `buf` of `size` bytes, cutting it short when full.
void append(char* buf, size_t size, const char* s) {
    const size_t used = std::strlen(buf);
    if (used + 1 >= size) return;
    std::strncat(buf, s, size - used - 1);
}

void namesC(uint32_t features, char* buf, size_t size) {
    buf[0] = '\0';
    bool first = true;
    for (const FeatureName& n : kNames)
        if (features & n.bit) {
            if (!first) append(buf, size, ", ");
            append(buf, size, n.name);
            first = false;
        }
}

void messageC(uint32_t missing, char* buf, size_t size) {
    buf[0] = '\0';
    if (missing == 0) return;
    if (missing & kke::cpu::AVX2)
        append(buf, size,
               "This build of Kreative Kompas Engine needs a CPU with AVX2, and this CPU does not have it.\n"
               "(Most PCs from 2013 to 2015 on have AVX2.)\n");
    else
        append(buf, size, "This build of Kreative Kompas Engine was made for a newer CPU than this one.\n");
    char names[160];
    namesC(missing, names, sizeof(names));
    append(buf, size, "Missing: ");
    append(buf, size, names);
    append(buf, size,
           ".\n\n"
           "To run on older hardware, rebuild the engine with the low-end preset:\n"
           "    cmake --preset low-end-pc\n"
           "    cmake --build --preset low-end-pc\n\n"
           "How, and what it costs: docs/PLATFORMS.md, \"CPUs without AVX2\"\n");
    append(buf, size, kDocsLink);
    append(buf, size, "\n");
}

#if KKE_CPU_CHECK_X86
struct Regs {
    unsigned a, b, c, d;
};

Regs cpuid(unsigned leaf, unsigned sub) {
    Regs r = {0, 0, 0, 0};
#if defined(_MSC_VER)
    int v[4] = {0, 0, 0, 0};
    __cpuidex(v, static_cast<int>(leaf), static_cast<int>(sub));
    r.a = static_cast<unsigned>(v[0]);
    r.b = static_cast<unsigned>(v[1]);
    r.c = static_cast<unsigned>(v[2]);
    r.d = static_cast<unsigned>(v[3]);
#else
    __cpuid_count(leaf, sub, r.a, r.b, r.c, r.d);
#endif
    return r;
}

unsigned long long xcr0() {
#if defined(_MSC_VER)
    return _xgetbv(0);
#else
    unsigned lo = 0, hi = 0;
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    return (static_cast<unsigned long long>(hi) << 32) | lo;
#endif
}
#endif

// The environment the start-up path reads. NOT std::getenv: from
// .preinit_array the C library's own `environ` is still null (glibc sets it in
// its own start-up code, which runs after the preinit array), so getenv()
// finds nothing there: KKE_PRETEND_OLD_CPU, DISPLAY and WAYLAND_DISPLAY all
// looked unset, and the window and the pretend switch never worked (task
// 107c, found on soucouyant). The loader hands the environment to every
// preinit function as its third argument; startupCheck() keeps it here.
char** gStartupEnv = nullptr;

char** startupEnv() {
#if defined(_WIN32)
    return gStartupEnv ? gStartupEnv : _environ;
#else
    return gStartupEnv ? gStartupEnv : environ;
#endif
}

// getenv() on `env`, in plain C.
const char* envValue(char** env, const char* name) {
    if (!env) return nullptr;
    const size_t n = std::strlen(name);
    for (char** e = env; *e; ++e)
        if (std::strncmp(*e, name, n) == 0 && (*e)[n] == '=') return *e + n + 1;
    return nullptr;
}

[[maybe_unused]] bool pretendOldCpu() {
    const char* v = envValue(startupEnv(), "KKE_PRETEND_OLD_CPU");
    return v && v[0] != '\0' && !(v[0] == '0' && v[1] == '\0');
}

uint32_t cpuFeaturesC() {
#if KKE_CPU_CHECK_X86
    uint32_t f = 0;
    const unsigned maxLeaf = cpuid(0, 0).a;
    const Regs l1 = cpuid(1, 0);
    if (l1.c & (1u << 19)) f |= kke::cpu::SSE4_1;
    if (l1.c & (1u << 20)) f |= kke::cpu::SSE4_2;
    if (l1.c & (1u << 22)) f |= kke::cpu::MOVBE;
    if (l1.c & (1u << 23)) f |= kke::cpu::POPCNT;
    // The AVX family needs the OS to save the YMM (and ZMM) registers on a
    // task switch: OSXSAVE set and the matching XCR0 bits on.
    const bool osxsave = (l1.c & (1u << 27)) != 0;
    const unsigned long long xcr = osxsave ? xcr0() : 0;
    const bool ymm = (xcr & 0x6) == 0x6;
    const bool zmm = (xcr & 0xE6) == 0xE6;
    if (ymm) {
        if (l1.c & (1u << 28)) f |= kke::cpu::AVX;
        if (l1.c & (1u << 12)) f |= kke::cpu::FMA;
        if (l1.c & (1u << 29)) f |= kke::cpu::F16C;
    }
    if (maxLeaf >= 7) {
        const Regs l7 = cpuid(7, 0);
        if (l7.b & (1u << 3)) f |= kke::cpu::BMI1;
        if (l7.b & (1u << 8)) f |= kke::cpu::BMI2;
        if (ymm && (l7.b & (1u << 5))) f |= kke::cpu::AVX2;
        if (zmm && (l7.b & (1u << 16))) f |= kke::cpu::AVX512F;
    }
    if (cpuid(0x80000000u, 0).a >= 0x80000001u && (cpuid(0x80000001u, 0).c & (1u << 5))) f |= kke::cpu::LZCNT;
    if (pretendOldCpu()) f = 0;
    return f;
#else
    return 0;
#endif
}

uint32_t builtFeaturesC() {
#if KKE_CPU_CHECK_X86
    return kke_cpu_built_features;
#else
    return 0;
#endif
}

#if defined(KKE_CPU_CHECK_POSIX_WINDOW)
// Runs `argv` and waits; true when the dialog tool ran, whatever it
// exited with. Task 107d: zenity exits 1 when the player closes the box with
// the window's X or Esc (5 on a timeout), and the box was still on screen, so
// a non-zero exit is not a reason to show the same message again with
// kdialog. Only "it never ran" counts as false: not on PATH, the spawn
// failed, or the shell codes 126 (cannot run) and 127 (not found). Looks the
// program up on PATH itself: posix_spawnp() would read PATH with getenv(),
// which sees nothing this early (see gStartupEnv).
bool runDialog(char* const argv[]) {
    char** env = startupEnv();
    const char* path = envValue(env, "PATH");
    if (!path || !*path) path = "/usr/local/bin:/usr/bin:/bin";
    static char exe[1024];
    for (const char* p = path; *p;) {
        const char* end = std::strchr(p, ':');
        const size_t len = end ? size_t(end - p) : std::strlen(p);
        if (len > 0 && len + std::strlen(argv[0]) + 2 < sizeof(exe)) {
            std::memcpy(exe, p, len);
            exe[len] = '/';
            std::strcpy(exe + len + 1, argv[0]);
            if (access(exe, X_OK) == 0) {
                pid_t pid = 0;
                if (posix_spawn(&pid, exe, nullptr, nullptr, argv, env) != 0) return false;
                int status = 0;
                if (waitpid(pid, &status, 0) != pid) return false;
                if (!WIFEXITED(status)) return true; // killed while it showed: still shown once
                return WEXITSTATUS(status) != 126 && WEXITSTATUS(status) != 127;
            }
        }
        if (!end) break;
        p = end + 1;
    }
    return false;
}
#endif

void showWindow(const char* text) {
#if defined(_WIN32)
    // user32 is loaded by hand, so a program that never opens a window does
    // not have to link it.
    if (HMODULE user32 = LoadLibraryA("user32.dll")) {
        using MessageBoxFn = int(WINAPI*)(HWND, LPCSTR, LPCSTR, UINT);
        if (auto box = reinterpret_cast<MessageBoxFn>(reinterpret_cast<void*>(GetProcAddress(user32, "MessageBoxA"))))
            box(nullptr, text, kTitle, MB_OK | MB_ICONERROR);
    }
#elif defined(KKE_CPU_CHECK_POSIX_WINDOW)
    // Started from a desktop icon there is no terminal to read: show it with
    // the desktop's own dialog tool when there is one (GNOME/GTK, then KDE).
    if (isatty(STDERR_FILENO)) return;
    if (!envValue(startupEnv(), "DISPLAY") && !envValue(startupEnv(), "WAYLAND_DISPLAY")) return;
    static char zenityText[2200], zenityTitle[160], kdialogText[2048], kdialogTitle[160];
    std::snprintf(zenityText, sizeof(zenityText), "--text=%s", text);
    std::snprintf(zenityTitle, sizeof(zenityTitle), "--title=%s", kTitle);
    char zenity[] = "zenity", error[] = "--error", noMarkup[] = "--no-markup";
    char* zenityArgs[] = {zenity, error, noMarkup, zenityTitle, zenityText, nullptr};
    if (runDialog(zenityArgs)) return;
    std::snprintf(kdialogText, sizeof(kdialogText), "%s", text);
    std::snprintf(kdialogTitle, sizeof(kdialogTitle), "%s", kTitle);
    char kdialog[] = "kdialog", titleFlag[] = "--title";
    char* kdialogArgs[] = {kdialog, error, kdialogText, titleFlag, kdialogTitle, nullptr};
    runDialog(kdialogArgs);
#else
    (void)text;
#endif
}

[[noreturn]] void refuseC(uint32_t missing, bool window) {
    static char text[2048];
    messageC(missing, text, sizeof(text));
    std::fputs(text, stderr);
    std::fflush(stderr);
    if (window) showWindow(text);
    // _Exit: no static destructors or atexit handlers, nothing of the engine
    // runs.
    std::_Exit(kke::cpu::kCpuCheckExitCode);
}

[[maybe_unused]] void startupCheck(char** env) { // run before main() on x86 only
    // Only for the check itself: later, setenv() may move the C library's
    // environment, and the tests' calls must see that one.
    gStartupEnv = env;
    const uint32_t built = builtFeaturesC();
    const uint32_t missing = built & ~cpuFeaturesC();
    if (missing != 0) refuseC(missing, true);
    gStartupEnv = nullptr;
}

} // namespace

// ---- The API for the tests and tools (kke/CpuCheck.h) -------------------
// Not called at start-up, so these may use std::string.

namespace kke::cpu {

uint32_t builtFeatures() { return builtFeaturesC(); }
uint32_t cpuFeatures() { return cpuFeaturesC(); }

std::string featureNames(uint32_t features) {
    char buf[160];
    namesC(features, buf, sizeof(buf));
    return buf;
}

std::string startupMessage(uint32_t missing) {
    char buf[2048];
    messageC(missing, buf, sizeof(buf));
    return buf;
}

void refuseToStart(uint32_t missing, bool window) { refuseC(missing, window); }

} // namespace kke::cpu

// ---- Running first ----------------------------------------------------------
#if KKE_CPU_CHECK_X86
#if defined(_MSC_VER)
// .CRT$XCB runs before .CRT$XCU, where every C++ static constructor goes.
static void kkeCpuCheckEntry() { startupCheck(nullptr); }
#pragma section(".CRT$XCB", read)
extern "C" __declspec(allocate(".CRT$XCB")) void (*kke_cpu_check_hook)() = kkeCpuCheckEntry;
#elif defined(__linux__) && !defined(__ANDROID__)
// Linked into executables only (engine/CMakeLists.txt): a shared library may
// not have a .preinit_array.
static void kkeCpuCheckEntry(int, char**, char** envp) { startupCheck(envp); }
__attribute__((section(".preinit_array"), used)) static void (*const kkeCpuCheckHook)(int, char**, char**) = kkeCpuCheckEntry;
#else
// Windows (MinGW), macOS, the BSDs: before every constructor without a
// priority (0-100 are the C++ runtime's). A Windows DLL keeps its own copy of
// each inline function, so a DLL's start-up code can't run ours.
__attribute__((constructor(101), used)) static void kkeCpuCheckEntry() { startupCheck(nullptr); }
#endif
#endif
