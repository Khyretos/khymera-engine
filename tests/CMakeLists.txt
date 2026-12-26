# Unit tests for this engine's pure-logic code — see docs/HISTORY.md "Test suite &
# coverage" for why Vulkan/GPU-touching code is deliberately NOT covered
# here, and stays verified by actually building and running the engine
# headlessly instead.
add_executable(khy_tests
    test_upscaler_plugins.cpp # drop-in vendor upscalers (task 129)
    test_rml_text_safety.cpp
    test_ray_mesh_work.cpp
    test_installer.cpp # the installer (task 158-40j, engine/src/Installer.h)
    test_code_syntax.cpp
    test_engine_helpers.cpp
    test_transport_registry.cpp
    test_ai_tools.cpp
    test_virtual_keyboard.cpp
    test_virtual_input.cpp

    test_asset_warnings.cpp

    test_sim_frames.cpp
    test_code_buffer.cpp
    test_code_check.cpp
    test_editor_json_step.cpp
    test_game_manifest.cpp
    test_tet_mesh_asset.cpp
    test_marketplace_index.cpp
    test_parse.cpp
    test_steps.cpp
    test_engine_error.cpp
    test_engine_settings.cpp
    test_settings_catalog.cpp
    test_window_pin.cpp
    test_demo_panel_layout.cpp
    test_fps_counter.cpp
    test_sort_by_key.cpp # sorting by a worked-out number (engine/src/SortByKey.h)
    test_dynamic_resolution.cpp
    test_gl_device.cpp
    test_big_crowd_gl.cpp # the GL tier's crowd (engine/src/BigCrowdGl.h)
    test_fluid_dots.cpp # the GL tier's liquid (engine/src/FluidDots.h)
    test_morph.cpp
    test_face_rig.cpp
    test_face_capture.cpp
    test_lod_chain.cpp
    test_background_jobs.cpp
    test_ground.cpp
    test_wfc.cpp
    test_grass_field.cpp # khy::GrassField blade placement (engine/src/GrassField.cpp)
    test_script_wfc.cpp
    test_voxels.cpp
    test_shape_fit.cpp
    test_solid_grid.cpp # khy::SolidGrid, open meshes filled from the outside (G815)
    test_shape_cook.cpp # khy::shapecook, a model's collision from its mesh (G816)
    test_kontact_bench.cpp # the Kontact heap: 200 trays as wraps, boxes, capsules, the map, cooked parts (G806)
    test_script_voxels.cpp
    test_terrain_stream.cpp
    test_impostor.cpp
    test_model_asset.cpp
    test_gltf_asset.cpp
    test_ragdoll.cpp
    test_model_ragdoll.cpp # a limp body pulled along by one of its bodies (row 30)
    test_benchmark_report.cpp
    test_asset_catalog.cpp
    test_material_list.cpp
    test_known_packs.cpp
    test_picking.cpp
    test_play_blocks.cpp
    test_orders.cpp
    test_vehicle_kinds.cpp
    test_node_graph.cpp
    test_node_blocks.cpp
    test_node_variables.cpp
    test_play_block_files.cpp
    test_rules_script.cpp
    test_tune_script.cpp
    test_game_data.cpp
    test_teams.cpp
    test_video_record_path.cpp
    test_ai.cpp
    test_ai_wild.cpp
    test_terrain.cpp
    test_dev_console.cpp
    test_tree_growth.cpp
    test_tree_kit.cpp
    test_crowd_shapes.cpp
    test_terrain_brush.cpp
    test_city.cpp
    test_day_night.cpp
    test_touch_gestures.cpp
    test_touch_controls.cpp
    test_hud_layout.cpp
    test_ui_ring.cpp
    test_demo_panel.cpp
    test_voxel_fracture.cpp
    test_interior_fill.cpp
    test_particle_fluid.cpp
    test_mpm_water.cpp
    test_mpm_water_gpu.cpp
    test_task_pool.cpp
    test_melt_volume.cpp
    test_stress_solver.cpp
    test_wake_zones.cpp # wake-up zones: what a hit wakes, the awake-tet budget (row 29c)
    test_wake_bodies.cpp # things that bend when hit: wake on the cage, settle, bake the dent in, break (row 29c step 2)
    test_auto_see_inside.cpp # walls off by themselves while following someone inside (row 31)
    test_life_spots.cpp # seats, beds and counters carry their own spots for the town (row 31 step 2)
    test_particle_library.cpp
    test_particle_looks.cpp
    test_level_collision.cpp
    test_voronoi_fracture.cpp
    test_break_graph.cpp
    test_broken_files.cpp
    test_anim_events.cpp
    test_anim_player.cpp
    test_mantle.cpp
    test_motion_warp.cpp
    test_animator.cpp
    test_anim_rig.cpp
    test_bone_automap.cpp
    test_character_ik.cpp
    test_setting_refs.cpp
    test_foot_lock_trace.cpp
    test_quit_watchdog.cpp
    test_stair_gait.cpp
    test_motion_limits.cpp
    test_animation_weight.cpp
    test_gait.cpp
    test_kerb_gait.cpp
    test_held_arm.cpp
    test_motion_verifier.cpp
    test_inventory.cpp
    test_body_shape.cpp
    test_edge_fingers.cpp
    test_human.cpp
    test_body_measure.cpp
    test_stylized_human.cpp
    test_vrm_clothes.cpp
    test_vrm.cpp
    test_procedural_anim.cpp
    test_climb_wall.cpp
    test_climb_mountains.cpp
    ${CMAKE_SOURCE_DIR}/games/climb_race/Mountains.cpp
    ${CMAKE_SOURCE_DIR}/games/climb_race/NetRace.cpp
    ${CMAKE_SOURCE_DIR}/games/climb_race/Progress.cpp
    ${CMAKE_SOURCE_DIR}/games/climb_race/Ghost.cpp
    test_tennis.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/src/Rules.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/src/Court.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/src/Netting.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/src/Shot.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/animation/Swing.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/src/Bot.cpp
    ${CMAKE_SOURCE_DIR}/games/tennis/src/NetTennis.cpp
    test_unity_store.cpp
    test_unity_skin_bind.cpp
    ${CMAKE_SOURCE_DIR}/plugins/unity_import/src/UnityStore.cpp
    test_flight.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/Flight.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/Course.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/FlyNet.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/Stunts.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/Combat.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/Megastructures.cpp
    test_combat.cpp
    test_combat_targeting.cpp
    test_enemy_brain.cpp
    test_moveset.cpp
    test_weapon_grip.cpp
    test_sword_form.cpp
    test_weapon_form.cpp
    test_powered_ragdoll.cpp
    test_ragdoll_bumps.cpp # khy/RagdollBumps.h: bodies react to each other (task 176)
    test_wounds.cpp # khy/Wounds.h: vital points and wounds (task 186)
    test_blade_cut.cpp # task 177: blade resistance, bleeding, khy/BoneCut.h
    test_hitboxes.cpp
    test_hitbox_history.cpp
    test_sidekick.cpp
    test_mesh_lod.cpp
    test_hlod.cpp
    test_lightmap.cpp
    test_big_crowd.cpp
    test_starter_clips.cpp
    test_life_sim.cpp
    test_town_kit.cpp
    test_town_grammar.cpp
    test_floor_plan.cpp
    test_town_rules.cpp
    test_server_kit.cpp # row 83: server, relay and directory on one machine
    test_server_browser.cpp # row 83: what a server list shows and joins
    test_gen.cpp
    test_kit.cpp
    test_art_guard.cpp
    test_blueprint.cpp
    test_world_blueprint.cpp
    test_rulebook.cpp
    test_process.cpp
    test_process_run.cpp
    test_break_the_city.cpp # task 209h: the game made only from a process diagram, the launcher list
    test_process_edit.cpp
    test_kids_menu.cpp
    test_script_process.cpp
    test_depgraph.cpp
    test_depscene.cpp
    test_deplayout.cpp
    test_room_fit.cpp # khy/RoomFit.h: furniture fitted into rooms by their boxes
    test_walk_reach.cpp # khy/WalkReach.h: walk from the way in to every room and every piece used
    test_pad_rescan.cpp # InputDevices::rescanPads: a pad whose added event was missed is opened by poll (G680)
    test_spline.cpp # khy/Spline.h: paths drawn as curves, the road mesh, the paths file, spline.* (G781)
    test_house_static.cpp # khy/HouseStatic.h: a house's pieces as one static model, the dormant look (G430)
    test_dormancy.cpp # khy/Dormancy.h: a house is one static body until someone is near or hits it (G430)
    test_street_plan.cpp # khy/StreetPlan.h: streets of houses, every one livable, numbers (G485)
    test_house_kit.cpp # khy/HouseKit.h: row of rijtjeshuizen, twee-onder-een-kap, villa; livable, layers and joints (G433)
    test_camera_fade_ease.cpp # khy/CameraFadeEase.h: the camera fade eased per script body, a fade group as a whole (G433c)
    test_auto_camera_range.cpp # khy/AutoCameraRange.h: the auto camera gives the game its own far plane back (G899 step 7)
    test_town_livable.cpp # task 156m: the town's rooms and pieces walked to (TownValidate validateWalk)
    test_vehicle_damage.cpp # khy/VehicleDamage.h: hits, bent wheels, drowning, repair (G438)
    test_vehicle_flex.cpp # khy/VehicleFlex.h: bodies that dent like metal, tyres that flex (task 200)
    test_vehicle_cage.cpp # khy/VehicleCage.h + VehicleParts.h: a cage that bends, doors and bumpers that come off (task 200 step 2)
    test_vehicle_rig.cpp # khy/VehicleRig.h: sticks, arm joints, tank drive, parts on parts (KD gap 3)
    test_roomchoice.cpp
    test_missiongrammar.cpp
    test_missionspace.cpp
    test_dungeon_rules.cpp
    test_dungeon_theme.cpp

    test_colour_safe.cpp

    test_dungeon_playthrough.cpp
    test_script_fired_by.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/CityGen.cpp
    test_town_circulation.cpp
    test_town_building_rules.cpp
    test_town_regional.cpp
    test_town_156j.cpp
    test_town_156k.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownWalk.cpp
    test_wildlife.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownLayout.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/CityKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownBlueprint.cpp
    test_town_blueprint.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownGrammar.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/FloorPlan.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownRules.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownValidate.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownRegional.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/KitUv.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/RoomClutter.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownLife.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/Interiors.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/Wildlife.cpp
    test_demolition.cpp
    ${CMAKE_SOURCE_DIR}/demos/destruction_demo/Demolition.cpp
    test_unity_closeup.cpp
    ${CMAKE_SOURCE_DIR}/plugins/unity_import/src/CloseUp.cpp
    test_resource_governor.cpp
    test_step_plan.cpp
    test_draw_skip.cpp
    test_hardware_target.cpp
    test_device_profile.cpp
    test_frame_stats.cpp
    test_frame_pacing.cpp
    test_profiler.cpp
    test_bidi.cpp
    test_localization.cpp
    test_world_fonts.cpp
    test_ui_access.cpp
    test_accessibility.cpp
    test_crash_reporter.cpp
    test_bench_recorder.cpp
    test_queue_wait.cpp
    test_upload_queue.cpp
    test_town_stream.cpp
    test_test_harness.cpp
    test_contact_shadows.cpp
    test_audio_diffraction.cpp
    test_two_d.cpp
    test_two_d_project.cpp
    test_node_lesson.cpp
    test_auto_tile.cpp
    test_tiled_map.cpp
    test_ldtk_map.cpp
    test_aseprite_file.cpp
    test_rigid_world_2d.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/backends/imgui/test_editor_ui.cpp # the ImGui backend's own test: fonts, theme, ui::line
    test_editor_edits.cpp
    test_editor_panels.cpp
    test_editor_open_lock.cpp
    test_editor_shell.cpp
    test_editor_hints.cpp
    test_asset_import.cpp
    test_agent_link.cpp
    test_editor_view.cpp
    test_drone_camera.cpp
    test_load_progress.cpp
    test_editor_watch.cpp
    test_editor_anim.cpp
    test_rml_patch.cpp
    test_prefab.cpp
    test_shape_mesh.cpp
    test_interactions.cpp
    test_model_material_overrides.cpp
    test_model_face_cut.cpp
    test_paint.cpp
    test_shader_info.cpp
    test_media_info.cpp
    test_anim_edits.cpp
    test_cloth_edits.cpp
    test_hair_edits.cpp
    test_api_docs.cpp
    test_zones.cpp
    test_wires.cpp
    test_physics_golden.cpp
    test_csv.cpp
    test_editor_clip.cpp
    test_editor_look.cpp
    test_editor_lod.cpp
    test_editor_graph.cpp
    test_editor_machine.cpp
    test_machine_doc.cpp
    test_motion_matching.cpp
    test_path_trace.cpp
    test_material_graph.cpp
    test_effect_fields.cpp
    test_gl_clouds.cpp
    test_sound_graph.cpp
    test_motion_matching.cpp
    test_triangle_bvh.cpp
    test_light_portals.cpp
    test_light_probes.cpp
    test_probe_transfer.cpp
    test_upscale.cpp
    test_haptics.cpp
    test_crowd.cpp
    test_wind_sway.cpp
    test_nav_links.cpp
    test_nav_debris.cpp
    test_sightlines.cpp
    test_mods.cpp
    test_reverb_zones.cpp
    test_asset_bundle.cpp
    test_cooked_file.cpp
    test_isolation.cpp
    test_git_repo.cpp
    test_body_clipping.cpp
    test_editor_studio.cpp
    test_platform_process.cpp
    test_node_walk.cpp
    test_viewports.cpp
    test_xr.cpp
    test_lobby.cpp
    test_outfit.cpp
    test_game_shell.cpp
    test_physics_bridge.cpp
    test_physics_world.cpp
    test_buoyancy.cpp
    test_camera_rig.cpp
    test_json_form.cpp
    test_breakable_pin.cpp
    test_breakable_bake.cpp
    test_surf_wave.cpp
    test_surf_breakers.cpp
    test_surf_rider.cpp
    test_stall_sampler.cpp
    test_voxel_lod.cpp
    test_breakable_buckets.cpp
    test_first_person_body.cpp
    test_camera_director.cpp
    test_behavior_tree.cpp
    test_script_behavior.cpp
    test_state_machine.cpp
    test_script_state_machine.cpp
    test_state_machine_hfsm2.cpp
    test_anim_compress.cpp
    test_mocap.cpp
    test_timeline.cpp
    test_walk_out.cpp
    test_script_timeline.cpp
    test_script_zones.cpp
    test_script_wires.cpp
    test_level.cpp
    test_ids.cpp
    test_csg.cpp
    test_hot_module.cpp
    test_hot_pe.cpp
    test_kd_hot_state.cpp
    test_world_signs.cpp
    test_parts.cpp
    test_spot_lights.cpp
    test_pad_pointer.cpp
    test_script_parts.cpp
    test_music.cpp
    test_script_music.cpp
    test_rollback.cpp
    test_small_helpers.cpp
    test_world_stream.cpp
    test_script_world.cpp
    test_weather.cpp
    test_script_weather.cpp
    test_script_water.cpp
    test_scene_file.cpp
    test_scene_bake.cpp
    test_net.cpp
    test_body_deltas.cpp # khy::net body deltas: the bodies lane against the client's ack (G807)
    test_event_batch.cpp # khy::net event batches: a net tick's hits, dents and breaks in one message (G807)
    test_websocket.cpp
    test_input_replay.cpp
    test_anim_sync.cpp # khy::net::AnimSync: one animation sync for multiplayer (row 82)
    test_net_scale.cpp # khy::net row 81: interest grid, player deltas, per-connection flood limits
    test_random.cpp
    test_server.cpp
    test_relay.cpp
    test_rollback_link.cpp
    test_online_replay.cpp
    test_matchmaking.cpp
    test_synced_tables.cpp
    test_storm.cpp # row 80: storm test bots, tick meter, junk datagrams
    test_voice.cpp
    test_storage.cpp
    test_save_slots.cpp
    test_input_map.cpp
    test_demo_controls.cpp
    test_tool_wheel.cpp
    test_world_buttons.cpp
    test_interactables.cpp
    test_callout.cpp
    test_handheld_fit.cpp
    test_weapon_sounds.cpp
    test_button_prompts.cpp
    test_ui_profile.cpp
    test_input_devices.cpp
    test_input_devices_events.cpp
    test_controller_notice.cpp
    test_web_pads.cpp # browser controllers without the standard layout (engine/src/backends/sdl/WebPads.h)
    test_input_event_map.cpp
    test_floating_bodies.cpp
    test_audio.cpp
    test_video.cpp
    test_cpu_check.cpp
    test_engine_sound.cpp
    test_tyre.cpp
    test_footsteps.cpp
    test_sound_library.cpp
    test_room_acoustics.cpp
    test_wav_file.cpp
    test_spatializer.cpp
    test_thumbnails.cpp
    test_log.cpp
    test_logo_mesh.cpp
    test_texture_cache.cpp
    test_texture_prefetch.cpp
    test_model_cache.cpp
    test_clip_list.cpp
    test_pipeline_cache.cpp
    test_draw_groups.cpp
    test_gpu_culling.cpp
    test_hiz.cpp
    test_texture_compress.cpp
    test_texture_mips.cpp
    test_texture_style.cpp
    test_texture_streaming.cpp
    test_virtual_texture.cpp
    test_shadow_projection.cpp
    test_lights.cpp
    test_draw_order.cpp
    test_tone_mapper.cpp
    test_tone_map_cpu.cpp
    test_top_level_split.cpp
    test_color_formats.cpp
    test_script_fx.cpp
    test_model_shape.cpp
    test_particle_sim.cpp
    test_particle_motion.cpp
    test_screen_gi.cpp
    test_reflection_march.cpp
    test_refraction.cpp
    test_smaa.cpp
    test_bloom.cpp
    test_clustered_lights.cpp
    test_color_lut.cpp
    test_depth_of_field.cpp
    test_motion_blur.cpp
    test_particle_step.cpp
    test_decals.cpp
    test_occlusion.cpp
    test_rhi_command_list.cpp
    test_rhi_device.cpp
    test_rhi_graphics_pipeline.cpp
    test_rhi_pipeline_state.cpp
    test_shadow_rays.cpp
    test_shading_rate.cpp
    test_software_bvh.cpp
    test_vulkan_library.cpp
    test_vulkan_layers.cpp
    test_own_cache.cpp
    test_runtime_folder.cpp
    test_taa.cpp
    test_ground_mist.cpp
    test_volumetric_fog.cpp
    test_sky.cpp
    test_cloud_noise.cpp
    test_envmap.cpp
    test_gpu_skin.cpp
    test_model_views.cpp
    test_jiggle.cpp
    test_auto_rig.cpp
    test_rml_data_binding.cpp
    test_ui_check.cpp
    test_rml_url.cpp
    test_menu_closed.cpp
    test_menu_fit.cpp
    test_panel_edges.cpp
    test_ui_element.cpp
    test_rml_filters.cpp
    test_frame_retire_queue.cpp
    test_geometry_arena.cpp
    test_held_keys.cpp
    test_list_step.cpp
    test_anti_cheat.cpp
    test_fair_play.cpp
    test_content_packs.cpp
    test_data_file.cpp
    test_data_numbers.cpp
    test_femfx_scene.cpp
    test_soft_body_lab.cpp
)
target_link_libraries(khy_tests PRIVATE khy_engine khy_render_vulkan GTest::gtest_main imgui khy_imguizmo) # imgui: the backend's own test (test_editor_ui.cpp); khy_imguizmo: its gizmo drag (G985)
# A MinGW Debug khy_tests.exe is about 2.5 GB, over what Windows will start: its debug info goes to khy_tests.exe.debug.
khy_split_debug_info(khy_tests)
# C++ hot reload (test_hot_module.cpp): two builds of one hot module, "before" and "after an edit".
if(KHY_HOT_RELOAD)
    khy_hot_host_program(khy_tests)
    khy_add_hot_module(khy_test_hot_a hot/hot_counter.cpp)
    khy_add_hot_module(khy_test_hot_b hot/hot_counter.cpp)
    target_compile_definitions(khy_test_hot_a PRIVATE KHY_HOT_STEP=1)
    target_compile_definitions(khy_test_hot_b PRIVATE KHY_HOT_STEP=10)
    # A visible one for the pictures (docs/HOT_RELOAD.md): KHY_HOT_MODULES=../hot/libkhy_hot_banner.so ./starter_game
    khy_add_hot_module(khy_hot_banner hot/hot_banner.cpp)
    khy_add_hot_module(khy_hot_banner_2 hot/hot_banner.cpp)
    target_compile_definitions(khy_hot_banner PRIVATE KHY_HOT_BUILD=1)
    target_compile_definitions(khy_hot_banner_2 PRIVATE KHY_HOT_BUILD=2)
    add_dependencies(khy_tests khy_test_hot_a khy_test_hot_b khy_hot_banner khy_hot_banner_2)
    target_compile_definitions(khy_tests PRIVATE KHY_HOT_TESTS=1 KHY_HOT_TEST_A="$<TARGET_FILE:khy_test_hot_a>" KHY_HOT_TEST_B="$<TARGET_FILE:khy_test_hot_b>")
