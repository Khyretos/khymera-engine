# Removes the programs an earlier configure of this build folder made in bin/games and bin/demos that no target makes now
# (G655: a demo taken out of the tree left its old program in bin/demos, and it was run and filmed as if it were current).
# Only programs this build made are removed: a hand-made copy (crowd_demo_before) was never in the list and stays.
#   cmake -DKHY_PRUNE_LIST=<bin>/.programs-made -DKHY_PRUNE_MADE="games/kd;demos/walk_demo" -DKHY_PRUNE_BIN=<bin>
#         [-DKHY_PRUNE_SUFFIX=.exe] -P tools/packaging/prune_programs.cmake
# The top CMakeLists.txt includes it at the end of every configure with the same variables set.
if(NOT KHY_PRUNE_LIST OR NOT KHY_PRUNE_BIN)
    message(FATAL_ERROR "prune_programs.cmake: KHY_PRUNE_LIST and KHY_PRUNE_BIN are required")
endif()
if(EXISTS "${KHY_PRUNE_LIST}")
    file(STRINGS "${KHY_PRUNE_LIST}" _khy_made_before)
    foreach(_khy_old IN LISTS _khy_made_before)
        # Only kind/name lines of the two folders this step looks after; anything else in the file is ignored.
        if(NOT _khy_old MATCHES "^(games|demos)/[A-Za-z0-9_.-]+$")
            continue()
        endif()
        # list(FIND), not IN_LIST: script mode (cmake -P) runs with old policies.
        list(FIND KHY_PRUNE_MADE "${_khy_old}" _khy_at)
        if(_khy_at EQUAL -1)
            foreach(_khy_file "${KHY_PRUNE_BIN}/${_khy_old}${KHY_PRUNE_SUFFIX}" "${KHY_PRUNE_BIN}/${_khy_old}.pdb")
                if(EXISTS "${_khy_file}" AND NOT IS_DIRECTORY "${_khy_file}")
                    file(REMOVE "${_khy_file}")
                    message(STATUS "removed bin/${_khy_old}${KHY_PRUNE_SUFFIX}: no target makes it any more")
                endif()
            endforeach()
        endif()
    endforeach()
endif()
list(SORT KHY_PRUNE_MADE)
list(JOIN KHY_PRUNE_MADE "\n" _khy_made_text)
file(WRITE "${KHY_PRUNE_LIST}" "${_khy_made_text}\n")
