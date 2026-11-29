# Puts a game's files into its iOS .app after the build (kke_add_game,
# docs/MACOS.md "iPhone and iPad"). cmake -DBIN=<bin/> -DAPP=<Game.app>
# -DMOLTENVK=<MoltenVK.framework or empty> -DICON=<folder of AppIcon*.png> -P fill_bundle.cmake
#
# The files go to the bundle's top, which is SDL_GetBasePath() on iOS:
# every folder bin/ has (shaders, assets, scripts...), not its programs.
# MoltenVK goes to Frameworks/, where the game looks first
# (engine/src/VulkanLibrary.cpp).
if(NOT IS_DIRECTORY "${BIN}" OR NOT IS_DIRECTORY "${APP}")
    message(FATAL_ERROR "fill_bundle.cmake: BIN (${BIN}) and APP (${APP}) must be folders")
endif()
file(GLOB _entries LIST_DIRECTORIES true "${BIN}/*")
foreach(_e ${_entries})
    get_filename_component(_name "${_e}" NAME)
    if(IS_DIRECTORY "${_e}" AND NOT _name MATCHES "^(benchmark|results|.*\\.app|.*\\.dSYM)$")
        file(COPY "${_e}" DESTINATION "${APP}")
    endif()
endforeach()
file(GLOB _icons "${ICON}/AppIcon*.png") # one per size (Info.plist.in lists the names)
foreach(_i ${_icons})
    get_filename_component(_name "${_i}" NAME)
    file(COPY_FILE "${_i}" "${APP}/${_name}" ONLY_IF_DIFFERENT)
endforeach()
if(MOLTENVK)
    if(NOT IS_DIRECTORY "${MOLTENVK}")
        message(FATAL_ERROR "fill_bundle.cmake: KKE_IOS_MOLTENVK (${MOLTENVK}) is not a MoltenVK.framework folder")
    endif()
    file(MAKE_DIRECTORY "${APP}/Frameworks")
    file(COPY "${MOLTENVK}" DESTINATION "${APP}/Frameworks")
else()
    message(WARNING "KKE_IOS_MOLTENVK is not set: ${APP} has no Vulkan and will stop at start (docs/MACOS.md)")
endif()
