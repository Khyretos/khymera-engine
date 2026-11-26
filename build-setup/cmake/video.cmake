# ---------------------------------------------------------------------------
# Video playback: AV1 in WebM (Kees 2026-11-26: "everything open source...
# include it"; support matrix /mnt/project-files/import/support-matrix.md).
#
#   dav1d 1.5.1 (BSD-2, VideoLAN, https://github.com/videolan/dav1d): the
#   AV1 decoder. dav1d builds with Meson; so that the PC, Windows, Android
#   and web builds need nothing but CMake, its C files are compiled here
#   directly, the way Meson would with -Denable_asm=false: the common files
#   once and the *_tmpl.c files once per bit depth (8 and 16, so 10-bit HDR
#   video plays too). config.h is written here from the same checks.
#   Assembly (faster on x86-64/arm64) can come later: NASM is all it needs.
#
#   libwebm 1.0.0.32 (BSD-3, WebM Project, https://github.com/webmproject/libwebm):
#   the WebM (Matroska) container. Only mkvparser (reading) and mkvmuxer
#   (writing, for recording trailers) are compiled.
#
# The engine wraps both in kke::video (engine/src/Video.cpp).
# ---------------------------------------------------------------------------
option(KKE_ENABLE_VIDEO "Play AV1 video in WebM files: dav1d (BSD-2) and libwebm (BSD-3)" ON)

