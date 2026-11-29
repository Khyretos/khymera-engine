add_executable(khy_physics_benchmark main.cpp)
target_link_libraries(khy_physics_benchmark PRIVATE femfx)
# khy/Parse.h only (header-only, standard library): this tool links FEMFX, not the engine.
target_include_directories(khy_physics_benchmark PRIVATE ${PROJECT_SOURCE_DIR}/engine/include)
set_target_properties(khy_physics_benchmark PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_compile_options(khy_physics_benchmark PRIVATE ${KHY_FEMFX_SIMD_FLAGS})
target_compile_definitions(khy_physics_benchmark PRIVATE WIN32 NOMINMAX $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:__forceinline=inline>)
