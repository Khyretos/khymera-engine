# khy/StressSolver.h

StressSolver: how weight flows through a bonded structure to its anchors, and which bonds carry more than they can (structural collapse).

- `struct StressLimits`: What a bond can carry before it gives, in pascals (N per m^2 of the area it joins). Real stone takes ~20 MPa pressed but ~1 MPa pulled, which is why stone buildings fail by bending and pulling, not by being crushed.
- `class StressSolver`: khy::StressSolver s; s.nodes = { { {0, 0.5f, 0}, 100.0f, 0.5f, true }, { {0, 1.5f, 0}, 100.0f, 0.5f, false } }; s.bonds = { { 0, 1, {0, 1, 0}, {0, 1, 0}, 0.25f } }; s.prepare(); if (s.solve(64).converged) for (uint32_t b : s.overloaded(8)) { /* break bond b */ }
- `struct Node`: 
- `struct Bond`: A bond between two parts: where and how strong.
- `struct Result`: The result of a solve: the iterations and what is left over.
- `struct Load`: What a bond carries, from its force and torque.
- `void prepare()`: After nodes or bonds changed (added, moved, broken, re-massed): works out each bond's blocks. Keeps the bonds' force and torque.
- `Result solve(int maxIterations, float tolerance = 2e-3f)`: Up to maxIterations of conjugate gradients from the bonds' current forces; converged once no supported node moves faster than tolerance x g at any bond. Called again without a prepare() in between (a budget per frame), it carries on where it stopped.
- `void resetForces()`: Forgets every force (a fresh solve from nothing).
- `void loadsChanged()`: The loads changed: the next solve() starts again from the moves (or forces) it has got to, with the new loads.
- `Load load(uint32_t bond) const`: The load on a bond.
- `std::vector<uint32_t> overloaded(size_t max, float within = 0.9f) const`: Unbroken bonds whose load ratio is over 1, worst first, at most `max` of them and only those within `within` of the worst (0.9: the bonds that give first; the next solve finds who takes their load).
- `std::vector<uint8_t> supported() const`: Which nodes can reach an anchor through unbroken bonds.
