---
id: world/nav-links-and-own-blocks
title: Creatures over nav links, and your own node-graph blocks
area: world
kind: technique
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [navigation, nav links, visual scripting]
what: Walking stops at the nav mesh's edge, so creatures move over a link by time; games add their own graph blocks.
why: Jumps, ladders and doors need links.
how: See the body.
source: thread lesson file lessons/nav-links-and-own-blocks.md
---

## The lesson as written by its thread

### 1. Walking stops at the mesh's edge, so move over a link by time
- A navmesh path can run over an off-mesh link (a jump, a ladder, a drop). `NavMesh::findPath` marks the corner where each link starts (`Path::linkStarts`) and, since this change, its kind (`Path::linkKinds`).
- Steering plus `moveAlongSurface` can never cross a link, because it clamps to the mesh. When the agent reaches the link's start corner, stop steering and move it by time instead (`AiWorld::startCrossing` / `cross`):
  - jump: `mix(from, to, u)` plus an arc `4 * h * u * (1 - u)`;
  - ladder: straight up at the foot, then a step off (going down, step on first);
  - drop: height goes as `u * u` (it falls faster).
- A link's start may sit a little off the mesh, where walking can't reach. Count "near" as reached, then walk the last bit by time too (`Crossing::approach`). Without that the farmer started climbing a metre away from the ladder.
- Clear a reused output struct at the start of a query. `findPath` never cleared `linkStarts`, so they piled up across calls.

Tested: `kke_tests --gtest_filter='*NavLinks*'` passes 11 of 11 (built and dynamic meshes): a dog jumps the gap and back, a farmer climbs at the ladder's foot and down again, a cat's drop is one way, a creature knocked off mid-jump stays put.

### 2. "Make a block" in a node graph
- Keep the nodes of a user's own block in the same list as the rest, with an `inside` field (block id). Ids stay unique, wires stay in one list, error lines map to nodes as before. Only the editor's view filters by `inside`.
- Turning picked nodes into a block is a rewiring of the links that cross the edge:
  - a flow arrow in becomes outside -> use, and Start -> inside;
  - a flow arrow out becomes inside -> End, and use -> outside;
  - each outside value used inside becomes an input (`in1`...), each inside value used outside an output (`out1`...).
- Refuse what can't be a function: more than one way in or on, a "When" inside, only values. A refused block must change nothing.
- Compile each block to a Lua function `blockN(p, me)`. Inputs are fields of `p`, End returns a table, `me` is passed so per-thing graphs still work. Declare all `local blockA, blockB` first, so blocks can use each other, and report a block that uses itself.
- A value wired into a block is worked out when the block starts. Our first test failed on exactly that: the score read before the block's own "add points". That is the expected behaviour (Unreal's functions do the same); document it.

Tested: `kke_tests --gtest_filter='NodeBlocks*:NodeGraph*'` passes, including a made block that gives the same points and words as before, and one that hands back `10` from `5`.

### 3. gtest gotcha
Don't name a helper struct `Run` in a test file: inside `TEST()` it resolves to `testing::Test::Run()` and fails with "is private within this context". Both new test files hit it.

### 4. A door is a prop that turns about one edge, not its middle
- Mark it `fixed` so auto-break and loose-prop physics leave it alone.
- Keep the swing as plain state (`DoorSwing`: angle eases toward 0 or 90 at 200 degrees a second), and build the transform as translate-to-hinge, rotate, translate-back (`doorHingeTransform`). The hinge is the short end of the mesh's bounds.
- Push the new transform to the collider every frame it moves, or the player walks through the open door.
- Reset the door when you leave Play mode, so editing always sees it shut.

Tested: `kke_tests --gtest_filter='PlayBlocks*:NodeBlocks*'` passes, including a door that stays put, swings about its hinge edge, and opens and shuts on taps from its recipe.

From the thread lesson file lessons/nav-links-and-own-blocks.md.
