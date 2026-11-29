// Platform-specific half of khy/BenchmarkReport.h: machine description and
// process memory. Kept apart from BenchmarkReport.cpp so the pure part
// stays trivially unit-testable.
#include "khy/BenchmarkReport.h"
#include "khy/HardwareTarget.h"
#include "khy/Platform.h"
#include "GpuInfo.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#define KHY_HAS_CPUID 1
#endif
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif

#ifndef KHY_BUILD_TYPE
#define KHY_BUILD_TYPE "unknown"
#endif
#ifndef KHY_VERSION_NAME
#define KHY_VERSION_NAME "dev"
#endif
#ifndef KHY_GIT_COMMIT
#define KHY_GIT_COMMIT "unknown"
#endif

namespace khy {

namespace {

std::string cpuModel() {
#if defined(KHY_HAS_CPUID)
    // The CPUID "brand string" (leaves 0x80000002..4): the same name the
    // OS shows, on every x86 OS, with no platform API needed.
    unsigned int regs[12] = {};
#if defined(_MSC_VER)
    int r[4];
    __cpuid(r, 0x80000000);
    if (static_cast<unsigned>(r[0]) >= 0x80000004u) {
        for (int i = 0; i < 3; ++i) { __cpuid(r, 0x80000002 + i); std::memcpy(regs + i * 4, r, 16); }
    }
#else
    unsigned int a, b, c, d;
    if (__get_cpuid(0x80000000, &a, &b, &c, &d) && a >= 0x80000004u) {
        for (unsigned i = 0; i < 3; ++i) {
            __get_cpuid(0x80000002 + i, &a, &b, &c, &d);
            regs[i * 4 + 0] = a; regs[i * 4 + 1] = b; regs[i * 4 + 2] = c; regs[i * 4 + 3] = d;
        }
    }
#endif
    std::string s(reinterpret_cast<const char*>(regs), sizeof(regs));
    s = s.c_str();
    size_t first = s.find_first_not_of(' ');
    if (first != std::string::npos && !s.empty()) return s.substr(first);
#endif
#if defined(__linux__)
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0 || line.rfind("Model", 0) == 0) {
            size_t colon = line.find(':');
            if (colon != std::string::npos) return line.substr(colon + 2);
        }
    }
#endif
#if defined(__APPLE__)
    // Apple Silicon has no CPUID: the kernel names the chip ("Apple M2").
    char brand[256] = {};
    size_t size = sizeof(brand) - 1;
    if (sysctlbyname("machdep.cpu.brand_string", brand, &size, nullptr, 0) == 0 && brand[0]) return brand;
#endif
    return "unknown";
}

} // namespace

std::string hostNameForFileName() { return platform::hostName(); }

double peakResidentMemoryMb() { return platform::peakResidentMemoryMb(); }

std::vector<BenchmarkReport::KeyValue> collectSystemInfo(void* gpu) {
    std::vector<BenchmarkReport::KeyValue> info;
    info.emplace_back("os", SDL_GetPlatform());
    info.emplace_back("os_version", platform::osVersion());
    info.emplace_back("platform_backend", platform::backendName());
    info.emplace_back("hardware_target", detectHardwareTarget().target->name);
    info.emplace_back("host", hostNameForFileName());
    info.emplace_back("cpu", cpuModel());
    info.emplace_back("cpu_logical_cores", std::to_string(SDL_GetNumLogicalCPUCores()));
    info.emplace_back("cpu_usable_cores", std::to_string(platform::usableCpuCount()));
    info.emplace_back("ram_mb", std::to_string(SDL_GetSystemRAM()));
    if (gpu) appendGpuInfo(info, gpu);
    if (SDL_WasInit(SDL_INIT_VIDEO)) {
        if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())) {
            char display[64];
            if (mode->refresh_rate > 0.0f)
                std::snprintf(display, sizeof(display), "%dx%d @ %.0f Hz", mode->w, mode->h, static_cast<double>(mode->refresh_rate));
            else
                std::snprintf(display, sizeof(display), "%dx%d", mode->w, mode->h);
            info.emplace_back("display", display);
        }
    }
    info.emplace_back("engine_version", KHY_VERSION_NAME);
    info.emplace_back("engine_commit", KHY_GIT_COMMIT);
    info.emplace_back("build_type", KHY_BUILD_TYPE);
#if defined(__clang__)
    info.emplace_back("compiler", std::string("clang ") + __clang_version__);
#elif defined(__GNUC__)
    info.emplace_back("compiler", std::string("gcc ") + __VERSION__);
#elif defined(_MSC_VER)
    info.emplace_back("compiler", "msvc " + std::to_string(_MSC_VER));
#endif
    return info;
}

} // namespace khy
