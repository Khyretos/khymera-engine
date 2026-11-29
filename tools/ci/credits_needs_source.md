# Files that may need a source (citation sweep, task 60)

Found while sweeping destruction and physics. Nothing here has a source named in the code, the
docs or the research notes, so none is guessed. Each is either original work (then it says
"Credit: original") or has a source nobody wrote down. The owner of the file decides.

## Destruction and physics

- `engine/include/khy/Ragdoll.h`, `engine/src/Ragdoll.cpp`: the joint limits (stiff back 25/15/15
  degrees, neck 45/35/20, legs mostly forward and back) and the spring-driven joints. Perhaps
  from Jolt's ragdoll sample or from anatomy tables; no source named.
- `engine/include/khy/PoweredRagdoll.h`: the muscle-tone idea is from the video "Improving
  ragdolls forever" (youtu.be/yY6vck8SuCY); its author is not recorded in the repo. A web search
  (2026-11-26) did not find the video's page, so the author stays unknown: Kees may know it.
- `engine/src/ClothGpu.cpp`, `engine/src/HumanClothes.cpp`, `engine/src/VrmClothes.cpp`: cloth
  set-up around Jolt cloth; check against khy/Cloth.h's credit.
- `engine/src/backends/jolt/JoltWorld.cpp`: Jolt itself is in docs/DEPENDENCIES.md; any Jolt
  sample code that was followed is not named.
- `engine/src/RigidWorld2D.cpp`: Box2D v3 is in docs/DEPENDENCIES.md; "Hertz" there is Box2D's
  contact stiffness (frequency), not a source.

## Done in the second sweep (2026-11-26)

Credited or marked original with a reason in the file itself: ScriptRagdoll, PhysicsModuleRubble
(Moller-Trumbore, slab test; the hand-off is original), SoftBodyLabScene (AMD FEMFX; recipes
original), ClimbWall (xorshift64*, plain BFS; the hash3 constants are still of unrecorded origin),
PoseCheck, MotionVerifier, GpuCulling.h (Haar and Aaltonen 2015), Occlusion.h (Greene, Kass and
Miller 1993), contact_shadows.glsl (Jimenez 2014, the same IGN constants), reflect.glsl (McGuire and
Mara 2014; ours is a fixed-step march), VirtualTexture and TerrainLook (Barrett 2008, Wicked
Engine, van Waveren 2006), CloudPass (points at CloudNoise.h), Upscale.h (points at the FSR 1
shader), BehaviorTree (Colledanchise and Ogren 2018, Unreal's observer aborts), WorldBlueprint,
WorldSigns, PlayBlocks, GameRules (original). SkyRenderer.cpp no longer exists: the sky is
sky.frag, whose cloud notes name Wicked Engine and Hillaire. What is left below stays unresolved
on purpose: nothing in the code says where it comes from and a guess would be worse than a gap.

## Still to do in the sweep

Animation, then rendering, then AI and procedural (task 60).

## Animation (60d)

(Correction in 60f: MotionLimits and StairGait do have a credit in their headers; their .cpp files now point at it.)
- `engine/src/AutoRig.cpp`, `khy/AutoRig.h`: skin weights from the nearest bone segments, smoothed;
  related to "automatic skinning" literature (for example Baran and Popovic 2007, Pinocchio) but
  the code does not say so; not guessed.
- `engine/src/BigCrowd.cpp` (shortest-path tree over the links), `engine/shaders/crowd_sim.comp`,
  `engine/src/ai/Crowd.cpp`: crowd steering and routing, no technique named.
- `engine/src/FaceRig.cpp`: expression names follow Apple ARKit, VRM, VRoid and Oculus visemes
  (names only, no code); the lip-sync rule (jaw follows loudness, vowel about every 110 ms) has
  no source.

## Rendering (60e)

Already credited elsewhere and left alone: FSR 2.2 and FSR 3.1 (vendored AMD libraries,
docs/DEPENDENCIES.md); the GPU passes whose CPU mirror header holds the credit now say
"Credit: see" (MPM water, screen GI, bloom, shadow map, fog, clustered lights, HiZ, ...).

- `engine/shaders/shading_rate.comp`: variable-rate shading rules (foveated rings, contrast
  tiles); the Vulkan extension is Khronos, the rules have no named source.

## AI and procedural (60f)

Done in 60f: 56 .cpp files whose own header holds the credit now say "Credit: see" it (animation,
rendering, physics, AI, procedural, net, storage, voice); Crowd.h credits DetourCrowd.

- `engine/src/ai/Species.cpp`: animal species rules; no source named.
- `engine/include/khy/City.h`, `engine/src/City.cpp`, `EditorCityUi.cpp`: city layout; the research
  note procedural-worlds.md may name sources (Parish and Muller 2001 is the usual one); the code
  does not.
- `engine/src/ScriptTerrain.cpp`, `TerrainStream.cpp`: chunked terrain with distance LOD; no source.
