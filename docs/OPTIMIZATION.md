# OPTIMIZATION.md — how this engine thinks about performance

> Program like it's for a Nintendo 64 or a PlayStation 1, with today's
> tools. Squeeze every millisecond and every megabyte, measure everything,
> and write down *why* — so the next person, or the next AI, never has to
> guess what a clever piece of code is protecting.

This file is the doctrine, the technique catalog, and the log. It exists
because the goal is an engine and marketplace that runs on practically
any machine. That doesn't happen by accident, and it doesn't survive
contributors who don't know which code is load-bearing for performance.

Three rules come before everything else:

1. **Openness** — every optimization is written down here with its
   reasoning and its measured effect. No unexplained magic.
2. **Measurement** — "faster" means a number from a benchmark, before and
   after, on stated hardware. Guesses go in the backlog, not the code.
3. **Effort** — complexity is allowed where the numbers justify it. Simple
   code is the default, not a religion: the old masters wrote hard code in
   the hot paths and plain code everywhere else. So do we, and we document
   the hard parts.

We will be wrong sometimes. When a measurement disproves an assumption,
record that too — a documented dead end saves the next person a week.

---

## 1. Budgets (what "fast enough" means)

**Reference machines** (see HARDWARE_TESTS.md):

| Machine | Spec | Target |
|---|---|---|
| **Min-spec** | 1 CPU core, ~2 GB RAM, weakest/software GPU | Must run, correctly; heavy moments may slow to ~10 FPS but must recover and never stall. |
| **Mainstream** | 4 cores, 8 GB, integrated GPU | 60 FPS in typical scenes. |
| **Dev box** | Ryzen 7 9800X3D, RX 9070 XT | 60 FPS with lots of headroom — headroom *is* the min-spec margin. |

**Frame budget at 60 Hz = 16.6 ms**, split as a starting guide (adjust
with measurements, then update this table):

| System | Budget (mainstream) | Notes |
|---|---|---|
| Physics (fixed step) | 4 ms | Measured dev box: 1.4 ms avg for the 484-piece benchmark. |
| Game logic / scripts | 2 ms | Lua later. |
| Animation / skinning | 1 ms | Skinning on the GPU (log #37); the CPU builds the bone matrices. |
| Render CPU (culling, command recording) | 3 ms | |
| UI (RmlUi + ImGui) | 1 ms | |
| Slack | ~5 ms | OS jitter, spikes. |

**Memory budget (min-spec 2 GB total):** engine + a typical game should
stay under ~500 MB resident. Benchmarks report `peak_rss_mb` for this.

---

## 2. The rules

1. **Do less work before doing work faster.** Skip what can't be seen
   (culling), what hasn't changed (dirty flags), what has stopped moving
   (sleeping), what's too small to matter (LOD, debris budgets). This has
   been the single biggest win every time so far (see the log).
2. **No heap allocation in the frame loop.** Pre-size, reuse, pool.
   Growing a `std::vector` that's cleared each frame is fine (capacity is
   kept); `new`/`make_unique` per object per frame is not.
3. **Contiguous data, touched in order.** Arrays of plain structs (or
   struct-of-arrays for hot loops) over pointer-chasing trees. Handles
   (indices) over pointers so data can move and be packed.
4. **Bake offline whatever is static.** Tetrahedralization, mip maps,
   texture compression, collision proxies, fracture patterns — computed
   once at import, never at runtime ("asset cooking").
5. **Fixed budgets, graceful degradation.** Every system that can explode
   in cost (debris, particles, AI agents, catch-up physics ticks) gets a
   cap and a documented policy for what happens past it. Slow motion is
   better than a frozen frame; fewer debris pieces is better than slow
   motion.
6. **Batch GPU work.** Fewer draw calls, fewer state changes, instancing,
   persistent mappings, one upload per frame per buffer.
7. **Spread work over time.** If it doesn't need to finish this frame
   (loading, lightmap updates, AI planning, streaming), time-slice it.
8. **Single-core first, then threads.** Everything must work on one core;
   threads are a multiplier, never a requirement. The physics pool
   already respects CPU affinity.
9. **Precision is a budget too.** 16-bit where 32 isn't needed (vertex
   UVs/normals, indices for small meshes), compressed textures, quantized
   network state.
10. **Hot code gets comments that explain the trick; this file gets an
    entry.** If you optimize something and don't write it down, you've
    created a trap for the next contributor.

---

## 3. Technique catalog — old and new, and where each fits here

