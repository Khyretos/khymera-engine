#include "kke/CrashReporter.h"

#include "kke/Log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>

#if defined(__unix__) || defined(__APPLE__)
#define KKE_CRASH_POSIX 1
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__GLIBC__) || defined(__APPLE__)
#define KKE_CRASH_BACKTRACE 1
#include <execinfo.h>
#endif
#elif defined(_WIN32)
#define KKE_CRASH_WIN 1
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <csignal>
#include <cwchar>
#include <fcntl.h>
#include <io.h>
#endif

#if defined(KKE_CRASH_POSIX) || defined(KKE_CRASH_WIN)
#define KKE_CRASH_SUPPORTED 1
#endif

namespace kke::crash {

namespace {

std::mutex g_mutex;
std::atomic<bool> g_installed{ false };
std::atomic<bool> g_reported{ false };
std::atomic<bool> g_optIn{ false };
std::atomic<bool> g_sending{ false };
Uploader g_uploader;

#ifdef KKE_CRASH_SUPPORTED

// What the handler reads: plain arrays filled at install(), never allocated while crashing.
constexpr size_t kPathMax = 480;
constexpr int kContextMax = 16;
char g_folder[kPathMax];
char g_app[128];
char g_version[64];
struct ContextSlot {
    char key[32];
    char value[96];
};
ContextSlot g_context[kContextMax];
std::atomic<int> g_contextCount{ 0 };

void appendText(char* dst, size_t cap, const char* text) {
    size_t len = strlen(dst);
    for (const char* p = text; *p && len + 1 < cap; ++p, ++len) dst[len] = *p;
    dst[len] = '\0';
}

void appendNumber(char* dst, size_t cap, unsigned long long v, unsigned base = 10) {
    char buf[32];
    int i = 31;
    buf[i] = '\0';
    if (v == 0) buf[--i] = '0';
    while (v > 0 && i > 0) {
        buf[--i] = "0123456789abcdef"[v % base];
        v /= base;
    }
    appendText(dst, cap, buf + i);
}

#endif

#ifdef KKE_CRASH_POSIX

alignas(16) char g_altStack[64 * 1024];

struct sigaction g_old[32];
const int kSignals[] = { SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS };
std::terminate_handler g_oldTerminate = nullptr;

// Every helper below uses only write(2) and arithmetic: the handler may run with the heap locked.
void put(int fd, const char* s) {
    const size_t n = strlen(s);
    if (n && write(fd, s, n) < 0) return;
}

void putNumber(int fd, unsigned long long v, int base) {
    char buf[32];
    buf[0] = '\0';
    appendNumber(buf, sizeof(buf), v, static_cast<unsigned>(base));
    put(fd, buf);
}

const char* signalName(int sig) {
    switch (sig) {
    case SIGSEGV: return "SIGSEGV (invalid memory access)";
    case SIGABRT: return "SIGABRT (aborted)";
    case SIGFPE: return "SIGFPE (arithmetic error)";
    case SIGILL: return "SIGILL (illegal instruction)";
    case SIGBUS: return "SIGBUS (bad memory access)";
    default: return "unknown signal";
    }
}

// The report: reason, then who/when/where.
void writeReport(const char* reason, unsigned long long address, bool hasAddress) {
    // One crash, one report: an uncaught exception ends in abort(), whose SIGABRT must not write a second one over it.
    if (g_reported.exchange(true)) return;
    char path[kPathMax + 64];
    path[0] = '\0';
    appendText(path, sizeof(path), g_folder);
    appendText(path, sizeof(path), "/crash-");
    appendNumber(path, sizeof(path), static_cast<unsigned long long>(time(nullptr)));
    appendText(path, sizeof(path), "-");
    appendNumber(path, sizeof(path), static_cast<unsigned long long>(getpid()));
    appendText(path, sizeof(path), ".txt");
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) fd = 2; // no folder: stderr, so it is not lost
    put(fd, "kke crash report\n");
    put(fd, "app: ");
    put(fd, g_app);
    put(fd, "\nengine: ");
    put(fd, g_version);
    put(fd, "\nreason: ");
    put(fd, reason);
    if (hasAddress) {
        put(fd, " at 0x");
        putNumber(fd, address, 16);
    }
    put(fd, "\ntime: ");
    putNumber(fd, static_cast<unsigned long long>(time(nullptr)), 10);
    put(fd, " (unix seconds)\npid: ");
    putNumber(fd, static_cast<unsigned long long>(getpid()), 10);
    put(fd, "\n");
    const int n = std::min(g_contextCount.load(), kContextMax);
    for (int i = 0; i < n; ++i) {
        put(fd, g_context[i].key);
        put(fd, ": ");
        put(fd, g_context[i].value);
        put(fd, "\n");
    }
    put(fd, "\n-- backtrace (most recent call first; use addr2line -e <binary> to read the addresses) --\n");
#ifdef KKE_CRASH_BACKTRACE
    void* frames[64];
    const int count = backtrace(frames, 64);
    backtrace_symbols_fd(frames, count, fd);
#else
    put(fd, "(this platform has no backtrace)\n");
#endif
    put(fd, "\n-- last log lines --\n");
    log::writeRecentLines(fd);
    if (fd != 2) close(fd);
}

void onSignal(int sig, siginfo_t* info, void*) {
    writeReport(signalName(sig), reinterpret_cast<unsigned long long>(info ? info->si_addr : nullptr), info && (sig == SIGSEGV || sig == SIGBUS));
    // Back to the default action, and the signal again: the process dies as it would have (a core dump, the exit status).
    signal(sig, SIG_DFL);
    raise(sig);
}

[[noreturn]] void onTerminate() {
    // An exception nobody caught. What() is read in a try block; this is not the signal path.
    std::string why = "std::terminate";
    if (const std::exception_ptr e = std::current_exception()) {
        try {
            std::rethrow_exception(e);
        } catch (const std::exception& ex) {
            why = std::string("uncaught exception: ") + ex.what();
        } catch (...) {
            why = "uncaught exception of an unknown type";
        }
    }
    writeReport(why.c_str(), 0, false);
    if (g_oldTerminate) g_oldTerminate();
    std::abort();
}

#endif // KKE_CRASH_POSIX

#ifdef KKE_CRASH_WIN

// Windows (docs/CRASH_REPORTS.md "Windows"): an unhandled-exception filter, plus SIGABRT, std::terminate
// and the C runtime's pure-call and invalid-parameter handlers. The crashing thread does as little as it
// can: it fills g_request and wakes a watcher thread made at install(), which writes the text report and
// a minidump (MiniDumpWriteDump, dbghelp.dll, loaded at install) while the crashing thread waits. So a
// stack overflow, which leaves the crashing thread almost no stack, is reported too.
using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
                                          PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);

