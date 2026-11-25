# Applied to the fetched Recast & Detour source (FetchContent PATCH_COMMAND, see the
# recastnavigation block in the top-level CMakeLists.txt). Idempotent: running it on an
# already-patched tree changes nothing.
#
#   cmake -DRECAST_SOURCE_DIR=<dir> -P build-setup/cmake/patch_recast.cmake
#
# Fix: Emscripten's clang warns -Wnontrivial-memcall in dtNavMesh::init, which zeroes its new
# array of dtMeshTile with memset. The struct holds only numbers and pointers (zero is its empty
# state) but declares a private copy constructor, so the compiler cannot know that, and it has no
# constructor to call instead. Handing memset a void* says the raw zeroing is meant.

if(NOT RECAST_SOURCE_DIR)
    message(FATAL_ERROR "patch_recast.cmake: RECAST_SOURCE_DIR not set")
endif()

set(file "${RECAST_SOURCE_DIR}/Detour/Source/DetourNavMesh.cpp")
file(READ "${file}" contents)

set(before "memset(m_tiles, 0, sizeof(dtMeshTile)*m_maxTiles);")
set(after "memset(static_cast<void*>(m_tiles), 0, sizeof(dtMeshTile)*m_maxTiles);")

string(FIND "${contents}" "${after}" already)
if(already EQUAL -1)
    string(FIND "${contents}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "patch_recast.cmake: the memset of m_tiles was not found in ${file}; recastnavigation changed, re-check whether the fix is still needed")
    endif()
    string(REPLACE "${before}" "${after}" contents "${contents}")
    file(WRITE "${file}" "${contents}")
    message(STATUS "Patched recastnavigation: dtNavMesh::init zeroes its tiles through void*")
endif()
