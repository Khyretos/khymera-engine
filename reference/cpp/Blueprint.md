# khy/Blueprint.h

One building model (task 158-9, docs/EDITOR.md "One building model"): what a generator built, as a document the editor's 2D plans and its 3D view both edit. A generator writes it next to its kit placements (gen::Layout::blueprint); each placement that stands for a wall or an item carries its key (gen::Placement::blueprint). Hand edits are kept apart (Edits, one file per generator and seed: <game>/blueprints/<generator>-<seed>.json) and laid over the document again whenever the generator runs, so they survive regenerating: a wall taken out stays out, a door put in stays in.

- `enum class Side : uint8_t`: -z, +z, -x, +x from the cell
- `const char* sideName(Side side)`: "n", "s", "w", "e"
- `glm::ivec2 sideStep(Side side)`: (0,-1), (0,1), (-1,0), (1,0)
- `float sideYaw(Side side)`: the turn that makes a piece's front (+z) face into the cell: 0, 180, 90, 270
- `enum class EdgeKind : uint8_t`: What an edge between two cells is: wall, door, window or open.
- `const char* edgeKindName(EdgeKind kind)`: "wall", "door", "window", "open"
- `bool edgeKindFromName(const std::string& name, EdgeKind& out)`: those names back; false for others
- `struct Edge`: An edge between two cells on a storey, and what is on it.
- `std::string key() const`: "e:<storey>:<x>,<y>:<side>", stable for the same seed
- `struct Item`: A thing placed in a building: its id, kind, asset, storey and position.
- `std::string key() const`: The item's key.
- `struct Room`: A room: its kind, storey and the cells it covers.
- `struct Document`: A building as data: the grid, the cells' size, the storeys, the rooms, edges and items.
- `bool empty() const`: True when it holds nothing.
- `const Edge* edge(const std::string& key) const`: An edge by key, or null.
- `const Item* item(const std::string& key) const`: An item by key, or null.
- `glm::vec3 cellPos(glm::ivec2 cell, int storey = 0) const`: Where a wall on that side of the cell stands (the layout's own space, on the floor of its storey), and its turn.
- `glm::vec3 edgePos(const Edge& e) const`: the middle of the edge: half a cell from cellPos toward its side
- `std::string pieceFor(const Edge& e) const`: The piece that stands for an edge: its own, else the document's for its kind ("" nothing: an opening).
- `struct Edits`: Hand edits, laid over a document. A key in `removed` is taken out (a wall, an item); `edges` adds a wall that was not there or changes one that was (a door); `items` adds an item or moves one.
- `bool empty() const`: True when there are no edits.
- `enum class Change : uint8_t`: One change, as the editor and gen.edit make them.
- `const char* changeName(Change change)`: The change's name.
- `bool changeFromName(const std::string& name, Change& out)`: Finds a change from its name; false when unknown.
- `bool edit(const Document& doc, Edits& edits, const std::string& key, Change change, std::string* why = nullptr)`: Applies one change to the edits. `edge` is the edge the key names when it is not in the document (an added wall): e.g. from parseEdgeKey. False (and why) when the key names nothing.
- `[[nodiscard]] bool parseEdgeKey(const std::string& key, Edge& out)`: "e:0:3,4:n" -> the edge (a wall); false when it is not an edge key.
- `std::string edgeKeyAt(const Document& doc, glm::vec2 xz, int storey = 0, float reach = 0.3f)`: The wall place nearest a point on the floor (the layout's own space, x and z), as its key: the side of the cell under it, when the point lies within `reach` cells of that side; "" off the grid or in a cell's middle.
- `void edgeLine(const Document& doc, const Edge& e, glm::vec2& a, glm::vec2& b)`: Where an edge's line runs on the floor (its two ends, x and z), for the plans to draw.
- `Document apply(const Document& base, const Edits& edits)`: The document with the edits laid over it.
- `int stateOf(const Document& base, const Edits& edits, const std::string& key)`: What a key is now after the edits: 0 gone, 1 there as made, 2 there and changed or added by hand.
- `std::string toJson(const Document& doc)`: The document as JSON.
- `[[nodiscard]] bool fromJson(const std::string& text, Document& out, std::string* error = nullptr)`: Reads a document from JSON; false (with a reason) when it is wrong.
- `std::string editsToJson(const Edits& edits)`: The edits as JSON.
- `bool editsFromJson(const std::string& text, Edits& out, std::string* error = nullptr)`: Reads edits from JSON; false (with a reason) when it is wrong.
- `std::string editsFile(const std::string& generator, uint64_t seed)`: The edits file of a generator's world, relative to the game's folder: "blueprints/wfc-7.json".
