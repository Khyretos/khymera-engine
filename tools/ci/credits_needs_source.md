# Files that may need a source (citation sweep, task 60)

Found while sweeping destruction and physics. Nothing here has a source named in the code, the
docs or the research notes, so none is guessed. Each is either original work (then it says
"Credit: original") or has a source nobody wrote down. The owner of the file decides.

## Destruction and physics


## Decided 19 Dec (task 60, the 12 files of handoff/citations-60-decisions-1206.md)

Marked in the files themselves as "Credit: original (task 60: no source found ..., so written here)", with the closest
published work named as "related, not known as the source": Ragdoll, the cloth set-ups (ClothGpu, HumanClothes,
VrmClothes), JoltWorld, AutoRig (Baran and Popovic 2007), BigCrowd and crowd_sim.comp (Green 2008), FaceRig (ARKit,
VRM, Oculus names; the lip-sync rule original), shading_rate.comp (Yang et al. 2019, FidelityFX Variable Shading),
Species, City (Parish and Muller 2001, Chen et al. 2008). PoweredRagdoll cites its video by link (author not found).
RigidWorld2D points at its header (Box2D v3, MIT). Still open: the terrain files below, left until the editor's terrain
work is merged.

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

## Rendering (60e)

Already credited elsewhere and left alone: FSR 2.2 and FSR 3.1 (vendored AMD libraries,
docs/DEPENDENCIES.md); the GPU passes whose CPU mirror header holds the credit now say
"Credit: see" (MPM water, screen GI, bloom, shadow map, fog, clustered lights, HiZ, ...).


## AI and procedural (60f)

Done in 60f: 56 .cpp files whose own header holds the credit now say "Credit: see" it (animation,
rendering, physics, AI, procedural, net, storage, voice); Crowd.h credits DetourCrowd.

- `engine/src/ScriptTerrain.cpp`, `TerrainStream.cpp`: chunked terrain with distance LOD; no source.
