# khy/CpuCheck.h

The start-up CPU check (task 107, docs/PLATFORMS.md "CPUs without AVX2").

- `enum Feature : uint32_t`: The instruction sets a build can be compiled for, as bits.
- `uint32_t builtFeatures()`: What this build's engine code was compiled for (from the compiler's own __AVX2__-style macros, not from a list that could go stale).
- `uint32_t cpuFeatures()`: What this CPU and operating system can run. The AVX family also needs the OS to save the wide registers (XGETBV), or it counts as missing.
- `inline uint32_t missingFeatures(uint32_t built, uint32_t have)`: The features the build needs that `have` lacks.
- `std::string featureNames(uint32_t features)`: "AVX2, FMA, F16C": the names of the bits in `features`, in the order above.
- `std::string startupMessage(uint32_t missing)`: The message a player sees: what is missing, and how to rebuild for an older CPU (the low-end-pc preset and the docs page). Empty when nothing is missing.
- `[[noreturn]] void refuseToStart(uint32_t missing, bool window)`: Prints `startupMessage(missing)` to stderr, shows it in a window when `window` is true and stderr is not a terminal, and exits with kCpuCheckExitCode without running anything else. Exposed for the tests.
