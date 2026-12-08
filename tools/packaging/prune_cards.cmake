# Removes the cards a build folder holds that the game's source folder no longer has (G464: a rebake with new names left the
# old cards in the build's runtime/games/<game>/impostors, and they were packaged). Run by the game's post-build step:
#   cmake -DSRC=<game>/impostors -DDEST=<build>/runtime/games/<game>/impostors -P tools/packaging/prune_cards.cmake
if(NOT SRC OR NOT DEST)
    message(FATAL_ERROR "prune_cards.cmake: -DSRC and -DDEST are required")
endif()
if(NOT IS_DIRECTORY "${DEST}")
    return()
endif()
file(GLOB_RECURSE _have RELATIVE "${DEST}" "${DEST}/*")
foreach(_rel IN LISTS _have)
    if(NOT EXISTS "${SRC}/${_rel}")
        file(REMOVE "${DEST}/${_rel}")
        message(STATUS "removed a card the source folder no longer has: ${_rel}")
    endif()
endforeach()
