# Khymera Engine benchmark history

Written by `tools/benchmarks/track.py` from the Benchmarks workflow on every push to `main`; don't edit by hand. What the numbers mean: [docs/BENCHMARKS.md](https://github.com/Khyretos/khymera-engine/blob/main/docs/BENCHMARKS.md).

Latest: `5e76831fc2` (2026-12-22T20:14:19+01:00) on AMD Ryzen 7 9800X3D 8-Core Processor           , llvmpipe (LLVM 20.1.2, 256 bits). 129 run(s) tracked.

Every run is on a shared GitHub runner (4 vCPUs, lavapipe software Vulkan), so single points wobble; look for steps that stay.

| Metric | Latest | Best | Runs |
|---|---:|---:|---:|
| `bench.audio_mix_32_voices_full_ms` | 0.0953 | 0.0950 | 123 |
| `bench.audio_mix_32_voices_ms` | 0.0574 | 0.0571 | 129 |
| `bench.cloth_16x24_basic_ms` | 6.08 | 2.64 | 73 |
| `bench.cloth_16x24_full_ms` | 11.44 | 5.31 | 73 |
| `bench.cloth_1x32_basic_ms` | 0.3067 | 0.2969 | 73 |
| `bench.cloth_1x32_full_ms` | 0.8449 | 0.6111 | 73 |
| `bench.cloth_1x32_off_ms` | 0.2962 | 0.2837 | 73 |
| `bench.cloth_1x64_basic_ms` | 1.43 | 1.24 | 73 |
| `bench.cloth_1x64_full_ms` | 18.27 | 5.27 | 73 |
| `bench.cloth_bed_layers_full_ms` | 1.11 | 1.11 | 4 |
| `bench.cloth_cape_basic_ms` | 0.2705 | 0.2682 | 62 |
| `bench.cloth_cape_full_ms` | 7.34 | 4.63 | 62 |
| `bench.cloth_table_wind_full_ms` | 0.7394 | 0.5213 | 4 |
| `bench.fmt_format_1000_ms` | 0.1397 | 0.1397 | 3 |
| `bench.fracture_bake_cube_ms` | 7.66 | 4.02 | 129 |
| `bench.hair_1x100_straight_ms` | 0.1055 | 0.1033 | 68 |
| `bench.hair_1x160_braids_ms` | 0.2592 | 0.2568 | 50 |
| `bench.hair_1x160_cornrows_ms` | 0.0275 | 0.0270 | 50 |
| `bench.hair_1x200_3b_ms` | 0.2649 | 0.2512 | 53 |
| `bench.hair_1x200_3b_shake_ms` | 0.2652 | 0.2614 | 4 |
| `bench.hair_1x200_4c_ms` | 0.1400 | 0.1378 | 53 |
| `bench.hair_1x200_4c_shake_ms` | 0.1415 | 0.1415 | 4 |
| `bench.hair_1x200_bantu_ms` | 0.3360 | 0.3318 | 53 |
| `bench.hair_1x400_curly_ms` | 0.8898 | 0.8898 | 68 |
| `bench.hair_1x400_long_ms` | 0.5779 | 0.5439 | 68 |
| `bench.hair_1x400_long_solid_toggle_ms` | 0.2762 | 0.0420 | 4 |
| `bench.hair_8x200_long_ms` | 2.45 | 2.16 | 68 |
| `bench.impact_synth_8_materials_ms` | 0.8194 | 0.7846 | 129 |
| `bench.jiggle_tissue_femfx_4_ms` | 0.3940 | 0.3890 | 3 |
| `bench.jiggle_tissue_jolt_4_ms` | 0.1670 | 0.1660 | 3 |
| `bench.jiggle_tissue_springs_4_ms` | 0.0003 | 0.0003 | 3 |
| `bench.kontact_deltas_48_ms` | 0.0051 | 0.0050 | 3 |
| `bench.kontact_heap_boxes10_200_ms` | 7.74 | 7.20 | 3 |
| `bench.kontact_heap_capsules10_200_ms` | 0.8622 | 0.8369 | 3 |
| `bench.kontact_heap_cooked_200_ms` | 3.71 | 3.71 | 3 |
| `bench.kontact_heap_map_200_ms` | 3.72 | 3.71 | 3 |
| `bench.kontact_heap_wrap1_200_ms` | 0.0007 | 0.0007 | 3 |
| `bench.kontact_heap_wraps5_200_ms` | 0.0221 | 0.0218 | 3 |
| `bench.log_1000_lines_ms` | 0.2107 | 0.2107 | 3 |
| `bench.lua_script_work_ms` | 0.1130 | 0.1071 | 3 |
| `bench.lua_think_50_hooks_ms` | 0.1131 | 0.1100 | 129 |
| `bench.mpm_water_28k_ms` | 19.03 | 19.03 | 3 |
| `bench.mpm_water_28k_pool_ms` | 36.41 | 36.41 | 3 |
| `bench.net_snapshot_256_bodies_ms` | 0.0436 | 0.0436 | 129 |
| `bench.particle_fluid_2000_ms` | 2.56 | 1.97 | 129 |
| `bench.particle_fluid_8000_ms` | 9.37 | 8.38 | 3 |
| `bench.probes_instant_build_house_ms` | 214 | 130 | 3 |
| `bench.probes_instant_update_carried_lamp_exact_ms` | 1.12 | 1.12 | 3 |
| `bench.probes_instant_update_carried_lamp_ms` | 0.2980 | 0.2980 | 3 |
| `bench.probes_instant_update_moving_lamp_ms` | 0.3134 | 0.3134 | 3 |
| `bench.probes_instant_update_ms` | 0.2902 | 0.2860 | 3 |
| `bench.probes_live_sweep_house_ms` | 538 | 465 | 3 |
| `bench.rigid2d_bridge_and_carts_ms` | 0.0513 | 0.0508 | 3 |
| `bench.rigid2d_crates_400_ms` | 0.0747 | 0.0740 | 3 |
| `bench.rigid2d_raycast_1000_ms` | 0.2098 | 0.2098 | 3 |
| `bench.rigid_crates_400_ms` | 1.00 | 0.8638 | 129 |
| `bench.rigid_raycast_1000_ms` | 0.2922 | 0.2843 | 129 |
| `bench.voice_clean_noise_20ms_ms` | 0.1120 | 0.1120 | 3 |
| `stress.crates.fps_avg` | 3.71 | 22.85 | 129 |
| `stress.crates.physics_avg_ms` | 1.14 | 0.2801 | 129 |
| `stress.fps_1pct_low` | 0.1922 | 16.28 | 129 |
| `stress.fps_avg` | 2.88 | 23.34 | 129 |
| `stress.frame_p99_ms` | 926 | 57.86 | 129 |
| `stress.impacts.fps_avg` | 3.16 | 19.00 | 129 |
| `stress.peak_rss_mb` | 1091 | 251 | 129 |
| `stress.walk.fps_avg` | 1.73 | 29.14 | 129 |

