# Drop-in vendor upscalers (task 129)

Khymera's default upscaler is FSR 3.1 (open). A developer who is licensed for a closed upscaler (FSR 4, DLSS, XeSS) can add it
without changing the engine: write a small shim library around the vendor's SDK and drop it in `<game>/upscalers/`.

- The interface is plain C: `engine/include/khy/UpscalerPlugin.h`. The shim exports `khy_upscaler_info`, `khy_upscaler_create`,
  `khy_upscaler_dispatch` and `khy_upscaler_destroy`.
- **Nothing loads these libraries yet.** Loading one runs its code, and a project from someone else may bring any file, so the
  editor doesn't look in the folder by itself. Loading comes back together with picking a plug-in, behind a button.
- `khy::scanUpscalerPlugins(folder)` (engine/include/khy/UpscalerPlugins.h) loads and lists every `.so`, `.dll` or `.dylib` in the
  folder and logs one line each: found, skipped (with the reason: wrong ABI, not Vulkan, no `khy_upscaler_info`) or failed to load.
- No folder, or no file: nothing changes. No vendor code or shim is in this repository, and nothing here is needed to build or run.
- The developer brings the vendor files and accepts the vendor's licence; the engine redistributes none of them.

What each vendor offers on Vulkan, and what could not be confirmed, is in `research/vendor-upscalers.md` (FSR 4: Vulkan through AMD's
FSR SDK 2.4; DLSS and XeSS: see the page, the Vulkan route and licence terms need checking in the vendors' own guides).

## Status
Slice 1: the interface, the loader, tests with stand-in shims. Not yet: picking a plug-in in Settings and running its
`dispatch` in the frame (needs a real shim on a real GPU, so it waits for the PC and the developer's own SDK files).
