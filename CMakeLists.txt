cmake_minimum_required(VERSION 3.25)
project(khymera_engine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# MinGW (the Windows cross build and MSYS2): printf and friends from MinGW's own C99 stdio, not the old
# msvcrt one, so %zu, %lld and %llu work and -Wformat checks them as GNU formats (the cross build had
# 166 format warnings without it: %zu unknown to msvcrt).
if(MINGW)
    add_compile_definitions(__USE_MINGW_ANSI_STDIO=1)
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Debug info (the default build type is Debug) made every program ~700 MB and the
# whole bin/ ~28 GB (task 218-11, Kees 2026-11-16: "the demos ballooned to 800 MB").
# Compressed DWARF is half the size or less and gdb/lldb read it as it is; a
# package is stripped on top of that (tools/packaging/package.sh --strip).
option(KKE_COMPRESS_DEBUG_INFO "Compress the DWARF debug info (GCC/Clang on Linux and MinGW): same debugging, about half the size" ON)
if(KKE_COMPRESS_DEBUG_INFO AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT APPLE AND NOT EMSCRIPTEN AND NOT ANDROID AND NOT IOS)
    # Only where the toolchain has it: MSYS2's MinGW gcc is built without zlib debug sections ("-gz is not supported").
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag(-gz KKE_HAS_GZ)
    if(KKE_HAS_GZ)
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-gz>)
        add_link_options("LINKER:--compress-debug-sections=zlib")
    endif()
endif()

# The build output, bin/, one folder per kind (docs/WHERE_IS_WHAT.md):
#   bin/editor/  bin/games/  bin/demos/  bin/tools/  bin/tests/  bin/benchmark/
#   bin/runtime/ the files every program shares (shaders, assets, ui, ...)
#   bin/lib/     shared libraries (Linux, macOS; Windows keeps its DLLs
#                next to each program, see kke_program_dlls below)
# Programs find runtime/ by themselves (kke/RuntimeFolder.h), so they start
# from any folder. The web, Android and iOS builds pack their files their
# own way and keep one flat bin/ folder.
set(KKE_BIN_DIR ${CMAKE_BINARY_DIR}/bin)
if(EMSCRIPTEN OR ANDROID OR IOS)
    set(KKE_BIN_BY_KIND OFF)
    set(KKE_RUNTIME_DIR ${KKE_BIN_DIR})
else()
    set(KKE_BIN_BY_KIND ON)
    set(KKE_RUNTIME_DIR ${KKE_BIN_DIR}/runtime)
endif()
# What a target without a kind gets (the helper programs). Data never goes
# here: it goes to KKE_RUNTIME_DIR.
if(KKE_BIN_BY_KIND)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${KKE_BIN_DIR}/tools)
else()
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${KKE_BIN_DIR})
endif()
# kke_set_program_kind(TARGET KIND): editor, games, demos, tools, tests or
# benchmark.
# Call it in the folder that makes the target: on Windows it also copies
# the program's DLLs next to it after every build of it, so building just
# that target (cmake --build build --target racing) gives a program that
# starts. ("true" when there is nothing to copy: copy_if_different with
# only a destination fails.)
function(kke_set_program_kind TARGET KIND)
    if(KKE_BIN_BY_KIND)
        set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${KKE_BIN_DIR}/${KIND})
        if(WIN32)
            add_custom_command(TARGET ${TARGET} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${TARGET}>>,copy_if_different,true>
                        $<TARGET_RUNTIME_DLLS:${TARGET}> $<TARGET_FILE_DIR:${TARGET}>
                COMMAND_EXPAND_LISTS VERBATIM)
        endif()
    endif()
endfunction()
# RmlUi (and, after a re-configure, spdlog) build as shared libraries
# (RmlUi's BUILD_SHARED_LIBS option). On Linux and macOS they go to bin/lib/
# and every program finds them relative to itself ($ORIGIN/../lib), so a
# download unpacked anywhere runs; $ORIGIN and $ORIGIN/.. stay for flat
# folders. Without this the .so files stayed in the build folder and the
# games only started on the machine that built them. Windows has no rpath:
# each program folder gets its own copy of the DLLs it needs.
# Android packs its libraries itself (build-setup/android/build_apk.py).
if(UNIX AND NOT APPLE AND NOT ANDROID)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${KKE_BIN_DIR}/lib)
    set(CMAKE_BUILD_RPATH "\$ORIGIN/../lib;\$ORIGIN;\$ORIGIN/..")
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
elseif(APPLE)
    # macOS: the same, with @executable_path for $ORIGIN, and the bundle's
    # own Frameworks folder: Contents/Frameworks beside Contents/MacOS on a
    # Mac, <Game>.app/Frameworks on iOS (tools/packaging/macos_app.sh,
    # docs/MACOS.md).
    if(IOS)
        set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${KKE_BIN_DIR})
    else()
        set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${KKE_BIN_DIR}/lib)
    endif()
    set(CMAKE_BUILD_RPATH "@executable_path/../lib;@executable_path;@executable_path/..;@executable_path/../Frameworks;@executable_path/Frameworks")
endif()

# ---------------------------------------------------------------------------
# Options — every "lego piece" can be toggled independently.
# ---------------------------------------------------------------------------
option(KKE_ENABLE_VALIDATION "Enable Vulkan validation layers in debug" ON)
option(ENGINE_ENABLE_LUA "Lua 5.5 gameplay scripting (kke::ScriptVM, ScriptModule; docs/SCRIPTING.md)" ON)
# C++ hot reload (task 74b, docs/HOT_RELOAD.md): games export the engine's names so a hot module (kke_add_hot_module)
# can be rebuilt and swapped in while the game runs. Off in Release builds and where it can't work yet. Windows (MinGW,
# task 74c) builds it but is off by default until it is checked on a Windows PC: turn it on with -DKKE_HOT_RELOAD=ON.
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR WIN32 OR ANDROID OR IOS OR EMSCRIPTEN)
    set(_kke_hot_default OFF)
else()
    set(_kke_hot_default ON)
endif()
option(KKE_HOT_RELOAD "C++ hot reload for game code: games export the engine's names for hot modules (docs/HOT_RELOAD.md)" ${_kke_hot_default})
if(KKE_HOT_RELOAD AND WIN32 AND NOT MINGW)
    message(STATUS "KKE_HOT_RELOAD: only MinGW builds on Windows for now (docs/HOT_RELOAD.md); turned off")
    set(KKE_HOT_RELOAD OFF CACHE BOOL "" FORCE)
endif()
option(KKE_ENABLE_NET "Networking over ENet (MIT): kke::NetModule host/join, LAN discovery (docs/NETWORKING.md). Off = offline only; the loopback transport and replication logic still build." ON)
option(KKE_ENABLE_STEAM_AUDIO "Steam Audio (Apache-2.0, Valve) as an optional HRTF backend for headphones: measured HRTFs with elevation, custom SOFA files (docs/AUDIO.md \"Steam Audio\"). Downloads the 180 MB SDK once (Linux and Windows x64) and puts libphonon next to the games." OFF)
# A browser has no UDP: a web build keeps NetModule on the WebSocket
# transport (joining only) and leaves out ENet, servers and the games
# that need them (docs/WEB.md "Online play").
if(KKE_ENABLE_NET AND NOT EMSCRIPTEN)
    set(KKE_NET_UDP ON)
else()
    set(KKE_NET_UDP OFF)
endif()
option(KKE_ENABLE_OPUS_FILES "Play .opus sound files (Ogg Opus): opusfile and libogg (BSD-3) over libopus" ON)
option(KKE_ENABLE_VOICE "Voice chat: Opus (BSD) codec, VoiceModule (docs/NETWORKING.md \"Voice\"). Needs KKE_ENABLE_NET." ON)
option(KKE_ENABLE_VALKEY "Storage on a Valkey/Redis server (hiredis, BSD; docs/STORAGE.md)" ON)
option(KKE_ENABLE_POSTGRES "Storage in PostgreSQL (needs the system libpq, e.g. apt install libpq-dev; docs/STORAGE.md)" OFF)
option(ENGINE_HEADLESS_TEST "Build the headless smoke-test target" ON)
option(KKE_ENABLE_TESTS "Build the unit test suite (tests/)" ON)
option(KKE_ENABLE_BENCHMARKS "Build kke_bench, the headless benchmark suite (tools/benchmarks/, docs/BENCHMARKS.md)" ON)
option(KKE_ENABLE_BOX3D "Fetch and build Box3D (MIT, Erin Catto's 3D physics engine, C17) as a second physics backend library. Nothing uses it until the backend in engine/src/backends/box3d/ exists (docs/BACKEND-MODULE-GUIDE.md, task 228)." OFF)
option(KKE_ENABLE_JOLT "Build the Jolt Physics rigid-body/collision layer (MIT): static world collision, rigid bodies, character controller. See docs/ACTION_PLAN.md 1.1." ON)
set(KKE_PHYSICS_BACKEND "jolt" CACHE STRING "Physics backend a world uses unless a game or KKE_PHYSICS says another (docs/BACKEND-MODULE-GUIDE.md): jolt")
set(KKE_AUDIO_BACKEND "miniaudio" CACHE STRING "Audio backend the engine uses unless KKE_AUDIO_BACKEND is set in the environment (docs/BACKEND-MODULE-GUIDE.md): miniaudio")
option(KKE_UNITY_BUILD "Compile the engine library in combined units of 16 files: a clean build is faster, a one-file edit slower (the whole unit recompiles). For clean builds and CI, not for day-to-day work (docs/BUILDING.md \"Unity build\")." OFF)

# On by default (task 15j): tennis' rubber ball and the physics, sea, jiggle and melt demos need it, and a default build that leaves
# them out hides compile errors in FEMFX code until someone builds the `everything` preset. Off in a browser (the web export
# ships the rigid-body demos only); a build that does not want it says -DKKE_ENABLE_FEMFX=OFF (the low-end-pc, android-x86_64 and server builds do).
if(EMSCRIPTEN)
    set(_kke_femfx_default OFF)
else()
    set(_kke_femfx_default ON)
endif()
option(KKE_ENABLE_FEMFX "Build the vendored, patched AMD FEMFX deformable-physics library (on by default except in a browser; docs/BUILDING.md \"FEMFX\"). See docs/HISTORY.md 'Physics: AMD FEMFX integration'." ${_kke_femfx_default})
option(KKE_ENABLE_COVERAGE "Instrument builds for code coverage (gcc/clang --coverage). See docs/HISTORY.md 'Test suite & coverage'." OFF)
set(KKE_COVERAGE_TOOL "gcov" CACHE STRING "With KKE_ENABLE_COVERAGE: gcov (gcc/clang --coverage, what CI's lcov report reads) or llvm (clang source-based coverage of this project's own code only, read by tools/coverage/report.py; docs/COVERAGE.md).")
set_property(CACHE KKE_COVERAGE_TOOL PROPERTY STRINGS gcov llvm)
option(KKE_WARNINGS_AS_ERRORS "GCC/Clang: fail the build on any -Wall -Wextra warning in the engine, games, tools or tests (third-party code excluded). CI turns this on." OFF)
option(KKE_SHIPPING "Shipping build of a game: compiles out the developer tools players must not reach (debug panels, the Lua console, script hot reload, debug environment switches such as virtual input). See docs/ANTI_CHEAT.md." OFF)
option(KKE_ENABLE_GPU_PROFILER "Request the VulkanProfiler layer (VK_LAYER_PROFILER_unified) at instance creation if installed. See docs/HISTORY.md 'GPU profiler (VulkanProfiler) integration'." OFF)
option(KKE_ENABLE_LTO "Link-time optimisation of the whole program (task 112): about 8% faster and 5% smaller on GCC 16 (docs/DEPENDENCIES.md). Off by default (a link takes minutes and much memory); the release presets turn it on. Ignored in Debug and for the web build." OFF)

# Two ways to build (task 58, docs/BUILDING.md "Two ways to build"):
#   cc0: only free CC0 assets. Licensed or non-free packs (Synty, Unity Asset Store, Mixamo, your sprite and sound packs) are
#        never looked for, whatever is on this machine, so nothing paid can end up in a build, a test run or a download.
#   own: the default. Your own packs are found as always (docs/ASSETS.md); KKE_OWN_ASSETS_DIR bakes the folder that holds
#        them (the one that holds assets/) in as the default asset root, like setting KKE_ASSET_ROOT every time.
set(KKE_ASSETS "own" CACHE STRING "Which assets this build uses: own (your packs, found as docs/ASSETS.md says) or cc0 (free CC0 assets only)")
set_property(CACHE KKE_ASSETS PROPERTY STRINGS own cc0)
set(KKE_OWN_ASSETS_DIR "" CACHE PATH "With KKE_ASSETS=own: the folder that holds your assets/ (baked in as the default KKE_ASSET_ROOT; the environment still wins)")
if(KKE_ASSETS STREQUAL "cc0")
    if(KKE_OWN_ASSETS_DIR)
        message(FATAL_ERROR "KKE_ASSETS=cc0 uses free CC0 assets only, so KKE_OWN_ASSETS_DIR ('${KKE_OWN_ASSETS_DIR}') cannot be set: use KKE_ASSETS=own for your own assets")
    endif()
    add_compile_definitions(KKE_CC0_ONLY=1)
    message(STATUS "KKE_ASSETS=cc0: free CC0 assets only; licensed packs are never looked for")
elseif(KKE_ASSETS STREQUAL "own")
    if(KKE_OWN_ASSETS_DIR)
        if(NOT IS_DIRECTORY "${KKE_OWN_ASSETS_DIR}")
            message(FATAL_ERROR "KKE_OWN_ASSETS_DIR '${KKE_OWN_ASSETS_DIR}' is not a folder: give the folder that holds your assets/ (docs/ASSETS.md)")
        endif()
        file(TO_CMAKE_PATH "${KKE_OWN_ASSETS_DIR}" _kke_own_assets)
        add_compile_definitions("KKE_DEFAULT_ASSET_ROOT=\"${_kke_own_assets}\"")
        message(STATUS "KKE_ASSETS=own: your assets from ${_kke_own_assets}")
    else()
        message(STATUS "KKE_ASSETS=own: your packs are found as docs/ASSETS.md says")
    endif()
else()
    message(FATAL_ERROR "KKE_ASSETS is '${KKE_ASSETS}': use own or cc0")
endif()

if(KKE_ENABLE_COVERAGE)
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(WARNING "KKE_ENABLE_COVERAGE is most meaningful with -DCMAKE_BUILD_TYPE=Debug (no optimization skewing line counts).")
    endif()
    if(KKE_COVERAGE_TOOL STREQUAL "llvm")
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR "KKE_COVERAGE_TOOL=llvm needs clang (-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++).")
        endif()
        # Instrumented below, where this project's own code starts: third-party
        # libraries stay fast and out of the report. Every binary links the
        # profile runtime.
        add_link_options(-fprofile-instr-generate)
    elseif(KKE_COVERAGE_TOOL STREQUAL "gcov")
        add_compile_options(--coverage -O0 -g)
        add_link_options(--coverage)
    else()
        message(FATAL_ERROR "KKE_COVERAGE_TOOL must be gcov or llvm, not '${KKE_COVERAGE_TOOL}'.")
    endif()
endif()

include(FetchContent)
include(build-setup/cmake/web.cmake) # the web export's compile and link flags (EMSCRIPTEN only)

