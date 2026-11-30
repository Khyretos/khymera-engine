# macOS, iPhone and iPad

Khymera games run on Apple's systems through **MoltenVK**, Khronos' Vulkan on
Metal (Apache-2.0). Apple has no Vulkan of its own, and the engine renders
with Vulkan everywhere, so each game carries MoltenVK in its bundle. Nothing
else changes for a game: the same code, shaders and scripts.

Everything here is free: Xcode, the Vulkan SDK, ad-hoc signing and running
on your own Mac or iPhone. Signing for downloads that open without a
warning (notarising) and the App Store need a paid Apple developer account:
future work, like the consoles.

## Building on a Mac

You need Xcode's command line tools (`xcode-select --install`), CMake,
Ninja and glslang (`brew install cmake ninja glslang`), and MoltenVK:
either LunarG's Vulkan SDK for macOS (with `VULKAN_SDK` set, which also
gives validation layers) or `brew install molten-vk`.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The macOS CI job (`.forgejo/workflows/macos.yml`, an Intel MacBook Air)
does the same and runs the unit tests on MoltenVK. FEMFX is x86 only:
Apple Silicon builds use Jolt for physics (`-DKHY_ENABLE_FEMFX=OFF`, the
default).

From the build folder a game runs with the SDK's Vulkan (`build/bin/games/khy_demo`;
`DYLD_FALLBACK_LIBRARY_PATH=$VULKAN_SDK/lib` when it isn't found).

## A game as an .app

```sh
tools/packaging/macos_app.sh --bin build/bin --game khy_demo --out dist --name "KK Demo"
```

makes `dist/KK Demo.app`:

| In the bundle | What |
|---|---|
| `Contents/MacOS/khy_demo` | the game |
| `Contents/Frameworks/libMoltenVK.dylib` | Vulkan, from the SDK or Homebrew (`--moltenvk` picks another) |
| `Contents/Frameworks/*.dylib` | the build's own libraries (RmlUi, spdlog), found through the `@executable_path/../Frameworks` rpath |
| `Contents/Resources/` | shaders, assets, scripts: everything `bin/` holds but programs. `SDL_GetBasePath()` points the game here |
| `Contents/Resources/AppIcon.icns` | `games/<game>/icon.icns`, else the engine's (`assets/branding/khymera-engine.icns`) |
| `Contents/Info.plist` | name, id (`com.kreativekompas.<game>`), version, macOS 11+, microphone text for voice chat |

The script signs the bundle ad hoc (`codesign -s -`): enough to start on
the Mac that made it and on Apple Silicon. On another Mac it is a
download from an unknown developer: right-click it and choose **Open**
the first time.

`tools/packaging/package.sh --platform macos [--arch arm64]` packs the
demos as on Linux, plus `lib/libMoltenVK.dylib` (the programs find it in
`../lib`) and **KK Engine
Demo.app** to double-click; players need no Vulkan SDK.

`tools/packaging/macos/make_icns.py out.icns a-128.png a-256.png a-512.png a-1024.png`
makes a game's icon from PNGs on any OS (no `iconutil` needed).

## How a game finds Vulkan

Before the window opens (`khy::Window`, `khy/VulkanLibrary.h`), the game
looks for Vulkan in its own bundle, best first:

1. `Contents/Frameworks/libvulkan.1.dylib` (the Vulkan loader, if a build ships it)
2. `Contents/Frameworks/libMoltenVK.dylib`, or `MoltenVK.framework`
3. `libvulkan.1.dylib` or `libMoltenVK.dylib` next to the game (a plain folder)
4. `../lib/libvulkan.1.dylib` or `../lib/libMoltenVK.dylib` (a build or download sorted by kind: the game in `games/`, the library in `lib/`)

and on iOS `Frameworks/MoltenVK.framework`. When none is there, the
system's Vulkan answers as before (the SDK's loader on a developer's Mac,
the driver's loader on Linux and Windows). `KHY_VULKAN_LIBRARY=<file>`
takes that file instead, on any OS (a developer switch; the log says
`Vulkan from <file>`).

