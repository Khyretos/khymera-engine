# khy/WaterBodyLink.h

Floats a RigidWorld's bodies in a khy::MpmWater: every step, the bodies in the tank go to the water as boxes (spheres, capsules and hulls as their bounds), and what the water did to them goes back as velocity changes. Their own physics keeps gravity, contacts and the rest.

- `class WaterBodyLink`: Static bodies are left out unless includeStatic (the tank's own walls already hold the water); kinematic ones push the water but take nothing back. Triangle-mesh bodies are left out (RigidWorld::bodiesInBox).
- `void pull(const RigidWorld& world, MpmWater& water)`: Takes the bodies in the tank from the rigid world into the water.
- `void push(RigidWorld& world, const MpmWater& water) const`: Puts the water's push back on the rigid bodies.
