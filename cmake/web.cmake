# The web export (P5, docs/plans/rhi.md R3, docs/WEB.md): the engine built
# with Emscripten, drawing through the GL tier as WebGL2.
#
#   emcmake cmake --preset web && cmake --build build-web --target starter_game
#   tools/packaging/web_export.py --build build-web --game starter_game --out dist/web
#
# Included from the top CMakeLists.txt before any dependency is fetched, so
# every library (SDL, Jolt, Lua, RmlUi, ...) compiles with the same flags:
# a pthread object and a non-pthread one can't be linked together, and
# neither can code built with and without exception support.
if(NOT EMSCRIPTEN)
    return()
endif()

# Threads: the engine's task pool, background loading and audio use
# std::thread. In a browser those are Web Workers sharing one memory, which
# needs SharedArrayBuffer, which needs the page served with the
# cross-origin isolation headers (docs/WEB.md: itch.io has a tick box for it;
# our own pages use the service worker web_export.py writes).
add_compile_options(-pthread)
add_link_options(-pthread)
# C++ exceptions are caught (Application::safeInvoke keeps the game running
# when a module throws, JSON and file errors are caught). Emscripten's
# JavaScript-based exceptions: they work with Asyncify (the main loop, see
# below), which WebAssembly's own exceptions don't yet.
add_compile_options(-fexceptions)
add_link_options(-fexceptions)
# WebAssembly SIMD (128-bit), for every library: every current browser has it
# (Chrome 91, Firefox 89, Safari 16.4). Jolt uses it through its SSE 4.2
# path (USE_WASM_SIMD) and FEMFX through SIMDe. All code must agree: a
# vector passed between code built with and without it doesn't link.
add_compile_options(-msimd128)
# No C++20 module scanning (the engine has no modules): with some packaged
# Emscriptens (Arch's), the scanner can't find wasm_simd128.h, which
# Emscripten's headers reach with #include_next into clang's own folder.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# One .wasm per game: no shared libraries on the web (RmlUi's
# BUILD_SHARED_LIBS=ON cache option would make bin/librmlui.so a side module).
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Shared libraries (always off on the web)" FORCE)
# spdlog's bundled fmt checks format strings with consteval, which the newer
# Clang in Emscripten rejected inside spdlog's own catch blocks ("call to
# consteval function ... is not a constant expression"; seen with spdlog
# 1.14, fmt 10.2). The web build checks them at run time; the desktop builds
# still check them when compiling, so a bad format string is still caught
# there. The switch is FMT_USE_CONSTEVAL in fmt 12 (spdlog 1.17); the
# old one, an empty FMT_CONSTEVAL, is now overwritten by fmt with a "macro
# redefined" warning and switches nothing off.
add_compile_definitions(FMT_USE_CONSTEVAL=0)

# Threads. Each is a Web Worker from a pool the page starts with; one asked
# for when the pool is empty starts only after the main thread hands control
# back to the browser, so a main thread waiting for it hangs the page (it did
# on a 16-thread CPU with a pool of 8). So the engine counts at most
# KKE_WEB_CORES cores in a browser (platform::usableCpuCount, which every
# thread count comes from), and the pool holds what that many cores can ask
# for at once: the task pool, Jolt's and the skinning workers (a core each),
# a burst of loader threads (a core each), and the long-lived ones (logging,
# background jobs, streaming, the sky's workers, the sound mixer's).
set(KKE_WEB_CORES 4 CACHE STRING "Cores the engine uses in a browser (threads per pool)")
# Empty: 4 x KKE_WEB_CORES + 9. (Named anew: build folders from before
# kept KKE_WEB_THREAD_POOL=8 in their cache.)
set(KKE_WEB_WORKER_POOL "" CACHE STRING "Web Workers started with the page (PTHREAD_POOL_SIZE); empty = 4 x KKE_WEB_CORES + 9")
if(KKE_WEB_WORKER_POOL)
    set(_kke_web_pool ${KKE_WEB_WORKER_POOL})
else()
    math(EXPR _kke_web_pool "4 * ${KKE_WEB_CORES} + 9")
endif()
add_compile_definitions(KKE_WEB_CORES=${KKE_WEB_CORES})
# Memory. With threads, a memory that grows makes every JavaScript access to
# it (WebGL uploads, audio, file reads) check whether it moved, unless the
# browser has growable shared buffers (newer browsers only; Firefox from 154,
# see caniuse.com/mdn-webassembly_api_memory_toresizablebuffer).
# So by default the page gets a fixed amount it never outgrows; a game that
# needs more either raises KKE_WEB_MEMORY_MB or turns growth on and only runs
# on those browsers.
set(KKE_WEB_MEMORY_MB 1024 CACHE STRING "Memory the page has, in MB (the most it can grow to with KKE_WEB_MEMORY_GROWTH)")
option(KKE_WEB_MEMORY_GROWTH "Let the page's memory grow (up to 4 GB; needs a browser with growable shared buffers)" OFF)
if(KKE_WEB_MEMORY_GROWTH)
    set(_kke_web_memory -sALLOW_MEMORY_GROWTH=1 -sGROWABLE_ARRAYBUFFERS=2 -sINITIAL_MEMORY=256MB -sMAXIMUM_MEMORY=4GB)
else()
    set(_kke_web_memory -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=${KKE_WEB_MEMORY_MB}MB)
endif()

# The main thread's stack (Lua and the scene loader recurse): the setting's
# name changed in Emscripten 3.1.25.
if(EMSCRIPTEN_VERSION VERSION_LESS 3.1.25)
    set(_kke_web_stack -sTOTAL_STACK)
else()
    set(_kke_web_stack -sSTACK_SIZE)
endif()

# The link options every game gets on the web (kke_add_game).
set(KKE_WEB_LINK_OPTIONS
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFULL_ES3=1
    ${_kke_web_memory}
    -sPTHREAD_POOL_SIZE=${_kke_web_pool}
    # A thread past the pool stops the game with a message naming the
    # problem, instead of a page that hangs without one.
    -sPTHREAD_POOL_SIZE_STRICT=2
    # The main loop yields to the browser once a frame (Window::pollEvents,
    # engine/src/Window.cpp). Asyncify rewrites only the functions on the
    # stack at that moment (web_asyncify.json: main, Application::run,
    # Window::pollEvents), so the rest of the engine runs at full speed.
    -sASYNCIFY=1 -sASYNCIFY_ONLY=@${CMAKE_CURRENT_LIST_DIR}/web_asyncify.json -sASYNCIFY_STACK_SIZE=65536
    ${_kke_web_stack}=1MB -sDEFAULT_PTHREAD_STACK_SIZE=1MB
    # The game's files come in a separate .data package (web_export.py)
    # loaded before main(); the file system is there either way.
    -sFORCE_FILESYSTEM=1 -sEXIT_RUNTIME=0
    -sMODULARIZE=0 -sEXPORT_NAME=Module
    -sEXPORTED_RUNTIME_METHODS=['FS','callMain']
    -lidbfs.js)
