# Headless FEMFX experiments (fracture stability, worst-case load). Links
# khy_engine only for the plain-data geometry code (VoxelTets,
# VoronoiFracture); nothing here opens a window or touches Vulkan.
add_executable(khy_physics_lab main.cpp)
target_link_libraries(khy_physics_lab PRIVATE khy_engine femfx)
target_include_directories(khy_physics_lab PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/backends/femfx) # the soft-body handles (FemfxHandles.h)
set_target_properties(khy_physics_lab PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(khy_physics_lab PRIVATE ${KHY_FEMFX_SIMD_FLAGS})
target_compile_definitions(khy_physics_lab PRIVATE WIN32 NOMINMAX $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:__forceinline=inline>)
if(EMSCRIPTEN)
    # Runs in Node (node khy_physics_lab.js rest 3), to check FEMFX's
    # WebAssembly build against a PC's (docs/WEB.md "Soft bodies").
    target_link_options(khy_physics_lab PRIVATE -sINITIAL_MEMORY=1024MB -sSTACK_SIZE=1MB
        -sDEFAULT_PTHREAD_STACK_SIZE=1MB -sPTHREAD_POOL_SIZE=8 -sEXIT_RUNTIME=1 -sNODERAWFS=1)
endif()
