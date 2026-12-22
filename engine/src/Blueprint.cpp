// One building model (task 158-9): khy/Blueprint.h.
#include "khy/Blueprint.h"
#include "khy/DataFile.h"
#include "khy/Parse.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <exception>
#include <utility>

namespace khy::blueprint {

namespace {
constexpr const char* kSideNames[] = { "n", "s", "w", "e" };
constexpr const char* kKindNames[] = { "wall", "door", "window", "open" };
constexpr const char* kChangeNames[] = { "remove", "restore", "wall", "door", "window", "open" };

float tidy(float v) { return std::round(v * 10000.0f) / 10000.0f; }

nlohmann::ordered_json edgeJson(const Edge& e) {
    nlohmann::ordered_json j;
    j["storey"] = e.storey;
    j["cell"] = { e.cell.x, e.cell.y };
    j["side"] = sideName(e.side);
    j["kind"] = edgeKindName(e.kind);
    if (!e.piece.empty()) j["piece"] = e.piece;
    return j;
}

nlohmann::ordered_json itemJson(const Item& i) {
    nlohmann::ordered_json j;
    j["id"] = i.id;
    j["kind"] = i.kind;
    j["asset"] = i.asset;
    j["storey"] = i.storey;
    j["pos"] = { tidy(i.pos.x), tidy(i.pos.y), tidy(i.pos.z) };
    j["yaw"] = tidy(i.yaw);
    return j;
}

bool sideFromName(const std::string& s, Side& out) {
    for (int i = 0; i < 4; ++i)
        if (s == kSideNames[i]) {
            out = static_cast<Side>(i);
            return true;
        }
    return false;
}

bool edgeFrom(const nlohmann::json& j, Edge& e, std::string* error) {
    if (!j.is_object() || !j.contains("cell") || !j["cell"].is_array() || j["cell"].size() != 2) {
        if (error) *error = "an edge needs \"cell\": [x, y]";
        return false;
    }
    e.storey = j.value("storey", 0);
    e.cell = { j["cell"][0].get<int>(), j["cell"][1].get<int>() };
    if (!sideFromName(j.value("side", std::string("n")), e.side)) {
        if (error) *error = "an edge's side is n, s, w or e";
        return false;
    }
    if (!edgeKindFromName(j.value("kind", std::string("wall")), e.kind)) {
        if (error) *error = "an edge's kind is wall, door, window or open";
        return false;
    }
    e.piece = j.value("piece", std::string());
    return true;
}

bool itemFrom(const nlohmann::json& j, Item& i, std::string* error) {
    if (!j.is_object() || j.value("id", std::string()).empty()) {
        if (error) *error = "an item needs an \"id\"";
        return false;
    }
    i.id = j.value("id", std::string());
    i.kind = j.value("kind", std::string());
    i.asset = j.value("asset", std::string());
    i.storey = j.value("storey", 0);
    if (j.contains("pos") && j["pos"].is_array() && j["pos"].size() == 3) i.pos = { j["pos"][0].get<float>(), j["pos"][1].get<float>(), j["pos"][2].get<float>() };
    i.yaw = j.value("yaw", 0.0f);
    return true;
}
} // namespace

const char* sideName(Side side) { return kSideNames[static_cast<int>(side) & 3]; }

glm::ivec2 sideStep(Side side) {
    switch (side) {
    case Side::North: return { 0, -1 };
    case Side::South: return { 0, 1 };
    case Side::West: return { -1, 0 };
    case Side::East: return { 1, 0 };
    }
    return { 0, 0 };
}

float sideYaw(Side side) {
    switch (side) {
    case Side::North: return 0.0f;
    case Side::South: return 180.0f;
    case Side::West: return 90.0f;
    case Side::East: return 270.0f;
    }
    return 0.0f;
}

const char* edgeKindName(EdgeKind kind) { return kKindNames[static_cast<int>(kind) & 3]; }

bool edgeKindFromName(const std::string& name, EdgeKind& out) {
    for (int i = 0; i < 4; ++i)
        if (name == kKindNames[i]) {
            out = static_cast<EdgeKind>(i);
            return true;
        }
    return false;
}

std::string Edge::key() const {
    char b[64];
    std::snprintf(b, sizeof b, "e:%d:%d,%d:%s", storey, cell.x, cell.y, sideName(side));
    return b;
}

const Edge* Document::edge(const std::string& key) const {
    for (const Edge& e : edges)
        if (e.key() == key) return &e;
    return nullptr;
}

const Item* Document::item(const std::string& key) const {
    for (const Item& i : items)
        if (i.key() == key) return &i;
    return nullptr;
}

glm::vec3 Document::cellPos(glm::ivec2 c, int storey) const {
    return { (static_cast<float>(c.x) - static_cast<float>(width - 1) * 0.5f) * cell, static_cast<float>(storey) * storeyHeight,
             (static_cast<float>(c.y) - static_cast<float>(height - 1) * 0.5f) * cell };
}

glm::vec3 Document::edgePos(const Edge& e) const {
    const glm::ivec2 s = sideStep(e.side);
    return cellPos(e.cell, e.storey) + glm::vec3(static_cast<float>(s.x), 0.0f, static_cast<float>(s.y)) * (cell * 0.5f);
}

std::string Document::pieceFor(const Edge& e) const {
    switch (e.kind) {
    case EdgeKind::Wall: return e.piece.empty() ? wallPiece : e.piece;
    case EdgeKind::Door: return doorPiece;
    case EdgeKind::Window: return windowPiece;
    case EdgeKind::Open: return {};
    }
    return {};
}

std::string edgeKeyAt(const Document& doc, glm::vec2 xz, int storey, float reach) {
    if (doc.width <= 0 || doc.height <= 0 || doc.cell <= 0.0f) return {};
    // In cells, from the grid's corner: cell (x, y) spans [x, x+1) x [y, y+1).
    const float u = xz.x / doc.cell + static_cast<float>(doc.width) * 0.5f, v = xz.y / doc.cell + static_cast<float>(doc.height) * 0.5f;
    const int cx = static_cast<int>(std::floor(u)), cy = static_cast<int>(std::floor(v));
    if (cx < 0 || cy < 0 || cx >= doc.width || cy >= doc.height) return {};
    const float fx = u - static_cast<float>(cx), fy = v - static_cast<float>(cy);
    const float d[4] = { fy, 1.0f - fy, fx, 1.0f - fx }; // to the north, south, west, east side
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (d[i] < d[best]) best = i;
    if (d[best] > reach) return {};
    Edge e;
    e.storey = storey;
    e.cell = { cx, cy };
    e.side = static_cast<Side>(best);
    // A wall the generator made on the far cell's side of the same line counts too: prefer whichever is in the document.
    const glm::ivec2 step = sideStep(e.side);
    const glm::ivec2 other = e.cell + step;
    if (!doc.edge(e.key()) && other.x >= 0 && other.y >= 0 && other.x < doc.width && other.y < doc.height) {
        Edge o = e;
        o.cell = other;
        o.side = e.side == Side::North ? Side::South : e.side == Side::South ? Side::North : e.side == Side::West ? Side::East : Side::West;
        if (doc.edge(o.key())) return o.key();
    }
    return e.key();
}

void edgeLine(const Document& doc, const Edge& e, glm::vec2& a, glm::vec2& b) {
    const glm::vec3 c = doc.edgePos(e);
    const glm::ivec2 s = sideStep(e.side);
    const glm::vec2 along = s.x != 0 ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f);
    a = glm::vec2(c.x, c.z) - along * (doc.cell * 0.5f);
    b = glm::vec2(c.x, c.z) + along * (doc.cell * 0.5f);
}

