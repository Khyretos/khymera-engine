# khy/UpscalerPlugins.h

The loader for drop-in vendor upscalers (task 129; interface in khy/UpscalerPlugin.h).

- `struct UpscalerPluginFound`: What scanning one file found.
- `std::vector<UpscalerPluginFound> scanUpscalerPlugins(const std::string& folder)`: Looks in `folder` (the game's upscalers/ folder) for shared libraries (.so, .dll, .dylib), loads each just far enough to read khy_upscaler_info (loading runs the library's own start-up code, so only ever after the person asked for it, never because a project was opened), and reports one entry per file. A missing folder is not an error: it returns nothing. Every outcome is also logged as one line (found, skipped and why, failed to load). Never throws.
