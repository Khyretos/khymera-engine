// A stand-in for a vendor shim: speaks khy/UpscalerPlugin.h and nothing else (task 129 tests). Built as a module by tests/CMakeLists.txt.
#include "khy/UpscalerPlugin.h"

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

#ifndef FAKE_ABI
#define FAKE_ABI KHY_UPSCALER_ABI_VERSION
#endif
#ifndef FAKE_APIS
#define FAKE_APIS KHY_UPSCALER_API_VULKAN
#endif

extern "C" {
EXPORT const KhyUpscalerPluginInfo* khy_upscaler_info(void) {
    static const KhyUpscalerPluginInfo info{ FAKE_ABI, "Fake Vendor SR", "Khymera tests", "0.0", FAKE_APIS };
    return &info;
}
EXPORT int khy_upscaler_create(const KhyUpscalerDevice*) { return 0; }
EXPORT int khy_upscaler_dispatch(const KhyUpscalerFrame*) { return 0; }
EXPORT void khy_upscaler_destroy(void) {}
}
