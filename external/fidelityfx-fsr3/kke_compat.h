// kke's build of the FidelityFX SDK (FSR 3.1) on GCC and Clang (force-included, see CMakeLists.txt):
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
#include <cmath>  // the backend uses log2 and floor unqualified
#include <cstdio>
#include <string>
// Newer MinGW-w64 headers (MSYS2) already declare these secure functions and their template overloads.
#if !(defined(__MINGW32__) && defined(_CRT_SECURE_CPP_OVERLOAD_SECURE_NAMES) && _CRT_SECURE_CPP_OVERLOAD_SECURE_NAMES)
template <size_t N>
inline int wcscpy_s(wchar_t (&dest)[N], const wchar_t* src) {
    wcsncpy(dest, src, N - 1);
    dest[N - 1] = L'\0';
    return 0;
}
inline int wcscpy_s(wchar_t* dest, size_t n, const wchar_t* src) {
    if (n == 0) return 1;
    wcsncpy(dest, src, n - 1);
    dest[n - 1] = L'\0';
    return 0;
}
inline int strcpy_s(char* dest, size_t n, const char* src) {
    if (n == 0) return 1;
    strncpy(dest, src, n - 1);
    dest[n - 1] = '\0';
    return 0;
}
template <size_t N, typename... A>
inline int sprintf_s(char (&dest)[N], const char* fmt, A... args) {
    return snprintf(dest, N, fmt, args...);
}
template <typename... A>
inline int sprintf_s(char* dest, size_t n, const char* fmt, A... args) {
    return snprintf(dest, n, fmt, args...);
}
#endif
#endif
#include "kke_names.h"
#include <FidelityFX/host/ffx_util.h> // FFX_UNUSED, which ffx_message.cpp uses without including