wchar_t g_folderW[kPathMax];
MiniDumpWriteDumpFn g_writeDump = nullptr;
HMODULE g_dbghelp = nullptr;
HANDLE g_wake = nullptr;    // the crashing thread -> the watcher: write it now
HANDLE g_written = nullptr; // the watcher -> the crashing thread: done
HANDLE g_watcher = nullptr;
std::atomic<bool> g_quit{ false };
LPTOP_LEVEL_EXCEPTION_FILTER g_oldFilter = nullptr;
std::terminate_handler g_oldTerminate = nullptr;
void (*g_oldAbort)(int) = SIG_DFL;
_purecall_handler g_oldPurecall = nullptr;
_invalid_parameter_handler g_oldInvalidParameter = nullptr;
// A code of our own for crashes that are not exceptions (abort, terminate): "kke" in the customer range.
constexpr DWORD kKkeCrashCode = 0xE06B6B65;

struct Request {
    char reason[200];
    unsigned long long address;
    bool hasAddress;
    DWORD threadId;
    EXCEPTION_POINTERS* pointers;
    // For the crashes that are not exceptions: a record made on the spot.
    EXCEPTION_RECORD record;
    CONTEXT context;
    EXCEPTION_POINTERS own;
};
Request g_request;

void put(HANDLE h, const char* s) {
    DWORD written = 0;
    const DWORD n = static_cast<DWORD>(strlen(s));
    if (n) WriteFile(h, s, n, &written, nullptr);
}

