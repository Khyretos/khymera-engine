// khy links FSR 2.2 and FSR 3.1 into one engine, and both ship a Vulkan
// backend with functions of the same names (but other types behind them).
// khy's build of the FSR 3.1 side renames its copies, so each library
// calls its own. Force-included into khy_fsr3 (see CMakeLists.txt) and
// included before the SDK headers in engine/src/Fsr3Upscaler.cpp.
// A new clash shows as a duplicate in:
//   comm -12 <(nm -g --defined-only libkhy_fsr2.a | ...) <(... libkhy_fsr3.a ...)
#pragma once
// SDK 2.x: its API header marks functions __declspec(dllexport); a no-op off MSVC
// (here, because this header is what the engine includes before the SDK's).
#if !defined(_MSC_VER) && !defined(__declspec)
#define __declspec(x)
#endif
#define ffxAssertReport khyFfx3AssertReport
#define ffxAssertSetPrintingCallback khyFfx3AssertSetPrintingCallback
#define ffxGetCommandListVK khyFfx3GetCommandListVK
#define ffxGetDeviceVK khyFfx3GetDeviceVK
#define addBarrier khyFfx3AddBarrier
#define flushBarriers khyFfx3FlushBarriers
#define setVKObjectName khyFfx3SetVKObjectName
#define findMemoryTypeIndex khyFfx3FindMemoryTypeIndex
#define getVKAccessFlagsFromResourceState khyFfx3GetVKAccessFlagsFromResourceState
#define getVKImageLayoutFromResourceState khyFfx3GetVKImageLayoutFromResourceState
#define getVKImageUsageFlagsFromResourceUsage khyFfx3GetVKImageUsageFlagsFromResourceUsage
#define getVKPipelineStageFlagsFromResourceState khyFfx3GetVKPipelineStageFlagsFromResourceState
