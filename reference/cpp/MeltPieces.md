# khy/MeltPieces.h

MeltPieces: what breaks off a melting block falls as a real body.

- `class MeltPieces`: What breaks off a melting block, and falls as a real body.
- `struct Options`: How readily pieces break, and the smallest that may.
- `struct Stats`: Counts of pieces, detached, crumbled and torn.
- `void step(float dt, ParticleFluid* fluid)`: After block.step(), before world.step(): takes what broke off, melts the pieces (into `fluid`; null: only what the block does), tears pieces melted in two, rebuilds bodies that changed.
- `void contacts(const std::vector<RigidWorld::Contact>& contacts)`: After world.step(), with its contacts: hard landings break pieces up.
- `void clear()`: Removes every piece and the block's collider (after a reset).
- `size_t count() const`: How many pieces there are.
- `MeltVolume& piece(size_t i)`: A piece's volume.
- `const MeltVolume& piece(size_t i) const`: A piece's volume (read only).
- `glm::mat4 transform(size_t i) const`: A piece's place in the world.
- `RigidWorld::BodyId body(size_t i) const`: A piece's physics body.
- `float solidAmount() const`: all pieces, voxels' worth
- `float signedDistance(const glm::vec3& p, glm::vec3& normal) const`: The block and every piece: for the fluid's collider.
- `const Stats& stats() const`: counts and the last step's time
