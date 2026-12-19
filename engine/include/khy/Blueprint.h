#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace khy::blueprint {

// One building model (task 158-9, docs/EDITOR.md "One building model"): what a generator built, as a
// document the editor's 2D plans and its 3D view both edit. A generator writes it next to its kit
// placements (gen::Layout::blueprint); each placement that stands for a wall or an item carries its
// key (gen::Placement::blueprint). Hand edits are kept apart (Edits, one file per generator and seed:
// <game>/blueprints/<generator>-<seed>.json) and laid over the document again whenever the generator
// runs, so they survive regenerating: a wall taken out stays out, a door put in stays in.
//
// The grid is the generator's (Layout::cellPos: centred on the origin, rows along +z). A wall stands on
// one side of a cell and faces into it, as a dungeon wall faces into the open cell beside the rock.
// Pure data: no GPU, no scene.

enum class Side : uint8_t { North, South, West, East }; // -z, +z, -x, +x from the cell
const char* sideName(Side side);                         // "n", "s", "w", "e"
glm::ivec2 sideStep(Side side);                          // (0,-1), (0,1), (-1,0), (1,0)
float sideYaw(Side side);                                // the turn that makes a piece's front (+z) face into the cell: 0, 180, 90, 270

// What an edge between two cells is: wall, door, window or open.
enum class EdgeKind : uint8_t { Wall, Door, Window, Open };
const char* edgeKindName(EdgeKind kind); // "wall", "door", "window", "open"
bool edgeKindFromName(const std::string& name, EdgeKind& out); // those names back; false for others

// An edge between two cells on a storey, and what is on it.
struct Edge {
    int storey = 0;
    glm::ivec2 cell{ 0 };
    Side side = Side::North;
    EdgeKind kind = EdgeKind::Wall;
    std::string piece; // the kit piece that stands there ("" the document's own for its kind)
    std::string key() const; // "e:<storey>:<x>,<y>:<side>", stable for the same seed
};

// A thing placed in a building: its id, kind, asset, storey and position.
struct Item {
    std::string id;   // unique in the document ("torch@3,4", "chest@10,2")
    std::string kind; // "torch", "chest", "bed" ...
    std::string asset;
    int storey = 0;
    glm::vec3 pos{ 0.0f }; // metres, the layout's own space (as gen::Placement::pos)
    float yaw = 0.0f;
    // The item's key.
    std::string key() const { return "i:" + id; }
};

// A room: its kind, storey and the cells it covers.
struct Room {
    std::string kind; // "room", "corridor", "boss", "kitchen" ...
    int storey = 0;
    std::vector<glm::ivec2> cells;
};

// A building as data: the grid, the cells' size, the storeys, the rooms, edges and items.
struct Document {
    std::string generator;
    uint64_t seed = 0;
    int width = 0, height = 0; // the grid, in cells
    float cell = 1.0f;         // metres a cell
    float storeyHeight = 3.0f;
    std::string pack;          // where its pieces come from ("" any pack)
    std::string wallPiece, doorPiece, windowPiece; // what a wall, a door or a window added by hand stands as ("" none: nothing is placed)
    std::vector<Room> rooms;
    std::vector<Edge> edges;
    std::vector<Item> items;

    // True when it holds nothing.
    bool empty() const { return edges.empty() && items.empty() && rooms.empty(); }
    // An edge by key, or null.
    const Edge* edge(const std::string& key) const;
    // An item by key, or null.
    const Item* item(const std::string& key) const;
    // Where a wall on that side of the cell stands (the layout's own space, on the floor of its storey), and its turn.
    glm::vec3 cellPos(glm::ivec2 cell, int storey = 0) const;
    glm::vec3 edgePos(const Edge& e) const; // the middle of the edge: half a cell from cellPos toward its side
    // The piece that stands for an edge: its own, else the document's for its kind ("" nothing: an opening).
    std::string pieceFor(const Edge& e) const;
};

// Hand edits, laid over a document. A key in `removed` is taken out (a wall, an item); `edges` adds a wall
// that was not there or changes one that was (a door); `items` adds an item or moves one.
struct Edits {
    std::set<std::string> removed;
    std::map<std::string, Edge> edges;
    std::map<std::string, Item> items;
    // True when there are no edits.
    bool empty() const { return removed.empty() && edges.empty() && items.empty(); }
};

// One change, as the editor and gen.edit make them.
enum class Change : uint8_t {
    Remove,  // take the wall or item out
    Restore, // drop every hand edit of that key: back to what the generator made
    Wall,    // a wall there (added, or a door made a wall again)
    Door,
    Window,
    Open, // an opening, no piece
};
// The change's name.
const char* changeName(Change change);
// Finds a change from its name; false when unknown.
bool changeFromName(const std::string& name, Change& out);
// Applies one change to the edits. `edge` is the edge the key names when it is not in the document (an added
// wall): e.g. from parseEdgeKey. False (and why) when the key names nothing.
bool edit(const Document& doc, Edits& edits, const std::string& key, Change change, std::string* why = nullptr);
// "e:0:3,4:n" -> the edge (a wall); false when it is not an edge key.
[[nodiscard]] bool parseEdgeKey(const std::string& key, Edge& out);

// The wall place nearest a point on the floor (the layout's own space, x and z), as its key: the side of the
// cell under it, when the point lies within `reach` cells of that side; "" off the grid or in a cell's middle.
std::string edgeKeyAt(const Document& doc, glm::vec2 xz, int storey = 0, float reach = 0.3f);
// Where an edge's line runs on the floor (its two ends, x and z), for the plans to draw.
void edgeLine(const Document& doc, const Edge& e, glm::vec2& a, glm::vec2& b);

// The document with the edits laid over it.
Document apply(const Document& base, const Edits& edits);
// What a key is now after the edits: 0 gone, 1 there as made, 2 there and changed or added by hand.
int stateOf(const Document& base, const Edits& edits, const std::string& key);

// The document as JSON.
std::string toJson(const Document& doc);
// Reads a document from JSON; false (with a reason) when it is wrong.
[[nodiscard]] bool fromJson(const std::string& text, Document& out, std::string* error = nullptr);
// The edits as JSON.
std::string editsToJson(const Edits& edits);
// Reads edits from JSON; false (with a reason) when it is wrong.
bool editsFromJson(const std::string& text, Edits& out, std::string* error = nullptr);
// The edits file of a generator's world, relative to the game's folder: "blueprints/wfc-7.json".
std::string editsFile(const std::string& generator, uint64_t seed);

} // namespace khy::blueprint
