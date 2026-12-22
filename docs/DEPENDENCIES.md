# Dependencies and licences

Every piece of software, font and asset the Khymera Engine uses but
did not write itself, what it is for, and what its licence asks of the
engine and of **games you ship with it**.

> **Not legal advice.** This page is a careful plain-language reading of
> each licence, written so nobody is surprised. If money or a publisher
> contract depends on it, have a lawyer check the licence texts themselves
> (they are all in `THIRD_PARTY_LICENSES.txt` in every download).

## The short version

- **The engine is MIT** ([LICENSE](../LICENSE)). Everything it builds into a
  game is under a *permissive* licence too: MIT, BSD, zlib, Apache-2.0,
  the FreeType License, the SIL Open Font License, or public domain / CC0.
- **Nothing copyleft goes into a game.** No GPL or LGPL code is compiled into
  a Khymera game. (GPL tools such as GCC and Wine are used to *build* and
  *test*; using a GPL tool doesn't put its licence on what it produces.)
- **What those licences ask of you** comes down to one thing: ship their
  licence texts with your game. The release pipeline does that for you
  (`THIRD_PARTY_LICENSES.txt`, see [below](#what-ships-with-a-game)).
- **Not open source, and flagged below:** the optional Steam Audio module
  contains Intel's IPP under Intel's own licence, the Android NDK comes
  with Google's SDK terms, and the paid Synty art packs, which are never
  in the repository or a download.
- **Every new dependency must get a row here.** CI fails otherwise
  ([Adding a dependency](#adding-a-dependency)).
- **We use the version that gains the most, not simply the newest**
  ([Which version we use](#which-version-we-use)).

## Which version we use

For every library, compiler and tool the rule is: **the version that gives
the engine the most**, which is usually but not always the newest.

- **Measured, not assumed.** An update is built, every test runs, the
  benchmarks (`khy_bench`, `tools/benchmarks/profile.sh`) run before and after on
  the same machine, and files the library writes are compared byte for
  byte. An update that is slower or breaks something waits, with the
  reason written down, until it doesn't.
- **Newer instruction sets are fine.** We build for CPUs with AVX2 because
  that is where the speed is. CPUs without it are not supported by our
  builds; [PLATFORMS.md](PLATFORMS.md#cpus-without-avx2) says how a
  developer rebuilds the engine for them.
- **The same for the compiler.** Release builds are to use the compiler
  and settings that make the engine fastest. Link-time optimisation (LTO) is
  now an option, `-DKHY_ENABLE_LTO=ON` (task 112), and the optimised hardware
  presets (`everything-release`, `steam-deck`, `handheld-pc`, `low-end-pc`)
  turn it on; Debug builds, the web export, the Android presets, Jolt (its own
  switch), the hot-reload libraries and `khy_cpu_check` stay without it. The
  release builds that CI and the release workflow make are still GCC 13 without
  it until the PC has timed it and the link warnings are settled; moving the
  compiler to GCC 16 is planned work. Measured on the same code and
  machine (45 benchmarks, median of 5 runs each): GCC 16 runs the engine about
  4% faster than GCC 13, and GCC 16 with link-time optimisation about 8%
  faster.
- **Older is a rebuild away.** Every version is pinned in one place:
  `CMakeLists.txt` for what CMake downloads, and a note for the copies in
  `third_party/` (`KHY_VENDORED.md` in most folders; FEMFX has `KHY_FORK.md`, SPIRV-Cross
  `README.khy`, Tracy only its row in the table below). Libraries that come from the system (the Vulkan SDK, and
  FreeType and PostgreSQL where the system has them) follow the system. So a game that must run on old hardware or an old system can pin an older
  version and rebuild. Renovate proposes new versions
  ([RENOVATE.md](RENOVATE.md)); a person merges them after the checks above.

## What ships with a game

When you build a download with `tools/packaging/package.sh` (what the
release workflow runs, [RELEASES.md](RELEASES.md)), the archive contains:

- `LICENSE.txt`: the engine's MIT licence.
- `THIRD_PARTY_LICENSES.txt`: the licence text of every library in the
  build, collected by `tools/packaging/third_party_licenses.sh` from the
  fetched sources (`build/_deps/*-src`), `third_party/FEMFX`, the fonts in
  `assets/fonts` and the notices in `third_party/LICENSES/`. Windows builds add the
  MinGW-w64 runtime notices, because that runtime is linked into every
  `.exe`. If FreeType is in the build, the file opens with the credit line
  the FreeType License asks for.

The dedicated-server Docker image (`build-setup/docker/server/Dockerfile`) carries the
same two files in `/opt/khy/`.

**If you ship a game another way** (Steam, itch.io, your own installer):
include those two files, or put their contents in your game's credits or
"licences" screen. That covers every attribution requirement below. Keep
them even for libraries whose licence doesn't strictly require it
(public-domain ones): it costs nothing and credits their authors.

## Built into every game

Fetched by CMake at configure time (`FetchContent`), pinned to the version
shown. "Key" is the name the dependency check looks for.

| Library | Key | Version | What it's for | Licence | What the licence asks |
|---|---|---|---|---|---|
| Vulkan-Headers | `vulkan_headers` | vulkan-sdk-1.4.363.0 | Vulkan API headers, only when no Vulkan SDK is installed | Apache-2.0 (a few files MIT) | Ship the licence text; note changes to their files |
| volk | `volk` | vulkan-sdk-1.4.363.0 | Loads Vulkan functions at run time | MIT | Keep the copyright notice |
| Vulkan Memory Allocator | `vma` | v3.5.0 | GPU memory management | MIT | Keep the copyright notice |
| SDL 3 | `SDL3` | release-3.4.20 | Windows, input, gamepads, audio devices | zlib | Nothing for binaries (don't misrepresent authorship; mark altered source) |
| GLM | `glm` | 1.0.3 | Vector and matrix maths | MIT (or the "Happy Bunny" MIT variant) | Keep the copyright notice |
| stb | `stb` | commit 9600522 (2026-11-12) | Image loading (`stb_image`), its zlib decoder for compressed Tiled maps, and `stb_vorbis` (Ogg Vorbis sound files, built beside miniaudio in `engine/src/backends/miniaudio/StbVorbis.c`) | MIT or public domain (Unlicense) | Nothing under the public-domain option |
| Dear ImGui | `imgui` | v1.93.0 | Developer debug panels | MIT | Keep the copyright notice |
| FreeType | `freetype`, `Freetype` | VER-2-15-0 when fetched; the system's on Linux | Font rendering for RmlUi | FreeType License (FTL), chosen over its GPL-2 option | Credit "portions copyright The FreeType Project" in the documentation (done at the top of `THIRD_PARTY_LICENSES.txt`) |
| zlib | `zlib` | v1.3.2, only where FreeType is built from source (Windows, Android) | Inflates the PNG pictures colour emoji are kept in, for libpng | zlib | Nothing for binaries (don't misrepresent authorship; mark altered source) |
| libpng | `libpng` | v1.6.59, only where FreeType is built from source (Windows, Android) | Lets FreeType read colour emoji (Noto Color Emoji's PNG glyphs); without it they don't load (task 139) | PNG Reference Library License v2 (libpng) | Keep the copyright and licence notice in the source; nothing for binaries |
| RmlUi | `rmlui` | 6.3 | Game UI (HTML/CSS-like menus and HUD) | MIT | Keep the copyright notice |
| HarfBuzz | `harfbuzz` (vendored in third_party/harfbuzz: its `src/`) | 15.1.0 | Text shaping for the game UI: Devanagari conjuncts, Thai marks, kerning (docs/LOCALIZATION.md "Fonts") | MIT ("Old MIT") | Keep the copyright notice (third_party/harfbuzz/COPYING) |
| RmlUi HarfBuzz font engine | `rmlui-harfbuzz` (vendored in third_party/rmlui-harfbuzz: RmlUi 6.3's `Samples/basic/harfbuzz` engine, adapted) | RmlUi 6.3 | The game UI's font engine: shapes each script run with HarfBuzz, falls back across fonts (engine/src/UiText.cpp) | MIT | Keep the copyright notice (third_party/rmlui-harfbuzz/LICENSE.txt) |
| RmlUi GL3 renderer | `rmlui-gl3` (vendored in third_party/rmlui-gl3: RmlUi 6.3's `Backends/RmlUi_Renderer_GL3` and its glad loader, adapted) | RmlUi 6.3 | The game UI's renderer on the GL tier (KHY_RENDERER=gl or gles; UiModule) | MIT | Keep the copyright notice (third_party/rmlui-gl3/LICENSE.txt) and say what changed (KHY_VENDORED.md) |
| AccessKit C bindings | `accesskit_c`, `accesskit-c` | 0.23.2 (its Cargo.lock pins the Rust crates it uses; built with `--locked`) | The game UI's tree for screen readers: AT-SPI on Linux, UI Automation on Windows, NSAccessibility on macOS (engine/src/AccessKitBridge.cpp, build-setup/cmake/accesskit.cmake). Only when cargo is installed (`KHY_ENABLE_ACCESSKIT`) | MIT OR Apache-2.0 (we take MIT); parts derived from Chromium (BSD-3) | Keep the copyright notices (its LICENSE-MIT and LICENSE.chromium) in the credits. Its Meson build files are LGPL-2.1; we do not use or ship them. The Rust crates it links in (pinned by its Cargo.lock) carry their own notices: AccessKit checks them with cargo-deny (its deny.toml allows only Apache-2.0, BSD-2/3, ISC, MIT and Zlib, plus Unicode-DFS-2016 for unicode-ident); tools/packaging/third_party_licenses.sh copies each built crate's notices into THIRD_PARTY_LICENSES.txt (tools/packaging/rust_licenses.py, which also fails on a licence outside that list) |
| Corrosion | `Corrosion`, `corrosion` | v0.6.1 | Builds AccessKit's Rust crate from CMake (build time only) | MIT | Nothing ships |
| nlohmann/json | `nlohmann_json` | v3.12.0 | JSON config and data files | MIT | Keep the copyright notice |
| spdlog (with its bundled fmt 12.1) | `spdlog` | v1.17.0 | Logging | MIT (fmt: MIT) | Keep both copyright notices |
| ufbx | `ufbx` | v0.25.0 | FBX model and animation import | MIT or public domain (Unlicense) | Nothing under the public-domain option |
| miniz | `miniz` | 3.1.2 | Unzipping a .zip dropped on the editor into the game (File > Import, khy/AssetImport.h): one file at a time, ZIP64 too, so any size works | MIT | Keep the copyright notice |
| libogg | `ogg` | v1.3.5 | The Ogg container under .opus sound files (opusfile) | BSD-3-Clause | Keep the copyright notice and licence text (THIRD_PARTY_LICENSES.txt) |
| opusfile | `opusfile` | commit 6dfd29e (2026-03-28): v0.12, the newest release, lacks fixes for damaged files | Playing .opus sound files (Ogg Opus) in the miniaudio backend; its four decoding files only, no HTTP streaming | BSD-3-Clause | Keep the copyright notice and licence text (THIRD_PARTY_LICENSES.txt) |
| libwebp | `libwebp` | v1.6.0 | Reading .webp pictures on import: the editor turns them into a PNG the engine draws (khy/AssetImport.h); decoder and demuxer only | BSD-3-Clause | Keep the copyright notice and licence text (THIRD_PARTY_LICENSES.txt) |
| dav1d | `dav1d` | 1.5.1 | Playing AV1 video in .webm files (khy/Video.h, the editor's video player); its C files compiled by build-setup/cmake/video.cmake without assembly, 8- and 10-bit | BSD-2-Clause | Keep the copyright notice and licence text (THIRD_PARTY_LICENSES.txt) |
| libwebm | `libwebm` | libwebm-1.0.0.32 | Reading .webm (Matroska) video files around the AV1 and Opus (mkvparser); mkvmuxer for writing them | BSD-3-Clause | Keep the copyright notice and licence text (THIRD_PARTY_LICENSES.txt) |
| SVT-AV1 | `svtav1` | v4.3.0 | Recording AV1 video (khy/Video.h `Recorder`: trailers and cutscenes), desktop builds only (`KHY_ENABLE_VIDEO_RECORDING`); built with its own CMake as a static library, with its assembly when NASM is there | BSD-3-Clause-Clear, with the Alliance for Open Media Patent License 1.0 | Keep the copyright notice, licence text and patent licence (THIRD_PARTY_LICENSES.txt); the patent licence ends for anyone who sues over AV1 patents |
| cgltf | `cgltf` (vendored in third_party/cgltf) | v1.15 | glTF 2.0 model and animation import | MIT | Keep its copyright notice (third_party/cgltf/LICENSE) |
| yaml-cpp | `yaml_cpp` | yaml-cpp-0.9.0 | YAML versions of every data file (`pack.yml`, `server.yml`, `settings.yml`, ...; khy/DataFile.h, docs/DATA_FILES.md) | MIT | Keep the copyright notice |
| meshoptimizer | `meshoptimizer` | v1.3 | Crowd LODs: welding and simplifying skinned characters (khy/MeshLod.h, the goblin horde) | MIT | Keep the copyright notice |
| Monocypher | `monocypher` | 4.0.3 | Signatures and hashing for sealed data, anti-cheat and Kreative DRM | BSD-2-Clause or CC0-1.0 | Nothing under the CC0 option |
| FlatBuffers | `flatbuffers` (vendored in third_party/flatbuffers: the header-only runtime) | v25.12.19 | Baked data: `.kkb` scenes read in place, verified first (khy_bakedata, docs/BAKING_DATA.md); header-only runtime, generated readers committed | Apache-2.0 | Ship the licence text (third_party/flatbuffers/LICENSE); note changes to their files: none (KHY_VENDORED.md) |
| tinybvh | `tinybvh` (vendored in third_party/tinybvh: the library headers) | commit 58439ef (1.9.2) | Software ray tracing without ray-tracing hardware: CPU builds of the compressed 8-wide BVH (CWBVH) and the refitted BVH that the compute shadow rays traverse (ENG-F86, engine/src/SoftwareBvh.cpp; engine/shaders/sw_rays.glsl ports its CWBVH kernel) | MIT | Keep the copyright notice (third_party/tinybvh/LICENSE); nothing changed, examples and kernels left out (KHY_VENDORED.md) |
| xatlas | `xatlas` | commit f700c77 | The lightmap unwrap for still levels: charts of every still mesh packed into one atlas (task 87, engine/src/Lightmap.cpp, docs/LIGHTMAPS.md) | MIT | Keep the copyright notice (fetched at build time, built unchanged, single-threaded) |
| HFSM2 | `hfsm2` (vendored in third_party/hfsm2: the one header) | 2.12.1, commit d286577 | Compile-time hierarchical state machines for engine or game C++ whose machine never changes shape; the engine's own data-driven `khy::fsm` (khy/StateMachine.h) is the main one, and a test checks the two agree (docs/STATE_MACHINES.md) | MIT | Keep the copyright notice (third_party/hfsm2/LICENSE); nothing changed (KHY_VENDORED.md) |
| luacheck | `luacheck` (vendored in third_party/luacheck: the checking modules only) | 1.2.0, commit 2f764bd | The Lua script checker's parser and the usual-slip rules (typo'd globals, unused locals, unreachable code); the engine's own rules sit on top (khy/LuaCheck.h, docs/LUA_CHECK.md). Built into the engine as byte arrays and run in a Lua state of its own | MIT | Keep the copyright notice (third_party/luacheck/LICENSE); two files changed so it reads Lua 5.5 syntax, listed in KHY_VENDORED.md |
| ImGuizmo | `imguizmo` (vendored in third_party/imguizmo: ImGuizmo.cpp/.h only; the `khy_imguizmo` library) | commit 5b473bc | The editor's move/rotate/scale handles in the scene view, drawn through ImGui (docs/EDITOR.md "The scene view") | MIT | Keep the copyright notice (third_party/imguizmo/LICENSE); nothing changed (KHY_VENDORED.md) |
| SIMDe | `simde` (vendored in third_party/simde: the x86 headers FEMFX uses) | v0.8.2 | AMD FEMFX on CPUs that aren't x86 (arm64 phones): the SSE/AVX2/FMA intrinsics built from NEON (third_party/FEMFX/amd_femfx/inc/Vectormath/khy_simd.h) | MIT (hedley.h: CC0-1.0) | Keep the copyright notice (third_party/simde/COPYING); nothing changed, only the headers FEMFX needs (KHY_VENDORED.md) |
| bc7enc | `bc7enc` (vendored in third_party/bc7enc) | commit f66c2e4 | BC7 texture compression (`khy_texcook`) and its decoder (GPUs without BC7; khy/TextureCompress.h) | MIT or public domain (Unlicense) | Nothing under the public-domain option |
| Tracy client | `tracy` (vendored in third_party/tracy) | v0.15.1 | Optional live profiler view of `khy::Profiler` zones, frames and plots (`-DKHY_ENABLE_TRACY=ON`, development builds only; docs/PROFILING.md "Tracy") | BSD-3-Clause | Keep the copyright notice; never in a shipped game (the build refuses it with KHY_SHIPPING) |
| Arm ASTC Encoder | `astcenc` (vendored in third_party/astcenc: the codec library) | 5.7.1 | ASTC texture compression (`khy_texcook --astc`) and its decoder (GPUs without ASTC; khy/TextureCompress.h, ENG-F60) | Apache-2.0 | Keep the licence (third_party/astcenc/LICENSE.txt) and say what changed: nothing, the CLI and tests left out (KHY_VENDORED.md) |
| SPIRV-Cross (Khronos) | `spirv-cross` (vendored in third_party/spirv-cross: the GLSL back end only) | vulkan-sdk-1.4.363.0 | The OpenGL / GLES backend turns the engine's SPIR-V into GLSL 330 / GLSL ES 300 when it makes a pipeline (khy/rhi/GlDevice.h, docs/plans/rhi.md R2) | Apache-2.0 (spirv.hpp, GLSL.std.450.h: MIT) | Keep the licences (third_party/spirv-cross/LICENSE, third_party/LICENSES/) and say what changed: nothing, only the files the GLSL back end needs (README.khy) |
| OpenXR loader | `openxr` (vendored in third_party/openxr: the Khronos loader, headers and its JsonCpp) | 1.1.65 | Talks to the headset's OpenXR runtime (SteamVR, Monado, WiVRn, Meta) for VR (khy/Xr.h, ENG-F20); built when `KHY_ENABLE_XR` is on | Apache-2.0 OR MIT; JsonCpp MIT | Ship the licence texts (third_party/openxr/LICENSE, src/external/jsoncpp/LICENSE); nothing changed, the SDK's build files, samples and Android helpers left out (KHY_VENDORED.md) |
| AMD FidelityFX Super Resolution 2.2 | `fidelityfx-fsr2` (vendored in third_party/fidelityfx-fsr2: the API and its Vulkan backend) | commit 1680d1e (FSR 2.2.1) | Temporal upscaling below render scale 1 (ENG-F14, engine/src/Fsr2Pass.cpp); its shader permutations are built with glslang by tools/fsr2/gen_permutations.py | MIT | Keep the copyright and licence notice (third_party/fidelityfx-fsr2/LICENSE.txt) |
| AMD FSR SDK, formerly FidelityFX SDK (FSR 3.1.6 upscaler and frame generation) | `fidelityfx-fsr3` (vendored in third_party/fidelityfx-fsr3: the FSR 3.1.6 upscaler, frame interpolation and optical flow, the SDK's Vulkan backend and shared code; the GLSL shader side is khy's own port, AMD ships HLSL only since 2.x) | 2.4.0 (commit 7539ae8) | Temporal upscaling below render scale 1, the auto default, and frame generation (ENG-F14, engine/src/Fsr3Upscaler.cpp, Fsr3FrameGen.cpp); its shader permutations are built with glslang by tools/fsr3/gen_permutations.py. FSR 4 in the same SDK is a signed Windows DLL for DirectX 12 only and is not used. Local changes and the update recipe: third_party/fidelityfx-fsr3/KHY_VENDORED.md | MIT | Keep the copyright and licence notice (third_party/fidelityfx-fsr3/LICENSE.txt) |
| miniaudio | `miniaudio` | 0.11.26 | Audio mixing and output | Public domain (Unlicense) or MIT-0 | Nothing |
| Lua | `lua` | 5.5.1 | Gameplay scripting (built as lua.org ships it: `LUA_COMPAT_GLOBAL` on, so `global` is a keyword only in a declaration; docs/SCRIPTING.md "Lua 5.5") | MIT | Keep the copyright notice |
| SQLite | `sqlite` | 3.55.0 | Built-in save and storage database | Public domain | Nothing |
| Recast & Detour (recastnavigation) | `recastnavigation` | v1.6.0 | Navigation meshes and path finding for the AI core (`khy::ai::NavMesh`, [AI.md](AI.md)) | zlib | Nothing for binaries (don't misrepresent authorship; mark altered source) |
| genann | `genann` | v1.1.1 | The small neural network behind teaching animals by example (`khy::ai::LearnedPolicy`, [AI.md](AI.md)) | zlib | Nothing for binaries (don't misrepresent authorship; mark altered source) |
| Poly Haven sky images | `polyhaven-skies` | 2K "pure sky" HDRIs, pinned by SHA-256 in `build-setup/cmake/skies.cmake` | The moods' image skies (`clear_day`, `sunset`, `night`, ...; [MOODS.md](MOODS.md)). Downloaded at configure time (`KHY_FETCH_SKIES`, on), copied to `assets/skies/`, not in the repository | CC0 (public domain) | Nothing (credited in each mood file and in [MOODS.md](MOODS.md)) |
| Box2D | `box2d` | v3.2.0 | 2D rigid bodies, joints and contacts for the 2D toolkit (`twod.rigid`, docs/TWO_D.md). Used through one file, engine/src/RigidWorld2D.cpp. Built with its own CMake as it comes (no local changes): single-threaded, the AVX2 solver picked at run time | MIT | Keep the copyright notice |
| Box3D | `box3d` (notice: `Box3D-MIT.txt`) | commit 31d0e313 (no release tags) | A second 3D physics library, off unless `-DKHY_ENABLE_BOX3D=ON`; fetched only, nothing includes it yet (the backend is task 228, `docs/BACKEND-MODULE-GUIDE.md`). Only `src/` and `include/` are built (no samples, tests, benchmarks or docs, so no sokol or ImGuizmo). C17; names start with `b3` | MIT (Erin Catto, 2026; copy in third_party/LICENSES/Box3D-MIT.txt) | Keep the copyright notice |
| Jolt Physics | `JoltPhysics` | v5.6.0 | Rigid bodies, collision, character controller, ragdolls (`KHY_ENABLE_JOLT`, on by default) | MIT | Keep the copyright notice |

## Optional modules

Each one is a CMake option; the default is in brackets.

| Library | Key | Version | Option | What it's for | Licence | What the licence asks |
|---|---|---|---|---|---|---|
| ENet | `enet` | v1.3.18 | `KHY_ENABLE_NET` [on] | Networking transport | MIT | Keep the copyright notice |
| Opus | `opus` | v1.6.1 | `KHY_ENABLE_VOICE` [on] | Voice chat codec | BSD-3-Clause, plus royalty-free patent licences from the codec's patent holders | Keep the notice; don't use the authors' names to promote your game |
| RNNoise | `rnnoise` | v0.2 | `KHY_ENABLE_VOICE` [on] | Microphone noise suppression | BSD-3-Clause | Keep the notice; no endorsement |
| RNNoise model | `rnnoise_model` (`media.xiph.org/rnnoise/models/rnnoise_data-0b50c45.tar.gz`, pinned by SHA-512) | 0b50c45 (the model of v0.2) | `KHY_ENABLE_VOICE` [on] | The trained weights RNNoise 0.2 needs, as C source: a regular and a "little" model (`KHY_RNNOISE_MODEL`) | BSD-3-Clause (the files carry no header of their own; they are RNNoise's generated source, distributed by Xiph for it and trained on public data, RNNoise's README) | As RNNoise |
| SpeexDSP | `speexdsp` | SpeexDSP-1.2.1 | `KHY_ENABLE_VOICE` [on] | Echo cancelling for voice chat | BSD-3-Clause | Keep the notice; no endorsement |
| hiredis | `hiredis` | v1.5.0 | `KHY_ENABLE_VALKEY` [on] | Storage on a Valkey/Redis server | BSD-3-Clause | Keep the notice; no endorsement |
| libpq | `PostgreSQL` | the system's (`libpq-dev`, `libpq5`) | `KHY_ENABLE_POSTGRES` [off] | Storage in PostgreSQL | PostgreSQL License (MIT-like) | Keep the notice. Linked from the system, not bundled |
| AMD FEMFX (our fork, vendored) | `FEMFX` | v0.1.0 + Khymera changes ([KHY_FORK.md](../third_party/FEMFX/KHY_FORK.md)) | `KHY_ENABLE_FEMFX` [off; on in releases] | Soft bodies, melting, fracture | MIT; contains Sony's vector-maths library under BSD-3-Clause (`NOTICES.txt`) | Keep both notices |
| Steam Audio | `steamaudio`, `ValveSoftware/steam-audio` | 4.8.1 (prebuilt SDK) | `KHY_ENABLE_STEAM_AUDIO` [off] | Measured-HRTF 3D audio for headphones | Apache-2.0; **the prebuilt library contains Intel IPP under the Intel Simplified Software License** (proprietary, redistribution allowed), plus FFTS, PFFFT, MySOFA (BSD) and Embree (Apache-2.0) | Ship its `LICENSE.md` and `THIRDPARTY.md` (the collector does). See [Things to watch](#things-to-watch) |

## Code, fonts and assets kept in this repository

| What | Key | Where | Licence | What the licence asks |
|---|---|---|---|---|
| Noto Sans (Regular, Bold, Italic) | `NotoSans-Regular.ttf`, `NotoSans-Bold.ttf`, `NotoSans-Italic.ttf` | `assets/fonts/`, shipped with the demos | SIL Open Font License 1.1 | Ship the licence text with the fonts ([NOTO-LICENSE.txt](../assets/fonts/NOTO-LICENSE.txt), in every download); don't sell the fonts on their own; a modified font needs a new name |
| Noto Color Emoji | `NotoColorEmoji.ttf` | `assets/fonts/`, shipped with the demos | SIL Open Font License 1.1 | Same as above |
| Noto Sans Arabic, Noto Sans Hebrew (Regular) | `NotoSansArabic-Regular.ttf`, `NotoSansHebrew-Regular.ttf` | `assets/fonts/`, shipped with every game (the Arabic and Hebrew translations, docs/LOCALIZATION.md) | SIL Open Font License 1.1 | Same as above ([NOTO-LICENSE.txt](../assets/fonts/NOTO-LICENSE.txt)) |
| Noto Sans Thai, Devanagari, Bengali, Gurmukhi, Gujarati, Oriya, Tamil, Telugu, Kannada, Malayalam, Sinhala (Regular) | `NotoSansThai-Regular.ttf`, `NotoSansDevanagari-Regular.ttf`, `NotoSansBengali-Regular.ttf`, `NotoSansGurmukhi-Regular.ttf`, `NotoSansGujarati-Regular.ttf`, `NotoSansOriya-Regular.ttf`, `NotoSansTamil-Regular.ttf`, `NotoSansTelugu-Regular.ttf`, `NotoSansKannada-Regular.ttf`, `NotoSansMalayalam-Regular.ttf`, `NotoSansSinhala-Regular.ttf` | `assets/fonts/` (notofonts.github.io, commit e2ec4a11), shipped with every game as fallback faces (khy/WorldFonts.h) | SIL Open Font License 1.1 | Same as above ([NOTO-LICENSE.txt](../assets/fonts/NOTO-LICENSE.txt)) |
| Noto Sans CJK (Regular, collection) | `NotoSansCJK-Regular.ttc`, `raw.githubusercontent.com` | Downloaded at configure time by build-setup/cmake/world_fonts.cmake (notofonts/noto-cjk commit f8d15753, SHA-256 checked) into the build's `assets/fonts/`; not in the repository (about 19 MB). Off with `-DKHY_FETCH_CJK_FONT=OFF`: games then use the system's CJK font | SIL Open Font License 1.1 | Same as above |
| Tabler Icons 3.51.0 (outline, filled) | `tabler-icons.ttf`, `tabler-icons-filled.ttf` (the `@tabler/icons-webfont` package's `dist/fonts/` files) | `assets/fonts/`, the editor's icons (the outline set merged into its UI fonts; tools/editor/gen_icons.py names them) | MIT | Ship [TABLER-LICENSE.txt](../assets/fonts/TABLER-LICENSE.txt); no credit line is asked for (it is in the editor's About and here anyway) |
| Material Icons (Google) | `MaterialIcons-Regular.ttf` | `assets/fonts/`, the editor's icons | Apache-2.0 | Ship [MATERIALICONS-LICENSE.txt](../assets/fonts/MATERIALICONS-LICENSE.txt) |
| Nerd Fonts Symbols Only 3.5.1 | `SymbolsNerdFontMono-Regular.ttf` | `assets/fonts/`, the editor's file-type and weather icons: cut down with fontTools' pyftsubset to the blocks the editor uses (Seti, Devicons, Octicons, OS logos, powerline, Weather Icons), so the codicons (CC BY 4.0) and its Material Design copy are not shipped | MIT (Nerd Fonts) over glyphs under their own sets' licences: MIT (Seti, Devicons, Octicons, powerline), Unlicense (font-logos), OFL-1.1 (Weather Icons) | Ship [NERDFONTS-LICENSE.txt](../assets/fonts/NERDFONTS-LICENSE.txt) |
| Fira Code 6.2 | `FiraCode-Regular.ttf` | `assets/fonts/`, the editor's code, console and number fields | SIL Open Font License 1.1 | Ship [FIRACODE-LICENSE.txt](../assets/fonts/FIRACODE-LICENSE.txt); a modified font needs a new name |
| Saira (font version 1.101; variable, Regular, Condensed Bold, Condensed Black Italic) | `Saira-Variable.ttf`, `Saira-Regular.ttf`, `SairaCondensed-Bold.ttf`, `SairaCondensed-BlackItalic.ttf`, `Saira-OFL.txt` | `assets/fonts/` and, as woff2, `docs/website/static/fonts/` (Omnibus-Type via github.com/google/fonts ofl/saira; fixed styles cut from the variable fonts with `tools/branding/make_fonts.py`), the Khymera brand's faces: intro and loading screen, manual, website | SIL Open Font License 1.1 (no reserved font name) | Ship [Saira-OFL.txt](../assets/fonts/Saira-OFL.txt); don't sell the fonts on their own |
| Inter 4.1 (font version 4.001; Regular, SemiBold) | `Inter-Regular.ttf`, `Inter-SemiBold.ttf` | `assets/fonts/` (rsms/inter, static instances cut from the variable font with fontTools), the editor's default text and heading face (Settings > Text face) | SIL Open Font License 1.1 | Ship [INTER-LICENSE.txt](../assets/fonts/INTER-LICENSE.txt); a modified font needs a new name |
| Caveat (Impallari Type, Regular and Bold) and Architects Daughter (Kimberly Geswein), Google Fonts static instances fetched 2026-11-29 | `Caveat-Regular.ttf`, `Caveat-Bold.ttf`, `ArchitectsDaughter-Regular.ttf` | `games/kreative_destruction/ui/fonts/`, Kreative Destruction's pencil notes on site and its blueprints (loaded with Lua `ui.font`) | SIL Open Font License 1.1 | Ship [CAVEAT-LICENSE.txt](../games/kreative_destruction/ui/fonts/CAVEAT-LICENSE.txt) and [ARCHITECTSDAUGHTER-LICENSE.txt](../games/kreative_destruction/ui/fonts/ARCHITECTSDAUGHTER-LICENSE.txt); a modified font needs a new name |
| Engine translations (English, Dutch, German, French, Spanish, Arabic, Hebrew) | `en.json`, `nl.json`, `de.json`, `fr.json`, `es.json`, `ar.json`, `he.json` | `assets/locales/`, shipped with every game | The project's own (MIT); drafted by the assistant, to be reviewed by native speakers | Nothing |
| Combat movesets for the weapons (combos, sides, timings) and the longsword's and spear's fighting styles | `sword_shield.combo.json`, `greatsword.combo.json`, `dual_blades.combo.json`, `hammer.combo.json`, `bow.combo.json`, `longsword.combo.json`, `longsword_high_guard.form.json`, `longsword_plough.form.json`, `longsword_ox.form.json`, `montante.combo.json`, `montante_sweep.form.json`, `halberd.combo.json`, `halberd_high_guard.form.json`, `sabre.combo.json`, `sabre_hanging_guard.form.json`, `spear.combo.json`, `spear_middle_guard.form.json` | `assets/combat/`, read by khy::Moveset (task 175) and khy::WeaponForm (the longsword's fighting style, docs/WEAPON_FORMS.md); shipped with games that fight | The project's own (MIT) | Nothing |
| Powered ragdoll settings for a person (balance numbers, every joint's muscle tone and rest pose) | `humanoid.ragdoll.json` | `assets/ragdoll/`, read by khy::PoweredRagdoll (task 196) and edited by the editor's Ragdoll panel; shipped with games that have hit reactions | The project's own (MIT) | Nothing |
| How wood fells and what its pieces are called (toughness, strength, hinge and branch snap, log and chip classes) | `wood.pieces.json` | `assets/materials/`, read by khy::Felling and khy::FellingWorld (task 180); a game's own materials/wood.pieces.json wins | The project's own (MIT) | Nothing |
| Humanoid rig profile (canonical bone slots, chains and the names each rig uses for them) | `humanoid.json` | `assets/rigs/`, read by khy::BoneAutoMap and the chain retargeter (46d-0 parts A and B) | The project's own (MIT) | Nothing |
| Dungeon themes (which kit pieces dress each marker of a generated dungeon: crypt, mine, overgrown) | `crypt.theme.json`, `mine.theme.json`, `overgrown.theme.json` | `assets/themes/`, read by khy::DungeonTheme (task 173); shipped with games that generate dungeons | The project's own (MIT); names kit roles and tags, holds none of the packs' content | Nothing |
| Kit tags for the asset packs (each piece's role, tags, grid cells, sockets, weapon grips; names and bounds only, no meshes) | `POLYGON_Dungeon.kit.json`, `POLYGON_City_SourceFiles.kit.json`, `Low_Poly_Medieval_Weapons.kit.json`, `POLYGON_Construction.kit.json`, `POLYGON_Office.kit.json`, `POLYGON_Town.kit.json` | `assets/kits/`, read by khy::kit and the dungeon, WFC and town generators (task 171); shipped with games that generate levels | The project's own (MIT); describes pieces of the packs, holds none of their content | Nothing |
| The engine's own model cuts (Synty vehicle windows cut out of the body's atlas so they draw as glass, G670) | `model_cuts.json` | `assets/kits/`, read by khy/ModelFaceCut.h under each game's own model_cuts.json (docs/VEHICLES.md "Glass"); shipped with every game | The project's own (MIT); names models, materials and UV spots of the packs, holds none of their content | Nothing |
| Hand-checked samples of the kit guess (piece name and its true role) | `POLYGON_Dungeon.truth.tsv`, `POLYGON_City_SourceFiles.truth.tsv` | `assets/kits/checked/`, read by `khy kit report --truth` (task 171); not shipped | The project's own (MIT) | Nothing |
| AgX tone mapping (Benjamin Wrensch's minimal AgX) | `AgX-minimal-MIT.txt` | `engine/shaders/tonemap.glsl`, notice in [third_party/LICENSES/](../third_party/LICENSES/AgX-minimal-MIT.txt) | MIT | Keep the notice (in the shader and in every download) |
| Texture streaming's feedback and policy (Wicked Engine, Turánszki János: `wiResourceManager.cpp`, `globals.hlsli`) | `WickedEngine-MIT.txt` | `engine/src/TextureStreaming.cpp`, `engine/shaders/model_main.glsl`, notice in [third_party/LICENSES/](../third_party/LICENSES/WickedEngine-MIT.txt) | MIT | Keep the notice (in the source and in every download) |
| Cloud lighting (Wicked Engine's volumetric clouds, Turánszki János) | `WickedEngine-clouds-MIT.txt` | `engine/shaders/sky.frag` (dual-lobe phase, multiple-scattering octaves, beer-powder; commit 0c3d3e9f), notice in [third_party/LICENSES/](../third_party/LICENSES/WickedEngine-clouds-MIT.txt) | MIT | Keep the notice (in the shader and in every download) |
| Transvoxel data tables (Eric Lengyel, transvoxel.org; LOD seams for smooth voxel ground) | `Transvoxel-MIT.txt` | `engine/src/TransvoxelTables.inc` (unchanged tables), used by `engine/src/VoxelLod.cpp`, notice in [third_party/LICENSES/](../third_party/LICENSES/Transvoxel-MIT.txt) | MIT | Keep the notice (in the source and in every download) |
| Volumetric cloud noise and density (diharaw/volumetric-clouds, Dihara Wijetunga) | `diharaw-volumetric-clouds-MIT.txt` | `engine/src/CloudNoise.cpp`, `engine/shaders/lighting_ubo.glsl` and `engine/shaders/sky.frag` (Perlin-Worley and Worley noise, density, cone light samples), notice in [third_party/LICENSES/](../third_party/LICENSES/diharaw-volumetric-clouds-MIT.txt) | MIT | Keep the notice (in the code and in every download) |
| ALS mantling and locomotion design (ALS-Community, Doğa Can Yanıkoğlu and LongmireLocomotion: `ALSMantleComponent.cpp`, commit d044fcd9) | `ALS-Community-MIT.txt` | `engine/src/Mantle.cpp`, `engine/src/Locomotion.cpp` (the mantle types, curves, starting offset, height mapping and moving-ledge target, rewritten for khymera-engine; docs/LOCOMOTION_ALS.md), notice in [third_party/LICENSES/](../third_party/LICENSES/ALS-Community-MIT.txt). Only the MIT source is used: ALS's `Content/` (Epic marketplace animations, curves, blueprints) is not | MIT | Keep the notice (in the source and in every download) |
| ACES fit (Krzysztof Narkowicz, "ACES Filmic Tone Mapping Curve", 2016) | | `engine/shaders/tonemap.glsl` | Published as a formula on his blog, no licence stated | A five-number curve fit; formulas like this are generally not treated as copyrightable (our reading, not verified). Credited in the shader and here |
| Universal Animation Library mannequin (Quaternius) | `UAL1_Standard.fbx` (the free "Standard" edition) | `assets/animations/`, shipped with the demos (characters without art are this mannequin) | CC0 (public domain): Quaternius, Universal Animation Library (CC0), <https://quaternius.itch.io/universal-animation-library> | Nothing (credit welcome: in THIRD_PARTY_LICENSES.txt, every export's README.txt and the README) |
| Universal Animation Library 2, one clip (Quaternius) | `UAL2_Starter_RM.fbx` (ClimbUp_1m from the free "Standard" edition) | `assets/animations/starter/`, cut from the pack with `tools/assets/fbx_keep_clips.py` and shipped in `runtime/assets/animations/` with its licence file: the 3D base's 1 m climb when the whole pack is not there (vault, 2 m climb and wall run then use stand-in poses) | CC0 (public domain): Quaternius, Universal Animation Library 2 (CC0), <https://quaternius.itch.io/universal-animation-library-2> | Nothing |
| Farm Animal Pack (Quaternius) | `Farm Animals Animated  by Quaternius/FBX/`; `Cow`, `Horse`, `Pig`, `Sheep` also in `quaternius` (`assets/animals/quaternius/`) | `assets/synty/` (local, git-ignored); the livestock of `farm_demo`, and the animals a sent copy of `crowd_demo` shows (cooked into the export). The four in `assets/animals/quaternius/` ship with `farm_demo`, for a copy without the packs (a web build) | CC0 (public domain), stated on [the pack's page](https://quaternius.com/packs/farmanimal.html) | Nothing (credit welcome: named here and in both demos' READMEs) |
| CPython, Windows embeddable package (Python Software Foundation) 3.13.17 | `python-3.13.17-embed-amd64.zip` from python.org, SHA-256 pinned in [python_runtime.py](../tools/packaging/python_runtime.py) | `python/` in every Windows download `package.sh` makes: export, the AI assistant and `khy` run on it | PSF License 2.0 (the zip's LICENSE.txt covers what it bundles) | Keep the licence: `python/LICENSE.txt`, and it is added to `THIRD_PARTY_LICENSES.txt` |
| CPython built by python-build-standalone (Astral) 3.13.18, release 20261124 | `cpython-3.13.18+20261124-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz` from [github.com/astral-sh/python-build-standalone](https://github.com/astral-sh/python-build-standalone), SHA-256 pinned in [python_runtime.py](../tools/packaging/python_runtime.py) | `python/` in every Linux download `package.sh` makes | Python: PSF License 2.0; the libraries linked into it (OpenSSL, SQLite, zlib and others) under their own permissive licences; the build scripts: MPL-2.0 | Keep the licences (`python/lib/python3.13/LICENSE.txt` and [bundled-libraries.txt](../tools/packaging/python_licences/bundled-libraries.txt), both added to `THIRD_PARTY_LICENSES.txt`) |
| Poly Haven textures: brick_wall_04, brown_planks_04, cliff_side, dirt_aerial_02, fine_grained_wood, grass_ground, gravel_concrete_03, metal_plate_02, rusty_corrugated_iron, rusty_metal, tarred_gravel, weathered_brown_planks, wooden_rough_planks | `polyhaven-textures` | `games/kreative_destruction/assets/textures/<name>/` (local, git-ignored; each folder's LICENSE.txt names its page); Kreative Destruction's ground, planks, steel, concrete, brick and rock (cooked into the game's export) | CC0 (public domain), <https://polyhaven.com/license> | Nothing (credit welcome: here and in the game's assets README) |
| ambientCG textures: Cardboard001, Chipboard003, Wood089 | `ambientcg-textures` | `games/kreative_destruction/assets/textures/<name>/` (local, git-ignored); Kreative Destruction's cardboard and boards (cooked into the game's export) | CC0 (public domain), <https://docs.ambientcg.com/license/> | Nothing (credit welcome: here and in the game's assets README) |
| Kenney Scribble packs (Kenney) | `kenney_scribble` | `assets/sprites/kenney_scribble/` (local, git-ignored); the lesson game `games/scribble_dungeon` uses a few files for the beginner lesson (docs/manual/lesson-2-kenney-game.md) | CC0 (public domain) | Nothing; credited in the game's README and manifest |
| Kenney audio packs: Impact Sounds, Interface Sounds, RPG Audio, Digital Audio (Kenney) | `footstep_concrete_000.ogg`, `footstep_concrete_001.ogg`, `footstep_concrete_002.ogg`, `impactPunch_medium_000.ogg`, `click_001.ogg`, `pluck_001.ogg`, `knifeSlice.ogg`, `handleCoins.ogg`, `doorOpen_1.ogg`, `phaseJump1.ogg`, `threeTone1.ogg` | `kits/*/assets/sounds/kenney/` (downloaded from kenney.nl 2026-11-25), with each pack's licence file; the starter kits' steps, jump, attacks, hits, coins and door | CC0 (public domain) | Nothing; credited in each kit's CREDITS.md and on screen |
| MakeHuman base mesh, morph targets, skeleton and skin weights (MakeHuman Team; original targets by Manuel Bastioni) | `makehuman.kkhpack`, `credits.json` | `assets/humans/`, cooked from MakeHuman's `makehuman/data` at the commit in [makehuman.lock](../tools/makehuman/makehuman.lock) by `tools/makehuman/cook_human.py` (docs/HUMANS.md); shipped with games that have people | CC0 (public domain), stated in MakeHuman's [LICENSE.md](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md) section C; MakeHuman's program code (AGPL) is not used | Nothing (credit welcome; [credits.json](../assets/humans/credits.json) names the authors) |
| Skin detail maps for MakeHuman's body (scanned skin colour, creases, wrinkles, pores, gloss) | `skin_albedo.png`, `skin_normal.png`, `skin_roughness.png` | `assets/humans/`, baked by `tools/makehuman/bake_vitruvian.py` from CharMorph's Vitruvian body and its 4K skin textures (Sean Buckley, Olaf Delgado-Friedrichs; [CharMorph-db](https://github.com/Upliner/CharMorph-db)), warped onto MakeHuman's CC0 body (docs/HUMANS.md "Skin") | Vitruvian: CC0 (public domain), stated in its config.yaml; the baked maps: MIT (the project's own) | Nothing (credit welcome: named here and in HUMANS.md) |
| VRoid sample avatars (VRoid Project, pixiv) | `HairSample_Female.vrm`, `HairSample_Male.vrm` | `assets/anime/`, copied next to games with the character creator (docs/ANIME.md) | CC0 (public domain): [VRoid's help page](https://vroid.pixiv.help/hc/en-us/articles/4402614652569-Do-VRoid-Studio-s-sample-models-come-with-conditions-of-use) and the files' own VRM licence fields | Nothing (credit welcome: named here and in ANIME.md) |
| Full-figured woman for the jiggle demo (Vitruvian's body shaped with its own morphs; one 2048 px skin atlas, eyes and mouth) | `vitruvian_voluptuous.glb`, `LICENSE.txt` | `assets/bodies/`, made by `tools/vitruvian/build_body.py` from CharMorph's Vitruvian (Sean Buckley, Olaf Delgado-Friedrichs; [CharMorph-Vitruvian](https://github.com/Upliner/CharMorph-Vitruvian)); docs/JIGGLE.md | Vitruvian: CC0 (public domain), stated in its config.yaml; the `.glb` is released CC0 too | Nothing (credit welcome: [assets/bodies/LICENSE.txt](../assets/bodies/LICENSE.txt)) |
| Universal Base Characters woman (Quaternius), the jiggle demo's body | `ubc_female`, `Superhero_Female_FullBody.fbx`, `T_Superhero_Female_Dark_BaseColor.png`, `T_Eye_Brown.png`, `T_Hair_2_BaseColor.png`, `LICENSE.txt` | `assets/bodies/ubc_female/`, from the free "Standard" pack (the body picture's painted underwear filled with skin by tools/jiggle/ubc_skin_fill.py, G262 r3); docs/JIGGLE.md (G262 r2) | CC0 (public domain): Quaternius, Universal Base Characters (CC0), <https://quaternius.com> | Nothing (credit welcome: [assets/bodies/ubc_female/LICENSE.txt](../assets/bodies/ubc_female/LICENSE.txt)) |
| Vitruvian body for the creator (mesh, 4K skin colour, height and roughness; MakeHuman's targets, weights and skeleton carried onto it) | `vitruvian.kkhpack`, `vitruvian_skin_albedo.jpg`, `vitruvian_skin_normal.jpg`, `vitruvian_skin_roughness.jpg` | `assets/humans/`, made by `tools/makehuman/vitruvian_pack.py` from CharMorph's Vitruvian (Sean Buckley, Olaf Delgado-Friedrichs; [CharMorph-Vitruvian](https://github.com/Upliner/CharMorph-Vitruvian)) and the MakeHuman pack (docs/HUMANS.md "The Vitruvian body") | Vitruvian: CC0 (public domain), stated in its config.yaml; MakeHuman data: CC0; the pack and maps: MIT (the project's own) | Nothing (credit welcome: named here, in HUMANS.md and in credits.json) |
| Anime skin map | `skin_albedo_anime.png` | `assets/humans/`, generated by `tools/makehuman/bake_skin.py` from MakeHuman's CC0 UVs and skin weights with a fixed seed | MIT (the project's own: every pattern is generated here) | Nothing beyond the project's licence |
| Blockout kit (a 1 m block, a 4 m floor tile, a 4 m wall, a 3 m pillar, a 4 m ramp) | `block_1m.obj`, `floor_4m.obj`, `wall_4m.obj`, `pillar_3m.obj`, `ramp_4m.obj` | `assets/blockout/`, plain boxes for sketching a level in the editor (tools/editor/build_level.lua, docs/EDITOR.md "On a controller") | MIT (the project's own: written by hand here) | Nothing beyond the project's licence |
| Kenney's Input Prompts 1.5A (Kenney, kenney.nl) | `kenney`, `gamecube.png`, `joycon.png`, `joystick.png`, `joystick_arcade.png`, `pad.png`, `pad_disconnected.png`, `ps3.png`, `ps4.png`, `ps5.png`, `steam_controller_2015.png`, `steam_controller_2026.png`, `steam_deck.png`, `switch_pro.png`, `xbox.png`, `xbox_360.png`, `xbox_one.png` | `assets/prompts/kenney/devices/` (15 controller pictures the controller connected card shows, G1001) | CC0 (public domain), stated in the pack's [License.txt](../assets/prompts/kenney/License.txt) | Nothing (credit welcome; we credit Kenney in the README there, [INPUT.md](INPUT.md) and here) |
| Xelu's Free Controller & Key Prompts (Nicolae "Xelu" Berbece, Those Awesome Guys) | `xelu` | `assets/prompts/xelu/` (641 PNGs; the sets `khy::ButtonPrompts` shows ship next to every game) | CC0 (public domain), stated in the pack's [LICENSE.txt](../assets/prompts/xelu/LICENSE.txt) | Nothing (credit welcome; we credit him in the licence file, [INPUT.md](INPUT.md) and here) |
| Test texture | `test_icon.png` | `assets/textures/` | The project's own (MIT) | |
| Moods ([MOODS.md](MOODS.md)) | `arena_night.yaml`, `cave.yaml`, `clear_day.yaml`, `dusk.yaml`, `golden_hour.yaml`, `misty_morning.yaml`, `morning.yaml`, `night.yaml`, `noon.yaml`, `overcast.yaml`, `playful.yaml`, `stormy.yaml`, `studio.yaml`, `sunset.yaml`, `cinematic.yaml` | `assets/moods/`, shipped with the demos | The project's own (MIT) | |
| Character creator screen and its garment pictures ([HUMANS.md](HUMANS.md)) | `creator.rml`, `creator.rcss`, `character_creator` (the folder, with `thumbs/`) | `assets/ui/character_creator/`, copied next to a game by `khy_use_character_creator()`; the pictures are generated by `tools/garment_thumbs` from the engine's own garment cuts | The project's own (MIT) | |
| Shared UI theme (the base styles every game's RmlUi screens link) | `theme.rcss` | `assets/ui/`, copied next to each game as `ui/theme.rcss` | The project's own (MIT) | |
| Colour LUTs ([MOODS.md](MOODS.md), `lut:`) | `teal_orange.cube`, `bleach_bypass.cube` | `assets/luts/`, made by `tools/luts/make_luts.py`, shipped with the demos | The project's own (MIT) | |
| "Amb Morning Sounds (perfect loop)" by Kresiek The Furry, OpenGameArt | `meadow_day.flac` | `assets/ambience/`, shipped with the demos; mono, 32 kHz, level-matched | CC0 (public domain) | Nothing |
| "Crickets ambient noise (loopable)" by Wolfgang_, OpenGameArt | `night_crickets.flac` | `assets/ambience/`, same | CC0 (public domain) | Nothing |
| "Park ambiences" (wind) by Thimras, OpenGameArt | `wind_soft.flac` | `assets/ambience/`, same; a 40 s cut crossfaded into a loop | CC0 (public domain) | Nothing |
| "Wind whoosh loop" by SketchMan3, OpenGameArt | `wind_strong.flac` | `assets/ambience/`, same | CC0 (public domain) | Nothing |
| "Loopable dungeon ambience" by JaggedStone, OpenGameArt | `cave_drips.flac` | `assets/ambience/`, same | CC0 (public domain) | Nothing |
| Khymera Engine and Kreative Kompas names, logos, app icon, mascot art and banner | | `assets/branding/` | Kreative Kompas's brand, not part of the MIT licence (`TRADEMARKS.md`) | Games and forks may say they use Khymera (a credit is asked, not required) but mustn't present themselves as the official engine or use the logos as their own |

**Paid art (Synty packs) is never in the repository or a download**: those
packs are licensed per buyer. Each developer brings their own copy
([assets/README.md](../assets/README.md), [SCENES.md](SCENES.md));
`package.sh` refuses to package anything that looks like one.

## System libraries (on the player's machine, not shipped)

Linked or loaded from the operating system when the game runs. Nothing to
ship, since the game doesn't distribute them.

| What | Key | What it's for | Licence |
|---|---|---|---|
| Vulkan loader and GPU driver | `Vulkan` | Graphics | Loader: Apache-2.0; drivers: their vendor's terms |
| Linux desktop libraries (X11, Wayland, libdecor, ALSA/PulseAudio, D-Bus, udev, xkbcommon, EGL) | | Loaded by SDL at run time | MIT, LGPL (dynamically linked: allowed in closed games) |
| FreeType (Linux) | | Font rendering | FTL / GPL-2 dual |
| C and C++ runtime (glibc, libstdc++ on Linux) | | | LGPL / GPL with the GCC Runtime Library Exception: no obligations for your game |
| VulkanProfiler layer | | `KHY_ENABLE_GPU_PROFILER` [off], developer tool | Installed by the developer, not shipped |

On **Windows**, the MinGW-w64 C runtime and winpthreads (ZPL-2.1, MIT, BSD
and public-domain parts) are linked statically into each `.exe`, so their
notices go in `THIRD_PARTY_LICENSES.txt`; libstdc++ and libgcc are linked
statically too, under the GCC Runtime Library Exception (no notice needed).

On **macOS and iOS** there is no Vulkan in the OS: MoltenVK (Vulkan on
Metal, Apache-2.0, KhronosGroup/MoltenVK) ships inside each game's bundle
(`Contents/Frameworks` on a Mac, `Frameworks/` on iOS), taken from the
LunarG Vulkan SDK or Homebrew's `molten-vk` when the bundle is made
(`tools/packaging/macos_app.sh`, [MACOS.md](MACOS.md)). Its notice goes in
`THIRD_PARTY_LICENSES.txt` (`tools/packaging/licenses/moltenvk.txt`).

In a **web browser** ([WEB.md](WEB.md)) the game is WebAssembly and draws
with the browser's WebGL2. Emscripten's runtime is linked into each game's
`.js` and `.wasm`: its JavaScript glue (MIT / University of Illinois NCSA),
musl libc (MIT), libc++ and libc++abi and compiler-rt (Apache-2.0 with
LLVM exception). `tools/packaging/web_export.py` puts their notices in
`THIRD_PARTY_LICENSES.txt` from the SDK that built the game
(`third_party_licenses.sh --platform web`).

## Build and test tools (never in a game)

Used to compile, test or package. Their licences cover the tools, not what
you build with them.

| What | Key | Licence | Notes |
|---|---|---|---|
| GoogleTest | `googletest` | BSD-3-Clause | Unit tests only (`KHY_ENABLE_TESTS`) |
| wayland-scanner | `wayland_scanner_src` | MIT | Built from source (1.26.0) to generate SDL's Wayland code; needs `expat` and optionally `libxml-2.0` (both MIT) |
| CMake, Ninja | `cmake`, `ninja-build`, `ninja` | BSD-3-Clause, Apache-2.0 | `ninja` is the Chocolatey package on Windows CI |
| FFmpeg | `ffmpeg` (a program, not linked) | LGPL-2.1+ (use an LGPL build: no `--enable-gpl`, no x264/x265) | The editor runs it to make any imported video an AV1 WebM (khy/Video.h `convertToWebm`), found as `KHY_FFMPEG`, `tools/ffmpeg/` beside the editor, or on PATH. A separate program: never linked, never in an exported game |
| GCC, Clang, MinGW-w64 | `build-essential`, `clang`, `mingw-w64`, `g++-mingw-w64-x86-64-posix`, `gcc-mingw-w64-x86-64-posix` | GPL-3 with the GCC Runtime Library Exception; Apache-2.0 with LLVM exception; MinGW-w64: ZPL/MIT/BSD | The compilers' licences don't reach your game (runtime exceptions) |
| MSVC (Visual Studio Build Tools) | `ilammy/msvc-dev-cmd` | Microsoft's licence (proprietary) | Only the Windows build check in `platforms.yml`; releases use MinGW-w64, so no Microsoft runtime is shipped |
| Emscripten SDK (emsdk) | `emsdk`, or a distribution's `emscripten` 3.1.29+ | MIT / University of Illinois NCSA; its LLVM and Binaryen are Apache-2.0 | The web build (`emcmake cmake --preset web`, [WEB.md](WEB.md)). Its runtime ships inside web games (above) |
| Vulkan SDK | `humbletim/setup-vulkan-sdk` | LunarG's SDK: mostly Apache-2.0 | `platforms.yml` only |
| Android NDK r29, SDK command-line tools (aapt2, d8, zipalign, apksigner; platforms 35 and 36) | `dl.google.com` | **Android SDK License Agreement** (Google's terms, not open source); its C++ runtime is Apache-2.0 with LLVM exception | `build-setup/docker/android.Dockerfile`, CI's `android` job; `build-setup/android/build_apk.py` makes the APK with them (docs/ANDROID.md). Only the C++ runtime ends up in an APK. See [Things to watch](#things-to-watch) |
| OpenJDK 17 | `openjdk-17-jdk-headless` | GPL-2.0 with the Classpath Exception | Compiles the APK's Java (SDL's activity and `build-setup/android/java/`); nothing of it ships |
| bundletool | `google/bundletool` (github.com releases) | Apache-2.0 | `build-setup/android/build_apk.py --aab/--store` turns the game into a Google Play App Bundle with it, and `build-setup/android/install_aab.py` installs one on a phone; in `build-setup/docker/android.Dockerfile`; nothing of it ships |
| PyYAML | `python3-yaml` | MIT | `build-setup/android/build_apk.py --benchmark` reads the benchmark suite (tools/benchmarks/suite.yaml) with it; nothing of it ships |
| clang 18, clang-tidy 18 | `clang-18`, `clang-tidy-18` | Apache-2.0 with LLVM exception | In the Forgejo CI image (`build-setup/docker/ci.Dockerfile`) only: the nightly `strict-warnings` and `clang-tidy` jobs build with clang -Werror and run clang-tidy and the strict warnings with them ([QUALITY.md](QUALITY.md)); nothing of them ships |
| Python venv | `python3-venv` | PSF-2.0 | The `changed-files` and `clang-tidy` jobs install it to put clang-tidy 23 in a folder of its own (`.forgejo/workflows/ci.yml`); nothing of it ships |
| glslang, SPIRV-Tools | `glslang-tools`, `spirv-tools` | BSD-3-Clause / Apache-2.0 | Compile shaders to SPIR-V |
| Wine | `wine64` | LGPL-2.1 | Runs Windows tests in the Windows build container |
| Node.js 22 | `nodejs.org` | MIT | In the Forgejo CI image (`build-setup/docker/ci.Dockerfile`) only, because Forgejo's actions (checkout, upload-artifact) run on it; nothing of it ships |
| python-xlib | `python-xlib` (Arch), `python3-xlib` (Ubuntu), optional | LGPL-2.1+ | `tools/runner/xdisplay.py` presses keys in a test game through it when xdotool isn't installed; a test tool only, nothing of it ships |
| Build-machine packages (Ubuntu 24.04) | `ca-certificates`, `curl`, `git`, `pkg-config`, `unzip`, `zip`, `xz-utils`, `file`, `procps`, `sudo`, `python3`, `xvfb`, `xauth`, `xdotool`, `imagemagick`, `lcov`, `vulkan-tools`, `mesa-vulkan-drivers`, `vulkan-validationlayers`, `fonts-noto-core`, `fonts-noto-color-emoji` | Various open-source licences (see each package's `/usr/share/doc/<package>/copyright`) | Fetching, packaging, headless test runs (with Vulkan synchronization validation), screenshots, coverage |
| Development headers (Ubuntu 24.04) | `libvulkan-dev`, `libfreetype-dev`, `libudev-dev`, `libdbus-1-dev`, `libx11-dev`, `libxext-dev`, `libxrandr-dev`, `libxinerama-dev`, `libxcursor-dev`, `libxi-dev`, `libxss-dev`, `libxtst-dev`, `libwayland-dev`, `wayland-protocols`, `libxkbcommon-dev`, `libdrm-dev`, `libegl-dev`, `libgl1-mesa-dev`, `libegl1-mesa-dev`, `libasound2-dev`, `libdecor-0-dev`, `libexpat1-dev`, `libxml2-dev`, `libpq-dev` | MIT, BSD, LGPL, FTL (headers of the system libraries above) | Compile against the system libraries |
| Server image runtime packages | `libfreetype6`, `libpq5` | FTL, PostgreSQL License | In the dedicated-server image, with their copyright files in `/usr/share/doc` |
| AppImage packer (Alpine 3.24 packages) | `squashfs-tools`, `desktop-file-utils`, `alpine-sdk` | GPL-2.0 (mksquashfs), GPL-2.0 (desktop-file-validate), various | `build-setup/docker/appimage.Dockerfile`: mksquashfs makes the image inside an `.AppImage`; nothing of them ships |
| NSIS 3 (Nullsoft Scriptable Install System) | `nsis` (`makensis`) | zlib/libpng licence (the bits it puts in the .exe: zlib licence; LZMA: CPL with an exception for installers) | `tools/packaging/windows_setup.nsi`: wraps a Windows download into one setup .exe that starts the editor's installer screen (docs/INSTALL.md); package.sh runs it when it is installed |
| wixl and msitools 0.103 (GNOME msitools) | `wixl`, `msitools` (Ubuntu 24.04 packages, in `build-setup/docker/msi.Dockerfile`) | LGPL-2.1-or-later | `tools/packaging/make_msi.py`: writes a Windows Installer package (.msi) for one exported Windows game on Linux. A build tool: nothing of it is in a game or an installer; the .msi is the plain Windows Installer database with the game's own files |
| VM test machines (Ubuntu 24.04 packages) | `qemu-system-x86`, `qemu-utils`, `ovmf`, `swtpm`, `swtpm-tools`, `xorriso`, `p7zip-full`, `openssh-client` | QEMU GPL-2.0; OVMF (EDK II) BSD-2-Clause-Patent; swtpm BSD-3-Clause; xorriso GPL-3.0; p7zip LGPL-2.1 (+ unRAR restriction, unused here); OpenSSH BSD | `build-setup/docker/vm.Dockerfile` for `.forgejo/workflows/vm-tests.yml` (docs/VM_TESTS.md): run the Windows 11 VM with Secure Boot and a TPM, make its setup CD, unpack Mesa, drive it over SSH; nothing of them ships |
| Android emulator and system image | `emulator`, `platform-tools`, `system-images;android-35;default;x86_64` (from `dl.google.com`) | **Android SDK License Agreement** for the binaries (the emulator's and AOSP's sources are Apache-2.0 / GPL-2.0 for the kernel) | `build-setup/docker/vm.Dockerfile`: the Android VM test (docs/VM_TESTS.md). The AOSP image has no Google apps |
| Inside the Windows test VM (downloaded by `tools/vm/khy_vm.py`) | `VulkanRT-X64-1.4.363.0-Components.zip` (`sdk.lunarg.com`), `pal1000/mesa-dist-win`, `PowerShell/Win32-OpenSSH` | Vulkan Runtime: Apache-2.0 and MIT; Mesa: MIT; Win32-OpenSSH: BSD-style (OpenSSH) | The Vulkan loader, lavapipe as the VM's Vulkan driver, and the SSH server the tests run through. Only in the VM image, never in a game |
| Windows 11 Enterprise evaluation | `Windows 11 Enterprise evaluation` | **Microsoft's evaluation licence** (proprietary, 90 days, for testing) | The one non-free piece of the VM tests, because Windows is the platform being tested. Kees downloads the ISO by hand; the image is rebuilt before each evaluation ends. Never shipped, never in Git |

### Docker base images

| Image | Key | Used by | Licence |
|---|---|---|---|
| Ubuntu 24.04 | `ubuntu` | Build containers, the dedicated-server image | A Linux distribution: many licences, including GPL. Anyone publishing an image built on it is expected to be able to point to the sources, which Ubuntu provides (our reading) |
| Alpine 3.24 | `alpine` | The AppImage packer (`build-setup/docker/appimage.Dockerfile`), the base the AppImage project builds its runtime on | A Linux distribution (musl libc, MIT; packages under their own licences) |
| Debian trixie-slim | `debian` | Website build stage | Same as Ubuntu |
| Python 3.14-slim | `python` | Docs build stage | PSF License (+ Debian base) |
| nginx-unprivileged 1.30.9 | `nginx/nginx-unprivileged` | Serves engine.kreative-kompas.com | BSD-2-Clause (+ Alpine base) |

### GitHub Actions

| Action | Key | Licence |
|---|---|---|
| checkout, upload-artifact, download-artifact, setup-python | `actions/checkout`, `actions/upload-artifact`, `actions/download-artifact`, `actions/setup-python` | MIT |
| msvc-dev-cmd | `ilammy/msvc-dev-cmd` | MIT |
| setup-vulkan-sdk | `humbletim/setup-vulkan-sdk` | MIT |

## Website and docs site

| What | Key | Licence | Notes |
|---|---|---|---|
| Hugo (extended) 0.169.0 | `gohugoio/hugo` | Apache-2.0 | Builds the showcase site |
| Tabler Icons 3.34.1 (outline, 83 icons as SVG paths) | `tools/docs_site/book/icons.json` | MIT (`tools/docs_site/book/TABLER-LICENSE.txt`) | The manual's icons (the editor uses Tabler too); <https://tabler.io/icons> |
| The manual's fonts: Noto Sans, Inter, Fira Code | `assets/fonts/` | SIL Open Font License 1.1 | Copied into the manual's `_static/fonts/` |
| Inter and JetBrains Mono (Fontsource 5.3.0 variable, latin) | `docs/website/static/fonts/` | SIL Open Font License 1.1 | Served from the site itself; licence texts next to the font files |
| Tabler Icons webfont 3.51.0 (a subset) | `docs/website/static/fonts/tabler-subset.woff2` (`TABLER-LICENSE.txt`) | MIT | Cut from `assets/fonts/tabler-icons.ttf` by `tools/branding/make_site_icons.py` and served from the site; the site's icons (`<i class="ti ti-rocket">`) |

### Sounds in the website's demos

Not in the repository: the demos' builder brings them (`SOUNDS=DIR`, [DEPLOY_WEB.md](DEPLOY_WEB.md)). The browser
downloads these files, so only packs whose effects are CC0 go in, and `web_export.py --sounds` refuses the rest.

| What | Key | Licence | Notes |
|---|---|---|---|
| Essentials Series (NOX SOUND): footsteps, impacts, cloth, nature loops | `Essentials_Series_NOX_SOUND` | CC0 (public domain), in the pack's README | Converted to 16-bit FLAC |
| Interface SFX pack 1 (ObsydianX): menu tones | `inteface_sfx_pack_1_ogg` | CC0 (public domain), in the pack's README | Converted to FLAC, the silent tail cut |
| Convenience Store Audio Pack (Tim Reichert): coins, till, door chime | `Convenience Store Audio Pack` | Effects CC0; its music is CC BY-NC 4.0 and never goes in | Credited in each demo's `SOUND_CREDITS.txt` |

## Things to watch

- **The AppImage runtime** (`type2-runtime`, MIT) is the small program at the
  front of every `.AppImage` file that opens it; `tools/bake` builds it from
  source at a pinned commit (`build-setup/docker/appimage.Dockerfile`). It is the
  static runtime, so players need no libfuse2. It links
  `libfuse` 3.15 statically, which is **LGPL-2.1**, plus squashfuse
  (BSD-2-Clause), zstd (BSD-3-Clause), zlib, mimalloc and musl (MIT). The
  runtime is a separate program: no game code is linked with it, so the
  rule above (nothing copyleft *in a game*) holds. The LGPL asks that the
  libfuse source stays available: it is the public tag plus the runtime's
  one patch, both named in the AppImage's `THIRD_PARTY_LICENSES.txt`
  together with every licence text. The `.tar.gz`, `.zip` and APK
  downloads contain none of it.
- **Steam Audio is optional and off by default** for a reason: its own code
  is Apache-2.0, but the prebuilt `phonon` library includes Intel IPP under
  Intel's proprietary (though freely redistributable) licence. A game that
  turns it on must ship `THIRDPARTY.md` (the collector does) and is no
  longer 100% open source. The engine's own HRTF path needs none of it.
- **Android NDK**: downloading it means accepting Google's Android SDK
  License Agreement. That governs the developer's use of the toolkit; the
  runtime it adds to a game (libc++) is Apache-2.0 with the LLVM exception.
- **Website fonts** are served from the site itself, not Google Fonts:
  loading them from Google's servers would send visitors' IP addresses to
  Google, which a German court (LG München I, 2022) found a GDPR violation
  without consent. Keep it that way when changing fonts.
- **FreeType on Windows** is compiled in, so the FreeType credit must stay
  in the documentation (it is at the top of `THIRD_PARTY_LICENSES.txt`).
- **Synty packs and other paid art**: never commit, never package
  ([assets/README.md](../assets/README.md)).
- **Khymera Engine and Kreative Kompas branding** isn't MIT: forks and games may use the code
  freely and say they use Khymera, but mustn't present themselves as the official Khymera Engine
  or use the logos as their own ([TRADEMARKS.md](../TRADEMARKS.md); the credit we ask for:
  [Credit Khymera](CREDIT_KHYMERA.md)).

## Licences in plain words

| Licence | What it lets you do | What it asks |
|---|---|---|
| Public domain, CC0, Unlicense, MIT-0 | Anything | Nothing |
| MIT, BSD-2-Clause, zlib, PostgreSQL | Anything, including closed and paid games | Keep the copyright notice and licence text with the software (zlib: only for source) |
| BSD-3-Clause | As MIT | As MIT, and don't use the authors' names to promote your product |
| Apache-2.0 | As MIT, plus a patent licence from the contributors | Ship the licence and any NOTICE file; say if you changed their files |
| FreeType License (FTL) | As BSD | Credit the FreeType Project in your documentation |
| SIL Open Font License 1.1 | Use, embed and ship the font in any game, free or paid | Ship the licence with the font; don't sell the font alone; rename a modified font |
| CC BY 4.0 | Anything | Credit the author |
| LGPL, GPL | Only reach Khymera through system libraries and build tools; none is compiled into a game | |

## Adding a dependency

The engine prefers well-known open-source libraries under the permissive
licences above, or writing it ourselves. Before adding one:

1. **Check the licence.** MIT, BSD, zlib, Apache-2.0, OFL, public domain or
   CC0: fine. GPL, AGPL, LGPL for anything compiled into a game, "free for
   non-commercial use", or proprietary: ask first, and it must be an
   option that is off by default.
2. **Pin a version** (a tag or a commit, never a branch), so the licence
   and the code can't change under us.
3. **Add a row** to the right table on this page, with its key in
   backticks, the version, what it's for, the licence and what it asks.
4. **Make sure its licence ships.** Anything fetched with `FetchContent`
   is picked up automatically when it has a `LICENSE`/`COPYING`-style file
   at the top of its source. Otherwise, extend
   `tools/packaging/third_party_licenses.sh`, or, for code copied into the
   repository, add a notice file to `third_party/LICENSES/` and keep the notice in the
   source file.

CI runs `python3 tools/ci/check_dependencies.py`. It finds dependencies in
CMake (`FetchContent_Declare`, `ExternalProject_Add`, `CPMAddPackage`,
`find_package`, `pkg_check_modules`), `third_party/`, `third_party/LICENSES/`, `assets/`,
Dockerfiles (`FROM`, `apt-get install`, downloads), workflows (`uses:`,
`apt-get`/`choco install`, downloads), pip requirements files and the
website's `<link>`/`<script>` URLs, and fails if any of their keys is
missing from this page. Code pasted into a source file is the one thing
it can't see: add its notice to `third_party/LICENSES/` yourself.
