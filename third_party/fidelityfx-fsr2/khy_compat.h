// khy's build of FSR 2 on GCC and Clang (force-included, see CMakeLists.txt):
// the few MSVC names AMD's sources use, and volk for the instance-level
// Vulkan calls its backend makes directly.
#pragma once
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include <volk.h>

#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif
#ifdef __cplusplus
#include <codecvt>
#include <locale> // std::wstring_convert (the backend includes only <codecvt>)
#include <string>
// Newer MinGW-w64 headers (MSYS2) already declare this template overload.
#if !(defined(__MINGW32__) && defined(_CRT_SECURE_CPP_OVERLOAD_SECURE_NAMES) && _CRT_SECURE_CPP_OVERLOAD_SECURE_NAMES)
template <size_t N>
inline int wcscpy_s(wchar_t (&dest)[N], const wchar_t* src) {
    wcsncpy(dest, src, N - 1);
    dest[N - 1] = L'\0';
    return 0;
}
#endif
#endif
