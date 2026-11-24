# Videos and papers we learned from

The engine learns from talks, videos and papers, and writes everything anew. Most of these files **cannot ship with
the engine** (they belong to their authors), so this page cites each one: who made it, where to find it, and what we
took from it. Search for the title to watch or read the original. The ideas used in code are credited in the file
that uses them ([Credits](../CREDITS.md)); the full list of sources per subject is on [References](references.md).

> [!NOTE]
> We take ideas only, never code, art or text. Where a video showed a commercial tool, we took the way of working,
> not the tool.

## Talks and videos

### Animation and physics

| Video | Made by | What we took |
|---|---|---|
| *An Indie Approach to Procedural Animation* (GDC 2014) | David Rosen, Wolfire Games (Overgrowth) | Movement is physics first, animation is draped on top; a handful of key poses; a "surveyor wheel" that moves the walk cycle by distance so feet never slide; spring-dampers for crouch and landing; two-bone IK. See [Procedural animation](../PROCEDURAL_ANIMATION.md). |
| *Improving ragdolls forever* | YouTube devlog | Soft joint limits that slow down near the end of their range, and a gentle pull to a neutral pose, make ragdolls look heavy and human. See [Ragdolls](../RAGDOLLS.md). |
| *Learned Motion Matching* (SIGGRAPH 2020) | Holden, Kanoun, Perepichka, Popa (Ubisoft La Forge) | Motion matching as a database search, and how a network can replace it later. See [Motion matching](../MOTION_MATCHING.md). |
| *SIMBICON: Simple Biped Locomotion Control* (SIGGRAPH 2007) | Yin, Loken, van de Panne | A four-state walker with balance feedback on the swing hip; push recovery for active ragdolls. |
| *Motion Warping* clips (SIGGRAPH 1995) | Witkin and Popović | Change one key pose (a racket at impact, a foot over a step) and the whole motion follows with a smooth falloff. |
| Souls-like devlog: active ragdoll and hit reactions | YouTube devlog (Unity) | Hit reactions by direction and guard state; stumbles as active ragdoll. |
| Godot souls-like demos: mesh slicing, procedural world and dungeon | YouTube devlogs (Godot) | A target picture: world to dungeon in one game; an inventory grid with a live 3D preview. |
| *This enemy is terrifying* (worm swarm short) | YouTube short | 500 worms as chains of points with distance constraints (Jakobsen 2001), a baked distance field for the level and a spatial grid: a cheap swarm for the horror race. |

### Procedural generation

| Video | Made by | What we took |
|---|---|---|
| *Wave Function Collapse in Bad North* (Everything Procedural 2018) | Oskar Stålberg | Tiles with sockets on each side; pick the cell with the fewest options, collapse, propagate; modular kits with slightly different corners. |
| *Dungeon Generation via Wave Function Collapse* | Brian Bucklew (Caves of Qud) | WFC on small segments stamped together, then A* from the centre to every closed area to punch doors. |
| *Why I use Wave Function Collapse to create levels* | YouTube C++ tutorial | Adjacency as bitsets for fast propagation; show the solve step by step in the editor. See [`kke/Wfc.h`](../../engine/include/kke/Wfc.h). |
| *PCG Forge for Godot* | YouTube showcase | The workflow: import an asset kit, tag pieces with connection boxes, press generate. |

### Rendering and performance

