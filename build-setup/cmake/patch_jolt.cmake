# Applied to the fetched Jolt source (FetchContent PATCH_COMMAND, see the
# JoltPhysics block in the top-level CMakeLists.txt). Idempotent: running it on an
# already-patched tree changes nothing.
#
#   cmake -DJOLT_SOURCE_DIR=<dir> -P build-setup/cmake/patch_jolt.cmake
#
# Fix: a debug build of Jolt 5.6.0 stops on an assert that the driven differentials share out all of the engine's
# torque, also for a vehicle that drives no wheel (a trailer being towed has no differentials, so there is nothing to
# share out). The check now asks it only of a vehicle that has some. Nothing changes at run time in any build.

if(NOT JOLT_SOURCE_DIR)
    message(FATAL_ERROR "patch_jolt.cmake: JOLT_SOURCE_DIR not set")
endif()

set(file "${JOLT_SOURCE_DIR}/Jolt/Physics/Vehicle/WheeledVehicleController.cpp")
file(READ "${file}" contents)

set(before "JPH_ASSERT(abs(sum_torque_factors - 1.0f) < 1.0e-6f)")
set(after "JPH_ASSERT(driven_differentials.empty() || abs(sum_torque_factors - 1.0f) < 1.0e-6f)")

string(FIND "${contents}" "${after}" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_jolt.cmake: the assert was not found in ${file}; Jolt changed, re-check whether a towed vehicle still stops a debug build")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched Jolt: a vehicle without differentials passes the torque check")
endif()