const char* changeName(Change change) { return kChangeNames[static_cast<int>(change) % 6]; }

bool changeFromName(const std::string& name, Change& out) {
    for (int i = 0; i < 6; ++i)
        if (name == kChangeNames[i]) {
            out = static_cast<Change>(i);
            return true;
        }
    return false;
}

bool parseEdgeKey(const std::string& key, Edge& out) {
    int storey = 0, x = 0, y = 0;
    char side[4] = {};
    // "e:<storey>:<x>,<y>:<n|s|w|e>"
    std::string_view rest = key;
    if (!takeChar(rest, 'e') || !takeChar(rest, ':')) return false;
    const std::optional<int> parsedStorey = takeNumber<int>(rest);
    if (!parsedStorey || !takeChar(rest, ':')) return false;
    const std::optional<int> parsedX = takeNumber<int>(rest);
    if (!parsedX || !takeChar(rest, ',')) return false;
    const std::optional<int> parsedY = takeNumber<int>(rest);
    if (!parsedY || !takeChar(rest, ':') || rest.empty()) return false;
    storey = *parsedStorey;
    x = *parsedX;
    y = *parsedY;
    side[0] = rest.front();
    Edge e;
    e.storey = storey;
    e.cell = { x, y };
    if (!sideFromName(side, e.side)) return false;
    if (e.key() != key) return false; // nothing trailing
    out = std::move(e);
    return true;
}

