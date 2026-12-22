#pragma once
// The loader for drop-in vendor upscalers (task 129; interface in khy/UpscalerPlugin.h).

#include <string>
#include <vector>

namespace khy {

// What scanning one file found.
struct UpscalerPluginFound {
    std::string path;    // the library file
    std::string name;    // from the plug-in (empty when it could not be read)
    std::string vendor;
    std::string version;
    bool usable = false; // loaded, right ABI, runs on Vulkan
    std::string why;     // why it is not usable ("built for ABI 2, the engine speaks 1", "no Vulkan", ...)
};

// Looks in `folder` (the game's upscalers/ folder) for shared libraries (.so, .dll, .dylib), loads each just far
// enough to read khy_upscaler_info (loading runs the library's own start-up code, so only ever after the person asked for it, never
// because a project was opened), and reports one entry per file. A missing folder is not an error: it returns
// nothing. Every outcome is also logged as one line (found, skipped and why, failed to load). Never throws.
std::vector<UpscalerPluginFound> scanUpscalerPlugins(const std::string& folder);

} // namespace khy
