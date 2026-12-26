# khy/net/ScriptSpawns.h

What sv_ scripts spawn, as NetModule spawn descriptions (docs/SCRIPTING.md "Multiplayer"): ScriptModule's host side encodes, its client side decodes and builds. Pure serialization (no Lua, no physics), so tests/test_net.cpp round-trips and fuzzes it.

- `struct BodySpawn`: A body a script spawns (physics.box, sphere, capsule, wedge, hull): its look and its shape.
- `enum Look : uint8_t`: How it's drawn; it collides the same whatever it looks like.
- `enum class Shape : uint8_t`: Its shape (task G42). A wedge is a Hull with six corners (khy/ScriptBodySpawn.h wedgePoints).
- `struct BreakableBoxSpawn`: A box that breaks, from a server script.
- `struct RigidBoxSpawn`: breakable.box in a game without FEMFX (khy::ScriptBreakables): cut the same way from the same size, pattern, piece size and seed, so the host's broken bonds are the same pieces on the client.
- `struct BallSpawn`: A ball a server script spawns.
- `std::vector<uint8_t> encode(const BodySpawn& b)`: Turns a BodySpawn into bytes.
- `std::vector<uint8_t> encode(const BreakableBoxSpawn& b)`: Turns a BreakableBoxSpawn into bytes.
- `std::vector<uint8_t> encode(const BallSpawn& b)`: Turns a BallSpawn into bytes.
- `std::vector<uint8_t> encode(const RigidBoxSpawn& b)`: Turns a RigidBoxSpawn into bytes.
- `[[nodiscard]] std::optional<BodySpawn> decodeBody(const std::vector<uint8_t>& data)`: nullopt: malformed, out of range or not finite (it came off the network).
- `[[nodiscard]] std::optional<BreakableBoxSpawn> decodeBreakableBox(const std::vector<uint8_t>& data)`: same checks
- `[[nodiscard]] std::optional<BallSpawn> decodeBall(const std::vector<uint8_t>& data)`: same checks
- `[[nodiscard]] std::optional<RigidBoxSpawn> decodeRigidBox(const std::vector<uint8_t>& data)`: same checks
