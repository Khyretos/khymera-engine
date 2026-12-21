---
id: platforms/a-pool-sized-for-every-case-costs-a-phone-gigabytes
title: "A pool sized for every case costs a phone gigabytes"
area: platforms
kind: fix
status: queued
date: 2026-12-21
tasks: ["G459"]
tags: [vulkan, memory, android, fsr3, descriptors]
what: "KD on the phone with KHY_UPSCALER=fsr3 (n123): memory jumped once from about 0.8 to 2.4 GB when the 'FSR 3.1: WxH -> WxH' line was printed, held there, and MIUI killed the game; graphics memory rose only 35 MB."
why: "The FSR SDK's Vulkan backend makes one descriptor pool sized for FFX_MAX_PASS_COUNT (200) passes of FFX_MAX_RESOURCE_COUNT (512) descriptors of each of six kinds, times 40 sets a pipeline: 24.6 million descriptors for one upscaler context. A desktop driver reserves little for it; this phone's driver held about 88 bytes each in plain memory, written once and never read again, so it went to swap (RSS fell to 0.3 GB while PSS stayed 2.4 GB). The scratch memory was ruled out: 4.8 MB."
how: "ffx_vk.h KHY_FFX_POOL_PASSES 16 and KHY_FFX_POOL_PER_PASS 16 size the pool (61,440 descriptors, 400 times fewer); FSR 3.1 needs 13 and 13 at most. gen_permutations.py stops the build when a pass binds more than 16 of one kind, and static_asserts in Fsr3Upscaler.cpp and Fsr3FrameGen.cpp check the pass counts. A full pool fails the context, and the engine falls back to FSR 2 with a log line."
purpose: "FSR 3.1 runs on phones without a one-time 2 GB jump."
proof: []
---

G459. Size a third-party library's pools for what it really binds; desktop numbers hide the cost.
Check: phone, KD, `KHY_MSAA=1 KHY_UPSCALER=fsr3`: one "FSR 3.1: WxH -> WxH" line, no "FSR 2 instead", and total PSS every 10 s near the
no-upscaler run (about 0.65-0.85 GB, not 2.4 GB) for 60 s.
