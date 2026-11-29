#pragma once

#include <string>

// printf-style formatting into a std::string, with the format string checked
// by the compiler against the arguments (-Wformat). Use it instead of a
// helper that hands its own `const char*` parameter to snprintf: the compiler
// can't check that one, and a "%d" given a double is undefined behaviour.
//
//   khy::formatf("%.1f ms of the %.1f ms frame", ms, 16.7)

#if defined(__MINGW32__)
// MinGW: plain "printf" means Microsoft's msvcrt rules (no %zu, %lld); the build uses the C99 printf
// (__USE_MINGW_ANSI_STDIO=1 in CMakeLists.txt), so check against GNU rules.
#define KHY_PRINTF(formatIndex, firstArgument) __attribute__((format(gnu_printf, formatIndex, firstArgument)))
#elif defined(__GNUC__) || defined(__clang__)
#define KHY_PRINTF(formatIndex, firstArgument) __attribute__((format(printf, formatIndex, firstArgument)))
#else
#define KHY_PRINTF(formatIndex, firstArgument)
#endif

namespace khy {

// Formats like printf into a std::string, checked by the compiler.
KHY_PRINTF(1, 2) std::string formatf(const char* format, ...);

} // namespace khy
