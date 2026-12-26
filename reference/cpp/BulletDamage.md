# khy/BulletDamage.h

What a bullet (or a hammer blow, or a fragment) does to a rigid breakable, shared by every game and demo (Kees 2026-11-15: "we had the whole destruction demo built out and none of it is reflected here ... improvements for all, not just one demo"). Grew up in the destruction demo (task 132); now the showcase's guns, the destruction demo's guns and any game's use the same rules:

- `float pieceToughness(const std::string& material)`: J per m^3 a piece of `material` takes before it crumbles (0: never: steel, iron, the ground). Brick 5.5e5, concrete/asphalt 8e5, stone 9e5, wood 3e5, glass 1.5e5, ice 1.2e5, gravel 3e5.
- `bool breakablePieceAt(const RigidBreakables& rb, RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk)`: The piece of a breakable that `body` is, nearest `point`: false for a body no breakable owns (the ground, a plate, a crate).
- `class PieceWear`: Wear on pieces: each hit adds its energy to the piece it landed on; past the piece's toughness x its volume (x scale) it crumbles into pieces a third its size, cut from its own shape and thrown off the face it was hit on (ScriptBreakables::crumble); too small to cut again, it goes to dust. What is left over wears the pieces round it (a .50, a hammer driven on through).
- `std::string materialOf(uint32_t object, uint32_t chunk) const`: The material of a piece.
- `struct Broke`: A piece that broke and where.
- `void add(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal, std::vector<Broke>* broke = nullptr)`: `energy` J into piece `chunk` of `object`, hit at `point` going `dir` on a face facing `normal`. Appends every piece that broke to `broke`.
- `uint32_t crumble(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push)`: Crumbles a piece now (a grenade's or a charge's blast): pieces a third its size thrown `push`. The new object's id, 0 if it can't.
- `float worn(uint32_t object, uint32_t chunk) const`: J taken so far by a piece that hasn't broken (0 if none)
- `void clear()`: forgets all wear
- `struct BulletHit`: What one bullet did to a breakable.
- `struct BulletDamage`: Tuning shared by every gun (the destruction demo's values, task 132).
- `BulletHit bulletIntoBreakable(ScriptBreakables& breakables, PieceWear& wear, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal, float mass, float speed, const BulletDamage& tu`: A bullet of `mass` kg at `speed` m/s landing at `point` on `body`, going `dir` (unit), on a face facing `normal`: the joints round the spot take its momentum and the piece wears its energy (0.5 m v^2). Nothing happens for a body no breakable owns (piece false). `strike` false: the joints are left alone (the caller strikes later, after the physics step, as the destruction demo does for bullets in flight).
