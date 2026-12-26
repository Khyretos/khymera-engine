---
id: testing/a-bench-file-name-is-from-where-you-started
title: "A bench file name is from where you started"
area: testing
kind: fix
status: queued
date: 2026-12-20
tasks: ["182"]
tags: [bench, paths, runtime-folder, linux]
what: "KHY_OPTION_LAB_CSV=perf.csv wrote no file where soucouyant's row 182 run was started (Linux, 20392d736), while Windows wrote one."
why: "A build tree's program moves to bin/runtime before the lab runs (enterRuntimeDirectory, when the start folder has no compiled shaders), so a relative name lands there. Only settings in RuntimeFolder.cpp's kPathSettings list are made absolute from the start folder first, and KHY_OPTION_LAB_CSV and KHY_THEORY_BENCH_FILE were not in it. The lab also said 'bench written' without checking the file opened."
how: "Both settings are in kPathSettings now. The lab logs the whole path it wrote, or a warning that it could not open the file."
purpose: "A bench run writes its file where the person who started it looks for it, on every system."
proof: []
---

Row 182 follow-up. Every new setting that names a file or folder goes into `kPathSettings` (engine/src/backends/sdl/RuntimeFolder.cpp).
Check: `KHY_OPTION_LAB_BENCH=1 KHY_OPTION_LAB_CSV=perf.csv ./build/bin/tools/khy_physics_bench` from the repo root writes ./perf.csv, and the log line
"bench written to <repo>/perf.csv".
