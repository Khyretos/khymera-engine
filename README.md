# Khymera Engine benchmark history

Written by `tools/benchmarks/track.py` from the Benchmarks workflow on every push to `main`; don't edit by hand. What the numbers mean: [docs/BENCHMARKS.md](https://github.com/Khyretos/khymera-engine/blob/main/docs/BENCHMARKS.md).

Latest: `c8cf7e2197` (2026-12-22T05:55:21+01:00) on AMD Ryzen 7 9800X3D 8-Core Processor           , llvmpipe (LLVM 20.1.2, 256 bits). 127 run(s) tracked.

Every run is on a shared GitHub runner (4 vCPUs, lavapipe software Vulkan), so single points wobble; look for steps that stay.

| Metric | Latest | Best | Runs |
|---|---:|---:|---:|
| `bench.audio_mix_32_voices_full_ms` | 0.0952 | 0.0952 | 121 |
| `bench.audio_mix_32_voices_ms` | 0.0574 | 0.0572 | 127 |
| `bench.cloth_16x24_basic_ms` | 2.91 | 2.64 | 71 |
| `bench.cloth_16x24_full_ms` | 8.98 | 5.31 | 71 |
| `bench.cloth_1x32_basic_ms` | 0.3123 | 0.2969 | 71 |
| `bench.cloth_1x32_full_ms` | 2.04 | 0.6111 | 71 |
| `bench.cloth_1x32_off_ms` | 0.2857 | 0.2837 | 71 |
| `bench.cloth_1x64_basic_ms` | 1.26 | 1.24 | 71 |
| `bench.cloth_1x64_full_ms` | 12.30 | 5.27 | 71 |
| `bench.cloth_bed_layers_full_ms` | 3.08 | 3.08 | 2 |
| `bench.cloth_cape_basic_ms` | 1.12 | 0.2682 | 60 |
| `bench.cloth_cape_full_ms` | 5.40 | 4.63 | 60 |
| `bench.cloth_table_wind_full_ms` | 1.70 | 0.5213 | 2 |
| `bench.fmt_format_1000_ms` | 0.1871 | 0.1871 | 1 |
| `bench.fracture_bake_cube_ms` | 4.02 | 4.02 | 127 |
| `bench.hair_1x100_straight_ms` | 0.1102 | 0.1033 | 66 |
| `bench.hair_1x160_braids_ms` | 0.3215 | 0.2568 | 48 |
| `bench.hair_1x160_cornrows_ms` | 0.0278 | 0.0270 | 48 |
| `bench.hair_1x200_3b_ms` | 0.4579 | 0.2512 | 51 |
| `bench.hair_1x200_3b_shake_ms` | 0.4418 | 0.2614 | 2 |
| `bench.hair_1x200_4c_ms` | 0.2634 | 0.1378 | 51 |
| `bench.hair_1x200_4c_shake_ms` | 0.1513 | 0.1423 | 2 |
| `bench.hair_1x200_bantu_ms` | 0.3737 | 0.3318 | 51 |
| `bench.hair_1x400_curly_ms` | 1.01 | 1.01 | 66 |
| `bench.hair_1x400_long_ms` | 0.6162 | 0.5439 | 66 |
| `bench.hair_1x400_long_solid_toggle_ms` | 0.0420 | 0.0420 | 2 |
| `bench.hair_8x200_long_ms` | 3.46 | 2.16 | 66 |
| `bench.impact_synth_8_materials_ms` | 0.8042 | 0.7846 | 127 |
| `bench.jiggle_tissue_femfx_4_ms` | 0.3919 | 0.3919 | 1 |
| `bench.jiggle_tissue_jolt_4_ms` | 0.1686 | 0.1686 | 1 |
| `bench.jiggle_tissue_springs_4_ms` | 0.0003 | 0.0003 | 1 |
| `bench.kontact_deltas_48_ms` | 0.0050 | 0.0050 | 1 |
| `bench.kontact_heap_boxes10_200_ms` | 7.20 | 7.20 | 1 |
| `bench.kontact_heap_capsules10_200_ms` | 0.8369 | 0.8369 | 1 |
| `bench.kontact_heap_cooked_200_ms` | 4.10 | 4.10 | 1 |
| `bench.kontact_heap_map_200_ms` | 3.71 | 3.71 | 1 |
| `bench.kontact_heap_wrap1_200_ms` | 0.0007 | 0.0007 | 1 |
| `bench.kontact_heap_wraps5_200_ms` | 0.0218 | 0.0218 | 1 |
| `bench.log_1000_lines_ms` | 0.2555 | 0.2555 | 1 |
| `bench.lua_script_work_ms` | 0.1090 | 0.1090 | 1 |
| `bench.lua_think_50_hooks_ms` | 0.1113 | 0.1113 | 127 |
| `bench.mpm_water_28k_ms` | 32.58 | 32.58 | 1 |
| `bench.mpm_water_28k_pool_ms` | 56.91 | 56.91 | 1 |
| `bench.net_snapshot_256_bodies_ms` | 0.0455 | 0.0438 | 127 |
| `bench.particle_fluid_2000_ms` | 2.07 | 2.07 | 127 |
| `bench.particle_fluid_8000_ms` | 8.38 | 8.38 | 1 |
| `bench.probes_instant_build_house_ms` | 157 | 157 | 1 |
| `bench.probes_instant_update_carried_lamp_exact_ms` | 1.72 | 1.72 | 1 |
| `bench.probes_instant_update_carried_lamp_ms` | 0.3034 | 0.3034 | 1 |
| `bench.probes_instant_update_moving_lamp_ms` | 0.3269 | 0.3269 | 1 |
| `bench.probes_instant_update_ms` | 0.2865 | 0.2865 | 1 |
| `bench.probes_live_sweep_house_ms` | 465 | 465 | 1 |
| `bench.rigid2d_bridge_and_carts_ms` | 0.0508 | 0.0508 | 1 |
| `bench.rigid2d_crates_400_ms` | 0.0746 | 0.0746 | 1 |
| `bench.rigid2d_raycast_1000_ms` | 0.2128 | 0.2128 | 1 |
| `bench.rigid_crates_400_ms` | 0.9477 | 0.8638 | 127 |
| `bench.rigid_raycast_1000_ms` | 0.2843 | 0.2843 | 127 |
| `bench.voice_clean_noise_20ms_ms` | 0.1161 | 0.1161 | 1 |
| `stress.crates.fps_avg` | 3.78 | 22.85 | 127 |
| `stress.crates.physics_avg_ms` | 1.18 | 0.2801 | 127 |
| `stress.fps_1pct_low` | 0.1901 | 16.28 | 127 |
| `stress.fps_avg` | 3.00 | 23.34 | 127 |
| `stress.frame_p99_ms` | 969 | 57.86 | 127 |
| `stress.impacts.fps_avg` | 3.25 | 19.00 | 127 |
| `stress.peak_rss_mb` | 1106 | 251 | 127 |
| `stress.walk.fps_avg` | 1.91 | 29.14 | 127 |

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
