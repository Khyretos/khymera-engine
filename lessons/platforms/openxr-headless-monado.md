---
id: platforms/openxr-headless-monado
title: Testing OpenXR without a headset (Monado, headless)
area: platforms
kind: method
status: merged
date: 2026-11-01
tasks: [F20]
tags: [vr, openxr, monado, testing]
what: VR tested in the cloud with Monado headless and lavapipe.
why: No headset is available for tests.
how: See the body.
source: thread lesson file lessons/openxr-headless-monado.md
---

## The lesson as written by its thread

Tested 2026-11-01 on Ubuntu 24.04 in a cloud container with lavapipe (CPU Vulkan), no GPU, no headset.

1. Install the runtime: `apt install monado-service libopenxr-loader1 mesa-vulkan-drivers` (Arch: `pacman -S monado`).
2. Start it with the null compositor and the simulated headset:
   ```sh
   export XDG_RUNTIME_DIR=$PWD/run; mkdir -p run; chmod 700 run
   export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
   export XRT_COMPOSITOR_NULL=1 SIMULATED_ENABLE=1 SIMULATED_LEFT=simple SIMULATED_RIGHT=simple
   export XR_RUNTIME_JSON=/usr/share/openxr/1/openxr_monado.json
   sleep 600 | monado-service &
   ```
3. Run the app with the same environment (it must see the same XDG_RUNTIME_DIR to find the socket).

Gotchas that cost time:
- `monado-service < /dev/null` dies with "epoll_ctl(stdin) failed": stdin must be a pipe, hence `sleep 600 |`.
- `pkill -f monado-service` from a shell whose own command line contains that text kills the shell. Use `pkill -x monado-service`.
- `SIMULATED_LEFT=1` is refused; the values are controller names: simple, wmr, ml2.
- lavapipe lacks external semaphores/fences; Monado still works because image sharing (external memory fd) is there.
- The simulated headset is 128x128 per eye with 63 mm between the eyes; `SIMULATED_ROTATE=1` turns the head slowly.

Proof the frames really reach the headset: read the eye images back after a few hundred frames (khy: `KHY_XR_CHECK=300`), check the session state is 5 (focused), both eyes have a non-black mean, and the eyes are about 0.063 m apart.

From the thread lesson file lessons/openxr-headless-monado.md.
