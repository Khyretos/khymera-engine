# khy/ai/NavDebris.h

NavDebris (G543): rubble that has come to rest goes into a dynamic navmesh as box obstacles, so paths run round a slab across a doorway instead of into it; when the piece moves or goes, its obstacle goes too. The navmesh is built from static bodies only, and a breakable's loose pieces are not static: without this, a buddy walked its path straight into the heap and pushed against it (G543: NPCs stuck on doors and debris). nav.debris in Lua.

- `class NavDebris`: Resting loose pieces as a dynamic navmesh's box obstacles, kept in step with the physics (G543).
- `struct Settings`: Which pieces go in and how many.
- `struct Piece`: A loose piece: any key that stays the same for it (a body id), its world bounds, and whether it is at rest. Only resting pieces go in; one already in stays while it is awake but has not moved (a bump or a neighbour waking it for a moment), so the tiles round it are not rebuilt for nothing.
- `void sync(NavMesh& nav, const std::vector<Piece>& pieces, const Settings& s)`: Makes the navmesh's debris obstacles match `pieces` (every loose piece now, in any order): the ones gone or moved come out, new resting ones that pass the size and step go in, biggest first, up to `count`. A piece the navmesh refuses (its queue is full this frame) is tried again on the next call.
- `void clear(NavMesh* nav)`: Takes every debris obstacle out (nav.debris(false), a new navmesh).
- `size_t count() const`: pieces in the navmesh now
- `size_t left() const`: Pieces that passed the size and step on the last sync but are not in (count reached or refused).