| Technique | Era | Where it applies in KKE | Status |
|---|---|---|---|
| Sleeping / rest detection | all | FEMFX objects and ragdolls | ✅ done |
| Dirty flags | all | Skip vertex rebuilds for sleeping physics objects; UI data-model variables | ✅ partly |
| Fixed timestep + capped catch-up | 90s | `Application::setMaxFixedStepsPerFrame` | ✅ done |
| Object pools / free lists | 80s+ | Fracture pieces, particles, projectiles | backlog |
| Frustum culling | 90s | ModelModule instances, physics objects | in progress |
| Spatial partitioning (grid / BVH) | 90s | Culling, picking, placement in the sandbox | backlog (brute force measured fine for now — log #12) |
| Level of detail (mesh LOD, impostors) | 90s | Synty packs ship LODs in some packs; impostors for distant props | backlog |
| Texture atlases | N64/PS1 | Synty packs are built around one atlas per pack — keep it that way: one texture bind for a whole pack | ✅ natural fit |
| Mip mapping | 90s | All textures: less aliasing *and* less bandwidth | ✅ done (log #14); alpha coverage kept per mip (log #32) |
| Anisotropic filtering | 2000s | All material textures | ✅ done (log #32) |
| MSAA (forward, no G-buffer) | 2000s | Geometric edges; a setting, off on min-spec | ✅ done (log #36) |
| Texture compression (BCn/ASTC) | 2000s | Asset cooking step | 🟡 BC7 done (`kke_texcook`, KTX2 twins, ENG-F60); ASTC for phones not yet (they decode BC7 to RGBA8) |
| Vertex quantization (16-bit) | N64/PS1 | Static meshes: positions as int16 + per-mesh scale, normals as oct-encoded 2×8 bit | backlog |
| Instanced draws | 2000s | Repeated props (Synty levels are 90% repeats) | backlog |
| Baked / vertex lighting | PS1/N64 | Optional "retro/min-spec" lighting path | idea |
| Debris budget / particle hand-off | 2010s (Chaos, RayFire) | Small/far fracture pieces → GPU particles | backlog (PERFORMANCE_NOTES.md #1) |
| Clustered fracture | 2010s (Chaos) | Material-driven fracture patterns (chunks = fewer, bigger, cheaper pieces) | ✅ done (BUG-043) |
| Time-slicing | all | Asset streaming, tetrahedralization of user-placed props | backlog |
| Job system / task graph | 2010s | Physics already threaded; engine-wide jobs later | partly |
| GPU skinning | 2000s | Crowds of characters | ✅ done (ENG-G08, log #37) |
| GPU-driven rendering / compute culling | 2020s | Large open worlds | later |
| Lookup tables, branch-free math | 80s/90s | Only where a profiler says so | as needed |

---

## 4. The log — every optimization, with evidence

Newest first. "Min-spec" = 1-core emulation in the sandbox (`taskset -c 0`,
software GPU) unless stated. Each entry names the commit area and the
BUGS.md / PERFORMANCE_NOTES.md entry with full detail.

| # | What | Why it works | Measured effect | Where |
|---|---|---|---|---|
| 51 | Sky reflections: `EnvMap::prefilter` spreads the rough levels' rows over up to 8 cores, and when only the sky's colours change (the day/night clock, every 0.5 s) `SkyResolver` keeps the old map on screen while a worker builds the new one; a new image or the first sky is still built in place | The prefilter (256 GGX samples a texel) ran on the main thread every half second while the clock ran: a 47 ms hitch on soucouyant, 68-84 ms in the cloud | Prefilter 72 -> 23 ms on 4 cloud cores (same output, row by row); main thread cost for a clock step ~0 | `EnvMap.cpp`, `Sky.cpp`, tests `EnvMapResolver.*`; `KKE_SKY_ASYNC=0` turns the worker off, screenshot runs turn it off themselves |
| 52 | Pack catalog: `AssetCatalog::scan` walks the packs on up to 8 threads and merges them in the same order; the texture-variant `std::regex` is a hand matcher (`isTextureVariantName`) | The scan read every pack folder one after another at startup: 326 ms on soucouyant with the Synty packs | 24 synthetic packs (~48k files): 206-246 -> 86-98 ms on 4 cloud cores; the same catalog, errors in the same order | `AssetCatalog.cpp`, test `AssetCatalog.TextureVariantNamesMatchTheOldRegex` (5000 generated names against the old regex) |
| 53 | Model cache: what `loadModel` makes of an FBX (meshes, skeleton, sampled clips, bounds) is written once to `<user cache>/kk-engine/models`, keyed by the file's bytes and the options that change it, and read back on later loads; texture names are kept and resolved on each load | Every start parsed every FBX again with ufbx and resampled every clip per bone per frame: the UAL animation library took ~200 ms (cloud ~290 ms) each time | UAL 290 -> 25 ms on a cloud core (same meshes, bones, frames and materials bit for bit); a damaged cache file is a miss and is rewritten | `ModelCache.cpp`, `ModelAsset.cpp`, tests `ModelCache.*`; levels of detail are kept the same way (`modelcache::lodChain`, UAL mannequin's 6 levels 10 -> 0.15 ms, so no mid-game simplify hitch the second time); `KKE_MODEL_CACHE=0` off, `=<dir>` moves it; cooked art, glTF and OBJ are not cached |
| 54 | Models on all cores: `loadScene` reads and parses every file the scene needs on a `TaskPool` (up to 8), then uploads them on the main thread in scene order; goblin_horde reads UAL1_Standard, UAL1 and UAL2 at once | Scenes loaded their models one after another (Farm 500 ms, SyntyScene 150 ms of init on soucouyant), and Horde parsed its three animation libraries in a row (most of its 900 ms) | 8 FBX parses, 4 cloud cores: 277-440 -> 123-133 ms; on soucouyant to measure (with the model cache, the second start mostly reads cached files) | `SceneLoader.cpp`, `ModelModule::find`, `games/goblin_horde/Art.cpp`; a single missing file is logged once, as before |
| 55 | Lua hook calls: `ScriptVM::resume` keeps up to 8 finished coroutines and reuses them (reset only after an error or a stop); hook lists are never changed in place, so `hook.Run` walks them without a copy; a callback's results pass through without `table.pack` | Every call into Lua made a new coroutine, closed it (shrinking its stack, to grow it again next call), copied the hook list and packed the results into a table: ~19k instructions and several allocations per hook call. Fine for one Tick a frame, 4.8 ms of a 60 Hz tick with 5,000 scripted entities (an MMO zone, docs speedups doc) | Hook call 1.3-1.9 -> 0.44-0.65 us on a cloud core, 19k -> 7k instructions (callgrind); no garbage per call. Most of what is left is the instruction budget's count hook, which stays | `ScriptVM.cpp`, test `ScriptVM.HookCallsBehaveTheSameWithReusedCoroutines` |
| 56 | Draw groups kept between frames (`kke/DrawGroups.h`): instances sit in groups by model, texture override and overlay, with their world bounds and shown/loose flags side by side, kept up to date by spawn, remove, setTransform, setVisible and the deform/ragdoll setters. The camera, shadow and LOD passes walk the groups and test the stored bounds before touching an instance; the shadow pass marks what it drew instead of scanning every batch per instance; update() and frameStart() only walk rigged instances and the ones that moved | Every view and shadow cascade sorted every instance into a fresh `std::map`, the shadow singles check compared each instance with every batch, and five more passes a frame walked all instances: fine at 2,000 objects, 23 ms of ModelModule CPU a frame at 30,000 (a shooter map), 235 ms at 300,000 (an MMO zone) | ModelModule CPU per frame (camera + 4 cascades, copied algorithm, cloud): 10k 8.2 -> 5.4 ms, 30k 23 -> 10 ms, 100k 72 -> 25 ms, 300k 235 -> 57 ms. Kit: speed-bench/scale_batches.cpp. The next 10x is GPU culling (indirect draws) | `ModelModule.cpp`, `DrawGroups.h`, tests `DrawGroups.*` (random adds, removes, re-textures, moves checked against the old per-frame map) |
| 57 | Pipeline cache on disk (`kke/PipelineCache.h`): one `VkPipelineCache` for the device, read at start from `<user cache>/kk-engine/pipelines/<vendor>-<device>-<driver>.kkp` and written after loading and at exit. All 26 places that build a pipeline go through `pipelinecache::createGraphics/createCompute`, which also count the time; the log says how many were built while loading and over the whole run | Every start compiled every pipeline again for this GPU unless the driver kept its own cache (not every driver does, every driver update empties it, phones mostly have none); a pipeline first needed mid-game (an effect, a weapon) compiled in the middle of a frame. Big games have thousands | Software GPU (lavapipe, cloud): the demos build 15-24 pipelines while loading (110-240 ms) and 3-5 more mid-game; lavapipe keeps nothing in a pipeline cache, so the gain needs a real driver (soucouyant: cold vs warm with `MESA_SHADER_CACHE_DISABLE=true`). The file is checked (our hash, then the driver's vendor, device and cache UUID) before a driver sees it | `PipelineCache.cpp`, `VulkanDevice.cpp`, `Application.cpp`, tests `PipelineCache.*`; `KKE_PIPELINE_CACHE=0` off, `=<dir>` moves it. Next: build pipelines on worker threads at load and in-game (draw without the object for a frame instead of stalling) |
| 58 | GPU culling (`kke/GpuCulling.h`, `shaders/gpu_cull.comp`): rigid copies of draw groups (#56) keep a slot on the GPU (matrix, tint, world bounds, group); only changed slots are sent each frame. One compute shader per frame picks the level of detail (same switch points and hysteresis as the CPU), counts what each pass sees (each view and each shadow cascade), writes the instance list and one `VkDrawIndexedIndirectCommand` per group, level and model part. The existing instanced shaders draw it unchanged. Point-light shadows, loose, toon and skinned copies stay on the CPU path | At 10k+ copies the CPU spent most of the frame looping over every copy for every pass (camera + 4 cascades) to cull, pick a level and fill instance buffers. Open-world and MMO scenes (forests, rocks, crowds of props) and big shooter maps live at that size | Software GPU (lavapipe, cloud), scale scene (rocks on a grid, camera flying, shadows on), Models ms per frame CPU path vs GPU: 10k 5.0 vs 2.2, 30k 10.6 vs 2.3, 100k 27.8 vs 2.9; the GPU time is not in these (lavapipe runs it on the CPU threads, so real-GPU numbers come from soucouyant). Same picture at 2000 copies; with 40 changes a frame at most 2/255 off (the order within a group is not fixed), 0 validation and sync-validation errors | `GpuCulling.cpp`, `GpuCuller.cpp`, `ModelModule.cpp`, `Application.cpp` (`frameViews()`), `VulkanDevice.cpp` (needs `drawIndirectFirstInstance`), tests `GpuCulling.*`; `KKE_GPU_CULLING=0` off, `=1` on, unset: on from 4096 rigid copies. Next: occlusion culling on the GPU (Hi-Z from last frame's depth), point-light shadows |
| 59 | Shared poses for crowds (`ModelModule::setSharedPose`, ENG-F73): a looping clip is posed and skinned as 8 hidden copies, and every model on a copy is drawn from its skinned vertices in one instanced draw per part, level, texture and overlay (shadow pass, motion vectors and ray-traced stand-ins too). Lua crowds use it by default | A crowd of the same character was one CPU pose, one skinning dispatch and one draw per part per person; poses repeat anyway when everyone walks | Cloud (lavapipe), 300 UAL mannequins walking (2 parts, 13.7k triangles): 600 → 36-46 draws, 300 → 10-16 skinning dispatches and poses a frame, 0 validation errors (best-practices check on, which does report); frame time on lavapipe is the rasterizer, so real-GPU numbers come from soucouyant | `ModelModule.cpp` (`buildPoseBatches`, `reassignPose`, `leaderFor`), `ScriptBindings.cpp` (`crowd.add{share}`, `models.share`, `models.stats`). Next: vertex animation textures for far levels |
| 50 | Pads and sticks start early: `InputDevices::startEarly()` runs SDL's joystick, gamepad and sensor start-up on a worker right after the window exists (Linux), while the Vulkan device, the passes and the modules are made, and opens the pads plugged in; nothing waits for it: `InputDevices::poll()` adds the pads on the first frame after it is done, as if plugged in then (code that calls SDL's joystick functions itself calls `finishEarly()` first) | SDL enumerates and probes every HID device when the joystick subsystem starts: 457 ms on soucouyant (2 T.16000M, two 8BitDo receivers, a GameCube adapter), about 80% of every demo's module init. It can't be made cheaper from outside SDL (udev off: still 298 ms), so it runs beside other work instead | Soucouyant, waiting before module init: Input init 513-576 -> ~102 ms, but load_s barely moved (synty 0.756 -> 0.745 s): the GPU set-up is shorter than the pad start, so `run()` sat in the wait. Not waiting at all, and the stick opens (~50 ms each) on the worker: to measure | `InputDevices.cpp`, `Application.cpp`, tests `InputDevices.EarlyStartIsUsedOnceAndShutsDownCleanly`, `EarlyStartDoesNotHoldUpInit`; `KKE_INPUT_EARLY=0` turns it off |
| 49 | The texture cache (`kke/TextureCache.h`): an image kke::Texture decodes is cooked to BC7 KTX2 on one background core, kept in the user cache by a hash of its bytes, and loaded as a KTX2 from the next start | kke_texcook twins existed but nothing made them (no `.ktx2` in the repo, none for pack art or `.glb` images), so every start decoded every PNG/JPG and built its mips on the CPU | Soucouyant: the demos' images 3,362 ms -> 16 ms from the second start (a 22 MB MicroNormal PNG ~143 ms each); VRAM a quarter (cloud: 276 -> 69 MB for 11 images) | `Texture.cpp`, `TextureCache.cpp`, tests `TextureCache.*` |
| 48 | Collision shapes shared per model (`BodyDesc::shareKey`, `scale`): SceneLoader builds each model's Jolt mesh once in model space and places it by position, yaw and scale; `optimizeBroadPhase()` after a scene load | Every placement used to copy its triangles into world space and build its own BVH, so a fence piece in a grid of 12 was built 12 times | 120 placements of a 13.7k-triangle model: 748 -> 8.5 ms (cloud). Farm scene on soucouyant: 14.5 -> 11.6 ms (small props, few repeats) | `RigidWorld.cpp`, `SceneLoader.cpp`, tests `RigidWorld.SharedMesh*` |
| 47 | `loadModel` without clips tells ufbx to skip animation curves (`ignore_animation`) | An animation library FBX is mostly curves; a scene prop or a collision mesh never needs them, but ufbx parsed them all anyway | UAL1_Standard.fbx parse 115 -> 29 ms (cloud Xeon); soucouyant: ufbx parse was 70 of the file's 105 ms | `ModelAsset.cpp`, test `ModelAsset.NoAnimationsLoadsTheSameMeshAndSkeleton` |
| 46 | Water as MLS-MPM (ENG-G12; Hu et al. 2018, docs/RESEARCH.md): `kke::MpmWater` keeps particles but does its physics on a grid (particles -> grid -> particles each substep, APIC, weakly compressible), so there is no neighbour search at all; on the GPU (`kke::MpmWaterGpu`) four compute passes a substep with fixed-point atomics, the particles staying on the GPU and only new ones uploaded; on the CPU the grid writes go in 3x3-cell blocks, four colours one after another (deterministic on any thread count), and each particle's grid sums are built up along the loops (the affine matrix times the node offset, and the velocity gradient as three weighted sums) instead of a matrix product per node | Every pass is per particle or per node with no lists to build, which is what a GPU wants; buoyancy and drag on Jolt bodies come out of the same grid (`kke::WaterBodyLink`) | Dam break in a 3 x 1.5 m tank, 25,872 particles at 7 cm, ~10 substeps a 60 Hz step, GCC -O2, 4-core container: one thread 106 -> 50-61 ms (kke_bench `mpm_water_28k`, new), four threads 44 -> 36 ms (blocks instead of z slabs: the grid writes went from 1.5x to 2.4x on 4 threads). GPU against CPU from the same state (`KKE_MPM_GPU_CHECK=1`, lavapipe): particles 0.02-0.08 mm apart after a step. RX 9070 XT: HW-021 | `kke::MpmWater`, `kke::MpmWaterGpu`, `shaders/mpm_*.comp`, games/water_demo |
| 45 | The liquid's neighbour search on the GPU (`kke::FluidGpu`, `shaders/fluid_neighbours.comp`): the CPU still sorts the particles into cells (about 1% of a step); one GPU thread per particle does its 27-cell query into fixed-length lists read back from host-visible memory. Used from 1,024 particles, only while it beats the CPU (both timed, the CPU every 64th substep, as kke::ClothGpu does); lists too short or a GPU that keeps declining hand the search back to the CPU | The queries are independent per particle and were half of the step; a GPU answers all of them at once while the solver's passes stay on the CPU (colliders are C++ callbacks, and MeltVolume and the renderers read the particles every step) | melt_demo, `KKE_MELT_FILL=8000`, lavapipe on 2 worker threads (`KKE_FLUID_GPU=shared`): GPU 2.2 ms against CPU 2.1 ms a search, so the CPU is kept, as it should be on a CPU "GPU"; `KKE_FLUID_GPU_CHECK=1`: 1 of 600 searches differed (one pair at the kernel's edge). RX 9070 XT (HW-020): GPU 0.75 ms against CPU 4.4 ms a search at 27,000 particles, a step 15.3 → 8.4 ms; 0.22 against 0.86 ms at 8,000; the GPU is kept at every size, 5 of 3,840 checked searches differed | `kke::FluidGpu`, `ParticleFluid::buildNeighbourLists` |
| 44 | The liquid in cell order and on every core (Galaxy Engine's technique, docs/RESEARCH.md "Engines we learn from"): each substep copies the particles into the order of the counting-sorted grid, runs every solver pass on those copies, then writes them back; the 27 buckets around a cell are worked out once per cell, not per particle; every pass is split over a `kke::TaskPool` (the resource governor's share of the cores) | Neighbours sit side by side in memory, so the search and the passes stop missing the cache; per-particle passes only read the previous pass's values, so splitting them changes nothing: results are bit-identical on 1, 2 or 4 threads and to the old code | kke_bench (one thread, Release flags): `particle_fluid_2000` median 4.0 -> 2.8 ms, new `particle_fluid_8000` 17.8 -> 12.4 ms. Box of particles, GCC -O2, 4-core container, ms per 60 Hz step (old -> 1 thread -> 4 threads): 2,197 particles 4.4-5.5 -> 3.2-3.5 -> 1.8-2.2; 8,000: 17.9 -> 12.6 -> 5.2-5.6; 27,000: 67.7 -> 47.0 -> 18.7-19.0. Same checksums throughout | `kke::ParticleFluid::step`, `kke/TaskPool.h`; melt_demo and the showcase's lava station pass their pool |
| 43 | Occlusion culling (ENG-F13): each frame's depth shrunk on the GPU to a farthest-depth map (8x8 pixels a cell) written straight into CPU-readable memory; ModelModule tests every instance's box against the map from two frames back, once per draw, before skinning, batching and drawing | A box whose nearest corner is farther than everything seen over its rectangle can't be seen; the CPU keeps its batching (no indirect draws), the read costs one copy of a ~20k-float buffer, nothing waits | Showcase with 2,000 crates behind a wall: 1,635 of 2,713 instances skipped (with the frustum, 2,153 culled). Frame-time effect not measured cleanly yet (CI shared the PC); off by default until it is | `kke::DepthMapPass`, `kke::occludedBy`, `ModelModule::mightBeVisible` |
| 42 | GPU particles (ENG-G18 part 4): a layer marked `gpu` is written once, at birth, into a ring per kind; effect_gpu.vert works out each particle's place from its birth and the time in closed form (drag toward the wind, rise, growth, spin, tumbling, flutter, swirl), so nothing is simulated, sorted or uploaded per frame. Chosen over a compute pass: the CPU simulation costs only 0.87 ms for 200,000 particles on one core, the per-frame upload and the full-pool replacement are what cost, and a compute pass would need a hook outside the render pass in every game | The CPU writes each particle once instead of every frame; the GPU evaluates a formula per vertex; one buffer per frame in flight keeps it race-free | `downpour` (about 28,000 drops alive), GPU path vs the same layer on the CPU (KKE_PARTICLES_CPU=1): RX 9070 XT 935 -> 5800 fps (CPU update 0.82 -> 0.001 ms, recording 0.23 -> 0.11 ms, GPU 0.21 -> 0.16 ms); lavapipe on 4 cores 13.6 -> 46.2 fps; snow and every effect at once unchanged | `ParticleEffects::drawGpu`, `shaders/effect_gpu.vert`, `kke/ParticleMotion.h`, `kke/GpuParticleRing.h` |
| 41 | Particle effects drawn instanced (ENG-G18 part 3): one 60-byte instance per particle, the quad's six corners made in effect.vert from gl_VertexIndex, instead of six 68-byte vertices built and uploaded on the CPU | A seventh of the bytes written, uploaded and read per particle, and one sixth of the CPU loop | particles_demo with every effect at once (about 1100 particles): RX 9070 XT, CPU command recording 0.168 -> 0.108 ms a frame (-36%), 4277 -> 4594 fps, GPU 0.198 -> 0.202 ms; lavapipe on 4 cores 37.4 -> 37.3 fps (bound by filling pixels), racing 16.85 -> 16.89 | `ParticleEffects::build`, `ParticleEffects::drawBatch`, `shaders/effect.vert` |
| 40 | Tone mapping as one pass on an HDR scene (ENG-G17): the 3D pass writes scene light into an RGBA16F image; the curve, exposure and look run once per pixel in the first draw of the UI pass, which also does the render-scale upscale (no blit, no LDR copy, no extra render pass) | The curve no longer runs once per shaded fragment (overdraw: particles, crowds, translucency), and blending happens in linear scene light. The price is one full-screen draw and a 16-bit colour target. B10G11R11 (half the bytes) was measured too and was not faster on lavapipe, so RGBA16F stays everywhere (no alpha loss for thumbnails, no banding risk) | lavapipe, 4 cores, software-gpu target (960x540): goblin_horde 43.4 -> 45.7 fps, racing 16.4 -> 16.9, rmlui_demo 56.0 -> 56.0, sandbox 92.5 -> 87.4; desktop target at 1280x720 without MSAA: horde 24.2 -> 24.9, racing 11.6 -> 11.9, sandbox 88.3 -> 75.7 (it draws almost nothing over itself). RX 9070 XT at 1700x1384, GPU ms: racing 0.52 -> 0.54, horde 0.31 -> 0.32, sandbox 0.087 -> 0.121 (MSAA 1) and 0.18 -> 0.28 (MSAA 4) | `Renderer::beginOverlayPass`, `shaders/tonemap_post.frag`, `kke/ToneMap.h` |
| 39 | A PC whose only Vulkan device is the CPU (Mesa lavapipe: a graphics chip with no Vulkan driver, such as the HD 4600 on Kees's Windows runner) gets the `software-gpu` target automatically, decided once the Vulkan device is known: no MSAA, no shadows, 75% render scale, UI at full resolution | On a CPU every shadow cascade redraws the scene and every pixel is shaded by the same cores; past 75% scale the frame is bound by triangles, not pixels (racing at 50% gains only 7% more) | 4 cores of a 9800X3D with lavapipe (LP_NUM_THREADS=4), 1280x720, Release: racing 11.6 -> 16.4 fps, rmlui_demo 38.3 -> 55.6, sandbox 88.2 -> 93.3 | `refineForSoftwareGpu` (kke/HardwareTarget.h), `Application` |
| 38 | RmlUi filters (ENG-G09 follow-up): blurs of sigma 3 or more run on half-size images (copied down inside the scissor rectangle, blurred at half the sigma, scaled back up), the blur shader merges each two kernel taps into one linear-filtered sample, and filter passes cover only the scissor rectangle with no depth or stencil clear and no clip-mask replay | A blur's cost is samples x pixels: half size quarters the pixels and halves the taps, the paired samples halve them again, and what a wide blur loses at half size is detail it would blur away | rmlui_demo main menu (two glass panels with a backdrop blur and box-shadows, a drop-shadow title), 1280x720, software Vulkan (lavapipe, 9800X3D), Release, two runs: 47.4 fps with the effects before, 62.2-62.6 fps after, 83.3 fps with no effects (effects cost 9.1 ms -> 4.0 ms a frame); RX 9070 XT: 629 vs 622 fps, no measurable cost either way | `RmlVulkanRenderInterface::blur`, `rmlBlurTaps`, `rmlBlurAtHalfSize` |
| 37 | GPU skinning: a compute shader (`shaders/skin.comp`, one invocation per vertex) skins every visible skinned part into the vertex buffers the draw passes already read, every drawn frame; the CPU only builds the bone matrices (on the skinning threads) and the jiggle zones | CPU skinning cost grew with vertices x characters on the main and worker threads; a GPU does each vertex's four-matrix blend in parallel, and the draw paths stay unchanged (same `Vertex` layout). Dispatching paused frames too keeps both frame slots on the drawn pose | goblin_horde bot, wave 10 (60 goblins and a boss), Release, RX 9070 XT, uncapped (`KKE_BENCHMARK=1`), two runs each: frame 2.8-2.9 ms (CPU skinning) -> 0.9 ms | `ModelModule::computeEveryFrame`, `kke/GpuSkin.h`; `KKE_CPU_SKINNING=1` for the old path |
| 36 | MSAA as a setting (default 4x, 1x on software rasterisers), resolved in the render pass | Anti-aliased geometry edges with no temporal filter: a forward renderer gets MSAA without G-buffer tricks. The multisampled colour is `STORE_OP_DONT_CARE` (never written to memory after the resolve), so the bandwidth cost stays in tile/cache on GPUs that support it (#36) | Not measured on a real GPU yet (HW); lavapipe at 4x renders correctly. The min-spec path is unchanged (1x) | `Renderer::setMsaaSamples`, `Renderer::createSceneCompatiblePass`, `Pipeline` |
| 35 | Opaque model draws sorted nearest first: instances inside each instanced draw, the instanced draws, then the single draws | Early-Z rejects hidden pixels before they are shaded instead of shading far walls and painting over them. Stable sort, so equal distances never swap and flicker (#37) | Synty demo: same image (only the animated arm differs between captures), validation clean. Overdraw saving not measured yet; needs a real GPU or an overdraw view | `kke::frontToBackOrder`, `ModelModule::buildBatches`/`render` |
| 34 | `Application::setSceneCovered`: nothing 3D drawn behind a full-screen opaque menu | Rule 1, do less work: the shadow pass and render() produce pixels nobody sees (the Dead Space remake menu case). Simulation and UI-owned prepass work (thumbnails) keep running (#40) | Synty demo with it forced on: 0 scene draw calls, UI unchanged, validation clean. Frame time not compared yet | `Application::run`, `PrepassContext::sceneCovered` |
| 33 | Shadows: hardware depth-compare PCF, slope-scaled caster bias, shadow region follows the camera snapped to whole texels | Each of the 9 taps is now a bilinear 2x2 comparison (smooth ~4-texel edge for the same 9 fetches); bias scales with surface slope so the old 0.003 constant (~27 cm of peter-panning) drops to 0.0005; texel snapping keeps edges still while the region moves (#38) | Same tap count; snapping unit-tested (world point shifts by whole texels for any centre); Synty demo screenshot: soft contact shadows, no acne, validation clean | `kke::ShadowMap`, `pbr_common.glsl` |
| 32 | Anisotropic filtering (8x where supported), specular anti-aliasing from normal derivatives, coverage-preserving alpha mips | Image quality without temporal accumulation or dithering (RENDERING_PRINCIPLES.md): glancing-angle textures stay sharp, distant shiny surfaces stop sparkling, cutout foliage keeps its shape down the mip chain instead of vanishing | Coverage kept exactly in unit tests (1-in-4 stripes: plain mips 0% after two levels, fixed 25%); GPU cost not measured yet (AF is fixed-function; specular AA is a few ALU ops) | `kke::Texture`, `kke::TextureMips`, `pbr_common.glsl` |
| 32 | Melt block: distance field rebuilt only when a voxel crosses solid/empty, on a padded grid with the 13 chamfer offsets and weights computed once; heat exchange clipped to the grid | Most steps melt a little without flipping a voxel; the old sweeps bounds-checked and took a `sqrt` for every neighbour of every voxel | 24^3 block under a 700-particle lava pour: 2.7-3.0 ms -> 0.65 ms per step (melt left after 15 s identical: 67 %) | `kke::MeltVolume::step`, `rebuildDistance` |
| 31 | Breakable props: surface subdivided to 1 cell instead of half a cell, then cut exactly at the cracks | Half-cell triangles were only there so whole triangles could follow the pieces; `splitSoupAtPieces` now cuts them along the crack instead (BUG-055) | Synthetic 3.5 m pillar, 40 pieces: 11,880 glued triangles before the crack fix, 17,300 right after it, 8,640 now | `SandboxModule::makeBreakable` |
| 30 | Point-in-tet lookup on a fine grid (1/3 tet size) with a BFS-filled "nearest covered cell" for points outside the volume | Each point tests only the 2-6 tets covering its cell, and stops at the first that contains it; outside points no longer ring-search 27 coarse bins | `embedPoints`, 12,000 surface points of a 756-tet pillar: 110 ms -> 5 ms; making it breakable (embed + crack cut): ~350 ms -> ~13 ms | `kke::embedPoints` (VoxelTets.cpp) |
| 29 | Impact sounds synthesized, not sampled; each mode a recursive oscillator; cached per material x 4 levels x 4 variants | No sample library to ship or load (the N64 way: generate, don't store). `y[n] = 2cos(w)y[n-1] - y[n-2]` is one multiply-add per sample instead of a `sin()`; the cache makes repeated hits a lookup | 0.1-1 ms to make one impact, then free; bounded at 16 buffers per material | `kke::ImpactSynth`, AUDIO.md |
| 28 | Audio budgets: 32 voices (steal the quietest, drop what would be quietest), 8 impacts per frame strongest first, 80 ms per body pair, occlusion ray re-cast every 0.1 s, not every frame | Rule 5: a collapsing pile reports hundreds of contacts per frame; only the loudest few are audible. Occlusion changes slowly compared with a frame | Mixer cost bounded by voices, not by physics events; 64 simultaneous voices stay in range (test) | `AudioMixer::play`, `AudioModule::handleContacts` |
| 27 | Showcase crates merged into one mesh per frame (CPU transform of 24 vertices per crate), one draw + one shadow draw | 300 crates were 600 draws of the same cube; rebuilding ~7k vertices costs ~0.1 ms, far less than the per-draw overhead | Stress test, 4-core VM, lavapipe: crates 18.9 -> 20.5 fps, impacts 13.2 -> 15.6 fps (software raster is fill-bound, so the draw-call win on a real GPU should be larger) | `ShowcaseModule::batchCrates` |
| 26 | Resource governor: default budget is half the usable cores for workers (1..8, CPU affinity aware), 144 fps cap with vsync off, 15 fps while unfocused/minimized, optional 3D render scale 0.5..1 (offscreen pass + one linear blit, UI stays full resolution). "Use everything" lifts all of it | Rule: run with what it needs. Past ~144 fps the GPU only makes heat; a game in the background needs no 60 fps; physics threads beyond half the cores fight the OS, browser and voice chat. Render scale cuts fragment work by scale²; at 1.0 the path is off (no copy) | Town block, 4-core VM, lavapipe: 2 worker threads instead of 4; 27 -> 32 fps at scale 0.5 (software raster, so the GPU win on real hardware is larger, not measured yet) | `kke::computeBudget`, `Renderer::setRenderScale`, `Application::run` background cap |
| 25 | Instancing: 2+ visible copies of the same rigid model (same texture/overlay) drawn as one instanced draw per mesh part, shadow pass too | Level kits repeat the same wall/floor pieces hundreds of times; each copy was its own draw with its own push constants. Now one per-frame instance buffer (matrix + tint) | Synty demo start view: 28 -> 15 draw calls, identical image | `ModelModule::buildBatches`, `model_instanced.vert`, `shadow_instanced.vert` |
| 24 | Debris budget for broken breakables (default 200 pieces; oldest sleeping piece removed first) | Rule 5. FEMFX's cost follows the number of *awake bodies* (~0.15-0.2 ms each per step on one core), not tets; an eruption keeps adding bodies | `kke_physics_lab volcano`, 1 thread, 1 boulder/s: ~8 ms/step steady with a 60-piece budget; unbounded it only grows | `PhysicsModule::enforceDebrisBudget`, Physics panel slider |
| 23 | Frustum culling of model instances (camera pass) and light-frustum culling (shadow pass); culled characters aren't skinned either | An object entirely outside one frustum plane can't be on screen; a box-vs-6-planes test is ~30 flops | Synty demo start view: 17 of 44 instances skipped (draws 28 instead of ~45) | `kke::Frustum`, `ModelModule::mightBeVisible` |
| 22 | Back-face culling on for physics objects | Every face was shaded twice (BUG-050); closed pieces never show their back faces | Half the fragment work for FEMFX objects (not yet measured on a GPU) | `PhysicsModule::init` |
| 21 | Breakables as plain FEMFX bodies swapped at break time, pieces from Voronoi *snapping* instead of cutting | FEMFX's fracture path (vertex splits, fracture groups, per-tet fracture tests) disappears for them; splitting happens only when a border actually breaks; snapping moves vertices instead of adding tets (cutting was 8-13x the tets) | Lab, 1 thread, brick/plank/pane dropped at 20 m/s: 2.3 ms -> 0.35 ms avg step, 0/80 explosions (was 80/80); max step ~12 ms at the moment of a split (spawning bodies) | `PhysicsModule::Breakable`, `kke::BreakGraph`, `kke::VoronoiFracture`, `tools/physics_lab` |
| 20 | Liquid surface in screen space instead of meshing it | Building a mesh from particles (marching cubes over a density grid) costs CPU every frame and scales with volume; the screen-space method's cost is per *pixel* — one sphere pass, 4 blur dispatches, one full-screen pass — independent of particle count past the sphere pass. Render targets are created once and only rebuilt on resize | Not measured on a real GPU yet (lavapipe here). Half-resolution targets are the backlog knob for min-spec | `kke::FluidSurfaceRenderer` |
| 19 | Marching tetrahedra instead of marching cubes; SDF rebuilt only after melting | 16 cases instead of 256-entry tables, no ambiguity, watertight output (unit-tested); a melting block's surface + distance field only recompute when density changed | 24³ grid: remesh + SDF < 1 ms, and 0 ms on frames where nothing melted | `kke::MeltVolume` |
| 18 | PBF neighbour lists built once per substep, reused by every solver pass | The grid search (27 hashed cells + dedupe) ran 7x per substep; lists make it 1x, passes then walk a flat array | 216-particle test: 2.5 ms -> 0.7 ms per step (3.6x) | `kke::ParticleFluid` |
| 17 | Hot CPU files at -O2 in Debug too (`Texture.cpp`, `VoxelTets.cpp`, `FracturePattern.cpp`) | Same reasoning as FEMFX (BUG-029): pure number crunching nobody steps through; -O0 made mip generation alone ~200 ms per atlas | Part of #16's 300 -> 12 ms | `engine/CMakeLists.txt` |
| 16 | One engine-wide texture cache (`Application::textureSet`) | ModelModule and PhysicsModule each loaded the same 2048² Synty atlas: 2x the GPU memory (21 MB each with mips) and ~200 ms per extra load | Making a prop breakable: 300 ms -> 12 ms total setup (of which texture 220 -> 0 ms) | `Application.cpp` |
| 15 | Point-in-tet search on a uniform grid with precomputed inverse matrices | Brute force was O(points x tets) with a matrix inverse per test; the grid makes it ~O(points) and a barycentric test one mat3 multiply | 4,368-triangle wall: embedding 123 ms -> 1.2 ms | `kke::embedPoints` |
| 14 | Mip maps for every `kke::Texture`, built on the CPU in linear light | Distant texels were sampled from the full 2048² atlas: shimmering, and every fetch a cache miss. Box filter averages in linear space (sRGB bytes averaged directly darken each mip); two LUTs (256 floats decode, 4096 bytes encode) keep it ~10 ms per 2048² image. CPU, not `vkCmdBlitImage`: works on every device regardless of blit format support, and is the same code the asset-cooking step will run offline | Grid overlay stable at distance (it shimmered without). GPU-side win not measured yet — needs a real GPU (HW-011) | `Texture.cpp` |
| 13 | Sandbox budgets: max 6 thrown balls (oldest removed), breakable-prop proxies capped at 48 cells (288 tets) | Rule 5 — anything a player can spam gets a cap and a policy. 48 cells ≈ a Glass Sheet, the worst single object we've measured | Min-spec (1 core): breaking a crate costs ~10 ms/step while 43 pieces move, back to ~0.1 ms once they sleep (~5 s) | `SandboxModule.cpp` constants |
| 12 | Brute-force ray-vs-AABB picking, on purpose | A slab test is ~20 flops; 2,000 objects ≈ 40k flops, far under 0.1 ms. A BVH would be complexity with no measurable win at sandbox sizes — revisit when levels reach ~10k objects | Not measurable in the frame profile | `SandboxModule::pickObject`, `kke/Picking.h` |
| 11 | Asset list uses `ImGuiListClipper` | Only visible rows are submitted, so a 3,000-asset catalog costs the same as 30 | 457-asset Prototype list: no UI cost change vs an empty list | `SandboxModule::assetBrowserUi` |
| 10 | Debug lines: all lines of a frame → one vertex buffer, 1 draw per layer | Camera-facing quads built on the CPU (no geometry shader, no wide-line feature needed, works on lavapipe/mobile); buffer per frame in flight, grown to high-water mark and reused — zero allocations once warm | Sandbox grid + boxes (~110 lines): 2 draw calls | `DebugDrawModule` |
| 9 | Box-projected UVs from rest positions for physics pieces | Correctness fix, but done without extra passes: computed in the same loop that builds the vertex, from data FEMFX already stores | No measurable cost (render prep unchanged within noise) | `PhysicsModule::prepareRenderData`, BUG-036 |
| 8 | CPU skinning only when drawn, once per frame | `skinnedFrame` guard: the shadow pass and main pass share one skinning result | 4 Synty characters: skinning not visible in profile | `ModelModule::skinInstance` |
| 7 | Premultiplied alpha + sRGB-correct UI | Correctness, but also removes a per-pixel divide from the naive fix path | — | BUG-021 |
| 6 | Scene capacities sized for fracture | Correctness: dropped contacts were lost work, not saved work | Fracture no longer silently capped at 64 pieces | BUG-027 |
| 5 | One vertex buffer per frame in flight | Removes a CPU/GPU race without a stall (no `vkDeviceWaitIdle`) | — (correctness, zero cost) | BUG-026 |
| 4 | Draw only exterior tet faces; skip sleeping objects | Interior faces can never be seen; sleeping objects can't have changed | ~10x fewer triangles; settled pile render prep → ~0.08 ms | BUG-026, PERFORMANCE_NOTES |
| 3 | Cap catch-up physics ticks at 2/frame | Stops the "spiral of death": one slow tick became 8 per frame | Baseline 0.4 FPS → usable slow motion under overload | BUG-030 |
| 2 | FEMFX always -O2, even in Debug | The solver is dense SIMD; -O0 turns intrinsics into calls + spills | Glass-sheet step 200–400 ms → ~25 ms (1 core) | BUG-029 |
| 1 | FEMFX sleeping on; ground = collision plane, not a rigid body | Settled objects stop simulating; the kinematic ground body re-woke everything each step | Settled 475-piece pile: ~95 ms → ~0.2 ms per step (1 core); dev box 0.06 ms | BUG-028 |

**Headline numbers so far** (scripted physics benchmark, 1200 ticks):

| Machine | Before | After |
|---|---|---|
| Min-spec emulation | 0.6 FPS, 235 ms avg step (76 pieces) | 11 FPS, 21 ms avg step (475 pieces) |
| Dev box (release) | — | 1.00x realtime, 1.38 ms avg step, 5.77 ms max (484 pieces) |

---

## 5. Backlog (ranked by expected win on min-spec)

1. **Debris budget + hand-off to GPU particles** — worst-case physics cost
   is "many awake pieces right after a big break" (~55 ms/step for ~475
   pieces on 1 core).
2. **Debris budget** — after a break, pieces take ~7 s of *simulated*
   time to fall asleep (measured: 67 pieces, speeds decaying normally,
   FEMFX's default sleep thresholds). On one core the simulation runs in
   slow motion, so that's ~15-20 s of 10-20 ms steps. Candidates: faster
   settling for small pieces (damping / sleep thresholds per piece size in
   our FEMFX fork), a cap on awake debris, tiny pieces handed to GPU
   particles. The physics benchmark's awake count swinging 2 <-> 390 is a
   separate lead: plastic objects that creep forever and re-wake the pile.
3. **Frustum culling + instancing for props** — Synty levels are hundreds
   of repeated meshes.
4. **Mip maps** — texture bandwidth and shimmering.
5. **Vertex quantization for static meshes** — half the vertex memory
   and bandwidth, the N64 way.
6. **GPU skinning** — done (ENG-G08, log #37).
7. **Asset cooking** — bake mips, compression (#39), collision and fracture
   data at import, not at load.

## 6. How to add an entry

1. Run the relevant benchmark *before* the change and keep the report
   file (`benchmark/*.json`).
2. Make the change; comment the trick in the code, pointing here.
3. Run the benchmark *after*, same machine, same build type.
4. Add a row to §4 (and update §5 if the backlog changed). If it didn't
   help, write that down too, and revert it.
