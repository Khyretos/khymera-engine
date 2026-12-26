# khy/WalkReach.h

Learned from: shortest walks on the grid, Dijkstra 1959 ("A note on two problems in connexion with graphs"); solids grown by the walker's radius as Recast cuts a navmesh (Mononen 2009, recastnavigation, zlib; idea only, written anew). WalkReach: can a person walk from the way in to every room and to every piece they would use? (Kees 2026-12-06: "you should be able to get to all the places walking ... drawing a line with the width of the character ... if you put a bed, I should be able to get to the bed and lie on the bed ... If there is a night table next to the bed, it should not interrupt me ... there should be navigation from the entrance of whatever building space you make to each and every room".) Shared by every game that makes or dresses rooms: the crowd demo's city, Kreative Destruction's house, a dungeon's rooms. Pure CPU, no world, no window.

- `struct Solid`: Something on the floor plan a person can't walk through, seen from above at body height: a wall (its doorways left out as gaps), a piece of furniture (its turned box). Rugs and things under knee height that you step over are left out.
- `struct Plan`: The floor and what stands on it.
- `struct Target`: A place the walker must be able to reach: their centre has to be able to stand somewhere in `area`.
- `enum class Side : uint8_t`: Which sides of a piece it is used from.
- `Target roomTarget(const std::string& id, const Rect& floor)`: The target of a room: the walker can enter it (stand anywhere on its floor away from its walls).
- `Target useSpot(const std::string& id, const std::string& kind, const Rect& box, Side side, glm::vec2 front = { 0.0f, 1.0f }, float depth = 0.6f)`: The target of a piece: a strip `depth` m wide along the side(s) it is used from, just outside its box. `front` is the way it faces (a unit vector on the floor, x and z); it is used for Side::Front only.
- `struct TargetResult`: One target's answer.
- `enum class Cell : uint8_t`: What a square of the grid is (Result::cells).
- `struct Result`: Every target's answer, and the grid for a picture.
- `bool ok() const`: Every target reached (or its group covered).
- `Result check(const Plan& plan, const std::vector<Target>& targets)`: The flood fill and every target, as above.
- `std::vector<uint8_t> picture(const Result& result, const Plan& plan, const std::vector<Target>& targets, int scale, int* width, int* height)`: A top-down picture of the result: RGB, `scale` pixels a square, row 0 at the plan's +z edge (north up as a plan is drawn). Solid dark grey, too close mid grey, free but not reached red, reached pale green; each reached target's walk a blue line, its area outlined green, an unreached target's area filled orange; entrances white.
- `void bindLua(ScriptVM& vm)`: rooms.walk{min, max, cell, radius, entrances = {Vec...}, solids = {{id, min, max, fixed}...}, targets = {{id, kind, min, max, group}...}, } -> {ok, unreached, share, targets = {{id, kind, reached, covered, walk, pos, blockedBy}...}} rooms.useSpot{id, kind, min, max, side = "front"|"long"|"any", front = Vec, depth} -> {id, kind, min, max, piece = {min, max}} (a target) (Vecs: x and z used.) Called from ScriptGen::bind next to rooms.fit.