# FEMFX's SIMD code needs AVX2 + FMA on x86, and everything that includes
# its headers must be compiled with the same flags (a mismatch was a real,
# reproduced ABI crash, see engine/CMakeLists.txt). Spelled per compiler.
# On other CPUs (arm64 phones) SIMDe turns the x86 intrinsics into NEON
# (third_party/simde/KKE_VENDORED.md); AMD's code casts __m128 to __m128i by
# reference, which NEON's vector types don't allow under strict aliasing.
# In a browser (Emscripten) SIMDe builds them from WebAssembly's 128-bit
# SIMD instead (-msimd128: every current browser has it).
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|i.86|x86)$" AND NOT EMSCRIPTEN)
    set(KKE_FEMFX_X86 ON)
else()
    set(KKE_FEMFX_X86 OFF)
endif()
if(MSVC)
    set(KKE_FEMFX_SIMD_FLAGS /arch:AVX2)
elseif(KKE_FEMFX_X86)
    set(KKE_FEMFX_SIMD_FLAGS -mavx2 -mfma)
elseif(EMSCRIPTEN)
    set(KKE_FEMFX_SIMD_FLAGS -msimd128 -fno-strict-aliasing)
else()
    set(KKE_FEMFX_SIMD_FLAGS -fno-strict-aliasing)
endif()

# Link-time optimisation (task 112): for every target made after this point, vendored libraries included (Lua and RmlUi gain
# the most). Jolt keeps its own switch (INTERPROCEDURAL_OPTIMIZATION OFF below). The hot-reload libraries and kke_cpu_check say OFF
# on their own targets: a hot library must keep calling the game's copies of the engine's functions, and the CPU check must run
# before any code the optimiser could move AVX2 into.
if(KKE_ENABLE_LTO)
    if(EMSCRIPTEN)
        message(STATUS "KKE_ENABLE_LTO: not used for the web build")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(STATUS "KKE_ENABLE_LTO: not used in a Debug build (it would only slow the link)")
    else()
        include(CheckIPOSupported)
        check_ipo_supported(RESULT _kke_ipo_ok OUTPUT _kke_ipo_why LANGUAGES C CXX)
        if(_kke_ipo_ok)
            set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
            message(STATUS "KKE_ENABLE_LTO: link-time optimisation is on")
        else()
            message(WARNING "KKE_ENABLE_LTO is ON but this compiler cannot do it, so it stays off: ${_kke_ipo_why}")
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Vulkan headers/loader (system SDK — validated via find_package)
# ---------------------------------------------------------------------------
# Only the *headers* are needed at build time: volk loads the Vulkan
# driver at runtime. When there's no Vulkan SDK for the target (cross-
# compiling for Windows from Linux, build-setup/docker/windows.Dockerfile), the
# official headers are fetched instead.
find_package(Vulkan QUIET)
if(NOT Vulkan_FOUND)
    message(STATUS "Vulkan SDK not found for this target: fetching Vulkan-Headers (volk loads the driver at runtime)")
    FetchContent_Declare(
        vulkan_headers
        GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
        GIT_TAG        vulkan-sdk-1.4.363.0
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(vulkan_headers)
    set(Vulkan_INCLUDE_DIR "${vulkan_headers_SOURCE_DIR}/include" CACHE PATH "" FORCE)
    set(Vulkan_INCLUDE_DIRS "${vulkan_headers_SOURCE_DIR}/include")
    if(NOT TARGET Vulkan::Headers)
        add_library(Vulkan::Headers ALIAS Vulkan-Headers)
    endif()
endif()

# ---------------------------------------------------------------------------
# volk — Vulkan meta-loader. One job, does it well.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    # Same Vulkan SDK tag as Vulkan-Headers above and the vendored
    # SPIRV-Cross (third_party/spirv-cross): move the three together.
    # (Not older than 1.4.304: before it CMake 4 warns about volk's
    # cmake_minimum_required.)
    GIT_TAG        vulkan-sdk-1.4.363.0
    GIT_SHALLOW    TRUE
)
set(VOLK_STATIC_DEFINES "")
FetchContent_MakeAvailable(volk)

# ---------------------------------------------------------------------------
# Vulkan Memory Allocator — header-only, saves us from hand-rolled VkDeviceMemory pain.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    vma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG        v3.5.0
    GIT_SHALLOW    TRUE
    SYSTEM
)
FetchContent_MakeAvailable(vma)

# ---------------------------------------------------------------------------
# SDL3 — windowing + input. Built from source so it's identical on every platform.
# ---------------------------------------------------------------------------
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
# SDL 3.4 fails the configure when an optional X11 extension is missing
# (3.2 skipped it quietly). Screensaver (old-X-server screensaver
# inhibit) and XTest (synthetic input) aren't used by the engine.
# libudev (joystick hot-plug) and dbus should be installed: see docs/HISTORY.md.
set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "" FORCE)
set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)      # synthetic input injection: not needed
# Sound goes through miniaudio (AudioModule), never SDL: without this SDL
# probes for ALSA/PulseAudio/JACK at configure time and warns when the dev
# packages are missing, for a subsystem nobody calls.
set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-3.4.20
    GIT_SHALLOW    TRUE
)
# SDL's Wayland protocol XML needs wayland-scanner 1.26+ (see the file).
include(build-setup/cmake/wayland_scanner.cmake)
# CMake 4.4 added policy CMP0219 (macro arguments keep their backslashes)
# and warns when a project that predates it passes backslashes through a
# macro. SDL 3.4.16 does that in its ELF dlopen-notes check, and its C
# snippet is written for the old behaviour (under NEW the escaped quotes
# break the test program and the check wrongly fails). So SDL's
# subproject gets OLD explicitly: same result as today, no warning.
# Older CMake ignores the variable. Drop this once SDL sets the policy.
set(CMAKE_POLICY_DEFAULT_CMP0219 OLD)
FetchContent_MakeAvailable(SDL3)
unset(CMAKE_POLICY_DEFAULT_CMP0219)

# SDL3's own vendored source produces occasional warnings depending on
# which platform backends get compiled (X11, Wayland, KMSDRM, etc. all
# vary by system) — e.g. -Wdiscarded-qualifiers in SDL_string.c,
# -Wunused-variable in the Wayland mouse backend. Not our code to fix,
# and SDL3 is actively maintained upstream, not something this project
# has taken ownership of patching the way third_party/FEMFX has. Given
# warnings from different SDL3 files surface on different systems'
# platform-backend combinations, suppressing broadly for this one
# third-party target is more robust than chasing individual warning
# types file by file as each new system reveals a different one.
if(TARGET SDL3-static)
    target_compile_options(SDL3-static PRIVATE -w)
endif()

# ---------------------------------------------------------------------------
# GLM — header-only math library.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.3 # 1.0.2+: no CMake < 3.10 deprecation warning
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(glm)

# ---------------------------------------------------------------------------
# stb — header-only utilities (stb_image now, more of the stb_* family later).
# ---------------------------------------------------------------------------
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    # stb has no releases: pinned to a commit so every build compiles (and
    # docs/DEPENDENCIES.md describes) the same code. No GIT_SHALLOW: a
    # shallow clone can only check out a branch or tag.
    GIT_TAG        9600522de53973336fa033a289858a4354cbb04c # master, 2026-11-12
)
FetchContent_MakeAvailable(stb)
add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR})

# ---------------------------------------------------------------------------
# Dear ImGui — debug UI and the live editor. The docking branch (dockable,
# tabbed panels with saved layouts). Core + SDL3/Vulkan backends only.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.0-docking
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp # the GL tier's developer UI (kke/DebugUi.h)
    ${imgui_SOURCE_DIR}/backends/imgui_impl_null.cpp    # no window, no GPU: the unit tests' ImGui (engine/src/backends/imgui/test_editor_ui.cpp)
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/src/backends/imgui/TooltipAudit.cpp # the item hooks: the editor's tooltip audit (kke/TooltipAudit.h)
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_include_directories(imgui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine/include) # kke/TooltipAudit.h
target_link_libraries(imgui PUBLIC volk) # the window side is the engine's own (backends/imgui/DebugUi.cpp)
if(ANDROID)
    # imgui_impl_opengl3 calls GLES 3 directly on Android (<GLES3/gl3.h>, no loader there).
    target_link_libraries(imgui PUBLIC GLESv3)
endif()
target_compile_definitions(imgui PUBLIC
    VK_NO_PROTOTYPES
    IMGUI_IMPL_VULKAN_NO_PROTOTYPES
    # Calls ImGui has renamed or replaced do not compile at all, so the next
    # ImGui update shows every one of them instead of quietly redirecting.
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    # The item hooks (one branch per item while off): the editor's tooltip
    # audit listens to them (kke/TooltipAudit.h, task 158-11).
    IMGUI_ENABLE_TEST_ENGINE
    # Tabler Icons, the editor's icons, number theirs past U+FFFF (to U+102F6):
    # 32-bit characters let ImGui draw them (engine/src/backends/imgui/EditorUi.cpp).
    IMGUI_USE_WCHAR32
)

