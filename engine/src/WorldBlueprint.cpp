// Credit: original (no outside source): a view of this engine's own generated layout (graph, grid plan, 3D boxes); no outside technique.
// The World Blueprint view's data (task 174): kke/WorldBlueprint.h.
#include "kke/WorldBlueprint.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <set>

namespace kke::worldview {

namespace {
std::mutex g_sourceLock;
GraphSource g_source;
std::string g_sourceName;

bool inside(const GraphNode& n, glm::ivec2 c) { return c.x >= n.cell.x && c.y >= n.cell.y && c.x < n.cell.x + n.size.x && c.y < n.cell.y + n.size.y; }

void addBox(std::vector<glm::vec3>& v, std::vector<uint32_t>& idx, const glm::vec3& lo, const glm::vec3& hi) {
    const auto base = static_cast<uint32_t>(v.size());
    for (int i = 0; i < 8; ++i) v.emplace_back((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
    // Counter-clockwise from outside.
    static constexpr uint32_t f[36] = { 0, 4, 6, 0, 6, 2,  1, 3, 7, 1, 7, 5,  0, 1, 5, 0, 5, 4,
                                        2, 6, 7, 2, 7, 3,  0, 2, 3, 0, 3, 1,  4, 5, 7, 4, 7, 6 };
    for (uint32_t i : f) idx.push_back(base + i);
}
} // namespace

void setGraphSource(GraphSource source, const std::string& name) {
    std::lock_guard lock(g_sourceLock);
    g_source = std::move(source);
    g_sourceName = g_source ? name : std::string();
}

bool hasGraphSource() {
    std::lock_guard lock(g_sourceLock);
    return static_cast<bool>(g_source);
}

Graph graphOf(const gen::Layout& l, const blueprint::Edits* edits) {
    Graph g;
    GraphSource source;
    std::string sourceName;
    {
        std::lock_guard lock(g_sourceLock);
        source = g_source;
        sourceName = g_sourceName;
    }
    if (source && source(l, g)) {
        g.source = sourceName;
    } else {
        g = Graph{};
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const gen::Node& n = l.nodes[i];
            GraphNode o;
            o.kind = n.kind;
            o.label = std::to_string(i + 1) + " " + n.kind;
            o.depth = n.depth;
            o.keyLevel = n.keyLevel;
            o.cell = n.cell;
            o.size = n.size;
            g.nodes.push_back(o);
        }
        for (const gen::Link& k : l.links) {
            if (k.a < 0 || k.b < 0 || static_cast<size_t>(k.a) >= g.nodes.size() || static_cast<size_t>(k.b) >= g.nodes.size()) continue;
            GraphLink o;
            o.a = k.a;
            o.b = k.b;
            o.lock = k.lock;
            o.oneWay = k.oneWay;
            o.loop = k.loop;
            if (k.lock > 0) o.label = "key " + std::to_string(k.lock);
            else if (k.oneWay) o.label = "one way";
            g.links.push_back(o);
        }
    }
    if (!edits || edits->empty()) return g;
    // The hand edits: counted in the room they touch; a wall taken out (or opened) between two rooms links them.
    const blueprint::Document& doc = l.blueprint;
    auto touched = [&](const std::string& key, bool opened) {
        blueprint::Edge e;
        if (const blueprint::Edge* known = doc.edge(key)) e = *known;
        else if (const auto it = edits->edges.find(key); it != edits->edges.end()) e = it->second;
        else if (!blueprint::parseEdgeKey(key, e)) {
            if (const blueprint::Item* item = doc.item(key)) {
                const int n = nodeOfCell(g, cellAt(l, { item->pos.x, item->pos.z }));
                if (n >= 0) ++g.nodes[static_cast<size_t>(n)].handEdits;
            }
            return;
        }
        const int a = nodeOfCell(g, e.cell);
        if (a >= 0) ++g.nodes[static_cast<size_t>(a)].handEdits;
        if (!opened) return;
        const int b = nodeOfCell(g, e.cell + blueprint::sideStep(e.side));
        if (a < 0 || b < 0 || a == b) return;
        for (const GraphLink& k : g.links)
            if ((k.a == a && k.b == b) || (k.a == b && k.b == a)) return;
        GraphLink o;
        o.a = a;
        o.b = b;
        o.byHand = true;
        o.label = "by hand";
        g.links.push_back(o);
    };
    for (const std::string& k : edits->removed) touched(k, true);
    for (const auto& [k, e] : edits->edges) touched(k, e.kind == blueprint::EdgeKind::Open || e.kind == blueprint::EdgeKind::Door);
    for (const auto& [k, i] : edits->items) touched(k, false);
    return g;
}

void layOut(Graph& g) {
    std::map<int, std::vector<size_t>> byDepth;
    for (size_t i = 0; i < g.nodes.size(); ++i) byDepth[std::max(0, g.nodes[i].depth)].push_back(i);
    if (byDepth.empty()) return;
    // Depths may skip numbers: columns in order of depth, evenly spread.
    const size_t columns = byDepth.size();
    size_t column = 0;
    for (auto& [depth, ids] : byDepth) {
        std::sort(ids.begin(), ids.end(), [&](size_t a, size_t b) {
            const GraphNode &na = g.nodes[a], &nb = g.nodes[b];
            return na.cell.y != nb.cell.y ? na.cell.y < nb.cell.y : na.cell.x < nb.cell.x;
        });
        const float x = columns == 1 ? 0.5f : static_cast<float>(column) / static_cast<float>(columns - 1);
        for (size_t r = 0; r < ids.size(); ++r)
            g.nodes[ids[r]].at = { x, (static_cast<float>(r) + 1.0f) / (static_cast<float>(ids.size()) + 1.0f) }; // spread, away from the edges
        ++column;
    }
}

int nodeOfCell(const Graph& g, glm::ivec2 c) {
    int best = -1, bestArea = 0;
    for (size_t i = 0; i < g.nodes.size(); ++i) {
        const GraphNode& n = g.nodes[i];
        if (!inside(n, c)) continue;
        const int area = n.size.x * n.size.y;
        if (best < 0 || area < bestArea) { // the smallest rectangle holding it (a room inside a block)
            best = static_cast<int>(i);
            bestArea = area;
        }
    }
    return best;
}

std::vector<Box> worldBoxes(const gen::Layout& l, const blueprint::Edits* edits) {
    std::vector<Box> out;
    const float half = l.cell * 0.5f;
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            if (l.at(x, y) == '#') continue;
            const glm::vec3 c = l.cellPos(x, y);
            out.push_back({ Box::Kind::Floor, c - glm::vec3(half, 0.1f, half), c + glm::vec3(half, 0.0f, half), {}, { x, y } });
        }
    const blueprint::Document now = edits ? blueprint::apply(l.blueprint, *edits) : l.blueprint;
    const float thick = std::max(0.2f, l.cell * 0.06f), tall = now.storeyHeight > 0.0f ? now.storeyHeight : 3.0f;
    for (const blueprint::Edge& e : now.edges) {
        if (e.kind == blueprint::EdgeKind::Open) continue;
        glm::vec2 a, b;
        blueprint::edgeLine(now, e, a, b);
        const glm::vec2 lo2 = glm::min(a, b) - glm::vec2(thick * 0.5f), hi2 = glm::max(a, b) + glm::vec2(thick * 0.5f);
        const float y0 = static_cast<float>(e.storey) * tall;
        Box box;
        box.kind = e.kind == blueprint::EdgeKind::Door ? Box::Kind::Door : e.kind == blueprint::EdgeKind::Window ? Box::Kind::Window : Box::Kind::Wall;
        box.lo = { lo2.x, y0, lo2.y };
        box.hi = { hi2.x, y0 + (box.kind == Box::Kind::Door ? tall * 0.7f : tall), hi2.y };
        box.key = e.key();
        box.cell = e.cell;
        out.push_back(box);
    }
    for (const blueprint::Item& it : now.items) {
        Box box;
        box.kind = Box::Kind::Item;
        box.lo = it.pos - glm::vec3(0.3f, 0.0f, 0.3f);
        box.hi = it.pos + glm::vec3(0.3f, 0.8f, 0.3f);
        box.key = it.key();
        box.cell = cellAt(l, { it.pos.x, it.pos.z });
        out.push_back(box);
    }
    for (const gen::Collider& c : l.colliders) {
        Box box;
        box.kind = c.gate.empty() ? Box::Kind::Collider : Box::Kind::Gate;
        box.lo = c.centre - c.half;
        box.hi = c.centre + c.half;
        box.key = c.gate;
        out.push_back(box);
    }
    return out;
}

void navInput(const std::vector<Box>& boxes, std::vector<glm::vec3>& v, std::vector<uint32_t>& idx) {
    v.clear();
    idx.clear();
    for (const Box& b : boxes) {
        switch (b.kind) {
        case Box::Kind::Floor:
        case Box::Kind::Wall:
        case Box::Kind::Window:
        case Box::Kind::Collider: addBox(v, idx, b.lo, b.hi); break;
        default: break; // doors and gates open; items are small enough to walk round
        }
    }
}

std::vector<std::string> stageNames(const gen::Generator& g) {
    std::vector<std::string> out;
    out.reserve(g.stages.size());
    for (const gen::Stage& s : g.stages) out.push_back(s.name);
    return out;
}

std::string stopAfterFor(const gen::Generator& g, int index) {
    if (index < 0 || static_cast<size_t>(index) + 1 >= g.stages.size()) return {};
    return g.stages[static_cast<size_t>(index)].name;
}

glm::ivec2 cellAt(const gen::Layout& l, glm::vec2 xz) {
    if (l.width <= 0 || l.height <= 0 || l.cell <= 0.0f) return { -1, -1 };
    const int x = static_cast<int>(std::floor(xz.x / l.cell + static_cast<float>(l.width) * 0.5f));
    const int y = static_cast<int>(std::floor(xz.y / l.cell + static_cast<float>(l.height) * 0.5f));
    if (x < 0 || y < 0 || x >= l.width || y >= l.height) return { -1, -1 };
    return { x, y };
}

} // namespace kke::worldview
