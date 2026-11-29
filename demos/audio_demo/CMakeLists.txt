khy_add_game(audio_demo src/main.cpp src/AudioDemoModule.cpp)
target_link_libraries(audio_demo PRIVATE khy_engine)
engine_copy_runtime_file(audio_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/audio_demo/game.json)
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag shadow.vert shadow.frag cube.vert cube.frag)
    engine_add_shader(audio_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# Everything it shows is built from boxes in code; no assets needed.
khy_use_ui(audio_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(audio_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
