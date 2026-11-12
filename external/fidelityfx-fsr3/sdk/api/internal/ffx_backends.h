// kke: this replaces AMD's ffx_backends.h. Theirs pulls in the "provider" layer of the
// DLL-based FSR API (ffx_provider.h, ffx_api.cpp), which is not complete in the published
// source and which kke does not use: the engine talks to the components directly
// (ffxFsr3UpscalerContextCreate and so on) with the Vulkan backend's FfxInterface.
// The components need two things from the original, declared here and answered by the
// Vulkan backend in kke_backends.cpp.
#pragma once
#include "../include/ffx_api.h"
#include "../include/ffx_api_types.h"
#include "ffx_internal_types.h"
#include "ffx_interface.h"

FfxErrorCode GetResourceSizeFromDescription(FfxDevice device, const FfxCreateResourceDescription* createResourceDescription, uint64_t* sizeInBytes,
                                            uint64_t* alignment = nullptr);

FfxErrorCode GetBackendContextGpuMemoryUsage(FfxDevice device, size_t contextCount, uint64_t* byteCount);
