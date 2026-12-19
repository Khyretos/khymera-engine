# Moves a program's debug info to <program>.debug beside it when the program is bigger than OVER_MB, and leaves a
# .gnu_debuglink in the program so gdb loads the names and lines from that file (Windows will not start an image over
# 2 GB; a MinGW Debug khy_tests.exe is about 2.5 GB). Run by khy_split_debug_info's post-build step (CMakeLists.txt):
#   cmake -DOBJCOPY=<objcopy> -DFILE=<program> -DOVER_MB=1536 -P tools/packaging/split_debug.cmake
if(NOT OBJCOPY OR NOT FILE OR NOT OVER_MB)
    message(FATAL_ERROR "split_debug.cmake: -DOBJCOPY, -DFILE and -DOVER_MB are required")
endif()
file(SIZE "${FILE}" _size)
math(EXPR _limit "${OVER_MB} * 1024 * 1024")
if(_size LESS_EQUAL _limit)
    # An older, bigger build's split file no longer belongs to this program.
    file(REMOVE "${FILE}.debug")
    return()
endif()
execute_process(COMMAND "${OBJCOPY}" --only-keep-debug "${FILE}" "${FILE}.debug" RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "split_debug.cmake: '${OBJCOPY} --only-keep-debug ${FILE}' failed (${_rc})")
endif()
execute_process(COMMAND "${OBJCOPY}" --strip-debug "--add-gnu-debuglink=${FILE}.debug" "${FILE}" RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "split_debug.cmake: '${OBJCOPY} --strip-debug ${FILE}' failed (${_rc})")
endif()
file(SIZE "${FILE}" _after)
math(EXPR _mb_before "${_size} / 1048576")
math(EXPR _mb_after "${_after} / 1048576")
message(STATUS "${FILE}: debug info moved to ${FILE}.debug (${_mb_before} MB -> ${_mb_after} MB)")
