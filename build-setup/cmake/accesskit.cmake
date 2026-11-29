# Screen readers (docs/ACCESSIBILITY.md "Screen reader"): AccessKit
# (MIT OR Apache-2.0) turns the game UI's tree into AT-SPI (Linux), UI
# Automation (Windows) and NSAccessibility (macOS). Its C bindings are Rust,
# built here from source with cargo through Corrosion (MIT); a machine
# without cargo builds the engine without it (focus and captions are then
# spoken through the system's speech, khy::Accessibility::systemSpeech).
#
# Off with -DKHY_ENABLE_ACCESSKIT=OFF. The first build downloads the crates
# AccessKit needs from crates.io (Cargo.lock pins them, --locked).

find_program(KHY_CARGO cargo HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
if(KHY_CARGO AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT IOS)
    set(_khy_accesskit_default ON)
else()
    set(_khy_accesskit_default OFF)
endif()
option(KHY_ENABLE_ACCESSKIT "Expose the game UI to screen readers through AccessKit (needs cargo)" ${_khy_accesskit_default})

if(KHY_ENABLE_ACCESSKIT)
    if(NOT KHY_CARGO)
        message(FATAL_ERROR "KHY_ENABLE_ACCESSKIT needs cargo (https://rustup.rs), or turn it off with -DKHY_ENABLE_ACCESSKIT=OFF")
    endif()
    FetchContent_Declare(
        Corrosion
        GIT_REPOSITORY https://github.com/corrosion-rs/corrosion.git
        GIT_TAG        v0.6.1
        GIT_SHALLOW    TRUE
    )
    FetchContent_Declare(
        accesskit_c
        GIT_REPOSITORY https://github.com/AccessKit/accesskit-c.git
        GIT_TAG        0.23.2
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  khy-no-cmake # only the sources: Corrosion builds the crate below
    )
    FetchContent_MakeAvailable(Corrosion accesskit_c)
    corrosion_import_crate(
        MANIFEST_PATH ${accesskit_c_SOURCE_DIR}/Cargo.toml
        CRATES        accesskit-c
        CRATE_TYPES   staticlib
        LOCKED)
    add_library(khy_accesskit INTERFACE)
    target_link_libraries(khy_accesskit INTERFACE accesskit)
    target_include_directories(khy_accesskit SYSTEM INTERFACE ${accesskit_c_SOURCE_DIR}/include)
    target_compile_definitions(khy_accesskit INTERFACE KHY_HAS_ACCESSKIT=1)
    if(WIN32)
        # What the Rust standard library and AccessKit's Windows adapter call into.
        target_link_libraries(khy_accesskit INTERFACE uiautomationcore oleaut32 ole32 propsys userenv ntdll bcrypt ws2_32 advapi32 user32 kernel32)
    endif()
    message(STATUS "Screen readers: AccessKit 0.23.2 (cargo: ${KHY_CARGO})")
else()
    message(STATUS "Screen readers: AccessKit off (focus and captions use the system's speech)")
endif()
