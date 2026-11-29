// khy: the two backend questions the FSR components ask (sdk/api/internal/ffx_backends.h),
// answered by the Vulkan backend. AMD's ffx_backends_vk.cpp does the same, next to the
// provider plumbing khy leaves out.
#include "sdk/api/internal/ffx_backends.h"
#include "sdk/backend/vk/ffx_vk.h"

FfxErrorCode GetResourceSizeFromDescription(FfxDevice device, const FfxCreateResourceDescription* createResourceDescription, uint64_t* sizeInBytes,
                                            uint64_t* alignment) {
    return ffxGetResourceSizeFromDescriptionVK(device, createResourceDescription, sizeInBytes, alignment);
}

FfxErrorCode GetBackendContextGpuMemoryUsage(FfxDevice device, size_t contextCount, uint64_t* byteCount) {
    return ffxGetBackendContextGpuMemoryUsageVK(device, contextCount, byteCount);
}
