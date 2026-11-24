# References

What the engine learns from. We **learn and reimplement; we never copy code**, and we cite the source in the header or
doc that uses it. Free and open source first.

| Where | What is there |
|---|---|
| [RESEARCH.md](../RESEARCH.md) | Papers we build on (MPM water, screen-space fluids, volumetric fog, PBR), groups to follow, engines we learn from |
| [RENDERING_PRINCIPLES.md](../RENDERING_PRINCIPLES.md) | The rendering arguments with their sources |
| [PROCEDURAL_ANIMATION.md](../PROCEDURAL_ANIMATION.md) | Animation sources: FABRIK (Aristidou and Lasenby 2011), Raibert 1986, Hildebrand and Alexander gait work |
| [MOTION_MATCHING.md](../MOTION_MATCHING.md) | Motion matching: Clavet (GDC 2016); Holden, Kanoun, Perepichka and Popa, *Learned Motion Matching* (SIGGRAPH 2020) and Holden's articles; Bollo, *Inertialization* (GDC 2018) |
| [LEVEL.md](../LEVEL.md), `kke/Csg.h` | Cutting brushes (CSG): Thibault and Naylor, BSP set operations (SIGGRAPH 1987); Evan Wallace's csg.js (MIT, ideas only) |
| [SOUND_GRAPH.md](../SOUND_GRAPH.md) | Filters from Robert Bristow-Johnson's *Audio EQ Cookbook*; pink noise from Paul Kellet's filter (musicdsp.org) |
| [EDITOR.md](../EDITOR.md) "Auto-tile rules", `kke/AutoTile.h` | Auto-tile rules as LDtk lays them out (Sébastien Bénard, MIT) |
| [PATH_TRACE.md](../PATH_TRACE.md) | The reference view: Kajiya, *The Rendering Equation* (1986); Pharr, Jakob and Humphreys, *Physically Based Rendering* 4th ed.; Jarzynski and Olano, GPU hash functions (JCGT 2020) |
| [MATERIAL_GRAPH.md](../MATERIAL_GRAPH.md) | Material graphs: Perlin, *Improving Noise* (SIGGRAPH 2002); Worley, *A Cellular Texture Basis Function* (SIGGRAPH 1996); Quilez, tileable noise (iquilezles.org); Jarzynski and Olano, GPU hash functions (JCGT 2020); Sobel and Feldman (1968); Wavefront MTL PBR extension (Clara.io 2015); Substance Designer, Blender and Unreal material editors as the way of working |
| [LOD.md](../LOD.md) | Simplification by meshoptimizer (Arseny Kapoulkine, MIT) |
| [Videos and papers we learned from](sources.md) | Every talk, video and paper we studied, cited, with what we took (the files themselves cannot ship) |
| [DEPENDENCIES.md](../DEPENDENCIES.md) | Every library, its version and licence |
| [lessons](../lessons/index.md) | What each fix taught, with the source it came from |
| [Videos and proof](../proof/index.md) "Papers" (the showcase's copy of the manual, `showcase/manual/`) | The PDFs of papers kept with the project (marching cubes, cubical marching squares, Nanite, procedural building and city layout, primal-dual dynamics) and the talks we studied, linked from one list |

Rule: a doc that uses an idea names where it came from. If you add one without a source, the next reader cannot trust it.
