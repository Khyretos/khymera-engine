# khy/VrmSprings.h

Swings a VRM avatar's spring bones (hair, skirts, ribbons, docs/ANIME.md) the way VRM 0.x specifies them: each joint's tail keeps its momentum (less the drag), is pulled back towards its rest direction (stiffness) and down (gravity), stays at its length, and is pushed out of the avatar's collider spheres (head, chest, arms). It works in world space, so turning or walking the figure swings the hair.

- `class VrmSprings`: Cheap: a few hundred joints a character, no allocation per step.
- `void reset(const std::vector<glm::mat4>& locals, const glm::mat4& modelToWorld)`: Puts every tail at rest for this pose: no swing.
- `void step(float dt, std::vector<glm::mat4>& locals, const glm::mat4& modelToWorld)`: Moves the tails on by dt seconds and turns the spring bones' locals in `locals` to follow them. Steps longer than 1/30 s are split.
- `size_t joints() const`: spring bones being moved