void putHex(HANDLE h, unsigned long long v) {
    char buf[32] = "0x";
    appendNumber(buf, sizeof(buf), v, 16);
    put(h, buf);
}

const char* exceptionName(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION (invalid memory access)";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR (a file-backed page could not be read)";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW (stack overflow)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO (integer divide by zero)";
    case EXCEPTION_INT_OVERFLOW: return "EXCEPTION_INT_OVERFLOW (integer overflow)";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "EXCEPTION_FLT_DIVIDE_BY_ZERO (float divide by zero)";
    case EXCEPTION_FLT_INVALID_OPERATION: return "EXCEPTION_FLT_INVALID_OPERATION (invalid float operation)";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION (illegal instruction)";
    case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION (privileged instruction)";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT (misaligned data)";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT (a breakpoint with no debugger)";
    case 0xC0000409: return "STATUS_STACK_BUFFER_OVERRUN (stack buffer overrun or fast fail)";
    case 0xC0000374: return "STATUS_HEAP_CORRUPTION (heap corruption)";
    case 0xE06D7363: return "a C++ exception (MSVC) nobody caught";
    default: return nullptr;
    }
}

// "game.exe+0x1a2b3 (addr2line -e game.exe 0x14001a2b3)": the module an address is in, the offset into
// it, and the address at the module's preferred base, which is what addr2line and objdump read.
void putFrame(HANDLE h, DWORD64 pc) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(pc), &module) ||
        !module) {
        putHex(h, pc);
        put(h, " (in no module)\n");
        return;
    }
    char path[MAX_PATH] = {};
    GetModuleFileNameA(module, path, MAX_PATH);
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '\\' || *p == '/') name = p + 1;
    const DWORD64 base = reinterpret_cast<DWORD64>(module);
    const DWORD64 rva = pc - base;
    DWORD64 preferred = base;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(module) + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE) preferred = nt->OptionalHeader.ImageBase;
    }
    put(h, name);
    put(h, "+");
    putHex(h, rva);
    put(h, " (addr2line -e ");
    put(h, name);
    put(h, " ");
    putHex(h, preferred + rva);
    put(h, ")\n");
}

// The stack, walked from the crash's own registers with the unwind data every x64 module carries
// (.pdata: MSVC and MinGW-w64 both emit it). No dbghelp and no heap: RtlLookupFunctionEntry and
// RtlVirtualUnwind read the modules' tables in place.
void putBacktrace(HANDLE h, const CONTEXT& start) {
#if defined(_M_X64) || defined(__x86_64__)
    CONTEXT c = start;
    if (!c.Rip && c.Rsp) {
        // A call through a null pointer: nothing ran at 0, and the caller's return address is on top of the stack.
        put(h, "#-  0x0 (a call through a null function pointer)\n");
        c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
        c.Rsp += 8;
    }
    for (int frame = 0; frame < 64 && c.Rip; ++frame) {
        char n[16] = "#";
        appendNumber(n, sizeof(n), static_cast<unsigned long long>(frame));
        appendText(n, sizeof(n), frame < 10 ? "  " : " ");
        put(h, n);
        putFrame(h, c.Rip);
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &imageBase, nullptr);
        if (!fn) {
            // A leaf function: its return address is on top of the stack.
            if (!c.Rsp) break;
            c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
            c.Rsp += 8;
            continue;
        }
        void* handlerData = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, fn, &c, &handlerData, &establisher, nullptr);
    }
#else
    (void)start;
    put(h, "(the stack walk is written for x64 only; the minidump has the stack)\n");
#endif
}