| Video | Made by | What we took |
|---|---|---|
| *Near Photorealism Driven by MSAA* (Half-Life: Alyx frame analysis) | YouTube frame analysis | Forward rendering with MSAA, geometric specular anti-aliasing, fewer textures per draw. See [Rendering principles](../RENDERING_PRINCIPLES.md). |
| *The cursed "optimization" in TES Oblivion Remake* | the same analyst | A budget to measure draws against, and a list of what not to do. |
| *Ocarina of Time style fog* | YouTube short (Spanish) | Fog as a flat 2D density field that the player pushes aside. |
| *Building an MMO for 16,000 player battles* | Massdrift devlog | The two-phase tick (apply last tick's results, then compute) for deterministic multi-threaded simulation. See [Networking](../NETWORKING.md). |

### AI and game design

| Video | Made by | What we took |
|---|---|---|
| *Authored vs Systemic: Combat AI in Uncharted 4* (GDC 2018) | Matthew Gallant, Naughty Dog | Enemy roles by distance (engagers, ambushers, defenders) and dynamic ambush points. |
| *Blending Autonomy and Control: NPCs for The Division* (GDC 2016) | Massive Entertainment | A behaviour tree in priority layers with designer overrides on top; archetypes as data. See [AI](../AI.md). |
| *Modeling AI Perception and Awareness in Splinter Cell: Blacklist* (GDC 2014) | Martin Walsh, Ubisoft Toronto | Vision with focus, peripheral and distance falloff; half-range hearing off screen; fair feedback. |
| *Blue Prince: can a random puzzle game work?* | Mark Brown, Game Maker's Toolkit | Never randomise what the player must connect with a clue. |
| *Journey into the DAG* (GDC 2016, teaser) | Weinberg, GDC 2016 Flash Forward | Puzzle dependency graphs (only the teaser; the idea is in the puzzle dependency chart papers). |
| *Boss Keys* series (24 videos: Zelda, Metroid, Castlevania, Hollow Knight, Dark Souls, Elden Ring, Banjo) | Mark Brown, Game Maker's Toolkit | Lock and key graphs, shortcuts that loop back, several routes to the next goal, points of no return; three metrics for the dependency tools: explorable area, routes to the goal, one-way places. |

## Papers

| Paper | Authors and where | Used for |
|---|---|---|
| *Marching Cubes: A High Resolution 3D Surface Construction Algorithm* | Lorensen and Cline, SIGGRAPH 1987 | Surfaces from voxels and fields |
| *Cubical Marching Squares* | Ho et al., Eurographics 2005 | Sharp-feature surface extraction |
| *Nanite: A Deep Dive* | Karis, Stubbe, Wihlidal, SIGGRAPH Advances 2021 | Cluster LOD and GPU culling ([LOD](../LOD.md)) |
| *Journey to Nanite* | Brian Karis, Epic Games (HPG 2022 talk) | The same, the road to it |
| *Nanite GPU Driven Materials* | Graham Wihlidal, Epic Games (GDC 2024) | GPU-driven material passes |
| *Primal/Dual Descent Methods for Dynamics* | Macklin et al., Computer Graphics Forum 39(8), SCA 2020 | Constraint solvers |
| *Procedural Modeling of Buildings* | Müller, Wonka, Haegler, Ulmer, Van Gool, SIGGRAPH 2006 | Shape grammars for buildings |
| *Computer-Generated Residential Building Layouts* | Merrell, Schkufza, Koltun, SIGGRAPH Asia 2010 | Floor plans from a room graph |
| *Procedural Content Generation for Games: A Survey* | Hendrikx, Meijer, Van der Velden, Iosup; ACM TOMM 2013 | The map of PCG methods |
| *GlobalMapper: Arbitrary-Shaped Urban Layout Generation* | He et al., arXiv 2307.09693 | City block layouts |
| *COHO: Context-Sensitive City-Scale Hierarchical Urban Layout Generation* | He and Aliaga, arXiv 2407.11294 | City-scale layouts |
| *GIS Based Procedural Modeling in 3D Urban Design* | Zhang et al., ISPRS Int. J. Geo-Information 11, 2022 | Cities from map data |
| *Design Manual for Bicycle Traffic* | CROW (Dutch road design guide) | Bike paths and street widths in generated towns |
| *Advanced Character Physics* | Thomas Jakobsen, GDC 2001 (Hitman: Codename 47) | Verlet points and distance constraints (cloth, ropes, the worm swarm) |
| *Collision Probability of One-to-Many Reversible Mapping for IPv6 Address Generation* | Hakiem et al., ICCCE 2012 | Kept with the project; not used yet |

More sources per subject (water, fog, PBR, animation, audio filters) are in [Research](../RESEARCH.md) and
[References](references.md). On the PC the PDFs that we may keep are listed in the showcase copy of this manual,
[Videos and proof](../proof/index.md) "Papers".
