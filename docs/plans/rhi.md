# Plan: the RHI, one OpenGL ES 3 / WebGL2 backend, and a web export

Decided by Kees (2026-10-18): right after ENG-F13, build the RHI, then one
OpenGL ES 3 backend that also is WebGL2, then a `web` export with one demo
playing in the browser, then back to the gap list (F14 on). Extends
[backends-and-editor.md](backends-and-editor.md) sections 1 and 2.

## What the GL tier draws, and what it doesn't

WebGL2 is OpenGL ES 3.0: no compute shaders, no storage buffers, no ray
queries. So the GL tier is the classic forward renderer:

| Kept on GL | Off on GL (Vulkan only, the feature tiers) |
|---|---|
| The scene pass: lit models, terrain, sky, water, physics objects, particles (closed form), decals not (they read storage buffers) | Screen-space GI, reflections, refraction, volumetric fog, ray-traced anything |
| Cascaded shadows and point shadows | SMAA, TAA, bloom, depth of field, motion blur (all compute) |
| MSAA, the tone map pass (fragment), LUT grading | Many lights (clustered: compute + storage buffers): GL lights the 16 key lights |
| RmlUi and ImGui | GPU particles stepped, GPU cloth, GPU skinning, occlusion's depth map |

That halves the RHI: the ~20 compute passes stay as they are, behind a
"Vulkan only" door the GL tier never opens. Only the graphics path moves.

## Steps

- **R1a, the command list (done).** `khy::rhi::CommandList`
  (`khy/rhi/CommandList.h`): bind a pipeline, bind groups (what a
  descriptor set binds), push constants, vertex and index buffers, draws,
  viewport and scissor: every command the graphics path records (the
  survey: 30 push constants, 28 set binds, 20 vertex binds, 25 draws, 11
  index binds, 9 viewport and scissor). `RenderContext::list` and
  `ShadowRenderContext::list` carry the frame's; `VulkanCommandList` is
  each call's one vkCmd*. `Pipeline::bind` and `Mesh` draw through it,
  and the grid and debug-draw modules are the first moved.
- **R1c, the draw buffers (done).** `khy::rhi::Device` (`khy/rhi/Device.h`)
  makes `rhi::Buffer`s (vertex, index, uniform, storage; Upload memory the
  CPU writes, or Device memory filled once), and a draw names one by
  `ref()`. `Application::gpu()` is the frame's device; meshes, debug draw,
  sphere impostors, cloth, particle instances, physics objects and rubble,
  and models' instance, skinned and deformed buffers are made by it.
  `VulkanGpuDevice` wraps `khy::Buffer`; buffers that ray tracing or
  compute skinning also read get their extra Vulkan bits there.