void buildPath(wchar_t* out, size_t cap, const wchar_t* extension, unsigned long long stamp) {
    out[0] = L'\0';
    size_t len = 0;
    auto add = [&](const wchar_t* s) {
        for (; *s && len + 1 < cap; ++s) out[len++] = *s;
        out[len] = L'\0';
    };
    wchar_t buf[24];
    auto number = [&buf](unsigned long long v) -> const wchar_t* {
        int i = 23;
        buf[i] = L'\0';
        if (v == 0) buf[--i] = L'0';
        while (v > 0 && i > 0) {
            buf[--i] = static_cast<wchar_t>(L'0' + v % 10);
            v /= 10;
        }
        return buf + i;
    };
    add(g_folderW);
    add(L"\\crash-");
    add(number(stamp));
    add(L"-");
    add(number(GetCurrentProcessId()));
    add(extension);
}

// On the watcher thread: the minidump, then the text report beside it.
void writeFiles() {
    const unsigned long long stamp = static_cast<unsigned long long>(time(nullptr));
    wchar_t textPath[kPathMax + 64], dumpPath[kPathMax + 64];
    buildPath(textPath, kPathMax + 64, L".txt", stamp);
    buildPath(dumpPath, kPathMax + 64, L".dmp", stamp);

    HANDLE dump = CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool dumped = false;
    if (dump != INVALID_HANDLE_VALUE && g_writeDump) {
        MINIDUMP_EXCEPTION_INFORMATION info{};
        info.ThreadId = g_request.threadId;
        info.ExceptionPointers = g_request.pointers;
        info.ClientPointers = FALSE;
        // Threads, their stacks and registers, the modules: what a debugger needs to show where every thread was.
        // No heap: the player's memory (their saves, their chat) stays on their machine.
        const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
        dumped = g_writeDump(GetCurrentProcess(), GetCurrentProcessId(), dump, type, g_request.pointers ? &info : nullptr, nullptr, nullptr) != FALSE;
    }
    if (dump != INVALID_HANDLE_VALUE) CloseHandle(dump);
    if (!dumped) DeleteFileW(dumpPath);

    HANDLE h = CreateFileW(textPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    const bool own = h != INVALID_HANDLE_VALUE;
    if (!own) h = GetStdHandle(STD_ERROR_HANDLE);
    put(h, "kke crash report\napp: ");
    put(h, g_app);
    put(h, "\nengine: ");
    put(h, g_version);
    put(h, "\nreason: ");
    put(h, g_request.reason);
    if (g_request.hasAddress) {
        put(h, " at ");
        putHex(h, g_request.address);
    }
    char line[128] = "\ntime: ";
    appendNumber(line, sizeof(line), stamp);
    appendText(line, sizeof(line), " (unix seconds)\npid: ");
    appendNumber(line, sizeof(line), GetCurrentProcessId());
    appendText(line, sizeof(line), "\nthread: ");
    appendNumber(line, sizeof(line), g_request.threadId);
    appendText(line, sizeof(line), "\n");
    put(h, line);
    const int n = std::min(g_contextCount.load(), kContextMax);
    for (int i = 0; i < n; ++i) {
        put(h, g_context[i].key);
        put(h, ": ");
        put(h, g_context[i].value);
        put(h, "\n");
    }
    put(h, dumped ? "minidump: beside this file (.dmp); open it in WinDbg or Visual Studio next to the game's .exe\n"
                  : "minidump: none (dbghelp.dll could not write one)\n");
    put(h, "\n-- backtrace (most recent call first; addr2line reads the addresses in brackets) --\n");
    if (g_request.pointers && g_request.pointers->ContextRecord) putBacktrace(h, *g_request.pointers->ContextRecord);
    put(h, "\n-- last log lines --\n");
    if (!own) return;
    // The log ring writes through a C runtime descriptor: one for this handle, closed with it.
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(h), _O_WRONLY | _O_BINARY);
    if (fd >= 0) {
        log::writeRecentLines(fd);
        _close(fd); // closes h too
    } else
        CloseHandle(h);
}

DWORD WINAPI watcherMain(void*) {
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        if (g_quit) return 0;
        writeFiles();
        SetEvent(g_written);
    }
}