if(KKE_ENABLE_VIDEO)
    FetchContent_Declare(
        dav1d
        GIT_REPOSITORY https://github.com/videolan/dav1d.git
        GIT_TAG        1.5.1
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake # fetch only: compiled below
        UPDATE_DISCONNECTED TRUE
    )
    FetchContent_Declare(
        libwebm
        GIT_REPOSITORY https://github.com/webmproject/libwebm.git
        GIT_TAG        libwebm-1.0.0.32
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  kke-no-cmake # fetch only: compiled below
        UPDATE_DISCONNECTED TRUE
    )
    FetchContent_MakeAvailable(dav1d libwebm)

    # --- dav1d's config.h, from the checks its meson.build makes -------------
    include(CheckSymbolExists)
    include(CheckIncludeFile)
    set(CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE)
    set(CMAKE_REQUIRED_LIBRARIES Threads::Threads)
    find_package(Threads REQUIRED)
    check_symbol_exists(clock_gettime "time.h" KKE_DAV1D_CLOCK_GETTIME)
    check_symbol_exists(posix_memalign "stdlib.h" KKE_DAV1D_POSIX_MEMALIGN)
    check_include_file(unistd.h KKE_DAV1D_UNISTD_H)
    check_include_file(io.h KKE_DAV1D_IO_H)
    check_include_file(sys/types.h KKE_DAV1D_SYS_TYPES_H)
    check_include_file(sys/auxv.h KKE_DAV1D_AUXV_H)
    if(KKE_DAV1D_AUXV_H)
        check_symbol_exists(getauxval "sys/auxv.h" KKE_DAV1D_GETAUXVAL)
    endif()
    if(NOT WIN32)
        check_symbol_exists(pthread_getaffinity_np "pthread.h" KKE_DAV1D_GETAFFINITY)
        check_symbol_exists(pthread_setaffinity_np "pthread.h" KKE_DAV1D_SETAFFINITY)
        check_symbol_exists(pthread_setname_np "pthread.h" KKE_DAV1D_SETNAME)
    endif()
    unset(CMAKE_REQUIRED_DEFINITIONS)
    unset(CMAKE_REQUIRED_LIBRARIES)

    macro(kke_dav1d_flag out var)
        if(${var})
            set(${out} 1)
        else()
            set(${out} 0)
        endif()
    endmacro()
    kke_dav1d_flag(D_CLOCK KKE_DAV1D_CLOCK_GETTIME)
    kke_dav1d_flag(D_POSIX KKE_DAV1D_POSIX_MEMALIGN)
    kke_dav1d_flag(D_UNISTD KKE_DAV1D_UNISTD_H)
    kke_dav1d_flag(D_IO KKE_DAV1D_IO_H)
    kke_dav1d_flag(D_SYSTYPES KKE_DAV1D_SYS_TYPES_H)
    kke_dav1d_flag(D_AUXVAL KKE_DAV1D_GETAUXVAL)
    kke_dav1d_flag(D_GETAFF KKE_DAV1D_GETAFFINITY)
    kke_dav1d_flag(D_SETAFF KKE_DAV1D_SETAFFINITY)
    kke_dav1d_flag(D_SETNAME KKE_DAV1D_SETNAME)

    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" kke_cpu)
    set(D_X86_64 0)
    set(D_X86_32 0)
    set(D_AARCH64 0)
    set(D_ARM 0)
    if(EMSCRIPTEN)
        # wasm: no architecture of dav1d's own
    elseif(kke_cpu MATCHES "^(x86_64|amd64)$")
        set(D_X86_64 1)
    elseif(kke_cpu MATCHES "^(i[3-6]86|x86)$")
        set(D_X86_32 1)
    elseif(kke_cpu MATCHES "^(aarch64|arm64)")
        set(D_AARCH64 1)
    elseif(kke_cpu MATCHES "^arm")
        set(D_ARM 1)
    endif()
    if(D_X86_64 OR D_X86_32)
        set(D_X86 1)
    else()
        set(D_X86 0)
    endif()

    set(kke_dav1d_gen ${CMAKE_CURRENT_BINARY_DIR}/kke-dav1d)
    file(WRITE ${kke_dav1d_gen}/config.h.new
"/* written by build-setup/cmake/video.cmake, like dav1d's meson.build would */
#pragma once
#define CONFIG_8BPC 1
#define CONFIG_16BPC 1
#define CONFIG_LOG 0
#define CONFIG_MACOS_KPERF 0
#define HAVE_ASM 0
#define TRIM_DSP_FUNCTIONS 0
#define ARCH_X86 ${D_X86}
#define ARCH_X86_64 ${D_X86_64}
#define ARCH_X86_32 ${D_X86_32}
#define ARCH_AARCH64 ${D_AARCH64}
#define ARCH_ARM ${D_ARM}
#define ARCH_PPC64LE 0
#define ARCH_RISCV 0
#define ARCH_RV32 0
#define ARCH_RV64 0
#define ARCH_LOONGARCH 0
#define ARCH_LOONGARCH32 0
#define ARCH_LOONGARCH64 0
#define ENDIANNESS_BIG 0
#define HAVE_C11_GENERIC 1
#define HAVE_CLOCK_GETTIME ${D_CLOCK}
#define HAVE_POSIX_MEMALIGN ${D_POSIX}
#define HAVE_MEMALIGN 0
#define HAVE_ALIGNED_ALLOC 0
#define HAVE_DLSYM 0
#define HAVE_SYS_TYPES_H ${D_SYSTYPES}
#define HAVE_UNISTD_H ${D_UNISTD}
#define HAVE_IO_H ${D_IO}
#define HAVE_PTHREAD_NP_H 0
#define HAVE_GETAUXVAL ${D_AUXVAL}
#define HAVE_ELF_AUX_INFO 0
#define HAVE_PTHREAD_GETAFFINITY_NP ${D_GETAFF}
#define HAVE_PTHREAD_SETAFFINITY_NP ${D_SETAFF}
#define HAVE_PTHREAD_SETNAME_NP ${D_SETNAME}
#define HAVE_PTHREAD_SET_NAME_NP 0
")
    file(WRITE ${kke_dav1d_gen}/vcs_version.h.new
        "/* written by build-setup/cmake/video.cmake */\n#define DAV1D_VERSION \"1.5.1\"\n")
    foreach(h config.h vcs_version.h)
        # copy only when changed, so a CMake rerun does not rebuild dav1d
        file(COPY_FILE ${kke_dav1d_gen}/${h}.new ${kke_dav1d_gen}/${h} ONLY_IF_DIFFERENT)
    endforeach()

    set(D ${dav1d_SOURCE_DIR}/src)
    set(kke_dav1d_common
        cdf.c cpu.c ctx.c data.c decode.c dequant_tables.c getbits.c intra_edge.c
        itx_1d.c lf_mask.c lib.c log.c mem.c msac.c obu.c pal.c picture.c qm.c
        ref.c refmvs.c scan.c tables.c thread_task.c warpmv.c wedge.c)
    set(kke_dav1d_tmpl
        cdef_apply_tmpl.c cdef_tmpl.c fg_apply_tmpl.c filmgrain_tmpl.c
        ipred_prepare_tmpl.c ipred_tmpl.c itx_tmpl.c lf_apply_tmpl.c
        loopfilter_tmpl.c looprestoration_tmpl.c lr_apply_tmpl.c mc_tmpl.c
        recon_tmpl.c)
    list(TRANSFORM kke_dav1d_common PREPEND ${D}/)
    list(TRANSFORM kke_dav1d_tmpl PREPEND ${D}/)
    if(WIN32)
        list(APPEND kke_dav1d_common ${D}/win32/thread.c)
    endif()

    set(kke_dav1d_includes ${kke_dav1d_gen} ${dav1d_SOURCE_DIR}
        ${dav1d_SOURCE_DIR}/include/dav1d ${dav1d_SOURCE_DIR}/include)
    if(MSVC)
        list(APPEND kke_dav1d_includes ${dav1d_SOURCE_DIR}/include/compat/msvc)
    endif()
    set(kke_dav1d_defs DAV1D_BUILDING_DLL=0)
    if(WIN32)
        list(APPEND kke_dav1d_defs _WIN32_WINNT=0x0601 UNICODE=1 _UNICODE=1)
    else()
        list(APPEND kke_dav1d_defs _GNU_SOURCE)
    endif()

    function(kke_dav1d_part name)
        target_include_directories(${name} PRIVATE ${kke_dav1d_includes})
        target_compile_definitions(${name} PRIVATE ${kke_dav1d_defs})
        set_target_properties(${name} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON
            POSITION_INDEPENDENT_CODE ON)
        if(MSVC)
            target_compile_options(${name} PRIVATE /w)
        else()
            target_compile_options(${name} PRIVATE -w) # third-party C, warnings are theirs
        endif()
    endfunction()

    add_library(kke_dav1d_8 OBJECT ${kke_dav1d_tmpl})
    target_compile_definitions(kke_dav1d_8 PRIVATE BITDEPTH=8)
    kke_dav1d_part(kke_dav1d_8)
    add_library(kke_dav1d_16 OBJECT ${kke_dav1d_tmpl})
    target_compile_definitions(kke_dav1d_16 PRIVATE BITDEPTH=16)
    kke_dav1d_part(kke_dav1d_16)

    add_library(kke_dav1d STATIC ${kke_dav1d_common}
        $<TARGET_OBJECTS:kke_dav1d_8> $<TARGET_OBJECTS:kke_dav1d_16>)
    kke_dav1d_part(kke_dav1d)
    target_include_directories(kke_dav1d PUBLIC ${dav1d_SOURCE_DIR}/include)
    target_link_libraries(kke_dav1d PUBLIC Threads::Threads)
    if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT EMSCRIPTEN)
        target_link_libraries(kke_dav1d PUBLIC m)
    endif()

    add_library(kke_libwebm STATIC
        ${libwebm_SOURCE_DIR}/mkvparser/mkvparser.cc
        ${libwebm_SOURCE_DIR}/mkvparser/mkvreader.cc
        ${libwebm_SOURCE_DIR}/mkvmuxer/mkvmuxer.cc
        ${libwebm_SOURCE_DIR}/mkvmuxer/mkvmuxerutil.cc
        ${libwebm_SOURCE_DIR}/mkvmuxer/mkvwriter.cc)
    target_include_directories(kke_libwebm PUBLIC ${libwebm_SOURCE_DIR})
    set_target_properties(kke_libwebm PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(MSVC)
        target_compile_options(kke_libwebm PRIVATE /w)
    else()
        target_compile_options(kke_libwebm PRIVATE -w) # third-party C++, warnings are theirs
    endif()
endif()

# ---------------------------------------------------------------------------
# Recording video (trailers, cutscenes; kke::video::Recorder, Application::startVideoRecording):
#   SVT-AV1 4.3.0 (BSD-3-Clause-Clear with the Alliance for Open Media patent licence,
#   https://gitlab.com/AOMediaCodec/SVT-AV1): the AV1 encoder, built with its own CMake as a static library.
#   With NASM (2.14+) on x86-64 it uses its assembly; without, plain C (slower, same pictures).
#   Opus (above) encodes the sound; libwebm's mkvmuxer writes the .webm. Desktop only: phones and the web play
#   video but don't record it.
# ---------------------------------------------------------------------------
if(KKE_ENABLE_VIDEO AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT IOS)
    set(kke_record_default ON)
else()
    set(kke_record_default OFF)
endif()
option(KKE_ENABLE_VIDEO_RECORDING "Record AV1 WebM video (SVT-AV1, BSD-3-Clause-Clear + AOM patent licence)" ${kke_record_default})

function(kke_fetch_svtav1)
    # In a function: these settings stay SVT-AV1's own.
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_APPS OFF)
    set(BUILD_TESTING OFF)
    set(LOG_QUIET ON)
    set(EXCLUDE_HASH ON) # the same library from the same source, git or not
    find_program(KKE_NASM nasm)
    if(NOT KKE_NASM AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
        set(COMPILE_C_ONLY ON)
        message(STATUS "SVT-AV1: no NASM found, so plain C (recording is slower; install nasm for the fast one)")
    endif()
    if(MSVC) # third-party code: warnings are theirs
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /w")
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /w")
    else()
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -w")
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -w")
    endif()
    FetchContent_Declare(
        svtav1
        GIT_REPOSITORY https://gitlab.com/AOMediaCodec/SVT-AV1.git
        GIT_TAG        v4.3.0
        GIT_SHALLOW    TRUE
        UPDATE_DISCONNECTED TRUE
        EXCLUDE_FROM_ALL # builds only as kke_engine needs it; no install rules run
    )
    FetchContent_MakeAvailable(svtav1)
endfunction()

if(KKE_ENABLE_VIDEO_RECORDING)
    kke_fetch_svtav1()
    FetchContent_GetProperties(svtav1)
    add_library(kke_svtav1 INTERFACE) # SVT-AV1 with its API headers (its own target keeps them private)
    target_include_directories(kke_svtav1 SYSTEM INTERFACE ${svtav1_SOURCE_DIR}/Source/API)
    target_link_libraries(kke_svtav1 INTERFACE SvtAv1Enc)
endif()