endif()
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src/backends/femfx) # FemfxHandles.h, for the soft-body tests
if(KHY_ENABLE_JOLT)
    target_sources(khy_tests PRIVATE test_rigid_world.cpp test_bone_pieces.cpp test_limb_hits.cpp test_body_contact.cpp test_low_gap.cpp test_charged_strike.cpp test_impact_feedback.cpp test_rigid_breakables.cpp test_structures.cpp test_material_library.cpp test_material_impact.cpp test_material_cost.cpp test_prop_materials.cpp test_fracture_modes.cpp test_impact_fracture.cpp test_melt_pieces.cpp test_projectiles.cpp test_ray_debris.cpp test_shot_trails.cpp test_bullet_damage.cpp test_gun_aim.cpp test_rigid_joints.cpp test_cloth.cpp test_body_proxies.cpp test_garment.cpp test_garment_pictures.cpp test_cloth_settle.cpp test_cloth_look.cpp test_cloth_bench.cpp test_hair.cpp test_locomotion.cpp test_jolt_ragdoll.cpp test_move_check.cpp test_scene_prepare.cpp test_crane_pad.cpp test_shape_prebuild.cpp test_vehicle_model.cpp test_breakable_materials.cpp test_sheet_bullets.cpp test_collision_shapes.cpp test_distance_map.cpp test_carry_fit.cpp test_fasteners.cpp test_joint_library.cpp test_join_touching.cpp test_day_night_module.cpp test_house_cost.cpp test_still_parts_rest.cpp test_break_cost.cpp test_spawn_guard.cpp test_build_commit.cpp test_felling.cpp test_weight_collapse.cpp test_debris_trim.cpp)