// The crashing thread's part: hand it over and wait (a minute at most: a watcher stuck on a lock the
// crash left held must not keep a dead game on screen).
void report(const char* reason, unsigned long long address, bool hasAddress, EXCEPTION_POINTERS* pointers) {
    if (g_reported.exchange(true)) return;
    g_request.reason[0] = '\0';
    appendText(g_request.reason, sizeof(g_request.reason), reason);
    g_request.address = address;
    g_request.hasAddress = hasAddress;
    g_request.threadId = GetCurrentThreadId();
    g_request.pointers = pointers;
    if (!g_wake || !g_written) return;
    SetEvent(g_wake);
    WaitForSingleObject(g_written, 60000);
}

// A crash that is not an exception (abort, terminate): the registers of this thread, now.
void reportHere(const char* reason) {
    if (g_reported.load()) return;
    RtlCaptureContext(&g_request.context);
    std::memset(&g_request.record, 0, sizeof(g_request.record));
    g_request.record.ExceptionCode = kKkeCrashCode;
#if defined(_M_X64) || defined(__x86_64__)
    g_request.record.ExceptionAddress = reinterpret_cast<void*>(g_request.context.Rip);
#endif
    g_request.own.ExceptionRecord = &g_request.record;
    g_request.own.ContextRecord = &g_request.context;
    report(reason, 0, false, &g_request.own);
}

LONG WINAPI onException(EXCEPTION_POINTERS* pointers) {
    const EXCEPTION_RECORD* r = pointers ? pointers->ExceptionRecord : nullptr;
    const DWORD code = r ? r->ExceptionCode : 0;
    // MinGW-w64 throws C++ exceptions as Windows exceptions ("GCC" codes). One nobody caught comes here
    // first; the C runtime's filter hands it back to libgcc, which then calls std::terminate, and
    // onTerminate reports it with the exception's message.
    if (code == 0x20474343 || code == 0x21474343 || code == 0x22474343)
        return g_oldFilter ? g_oldFilter(pointers) : EXCEPTION_CONTINUE_EXECUTION;
    char reason[160] = "";
    if (const char* name = exceptionName(code)) appendText(reason, sizeof(reason), name);
    else {
        appendText(reason, sizeof(reason), "exception 0x");
        appendNumber(reason, sizeof(reason), code, 16);
    }
    unsigned long long address = r ? reinterpret_cast<unsigned long long>(r->ExceptionAddress) : 0;
    if (r && (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR) && r->NumberParameters >= 2) {
        // [0] is 0 read, 1 write, 8 execute; [1] is the address it touched, which is what a POSIX report shows.
        appendText(reason, sizeof(reason), r->ExceptionInformation[0] == 1 ? ", writing" : r->ExceptionInformation[0] == 8 ? ", executing" : ", reading");
        address = r->ExceptionInformation[1];
    }
    report(reason, address, r != nullptr, pointers);
    if (g_oldFilter) return g_oldFilter(pointers);
    // The process ends now, with the exception's code as its exit code (what Windows would have
    // given it), and without the "stopped working" box a player can only close.
    return EXCEPTION_EXECUTE_HANDLER;
}

void onAbort(int) {
    reportHere("abort() (SIGABRT)");
    // End it here with abort()'s exit code. Letting abort() go on means ExitProcess, which kills the other
    // threads and then runs every DLL's detach code; a DLL's static destructors (spdlog's thread pool)
    // then wait forever for a thread that is gone, and the process never ends.
    TerminateProcess(GetCurrentProcess(), 3);
}

void onTerminate() {
    std::string why = "std::terminate";
    if (const std::exception_ptr e = std::current_exception()) {
        try {
            std::rethrow_exception(e);
        } catch (const std::exception& ex) {
            why = std::string("uncaught exception: ") + ex.what();
        } catch (...) {
            why = "uncaught exception of an unknown type";
        }
    }
    reportHere(why.c_str());
    if (g_oldTerminate) g_oldTerminate();
    std::abort();
}