![bench.audio_mix_32_voices_full_ms](charts/bench_audio_mix_32_voices_full_ms.svg)

![bench.audio_mix_32_voices_ms](charts/bench_audio_mix_32_voices_ms.svg)

![bench.cloth_16x24_basic_ms](charts/bench_cloth_16x24_basic_ms.svg)

![bench.cloth_16x24_full_ms](charts/bench_cloth_16x24_full_ms.svg)

![bench.cloth_1x32_basic_ms](charts/bench_cloth_1x32_basic_ms.svg)

![bench.cloth_1x32_full_ms](charts/bench_cloth_1x32_full_ms.svg)

![bench.cloth_1x32_off_ms](charts/bench_cloth_1x32_off_ms.svg)

![bench.cloth_1x64_basic_ms](charts/bench_cloth_1x64_basic_ms.svg)

![bench.cloth_1x64_full_ms](charts/bench_cloth_1x64_full_ms.svg)

![bench.cloth_bed_layers_full_ms](charts/bench_cloth_bed_layers_full_ms.svg)

![bench.cloth_cape_basic_ms](charts/bench_cloth_cape_basic_ms.svg)

![bench.cloth_cape_full_ms](charts/bench_cloth_cape_full_ms.svg)

![bench.cloth_table_wind_full_ms](charts/bench_cloth_table_wind_full_ms.svg)

![bench.fmt_format_1000_ms](charts/bench_fmt_format_1000_ms.svg)

![bench.fracture_bake_cube_ms](charts/bench_fracture_bake_cube_ms.svg)

![bench.hair_1x100_straight_ms](charts/bench_hair_1x100_straight_ms.svg)

![bench.hair_1x160_braids_ms](charts/bench_hair_1x160_braids_ms.svg)

![bench.hair_1x160_cornrows_ms](charts/bench_hair_1x160_cornrows_ms.svg)

![bench.hair_1x200_3b_ms](charts/bench_hair_1x200_3b_ms.svg)

![bench.hair_1x200_3b_shake_ms](charts/bench_hair_1x200_3b_shake_ms.svg)

![bench.hair_1x200_4c_ms](charts/bench_hair_1x200_4c_ms.svg)

![bench.hair_1x200_4c_shake_ms](charts/bench_hair_1x200_4c_shake_ms.svg)

