# khy/EditorGraph.h

The editor's node graph view (phase 3, docs/EDITOR.md "The node graph view"): where graphs come from, how a node is laid out, what the mouse is on and how the canvas pans and zooms. Plain logic, no ImGui, unit-tested (tests/test_editor_graph.cpp); EditorGraphUi.cpp draws with it.

- `struct GraphSource`: One graph the view can open: a level's, a thing's, a palette block's recipe, a graph file of its own, or a built-in example.
- `class GraphHomes`: Which graph an undo step belongs to, and where that graph is saved now. A step used to keep the file it was made with: undone after the first save it forgot the file, and the next save wrote a second one; and a script graph's step shown over a material graph was saved as a material (R38).
- `int add(const GraphSource& source, bool material)`: A graph that is opened or made: its id, for as long as the editor runs.
- `void saved(int id, const std::string& file)`: It was saved to `file`, its own from now on.
- `bool same(int a, int b) const`: Whether two ids are the same graph: the same one, or the same graph of the same file opened again.
- `const GraphSource& source(int id) const`: Where it is now (its name, file and kind of block; the graph itself is left empty).
- `bool material(int id) const`: A material graph (saved baked) or a script's.
- `NodeLibrary graphLibrary(const std::vector<ApiFunction>& running, const std::vector<ApiEvent>& runningEvents)`: The node library the view offers: everything the running game's Lua documents, plus the play-to-make, AI, rules and orders bindings (so a sandbox recipe opened in another game still knows its nodes).
- `std::vector<GraphSource> graphsInFile(const std::filesystem::path& path, std::string* error = nullptr)`: Every graph in a file: a `*.graph.json` (one khy.graph), a `*.scene.json` / `.yml` (the level's graph, each recipe, each thing's graph) or a palette block file (its recipe). Empty, with why in `error`, when it has none or doesn't read.
- `bool mayHoldGraphs(const std::filesystem::path& path)`: Whether a file name looks like one graphsInFile reads.
- `std::vector<GraphSource> exampleGraphs()`: The built-in recipes of the play-to-make palette (Bat, Door, ...), to look at and learn from.
- `struct GraphCanvas`: Canvas units are UI points at zoom 1. `origin` is the view's top-left corner on screen.
- `glm::vec2 toScreen(const glm::vec2& canvas, const glm::vec2& origin) const`: Converts a canvas point to the screen.
- `glm::vec2 toCanvas(const glm::vec2& screen, const glm::vec2& origin) const`: Converts a screen point to the canvas.
- `void zoomAround(float notches, const glm::vec2& screen, const glm::vec2& origin)`: Wheel notches (+ in), keeping the canvas point under `screen` where it is.
- `void fit(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& size)`: Shows the box lo..hi whole in a view of `size`, with a margin, at most at zoom 1.
- `struct PinLayout`: Where a pin of a node is and what it is.
- `struct NodeLayout`: Where a node is and how big.
- `glm::vec2 centre() const`: The centre of the node.
- `NodeLayout layoutNode(const NodeGraph& graph, const NodeLibrary& library, const GraphNode& node, const std::function<float(const std::string&)>& textWidth, float line)`: Where a node's title and pins go. `textWidth` measures a line at zoom 1; `line` is a text line's height. A node the library doesn't know still gets a box (and the pins its links use), so nothing vanishes.
- `struct GraphHit`: What the mouse is on, topmost first: a pin, else a node's body, else a wire, else nothing.
- `enum class What`: What kind of thing it is (None: empty canvas).
- `GraphHit hitTest(const std::vector<NodeLayout>& layouts, const NodeGraph& graph, const glm::vec2& canvas, float pinRadius)`: Finds what is under a point: a pin, a node or nothing.
- `glm::vec2 wirePoint(const glm::vec2& a, const glm::vec2& b, float t)`: A wire's curve from an output at `a` to an input at `b` (canvas): it leaves to the right and comes in from the left, like Blueprints.
- `float wireDistance(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)`: nearest distance, sampled
- `const PinLayout* findPin(const NodeLayout& layout, const std::string& name, bool input)`: The laid-out pin of that name on a node (an input or an output), or null.
- `bool graphBounds(const std::vector<NodeLayout>& layouts, glm::vec2& lo, glm::vec2& hi)`: The box around every node (canvas), for "show all". False when there are none.
- `glm::vec2 freeSpot(const std::vector<NodeLayout>& layouts, const glm::vec2& want, const glm::vec2& size)`: Where a new node goes so it doesn't land on another: `want`, moved down in steps until clear.
- `std::vector<const NodeDef*> searchNodes(const NodeLibrary& library, const std::vector<NodeDef>& extra, const std::string& query, size_t limit = 40)`: Nodes of the library that match what was typed, best first (title, category, function).