Then the instance asks for **portability drivers**
(`VK_KHR_portability_enumeration`): since loader 1.3.216 the Vulkan loader
hides MoltenVK from programs that don't, so with a current SDK a game
would find no GPU. The device turns on `VK_KHR_portability_subset`, as MoltenVK
requires, and the log lists what MoltenVK leaves out of Vulkan (`portability
driver ...; it leaves out: ...`). The engine uses none of those today, so a
new use shows up there first when a Mac draws something wrong.

What MoltenVK has and hasn't, and what the engine does about it:

| | On a Mac | The engine |
|---|---|---|
| Ray query (ray-traced shadows, reflections) | no | shadows run on the software rays (ENG-F86, compute BVH); reflections and refraction stay off |
| BC textures | Apple Silicon and Intel Macs: yes; iPhone: no (ASTC) | picks what the GPU has (ENG-F60) |
| Geometry and tessellation shaders | no / partly | not used |
| Depth `D24S8` | not on Apple Silicon | `D32S8` is tried first |
| Retina | yes | the swapchain is in pixels (`SDL_WINDOW_HIGH_PIXEL_DENSITY`) |

## iPhone and iPad

An iOS game is an `.app` made by Xcode. Free with Xcode: the simulator, and
your own iPhone with a free Apple ID (apps signed that way run for 7 days).

```sh
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
    -DKHY_ENABLE_TESTS=OFF -DKHY_ENABLE_BENCHMARKS=OFF -DKHY_ENABLE_VALIDATION=OFF \
    -DKHY_IOS_MOLTENVK=$VULKAN_SDK/../iOS/lib/MoltenVK.xcframework/ios-arm64_x86_64-simulator/MoltenVK.framework
cmake --build build-ios --config Release --target khy_demo -- -sdk iphonesimulator
```

(`KHY_IOS_MOLTENVK` is a dynamic `MoltenVK.framework`: the simulator slice
for the simulator, `ios-arm64` for a phone. The SDK's folder layout differs
between versions: look for `MoltenVK.xcframework`.)

What `khy_add_game` does on iOS (`build-setup/cmake/ios.cmake`):

- The game is an `.app` with `tools/packaging/ios/Info.plist.in` (iPhone
  and iPad, full screen, both orientations, iOS 15+, microphone text).
- UIKit has to start an iOS app, so SDL owns `main()`. The game's own
  `int main()` (or `int main(int argc, char** argv)`) is renamed
  `khy_game_main` in its file only, and a generated entry file
  (`tools/packaging/ios/ios_main.cpp.in`) hands it to SDL. No game code
  changes. A game must have exactly one file with `int main(` at the start
  of a line.
- After the build, `tools/packaging/ios/fill_bundle.cmake` copies the game's
  folders (shaders, assets, scripts...) to the bundle's top, where
  `SDL_GetBasePath()` points on iOS, and MoltenVK to `Frameworks/`.

The `ios` hardware target (no shadows, 75% render scale, 30 fps,
larger UI; [PLATFORMS.md](PLATFORMS.md)) is picked on iPhones and iPads.

## Not done yet

- **Tried on one Mac so far** (2026-11-01: a 2018 Intel MacBook Air, UHD 617,
  macOS 14, Vulkan SDK 1.4.363): the build, the unit tests, `khy_demo` from
  the build folder and as `KK Demo.app` with only its own MoltenVK (no SDK
  settings). MoltenVK leaves out `pointPolygons, samplerMipLodBias,
  tessellationIsolines, tessellationPointMode`; software rays are on and
  their self-test passes; 0 validation errors. Apple Silicon and the
  iPhone/iPad build in Xcode are still untried.
- Signed and notarised downloads, TestFlight and the App Store: a paid Apple
  developer account.
- Asset catalogs for iOS icons (the bundle has `AppIcon.png` only), a
  launch storyboard, Game Center.
- FEMFX on Apple Silicon (its AVX code, like Android: G11).