![bench.hair_1x200_bantu_ms](charts/bench_hair_1x200_bantu_ms.svg)

![bench.hair_1x400_curly_ms](charts/bench_hair_1x400_curly_ms.svg)

![bench.hair_1x400_long_ms](charts/bench_hair_1x400_long_ms.svg)

![bench.hair_1x400_long_solid_toggle_ms](charts/bench_hair_1x400_long_solid_toggle_ms.svg)

![bench.hair_8x200_long_ms](charts/bench_hair_8x200_long_ms.svg)

![bench.impact_synth_8_materials_ms](charts/bench_impact_synth_8_materials_ms.svg)

![bench.jiggle_tissue_femfx_4_ms](charts/bench_jiggle_tissue_femfx_4_ms.svg)

![bench.jiggle_tissue_jolt_4_ms](charts/bench_jiggle_tissue_jolt_4_ms.svg)

![bench.jiggle_tissue_springs_4_ms](charts/bench_jiggle_tissue_springs_4_ms.svg)

![bench.kontact_deltas_48_ms](charts/bench_kontact_deltas_48_ms.svg)

![bench.kontact_heap_boxes10_200_ms](charts/bench_kontact_heap_boxes10_200_ms.svg)

![bench.kontact_heap_capsules10_200_ms](charts/bench_kontact_heap_capsules10_200_ms.svg)

![bench.kontact_heap_cooked_200_ms](charts/bench_kontact_heap_cooked_200_ms.svg)

![bench.kontact_heap_map_200_ms](charts/bench_kontact_heap_map_200_ms.svg)

![bench.kontact_heap_wrap1_200_ms](charts/bench_kontact_heap_wrap1_200_ms.svg)

![bench.kontact_heap_wraps5_200_ms](charts/bench_kontact_heap_wraps5_200_ms.svg)

![bench.log_1000_lines_ms](charts/bench_log_1000_lines_ms.svg)

![bench.lua_script_work_ms](charts/bench_lua_script_work_ms.svg)

![bench.lua_think_50_hooks_ms](charts/bench_lua_think_50_hooks_ms.svg)

![bench.mpm_water_28k_ms](charts/bench_mpm_water_28k_ms.svg)

![bench.mpm_water_28k_pool_ms](charts/bench_mpm_water_28k_pool_ms.svg)

![bench.net_snapshot_256_bodies_ms](charts/bench_net_snapshot_256_bodies_ms.svg)

![bench.particle_fluid_2000_ms](charts/bench_particle_fluid_2000_ms.svg)

![bench.particle_fluid_8000_ms](charts/bench_particle_fluid_8000_ms.svg)

![bench.probes_instant_build_house_ms](charts/bench_probes_instant_build_house_ms.svg)

![bench.probes_instant_update_carried_lamp_exact_ms](charts/bench_probes_instant_update_carried_lamp_exact_ms.svg)

![bench.probes_instant_update_carried_lamp_ms](charts/bench_probes_instant_update_carried_lamp_ms.svg)

![bench.probes_instant_update_moving_lamp_ms](charts/bench_probes_instant_update_moving_lamp_ms.svg)

![bench.probes_instant_update_ms](charts/bench_probes_instant_update_ms.svg)

![bench.probes_live_sweep_house_ms](charts/bench_probes_live_sweep_house_ms.svg)

![bench.rigid2d_bridge_and_carts_ms](charts/bench_rigid2d_bridge_and_carts_ms.svg)

![bench.rigid2d_crates_400_ms](charts/bench_rigid2d_crates_400_ms.svg)

![bench.rigid2d_raycast_1000_ms](charts/bench_rigid2d_raycast_1000_ms.svg)

![bench.rigid_crates_400_ms](charts/bench_rigid_crates_400_ms.svg)

![bench.rigid_raycast_1000_ms](charts/bench_rigid_raycast_1000_ms.svg)

![bench.voice_clean_noise_20ms_ms](charts/bench_voice_clean_noise_20ms_ms.svg)

![stress.crates.fps_avg](charts/stress_crates_fps_avg.svg)

![stress.crates.physics_avg_ms](charts/stress_crates_physics_avg_ms.svg)

![stress.fps_1pct_low](charts/stress_fps_1pct_low.svg)

![stress.fps_avg](charts/stress_fps_avg.svg)

![stress.frame_p99_ms](charts/stress_frame_p99_ms.svg)

![stress.impacts.fps_avg](charts/stress_impacts_fps_avg.svg)

![stress.peak_rss_mb](charts/stress_peak_rss_mb.svg)

![stress.walk.fps_avg](charts/stress_walk_fps_avg.svg)
