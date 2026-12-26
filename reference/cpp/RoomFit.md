# khy/RoomFit.h

RoomFit: furniture and other pieces fitted into rooms by their boxes (Kees 2026-12-01: "everything is boxed out already ... if it doesn't fit, you don't put it. But of course, you also need to define your own walls"). Shared by every game: a house's rooms, a shop's floor, a dungeon room's props. Pure CPU, no world, no window.

- `struct Rect`: A rectangle on the floor plan: x and z, metres.
- `glm::vec2 size() const`: Its width (x) and depth (z).
- `bool holds(glm::vec2 p) const`: True when the point (x, z) is inside it, edges included.
- `struct Room`: A room: the floor between its wall faces, and the areas to keep clear.
- `struct Item`: A piece to place: its box from above, where it should stand and how it may be turned.
- `struct Settings`: How tightly pieces are packed (metres).
- `struct Placed`: Where a piece ended up: the room, its centre and its quarter turns.
- `struct Rejected`: A piece that could not be placed, and why.
- `struct Result`: Everything placed, and everything rejected.
- `Result fit(const std::vector<Room>& rooms, const std::vector<Item>& items, const Settings& settings = {})`: Fits each item into a room by its box: never through a wall, never over a keep-clear area or another piece.
- `void bindLua(ScriptVM& vm)`: rooms.fit{rooms = {{id, min, max, keepClear = {{min, max}...}}...}, items = {{id, size, at, room, turns}...}, gap, tight, clearance, step} -> {placed = {{id, room, pos, quarter, yaw}...}, rejected = {{id, why}...}} (yaw = 90 x quarter degrees, as breakable.box{yaw} and physics.box take it) (Vecs: x and z used; pos keeps the item's `at` height). Called from ScriptGen::bind.
