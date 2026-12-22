#pragma once
// Drop-in vendor upscalers (task 129). A developer who is licensed for a closed upscaler (FSR 4, DLSS, XeSS)
// writes a small shim library around the vendor's SDK, implementing this C interface, and drops it in the
// game's upscalers/ folder. khy::scanUpscalerPlugins loads and lists it; nothing calls that yet, since a project
// from someone else must not run its libraries by being opened. No vendor code and no shim lives in this repository; without a plug-in nothing changes and FSR 3.1
// stays the default. The interface is plain C so any compiler can build a shim.
//
// A plug-in library exports (extern "C"):
//   const KhyUpscalerPluginInfo* khy_upscaler_info(void);        // required: who it is, which ABI it speaks
//   int  khy_upscaler_create(const KhyUpscalerDevice* device);    // optional until the plug-in is picked; 0 = ok
//   int  khy_upscaler_dispatch(const KhyUpscalerFrame* frame);    // records the upscale into frame->commandBuffer
//   void khy_upscaler_destroy(void);

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KHY_UPSCALER_ABI_VERSION 1u

// Which graphics APIs the plug-in can run on (bit mask).
#define KHY_UPSCALER_API_VULKAN 1u
#define KHY_UPSCALER_API_D3D12 2u

typedef struct KhyUpscalerPluginInfo {
    uint32_t abiVersion;  // KHY_UPSCALER_ABI_VERSION the plug-in was built against; the engine skips others
    const char* name;     // shown in Settings, e.g. "FSR 4 (SDK 2.4)"
    const char* vendor;   // "AMD", "NVIDIA", "Intel" ...
    const char* version;  // the vendor SDK's version, for the log
    uint32_t apis;        // KHY_UPSCALER_API_* bits; the engine uses only plug-ins with KHY_UPSCALER_API_VULKAN
} KhyUpscalerPluginInfo;

// Vulkan handles are passed as opaque 64-bit values so this header needs no Vulkan headers.
typedef struct KhyUpscalerDevice {
    uint64_t instance, physicalDevice, device, queue;
    uint32_t queueFamily;
    uint32_t renderWidth, renderHeight; // the size the scene is drawn at
    uint32_t outputWidth, outputHeight; // the size it is brought up to
} KhyUpscalerDevice;

typedef struct KhyUpscalerFrame {
    uint64_t commandBuffer;
    uint64_t colorView, depthView, motionView, outputView; // VkImageView handles
    float jitterX, jitterY;                                // pixels
    float nearPlane, farPlane, fovY;                       // the camera
    float deltaSeconds;
    float exposure;                                        // pre-exposure, 1 if none
    uint32_t reset;                                        // 1 on a camera cut: drop the history
} KhyUpscalerFrame;

#ifdef __cplusplus
}
#endif
