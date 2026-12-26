# khy/Buoyancy.h

Archimedes for a box in any physics engine (khy_demo's pool floats Jolt crates with it): the box is sampled by n x n x n points, each carrying its share of the volume. A point below the water surface is pushed up by the water it displaces and slowed by drag relative to the water; the pushes act at the points, so a tilted box rights itself. The caller applies the result as impulses (RigidWorld::addImpulse) every fixed step. Same idea as khy::FloatingBodies (which integrates its own bodies); this one only computes. tests/test_buoyancy.cpp.

- `struct BuoyancyBox`: Archimedes for a box in any physics engine (khy_demo's pool floats Jolt crates with it): the box is sampled by n x n x n points, each carrying its share of the volume. A point below the water surface is pushed up by the water it displaces and slowed by drag relative to the water; the pushes act at the points, so a tilted box rights itself. The caller applies the result as impulses (RigidWorld::addImpulse) every fixed step. Same idea as khy::FloatingBodies (which integrates its own bodies); this one only computes. tests/test_buoyancy.cpp.
- `struct BuoyancySettings`: The settings: the water's density and level.
- `struct BuoyancyPoint`: A point where the water pushes.
- `float boxBuoyancy(const BuoyancyBox& box, const BuoyancySettings& settings, const WaterSurface& water, std::vector<BuoyancyPoint>& out)`: Forces at the submerged sample points (appended to `out`, which is cleared first). Returns the fraction of the box under water (0..1).
