add_executable(kke_physics_benchmark main.cpp)
target_link_libraries(kke_physics_benchmark PRIVATE femfx)
# kke/Parse.h only (header-only, standard library): this tool links FEMFX, not the engine.
target_include_directories(kke_physics_benchmark PRIVATE ${PROJECT_SOURCE_DIR}/engine/include)
set_target_properties(kke_physics_benchmark PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_compile_options(kke_physics_benchmark PRIVATE ${KKE_FEMFX_SIMD_FLAGS})
target_compile_definitions(kke_physics_benchmark PRIVATE WIN32 NOMINMAX $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:__forceinline=inline>)