bool edit(const Document& doc, Edits& edits, const std::string& key, Change change, std::string* why) {
    const Edge* baseEdge = doc.edge(key);
    const Item* baseItem = baseEdge ? nullptr : doc.item(key);
    Edge parsed;
    const bool isEdge = baseEdge || parseEdgeKey(key, parsed);
    if (!isEdge && !baseItem && !edits.items.count(key)) {
        if (why) *why = "'" + key + "' is neither a wall place (e:storey:x,y:side) nor an item of this blueprint";
        return false;
    }
    switch (change) {
    case Change::Remove:
        edits.edges.erase(key);
        edits.items.erase(key);
        if (baseEdge || baseItem) edits.removed.insert(key); // an added one just goes
        return true;
    case Change::Restore:
        edits.removed.erase(key);
        edits.edges.erase(key);
        edits.items.erase(key);
        return true;
    default: break;
    }
    if (!isEdge) {
        if (why) *why = "'" + key + "' is an item: it can be removed or restored, not made a wall, door, window or opening";
        return false;
    }
    if (doc.width > 0 && doc.height > 0) {
        const Edge& at = baseEdge ? *baseEdge : parsed;
        if (at.cell.x < 0 || at.cell.y < 0 || at.cell.x >= doc.width || at.cell.y >= doc.height) {
            if (why) *why = "'" + key + "' is off the blueprint's grid";
            return false;
        }
    }
    Edge e = baseEdge ? *baseEdge : parsed;
    if (auto it = edits.edges.find(key); it != edits.edges.end()) e = it->second;
    e.kind = change == Change::Door ? EdgeKind::Door : change == Change::Window ? EdgeKind::Window : change == Change::Open ? EdgeKind::Open : EdgeKind::Wall;
    edits.removed.erase(key);
    if (baseEdge && baseEdge->kind == e.kind && baseEdge->piece == e.piece) edits.edges.erase(key); // back to as made
    else edits.edges[key] = e;
    return true;
}

Document apply(const Document& base, const Edits& edits) {
    Document out = base;
    out.edges.clear();
    out.items.clear();
    std::set<std::string> seen;
    for (const Edge& e : base.edges) {
        const std::string k = e.key();
        seen.insert(k);
        if (edits.removed.count(k)) continue;
        const auto it = edits.edges.find(k);
        out.edges.push_back(it == edits.edges.end() ? e : it->second);
    }
    for (const auto& [k, e] : edits.edges)
        if (!seen.count(k) && !edits.removed.count(k)) out.edges.push_back(e);
    seen.clear();
    for (const Item& i : base.items) {
        const std::string k = i.key();
        seen.insert(k);
        if (edits.removed.count(k)) continue;
        const auto it = edits.items.find(k);
        out.items.push_back(it == edits.items.end() ? i : it->second);
    }
    for (const auto& [k, i] : edits.items)
        if (!seen.count(k) && !edits.removed.count(k)) out.items.push_back(i);
    return out;
}

int stateOf(const Document& base, const Edits& edits, const std::string& key) {
    if (edits.removed.count(key)) return 0;
    if (edits.edges.count(key) || edits.items.count(key)) return 2;
    return base.edge(key) || base.item(key) ? 1 : 0;
}

