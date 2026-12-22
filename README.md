# Khymera Engine benchmark history

Written by `tools/benchmarks/track.py` from the Benchmarks workflow on every push to `main`; don't edit by hand. What the numbers mean: [docs/BENCHMARKS.md](https://github.com/Khyretos/khymera-engine/blob/main/docs/BENCHMARKS.md).

Latest: `2d65d88aed` (2026-12-22T12:39:59+01:00) on AMD Ryzen 7 9800X3D 8-Core Processor           , llvmpipe (LLVM 20.1.2, 256 bits). 128 run(s) tracked.

Every run is on a shared GitHub runner (4 vCPUs, lavapipe software Vulkan), so single points wobble; look for steps that stay.

| Metric | Latest | Best | Runs |
|---|---:|---:|---:|
| `bench.audio_mix_32_voices_full_ms` | 0.0950 | 0.0950 | 122 |
| `bench.audio_mix_32_voices_ms` | 0.0571 | 0.0571 | 128 |
| `bench.cloth_16x24_basic_ms` | 3.61 | 2.64 | 72 |
| `bench.cloth_16x24_full_ms` | 9.07 | 5.31 | 72 |
| `bench.cloth_1x32_basic_ms` | 0.7549 | 0.2969 | 72 |
| `bench.cloth_1x32_full_ms` | 0.9068 | 0.6111 | 72 |
| `bench.cloth_1x32_off_ms` | 0.2881 | 0.2837 | 72 |
| `bench.cloth_1x64_basic_ms` | 2.87 | 1.24 | 72 |
| `bench.cloth_1x64_full_ms` | 16.26 | 5.27 | 72 |
| `bench.cloth_bed_layers_full_ms` | 3.14 | 3.08 | 3 |
| `bench.cloth_cape_basic_ms` | 0.8837 | 0.2682 | 61 |
| `bench.cloth_cape_full_ms` | 7.02 | 4.63 | 61 |
| `bench.cloth_table_wind_full_ms` | 1.57 | 0.5213 | 3 |
| `bench.fmt_format_1000_ms` | 0.1501 | 0.1501 | 2 |
| `bench.fracture_bake_cube_ms` | 8.02 | 4.02 | 128 |
| `bench.hair_1x100_straight_ms` | 0.1076 | 0.1033 | 67 |
| `bench.hair_1x160_braids_ms` | 0.2632 | 0.2568 | 49 |
| `bench.hair_1x160_cornrows_ms` | 0.0277 | 0.0270 | 49 |
| `bench.hair_1x200_3b_ms` | 0.2549 | 0.2512 | 52 |
| `bench.hair_1x200_3b_shake_ms` | 0.2718 | 0.2614 | 3 |
| `bench.hair_1x200_4c_ms` | 0.1443 | 0.1378 | 52 |
| `bench.hair_1x200_4c_shake_ms` | 0.1448 | 0.1423 | 3 |
| `bench.hair_1x200_bantu_ms` | 0.3795 | 0.3318 | 52 |
| `bench.hair_1x400_curly_ms` | 1.83 | 1.01 | 67 |
| `bench.hair_1x400_long_ms` | 0.6139 | 0.5439 | 67 |
| `bench.hair_1x400_long_solid_toggle_ms` | 0.2648 | 0.0420 | 3 |
| `bench.hair_8x200_long_ms` | 2.53 | 2.16 | 67 |
| `bench.impact_synth_8_materials_ms` | 0.8107 | 0.7846 | 128 |
| `bench.jiggle_tissue_femfx_4_ms` | 0.3890 | 0.3890 | 2 |
| `bench.jiggle_tissue_jolt_4_ms` | 0.1660 | 0.1660 | 2 |
| `bench.jiggle_tissue_springs_4_ms` | 0.0003 | 0.0003 | 2 |
| `bench.kontact_deltas_48_ms` | 0.0051 | 0.0050 | 2 |
| `bench.kontact_heap_boxes10_200_ms` | 8.27 | 7.20 | 2 |
| `bench.kontact_heap_capsules10_200_ms` | 0.9517 | 0.8369 | 2 |
| `bench.kontact_heap_cooked_200_ms` | 4.86 | 4.10 | 2 |
| `bench.kontact_heap_map_200_ms` | 3.79 | 3.71 | 2 |
| `bench.kontact_heap_wrap1_200_ms` | 0.0007 | 0.0007 | 2 |
| `bench.kontact_heap_wraps5_200_ms` | 0.0220 | 0.0218 | 2 |
| `bench.log_1000_lines_ms` | 0.2142 | 0.2142 | 2 |
| `bench.lua_script_work_ms` | 0.1071 | 0.1071 | 2 |
| `bench.lua_think_50_hooks_ms` | 0.1100 | 0.1100 | 128 |
| `bench.mpm_water_28k_ms` | 25.56 | 25.56 | 2 |
| `bench.mpm_water_28k_pool_ms` | 41.19 | 41.19 | 2 |
| `bench.net_snapshot_256_bodies_ms` | 0.0447 | 0.0438 | 128 |
| `bench.particle_fluid_2000_ms` | 1.97 | 1.97 | 128 |
| `bench.particle_fluid_8000_ms` | 10.07 | 8.38 | 2 |
| `bench.probes_instant_build_house_ms` | 130 | 130 | 2 |
| `bench.probes_instant_update_carried_lamp_exact_ms` | 1.14 | 1.14 | 2 |
| `bench.probes_instant_update_carried_lamp_ms` | 0.3032 | 0.3032 | 2 |
| `bench.probes_instant_update_moving_lamp_ms` | 0.3226 | 0.3226 | 2 |
| `bench.probes_instant_update_ms` | 0.2860 | 0.2860 | 2 |
| `bench.probes_live_sweep_house_ms` | 505 | 465 | 2 |
| `bench.rigid2d_bridge_and_carts_ms` | 0.0515 | 0.0508 | 2 |
| `bench.rigid2d_crates_400_ms` | 0.0740 | 0.0740 | 2 |
| `bench.rigid2d_raycast_1000_ms` | 0.2248 | 0.2128 | 2 |
| `bench.rigid_crates_400_ms` | 0.9849 | 0.8638 | 128 |
| `bench.rigid_raycast_1000_ms` | 0.2865 | 0.2843 | 128 |
| `bench.voice_clean_noise_20ms_ms` | 0.1145 | 0.1145 | 2 |
| `stress.crates.fps_avg` | 3.37 | 22.85 | 128 |
| `stress.crates.physics_avg_ms` | 1.09 | 0.2801 | 128 |
| `stress.fps_1pct_low` | 0.1871 | 16.28 | 128 |
| `stress.fps_avg` | 2.49 | 23.34 | 128 |
| `stress.frame_p99_ms` | 5343 | 57.86 | 128 |
| `stress.impacts.fps_avg` | 2.47 | 19.00 | 128 |
| `stress.peak_rss_mb` | 1103 | 251 | 128 |
| `stress.walk.fps_avg` | 1.58 | 29.14 | 128 |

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