endif()
if(ENGINE_ENABLE_LUA)
    target_sources(khy_tests PRIVATE test_script_vm.cpp test_cookbook.cpp test_override_guide.cpp test_lua_check.cpp)
    if(KHY_ENABLE_NET)
        target_sources(khy_tests PRIVATE test_server_scripts.cpp)
    endif()
endif()
khy_set_program_kind(khy_tests tests) # bin/tests/
target_compile_definitions(khy_tests PRIVATE KHY_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(KHY_ENABLE_OPUS_FILES)
    target_compile_definitions(khy_tests PRIVATE KHY_TEST_OPUS_FILES=1) # .opus decoding is built in (test_audio.cpp)
endif()
if(KHY_ENABLE_VIDEO)
    target_compile_definitions(khy_tests PRIVATE KHY_TEST_VIDEO=1) # AV1 WebM video is built in (test_video.cpp)
endif()
if(KHY_ENABLE_VIDEO_RECORDING)
    target_compile_definitions(khy_tests PRIVATE KHY_TEST_VIDEO_RECORDING=1) # recording too
endif()
target_compile_definitions(khy_tests PRIVATE KHY_SHADER_DIR="${KHY_RUNTIME_DIR}/shaders") # test_gl_device.cpp
# test_cpu_check.cpp (task 107c): whether this configuration's engine needs
# AVX2, worked out from the CMake options and not from the test file's own
# macros, so the test can't agree with a check that asks for nothing. FEMFX
# (-mavx2 -mfma on x86) or Jolt's USE_AVX2 make the engine need it; the
# low-end-pc preset turns both off.
set(KHY_TEST_NEEDS_AVX2 0)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" AND NOT EMSCRIPTEN)
    if((KHY_ENABLE_FEMFX AND KHY_FEMFX_X86) OR (KHY_ENABLE_JOLT AND USE_AVX2) OR CMAKE_CXX_FLAGS MATCHES "-march=(x86-64-v[34]|native|haswell|znver)")
        set(KHY_TEST_NEEDS_AVX2 1)
    endif()
endif()
target_compile_definitions(khy_tests PRIVATE KHY_TEST_NEEDS_AVX2=${KHY_TEST_NEEDS_AVX2})
# Same seed, same run: physics and Lua (docs/DETERMINISM.md).
if(KHY_ENABLE_JOLT AND ENGINE_ENABLE_LUA)
    target_sources(khy_tests PRIVATE test_determinism.cpp test_script_terrain_world.cpp)
endif()
# The party game's show, glass and wire format (test_party.cpp).
if(KHY_ENABLE_JOLT AND KHY_ENABLE_NET)
    target_sources(khy_tests PRIVATE test_party.cpp
        ${CMAKE_SOURCE_DIR}/games/party/Show.cpp
        ${CMAKE_SOURCE_DIR}/games/party/Shatter.cpp
        ${CMAKE_SOURCE_DIR}/games/party/NetParty.cpp)
    target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/games/party)
