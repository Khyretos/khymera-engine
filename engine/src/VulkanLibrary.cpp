#include "kke/VulkanLibrary.h"

#include <filesystem>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace kke {

std::vector<std::string> vulkanLibraryCandidates(const std::string& basePath, const std::string& override, VulkanLibraryPlatform platform) {
    if (!override.empty()) return { override };
    std::vector<std::string> out;
    if (basePath.empty()) return out;
    const std::filesystem::path base(basePath);
    auto add = [&](const std::filesystem::path& p) { out.push_back((base / p).lexically_normal().generic_string()); };
    switch (platform) {
    case VulkanLibraryPlatform::MacOS:
        // In a bundle: Contents/Frameworks, beside Contents/Resources. The
        // Vulkan loader first, when a build ships it (layers, several
        // drivers), then MoltenVK alone, which is a whole Vulkan by itself.
        add("../Frameworks/libvulkan.1.dylib");
        add("../Frameworks/libMoltenVK.dylib");
        add("../Frameworks/MoltenVK.framework/MoltenVK");
        // A plain folder (package.sh): next to the executable.
        add("libvulkan.1.dylib");
        add("libMoltenVK.dylib");
        // A build tree or a download sorted by kind (games/, demos/ ...):
        // the libraries are in lib/ beside them (docs/WHERE_IS_WHAT.md).
        add("../lib/libvulkan.1.dylib");
        add("../lib/libMoltenVK.dylib");
        break;
    case VulkanLibraryPlatform::IOS:
        add("Frameworks/MoltenVK.framework/MoltenVK");
        add("Frameworks/libMoltenVK.dylib");
        break;
    case VulkanLibraryPlatform::Other:
        break;
    }
    return out;
}

VulkanLibraryPlatform vulkanLibraryPlatform() {
#if defined(__APPLE__) && TARGET_OS_IPHONE
    return VulkanLibraryPlatform::IOS;
#elif defined(__APPLE__)
    return VulkanLibraryPlatform::MacOS;
#else
    return VulkanLibraryPlatform::Other;
#endif
}

} // namespace kke