# ---------------------------------------------------------------------------
# RmlUi — HTML/CSS-inspired UI library (game-facing UI, not a debug tool
# like ImGui). Requires a real font engine to initialise at all, so we use
# its bundled FreeType backend (system package, found via find_package)
# rather than a hand-written stub. See engine/include/kke/modules/UiModule.h
# for exactly what is and isn't wired up yet — this is a multi-slice
# integration, and rendering isn't live until a later slice.
# ---------------------------------------------------------------------------
# FreeType: the system's when there is one (Linux packages), otherwise
# built from source (cross builds for Windows/Android have none). The
# override makes RmlUi's own find_package(Freetype) pick up this build.
find_package(Freetype QUIET)
if(NOT Freetype_FOUND AND NOT FREETYPE_FOUND)
    message(STATUS "FreeType not found for this target: building it from source")
    # Colour emoji: Noto Color Emoji keeps each glyph as a PNG picture (its
    # CBDT table), which FreeType reads through libpng. Without it every
    # emoji failed to load (FreeType error 0x7, "unimplemented feature"), so
    # the Windows and Android builds drew none (task 139). zlib and libpng
    # are fetched as plain sources (no CMake of theirs: SOURCE_SUBDIR names a
    # folder that isn't there) and built here as two small static libraries.
    FetchContent_Declare(
        zlib
        GIT_REPOSITORY https://github.com/madler/zlib.git
        GIT_TAG        v1.3.2
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-sources-only
    )
    FetchContent_Declare(
        libpng
        GIT_REPOSITORY https://github.com/pnggroup/libpng.git
        GIT_TAG        v1.6.59
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-sources-only
    )
    FetchContent_MakeAvailable(zlib libpng)
    add_library(kke_zlib STATIC
        ${zlib_SOURCE_DIR}/adler32.c ${zlib_SOURCE_DIR}/compress.c ${zlib_SOURCE_DIR}/crc32.c ${zlib_SOURCE_DIR}/deflate.c
        ${zlib_SOURCE_DIR}/inffast.c ${zlib_SOURCE_DIR}/inflate.c ${zlib_SOURCE_DIR}/inftrees.c ${zlib_SOURCE_DIR}/trees.c
        ${zlib_SOURCE_DIR}/uncompr.c ${zlib_SOURCE_DIR}/zutil.c)
    target_include_directories(kke_zlib SYSTEM PUBLIC ${zlib_SOURCE_DIR})
    # libpng's ready-made default configuration; no CPU-specific filters (a
    # glyph is decoded once, then it sits in the font atlas).
    configure_file(${libpng_SOURCE_DIR}/scripts/pnglibconf.h.prebuilt ${CMAKE_CURRENT_BINARY_DIR}/kke_libpng/pnglibconf.h COPYONLY)
    add_library(kke_libpng STATIC
        ${libpng_SOURCE_DIR}/png.c ${libpng_SOURCE_DIR}/pngerror.c ${libpng_SOURCE_DIR}/pngget.c ${libpng_SOURCE_DIR}/pngmem.c
        ${libpng_SOURCE_DIR}/pngpread.c ${libpng_SOURCE_DIR}/pngread.c ${libpng_SOURCE_DIR}/pngrio.c ${libpng_SOURCE_DIR}/pngrtran.c
        ${libpng_SOURCE_DIR}/pngrutil.c ${libpng_SOURCE_DIR}/pngset.c ${libpng_SOURCE_DIR}/pngtrans.c ${libpng_SOURCE_DIR}/pngwio.c
        ${libpng_SOURCE_DIR}/pngwrite.c ${libpng_SOURCE_DIR}/pngwtran.c ${libpng_SOURCE_DIR}/pngwutil.c)
    target_include_directories(kke_libpng SYSTEM PUBLIC ${libpng_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/kke_libpng)
    target_compile_definitions(kke_libpng PRIVATE PNG_ARM_NEON_OPT=0 PNG_RISCV_RVV_OPT=0 PNG_MIPS_MSA_OPT=0 PNG_MIPS_MMI_OPT=0
                                                  PNG_POWERPC_VSX_OPT=0 PNG_LOONGARCH_LSX_OPT=0 PNG_INTEL_SSE_OPT=0)
    target_link_libraries(kke_libpng PUBLIC kke_zlib)
    set_target_properties(kke_zlib kke_libpng PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(kke_zlib PRIVATE -w)
        target_compile_options(kke_libpng PRIVATE -w)
    endif()
    # FreeType's find_package(PNG) finds this build: the redirects folder is
    # searched before CMake's FindPNG.
    add_library(PNG::PNG INTERFACE IMPORTED GLOBAL)
    target_link_libraries(PNG::PNG INTERFACE kke_libpng)
    file(WRITE ${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/png-config.cmake
         "# Written by kk-engine's CMakeLists.txt: the PNG::PNG target is kke_libpng.\nset(PNG_FOUND TRUE)\nset(PNG_LIBRARIES PNG::PNG)\n")
    set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_PNG OFF CACHE BOOL "" FORCE)
    set(FT_REQUIRE_PNG ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        freetype
        GIT_REPOSITORY https://github.com/freetype/freetype.git
        GIT_TAG        VER-2-15-0 # 2.14+: no CMake < 3.10 deprecation warning
        GIT_SHALLOW    TRUE
        OVERRIDE_FIND_PACKAGE
    )
    FetchContent_MakeAvailable(freetype)
    if(NOT TARGET Freetype::Freetype)
        add_library(Freetype::Freetype ALIAS freetype)
    endif()
    set(FREETYPE_FOUND TRUE)
    set(FREETYPE_LIBRARIES freetype)
    set(FREETYPE_INCLUDE_DIRS "${freetype_SOURCE_DIR}/include")
endif()
set(RMLUI_FONT_ENGINE "freetype" CACHE STRING "" FORCE)
set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
set(RMLUI_LUA_BINDINGS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    rmlui
    GIT_REPOSITORY https://github.com/mikke89/RmlUi.git
    GIT_TAG        6.3
    GIT_SHALLOW    TRUE
    # Makes data-for lists update before their rows (see the script for the
    # bug: "Data array index out of bounds" warnings when a list shrinks).
    PATCH_COMMAND  ${CMAKE_COMMAND} -DRMLUI_SOURCE_DIR=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/patch_rmlui.cmake
    UPDATE_DISCONNECTED TRUE
)
FetchContent_MakeAvailable(rmlui)
# PATCH_COMMAND runs only when the source is first fetched: a tree fetched before a fix was added to the script (a
# shared FETCHCONTENT_BASE_DIR, a FULLY_DISCONNECTED build) never got it, and tests/test_rml_url.cpp failed there
# (cloud 2026-11-26). The script changes nothing on a patched tree, so it runs on every configure as well, and
# editing it configures again.
execute_process(COMMAND ${CMAKE_COMMAND} -DRMLUI_SOURCE_DIR=${rmlui_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/patch_rmlui.cmake
                RESULT_VARIABLE kke_rmlui_patched)
if(NOT kke_rmlui_patched EQUAL 0)
    message(FATAL_ERROR "build-setup/cmake/patch_rmlui.cmake failed on ${rmlui_SOURCE_DIR}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/patch_rmlui.cmake)
# Link-time optimisation (task 112) finds things in vendored code the compiler alone did not: RmlUi's decorators allocate an array
# whose size the optimiser sees as -1 on a path that never runs. GCC reports it at the link, not at the library's compile, so the
# flag is a link option that travels with the library to whatever links it.
if(TARGET rmlui_core)
    target_link_options(rmlui_core INTERFACE $<$<CXX_COMPILER_ID:GNU>:-Walloc-size-larger-than=18446744073709551615>)
endif()

# ---------------------------------------------------------------------------
# nlohmann/json — the engine's one JSON library. Foundational rather than
# optional: game.json manifests, the marketplace index, and (eventually)
# save data are all specified to be JSON — see GameManifest.h and the
# docs/HISTORY.md's "Game folder convention & marketplace" section.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# ---------------------------------------------------------------------------
# FlatBuffers — baked data (.kkb, docs/BAKING_DATA.md): scenes checked once
# by kke_bakedata and read in place at load, verified first. Apache-2.0.
# Only its header-only runtime is used, vendored in third_party/flatbuffers:
# the generated readers are committed (engine/generated/baked/, from
# engine/schemas/ by tools/bakedata/regen_schemas.sh), so no build,
# Android's included, needs flatc.
# ---------------------------------------------------------------------------
add_library(kke_flatbuffers INTERFACE)
# The generated readers sit outside engine/src and come in as system
# headers: generated code, like the vendored runtime, isn't ours to lint.
target_include_directories(kke_flatbuffers SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/flatbuffers/include
                                                            ${CMAKE_CURRENT_SOURCE_DIR}/engine/generated)

# ---------------------------------------------------------------------------
# spdlog — the engine's one logging library. Async by design (see
# engine/include/kke/Log.h): log calls push onto a queue consumed by a
# background thread, so a burst of log lines never blocks the render/game
# thread waiting on stdout I/O. Header+source, MIT licensed.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG        v1.17.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(spdlog)

# ---------------------------------------------------------------------------
# ufbx — FBX (and OBJ) loading for art packs like Synty's: meshes,
# materials, skeletons, skin weights, animations. MIT licensed, a single
# .c/.h pair with no dependencies of its own (see kke/ModelAsset.h).
# Chosen over assimp for being small, fast to build, and very thorough on
# FBX specifically, which is the format most asset-store packs ship.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    ufbx
    GIT_REPOSITORY https://github.com/ufbx/ufbx.git
    GIT_TAG        v0.23.1
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(ufbx)
if(NOT TARGET ufbx)
    add_library(ufbx STATIC ${ufbx_SOURCE_DIR}/ufbx.c)
    target_include_directories(ufbx PUBLIC ${ufbx_SOURCE_DIR})
    set_target_properties(ufbx PROPERTIES POSITION_INDEPENDENT_CODE ON)
    # Always optimized, same reasoning as FEMFX: nobody steps through the
    # FBX parser, and a Debug -O0 parse of a big pack is needlessly slow.
    target_compile_options(ufbx PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()

# ---------------------------------------------------------------------------
# miniz — reading .zip files dropped on the editor (kke/AssetImport.h: File >
# Import unpacks a zip into the game's assets, one file at a time, so a zip
# of any size works, ZIP64 included). MIT, small, no dependencies of its own.
# A fetched library whose CMakeLists asks for a CMake older than 3.5: made available without CMake's deprecation
# notice about it (the notice is about their file, not ours; the build stays free of warnings).
macro(kke_quiet_old_cmake name)
    set(_kke_warn_dep "$CACHE{CMAKE_WARN_DEPRECATED}")
    set(CMAKE_WARN_DEPRECATED OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(${name})
    if(_kke_warn_dep STREQUAL "")
        unset(CMAKE_WARN_DEPRECATED CACHE)
    else()
        set(CMAKE_WARN_DEPRECATED "${_kke_warn_dep}" CACHE BOOL "" FORCE)
    endif()
endmacro()

# ---------------------------------------------------------------------------
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG        3.0.2
    GIT_SHALLOW    TRUE
)
kke_quiet_old_cmake(miniz) # miniz 3.0.2 still asks for CMake 3.4
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# libwebp — reading .webp pictures dropped on the editor: the import turns
# them into a PNG the engine draws (kke/AssetImport.h). Decoder and demuxer
# only (the first frame of an animated one); BSD-3-Clause, Google's own.
# ---------------------------------------------------------------------------
foreach(_webp_off WEBP_BUILD_ANIM_UTILS WEBP_BUILD_CWEBP WEBP_BUILD_DWEBP WEBP_BUILD_GIF2WEBP WEBP_BUILD_IMG2WEBP
        WEBP_BUILD_VWEBP WEBP_BUILD_WEBPINFO WEBP_BUILD_WEBPMUX WEBP_BUILD_EXTRAS WEBP_BUILD_WEBP_JS WEBP_BUILD_FUZZTEST
        WEBP_BUILD_LIBWEBPMUX WEBP_USE_THREAD)
    set(${_webp_off} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(
    libwebp
    GIT_REPOSITORY https://github.com/webmproject/libwebp.git
    GIT_TAG        v1.5.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(libwebp)
foreach(_webp_t webp webpdemux sharpyuv)
    if(TARGET ${_webp_t})
        set_target_properties(${_webp_t} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Monocypher — BLAKE2b hashing and EdDSA signatures for sealed game data
# (kke/PackSeal.h, docs/ANTI_CHEAT.md). BSD-2 / CC0, one .c/.h pair, no
# dependencies, constant-time. Always optimized: hashing a whole pack at
# -O0 would make startup checks needlessly slow.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    monocypher
    GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git
    GIT_TAG        4.0.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(monocypher)
add_library(kke_monocypher STATIC ${monocypher_SOURCE_DIR}/src/monocypher.c)
target_include_directories(kke_monocypher SYSTEM PUBLIC ${monocypher_SOURCE_DIR}/src)
set_target_properties(kke_monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(kke_monocypher PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)

# ---------------------------------------------------------------------------
# bc7enc — BC7 texture compression and decoding (kke/TextureCompress.h,
# ENG-F60). MIT or public domain; vendored in third_party/bc7enc (three
# files: no pull mirror needed). Optimized in Debug too: kke_texcook and
# the decode fallback are pure number crunching.
add_library(kke_bc7enc STATIC third_party/bc7enc/bc7enc.c third_party/bc7enc/bc7decomp.cpp)
target_include_directories(kke_bc7enc SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/bc7enc)
set_target_properties(kke_bc7enc PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(kke_bc7enc PRIVATE -w $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()

# ---------------------------------------------------------------------------
# OpenXR — VR and AR headsets (kke/Xr.h, ENG-F20, docs/XR.md). The Khronos
# loader (Apache-2.0 OR MIT), vendored in third_party/openxr. Linux and
# Windows; nothing changes for a game until a headset is asked for
# (KKE_XR=1 or kke::xr::request()).
if(ANDROID OR APPLE)
    set(_kke_xr_default OFF)
else()
    set(_kke_xr_default ON)
endif()
option(KKE_ENABLE_XR "OpenXR headsets (vendored Khronos loader)" ${_kke_xr_default})
if(KKE_ENABLE_XR)
    add_subdirectory(third_party/openxr)
endif()

# HarfBuzz 15.1.0 — text shaping for the game UI (ENG-F84): Devanagari and the
# other Indic scripts, Thai, combining marks. MIT ("Old MIT"); vendored in
# third_party/harfbuzz (its src/ only, built as one unit: harfbuzz.cc), so CI
# needs no new pull mirror. With FreeType, for hb-ft.
add_library(kke_harfbuzz STATIC third_party/harfbuzz/src/harfbuzz.cc)
target_include_directories(kke_harfbuzz SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/harfbuzz/src)
target_compile_definitions(kke_harfbuzz PRIVATE HAVE_FREETYPE=1)
target_link_libraries(kke_harfbuzz PUBLIC Freetype::Freetype)
set_target_properties(kke_harfbuzz PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(kke_harfbuzz PRIVATE -w $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()
# RmlUi's HarfBuzz font engine (its sample, MIT), adapted in
# third_party/rmlui-harfbuzz (KKE_VENDORED.md says what changed): shaping per
# script run, marks placed where the fallback font puts them, RmlUi's
# public headers only (RmlUi is a DLL on Windows).
file(GLOB KKE_RMLUI_HB_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rmlui-harfbuzz/*.cpp)
add_library(kke_rmlui_harfbuzz STATIC ${KKE_RMLUI_HB_SOURCES})
target_include_directories(kke_rmlui_harfbuzz SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rmlui-harfbuzz)
target_link_libraries(kke_rmlui_harfbuzz PUBLIC RmlUi::Core kke_harfbuzz Freetype::Freetype)
set_target_properties(kke_rmlui_harfbuzz PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(kke_rmlui_harfbuzz PRIVATE -w)
endif()

# ImGuizmo (MIT), vendored in third_party/imguizmo (KKE_VENDORED.md): the
# editor's move/rotate/scale handles, drawn through ImGui.
add_library(kke_imguizmo STATIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imguizmo/ImGuizmo.cpp)
target_include_directories(kke_imguizmo SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imguizmo)
target_link_libraries(kke_imguizmo PUBLIC imgui)
set_target_properties(kke_imguizmo PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(kke_imguizmo PRIVATE -w)
endif()

# RmlUi's GL3 renderer (MIT), adapted in third_party/rmlui-gl3 (KKE_VENDORED.md):
# the game UI on the GL tier, desktop GL 3.3 or GLES 3 chosen at run time.
add_library(kke_rmlui_gl3 STATIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rmlui-gl3/RmlUi_Renderer_GL3.cpp)
target_include_directories(kke_rmlui_gl3 SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rmlui-gl3)
target_link_libraries(kke_rmlui_gl3 PUBLIC RmlUi::Core)
set_target_properties(kke_rmlui_gl3 PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(kke_rmlui_gl3 PRIVATE -w)
endif()

# ---------------------------------------------------------------------------
# SPIRV-Cross — our SPIR-V shaders as GLSL 330 / GLSL ES 300 for the OpenGL
# backend (kke/rhi/GlDevice.h, docs/plans/rhi.md R2). Apache-2.0 (spirv.hpp,
# GLSL.std.450.h: MIT); vendored in third_party/spirv-cross, the GLSL path only.
add_library(kke_spirv_cross STATIC
    third_party/spirv-cross/spirv_cfg.cpp
    third_party/spirv-cross/spirv_cross.cpp
    third_party/spirv-cross/spirv_cross_parsed_ir.cpp
    third_party/spirv-cross/spirv_parser.cpp
    third_party/spirv-cross/spirv_glsl.cpp)
target_include_directories(kke_spirv_cross SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/spirv-cross)
set_target_properties(kke_spirv_cross PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(kke_spirv_cross PRIVATE -w) # third-party warnings are not ours
endif()

# ---------------------------------------------------------------------------
# astc-encoder — ASTC texture compression and decoding (kke/TextureCompress.h,
# ENG-F60). Apache-2.0; vendored in third_party/astcenc (the codec library).
# The portable SIMD path: SSE2 on x86-64 (every x86-64 CPU has it), NEON on
# arm64, plain C++ elsewhere. Optimized in Debug too, like bc7enc.
file(GLOB KKE_ASTCENC_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/astcenc/astcenc_*.cpp)
add_library(kke_astcenc STATIC ${KKE_ASTCENC_SOURCES})
# Not in the link-time optimisation (task 112): astcenc's block-size tables trip GCC's -Wstringop-overflow when it sees across files,
# and the texture compressor is already built for speed.
set_target_properties(kke_astcenc PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
target_include_directories(kke_astcenc SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/astcenc)
set_target_properties(kke_astcenc PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    target_compile_definitions(kke_astcenc PUBLIC ASTCENC_SSE=20 ASTCENC_AVX=0 ASTCENC_POPCNT=0 ASTCENC_F16C=0 ASTCENC_NEON=0 ASTCENC_SVE=0)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64")
    target_compile_definitions(kke_astcenc PUBLIC ASTCENC_SSE=0 ASTCENC_AVX=0 ASTCENC_POPCNT=0 ASTCENC_F16C=0 ASTCENC_NEON=1 ASTCENC_SVE=0)
else()
    target_compile_definitions(kke_astcenc PUBLIC ASTCENC_SSE=0 ASTCENC_AVX=0 ASTCENC_POPCNT=0 ASTCENC_F16C=0 ASTCENC_NEON=0 ASTCENC_SVE=0)
endif()
if(NOT MSVC)
    target_compile_options(kke_astcenc PRIVATE -w $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()

# ---------------------------------------------------------------------------
# FidelityFX Super Resolution 2.2 — temporal upscaling (ENG-F14,
# kke/Upscale.h). MIT; vendored in third_party/fidelityfx-fsr2 (the API and
# its Vulkan backend, no DX12, no tools). AMD builds its shader permutation
# headers with a Windows-only compiler: tools/fsr2/gen_permutations.py
# does the same with glslang at build time (needs Python 3).
find_package(Python3 COMPONENTS Interpreter QUIET)
# The offline manual: the whole manual as a book of HTML pages in runtime/manual/ (parts and chapters, search, the Lua
# and C++ reference, pictures), so the program folder carries its own manual and the editor's Help > Manual opens it
# with no internet (tools/docs_site/offline_manual.py -> book.py; standard library only). The website is the same book.
# Not on phones, consoles or the web: those ship games, not the editor.
if(Python3_Interpreter_FOUND AND NOT (EMSCRIPTEN OR ANDROID OR IOS))
    file(GLOB_RECURSE KKE_MANUAL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/docs/*.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/manual/media/* ${CMAKE_CURRENT_SOURCE_DIR}/tools/docs_site/book/*
        ${CMAKE_CURRENT_SOURCE_DIR}/games/*/README.md ${CMAKE_CURRENT_SOURCE_DIR}/demos/*/README.md
        ${CMAKE_CURRENT_SOURCE_DIR}/engine/include/kke/*.h)
    add_custom_command(OUTPUT ${KKE_RUNTIME_DIR}/manual/index.html
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/docs_site/offline_manual.py ${KKE_RUNTIME_DIR}/manual
        DEPENDS ${KKE_MANUAL_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/tools/docs_site/offline_manual.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/docs_site/book.py ${CMAKE_CURRENT_SOURCE_DIR}/tools/docs_site/book_markdown.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/docs_site/manual.py ${CMAKE_CURRENT_SOURCE_DIR}/engine/api/kke_lua_api.json
            ${CMAKE_CURRENT_SOURCE_DIR}/engine/api/kke_examples.json ${CMAKE_CURRENT_SOURCE_DIR}/assets/branding/generated/app-128.png
        COMMENT "The offline manual (runtime/manual/, docs/EDITOR.md \"Help\")" VERBATIM)
    add_custom_target(kke_manual ALL DEPENDS ${KKE_RUNTIME_DIR}/manual/index.html)
endif()
# The Lua API as LuaLS annotation files (engine/api/lua, made by tools/api_index/lua_index.py) in runtime/api/lua, so
# the editor's Code view knows the engine's functions in a packaged build too (b41 lessons: with no source tree next
# to it, about 34 false "undefined global" warnings). Not on phones, consoles or the web: no editor there.
if(NOT (EMSCRIPTEN OR ANDROID OR IOS))
    file(GLOB KKE_LUA_API_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/engine/api/lua/*.lua)
    set(KKE_LUA_API_COPIES)
    foreach(f ${KKE_LUA_API_FILES})
        get_filename_component(n ${f} NAME)
        add_custom_command(OUTPUT ${KKE_RUNTIME_DIR}/api/lua/${n}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${f} ${KKE_RUNTIME_DIR}/api/lua/${n}
            DEPENDS ${f} VERBATIM)
        list(APPEND KKE_LUA_API_COPIES ${KKE_RUNTIME_DIR}/api/lua/${n})
    endforeach()
    add_custom_target(kke_lua_api_files ALL DEPENDS ${KKE_LUA_API_COPIES})
endif()
option(KKE_ENABLE_FSR2 "FSR 2 temporal upscaling (needs Python 3 and glslang to build its shaders)" ON)
if(KKE_ENABLE_FSR2 AND NOT Python3_Interpreter_FOUND)
    message(STATUS "FSR 2: no Python 3, off (FSR 1 stays)")
    set(KKE_ENABLE_FSR2 OFF)
endif()
if(KKE_ENABLE_FSR2)
    find_program(KKE_FSR2_GLSLANG NAMES glslangValidator glslc HINTS ${ANDROID_NDK}/shader-tools/${ANDROID_NDK_HOST_SYSTEM_NAME})
    if(NOT KKE_FSR2_GLSLANG)
        message(STATUS "FSR 2: no glslangValidator or glslc, off (FSR 1 stays)")
        set(KKE_ENABLE_FSR2 OFF)
    endif()
endif()
if(KKE_ENABLE_FSR2)
    set(KKE_FSR2_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr2/src/ffx-fsr2-api)
    set(KKE_FSR2_GEN ${CMAKE_CURRENT_BINARY_DIR}/fsr2_permutations)
    file(GLOB KKE_FSR2_SHADER_SOURCES ${KKE_FSR2_DIR}/shaders/*.h ${KKE_FSR2_DIR}/shaders/*.glsl)
    set(KKE_FSR2_HEADERS)
    foreach(pass tcr_autogen autogen_reactive accumulate compute_luminance_pyramid depth_clip lock reconstruct_previous_depth rcas)
        list(APPEND KKE_FSR2_HEADERS ${KKE_FSR2_GEN}/ffx_fsr2_${pass}_pass_permutations.h)
    endforeach()
    add_custom_command(
        OUTPUT ${KKE_FSR2_HEADERS}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/fsr2/gen_permutations.py ${KKE_FSR2_GLSLANG} ${KKE_FSR2_DIR}/shaders ${KKE_FSR2_GEN}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fsr2/gen_permutations.py ${KKE_FSR2_SHADER_SOURCES}
        COMMENT "FSR 2 shader permutations (glslang)")
    add_library(kke_fsr2 STATIC
        ${KKE_FSR2_DIR}/ffx_fsr2.cpp ${KKE_FSR2_DIR}/ffx_assert.cpp
        ${KKE_FSR2_DIR}/vk/ffx_fsr2_vk.cpp ${KKE_FSR2_DIR}/vk/shaders/ffx_fsr2_shaders_vk.cpp
        ${KKE_FSR2_HEADERS})
    target_include_directories(kke_fsr2 SYSTEM PUBLIC ${KKE_FSR2_DIR} ${KKE_FSR2_DIR}/vk)
    target_include_directories(kke_fsr2 PRIVATE ${KKE_FSR2_GEN} ${Vulkan_INCLUDE_DIRS})
    target_compile_definitions(kke_fsr2 PUBLIC KKE_HAS_FSR2=1 FFX_GCC=1)
    target_link_libraries(kke_fsr2 PRIVATE volk)
    # Not in the link-time optimisation (task 112): FSR 2 and FSR 3 both define structs with the same names and different layouts
    # (FfxResourceBinding, FfxPipelineState ...), which LTO reports as C++ One Definition Rule violations. Apart, they never meet.
    set_target_properties(kke_fsr2 PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
    set_target_properties(kke_fsr2 PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17) # std::wstring_convert, gone from newer standards
    if(NOT MSVC)
        target_compile_options(kke_fsr2 PRIVATE -w -include ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr2/kke_compat.h)
    endif()
endif()

# ---------------------------------------------------------------------------
# FidelityFX Super Resolution 3.1 upscaler (ENG-F14, kke/Upscale.h). MIT;
# vendored in third_party/fidelityfx-fsr3 (from the AMD FSR SDK 2.4.0, FSR 3.1.6: the
# upscaler, frame interpolation and optical flow for frame generation, the
# shared Vulkan backend; not AMD's frame generation swapchain, no DX12, no
# tools). Same build-time shader step as FSR 2: tools/fsr3/gen_permutations.py.
option(KKE_ENABLE_FSR3 "FSR 3.1 temporal upscaling (needs what FSR 2 needs)" ON)
if(KKE_ENABLE_FSR3 AND NOT KKE_ENABLE_FSR2)
    message(STATUS "FSR 3.1: needs the FSR 2 build tools (Python 3, glslang), off")
    set(KKE_ENABLE_FSR3 OFF)
endif()
if(KKE_ENABLE_FSR3)
    set(KKE_FSR3_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr3/sdk)
    set(KKE_FSR3_GEN ${CMAKE_CURRENT_BINARY_DIR}/fsr3_permutations)
    # AMD's GPU headers (shared by HLSL and GLSL) and kke's GLSL side (sdk/glsl:
    # the SDK is HLSL-only since 2.0, see third_party/fidelityfx-fsr3/KKE_VENDORED.md).
    file(GLOB KKE_FSR3_GPU_HEADERS ${KKE_FSR3_DIR}/api/internal/gpu/*.h ${KKE_FSR3_DIR}/glsl/*.h
        ${KKE_FSR3_DIR}/upscalers/fsr3/include/gpu/*/*.h ${KKE_FSR3_DIR}/framegeneration/fsr3/include/gpu/*/*.h
        ${KKE_FSR3_DIR}/glsl/*/*.h)
    set(KKE_FSR3_HEADERS)
    foreach(effect fsr3upscaler frameinterpolation opticalflow)
        file(GLOB KKE_FG_SOURCES ${KKE_FSR3_DIR}/glsl/passes/${effect}/*.glsl)
        set(KKE_FG_HEADERS)
        foreach(glsl ${KKE_FG_SOURCES})
            get_filename_component(pass ${glsl} NAME_WE)
            foreach(variant "" _16bit _wave64 _wave64_16bit)
                list(APPEND KKE_FG_HEADERS ${KKE_FSR3_GEN}/${pass}${variant}_permutations.h)
            endforeach()
        endforeach()
        add_custom_command(
            OUTPUT ${KKE_FG_HEADERS}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/fsr3/gen_permutations.py ${KKE_FSR2_GLSLANG}
                ${KKE_FSR3_DIR}/glsl/passes/${effect} ${KKE_FSR3_DIR} ${KKE_FSR3_GEN} ${effect}
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fsr3/gen_permutations.py ${KKE_FG_SOURCES} ${KKE_FSR3_GPU_HEADERS}
            COMMENT "FSR 3.1 shader permutations: ${effect} (glslang)")
        list(APPEND KKE_FSR3_HEADERS ${KKE_FG_HEADERS})
    endforeach()
    add_library(kke_fsr3 STATIC
        ${KKE_FSR3_DIR}/upscalers/fsr3/internal/ffx_fsr3upscaler.cpp
        ${KKE_FSR3_DIR}/upscalers/fsr3/internal/ffx_fsr3upscaler_shaderblobs.cpp
        ${KKE_FSR3_DIR}/framegeneration/fsr3/internal/ffx_frameinterpolation.cpp
        ${KKE_FSR3_DIR}/framegeneration/fsr3/internal/ffx_frameinterpolation_shaderblobs.cpp
        ${KKE_FSR3_DIR}/framegeneration/fsr3/internal/ffx_opticalflow.cpp
        ${KKE_FSR3_DIR}/framegeneration/fsr3/internal/ffx_opticalflow_shaderblobs.cpp
        ${KKE_FSR3_DIR}/backend/vk/ffx_vk.cpp
        ${KKE_FSR3_DIR}/api/internal/ffx_assert.cpp
        ${KKE_FSR3_DIR}/api/internal/ffx_message.cpp
        ${KKE_FSR3_DIR}/api/internal/ffx_object_management.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr3/kke_backends.cpp
        ${KKE_FSR3_HEADERS})
    # The engine includes <sdk/backend/vk/ffx_vk.h> and so on: the SDK's own layout.
    target_include_directories(kke_fsr3 SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr3)
    target_include_directories(kke_fsr3 PRIVATE ${KKE_FSR3_GEN} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr3/kke ${Vulkan_INCLUDE_DIRS})
    target_compile_definitions(kke_fsr3 PUBLIC KKE_HAS_FSR3=1 FFX_GCC=1 PRIVATE FFX_FSR3UPSCALER=1 FFX_FI=1 FFX_OF=1)
    target_link_libraries(kke_fsr3 PRIVATE volk)
    set_target_properties(kke_fsr3 PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF) # see kke_fsr2
    set_target_properties(kke_fsr3 PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 20) # std::span (SDK 2.x)
    if(NOT MSVC)
        target_compile_options(kke_fsr3 PRIVATE -w -include ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx-fsr3/kke_compat.h)
    endif()
endif()

# ---------------------------------------------------------------------------
# yaml-cpp — YAML for data files that also come as JSON (kke/DataFile.h):
# pack.yml, mods.yml, game.yml work the same as their .json twins. MIT.
# Only used inside the engine library (PRIVATE), converted to JSON there.
# ---------------------------------------------------------------------------
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    yaml_cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG        yaml-cpp-0.9.0
    GIT_SHALLOW    TRUE
    SYSTEM
)
FetchContent_MakeAvailable(yaml_cpp)
set_target_properties(yaml-cpp PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# meshoptimizer — mesh LODs for crowds (kke/MeshLod.h): welds duplicate
# vertices and simplifies a character to a fraction of its triangles while
# keeping each vertex's bone weights. MIT, Arseny Kapoulkine. Only used
# inside the engine library (PRIVATE).
# ---------------------------------------------------------------------------
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
    GIT_TAG        v1.3
    GIT_SHALLOW    TRUE
    SYSTEM
)
FetchContent_MakeAvailable(meshoptimizer)
set_target_properties(meshoptimizer PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# miniaudio — audio output device on every platform (ALSA/PulseAudio/
# PipeWire/JACK, WASAPI, CoreAudio, AAudio/OpenSL, Web Audio) plus WAV/
# FLAC/MP3 decoding (Ogg Vorbis through stb_vorbis). Public domain / MIT-0, one .c/.h pair. Only the
# device and decoders are used: mixing is our own (kke::AudioMixer,
# docs/AUDIO.md), so the engine/node-graph/resource-manager parts are compiled
# out. Falls back to its null device when there's no sound card.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.26
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  kke-no-cmake # fetch only: its own CMakeLists builds examples/tests we don't want
)
FetchContent_MakeAvailable(miniaudio)
# Ogg Vorbis is not in miniaudio: stb_vorbis (from the stb checkout above) is built beside it,
# warnings off because it is someone else's code.
add_library(kke_miniaudio STATIC ${miniaudio_SOURCE_DIR}/miniaudio.c engine/src/backends/miniaudio/StbVorbis.c)
set_source_files_properties(engine/src/backends/miniaudio/StbVorbis.c PROPERTIES COMPILE_OPTIONS -w)
target_include_directories(kke_miniaudio PUBLIC ${miniaudio_SOURCE_DIR})
target_include_directories(kke_miniaudio PRIVATE ${stb_SOURCE_DIR})
target_compile_definitions(kke_miniaudio PUBLIC MA_NO_ENGINE MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH MA_NO_ENCODING MA_NO_GENERATION)
set_target_properties(kke_miniaudio PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(kke_miniaudio PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
find_package(Threads REQUIRED)
target_link_libraries(kke_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(UNIX AND NOT APPLE)
    target_link_libraries(kke_miniaudio PUBLIC m)
endif()

# ---------------------------------------------------------------------------
# GoogleTest — the unit test framework for this engine's pure-logic code
# (manifest parsing, marketplace dedup, text-escaping — see docs/HISTORY.md "Test
# suite & coverage"). Deliberately NOT used to unit-test Vulkan/GPU code;
# that stays verified the way it already has been, by actually building
# and running the engine headlessly against lavapipe.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_TESTS)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.18.0
        GIT_SHALLOW    TRUE
    )
    # Static, whatever RmlUi's BUILD_SHARED_LIBS=ON cache option says:
    # a shared gtest/gmock with static libgcc fails to link on MinGW
    # (duplicate _Unwind_Resume), and tests don't need DLLs anyway.
    set(KKE_SAVED_SHARED ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_MakeAvailable(googletest)
    set(BUILD_SHARED_LIBS ${KKE_SAVED_SHARED})
endif()

# ---------------------------------------------------------------------------
# Lua 5.5 — gameplay scripting (kke::ScriptVM, ScriptModule; docs/SCRIPTING.md).
# MIT licensed, ~30 C files. Compiled as C++ on purpose: Lua then raises
# errors as C++ exceptions instead of longjmp, so an error thrown inside
# an engine binding unwinds its C++ objects properly.
# ---------------------------------------------------------------------------
if(ENGINE_ENABLE_LUA)
    FetchContent_Declare(
        lua
        # Two places, tried in order: lua.org and the mirror lua.org itself lists
        # (lua.org/mirrors.html). Same file, so the one checksum covers both.
        URL https://www.lua.org/ftp/lua-5.5.1.tar.gz
            https://www.tecgraf.puc-rio.br/lua/mirror/ftp/lua-5.5.1.tar.gz
        URL_HASH SHA256=1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce
        # FALSE: the files get the time they were unpacked, not the tarball's old dates. With
        # the old dates an existing build folder kept the previous Lua's objects after a
        # version change (5.4 to 5.5: undefined luaopen_ functions at link).
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    )
    FetchContent_MakeAvailable(lua)
    file(GLOB LUA_CORE_SOURCES ${lua_SOURCE_DIR}/src/*.c)
    list(FILTER LUA_CORE_SOURCES EXCLUDE REGEX ".*/(lua|luac|onelua)\\.c$")
    set_source_files_properties(${LUA_CORE_SOURCES} PROPERTIES LANGUAGE CXX)
    add_library(lua_lib STATIC ${LUA_CORE_SOURCES})
    # LTO (task 112) inlines luaL_addlstring into string.gsub and warns about a copy length of -2 on a path Lua's own checks rule
    # out; reported at the link, so a link option that travels with the library.
    target_link_options(lua_lib INTERFACE $<$<CXX_COMPILER_ID:GNU>:-Wno-stringop-overflow>)
    target_include_directories(lua_lib PUBLIC ${lua_SOURCE_DIR}/src)
    set_target_properties(lua_lib PROPERTIES POSITION_INDEPENDENT_CODE ON LINKER_LANGUAGE CXX)
    if(UNIX)
        target_compile_definitions(lua_lib PRIVATE LUA_USE_POSIX)
    endif()
    # Always optimized: nobody steps through the Lua VM, and scripts run in it.
    target_compile_options(lua_lib PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()

# ---------------------------------------------------------------------------
# ENet 1.3.18 — the default network transport (docs/NETWORKING.md). MIT, plain C,
# every OS. Built from its sources here (its own CMakeLists predates the
# CMake versions we require); the HAS_* feature macros are what its
# configure script would find on any current Linux/macOS libc.
# ---------------------------------------------------------------------------
if(KKE_NET_UDP)
    FetchContent_Declare(
        enet
        GIT_REPOSITORY https://github.com/lsalzman/enet.git
        GIT_TAG        v1.3.18
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake
    )
    FetchContent_MakeAvailable(enet)
    set(KKE_ENET_SOURCES callbacks.c compress.c host.c list.c packet.c peer.c protocol.c)
    if(WIN32)
        list(APPEND KKE_ENET_SOURCES win32.c)
    else()
        list(APPEND KKE_ENET_SOURCES unix.c)
    endif()
    list(TRANSFORM KKE_ENET_SOURCES PREPEND ${enet_SOURCE_DIR}/)
    add_library(kke_enet STATIC ${KKE_ENET_SOURCES})
    target_include_directories(kke_enet SYSTEM PUBLIC ${enet_SOURCE_DIR}/include)
    set_target_properties(kke_enet PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(WIN32)
        target_link_libraries(kke_enet PUBLIC ws2_32 winmm)
    else()
        target_compile_definitions(kke_enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1
                                   HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
    endif()
endif()

# ---------------------------------------------------------------------------
# Recast & Detour (recastnavigation, zlib): navigation meshes and path
# finding for the AI core (kke::ai::NavMesh, docs/AI.md). Only the four
# runtime libraries are compiled, directly (its own CMake also builds the
# demo and tests).
# ---------------------------------------------------------------------------
FetchContent_Declare(
    recastnavigation
    GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
    GIT_TAG        v1.6.0
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  kke-not-a-dir # sources only; see above
    # Emscripten's clang warning in dtNavMesh::init (see the script).
    PATCH_COMMAND  ${CMAKE_COMMAND} -DRECAST_SOURCE_DIR=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/patch_recast.cmake
)
FetchContent_MakeAvailable(recastnavigation)
file(GLOB KKE_RECAST_SOURCES
    ${recastnavigation_SOURCE_DIR}/Recast/Source/*.cpp
    ${recastnavigation_SOURCE_DIR}/Detour/Source/*.cpp
    ${recastnavigation_SOURCE_DIR}/DetourCrowd/Source/*.cpp
    ${recastnavigation_SOURCE_DIR}/DetourTileCache/Source/*.cpp)
add_library(kke_recast STATIC ${KKE_RECAST_SOURCES})
target_include_directories(kke_recast SYSTEM PUBLIC
    ${recastnavigation_SOURCE_DIR}/Recast/Include
    ${recastnavigation_SOURCE_DIR}/Detour/Include
    ${recastnavigation_SOURCE_DIR}/DetourCrowd/Include
    ${recastnavigation_SOURCE_DIR}/DetourTileCache/Include)
set_target_properties(kke_recast PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Optimized even in Debug: building a navmesh at -O0 takes seconds.
if(NOT MSVC)
    target_compile_options(kke_recast PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()

# ---------------------------------------------------------------------------
# genann (zlib): a small feed-forward neural network in one C file, with
# backpropagation. Teaching animals by example trains it on the device
# (kke::ai::LearnedPolicy, docs/AI.md "Teaching by example").
# ---------------------------------------------------------------------------
FetchContent_Declare(
    genann
    GIT_REPOSITORY https://github.com/codeplea/genann.git
    GIT_TAG        v1.1.1
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  kke-not-a-dir # one C file, compiled below
)
FetchContent_MakeAvailable(genann)
add_library(kke_genann STATIC ${genann_SOURCE_DIR}/genann.c)
target_include_directories(kke_genann SYSTEM PUBLIC ${genann_SOURCE_DIR})
set_target_properties(kke_genann PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_link_libraries(kke_genann PRIVATE m)
endif()

# ---------------------------------------------------------------------------
# SQLite — the built-in store (kke::storage, docs/STORAGE.md): public
# domain, one C file, nothing for players or server owners to install.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    sqlite
    # 3.53.4 and later: its strchr/strrchr results are const-correct, which GCC 15+
    # (C23 by default, where glibc's strchr keeps the argument's const)
    # needs; 3.50.4 warned with -Wdiscarded-qualifiers there.
    URL      https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
    URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9
    # GCC 16 Release warning in sqlite3ColumnSetColl (BUG-087; see the script).
    PATCH_COMMAND ${CMAKE_COMMAND} -DSQLITE_SOURCE_DIR=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/patch_sqlite.cmake
)
FetchContent_MakeAvailable(sqlite)
add_library(kke_sqlite STATIC ${sqlite_SOURCE_DIR}/sqlite3.c)
target_include_directories(kke_sqlite SYSTEM PUBLIC ${sqlite_SOURCE_DIR})
# Thread-safe, no loadable extensions (nothing outside the engine runs in
# it), double-quoted strings off (a typo'd column name is an error).
target_compile_definitions(kke_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0 SQLITE_DEFAULT_WAL_SYNCHRONOUS=1)
if(EMSCRIPTEN)
    # In a browser an fsync on a saved file is an asynchronous IndexedDB sync (Emscripten's fd_sync with Asyncify),
    # called from deep inside the game: the second one before the first unwound aborts the page with "invalid state: 1"
    # (a game storing something as it starts, as the walking tour counts its visits). The page's own kke-saves.js keeps
    # what the game writes (docs/WEB.md "Saves in the browser"), so SQLite needn't sync. https://sqlite.org/compile.html
    target_compile_definitions(kke_sqlite PRIVATE SQLITE_NO_SYNC)
endif()
set_target_properties(kke_sqlite PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(kke_sqlite PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
target_link_libraries(kke_sqlite PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# ---------------------------------------------------------------------------
# hiredis — the Valkey/Redis client for kke::storage::ValkeyStore (BSD-3).
# Its sources are compiled here directly: its own CMakeLists warns on
# current CMake, and we want no warnings in the build log at all.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_VALKEY)
    FetchContent_Declare(
        hiredis
        GIT_REPOSITORY https://github.com/redis/hiredis.git
        GIT_TAG        v1.5.0
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake
    )
    FetchContent_MakeAvailable(hiredis)
    add_library(kke_hiredis STATIC
        ${hiredis_SOURCE_DIR}/alloc.c ${hiredis_SOURCE_DIR}/hiredis.c ${hiredis_SOURCE_DIR}/net.c
        ${hiredis_SOURCE_DIR}/read.c ${hiredis_SOURCE_DIR}/sds.c ${hiredis_SOURCE_DIR}/sockcompat.c ${hiredis_SOURCE_DIR}/async.c)
    target_include_directories(kke_hiredis SYSTEM PUBLIC ${hiredis_SOURCE_DIR})
    set_target_properties(kke_hiredis PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(WIN32)
        target_link_libraries(kke_hiredis PUBLIC ws2_32)
    endif()
endif()
if(KKE_ENABLE_POSTGRES)
    find_package(PostgreSQL REQUIRED)
endif()

# ---------------------------------------------------------------------------
# Opus — the voice chat codec (BSD-3, https://opus-codec.org): 48 kHz mono,
# 20 ms frames, in-band FEC. Only the library; its tests and tools are off.
# Also the decoder under .opus sound files (KKE_ENABLE_OPUS_FILES, below).
# ---------------------------------------------------------------------------
if((KKE_ENABLE_NET AND KKE_ENABLE_VOICE) OR KKE_ENABLE_OPUS_FILES)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    if(ANDROID OR APPLE)
        # x86_64 Android (the emulator build, docs/VM_TESTS.md) and Intel macOS
        # (Apple clang, .forgejo/workflows/macos.yml): opus's AVX2
        # noise-shaping kernel (silk/x86/NSQ_del_dec_avx2.c) casts int16 and
        # int32 pointers to __m128i* for unaligned loads, which NDK clang
        # reports under the -Wcast-align opus enables itself (GCC only does on
        # strict-alignment CPUs). Opus then uses its SSE4.1 kernel instead;
        # phones (arm64) have neither, so nothing they run changes.
        set(OPUS_X86_MAY_HAVE_AVX2 OFF CACHE BOOL "" FORCE)
    endif()
    FetchContent_Declare(
        opus
        GIT_REPOSITORY https://github.com/xiph/opus.git
        GIT_TAG        v1.6.1
        GIT_SHALLOW    TRUE
        # GCC 16 Release warnings in silk/decode_indices.c (BUG-087; see the script).
        PATCH_COMMAND  ${CMAKE_COMMAND} -DOPUS_SOURCE_DIR=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/patch_opus.cmake
        UPDATE_DISCONNECTED TRUE
    )
    FetchContent_MakeAvailable(opus)
    set_target_properties(opus PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# ---------------------------------------------------------------------------
# .opus sound files (Kees 2026-11-26: "everything open source... include it"):
#   libogg (BSD-3, Xiph, https://github.com/xiph/ogg): the Ogg container.
#   opusfile (BSD-3, Xiph, https://github.com/xiph/opusfile): Ogg Opus files
#   over libopus (above). Its four decoding files are compiled here directly
#   (no HTTP streaming, so no OpenSSL); the miniaudio backend decodes with it
#   (engine/src/backends/miniaudio/MiniaudioBackend.cpp). About 0.1 MB.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_OPUS_FILES)
    set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
    set(INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(INSTALL_CMAKE_PACKAGE_MODULE OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        ogg
        GIT_REPOSITORY https://github.com/xiph/ogg.git
        GIT_TAG        v1.3.5
        GIT_SHALLOW    TRUE
        UPDATE_DISCONNECTED TRUE
        EXCLUDE_FROM_ALL # its tests build only if asked for; the library builds as kke_opusfile needs it
    )
    kke_quiet_old_cmake(ogg) # libogg 1.3.5 still asks for CMake 2.8
    set_target_properties(ogg PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(WIN32) # libogg's win32/ogg.def names the DLL "ogg": programs ask Windows for ogg.dll, so the file must be called that
        set_target_properties(ogg PROPERTIES PREFIX "")
    endif()
    FetchContent_Declare(
        opusfile
        GIT_REPOSITORY https://github.com/xiph/opusfile.git
        GIT_TAG        v0.12
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake # fetch only: the four files below
        UPDATE_DISCONNECTED TRUE
    )
    FetchContent_MakeAvailable(opusfile)
    add_library(kke_opusfile STATIC
        ${opusfile_SOURCE_DIR}/src/info.c ${opusfile_SOURCE_DIR}/src/internal.c
        ${opusfile_SOURCE_DIR}/src/opusfile.c ${opusfile_SOURCE_DIR}/src/stream.c)
    target_include_directories(kke_opusfile PUBLIC ${opusfile_SOURCE_DIR}/include)
    target_link_libraries(kke_opusfile PUBLIC ogg opus)
    target_compile_options(kke_opusfile PRIVATE -w) # third-party C, warnings are theirs
    set_target_properties(kke_opusfile PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

include(build-setup/cmake/video.cmake) # AV1 WebM video: dav1d and libwebm (KKE_ENABLE_VIDEO)

# ---------------------------------------------------------------------------
# Cleaning up the microphone for voice chat (kke::voice::VoiceCleaner):
#   RNNoise (BSD-3, Xiph, https://github.com/xiph/rnnoise): noise
#   suppression by a neural network. Since v0.2 the trained model is not
#   in the source: it is a separate download from Xiph (22 MB, pinned by
#   SHA-512 below). It holds two models of the same layout: the regular
#   one and a "little" one of half the size (KKE_RNNOISE_MODEL).
#   SpeexDSP (BSD-3, Xiph, https://github.com/xiph/speexdsp): the echo
#   canceller (MDF) and its residual echo suppressor.
# Both are autotools projects; the few C files we need are compiled here
# directly (like hiredis), floating point, with SpeexDSP's small FFT.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_NET AND KKE_ENABLE_VOICE)
    FetchContent_Declare(
        rnnoise
        GIT_REPOSITORY https://github.com/xiph/rnnoise.git
        GIT_TAG        v0.2
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake
    )
    # The model that belongs to v0.2 (its model_version file says 0b50c45):
    # src/rnnoise_data.c (regular), src/rnnoise_data_little.c, and the
    # header both share. The SHA-512 is the one Alpine Linux and NetBSD
    # record for this file. A build without access to media.xiph.org can
    # point FETCHCONTENT_SOURCE_DIR_RNNOISE_MODEL at an unpacked copy.
    FetchContent_Declare(
        rnnoise_model
        URL      https://media.xiph.org/rnnoise/models/rnnoise_data-0b50c45.tar.gz
        URL_HASH SHA512=c15fef7c88d86264a29a3dab14d94bde769da68f255d131d135f6a40d94037b1ffe521f9e0a26339114750dbdd7cf774c3185ba40279c74200fb32732f57db8b
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE
        SOURCE_SUBDIR  kke-no-cmake
    )
    FetchContent_Declare(
        speexdsp
        GIT_REPOSITORY https://github.com/xiph/speexdsp.git
        GIT_TAG        SpeexDSP-1.2.1
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake
    )
    FetchContent_MakeAvailable(rnnoise rnnoise_model speexdsp)
    # Which model is compiled in. "little": half the weights, about the CPU
    # cost RNNoise 0.1.1 had. "regular": Xiph's default, about three times
    # that. Numbers and how to compare them: docs/NETWORKING.md "Voice".
    set(KKE_RNNOISE_MODEL "little" CACHE STRING "RNNoise model compiled into voice chat: little or regular")
    set_property(CACHE KKE_RNNOISE_MODEL PROPERTY STRINGS little regular)
    if(KKE_RNNOISE_MODEL STREQUAL "regular")
        set(_kke_rnn_model ${rnnoise_model_SOURCE_DIR}/src/rnnoise_data.c)
    elseif(KKE_RNNOISE_MODEL STREQUAL "little")
        set(_kke_rnn_model ${rnnoise_model_SOURCE_DIR}/src/rnnoise_data_little.c)
    else()
        message(FATAL_ERROR "KKE_RNNOISE_MODEL must be little or regular, not '${KKE_RNNOISE_MODEL}'")
    endif()
    if(NOT EXISTS ${_kke_rnn_model})
        message(FATAL_ERROR "RNNoise: ${_kke_rnn_model} is missing from the model archive")
    endif()
    set(_kke_rnn ${rnnoise_SOURCE_DIR}/src)
    add_library(kke_rnnoise STATIC
        ${_kke_rnn}/denoise.c ${_kke_rnn}/rnn.c ${_kke_rnn}/pitch.c ${_kke_rnn}/kiss_fft.c ${_kke_rnn}/celt_lpc.c
        ${_kke_rnn}/nnet.c ${_kke_rnn}/nnet_default.c ${_kke_rnn}/parse_lpcnet_weights.c ${_kke_rnn}/rnnoise_tables.c
        ${_kke_rnn_model})
    target_include_directories(kke_rnnoise SYSTEM PUBLIC ${rnnoise_SOURCE_DIR}/include)
    target_include_directories(kke_rnnoise PRIVATE ${_kke_rnn} ${rnnoise_model_SOURCE_DIR}/src)
    # v0.2 includes "os_support.h" on every CPU that is not x86 and does not
    # ship it (build-setup/cmake/rnnoise_compat/os_support.h says why). Ours is used only
    # while the source tree has none of its own.
    if(EXISTS ${_kke_rnn}/os_support.h)
        message(FATAL_ERROR "RNNoise now ships os_support.h: remove build-setup/cmake/rnnoise_compat and this block")
    endif()
    target_include_directories(kke_rnnoise PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/build-setup/cmake/rnnoise_compat)
    # x86: SSE4.1 and AVX2 versions of the network's inner loops, picked when
    # the program starts (what RNNoise's configure calls --enable-x86-rtcd),
    # so one build runs on an old CPU and is fast on a new one. Each of the
    # two files is compiled with its own instruction set; nothing else is.
    # ARM uses NEON through the headers alone.
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|i[3-6]86|x86)$" AND NOT EMSCRIPTEN)
        target_sources(kke_rnnoise PRIVATE ${_kke_rnn}/x86/x86_dnn_map.c ${_kke_rnn}/x86/x86cpu.c
                       ${_kke_rnn}/x86/nnet_sse4_1.c ${_kke_rnn}/x86/nnet_avx2.c)
        target_compile_definitions(kke_rnnoise PRIVATE RNN_ENABLE_X86_RTCD CPU_INFO_BY_ASM)
        if(MSVC)
            set_source_files_properties(${_kke_rnn}/x86/nnet_avx2.c PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
        else()
            set_source_files_properties(${_kke_rnn}/x86/nnet_sse4_1.c PROPERTIES COMPILE_OPTIONS "-msse4.1")
            set_source_files_properties(${_kke_rnn}/x86/nnet_avx2.c PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma")
        endif()
    endif()
    set_target_properties(kke_rnnoise PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(kke_rnnoise PRIVATE -w $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
    endif()
    if(NOT WIN32)
        target_link_libraries(kke_rnnoise PRIVATE m)
    endif()

    # speexdsp_config_types.h is made by its configure script; the same, here.
    set(KKE_SPEEXDSP_GEN ${CMAKE_BINARY_DIR}/speexdsp-gen)
    file(WRITE ${KKE_SPEEXDSP_GEN}/speexdsp_config_types.h.new
        "#ifndef __SPEEX_TYPES_H__\n#define __SPEEX_TYPES_H__\n#include <stdint.h>\n"
        "typedef int16_t spx_int16_t;\ntypedef uint16_t spx_uint16_t;\ntypedef int32_t spx_int32_t;\ntypedef uint32_t spx_uint32_t;\n#endif\n")
    configure_file(${KKE_SPEEXDSP_GEN}/speexdsp_config_types.h.new ${KKE_SPEEXDSP_GEN}/speexdsp_config_types.h COPYONLY)
    # Its warnings (the echo filter resetting itself when it diverged, ...)
    # go to the engine log instead of stderr: kke_speex_warning() in
    # engine/src/voice/VoiceCleaner.cpp.
    file(WRITE ${KKE_SPEEXDSP_GEN}/kke_speex_log.h.new
        "#ifndef KKE_SPEEX_LOG_H\n#define KKE_SPEEX_LOG_H\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
        "void kke_speex_warning(const char* text, int value, int hasValue);\n#ifdef __cplusplus\n}\n#endif\n"
        "#define OVERRIDE_SPEEX_WARNING\n#define OVERRIDE_SPEEX_WARNING_INT\n"
        "static inline void speex_warning(const char* str) { kke_speex_warning(str, 0, 0); }\n"
        "static inline void speex_warning_int(const char* str, int val) { kke_speex_warning(str, val, 1); }\n#endif\n")
    configure_file(${KKE_SPEEXDSP_GEN}/kke_speex_log.h.new ${KKE_SPEEXDSP_GEN}/kke_speex_log.h COPYONLY)
    add_library(kke_speexdsp STATIC
        ${speexdsp_SOURCE_DIR}/libspeexdsp/mdf.c ${speexdsp_SOURCE_DIR}/libspeexdsp/preprocess.c
        ${speexdsp_SOURCE_DIR}/libspeexdsp/fftwrap.c ${speexdsp_SOURCE_DIR}/libspeexdsp/smallft.c
        ${speexdsp_SOURCE_DIR}/libspeexdsp/filterbank.c)
    target_include_directories(kke_speexdsp SYSTEM PUBLIC ${speexdsp_SOURCE_DIR}/include ${KKE_SPEEXDSP_GEN})
    target_compile_definitions(kke_speexdsp PRIVATE FLOATING_POINT USE_SMALLFT EXPORT=)
    if(MSVC)
        target_compile_options(kke_speexdsp PRIVATE /FI${KKE_SPEEXDSP_GEN}/kke_speex_log.h)
    else()
        target_compile_options(kke_speexdsp PRIVATE -include ${KKE_SPEEXDSP_GEN}/kke_speex_log.h)
    endif()
    set_target_properties(kke_speexdsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_options(kke_speexdsp PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
    if(NOT WIN32)
        target_link_libraries(kke_speexdsp PRIVATE m)
    endif()
endif()

# ---------------------------------------------------------------------------
# Steam Audio (Apache-2.0, https://github.com/ValveSoftware/steam-audio): the
# prebuilt SDK, only for its HRTF (kke::SteamAudioSpatializer). Its own
# licence isn't in the SDK zip; it is fetched next to it (pinned by hash) so
# packages can carry it. libphonon is copied into bin/ and found there
# ($ORIGIN) by every game, in the build tree and in packages alike.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_STEAM_AUDIO)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "KKE_ENABLE_STEAM_AUDIO: the Steam Audio SDK only ships 64-bit x86 libraries for Linux and Windows")
    endif()
    FetchContent_Declare(
        steamaudio
        URL      https://github.com/ValveSoftware/steam-audio/releases/download/v4.8.1/steamaudio_4.8.1.zip
        URL_HASH SHA256=4a0aa5ec1176f38f0b0993a37c2259d9e86f27e22d5e24f83ec4c3cb9a1d5449
        # FALSE: the files get the time of extraction, so a version change
        # here is seen by the build (the copy of libphonon below, the tests).
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    )
    FetchContent_MakeAvailable(steamaudio)
    set(_kke_sa_license ${steamaudio_SOURCE_DIR}/LICENSE.md)
    if(NOT EXISTS ${_kke_sa_license})
        file(DOWNLOAD https://raw.githubusercontent.com/ValveSoftware/steam-audio/v4.8.1/LICENSE.md ${_kke_sa_license}
             EXPECTED_HASH SHA256=cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30 STATUS _kke_sa_status)
        list(GET _kke_sa_status 0 _kke_sa_code)
        if(NOT _kke_sa_code EQUAL 0)
            file(REMOVE ${_kke_sa_license})
            message(FATAL_ERROR "KKE_ENABLE_STEAM_AUDIO: could not download Steam Audio's LICENSE.md: ${_kke_sa_status}")
        endif()
    endif()
    add_library(kke_steamaudio SHARED IMPORTED GLOBAL)
    if(WIN32)
        set(_kke_sa_lib ${steamaudio_SOURCE_DIR}/lib/windows-x64/phonon.dll)
        set_target_properties(kke_steamaudio PROPERTIES IMPORTED_LOCATION ${_kke_sa_lib}
                              IMPORTED_IMPLIB ${steamaudio_SOURCE_DIR}/lib/windows-x64/phonon.lib)
    else()
        set(_kke_sa_lib ${steamaudio_SOURCE_DIR}/lib/linux-x64/libphonon.so)
        set_target_properties(kke_steamaudio PROPERTIES IMPORTED_LOCATION ${_kke_sa_lib} IMPORTED_SONAME libphonon.so)
        # Next to the executable, in the build tree and in packages.
        target_link_options(kke_steamaudio INTERFACE "LINKER:-rpath,$ORIGIN/../lib" "LINKER:-rpath,$ORIGIN")
    endif()
    if(NOT EXISTS ${_kke_sa_lib})
        message(FATAL_ERROR "KKE_ENABLE_STEAM_AUDIO: ${_kke_sa_lib} is missing from the SDK")
    endif()
    target_include_directories(kke_steamaudio SYSTEM INTERFACE ${steamaudio_SOURCE_DIR}/include)
    # Linux: bin/lib/ (the rpath above). Windows: each program folder gets
    # phonon.dll with the other DLLs (kke_program_dlls).
    if(WIN32)
        file(COPY ${_kke_sa_lib} DESTINATION ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
    else()
        file(COPY ${_kke_sa_lib} DESTINATION ${CMAKE_LIBRARY_OUTPUT_DIRECTORY})
    endif()
endif()

# ---------------------------------------------------------------------------
# Shader compilation (GLSL -> SPIR-V at build time via glslc/glslangValidator)
# ---------------------------------------------------------------------------
# The Android NDK ships glslc, so an Android build needs no Vulkan SDK.
find_program(GLSLC_EXECUTABLE glslc HINTS ${ANDROID_NDK}/shader-tools/${ANDROID_NDK_HOST_SYSTEM_NAME})
find_program(GLSLANG_VALIDATOR_EXECUTABLE glslangValidator)

# Shared by every game's CMakeLists.txt (originally duplicated as a
# locally-named function per game — kke_copy_runtime_file,
# physics_demo_copy_runtime_file — until adding a second game that
# copies the *same* source file (the bundled fonts) to the *same*
# output path exposed a real conflict: Ninja refuses "multiple rules
# generate bin/assets/fonts/NotoSans-Regular.ttf" when two separately-
# named functions each declare their own add_custom_command for that
# identical output. One shared function, with the same "don't
# redeclare" guard as engine_add_shader below, fixes this the same way.
#
# OUTPUT-based custom commands with explicit DEPENDS, not POST_BUILD:
# a POST_BUILD command only runs when the target itself actually
# relinks, so editing a font/manifest file without touching any source
# file would silently NOT re-copy it on the next `cmake --build` —
# found exactly this bug while testing the hardware-requirements check
# (had to copy game.json by hand to verify a change took effect).
function(engine_copy_runtime_file TARGET SRC DEST_RELATIVE)
    set(output_path ${KKE_RUNTIME_DIR}/${DEST_RELATIVE})
    get_filename_component(output_dir ${output_path} DIRECTORY)
    string(MD5 target_suffix "${output_path}")
    set(copy_target_name "engine_copy_${target_suffix}")
    if(NOT TARGET ${copy_target_name})
        add_custom_command(
            OUTPUT ${output_path}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${output_dir}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SRC} ${output_path}
            DEPENDS ${SRC}
            COMMENT "Copying ${DEST_RELATIVE}"
        )
        add_custom_target(${copy_target_name} DEPENDS ${output_path})
    endif()
    add_dependencies(${TARGET} ${copy_target_name})
endfunction()

# A game's main target. On desktops it is an executable; on Android a game
# is a shared library that SDL's Java activity loads and calls main() in
# (build-setup/android/, docs/ANDROID.md), so every game uses this instead of
# add_executable and builds for both without changes.
#
# On iOS and iPadOS (P3, docs/MACOS.md "iPhone and iPad") a game is an .app
# bundle. SDL has to own main() there (UIKit starts the app and calls the
# game back), so the game's own main() is renamed kke_game_main and a
# generated entry file hands it to SDL; the game's files go into the bundle
# after the build, and MoltenVK with them (KKE_IOS_MOLTENVK).
# Windows games and demos open one window and no console (see kke_add_game); OFF gives console programs.
option(KKE_WINDOWS_GUI "Windows games and demos are GUI programs: no console window, the log goes to logs/" ON)

function(kke_add_game TARGET)
    if(ANDROID)
        add_library(${TARGET} SHARED ${ARGN})
        set_target_properties(${TARGET} PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/android-libs/${ANDROID_ABI})
    elseif(IOS)
        kke_add_ios_game(${TARGET} ${ARGN})
    elseif(EMSCRIPTEN)
        # The web (build-setup/cmake/web.cmake, docs/WEB.md): <game>.js, .wasm and the
        # worker script; tools/packaging/web_export.py adds the page and the
        # game's files.
        add_executable(${TARGET} ${ARGN})
        set_target_properties(${TARGET} PROPERTIES SUFFIX ".js")
        target_link_options(${TARGET} PRIVATE ${KKE_WEB_LINK_OPTIONS})
    elseif(WIN32)
        # The engine's icon on the .exe (Explorer, the taskbar before the
        # window opens, shortcuts): assets/branding/generated/app.rc. A game
        # with its own .rc in its sources keeps that one instead.
        set(_kke_rc ${CMAKE_SOURCE_DIR}/assets/branding/generated/app.rc)
        foreach(_src IN LISTS ARGN)
            if(_src MATCHES "\\.rc$")
                set(_kke_rc "")
            endif()
        endforeach()
        add_executable(${TARGET} ${ARGN} ${_kke_rc})
        # One window, no console: a game started by double-click must not open a black console window next to
        # itself (it frightens people). The log goes to logs/ next to the program, or to a console on request
        # (--console, KKE_CONSOLE=1, runtime/console: kke::platform::captureConsoleOutput, docs/EXPORT.md).
        if(KKE_WINDOWS_GUI)
            set_target_properties(${TARGET} PROPERTIES WIN32_EXECUTABLE TRUE)
        endif()
    else()
        add_executable(${TARGET} ${ARGN})
    endif()
    # bin/demos/ for the feature demos (demos/), bin/games/ for the rest.
    if(CMAKE_CURRENT_SOURCE_DIR MATCHES "^${CMAKE_SOURCE_DIR}/demos(/|$)")
        kke_set_program_kind(${TARGET} demos)
    else()
        kke_set_program_kind(${TARGET} games)
    endif()
    if(KKE_HOT_RELOAD)
        kke_hot_host_program(${TARGET})
    endif()
endfunction()

# kke_hot_host_program(<target>): the program exports the engine's names, so the hot modules it loads call the engine
# inside it (kke/HotModule.h). Windows exports only the engine's own names, from a list: a program can export at most
# 65535.
function(kke_hot_host_program TARGET)
    if(WIN32)
        kke_hot_host_exports()
        target_link_options(${TARGET} PRIVATE ${KKE_HOT_HOST_DEF})
        set_property(TARGET ${TARGET} APPEND PROPERTY LINK_DEPENDS ${KKE_HOT_HOST_DEF})
        add_dependencies(${TARGET} kke_hot_host)
    else()
        set_target_properties(${TARGET} PROPERTIES ENABLE_EXPORTS ON)
    endif()
endfunction()

# Windows hot reload (task 74c): the engine's export list (tools/hot/host_exports.py) and an import library for it under
# the stand-in program name kke::kHotHostStandIn (kke/HotPe.h). Each copy of a hot module gets the running game's
# name in its place before it loads, so one hot module works with any game.
set(KKE_HOT_HOST_DEF ${KKE_BIN_DIR}/hot/kke_host.def)
set(KKE_HOT_HOST_LIB ${KKE_BIN_DIR}/hot/libkke_host.a)
function(kke_hot_host_exports)
    if(TARGET kke_hot_host)
        return()
    endif()
    if(NOT Python3_EXECUTABLE)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
    endif()
    find_program(KKE_DLLTOOL NAMES ${CMAKE_DLLTOOL} x86_64-w64-mingw32-dlltool dlltool REQUIRED)
    file(STRINGS ${CMAKE_SOURCE_DIR}/engine/include/kke/HotPe.h _kke_stand_in REGEX "kHotHostStandIn = \"")
    string(REGEX REPLACE ".*kHotHostStandIn = \"([^\"]+)\".*" "\\1" _kke_stand_in "${_kke_stand_in}")
    add_custom_command(OUTPUT ${KKE_HOT_HOST_DEF} ${KKE_HOT_HOST_LIB}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${KKE_BIN_DIR}/hot
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/hot/host_exports.py ${CMAKE_NM} $<TARGET_FILE:kke_engine> ${KKE_HOT_HOST_DEF}
        COMMAND ${KKE_DLLTOOL} --input-def ${KKE_HOT_HOST_DEF} --dllname ${_kke_stand_in} --output-lib ${KKE_HOT_HOST_LIB}
        DEPENDS kke_engine ${CMAKE_SOURCE_DIR}/tools/hot/host_exports.py ${CMAKE_SOURCE_DIR}/engine/include/kke/HotPe.h
        COMMENT "Engine names for Windows hot modules (docs/HOT_RELOAD.md)" VERBATIM)
    add_custom_target(kke_hot_host DEPENDS ${KKE_HOT_HOST_DEF} ${KKE_HOT_HOST_LIB})
endfunction()

# kke_add_hot_module(<target> <sources...>): game code as a library the running game reloads when it is rebuilt
# (kke/HotModule.h, docs/HOT_RELOAD.md). It compiles against the engine's headers and calls the engine inside the game,
# so it links nothing (on Windows: the engine's export list); it lands in bin/hot/lib<target>.so (.dll). Load it with KKE_HOT_MODULES=hot/lib<target>.so or
# app.addModule<kke::HotModuleHost>(...).
function(kke_add_hot_module TARGET)
    if(NOT KKE_HOT_RELOAD)
        return()
    endif()
    add_library(${TARGET} MODULE ${ARGN})
    target_include_directories(${TARGET} PRIVATE $<TARGET_PROPERTY:kke_engine,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(${TARGET} PRIVATE $<TARGET_PROPERTY:kke_engine,INTERFACE_COMPILE_DEFINITIONS>)
    target_compile_features(${TARGET} PRIVATE cxx_std_20)
    # No LTO: the library must keep calling the game's copies of the engine's functions. -fno-gnu-unique: an old build
    # can really be unloaded.
    set_target_properties(${TARGET} PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF LIBRARY_OUTPUT_DIRECTORY ${KKE_BIN_DIR}/hot)
    if(WIN32)
        # Windows: the engine's names come from the game through the stand-in import (kke_hot_host_exports).
        kke_hot_host_exports()
        add_dependencies(${TARGET} kke_hot_host)
        target_link_libraries(${TARGET} PRIVATE ${KKE_HOT_HOST_LIB})
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(${TARGET} PRIVATE -fno-gnu-unique)
    endif()
endfunction()

include(build-setup/cmake/ios.cmake) # kke_add_ios_game

# Shared GLSL included by several shaders (#include "pbr_common.glsl");
# every shader rebuilds when one changes.
file(GLOB KKE_SHADER_INCLUDES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/engine/shaders/*.glsl)

function(engine_add_shader TARGET SHADER_SOURCE)
    get_filename_component(SHADER_NAME ${SHADER_SOURCE} NAME)
    set(SHADER_OUTPUT ${KKE_RUNTIME_DIR}/shaders/${SHADER_NAME}.spv)
    get_filename_component(SHADER_OUTPUT_DIR ${SHADER_OUTPUT} DIRECTORY)
    # Ray-query shaders (ray_*, ENG-F02) need SPIR-V 1.4: Vulkan 1.2.
    set(SHADER_ENV_GLSLC "")
    set(SHADER_ENV_GLSLANG "")
    if(SHADER_NAME MATCHES "^ray_")
        set(SHADER_ENV_GLSLC --target-env=vulkan1.2)
        set(SHADER_ENV_GLSLANG --target-env vulkan1.2)
    endif()

    if(GLSLC_EXECUTABLE)
        add_custom_command(
            OUTPUT ${SHADER_OUTPUT}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUTPUT_DIR}
            COMMAND ${GLSLC_EXECUTABLE} ${SHADER_ENV_GLSLC} ${SHADER_SOURCE} -o ${SHADER_OUTPUT}
            DEPENDS ${SHADER_SOURCE} ${KKE_SHADER_INCLUDES}
            COMMENT "Compiling shader ${SHADER_NAME} (glslc)"
        )
    elseif(GLSLANG_VALIDATOR_EXECUTABLE)
        add_custom_command(
            OUTPUT ${SHADER_OUTPUT}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUTPUT_DIR}
            COMMAND ${GLSLANG_VALIDATOR_EXECUTABLE} -V ${SHADER_ENV_GLSLANG} ${SHADER_SOURCE} -o ${SHADER_OUTPUT}
            DEPENDS ${SHADER_SOURCE} ${KKE_SHADER_INCLUDES}
            COMMENT "Compiling shader ${SHADER_NAME} (glslangValidator)"
        )
    else()
        message(FATAL_ERROR "Neither glslc nor glslangValidator found — install the Vulkan SDK or glslang-tools.")
    endif()

    string(REPLACE "." "_" SHADER_TARGET_NAME "shader_${SHADER_NAME}")
    # Guarded: a shader file used by more than one executable (as of
    # demos/physics_demo reusing kke_demo_game's cube.vert/frag for its
    # own render bridge) would otherwise try to declare this same
    # target twice — CMake target names are global, not per-consumer.
    # The underlying compiled .spv output path is already shared/keyed
    # by filename, so this only needs to exist once regardless of how
    # many executables depend on it.
    if(NOT TARGET ${SHADER_TARGET_NAME})
        add_custom_target(${SHADER_TARGET_NAME} DEPENDS ${SHADER_OUTPUT})
    endif()
    add_dependencies(${TARGET} ${SHADER_TARGET_NAME})
endfunction()

# The GL tier's variant of a shader (docs/plans/rhi.md R2): the same source
# with KKE_GL_TIER defined (no storage buffers: no many lights, no decals),
# written as <name>.gl.<stage>.spv next to the Vulkan one (kke::glTierShader).
function(engine_add_gl_shader TARGET SHADER_SOURCE)
    get_filename_component(SHADER_NAME ${SHADER_SOURCE} NAME)
    string(REGEX REPLACE "^(.*)\\.([a-z]+)$" "\\1.gl.\\2" GL_NAME ${SHADER_NAME})
    set(SHADER_OUTPUT ${KKE_RUNTIME_DIR}/shaders/${GL_NAME}.spv)
    if(GLSLC_EXECUTABLE)
        set(compile ${GLSLC_EXECUTABLE} -DKKE_GL_TIER ${SHADER_SOURCE} -o ${SHADER_OUTPUT})
    else()
        set(compile ${GLSLANG_VALIDATOR_EXECUTABLE} -V -DKKE_GL_TIER ${SHADER_SOURCE} -o ${SHADER_OUTPUT})
    endif()
    add_custom_command(
        OUTPUT ${SHADER_OUTPUT}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${KKE_RUNTIME_DIR}/shaders
        COMMAND ${compile}
        DEPENDS ${SHADER_SOURCE} ${KKE_SHADER_INCLUDES}
        COMMENT "Compiling shader ${GL_NAME} (GL tier)"
    )
    string(REPLACE "." "_" SHADER_TARGET_NAME "shader_${GL_NAME}")
    if(NOT TARGET ${SHADER_TARGET_NAME})
        add_custom_target(${SHADER_TARGET_NAME} DEPENDS ${SHADER_OUTPUT})
    endif()
    add_dependencies(${TARGET} ${SHADER_TARGET_NAME})
endfunction()

# What a game needs next to its executable to show RmlUi screens
# (kke::UiModule, kke::LobbyModule, kke::DemoPanelModule): the UI shaders
# and the bundled Noto fonts. Button prompt glyphs are copied for every
# game already (see engine/CMakeLists.txt).
# A game with kke::CharacterCreatorModule (docs/HUMANS.md): the screen's
# files, the MakeHuman pack and its credits next to the executable, and
# the shaders it draws with.
function(kke_use_character_creator TARGET)
    kke_use_ui(${TARGET})
    foreach(f creator.rml creator.rcss)
        engine_copy_runtime_file(${TARGET} ${CMAKE_SOURCE_DIR}/assets/ui/character_creator/${f} assets/ui/character_creator/${f})
    endforeach()
    # The clothes browser's pictures (tools/garment_thumbs makes them).
    file(GLOB creator_thumbs RELATIVE ${CMAKE_SOURCE_DIR}/assets/ui/character_creator CONFIGURE_DEPENDS
         ${CMAKE_SOURCE_DIR}/assets/ui/character_creator/thumbs/*.png)
    foreach(f ${creator_thumbs})
        engine_copy_runtime_file(${TARGET} ${CMAKE_SOURCE_DIR}/assets/ui/character_creator/${f} assets/ui/character_creator/${f})
    endforeach()
    foreach(f makehuman.kkhpack vitruvian.kkhpack credits.json skin_albedo.png skin_albedo_anime.png skin_normal.png skin_roughness.png
             vitruvian_skin_albedo.jpg vitruvian_skin_normal.jpg vitruvian_skin_roughness.jpg)
        engine_copy_runtime_file(${TARGET} ${CMAKE_SOURCE_DIR}/assets/humans/${f} assets/humans/${f})
    endforeach()
    # The anime style's bodies: VRoid's CC0 sample avatars (docs/ANIME.md).
    foreach(f HairSample_Female.vrm HairSample_Male.vrm)
        engine_copy_runtime_file(${TARGET} ${CMAKE_SOURCE_DIR}/assets/anime/${f} assets/anime/${f})
    endforeach()
    foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
                   hair.vert hair.frag hair_shadow.vert hair_points.comp cloth.frag
                   model_toon.frag model_outline.vert model_outline.frag
                   anime.vert anime.frag anime_outline.vert anime_outline.frag)
        engine_add_shader(${TARGET} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
    endforeach()
endfunction()

function(kke_use_ui TARGET)
    foreach(shader rml_ui.vert rml_ui.frag rml_gradient.frag)
        engine_add_shader(${TARGET} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
    endforeach()
    foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
        if(EXISTS ${CMAKE_SOURCE_DIR}/assets/fonts/${font})
            engine_copy_runtime_file(${TARGET} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
        endif()
    endforeach()
endfunction()

# ---------------------------------------------------------------------------
# Engine core library
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# Jolt Physics — rigid bodies, collision, character controller (MIT).
# FEMFX stays for deformable/breakable hero objects; Jolt carries the rest
# (the world's collision, rocks, debris, players): docs/SCALING.md.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_JOLT)
    set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
    set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
    set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
    set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
    set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
    set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
    set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
    set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
    set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
    set(OBJECT_LAYER_BITS 16 CACHE STRING "" FORCE)
    # Jolt's own GPU compute backends (hair) need DXC/Metal toolchains;
    # the rigid-body core doesn't. Our renderer owns the GPU.
    set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
    set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
    set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
    # Same SSE4.2/AVX level everywhere Jolt is used; x86 builds only
    # (ARM builds use Jolt's NEON path automatically).
    if(EMSCRIPTEN)
        # In a browser, WebAssembly SIMD through Jolt's SSE 4.2 code
        # (build-setup/cmake/web.cmake turns -msimd128 on for everything).
        set(USE_WASM_SIMD ON CACHE BOOL "" FORCE)
    endif()
    FetchContent_Declare(
        JoltPhysics
        GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
        GIT_TAG        v5.6.0
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  Build
    )
    set(KKE_SAVED_SHARED ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_MakeAvailable(JoltPhysics)
    set(BUILD_SHARED_LIBS ${KKE_SAVED_SHARED})
    # Optimized even in Debug (same reasoning as FEMFX: a dense solver).
    if(NOT MSVC)
        target_compile_options(Jolt PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
    endif()
endif()

# ---------------------------------------------------------------------------
# Box2D (MIT): 2D rigid bodies for the 2D toolkit (kke::RigidWorld2D,
# twod.rigid; docs/TWO_D.md). Version 3, written in C17, single-threaded
# here. Since v3.2 Box2D picks its AVX2 contact solver (8 wide) when the
# program starts, on CPUs that have it, and gives bit for bit what the
# SSE2/NEON one (4 wide) gives, so 2D replays still verify on any machine
# (docs/DETERMINISM.md; tests RigidWorld2D.TheWideAndTheNarrowSolverAgree
# and .APinnedWorldHashesTheSameOnEveryMachine hold it to that). Before
# v3.2 the width was a build option that changed the result, and kke kept
# AVX2 off.
# ---------------------------------------------------------------------------
set(BOX2D_SAMPLES OFF CACHE BOOL "" FORCE)
set(BOX2D_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BOX2D_DOCS OFF CACHE BOOL "" FORCE)
set(BOX2D_PROFILE OFF CACHE BOOL "" FORCE)
set(BOX2D_VALIDATE OFF CACHE BOOL "" FORCE)
set(BOX2D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    box2d
    GIT_REPOSITORY https://github.com/erincatto/box2d.git
    GIT_TAG        v3.2.0
    GIT_SHALLOW    TRUE
)
set(KKE_SAVED_SHARED ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(box2d)
set(BUILD_SHARED_LIBS ${KKE_SAVED_SHARED})
set_target_properties(box2d PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(box2d PRIVATE -w) # third-party: its warnings are not ours to fix
    # Optimized even in Debug, like Jolt: a dense solver.
    target_compile_options(box2d PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
endif()

# ---------------------------------------------------------------------------
# Box3D (MIT, Copyright (c) 2026 Erin Catto): a second physics library, off unless KKE_ENABLE_BOX3D. Written in C17
# like Box2D; the target is `box3d`, headers are <box3d/box3d.h> and every name starts with b3 (Box2D's start with b2), so
# both can be in one build. Pinned to a commit (no release tags yet); change the hash on purpose, not by accident.
# The licence text is kept in third_party/LICENSES/Box3D-MIT.txt. Only src/ and include/ are built: the samples, the unit
# tests, the benchmarks and the docs (and extern/: sokol, ImGuizmo) are off. Only the backend folder
# engine/src/backends/box3d/ may include it (tools/ci/check_layer.py).
# ---------------------------------------------------------------------------
if(KKE_ENABLE_BOX3D)
    set(BOX3D_SAMPLES OFF CACHE BOOL "" FORCE)
    set(BOX3D_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(BOX3D_DOCS OFF CACHE BOOL "" FORCE)
    set(BOX3D_PROFILE OFF CACHE BOOL "" FORCE)
    set(BOX3D_VALIDATE OFF CACHE BOOL "" FORCE)
    set(BOX3D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        box3d
        GIT_REPOSITORY https://github.com/erincatto/box3d.git
        GIT_TAG        31d0e31331a106e175d9b161bb412957ab1c63b1
    )
    set(KKE_SAVED_SHARED ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_MakeAvailable(box3d)
    set(BUILD_SHARED_LIBS ${KKE_SAVED_SHARED})
    set_target_properties(box3d PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(box3d PRIVATE -w) # third-party: its warnings are not ours to fix
        target_compile_options(box3d PRIVATE $<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>)
    endif()
endif()

# FEMFX (if enabled) must be added before engine/, since engine's own
# CMakeLists.txt links against the femfx target — found by actually
# hitting this ordering issue rather than assuming it, see docs/HISTORY.md
# "Physics: AMD FEMFX integration."
if(KKE_ENABLE_FEMFX)
    add_subdirectory(third_party/FEMFX)
endif()

# Everything below is this project's own code: full warnings, and every
# one of them is fixed, not silenced. Third-party code above keeps its
# own flags, and its headers are SYSTEM includes so they don't warn in
# our translation units.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
    if(KKE_WARNINGS_AS_ERRORS)
        add_compile_options(-Werror)
    endif()
endif()
if(KKE_ENABLE_COVERAGE AND KKE_COVERAGE_TOOL STREQUAL "llvm")
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping -O0 -g)
endif()

include(build-setup/cmake/skies.cmake)
include(build-setup/cmake/world_fonts.cmake)
include(build-setup/cmake/accesskit.cmake)
include(build-setup/cmake/tracy.cmake) # KKE_ENABLE_TRACY: Tracy live profiler view (docs/PROFILING.md)
add_subdirectory(engine)

# (The CGAL-based offline tetrahedralizer that used to live in tools/ was
# removed on 2026-09-26: kke::voxelizeToTets does the job at runtime on any
# mesh, including open ones CGAL rejects, and CGAL's GPL licence was a risk
# for an engine that powers a marketplace. See docs/HISTORY.md "Content pipeline".)

# The physics multithreading benchmark — links femfx directly (not
# kke_engine), so it only needs KKE_ENABLE_FEMFX. See tools/physics_benchmark/
# main.cpp's own top comment for why this tool exists: this sandbox
# has exactly 1 CPU core, so no real speedup could ever be measured
# here — this tool is what lets that be measured honestly on whatever
# hardware actually has more than one.
add_subdirectory(tools/model_info)
add_subdirectory(tools/registry)
add_subdirectory(tools/gen) # kke_gen: ./kke gen dungeon --seed 42 (docs/WORLD_GENERATORS.md)
add_subdirectory(tools/kit) # kke_kit: ./kke kit report POLYGON_Dungeon (docs/KITS.md)
add_subdirectory(tools/dep) # kke_dep: ./kke dep check samples/dungeon-good.json (docs/DEPENDENCY_GRAPHS.md)
if(ENGINE_ENABLE_LUA)
    add_subdirectory(tools/lua_check)
endif()
add_subdirectory(tools/garment_thumbs)
add_subdirectory(tools/measure_body)
add_subdirectory(tools/seal)
add_subdirectory(tools/check_file) # kke_check: ./kke check FILE (the built-in file checker, kke/CodeCheck.h)
add_subdirectory(tools/bakedata)
add_subdirectory(tools/license)
add_subdirectory(tools/packs)
add_subdirectory(tools/assets)
add_subdirectory(tools/cook)
add_subdirectory(tools/texcook)
add_subdirectory(tools/gl_view)
add_subdirectory(tools/impostor)
add_subdirectory(tools/imgdiff)
if(NOT EMSCRIPTEN AND NOT ANDROID AND NOT IOS)
    add_subdirectory(tools/sync_canary) # proves Vulkan sync validation runs (docs/QUALITY.md)
    add_subdirectory(tools/input_smoke) # plays menus, HUD, text field, tool panel and pause menu with real events (docs/TEST_HARNESS.md)
endif()
if(KKE_ENABLE_BENCHMARKS)
    add_subdirectory(tools/benchmarks)
endif()
add_subdirectory(tools/audio_preview)
if(EMSCRIPTEN AND KKE_ENABLE_NET)
    add_subdirectory(tools/web_net_probe) # online play in a browser, end to end
endif()
if(KKE_NET_UDP)
    add_subdirectory(tools/kke_server)
    add_subdirectory(tools/send_run)
endif()
if(KKE_ENABLE_FEMFX)
    add_subdirectory(tools/physics_benchmark)
    add_subdirectory(tools/physics_lab)
endif()

# ---------------------------------------------------------------------------
# App executable (the actual window + cube demo)
# ---------------------------------------------------------------------------
# ---------------------------------------------------------------------------
# Games — each subdirectory of games/ is a self-contained "game folder"
# (see docs/HISTORY.md "Game folder convention & marketplace"). Only one is built
# by default right now; a real multi-game build (or marketplace-driven
# discovery) is tracked in the Roadmap, not implemented yet — this single
# add_subdirectory is today's honest state, not a placeholder pretending
# to be more general than it is.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_JOLT)
    add_subdirectory(games/showcase)
endif()

# A dedicated physics demo, not another module bolted onto
# kke_demo_game — see demos/physics_demo/src/main.cpp's own comment for
# why: real physics units and kke_demo_game's small-scale content
# don't share a sensible camera. Only meaningful with FEMFX actually
# built; skipped entirely otherwise rather than building a binary that
# can only print an error and exit.
if(KKE_ENABLE_FEMFX)
    add_subdirectory(demos/physics_demo)
endif()

# A dedicated demo for Dear ImGui — see demos/imgui_demo/src/main.cpp for
# details. Always built (no gate) — has no dependency beyond the core
# engine, unlike physics_demo.
add_subdirectory(demos/imgui_demo)

# A dedicated demo for RmlUi — see demos/rmlui_demo/src/main.cpp for
# details. Always built, same reasoning as imgui_demo above.
add_subdirectory(demos/rmlui_demo)
add_subdirectory(games/sandbox)
add_subdirectory(demos/melt_demo)
# Breaking walls with a steel ball and bullets (needs Jolt: walls, bullets and chips are rigid bodies).
if(KKE_ENABLE_JOLT)
    add_subdirectory(demos/destruction_demo)
endif()
add_subdirectory(demos/particles_demo)
# A dungeon in the dark, lit by the torch you carry (demos/dungeon_demo/README.md).
# Jolt: the character and the walls; Lua: the level.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(demos/dungeon_demo)
endif()
# A walk over dunes, stairs, ruins, a narrow wall and a tight hallway, the body reacting to each
# (demos/walk_demo/README.md, task 122). Jolt: the character, the stone, the bell; Lua: the level.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(demos/walk_demo)
endif()
# One body, every fall and hit: stairs, a blast into a wall, a run into a wall, hits, a slope
# (demos/ragdoll_demo/README.md, task 219). Jolt: the bones; Lua: the scenes.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(demos/ragdoll_demo)
endif()
# Wave Function Collapse builds a dungeon and a town block from Synty pieces (demos/wfc_demo/README.md,
# task 162). Jolt: the character and the walls; Lua: the rules and the building.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(demos/wfc_demo)
endif()
# Voxel worlds you dig and build in: caves and ledges in a hole in the terrain, a sharp stone ruin,
# a block plot and the same hill at 0.5 m and 0.25 m (demos/voxel_demo/README.md, task 164).
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(demos/voxel_demo)
endif()
# The world algorithms showcase: one scene per world-building algorithm, several small demos in each,
# every scene a Lua file that doubles as its docs example (demos/worlds_demo/README.md, task 165).
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(demos/worlds_demo)
endif()
add_subdirectory(demos/anim_demo)
add_subdirectory(demos/retarget_proof)
add_subdirectory(demos/unity_import_demo)
add_subdirectory(demos/jiggle_demo)
add_subdirectory(demos/farm_demo)
add_subdirectory(demos/sea_demo)
# Every audio case, one station each: walls and floors are Jolt bodies
# (the sound's rays hit them), so it needs Jolt.
if(KKE_ENABLE_JOLT)
    add_subdirectory(demos/audio_demo)
endif()
# A tank of MLS-MPM water with floating crates (demos/water_demo/README.md).
# Jolt: the crates and the paddle.
if(KKE_ENABLE_JOLT)
    add_subdirectory(demos/water_demo)
endif()
# Climb Race: a generated mountain face, climbed hold by hold, against a
# rival (games/climb_race/README.md). Jolt: the rock and the climbers;
# networking: it always adds kke::NetModule (online races).
if(KKE_ENABLE_JOLT AND KKE_NET_UDP)
    add_subdirectory(games/climb_race)
endif()
# Racing: oval, drift and drag races on Jolt's vehicle physics, with dents
# and smoke (games/racing/README.md). Networking: Host / Join online.
if(KKE_ENABLE_JOLT AND KKE_NET_UDP)
    add_subdirectory(games/racing)
endif()
# Flying: stunt planes over a generated island, gamepads, keyboard and
# mouse or flight sticks (demos/flying_demo/README.md). Networking: it
# always adds kke::NetModule (online flights).
if(KKE_NET_UDP)
    add_subdirectory(demos/flying_demo)
endif()
# Party: a show of minigames (obstacle course, flaming jump rope, glass
# bridge, ...) on jelly beans, split screen and online (games/party/README.md).
# Jolt: the levels and the beans; networking: it always adds kke::NetModule;
# voice: proximity voice chat, its HUD and mutes are part of the game.
if(KKE_ENABLE_JOLT AND KKE_NET_UDP AND KKE_ENABLE_VOICE)
    add_subdirectory(games/party)
endif()
# Procedural animation: creatures with no clips, hit reactions on joint
# motors (demos/procedural_demo/README.md). Jolt: the ground and ragdolls.
if(KKE_ENABLE_JOLT)
    add_subdirectory(demos/procedural_demo)
endif()
# The command demos (docs/COMMANDS.md): a pet you tell what to do, and a
# platoon. Jolt for the characters, Lua for order.* scripts.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(games/command_kit)
    add_subdirectory(games/pet_companion)
    add_subdirectory(games/platoon)
endif()

# Kreative Destruction (task 224): the demolition game on the destruction
# tech and the material library (games/kreative_destruction/README.md).
# Jolt: the breakable houses, the pieces you carry and the player.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(games/kreative_destruction)
endif()

# Character creator: a MakeHuman body made with sliders, saved, and sent
# as a share code (games/character_creator/README.md, docs/HUMANS.md).
add_subdirectory(games/character_creator)

# Cloth: fabrics, a bed, nets and a cape on Jolt soft bodies with the
# engine's clipping protection (demos/cloth_demo/README.md, docs/CLOTH.md).
if(KKE_ENABLE_JOLT)
    add_subdirectory(demos/cloth_demo)
endif()

# Crowds: thousands of POLYGON City people in a town, a plane of millions
# (demos/crowd_demo/README.md, docs/BIG_CROWDS.md).
add_subdirectory(demos/crowd_demo)

# Duel: a one-on-one fist fight on kke::Combatant (games/duel/README.md).
# Jolt: the ring, the fighters and knockdown ragdolls.
if(KKE_ENABLE_JOLT)
    add_subdirectory(games/duel)
endif()
# Rollback Fight: one on one online with rollback netcode (games/rollback_fight/README.md).
# Networking: ENet, the relay's join codes and matchmaking.
if(KKE_NET_UDP)
    add_subdirectory(games/rollback_fight)
endif()
# Goblin Horde: waves of goblins on the AI core and kke::Combat
# (games/goblin_horde/README.md). Jolt: the ruins, the king and ragdolls.
if(KKE_ENABLE_JOLT)
    add_subdirectory(games/goblin_horde)
endif()

# Tennis: singles and doubles with a FEMFX rubber ball (games/tennis/README.md).
# Jolt: the players and fences; FEMFX: the ball; networking: online matches.
if(KKE_ENABLE_JOLT AND KKE_ENABLE_FEMFX AND KKE_NET_UDP)
    add_subdirectory(games/tennis)
endif()

# The shaders and fonts the editor draws with, on their own: kke_editor (tools/editor_app) depends on this
# target instead of on starter_game, so an editor-only build has them. The files land in the shared runtime
# folder, the same ones the starter game compiles for itself (games/template/CMakeLists.txt).
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_custom_target(kke_editor_shaders)
    foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
        engine_copy_runtime_file(kke_editor_shaders ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
    endforeach()
    foreach(shader cube.vert cube.frag glow.frag terrain.vert terrain.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
                   rml_ui.vert rml_ui.frag rml_gradient.frag translucent_absorb.frag translucent_light.frag)
        engine_add_shader(kke_editor_shaders ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
    endforeach()
endif()

# The starter template (docs/tutorials/getting-started.md), and games made
# from it with tools/new_game, which lists them in games/my_games.cmake.
if(KKE_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    add_subdirectory(games/template)
    # The editor on its own (bin/editor/kke_editor): no game, it opens on the launcher.
    add_subdirectory(tools/editor_app)
    # Biome showcase (games/biomes/README.md): Lua on the engine's terrain.
    add_subdirectory(games/biomes)
    include(games/my_games.cmake)
    # The cookbook (docs/cookbook/): cameras, animation and IK recipes.
    add_subdirectory(games/cookbook)
endif()

# ---------------------------------------------------------------------------
# Standalone smoke tests (no test framework wired in yet — see tests/).
# ---------------------------------------------------------------------------
if(KKE_ENABLE_TESTS)
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# Windows has no rpath: every program folder (bin/games/, bin/tools/ ...)
# gets copies of the DLLs its programs need, Steam Audio's phonon.dll too.
# ---------------------------------------------------------------------------
# Our own programs (not fetched libraries' test programs), from every folder.
function(kke_collect_programs DIR OUT)
    set(_found ${${OUT}})
    get_property(_targets DIRECTORY ${DIR} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_t IN LISTS _targets)
        get_target_property(_type ${_t} TYPE)
        if(_type STREQUAL "EXECUTABLE")
            list(APPEND _found ${_t})
        endif()
    endforeach()
    get_property(_subdirs DIRECTORY ${DIR} PROPERTY SUBDIRECTORIES)
    foreach(_d IN LISTS _subdirs)
        if(_d MATCHES "^${CMAKE_SOURCE_DIR}/(engine|games|demos|tools|tests)(/|$)")
            kke_collect_programs(${_d} _found)
        endif()
    endforeach()
    set(${OUT} ${_found} PARENT_SCOPE)
endfunction()
# Windows reads narrow file names in the PC's own code page: a game in C:\Users\Zoë\..., or one called
# "Tom's Café Game", then does not find its own files (the player showed as a plain box). Every program of the engine
# declares UTF-8 as its code page (assets/branding/kk-utf8.rc; Windows 10 1903 and later).
if(WIN32)
    set(_kke_utf8 "")
    kke_collect_programs(${CMAKE_SOURCE_DIR} _kke_utf8)
    foreach(_t IN LISTS _kke_utf8)
        target_sources(${_t} PRIVATE ${CMAKE_SOURCE_DIR}/assets/branding/kk-utf8.rc)
    endforeach()
endif()

# Windows: every program folder gets the DLLs its program loads. Games,
# demos and the tests do it themselves (kke_set_program_kind); this step
# after a full build covers the rest, the tools in bin/tools/ (a build event
# on a target is only allowed in the folder that made the target).
if(WIN32 AND KKE_BIN_BY_KIND)
    set(_kke_programs "")
    kke_collect_programs(${CMAKE_SOURCE_DIR} _kke_programs)
    set(_kke_dll_commands "")
    foreach(_t IN LISTS _kke_programs)
        # "true" when there is nothing to copy: copy_if_different with only
        # a destination fails.
        list(APPEND _kke_dll_commands
            COMMAND ${CMAKE_COMMAND} -E $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${_t}>>,copy_if_different,true>
                    $<TARGET_RUNTIME_DLLS:${_t}> $<TARGET_FILE_DIR:${_t}>)
    endforeach()
    add_custom_target(kke_program_dlls ALL ${_kke_dll_commands}
        COMMENT "Copying the DLLs next to each program" COMMAND_EXPAND_LISTS VERBATIM)
    add_dependencies(kke_program_dlls ${_kke_programs})
endif()

if(KKE_BIN_BY_KIND)
    if(NOT WIN32)
        configure_file(${CMAKE_SOURCE_DIR}/tools/launcher/kke.sh ${KKE_BIN_DIR}/kke COPYONLY
            FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
        # The same launcher under the engine's name (docs/BRANDING.md): it finds its folder through the link.
        file(CREATE_LINK kke ${KKE_BIN_DIR}/khymera SYMBOLIC)
    endif()
endif()
