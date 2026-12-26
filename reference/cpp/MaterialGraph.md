# khy/MaterialGraph.h

Material graph (task 220b, docs/MATERIAL_GRAPH.md): a surface's look built from nodes on the editor's node graph, in the way of Substance Designer, Blender's shader nodes or Unreal's material editor, saved as data and baked to the texture maps the engine's PBR shading already reads (albedo, normal, roughness, metallic, emission).

- `const NodeLibrary& library()`: The node types a material graph uses ("mat:noise", "mat:output" ...): every one is a value node, its pins typed number (api_type::Number), colour (api_type::Vec, red green blue 0..1) or text.
- `NodeGraph newGraph(const std::string& name)`: A new graph: a noise into a colour ramp into the output's colour, the noise as height too. `name` is the graph's name.
- `struct Part`: One node of a graph written as text (Lua's matgraph.bake{...}): the caller's name for it, its type ("bricks" or "mat:bricks") and its pins' typed values.
- `[[nodiscard]] bool fromParts(const std::string& name, const std::vector<Part>& parts, const std::vector<std::string>& wires, NodeGraph& out, std::string* error = nullptr)`: A graph from parts and wires ("bricks.mask -> tone.t"), laid out left to right by how far each part is from the output, so the editor shows it tidy. False with `error` on an unknown type or pin, or a wire that doesn't fit.
- `bool isMaterialGraph(const std::string& json)`: True when a khy.graph JSON text is a material graph ("kind": "material").
- `std::string toJson(const NodeGraph& graph)`: The graph's JSON with "kind": "material" (NodeGraph::toJson plus the kind).
- `std::vector<GraphIssue> check(const NodeGraph& graph)`: What is wrong with a graph: no output or more than one, a node type it doesn't know, a link into nothing, a loop, a typed value that is not a number or a colour, an unknown op. Empty when it bakes.
- `struct Maps`: The baked maps, all `size` x `size`, tiling.
- `Maps bake(const NodeGraph& graph, int size, std::string* error = nullptr)`: Evaluates the graph for every texel. Empty maps (size 0) with `error` when check() finds an error.
- `struct Sample`: One baked value at a point (u, v in 0..1): what bake() writes at the texel there, for the editor and tests.
- `Sample sample(const NodeGraph& graph, float u, float v)`: Evaluates the output's inputs at (u, v). Zeroes when the graph doesn't check.
- `struct Files`: The files writeMaps writes, by what they are.
- `[[nodiscard]] bool writeMaps(const Maps& maps, const std::filesystem::path& folder, const std::string& name, Files* files, std::string* error)`: Writes the maps of `name` into `folder` (made when missing): five PNGs, <name>.mtl and preview.obj. False with `error` when a file can't be written.
