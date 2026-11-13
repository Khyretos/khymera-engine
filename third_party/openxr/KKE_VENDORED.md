# OpenXR loader, vendored

From <https://github.com/KhronosGroup/OpenXR-SDK> tag `release-1.1.65`
(commit 24a1f2b92d212501a2b1b8d30ffd53abf55fcfa8). Apache-2.0 OR MIT
(`LICENSE`, `LICENSES/`); its JsonCpp copy is MIT
(`src/external/jsoncpp/LICENSE`).

Kept unchanged: `include/openxr/` (the API headers), the loader
(`src/loader/*.cpp/.hpp/.h`), `src/common/`, the generated dispatch table
(`src/xr_generated_dispatch_table_core.*`) and JsonCpp's headers and
`src/lib_json`. Left out: the SDK's own CMake files and generators, the
Android JNI helpers (`android_utilities.*`, jnipp), the samples, tests and
API layers. `CMakeLists.txt` and this file are ours.

The loader finds the headset's runtime the usual way (`XR_RUNTIME_JSON`,
then `active_runtime.json` in the XDG config folders on Linux, the registry
on Windows), so SteamVR, Monado, WiVRn and Meta's PC runtime all work.

To update: copy the same folders from a newer tag, change the tag and
commit above, and run `kke_tests --gtest_filter='Xr*'` with Monado
(docs/XR.md "Testing without a headset").
