# khy/WorldBlueprint.h

The World Blueprint view's data (task 174, docs/EDITOR.md "World Blueprint"): one generated world seen three ways at once, all from the same layout and its blueprint (khy/Blueprint.h, task 158-9): the graph: its rooms and the links between them (from the generator; khy::dep can supply its own, task 211), the grid plan: its cells, walls, doors and items, the 3D world: floors, walls, the colliders and the navmesh built from them. Pure data, no GPU and no ImGui: the editor draws it (EditorWorldBlueprintUi.cpp); tests check it.

- `struct GraphNode`: One node of the world graph: its label and kind.
- `struct GraphLink`: A link between two nodes and the key level that opens it.
- `struct Graph`: The graph of a generated world: its nodes, links and where it came from.
- `void setGraphSource(GraphSource source, const std::string& name = "")`: Sets where the graph comes from.
- `bool hasGraphSource()`: True when a graph source was set.
- `Graph graphOf(const gen::Layout& layout, const blueprint::Edits* edits = nullptr)`: The graph of a layout, with the hand edits counted per room and links a hand edit opened.
- `void layOut(Graph& graph)`: Places the nodes: depth from left to right, rooms of one depth top to bottom in grid order.
- `int nodeOfCell(const Graph& graph, glm::ivec2 cell)`: The node a cell belongs to (-1 none).
- `struct Box`: The 3D pane's boxes, in the layout's own space (metres, y up).
- `enum class Kind : uint8_t`: What the box is. The 3D pane colours doors and items apart; navInput keeps floors, walls, windows and colliders.
- `std::vector<Box> worldBoxes(const gen::Layout& layout, const blueprint::Edits* edits = nullptr)`: Floors of the open cells, the blueprint's walls and doors now (with the edits laid over), its items, the colliders.
- `void navInput(const std::vector<Box>& boxes, std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices)`: What a navmesh is built from: the floors and every box that blocks (walls, doors' frames left out, colliders).
- `std::vector<std::string> stageNames(const gen::Generator& generator)`: The generator's stage names, in order (the view's stage slider), and the stopAfter for the slider at `index`: "" for the last stage (everything).
- `std::string stopAfterFor(const gen::Generator& generator, int index)`: see stageNames
- `glm::ivec2 cellAt(const gen::Layout& layout, glm::vec2 xz)`: The cell under a point on the floor (layout space x, z); (-1,-1) off the grid.
