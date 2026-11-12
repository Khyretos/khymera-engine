// kke links FSR 2.2 and FSR 3.1 into one engine, and both ship a Vulkan
// backend with functions of the same names (but other types behind them).
// kke's build of the FSR 3.1 side renames its copies, so each library
// calls its own. Force-included into kke_fsr3 (see CMakeLists.txt) and
// included before the SDK headers in engine/src/Fsr3Upscaler.cpp.
// A new clash shows as a duplicate in:
//   comm -12 <(nm -g --defined-only libkke_fsr2.a | ...) <(... libkke_fsr3.a ...)
#pragma once
// SDK 2.x: its API header marks functions __declspec(dllexport); a no-op off MSVC
// (here, because this header is what the engine includes before the SDK's).
#if !defined(_MSC_VER) && !defined(__declspec)
#define __declspec(x)
#endif
#define ffxAssertReport kkeFfx3AssertReport
#define ffxAssertSetPrintingCallback kkeFfx3AssertSetPrintingCallback
#define ffxGetCommandListVK kkeFfx3GetCommandListVK
#define ffxGetDeviceVK kkeFfx3GetDeviceVK
#define addBarrier kkeFfx3AddBarrier
#define flushBarriers kkeFfx3FlushBarriers
#define setVKObjectName kkeFfx3SetVKObjectName
#define findMemoryTypeIndex kkeFfx3FindMemoryTypeIndex
#define getVKAccessFlagsFromResourceState kkeFfx3GetVKAccessFlagsFromResourceState
#define getVKImageLayoutFromResourceState kkeFfx3GetVKImageLayoutFromResourceState
#define getVKImageUsageFlagsFromResourceUsage kkeFfx3GetVKImageUsageFlagsFromResourceUsage
#define getVKPipelineStageFlagsFromResourceState kkeFfx3GetVKPipelineStageFlagsFromResourceState
