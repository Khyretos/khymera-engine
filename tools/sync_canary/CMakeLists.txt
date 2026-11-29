# khy_sync_canary: one known Vulkan hazard, to prove sync validation runs on
# a machine before trusting a 0 from it (main.cpp's top comment). With
# --gpu-av, one known out-of-range shader write, to prove the same for
# GPU-assisted validation (task 124): its shader is compiled into the
# program as numbers (oob_write.comp.inc), so nothing ships with the games.
set(KHY_CANARY_SPV ${CMAKE_CURRENT_BINARY_DIR}/oob_write.comp.inc)
if(GLSLC_EXECUTABLE)
    set(_khy_canary_compile ${GLSLC_EXECUTABLE} -mfmt=num ${CMAKE_CURRENT_SOURCE_DIR}/oob_write.comp -o ${KHY_CANARY_SPV})
else()
    set(_khy_canary_compile ${GLSLANG_VALIDATOR_EXECUTABLE} -V -x ${CMAKE_CURRENT_SOURCE_DIR}/oob_write.comp -o ${KHY_CANARY_SPV})
endif()
add_custom_command(
    OUTPUT ${KHY_CANARY_SPV}
    COMMAND ${_khy_canary_compile}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/oob_write.comp
    COMMENT "Compiling the GPU-assisted validation canary shader"
)
add_executable(khy_sync_canary main.cpp ${KHY_CANARY_SPV})
target_include_directories(khy_sync_canary PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(khy_sync_canary PRIVATE volk)