endif()

# ToneMapper.ValuesMatchTheShader reads engine/shaders/tonemap.glsl (and
# ToneMapCpu.PostPassEncodesForUnormTargets tonemap_post.frag). They are built
# into the test binary because the Release workflow runs khy_tests from a
# packaged build (no source tree, and the package ships only SPIR-V).
file(READ ${CMAKE_SOURCE_DIR}/engine/shaders/tonemap.glsl KHY_TONEMAP_GLSL)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/engine/shaders/tonemap.glsl)
configure_file(tonemap_glsl.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/tonemap_glsl.h @ONLY)
file(READ ${CMAKE_SOURCE_DIR}/engine/shaders/tonemap_post.frag KHY_TONEMAP_POST_FRAG)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/engine/shaders/tonemap_post.frag)
configure_file(tonemap_post_frag.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/tonemap_post_frag.h @ONLY)
target_include_directories(khy_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

# The cookbook's Lua recipes (docs/cookbook/recipes/), built in the same
# way for test_cookbook.cpp: each must compile, and the play ones run.
file(GLOB_RECURSE KHY_COOKBOOK_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/docs/cookbook/recipes/*.lua)
list(SORT KHY_COOKBOOK_FILES)
set(KHY_COOKBOOK_RECIPES "")
foreach(f ${KHY_COOKBOOK_FILES})
    file(RELATIVE_PATH rel ${CMAKE_SOURCE_DIR}/docs/cookbook/recipes ${f})
    file(READ ${f} lua)
    string(APPEND KHY_COOKBOOK_RECIPES "    { \"${rel}\", R\"KHY_RECIPE(${lua})KHY_RECIPE\" },\n")
endforeach()
configure_file(cookbook_recipes.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/cookbook_recipes.h @ONLY)
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/games/cookbook/src ${CMAKE_SOURCE_DIR}/games/cookbook/animation)
# Climb Race's mountain files and race setup (test_climb_mountains.cpp).
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/games/climb_race)
# The Flying demo's flight model and island (test_flight.cpp).
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/demos/flying_demo/src)
target_compile_definitions(khy_tests PRIVATE KHY_CLIMB_MOUNTAINS_DIR="${CMAKE_SOURCE_DIR}/games/climb_race/mountains")
# Tennis's rules, flight maths and CPU footwork (test_tennis.cpp).
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/games/tennis/src ${CMAKE_SOURCE_DIR}/games/tennis/animation)
# The crowd demo's town and its life (test_life_sim.cpp).
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src)
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/demos/destruction_demo)
# The starter player's procedural actions (task 122): built from games/template.
target_sources(khy_tests PRIVATE test_player_gestures.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerGestures.cpp)
# The starter player's crawl on hands and knees (task 122d).
target_sources(khy_tests PRIVATE test_player_crawl.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerCrawl.cpp)
# G240: a carrying hand kept out of the piece it holds (games/template/animation/CarryClear.h).
target_sources(khy_tests PRIVATE test_carry_clear.cpp)
# G409: a carrying body's knees kept out of the piece (games/template/animation/CarryKnees.h).
target_sources(khy_tests PRIVATE test_carry_knees.cpp)
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/games/template/src ${CMAKE_SOURCE_DIR}/games/template/animation)
# The Unity import's pack library (plugins/unity_import, test_unity_store.cpp).
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/plugins/unity_import/src)

# The shipped moods (assets/moods/), built in the same way for test_sky.cpp.
file(GLOB KHY_MOOD_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/moods/*.yaml)
list(SORT KHY_MOOD_FILES)
set(KHY_MOOD_ENTRIES "")
foreach(f ${KHY_MOOD_FILES})
    get_filename_component(n ${f} NAME)
    file(READ ${f} text)
    string(APPEND KHY_MOOD_ENTRIES "    { \"${n}\", R\"KHY_MOOD(${text})KHY_MOOD\" },\n")
endforeach()
set(KHY_SKY_NAMES "")
foreach(entry ${KHY_SKIES})
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 name)
    string(APPEND KHY_SKY_NAMES "\"${name}\", ")
endforeach()
configure_file(moods_data.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/moods_data.h @ONLY)

include(GoogleTest)
# PRE_TEST: tests are listed when ctest runs, not at build time, so a
# cross build (Windows .exe on Linux) doesn't have to run them to link.
gtest_discover_tests(khy_tests DISCOVERY_MODE PRE_TEST)

# Engine-internal headers (the UI library backend lives in engine/src/ui): tests of those internals include them as "ui/...".
target_include_directories(khy_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)

# Task 129: stand-in vendor shims for test_upscaler_plugins.cpp (a good one, one built for another ABI, one without Vulkan).
set(KHY_UPSCALER_FIXTURES ${CMAKE_CURRENT_BINARY_DIR}/upscaler_fixture)
if(KHY_BIN_BY_KIND)
    set(KHY_UPSCALER_FIXTURES ${KHY_BIN_DIR}/tests) # travels with khy_tests to the Windows runners
endif()
foreach(variant good:KHY_UPSCALER_ABI_VERSION:KHY_UPSCALER_API_VULKAN abi2:2:KHY_UPSCALER_API_VULKAN d3d12:KHY_UPSCALER_ABI_VERSION:KHY_UPSCALER_API_D3D12)
    string(REPLACE ":" ";" parts ${variant})
    list(GET parts 0 vname)
    list(GET parts 1 vabi)
    list(GET parts 2 vapis)
    add_library(khy_fake_upscaler_${vname} MODULE fake_upscaler.cpp)
    set_target_properties(khy_fake_upscaler_${vname} PROPERTIES PREFIX "" OUTPUT_NAME "fake_upscaler_${vname}"
        LIBRARY_OUTPUT_DIRECTORY ${KHY_UPSCALER_FIXTURES} RUNTIME_OUTPUT_DIRECTORY ${KHY_UPSCALER_FIXTURES} CXX_VISIBILITY_PRESET default)
    target_include_directories(khy_fake_upscaler_${vname} PRIVATE ${CMAKE_SOURCE_DIR}/engine/include)
    target_compile_definitions(khy_fake_upscaler_${vname} PRIVATE FAKE_ABI=${vabi} FAKE_APIS=${vapis})
    add_dependencies(khy_tests khy_fake_upscaler_${vname})
endforeach()
target_compile_definitions(khy_tests PRIVATE KHY_UPSCALER_FIXTURE_DIR="${KHY_UPSCALER_FIXTURES}"
    KHY_UPSCALER_GOOD="fake_upscaler_good${CMAKE_SHARED_MODULE_SUFFIX}" KHY_UPSCALER_ABI2="fake_upscaler_abi2${CMAKE_SHARED_MODULE_SUFFIX}"
    KHY_UPSCALER_D3D12="fake_upscaler_d3d12${CMAKE_SHARED_MODULE_SUFFIX}")
