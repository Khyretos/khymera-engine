#include "khy/UpscalerPlugins.h"
#include "khy/UpscalerPlugin.h"

#include "khy/Log.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace khy {

namespace {

namespace fs = std::filesystem;

bool isLibrary(const fs::path& p) {
    std::string e = p.extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e == ".so" || e == ".dll" || e == ".dylib";
}

} // namespace

std::vector<UpscalerPluginFound> scanUpscalerPlugins(const std::string& folder) {
    std::vector<UpscalerPluginFound> out;
    auto log = log::get("Upscaler");
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec)) return out;
    std::vector<fs::path> files;
    for (const fs::directory_entry& e : fs::directory_iterator(folder, ec))
        if (e.is_regular_file(ec) && isLibrary(e.path())) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        UpscalerPluginFound f;
        f.path = file.string();
#if defined(_WIN32)
        HMODULE lib = LoadLibraryA(f.path.c_str());
        const auto symbol = [&](const char* n) { return lib ? reinterpret_cast<void*>(GetProcAddress(lib, n)) : nullptr; };
#else
        void* lib = dlopen(f.path.c_str(), RTLD_NOW | RTLD_LOCAL);
        const auto symbol = [&](const char* n) { return lib ? dlsym(lib, n) : nullptr; };
#endif
        if (!lib) {
            f.why = "the library did not load (a missing vendor file or the wrong platform)";
            log->warn("upscaler plug-in {}: {}", f.path, f.why);
            out.push_back(std::move(f));
            continue;
        }
        using InfoFn = const KhyUpscalerPluginInfo* (*)();
        const InfoFn info = reinterpret_cast<InfoFn>(symbol("khy_upscaler_info"));
        const KhyUpscalerPluginInfo* i = info ? info() : nullptr;
        if (!i) {
            f.why = "it has no khy_upscaler_info, so it is not an upscaler plug-in";
        } else {
            f.name = i->name ? i->name : "";
            f.vendor = i->vendor ? i->vendor : "";
            f.version = i->version ? i->version : "";
            if (i->abiVersion != KHY_UPSCALER_ABI_VERSION)
                f.why = "built for plug-in ABI " + std::to_string(i->abiVersion) + ", the engine speaks " + std::to_string(KHY_UPSCALER_ABI_VERSION);
            else if (!(i->apis & KHY_UPSCALER_API_VULKAN))
                f.why = "it does not run on Vulkan (this engine's renderer)";
            else
                f.usable = true;
        }
        // Only the info was needed to list it; the plug-in is loaded again when it is picked.
#if defined(_WIN32)
        FreeLibrary(lib);
#else
        dlclose(lib);
#endif
        if (f.usable) log->info("upscaler plug-in found: {} ({}, SDK {}) in {}", f.name, f.vendor, f.version, f.path);
        else log->warn("upscaler plug-in {} not used: {}", f.path, f.why);
        out.push_back(std::move(f));
    }
    return out;
}

} // namespace khy