void onPurecall() {
    reportHere("a pure virtual function was called (an object used after it was destroyed?)");
    std::abort();
}

void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
    reportHere("the C runtime was given an invalid parameter");
    std::abort();
}

#endif // KKE_CRASH_WIN

std::string readWhole(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

} // namespace

std::string defaultFolder() {
    std::string folder = "crashes";
    if (char* pref = SDL_GetPrefPath("KreativeKompas", "crashes")) {
        folder = pref;
        SDL_free(pref);
    }
    return folder;
}

bool install(const Options& options) {
#ifdef KKE_CRASH_SUPPORTED
    std::lock_guard lock(g_mutex);
    if (g_installed) return false;
    std::error_code ec;
    std::filesystem::create_directories(options.folder, ec);
    if (ec || options.folder.size() >= kPathMax || !std::filesystem::is_directory(options.folder, ec)) return false;
    std::string folder = options.folder;
    while (folder.size() > 1 && (folder.back() == '/' || folder.back() == '\\')) folder.pop_back();
    std::snprintf(g_folder, sizeof(g_folder), "%s", folder.c_str());
    std::snprintf(g_app, sizeof(g_app), "%s", options.app.c_str());
    std::snprintf(g_version, sizeof(g_version), "%s", options.version.c_str());
#endif

#ifdef KKE_CRASH_POSIX
#ifdef KKE_CRASH_BACKTRACE
    // The first backtrace() call loads libgcc, which allocates: do it now, not in the handler.
    void* warm[4];
    backtrace(warm, 4);
#endif
    stack_t stack{};
    stack.ss_sp = g_altStack;
    stack.ss_size = sizeof(g_altStack);
    sigaltstack(&stack, nullptr);

    struct sigaction action{};
    action.sa_sigaction = onSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = static_cast<int>(SA_SIGINFO | SA_ONSTACK | SA_RESETHAND);
    for (int sig : kSignals) sigaction(sig, &action, &g_old[sig]);
    g_oldTerminate = std::set_terminate(onTerminate);
    g_installed = true;
    return true;
#elif defined(KKE_CRASH_WIN)
    // The folder as Windows wants it (UTF-16), for CreateFileW.
    const std::wstring wide = std::filesystem::path(reinterpret_cast<const char8_t*>(g_folder)).wstring();
    if (wide.size() >= kPathMax) return false;
    std::wcsncpy(g_folderW, wide.c_str(), kPathMax - 1);
    g_folderW[kPathMax - 1] = L'\0';
    // dbghelp.dll from System32 only (never one beside the game), loaded now: nothing is loaded while crashing.
    if (!g_dbghelp) g_dbghelp = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    g_writeDump = g_dbghelp ? reinterpret_cast<MiniDumpWriteDumpFn>(reinterpret_cast<void*>(GetProcAddress(g_dbghelp, "MiniDumpWriteDump"))) : nullptr;
    g_quit = false;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_written = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    // A small stack is enough: the watcher writes with fixed buffers.
    g_watcher = CreateThread(nullptr, 256 * 1024, watcherMain, nullptr, 0, nullptr);
    if (!g_wake || !g_written || !g_watcher) return false;
    // Room for the filter when the crash is a stack overflow (it only hands over and waits).
    ULONG guarantee = 32 * 1024;
    SetThreadStackGuarantee(&guarantee);
    g_oldFilter = SetUnhandledExceptionFilter(onException);
    g_oldAbort = signal(SIGABRT, onAbort);
    g_oldTerminate = std::set_terminate(onTerminate);
    g_oldPurecall = _set_purecall_handler(onPurecall);
    g_oldInvalidParameter = _set_invalid_parameter_handler(onInvalidParameter);
    g_installed = true;
    return true;
#else
    (void)options;
    return false;
#endif
}

bool installed() { return g_installed; }

