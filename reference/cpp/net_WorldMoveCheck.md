# khy/net/WorldMoveCheck.h

The host's second look at a client's move, after the speed limits (NetServer::checkMove, docs/NETWORKING.md "Movement checks"): with the level in its own physics world, it refuses a move that

- `struct MoveCheckSettings`: What it can't see: moves inside those rules (a player running a little fast stays within MovementLimits' slack). Server-side input replay is what closes that (issue #28); this catches the blatant cheats, and the bugs that look like them, without the client's controller on the host.
- `class WorldMoveCheck`: Checks a client's move against the world: walls, flying and so on.
- `enum class Verdict : uint8_t`: What it found: fine, through a wall, flying and so on.
- `Verdict check(uint8_t player, const NetPlayerState& from, const NetPlayerState& to, double dt)`: One accepted-by-speed move of `player`, `dt` seconds long.
- `void forget(uint8_t player)`: The player left, teleported or was corrected: start its air time over.
- `bool pathClear(const glm::vec3& fromFeet, const glm::vec3& toFeet) const`: The pieces, public for tests and debug views.
- `bool supported(const glm::vec3& feet) const`: Ground under the feet, or a wall or ledge beside the body to hold.