std::string toJson(const Document& doc) {
    nlohmann::ordered_json j;
    j["generator"] = doc.generator;
    j["seed"] = doc.seed;
    j["width"] = doc.width;
    j["height"] = doc.height;
    j["cell"] = tidy(doc.cell);
    j["storeyHeight"] = tidy(doc.storeyHeight);
    j["pack"] = doc.pack;
    j["wallPiece"] = doc.wallPiece;
    j["doorPiece"] = doc.doorPiece;
    j["windowPiece"] = doc.windowPiece;
    auto& rooms = j["rooms"] = nlohmann::ordered_json::array();
    for (const Room& r : doc.rooms) {
        nlohmann::ordered_json rj;
        rj["kind"] = r.kind;
        rj["storey"] = r.storey;
        auto& cells = rj["cells"] = nlohmann::ordered_json::array();
        for (const glm::ivec2& c : r.cells) cells.push_back({ c.x, c.y });
        rooms.push_back(rj);
    }
    auto& edges = j["edges"] = nlohmann::ordered_json::array();
    for (const Edge& e : doc.edges) edges.push_back(edgeJson(e));
    auto& items = j["items"] = nlohmann::ordered_json::array();
    for (const Item& i : doc.items) items.push_back(itemJson(i));
    return j.dump(1);
}

bool fromJson(const std::string& text, Document& out, std::string* error) {
    const nlohmann::json j = khy::datafile::parseJsonSafe(text);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not a JSON object";
        return false;
    }
    try {
        Document d;
        d.generator = j.value("generator", std::string());
        d.seed = j.value("seed", uint64_t(0));
        d.width = j.value("width", 0);
        d.height = j.value("height", 0);
        d.cell = j.value("cell", 1.0f);
        d.storeyHeight = j.value("storeyHeight", 3.0f);
        d.pack = j.value("pack", std::string());
        d.wallPiece = j.value("wallPiece", std::string());
        d.doorPiece = j.value("doorPiece", std::string());
        d.windowPiece = j.value("windowPiece", std::string());
        if (j.contains("rooms"))
            for (const auto& rj : j["rooms"]) {
                Room r;
                r.kind = rj.value("kind", std::string());
                r.storey = rj.value("storey", 0);
                if (rj.contains("cells"))
                    for (const auto& c : rj["cells"]) r.cells.emplace_back(c[0].get<int>(), c[1].get<int>());
                d.rooms.push_back(std::move(r));
            }
        if (j.contains("edges"))
            for (const auto& ej : j["edges"]) {
                Edge e;
                if (!edgeFrom(ej, e, error)) return false;
                d.edges.push_back(e);
            }
        if (j.contains("items"))
            for (const auto& ij : j["items"]) {
                Item i;
                if (!itemFrom(ij, i, error)) return false;
                d.items.push_back(i);
            }
        out = std::move(d);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

std::string editsToJson(const Edits& edits) {
    nlohmann::ordered_json j;
    j["about"] = "Hand edits of a generated world's blueprint (the editor, task 158-9): laid over it each time the generator runs.";
    auto& removed = j["removed"] = nlohmann::ordered_json::array();
    for (const std::string& k : edits.removed) removed.push_back(k);
    auto& edges = j["edges"] = nlohmann::ordered_json::array();
    for (const auto& [k, e] : edits.edges) edges.push_back(edgeJson(e));
    auto& items = j["items"] = nlohmann::ordered_json::array();
    for (const auto& [k, i] : edits.items) items.push_back(itemJson(i));
    return j.dump(1);
}

bool editsFromJson(const std::string& text, Edits& out, std::string* error) {
    const nlohmann::json j = khy::datafile::parseJsonSafe(text);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not a JSON object";
        return false;
    }
    try {
        Edits e;
        if (j.contains("removed"))
            for (const auto& k : j["removed"]) e.removed.insert(k.get<std::string>());
        if (j.contains("edges"))
            for (const auto& ej : j["edges"]) {
                Edge edge;
                if (!edgeFrom(ej, edge, error)) return false;
                e.edges[edge.key()] = edge;
            }
        if (j.contains("items"))
            for (const auto& ij : j["items"]) {
                Item item;
                if (!itemFrom(ij, item, error)) return false;
                e.items[item.key()] = item;
            }
        out = std::move(e);
        return true;
    } catch (const std::exception& ex) {
        if (error) *error = ex.what();
        return false;
    }
}

std::string editsFile(const std::string& generator, uint64_t seed) {
    std::string g = generator;
    for (char& c : g)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) c = '_';
    return "blueprints/" + g + "-" + std::to_string(seed) + ".json";
}

} // namespace khy::blueprint