void uninstall() {
#ifdef KKE_CRASH_SUPPORTED
    std::lock_guard lock(g_mutex);
    if (!g_installed) return;
#ifdef KKE_CRASH_POSIX
    for (int sig : kSignals) sigaction(sig, &g_old[sig], nullptr);
    std::set_terminate(g_oldTerminate);
#else
    SetUnhandledExceptionFilter(g_oldFilter);
    signal(SIGABRT, g_oldAbort);
    std::set_terminate(g_oldTerminate);
    _set_purecall_handler(g_oldPurecall);
    _set_invalid_parameter_handler(g_oldInvalidParameter);
    g_quit = true;
    SetEvent(g_wake);
    WaitForSingleObject(g_watcher, 5000);
    for (HANDLE* h : { &g_watcher, &g_wake, &g_written })
        if (*h) {
            CloseHandle(*h);
            *h = nullptr;
        }
#endif
    g_contextCount = 0;
    g_reported = false;
    g_installed = false;
#endif
}

void setContext(const std::string& key, const std::string& value) {
#ifdef KKE_CRASH_SUPPORTED
    std::lock_guard lock(g_mutex);
    const int n = std::min(g_contextCount.load(), kContextMax);
    for (int i = 0; i < n; ++i)
        if (std::strncmp(g_context[i].key, key.c_str(), 31) == 0) {
            std::snprintf(g_context[i].value, sizeof(g_context[i].value), "%s", value.c_str());
            return;
        }
    if (n >= kContextMax) return;
    std::snprintf(g_context[n].key, sizeof(g_context[n].key), "%s", key.c_str());
    std::snprintf(g_context[n].value, sizeof(g_context[n].value), "%s", value.c_str());
    g_contextCount = n + 1; // the handler sees the slot only once it is whole
#else
    (void)key;
    (void)value;
#endif
}

std::vector<std::string> reports(const std::string& folder) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(folder, ec))
        if (e.is_regular_file() && e.path().extension() == ".txt" && e.path().filename().string().rfind("crash-", 0) == 0) out.push_back(e.path().string());
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> pending(const std::string& folder) {
    std::vector<std::string> out;
    for (const std::string& r : reports(folder))
        if (!std::filesystem::exists(r + ".sent")) out.push_back(r);
    return out;
}

std::string dumpFor(const std::string& report) {
    if (report.size() < 4 || report.compare(report.size() - 4, 4, ".txt") != 0) return {};
    const std::string dump = report.substr(0, report.size() - 4) + ".dmp";
    std::error_code ec;
    return std::filesystem::is_regular_file(dump, ec) ? dump : std::string();
}

void setOptIn(bool sendReports) { g_optIn = sendReports; }
bool optedIn() { return g_optIn; }

void setUploader(Uploader uploader) {
    std::lock_guard lock(g_mutex);
    g_uploader = std::move(uploader);
}

int sendPending(const std::string& folder) {
    Uploader uploader;
    {
        std::lock_guard lock(g_mutex);
        uploader = g_uploader;
    }
    if (!g_optIn || !uploader) return 0; // nothing leaves without the player's yes and a server to send to
    int sent = 0;
    for (const std::string& path : pending(folder)) {
        if (!g_optIn) break; // the player changed their mind while it was sending
        if (!uploader(path, readWhole(path))) continue;
        // The minidump goes after its report: a server that took the text but not the dump still has the text.
        if (const std::string dump = dumpFor(path); !dump.empty() && !uploader(dump, readWhole(dump))) continue;
        std::ofstream(path + ".sent") << "sent\n";
        ++sent;
    }
    return sent;
}

bool sendPendingInBackground(const std::string& folder) {
    {
        std::lock_guard lock(g_mutex);
        if (!g_optIn || !g_uploader) return false;
    }
    if (g_sending.exchange(true)) return false;
    // Detached: the files say what was sent (".sent"), so a game that quits mid-send loses nothing; the rest go next time.
    std::thread([folder] {
        const int n = sendPending(folder);
        if (n > 0) log::get("Crash")->info("sent {} crash report(s)", n);
        g_sending = false;
    }).detach();
    return true;
}

bool sending() { return g_sending; }

} // namespace kke::crash
