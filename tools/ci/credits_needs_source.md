# Files that may need a source (citation sweep, task 60)

Found while sweeping destruction and physics. Nothing here has a source named in the code, the
docs or the research notes, so none is guessed. Each is either original work (then it says
"Credit: original") or has a source nobody wrote down. The owner of the file decides.

## Destruction and physics

- `engine/include/kke/Ragdoll.h`, `engine/src/Ragdoll.cpp`: the joint limits (stiff back 25/15/15
  degrees, neck 45/35/20, legs mostly forward and back) and the spring-driven joints. Perhaps
  from Jolt's ragdoll sample or from anatomy tables; no source named.
- `engine/src/ScriptRagdoll.cpp`, `engine/include/kke/ScriptRagdoll.h`: the Lua side of the powered
  ragdoll; probably original glue.
- `engine/include/kke/PoweredRagdoll.h`: the muscle-tone idea is from the video "Improving
  ragdolls forever" (youtu.be/yY6vck8SuCY); its author is not recorded in the repo.
- `engine/src/backends/femfx/PhysicsModuleRubble.cpp`: the hand-off of small broken pieces from
  FEMFX to the rigid world (issue 31); probably original.
- `engine/src/backends/femfx/SoftBodyLabScene.cpp`: scene building on AMD FEMFX; the FEMFX credit
  is in docs/DEPENDENCIES.md, the scene recipes have none.
- `engine/src/ClimbWall.cpp`: wall-climbing graph search; no technique named.
- `engine/src/ClothGpu.cpp`, `engine/src/HumanClothes.cpp`, `engine/src/VrmClothes.cpp`: cloth
  set-up around Jolt cloth; check against kke/Cloth.h's credit.
- `engine/src/backends/jolt/JoltWorld.cpp`: Jolt itself is in docs/DEPENDENCIES.md; any Jolt
  sample code that was followed is not named.
- `engine/src/RigidWorld2D.cpp`: Box2D v3 is in docs/DEPENDENCIES.md; "Hertz" there is Box2D's
  contact stiffness (frequency), not a source.

## Still to do in the sweep

Animation, then rendering, then AI and procedural (task 60).

## Animation (60d)

(Correction in 60f: MotionLimits and StairGait do have a credit in their headers; their .cpp files now point at it.)
- `engine/src/AutoRig.cpp`, `kke/AutoRig.h`: skin weights from the nearest bone segments, smoothed;
  related to "automatic skinning" literature (for example Baran and Popovic 2007, Pinocchio) but
  the code does not say so; not guessed.
- `engine/src/BigCrowd.cpp` (shortest-path tree over the links), `engine/shaders/crowd_sim.comp`,
  `engine/src/ai/Crowd.cpp`: crowd steering and routing, no technique named.
- `engine/src/FaceRig.cpp`: expression names follow Apple ARKit, VRM, VRoid and Oculus visemes
  (names only, no code); the lip-sync rule (jaw follows loudness, vowel about every 110 ms) has
  no source.
- `engine/include/kke/PoseCheck.h`, `kke/MotionVerifier.h`: checks written from Kees's request
  (D-51); probably original.

## Rendering (60e)

Already credited elsewhere and left alone: FSR 2.2 and FSR 3.1 (vendored AMD libraries,
docs/DEPENDENCIES.md); the GPU passes whose CPU mirror header holds the credit now say
"Credit: see" (MPM water, screen GI, bloom, shadow map, fog, clustered lights, HiZ, ...).

- `engine/include/kke/GpuCulling.h`, `engine/shaders/gpu_cull.comp`: GPU-driven culling in compute
  (docs/OPTIMIZATION.md #58); no source named.
- `engine/include/kke/Occlusion.h`: the CPU depth map occlusion test (ENG-F13); no source named.
- `engine/shaders/contact_shadows.glsl`, `ContactShadowPass.cpp`: the comment names "interleaved
  gradient noise" (Jimenez 2014 is the usual source) without citing it; not added without a check
  of the code.
- `engine/shaders/reflect.glsl`: screen-space reflection ray march; no technique source named.
- `engine/shaders/shading_rate.comp`: variable-rate shading rules (foveated rings, contrast
  tiles); the Vulkan extension is Khronos, the rules have no named source.
- `engine/src/backends/render/vulkan/VirtualTexture.cpp`, `TerrainLook.cpp`: virtual texturing
  page table and LRU; no source named.
- `engine/src/backends/render/vulkan/CloudPass.cpp`, `SkyRenderer.cpp`: clouds and sky; the
  header credits (if any) are not linked from these files.
- `engine/include/kke/Upscale.h`: upscaler choice; the algorithms are the vendored AMD ones.

## AI and procedural (60f)

Done in 60f: 56 .cpp files whose own header holds the credit now say "Credit: see" it (animation,
rendering, physics, AI, procedural, net, storage, voice); Crowd.h credits DetourCrowd.

- `engine/include/kke/ai/BehaviorTree.h`, `engine/src/ai/BehaviorTree.cpp`: behaviour trees with a
  blackboard (ENG-F71); the usual sources are the Halo 2 AI talk (Isla, GDC 2005) and Millington's
  AI for Games; the code does not say which it followed. Not added without a check.
- `engine/src/ai/Species.cpp`: animal species rules; no source named.
- `engine/include/kke/City.h`, `engine/src/City.cpp`, `EditorCityUi.cpp`: city layout; the research
  note procedural-worlds.md may name sources (Parish and Muller 2001 is the usual one); the code
  does not.
- `engine/src/ScriptTerrain.cpp`, `TerrainStream.cpp`: chunked terrain with distance LOD; no source.
- `engine/src/WorldBlueprint.cpp`, `WorldSigns.cpp`, `PlayBlocks.cpp`, `GameRules.cpp`: probably
  original.