- **R1d, bind groups (done).** The device makes bind group layouts
  (bindings: uniform buffer, storage buffer or texture, and the stages
  that read them) and bind groups, writes what each binding points at and
  takes groups back. Material textures (Application's cache), model
  surfaces, physics materials, GPU particles, hair and particle systems
  make their sets this way instead of sizing pools of their own: Vulkan's
  pools now grow, so the 1024-texture cache limit is gone.
- **R1e, textures (done).** The device makes sampled 2D textures from
  their pixels (every mip level, 8-bit sRGB or linear, or half-float),
  with the sampler a description asks for (repeat, or around the horizon
  only; trilinear or nearest level; anisotropic). `khy::Texture` keeps
  decoding and building mips on the CPU and hands the levels over;
  bind groups name a texture by `ref()`. The decal array, shadow maps
  and post-process targets stay Vulkan for now.
- **R1f, the pipeline state in the RHI's words (done).** `PipelineConfig`
  and the engine's `Vertex` say topology, culling, winding, blending,
  stencil, push constants and vertex layouts with `khy/rhi/PipelineState.h`
  types instead of Vulkan's; `Pipeline` translates them. The 51 pipelines
  read the same; only their spelling changed.
- **R1g, the lighting and shadow sets (done).** Set 0 (the lighting
  uniforms, the environment, GI, reflections, fog, shadow rays, many
  lights, decals) and set 1 (the shadow maps) are bind groups the device
  makes and writes; a texture a compute pass also writes says so
  (`TextureRef::computeWritten`, Vulkan's GENERAL layout).
- **R1h, shaders and pipelines from the device (done).** `ShaderModule`
  (SPIR-V words in; Vulkan keeps a VkShaderModule, the GL backend will turn
  them into GLSL ES) and `GraphicsPipeline` are made by `rhi::Device`
  (`createShaderModule`, `createGraphicsPipeline` from a
  `GraphicsPipelineDesc`: both shaders, the pass as a `RenderPassRef`, the
  state in the RHI's words, bind group layouts). `khy::Pipeline` reads its
  .spv files, describes itself (`Pipeline::describe`) and asks the device;
  layouts a module still makes itself stand in as borrowed bind group
  layouts. The command list still takes `khy::Pipeline`; render passes move
  in R1i. Output must not change (benchmarks within 2%, pictures identical).
- **R1b, the modules moved (done).** Models (scene and shadow), physics
  objects and rubble, particle effects (CPU batches and GPU-stepped),
  particle systems, ocean, hair, sphere impostors and cloth record their
  80 draw-path calls through `ctx.list`.
  `VulkanCommandList::groups` turns descriptor sets into bind groups
  until the device makes them. Still on a VkCommandBuffer: the fluid
  surface (its own render pass), thumbnails, the RmlUi and ImGui
  renderers, the sky and the Renderer's own passes.
- **R1i, the rest of the graphics path.** Renderer's scene, shadow and overlay
  passes, Pipeline, Mesh, Texture, ShadowMap, LightingBuffer's uniform
  part, SkyRenderer, and every module's render(): ModelModule,
  PhysicsModule, ParticleEffects' instanced path, DebugDraw, Grid, Ocean,
  the RmlUi and ImGui renderers. A module's render() takes a CommandList
  instead of a VkCommandBuffer. Compute passes keep a VkCommandBuffer.
  *Done so far (1 Nov 2026, claude/rhi-r1i):* the 2D toolkit's sprites
  (ScriptTwoD), the sky, models drawn standalone (thumbnails), the logo
  intro and the rmlui demo's backdrop draw through the command list;
  `RenderContext::lighting()`, `shadowMap()` and `defaultMaterialTexture()`
  give sets 0-2 as bind groups, so a module names no Vulkan type. What
  still records on the VkCommandBuffer is behind the "Vulkan only" door:
  motion vectors (TAA, motion blur), GPU-culled indirect draws, GPU
  skinning, particle and hair compute, the fluid surface.
  *Decided while doing it:* the UI does not move behind the RHI. RmlUi and
  Dear ImGui both ship a GL3 / GLES 3 / WebGL2 renderer of their own (MIT,
  already in our dependencies: `RmlUi_Renderer_GL3`, `imgui_impl_opengl3`),
  with layers, filters and clip masks; the GL tier uses those, and our
  Vulkan renderers stay Vulkan. Likewise the Renderer's frame (swapchain,
  scene target, MSAA resolve, tone map) is per backend: the GL tier gets a
  small frame of its own (shadow pass, scene pass, overlay, tone map)
  instead of an abstraction over every Vulkan barrier.
- **R2, OpenGL ES 3.** One backend for desktop GL 3.3 core, GLES 3.0
  (Android without Vulkan) and WebGL2. Shaders: the same GLSL, compiled to
  SPIR-V as now, turned into GLSL ES 300 by SPIRV-Cross (Apache-2.0) at
  build time; push constants become a uniform buffer, descriptor sets
  become binding points. CI runs it headless on Mesa llvmpipe.
  *Done so far (1 Nov 2026, claude/rhi-r2):* `khy::rhi::GlDevice` and its
  command list (khy/rhi/GlDevice.h) on GL 3.3 core and GLES 3.0, loaded
  through SDL's GL loader; SPIRV-Cross vendored, run when a pipeline is made
  (not at build time: one set of .spv files). The device keeps Vulkan's
  image layout (row 0 on top) and turns the picture over only when it shows
  it, so projections and read-backs are the same; uniform blocks are named
  per stage (two stages may declare one binding differently). The lit
  shaders have `.gl` variants (KHY_GL_TIER): no storage buffers, none of the
  compute-made images, so they fit in GLES 3.0's 16 texture units. Tests
  draw on Mesa llvmpipe in both context kinds and read the pixels back.
  `tools/gl_view` (`khy_gl_view <model> [--mood m] [--es] [--shot out.png]`)
  is the GL tier's frame end to end: a shadow pass, the sky and the lit model
  into RGBA16F, the tone map into RGBA8. Its CPU side is the Vulkan frame's
  (`LightingBuffer::compose`, `Mood::applyTo`, `SkyResolver`, ShadowMap's
  light matrix, `makePostParams`), so the same body under clear_day comes out
  within 0.32/255 of the Vulkan picture on average (0.5 % of pixels differ by
  more than 8, at the edges). The volumetric clouds are off on GL (the flat
  layer), as their noise is compute-made.
  Modules make their pipelines through `Application::gpu()` with bind group
  layouts (Vulkan pixel-identical). `KHY_RENDERER=gl` (or `gles`) starts the
  game itself on GL: a GL window, `khy::GlFrame` (khy/GlFrame.h: the key
  light's four cascades in a 2x2 atlas, the sky, the scene into RGBA16F, the
  tone map, screenshots through KHY_SHOTS) and the same update loop. Modules
  say whether they run there (`Module::drawsOnGlTier`); the rest are kept
  but never started, and the log names them.
  ModelModule, the Lua module and its mesh renderer run on GL too (CPU
  skinning, no GPU culling, streaming or motion vectors there; textures
  from `Application::materialTexture`). Particle liquids
  (`FluidSurfaceRenderer`: melt, water, lava) draw there as lit spheres
  (engine/src/FluidDots.h), as the blurred surface is compute; modules get
  `prepass` on GL too. starter_game's body under clear_day
  on GL is within 0.31/255 of the Vulkan frame on average.
  The menus and developer panels draw on GL with RmlUi's and Dear ImGui's
  own GL3 renderers, over the window after the tone map (RmlUi's is
  vendored in third_party/rmlui-gl3 with a run-time GL / GLES switch, and loads
  the game's PNGs through the cooked-art reader like the Vulkan one). The
  menu shell, physics (cloth pairs on the CPU), the starter's player and
  the stats panel run there too; the stats panel has no GPU timings on GL.
  Terrain (its splat look), the Lua lakes and Lua's 2D layer draw on GL too.
  The 2D layer goes over the tone-mapped picture (`Module::renderOverDisplay`,
  the GL tier's place for what Vulkan draws in the overlay pass with the
  RHI), and its shadow distances live in an RGBA16F image there
  (sprite2d.gl.frag). Textures say their own sampling (`TextureDesc::nearest`,
  `Wrap::Clamp`). Particle effects (fx.*) draw there as the CPU's: no
  GPU-born particles, GPU stepping or sort on GL (their records are storage
  buffers); `tierShader` maps a vertex shader with a `.gl` variant too.
  The grid module draws on GL too (one RHI pipeline, no storage buffers; checked on llvmpipe in imgui_demo).
  Task 205 point 3: the day and night cycle (`DayNightModule`, 23 demos and
  games: it only lights the scene), the missing-assets banner, the on-screen
  keyboard, voice chat and its markers and the in-game code page (RmlUi and
  ImGui only) run on GL too. Volumetric clouds stay Vulkan's: on GL
  `prepareVolumetricClouds` makes no noise (it used to make it on a worker
  thread for nothing) and says once "volumetric clouds need the Vulkan
  renderer"; the flat cloud layer draws (a closer GL cloud look is G911).
  What is still left out is named in one line with what the game goes
  without (`Module::glTierLoss`), e.g. "GL tier: left out Editor, Thumbnails
  (the asset browser's model pictures); they need the Vulkan renderer"; the
  editor also says so in a window when it was asked for (`startGpu`).
  R3, the web export, is its own thread.
- **R3, the web export.** Emscripten (SDL3, Jolt, Lua, RmlUi, miniaudio all
  build for it) and the GL backend as WebGL2. `khy_export web <game>`
  writes `index.html`, the `.wasm` and a data file: it plays from our site
  and uploads to itch.io as it is. Multiplayer over WebSockets (browsers
  have no UDP); FEMFX waits for its SIMD port (G11).
  *Done so far (1 Nov 2026, claude/web-export):* `emcmake cmake --preset web`
  builds the engine and starter_game with Emscripten (build-setup/cmake/web.cmake:
  threads, exceptions, a fixed 1 GB memory, WebGL2); a web build always
  starts on the GL tier as GLES 3.0. The loop waits for the browser's
  animation frame in `Window::pollEvents` (Asyncify on main, run and
  pollEvents only). `tools/packaging/web_export.py` writes the page, the
  .wasm, the game's files as a .data package, the licences and an itch.io
  zip; `khy-isolation.js` gives hosts without headers the cross-origin
  isolation threads need. WebGL's stricter rules needed two GlDevice fixes
  (a target's texture off the units before drawing into it; index buffers
  made on the index target). starter_game plays in headless Chromium with
  no WebGL errors. [WEB.md](../WEB.md) is the guide.
- **R4, the run-time choice.** Vulkan when the driver is there, GL
  otherwise; the settings menu greys out what the GL tier can't do, and
  the project still lets a developer turn everything on (Kees's rule).
  Done (local): the window is made for the first API in a start order
  (khy/GlFrame.h `gpuStartChoice`, `gpuBackendsToTry`). `KHY_RENDERER`
  (auto, vulkan, gl, gles) wins and forces that API alone; else the
  player's `graphics.renderer` in settings.json, Settings > Renderer
  (Automatic, Vulkan, OpenGL, OpenGL ES; it applies after a restart),
  whose choice still falls back so the game always starts; else
  automatic: Vulkan, then OpenGL, then OpenGL ES. A device that won't
  start passes to the next (`Application::startGpu`, the window made
  again). Automatic, a CPU-only Vulkan (lavapipe) is weighed against GL:
  GL on the GPU wins, GL on the CPU too loses (Vulkan has every
  feature). The log says what was chosen and why. On GL the menu greys
  out what isn't there (texture streaming, 3D clouds: "Vulkan only";
  `Row::locked`); Vulkan or `KHY_RENDERER=vulkan` brings them back.

Each step is its own PR, drafted by the Coder from Claude's checked
reference, with the gap rule: beat the reference design and say by how
much.
