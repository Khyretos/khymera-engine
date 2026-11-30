---
id: testing/a-checker-zero-means-nothing
title: A checker's 0 means nothing until you have seen it say 1
area: testing
kind: method
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [validation, vulkan layers, canary]
what: A validation tool reported 0 problems on one machine and 45 on another.
why: A 0 can mean 'never ran'.
how: Feed it a known problem (a canary) first; see the body.
source: thread lesson file quality/lesson-p3.md
---

## The lesson as written by its thread

**Situation.** A validation tool reports 0 problems on one machine and 45 on another, on the same code. You can't tell from the 0 whether the code is fine there or the tool never ran. It could be loaded but switched off, given a settings file it didn't read, or a version that checks differently. With the Vulkan validation layer the output looks the same either way: nothing.

**Approach.** Before trusting a 0, run the tool on a tiny program with one problem you made on purpose, and a twin with that problem fixed. If the tool reports the made-up problem and stays quiet on the twin, it runs and it can see. Only then does its 0 on the real program mean something. Keep the program as small as possible so it can't fail for any other reason, and give it an exit code a script can read.

For Vulkan sync validation, the smallest hazard is two writes to the same buffer with no barrier between them:

```cpp
vkCmdFillBuffer(cmd, buffer, 0, 4096, 0x11111111u);
if (withBarrier) {
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
}
vkCmdFillBuffer(cmd, buffer, 0, 4096, 0x22222222u);   // write after write unless the barrier is there
```

Count what reaches a `VK_EXT_debug_utils` callback (`pMessageIdName` contains `SYNC-HAZARD`), and exit 0 only when the count matches the expectation: 1 or more without the barrier, 0 with it. Add one mode that switches the check on from code (`VK_EXT_layer_settings`, `validate_sync = true`). If that mode works and the environment mode doesn't, the settings never reached the tool.

**Result (tested 2026-11-08, khymera-engine `tools/sync_canary`).**
- Cloud, lavapipe, layer 1.3.275: no layer gave 0 hazards, exit 1 (correct: nothing ran). Layer plus settings file gave 1. With the barrier, 0. Forced on from code, 1. A missing driver exited 2 cleanly.
- Kees's PC, RX 9070 XT, layer 1.4.363: the same four results. So the crowd demo's 0 hazards there were real, and the cloud's 45 most likely came from the older layer checking that one render-pass case more strictly. The fix is still worth applying, because the spec requires it.
- The same idea caught a second blind spot. The CI demo runs only ever used Vulkan, so the crowd demo's crash on the GL fallback went unseen until someone ran it with no Vulkan driver. One more loop with `KHY_RENDERER=gl` now covers all 29 demos.

**Rule.** For any check whose silence you rely on (validators, linters, sanitizers, test filters), keep one input that must fail, and run it wherever the check runs.

From the thread lesson file quality/lesson-p3.md.
