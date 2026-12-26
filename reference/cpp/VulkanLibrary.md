# khy/VulkanLibrary.h

Where a game loads Vulkan from (P3, docs/MACOS.md). On a desktop with a driver the system's loader answers (volk finds it). A Mac has no Vulkan of its own: a game takes MoltenVK (Vulkan on Metal, Apache-2.0) from its own bundle, or the LunarG SDK's loader when there is none in the bundle.

- `enum class VulkanLibraryPlatform : uint8_t`: Where a game loads Vulkan from (P3, docs/MACOS.md). On a desktop with a driver the system's loader answers (volk finds it). A Mac has no Vulkan of its own: a game takes MoltenVK (Vulkan on Metal, Apache-2.0) from its own bundle, or the LunarG SDK's loader when there is none in the bundle.
- `std::vector<std::string> vulkanLibraryCandidates(const std::string& basePath, const std::string& override, VulkanLibraryPlatform platform)`: The files to try, best first, before the system's own search. `basePath` is SDL_GetBasePath(): Contents/Resources/ inside a macOS .app, the .app itself on iOS, the executable's folder otherwise. `override` (KHY_VULKAN_LIBRARY, any platform) is the only candidate when set.
- `VulkanLibraryPlatform vulkanLibraryPlatform()`: This build's platform.
