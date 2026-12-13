# Writes the commit the engine is being built from into OUT (G650: the stamp a game shows and logs).
# Run at every build (the khy_build_commit target), not only at configure time: before, a build tree configured at
# an older commit kept saying that commit after new code was built in it. OUT is rewritten only when its text
# changes, so an unchanged commit rebuilds nothing. "+changes" marks a tree with uncommitted edits.
#   cmake -DSRC=<source dir> -DOUT=<header> -P BuildCommit.cmake
execute_process(COMMAND git rev-parse --short=10 HEAD WORKING_DIRECTORY ${SRC}
                OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE rc)
if(NOT rc EQUAL 0 OR commit STREQUAL "")
    set(commit "unknown")
else()
    execute_process(COMMAND git diff --quiet HEAD -- WORKING_DIRECTORY ${SRC} RESULT_VARIABLE dirty ERROR_QUIET)
    if(dirty EQUAL 1)
        set(commit "${commit}+changes")
    endif()
endif()
set(text "// Written by engine/cmake/BuildCommit.cmake at build time: do not edit.\n#define KHY_BUILD_COMMIT_VALUE \"${commit}\"\n")
if(EXISTS ${OUT})
    file(READ ${OUT} had)
endif()
if(NOT "${had}" STREQUAL "${text}")
    file(WRITE ${OUT} "${text}")
endif()
