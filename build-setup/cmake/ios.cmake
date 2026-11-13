# iOS and iPadOS games (P3, docs/MACOS.md "iPhone and iPad"), used by
# kke_add_game in CMakeLists.txt. In its own file so the entry point can
# be built and run on any host (a project that includes this file).
set(KKE_IOS_MOLTENVK "" CACHE PATH "iOS: MoltenVK.framework (dynamic, from the Vulkan SDK's MoltenVK.xcframework/ios-arm64 or ios-arm64_x86_64-simulator) to put in each game's bundle")
function(kke_add_ios_game TARGET)
    # Which file has the game's main(), and which kind: int main() or
    # int main(int argc, char** argv). Only that file gets the new name.
    set(_args "")
    set(_mainSources "")
    foreach(_src ${ARGN})
        get_filename_component(_abs ${_src} ABSOLUTE)
        if(_abs MATCHES "\\.(cpp|cc|cxx)$" AND EXISTS ${_abs})
            file(STRINGS ${_abs} _mains REGEX "^int main\\(")
            if(_mains)
                list(APPEND _mainSources ${_abs})
                if(_mains MATCHES "main\\(int")
                    set(_args "argc, argv")
                endif()
            endif()
        endif()
    endforeach()
    list(LENGTH _mainSources _mainCount)
    if(NOT _mainCount EQUAL 1)
        message(FATAL_ERROR "kke_add_game(${TARGET}): iOS needs exactly one file with 'int main(' at the start of a line, found ${_mainCount}")
    endif()
    if(_args STREQUAL "")
        set(KKE_GAME_MAIN_DECL "int kke_game_main();")
    else()
        set(KKE_GAME_MAIN_DECL "int kke_game_main(int, char**);")
    endif()
    set(KKE_GAME_MAIN_CALL "kke_game_main(${_args})")
    set(_entry ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}_ios_main.cpp)
    configure_file(${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../tools/packaging/ios/ios_main.cpp.in ${_entry} @ONLY)
    add_executable(${TARGET} MACOSX_BUNDLE ${ARGN} ${_entry})
    set_source_files_properties(${_mainSources} PROPERTIES COMPILE_DEFINITIONS main=kke_game_main)
    string(REPLACE "_" "-" _id ${TARGET})
    set_target_properties(${TARGET} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../tools/packaging/ios/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER com.kreativekompas.${_id}
        MACOSX_BUNDLE_BUNDLE_NAME ${TARGET}
        MACOSX_BUNDLE_SHORT_VERSION_STRING 0.1.0
        MACOSX_BUNDLE_BUNDLE_VERSION 0.1.0
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
        XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks")
    # The game's files sit at the bundle's top, where SDL_GetBasePath() points:
    # everything bin/ holds for every game (shaders, assets, scripts...).
    if(NOT APPLE) # building the entry point on another host to check it: no bundle to fill
        return()
    endif()
    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DBIN=${CMAKE_RUNTIME_OUTPUT_DIRECTORY} -DAPP=$<TARGET_BUNDLE_DIR:${TARGET}>
                -DMOLTENVK=${KKE_IOS_MOLTENVK} -DICON=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../assets/branding/logo-1024.png
                -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../tools/packaging/ios/fill_bundle.cmake
        COMMENT "Filling ${TARGET}.app")
endfunction()
