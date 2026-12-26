# khy/Platform.h

The operating-system services the engine needs that SDL3 does not already cover, behind one small interface (docs/PLATFORMS.md).

- `const char* backendName()`: Short name of the compiled-in backend ("desktop", or whatever a private backend returns). Written into benchmark reports and the startup log.
- `std::string machineId()`: A stable identifier for this device, or "" when the platform has none the engine may read. khy::license hashes it before use; never log it.
- `bool secureRandom(uint8_t* out, size_t size, std::string* error = nullptr)`: Cryptographically secure random bytes from the OS. False (and *error set, when given) only if the OS refused.
- `unsigned usableCpuCount()`: Cores this process may actually run on: CPU affinity and container limits where the OS reports them, not just what the machine has. >= 1.
- `double peakResidentMemoryMb()`: Peak resident memory of this process in MiB, 0 if unknown.
- `double residentMemoryMb()`: Resident memory of this process right now in MiB, 0 if unknown. Cheap enough for a few calls a second, not for every allocation.
- `bool windowHasArea(void* nativeWindow)`: Whether a window (Window::nativeWindow) has an area to draw into right now. False on Windows while it is minimised and until its restore is done; true everywhere else and for a null window.
- `std::string osVersion()`: The operating system with its version, as a person would name it ("Ubuntu 24.04.1 LTS (Linux 6.8.0-45-generic)", "Windows 10.0.22631"), or SDL_GetPlatform() when nothing better is known.
- `std::string hostName()`: The device's network name, "unknown-host" if there is none.
- `std::string userCacheDir()`: Where per-user caches go (thumbnails and similar data that can be rebuilt), without a trailing separator, "" if the platform has none. Linux: $XDG_CACHE_HOME or ~/.cache. Windows: %LOCALAPPDATA%.
- `std::string bundledFilesDir(std::string* note = nullptr)`: Where the game's own files (engine/shaders/, assets/, ui/, ...) are when they don't sit next to the executable, "" when they do (every desktop). Android keeps them inside the APK, where the engine can't open them by path: the first start after an install or update unpacks them into the app's private storage and returns that folder (docs/ANDROID.md). On a problem *note (when given) says what went wrong; otherwise it says what was done, for the log. Call it from the main thread, before anything opens a file.
- `void captureConsoleOutput()`: Windows: games and demos are GUI programs (no console window), so unless the program already has somewhere to write (a terminal redirect, a pipe), the log goes to logs/<program>-<date>.log next to the program (the newest ten stay). `--console` on the command line, KHY_CONSOLE=1, or a file called console in runtime/ uses a console instead: the one the program was started from (AttachConsole), else a new one (AllocConsole).
- `void* alignedAlloc(size_t size, size_t alignment)`: Aligned heap memory; free it with alignedFree(), never free().
- `void alignedFree(void* ptr)`: nullptr is fine
- `struct DeviceHints`: What khy/HardwareTarget.h looks at to recognise the device it runs on. A backend fills in what it can and leaves the rest empty.
- `DeviceHints deviceHints()`: What the device is like: hints for the quality. On Linux the cores and the RAM are what this program may USE: the CPUs it is pinned to (taskset, a container's cpuset) and the cgroup's limits (cpu.max, memory.max), not what the machine has, so a constrained test run (tools/benchmarks/constrained.sh) is recognised as a low-end device.
- `unsigned cgroupCpuLimit(const std::string& cpuMaxText)`: The cgroup v2 files, as text. Pure, unit-tested. "max" or empty (no limit) gives 0. cpu.max: "<quota> <period>" or "max <period>" -> whole cores rounded up (150000 100000 = 2).
- `int cgroupMemoryLimitMb(const std::string& memoryMaxText)`: memory.max: bytes or "max" -> megabytes (0 = no limit).
- `std::string environment(const char* name)`: The environment variable `name` as UTF-8, or "" when it is not set.
- `bool openUrl(const std::string& url, std::string* error = nullptr)`: Opens `url` (or a file path) in the user's browser or default program. False, with the reason in *error when given, if it can't.
- `std::string clipboardText()`: The text on the system clipboard ("" when empty), and replacing it.
- `void setClipboardText(const std::string& text)`: replaces what is on it
- `std::string programFolder()`: The folder the running program sits in, ending in a separator ("" when unknown).
- `struct ProcessSpec`: A program the engine starts (the editor opens a project, the exporter runs its script).
- `class Process`: A program the engine started (the export tool, a language server), with its output.
- `static std::unique_ptr<Process> start(const ProcessSpec& spec, std::string* error = nullptr)`: Starts it. nullptr, with the reason in *error when given, if it can't.
- `size_t readOutput(char* out, size_t size)`: Up to `size` bytes of what it printed so far (needs captureOutput); 0 once it has ended.
- `bool finished(int* exitCode = nullptr)`: True once it has ended, with its exit code in *exitCode when given. Never waits.
- `void stop()`: Asks it to end (a window it opened closes as if closed by hand). Never waits; finished() says when it has.
- `bool isTouchDevice()`: True on a phone or tablet (Android, iOS): the screen is the controller, and button prompts start as touch.
- `uint64_t ticksMs()`: Milliseconds and nanoseconds since the program started. Steady (never goes back); the same clock the input events are stamped with.
- `uint64_t ticksNs()`: the same, in nanoseconds
