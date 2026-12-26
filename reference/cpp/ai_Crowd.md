# khy/ai/Crowd.h

Credit: DetourCrowd from Recast & Detour (Mikko Mononen, https://github.com/recastnavigation/recastnavigation, zlib), used as a library (docs/DEPENDENCIES.md): the crowd simulation Unity's and Unreal's are built on. Nothing copied into the engine; we wrap it (agents, targets, navmesh rebuilds). Crowds (ENG-F73, docs/AI.md "Crowds"): hundreds of agents walking a navmesh together, steering around each other and around the walls, with DetourCrowd (recastnavigation, zlib: the crowd simulation Unity's and Unreal's are built on). Each agent has a target or a velocity; update() moves them all a step. Cheap enough for a stadium: a few hundred agents cost well under a millisecond (benchmarked in tests/test_crowd.cpp).

- `struct CrowdAgentParams`: The crowd keeps a pointer to the navmesh: rebuild the crowd when the mesh is rebuilt (obstacles on a dynamic mesh are fine).
- `class Crowd`: Hundreds of agents walking a navmesh together, steering around each other.
- `bool valid() const`: True when it is set up.
- `AgentId add(const glm::vec3& position, const CrowdAgentParams& params = {})`: Places an agent on the mesh nearest `position`; 0 when it's off the mesh or the crowd is full. Ids of removed agents are used again.
- `void remove(AgentId id)`: takes the agent out (its id may be given out again)
- `void setParams(AgentId id, const CrowdAgentParams& params)`: new speed, radius and the rest for one agent
- `bool moveTo(AgentId id, const glm::vec3& target)`: Walk to `target` (snapped to the mesh; false when it's off it).
- `bool setVelocity(AgentId id, const glm::vec3& velocity)`: Walk with this velocity instead (a player-steered or flocking agent).
- `bool stop(AgentId id)`: forgets its target (Detour resetMoveTarget); false for an unknown id
- `void update(float dt)`: Moves the crowd forward by dt seconds.
- `void setAreaCost(uint8_t area, float cost)`: Area costs, as NavMesh::setAreaCost (the crowd starts with the mesh's).
- `bool alive(AgentId id) const`: True when the agent exists.
- `glm::vec3 position(AgentId id) const`: Where an agent is.
- `glm::vec3 velocity(AgentId id) const`: How fast an agent moves.
- `bool arrived(AgentId id, float radius = 0.5f) const`: Close enough to its target to stop (within `radius` metres).
- `size_t count() const`: 
- `std::vector<AgentId> agents() const`: the ids of every agent in the crowd
- `int capacity() const`: the most agents it can hold
