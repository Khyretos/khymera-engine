kke_add_game(crowd_demo main.cpp CrowdDemoModule.cpp TownLayout.cpp)
target_link_libraries(crowd_demo PRIVATE kke_engine)

engine_copy_runtime_file(crowd_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/crowd_demo/game.json)
# The town's pieces (ModelModule) and the people (BigCrowdModule).
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert
               shadow_cutout.frag model.frag cube.vert cube.frag shadow.vert shadow.frag motion_objects.frag motion_instanced.vert
               crowd.vert crowd.frag crowd_card.vert crowd_card.frag crowd_shadow.vert crowd_motion.vert crowd_cull.comp crowd_sim.comp)
    engine_add_shader(crowd_demo ${CMAKE_SOURCE_DIR}/shaders/${shader})
endforeach()
# POLYGON City is found at runtime (assets/synty/ or KKE_SYNTY_DIR), never
# copied or committed: it's licensed per user. Without it the animation
# library's mannequins walk a plain board.
kke_use_ui(crowd_demo)
