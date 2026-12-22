#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The operating-system services the engine needs that SDL3 does not
// already cover, behind one small interface (docs/PLATFORMS.md).
//
// SDL3 already abstracts windows, input, gamepads, audio devices, threads,
// timers and file paths on every platform it supports, including the
// console ports that licensed developers get from Microsoft, Sony and
// Nintendo. What is left is this list: things the engine used to ask the
// OS for directly, with #ifdef _WIN32 / __APPLE__ / __linux__ scattered
// across License.cpp, PackSeal.cpp, SystemInfo.cpp, ResourceGovernor.cpp,
// Thumbnails.cpp and PhysicsModule.cpp.
//
// One backend implements all of it. The public one, for Windows, macOS,
// Linux, Android and iOS, is engine/src/platform/desktop/. A developer with
// a console licence writes their own backend in a private folder (the SDKs
// are under NDA, so it can never be in this public repository) and points
// CMake at it:
//
//   cmake -DKHY_PLATFORM_BACKEND_DIR=/path/to/private/khy-platform-xyz ...
//
// The folder holds a backend.cmake that sets KHY_PLATFORM_BACKEND_SOURCES
// (and any extra libraries in KHY_PLATFORM_BACKEND_LIBRARIES); see
// engine/src/platform/desktop/backend.cmake for the template. Nothing else
// in the engine changes.
//
// Every function here is safe to call from any thread and never throws.
namespace khy::platform {

// Short name of the compiled-in backend ("desktop", or whatever a private
// backend returns). Written into benchmark reports and the startup log.
const char* backendName();

// A stable identifier for this device, or "" when the platform has none
// the engine may read. khy::license hashes it before use; never log it.
std::string machineId();

// Cryptographically secure random bytes from the OS. False (and *error
// set, when given) only if the OS refused.
bool secureRandom(uint8_t* out, size_t size, std::string* error = nullptr);

// Cores this process may actually run on: CPU affinity and container
// limits where the OS reports them, not just what the machine has. >= 1.
unsigned usableCpuCount();

// Peak resident memory of this process in MiB, 0 if unknown.
double peakResidentMemoryMb();

// Resident memory of this process right now in MiB, 0 if unknown. Cheap
// enough for a few calls a second, not for every allocation.
double residentMemoryMb();

// Whether a window (Window::nativeWindow) has an area to draw into right now. False on Windows while it is minimised and
// until its restore is done; true everywhere else and for a null window.
bool windowHasArea(void* nativeWindow);

// The operating system with its version, as a person would name it
// ("Ubuntu 24.04.1 LTS (Linux 6.8.0-45-generic)", "Windows 10.0.22631"),
// or SDL_GetPlatform() when nothing better is known.
std::string osVersion();

// The device's network name, "unknown-host" if there is none.
std::string hostName();

// Where per-user caches go (thumbnails and similar data that can be
// rebuilt), without a trailing separator, "" if the platform has none.
// Linux: $XDG_CACHE_HOME or ~/.cache. Windows: %LOCALAPPDATA%.
std::string userCacheDir();

// Where the game's own files (engine/shaders/, assets/, ui/, ...) are when they
// don't sit next to the executable, "" when they do (every desktop).
// Android keeps them inside the APK, where the engine can't open them by
// path: the first start after an install or update unpacks them into the
// app's private storage and returns that folder (docs/ANDROID.md). On a
// problem *note (when given) says what went wrong; otherwise it says what
// was done, for the log. Call it from the main thread, before anything
// opens a file.
std::string bundledFilesDir(std::string* note = nullptr);

// Android discards stdout and stderr, where the engine log goes: from
// this call on, their lines go to logcat (tag "khy", at the line's own
// level), so the log and a game's "Fatal error: ..." are still seen. When
// KHY_LOG_FILE names a file, every line is appended there too (the
// Android benchmark keeps each demo's log that way). Does nothing
// elsewhere than Android and Windows. Safe to call more than once.
//
// Windows: games and demos are GUI programs (no console window), so unless
// the program already has somewhere to write (a terminal redirect, a pipe),
// the log goes to logs/<program>-<date>.log next to the program (the newest
// ten stay). `--console` on the command line, KHY_CONSOLE=1, or a file
// called console in runtime/ uses a console instead: the one the program
// was started from (AttachConsole), else a new one (AllocConsole).
void captureConsoleOutput();

// Aligned heap memory; free it with alignedFree(), never free().
void* alignedAlloc(size_t size, size_t alignment);
void alignedFree(void* ptr); // nullptr is fine

// What khy/HardwareTarget.h looks at to recognise the device it runs on.
// A backend fills in what it can and leaves the rest empty.
struct DeviceHints {
    std::string os;          // SDL_GetPlatform(): "Linux", "Windows", "Android", "iOS", ...
    std::string productName; // DMI product name on PCs ("Jupiter" = Steam Deck LCD, "Galileo" = OLED)
    std::string vendor;      // DMI system vendor ("Valve", "ASUSTeK COMPUTER INC.", ...)
    bool steamDeckMode = false; // Steam sets SteamDeck=1 in Game Mode
    unsigned logicalCores = 0;
    int systemRamMb = 0;
};
// What the device is like: hints for the quality. On Linux the cores and the RAM are what this program may USE: the CPUs it is
// pinned to (taskset, a container's cpuset) and the cgroup's limits (cpu.max, memory.max), not what the machine has, so a
// constrained test run (tools/benchmarks/constrained.sh) is recognised as a low-end device.
DeviceHints deviceHints();
// The cgroup v2 files, as text. Pure, unit-tested. "max" or empty (no limit) gives 0.
// cpu.max: "<quota> <period>" or "max <period>" -> whole cores rounded up (150000 100000 = 2).
unsigned cgroupCpuLimit(const std::string& cpuMaxText);
// memory.max: bytes or "max" -> megabytes (0 = no limit).
int cgroupMemoryLimitMb(const std::string& memoryMaxText);

// ---- Small OS services (every game, tool and module goes through these, never a window or system library)

// The environment variable `name` as UTF-8, or "" when it is not set.
std::string environment(const char* name);

// Opens `url` (or a file path) in the user's browser or default program. False, with the reason in *error when given, if it can't.
bool openUrl(const std::string& url, std::string* error = nullptr);

// The text on the system clipboard ("" when empty), and replacing it.
std::string clipboardText();
void setClipboardText(const std::string& text); // replaces what is on it

// The folder the running program sits in, ending in a separator ("" when unknown).
std::string programFolder();

// A program the engine starts (the editor opens a project, the exporter runs its script).
struct ProcessSpec {
    std::vector<std::string> args;      // the program first, then its arguments
    std::string workingFolder;          // "" = this program's
    std::vector<std::pair<std::string, std::string>> setEnvironment; // added to a copy of this program's environment
    std::vector<std::string> unsetEnvironment;                       // removed from that copy
    bool detached = false;              // it keeps running on its own, however soon the Process object is gone
    bool captureOutput = false;         // read what it prints (error output joined to it) with Process::readOutput
    std::string outputFile;             // "" = none; else what it prints (error output joined to it) is written to this file, replacing it
};

// A program the engine started (the export tool, a language server), with its output.
class Process {
public:
    // Starts it. nullptr, with the reason in *error when given, if it can't.
    static std::unique_ptr<Process> start(const ProcessSpec& spec, std::string* error = nullptr);
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    // Up to `size` bytes of what it printed so far (needs captureOutput); 0 once it has ended.
    size_t readOutput(char* out, size_t size);
    // True once it has ended, with its exit code in *exitCode when given. Never waits.
    bool finished(int* exitCode = nullptr);
    // Asks it to end (a window it opened closes as if closed by hand). Never waits; finished() says when it has.
    void stop();
private:
    Process();
    struct Impl;
    std::unique_ptr<Impl> m;
};

// True on a phone or tablet (Android, iOS): the screen is the controller, and button prompts start as touch.
bool isTouchDevice();

// Milliseconds and nanoseconds since the program started. Steady (never goes back); the same clock the input events are stamped with.
uint64_t ticksMs();
uint64_t ticksNs(); // the same, in nanoseconds

} // namespace khy::platform
