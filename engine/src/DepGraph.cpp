// Dependency graphs for games (task 211): see khy/DepGraph.h and docs/DEPENDENCY_GRAPHS.md.
#include "khy/DepGraph.h"

#include "khy/DataFile.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <utility>

namespace khy::dep {

namespace {

struct KindName {
    NodeKind kind;
    const char* name;
};
constexpr KindName kNodeKinds[] = {
    {NodeKind::Start, "start"}, {NodeKind::Goal, "goal"},   {NodeKind::Task, "task"},   {NodeKind::Puzzle, "puzzle"},
    {NodeKind::Item, "item"},   {NodeKind::Key, "key"},     {NodeKind::Lock, "lock"},   {NodeKind::Area, "area"},
    {NodeKind::Event, "event"}, {NodeKind::Beat, "beat"},   {NodeKind::And, "and"},     {NodeKind::Or, "or"},
    {NodeKind::Slay, "slay"},   {NodeKind::Button, "button"},
};

std::string normalise(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '-' || c == '_' || c == ' ') continue;
        out += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return out;
}

bool hard(EdgeKind k) { return k != EdgeKind::LeadsTo; }

// "a", "a and b", "a, b and c".
std::string list(const std::vector<std::string>& names) {
    std::string out;
    for (size_t i = 0; i < names.size(); ++i) {
        if (i > 0) out += i + 1 == names.size() ? " and " : ", ";
        out += names[i];
    }
    return out;
}

std::string quoted(const Node& n) { return "'" + n.name() + "'"; }

std::string fmt(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
    return b;
}

} // namespace

const char* toString(NodeKind kind) {
    for (const auto& k : kNodeKinds)
        if (k.kind == kind) return k.name;
    return "task";
}

const char* toString(EdgeKind kind) {
    switch (kind) {
    case EdgeKind::Needs: return "needs";
    case EdgeKind::Uses: return "uses";
    case EdgeKind::Unlocks: return "unlocks";
    case EdgeKind::LeadsTo: return "leads-to";
    }
    return "needs";
}

const char* toString(Severity severity) {
    switch (severity) {
    case Severity::Error: return "error";
    case Severity::Warning: return "warning";
    case Severity::Note: return "note";
    }
    return "note";
}

bool parseNodeKind(const std::string& name, NodeKind& out) {
    static const std::map<std::string, NodeKind> kAlso = {
        {"end", NodeKind::Goal},     {"finish", NodeKind::Goal},  {"room", NodeKind::Area},
        {"enemy", NodeKind::Slay},   {"fight", NodeKind::Slay},   {"kill", NodeKind::Slay},
        {"plate", NodeKind::Button}, {"switch", NodeKind::Button}, {"pressureplate", NodeKind::Button},
        {"door", NodeKind::Lock},    {"gate", NodeKind::Lock},    {"story", NodeKind::Beat},
    };
    const std::string n = normalise(name);
    for (const std::string& candidate : {n, n.size() > 1 && n.back() == 's' ? n.substr(0, n.size() - 1) : n}) {
        for (const auto& k : kNodeKinds)
            if (candidate == k.name) {
                out = k.kind;
                return true;
            }
        if (const auto it = kAlso.find(candidate); it != kAlso.end()) {
            out = it->second;
            return true;
        }
    }
    return false;
}

bool parseEdgeKind(const std::string& name, EdgeKind& out) {
    const std::string n = normalise(name);
    if (n == "needs" || n == "need" || n == "requires" || n == "after") { out = EdgeKind::Needs; return true; }
    if (n == "uses" || n == "use" || n == "usesup" || n == "consumes") { out = EdgeKind::Uses; return true; }
    if (n == "unlocks" || n == "unlock" || n == "opens" || n == "open") { out = EdgeKind::Unlocks; return true; }
    if (n == "leadsto" || n == "walk" || n == "way" || n == "door") { out = EdgeKind::LeadsTo; return true; }
    return false;
}

// ---------------------------------------------------------------- Graph

int Graph::addNode(Node node) {
    if (node.id.empty() || find(node.id) >= 0) return -1;
    if (node.kind == NodeKind::Or) node.any = true;
    if (node.kind == NodeKind::And) node.any = false;
    node.count = std::max(0, node.count);
    node.minPlayers = std::max(1, node.minPlayers);
    node.minutes = std::isfinite(node.minutes) ? std::max(0.0f, node.minutes) : 0.0f;
    m_nodes.push_back(std::move(node));
    m_indexed = false;
    return static_cast<int>(m_nodes.size()) - 1;
}

bool Graph::addEdge(const std::string& from, const std::string& to, EdgeKind kind, std::string* error) {
    Edge e;
    e.from = find(from);
    e.to = find(to);
    e.kind = kind;
    if (e.from < 0 || e.to < 0) {
        if (error) *error = "an edge names '" + (e.from < 0 ? from : to) + "', which is not a node";
        return false;
    }
    return addEdge(std::move(e), error);
}

bool Graph::addEdge(Edge edge, std::string* error) {
    const int n = static_cast<int>(m_nodes.size());
    if (edge.from < 0 || edge.to < 0 || edge.from >= n || edge.to >= n) {
        if (error) *error = "an edge points at a node that does not exist";
        return false;
    }
    if (edge.from == edge.to) {
        if (error) *error = "'" + m_nodes[static_cast<size_t>(edge.from)].id + "' needs itself";
        return false;
    }
    m_edges.push_back(std::move(edge));
    m_indexed = false;
    return true;
}

int Graph::find(const std::string& id) const {
    for (size_t i = 0; i < m_nodes.size(); ++i)
        if (m_nodes[i].id == id) return static_cast<int>(i);
    return -1;
}

int Graph::start() const {
    for (size_t i = 0; i < m_nodes.size(); ++i)
        if (m_nodes[i].kind == NodeKind::Start) return static_cast<int>(i);
    return -1;
}

int Graph::goal() const {
    if (!goalId.empty()) return find(goalId);
    int first = -1;
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes[i].kind != NodeKind::Goal) continue;
        const int at = static_cast<int>(i);
        if (first < 0) first = at;
        bool before = false;
        for (int e : out(at))
            if (hard(m_edges[static_cast<size_t>(e)].kind)) before = true;
        if (!before) return at;
    }
    return first;
}

void Graph::index() const {
    if (m_indexed) return;
    m_in.assign(m_nodes.size(), {});
    m_out.assign(m_nodes.size(), {});
    for (size_t i = 0; i < m_edges.size(); ++i) {
        m_out[static_cast<size_t>(m_edges[i].from)].push_back(static_cast<int>(i));
        m_in[static_cast<size_t>(m_edges[i].to)].push_back(static_cast<int>(i));
    }
    m_indexed = true;
}

const std::vector<int>& Graph::in(int node) const {
    index();
    return m_in[static_cast<size_t>(node)];
}

const std::vector<int>& Graph::out(int node) const {
    index();
    return m_out[static_cast<size_t>(node)];
}

// ---------------------------------------------------------------- JSON

namespace {

std::string str(const nlohmann::json& o, const char* key, const std::string& fallback = {}) {
    const auto it = o.find(key);
    if (it == o.end()) return fallback;
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number()) return it->dump();
    return fallback;
}

bool boolean(const nlohmann::json& o, const char* key, bool fallback = false) {
    const auto it = o.find(key);
    return it != o.end() && it->is_boolean() ? it->get<bool>() : fallback;
}

double number(const nlohmann::json& o, const char* key, double fallback) {
    const auto it = o.find(key);
    return it != o.end() && it->is_number() ? it->get<double>() : fallback;
}

int integer(const nlohmann::json& o, const char* key, int fallback) {
    const double v = number(o, key, fallback);
    return static_cast<int>(std::clamp(v, -1.0e6, 1.0e6));
}

} // namespace

bool fromJson(const nlohmann::json& data, Graph& out, std::string* error) try {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!data.is_object()) return fail("a dependency graph is an object with \"nodes\" and \"edges\"");
    Graph g;
    g.name = str(data, "name");
    g.goalId = str(data, "goal");
    g.players = std::clamp(integer(data, "players", 1), 1, 8);
    const auto nodes = data.find("nodes");
    if (nodes == data.end() || !nodes->is_array()) return fail("there is no \"nodes\" list");
    for (size_t i = 0; i < nodes->size(); ++i) {
        const auto& o = (*nodes)[i];
        if (!o.is_object()) return fail("node " + std::to_string(i + 1) + " is not an object");
        Node n;
        n.id = str(o, "id");
        if (n.id.empty()) return fail("node " + std::to_string(i + 1) + " has no \"id\"");
        const std::string kind = str(o, "kind", "task");
        if (!parseNodeKind(kind, n.kind)) return fail("node '" + n.id + "' has an unknown kind '" + kind + "'");
        n.label = str(o, "label");
        n.any = normalise(str(o, "need", "all")) == "any";
        n.optional = boolean(o, "optional");
        n.refill = boolean(o, "refill");
        n.count = integer(o, "count", 1);
        n.minutes = static_cast<float>(number(o, "minutes", 0.0));
        n.lane = str(o, "lane");
        n.act = str(o, "act");
        n.room = str(o, "room");
        n.amount = integer(o, "amount", 0);
        n.minPlayers = integer(o, "minPlayers", 1);
        if (const auto t = o.find("tags"); t != o.end() && t->is_array())
            for (const auto& tag : *t)
                if (tag.is_string()) n.tags.push_back(tag.get<std::string>());
        if (g.addNode(std::move(n)) < 0) return fail("two nodes are called '" + str(o, "id") + "'");
    }
    // Node-level shorthands, after every node exists.
    for (const auto& o : *nodes) {
        const std::string id = str(o, "id");
        for (const auto& [key, kind] : {std::pair{"needs", EdgeKind::Needs}, std::pair{"uses", EdgeKind::Uses}}) {
            const auto it = o.find(key);
            if (it == o.end()) continue;
            if (!it->is_array()) return fail("'" + id + "': \"" + key + "\" is a list of ids");
            for (const auto& before : *it) {
                std::string why;
                if (!before.is_string()) return fail("'" + id + "': \"" + key + "\" is a list of ids");
                if (!g.addEdge(before.get<std::string>(), id, kind, &why)) return fail("'" + id + "': " + why);
            }
        }
    }
    if (const auto edges = data.find("edges"); edges != data.end()) {
        if (!edges->is_array()) return fail("\"edges\" is a list");
        for (size_t i = 0; i < edges->size(); ++i) {
            const auto& o = (*edges)[i];
            const std::string where = "edge " + std::to_string(i + 1);
            if (!o.is_object()) return fail(where + " is not an object");
            Edge e;
            const std::string from = str(o, "from"), to = str(o, "to");
            e.from = g.find(from);
            e.to = g.find(to);
            if (e.from < 0) return fail(where + ": \"from\" names '" + from + "', which is not a node");
            if (e.to < 0) return fail(where + ": \"to\" names '" + to + "', which is not a node");
            const std::string kind = str(o, "kind", "needs");
            if (!parseEdgeKind(kind, e.kind)) return fail(where + " has an unknown kind '" + kind + "'");
            e.oneWay = boolean(o, "oneWay");
            e.label = str(o, "label");
            std::string why;
            if (!g.addEdge(std::move(e), &why)) return fail(where + ": " + why);
        }
    }
    if (!g.goalId.empty() && g.find(g.goalId) < 0) return fail("\"goal\" names '" + g.goalId + "', which is not a node");
    out = std::move(g);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

bool loadFile(const std::filesystem::path& file, Graph& out, std::string* error) {
    nlohmann::json data;
    std::string why;
    if (!datafile::loadFile(file, data, &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    if (!fromJson(data, out, &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    if (out.name.empty()) out.name = file.stem().string();
    return true;
}

nlohmann::json toJson(const Graph& graph) {
    nlohmann::json j = nlohmann::json::object();
    if (!graph.name.empty()) j["name"] = graph.name;
    if (!graph.goalId.empty()) j["goal"] = graph.goalId;
    if (graph.players != 1) j["players"] = graph.players;
    nlohmann::json nodes = nlohmann::json::array();
    for (const Node& n : graph.nodes()) {
        nlohmann::json o = {{"id", n.id}, {"kind", toString(n.kind)}};
        if (!n.label.empty()) o["label"] = n.label;
        if (n.any && n.kind != NodeKind::Or) o["need"] = "any";
        if (n.optional) o["optional"] = true;
        if (n.refill) o["refill"] = true;
        if (n.count != 1) o["count"] = n.count;
        if (n.minutes > 0.0f) o["minutes"] = n.minutes;
        if (!n.lane.empty()) o["lane"] = n.lane;
        if (!n.act.empty()) o["act"] = n.act;
        if (!n.room.empty()) o["room"] = n.room;
        if (n.amount != 0) o["amount"] = n.amount;
        if (n.minPlayers != 1) o["minPlayers"] = n.minPlayers;
        if (!n.tags.empty()) o["tags"] = n.tags;
        nodes.push_back(std::move(o));
    }
    j["nodes"] = std::move(nodes);
    nlohmann::json edges = nlohmann::json::array();
    for (const Edge& e : graph.edges()) {
        nlohmann::json o = {{"from", graph.node(e.from).id}, {"to", graph.node(e.to).id}, {"kind", toString(e.kind)}};
        if (e.oneWay) o["oneWay"] = true;
        if (!e.label.empty()) o["label"] = e.label;
        edges.push_back(std::move(o));
    }
    j["edges"] = std::move(edges);
    return j;
}

// ---------------------------------------------------------------- reachability

namespace {

// Requirements per node, gathered once per check.
struct Needs {
    std::vector<int> hardTotal;                 // needs/uses/unlocks edges in
    std::vector<int> walkTotal;                 // walking ways in, as drawn (from -> to)
    std::vector<std::vector<int>> hardOut;      // node -> nodes it is a hard need of (per edge)
    std::vector<std::vector<int>> walkOut;      // node -> nodes one can walk to from it (both ways when two-way)
    std::vector<std::vector<int>> hardIn, walkIn;

    explicit Needs(const Graph& g) {
        const size_t n = g.size();
        hardTotal.assign(n, 0);
        walkTotal.assign(n, 0);
        hardOut.assign(n, {});
        walkOut.assign(n, {});
        hardIn.assign(n, {});
        walkIn.assign(n, {});
        for (const Edge& e : g.edges()) {
            const auto f = static_cast<size_t>(e.from), t = static_cast<size_t>(e.to);
            if (hard(e.kind)) {
                ++hardTotal[t];
                hardOut[f].push_back(e.to);
                hardIn[t].push_back(e.from);
            } else {
                ++walkTotal[t];
                walkOut[f].push_back(e.to);
                walkIn[t].push_back(e.from);
                // The way back of a two-way way is another way in, never a requirement: a
                // door that opens onto a room is not "only reached from" that room.
                if (!e.oneWay) walkOut[t].push_back(e.from);
            }
        }
    }
};

bool satisfied(const Graph& g, const Needs& nd, size_t v, int hardMet, int walkMet) {
    const int ht = nd.hardTotal[v];
    const bool hardOk = ht == 0 || (g.node(static_cast<int>(v)).any ? hardMet >= 1 : hardMet >= ht);
    return hardOk && (nd.walkTotal[v] == 0 || walkMet >= 1);
}

// The fixpoint: start with the start (and whatever needs nothing), add every node whose needs
// are met until nothing changes. Each edge is looked at once: linear time.
std::vector<uint8_t> fixpoint(const Graph& g, const Needs& nd, const std::vector<uint8_t>& banned,
                              const std::vector<uint8_t>& forced, int players, std::vector<int>* order = nullptr) {
    const size_t n = g.size();
    std::vector<uint8_t> got(n, 0);
    std::vector<int> hardMet(n, 0), walkMet(n, 0), queue;
    queue.reserve(n);
    const int start = g.start();
    auto blocked = [&](size_t v) {
        return (!banned.empty() && banned[v]) || g.node(static_cast<int>(v)).minPlayers > players;
    };
    auto take = [&](size_t v) {
        if (got[v] || blocked(v)) return;
        got[v] = 1;
        queue.push_back(static_cast<int>(v));
    };
    if (start >= 0) take(static_cast<size_t>(start));
    for (size_t v = 0; v < n; ++v)
        if ((nd.hardTotal[v] == 0 && nd.walkTotal[v] == 0) || (!forced.empty() && forced[v])) take(v);
    for (size_t head = 0; head < queue.size(); ++head) {
        const auto u = static_cast<size_t>(queue[head]);
        if (order) order->push_back(queue[head]);
        for (int v : nd.hardOut[u]) {
            const auto w = static_cast<size_t>(v);
            ++hardMet[w];
            if (!got[w] && satisfied(g, nd, w, hardMet[w], walkMet[w])) take(w);
        }
        for (int v : nd.walkOut[u]) {
            const auto w = static_cast<size_t>(v);
            ++walkMet[w];
            if (!got[w] && satisfied(g, nd, w, hardMet[w], walkMet[w])) take(w);
        }
    }
    return got;
}

// Earliest value per node in an and/or graph (Knuth 1977's generalised Dijkstra): a node's value
// is its own weight plus the latest of its "all" needs, the earliest of its "any" needs, and
// the earliest way in. `via` is the need that set it (the critical one). -1 = never.
std::vector<float> earliest(const Graph& g, const Needs& nd, const std::vector<uint8_t>& reached,
                            const std::function<float(int)>& weight, std::vector<int>& via) {
    const size_t n = g.size();
    constexpr float kNever = -1.0f;
    std::vector<float> value(n, kNever), hardBest(n, kNever), walkBest(n, kNever);
    std::vector<int> hardCount(n, 0), hardVia(n, -1), walkVia(n, -1);
    std::vector<uint8_t> done(n, 0), walkDone(n, 0), hardDone(n, 0);
    via.assign(n, -1);
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> heap;
    const int start = g.start();
    for (size_t v = 0; v < n; ++v) {
        if (!reached[v]) continue;
        const bool root = static_cast<int>(v) == start || (nd.hardTotal[v] == 0 && nd.walkTotal[v] == 0);
        if (!root) continue;
        value[v] = static_cast<int>(v) == start ? 0.0f : weight(static_cast<int>(v));
        heap.push({value[v], static_cast<int>(v)});
    }
    auto tryPush = [&](size_t v) {
        if (done[v] || value[v] >= 0.0f) return;
        const bool any = g.node(static_cast<int>(v)).any;
        const bool hardOk = nd.hardTotal[v] == 0 || hardDone[v];
        const bool walkOk = nd.walkTotal[v] == 0 || walkDone[v];
        (void)any;
        if (!hardOk || !walkOk) return;
        float best = 0.0f;
        int from = -1;
        if (nd.hardTotal[v] > 0) { best = hardBest[v]; from = hardVia[v]; }
        if (nd.walkTotal[v] > 0 && walkBest[v] > best) { best = walkBest[v]; from = walkVia[v]; }
        if (from < 0) from = nd.hardTotal[v] > 0 ? hardVia[v] : walkVia[v];
        value[v] = best + weight(static_cast<int>(v));
        via[v] = from;
        heap.push({value[v], static_cast<int>(v)});
    };
    while (!heap.empty()) {
        const auto [t, ui] = heap.top();
        heap.pop();
        const auto u = static_cast<size_t>(ui);
        if (done[u]) continue;
        done[u] = 1;
        for (int vi : nd.hardOut[u]) {
            const auto v = static_cast<size_t>(vi);
            if (!reached[v] || hardDone[v]) continue;
            ++hardCount[v];
            if (g.node(vi).any) {
                hardBest[v] = t; // the first finished is the earliest
                hardVia[v] = ui;
                hardDone[v] = 1;
            } else {
                if (t >= hardBest[v]) { hardBest[v] = t; hardVia[v] = ui; }
                if (hardCount[v] >= nd.hardTotal[v]) hardDone[v] = 1;
            }
            tryPush(v);
        }
        for (int vi : nd.walkOut[u]) {
            const auto v = static_cast<size_t>(vi);
            if (!reached[v] || walkDone[v]) continue;
            walkBest[v] = t;
            walkVia[v] = ui;
            walkDone[v] = 1;
            tryPush(v);
        }
    }
    return value;
}

} // namespace

std::vector<uint8_t> reachable(const Graph& graph, const std::vector<uint8_t>& banned, int players) {
    const Needs nd(graph);
    return fixpoint(graph, nd, banned, {}, players > 0 ? players : graph.players);
}

// Cooper, Harvey and Kennedy 2001: iterate idom over a reverse post-order until nothing changes.
std::vector<int> dominators(const Graph& graph, const std::vector<uint8_t>& reached, int start) {
    const size_t n = graph.size();
    std::vector<int> idom(n, -1);
    if (start < 0 || static_cast<size_t>(start) >= n || !reached[static_cast<size_t>(start)]) return idom;
    const Needs nd(graph);
    // Successors: hard needs and walking ways; nodes that need nothing hang off the start.
    std::vector<std::vector<int>> succ(n), pred(n);
    auto link = [&](int a, int b) {
        if (!reached[static_cast<size_t>(a)] || !reached[static_cast<size_t>(b)]) return;
        succ[static_cast<size_t>(a)].push_back(b);
        pred[static_cast<size_t>(b)].push_back(a);
    };
    for (size_t v = 0; v < n; ++v) {
        for (int w : nd.hardOut[v]) link(static_cast<int>(v), w);
        for (int w : nd.walkOut[v]) link(static_cast<int>(v), w);
        if (static_cast<int>(v) != start && nd.hardTotal[v] == 0 && nd.walkTotal[v] == 0) link(start, static_cast<int>(v));
    }
    // Reverse post-order by an explicit-stack DFS.
    std::vector<int> post, rpoIndex(n, -1);
    std::vector<uint8_t> seen(n, 0);
    std::vector<std::pair<int, size_t>> stack{{start, 0}};
    seen[static_cast<size_t>(start)] = 1;
    while (!stack.empty()) {
        auto& [v, next] = stack.back();
        const auto& s = succ[static_cast<size_t>(v)];
        if (next < s.size()) {
            const int w = s[next++];
            if (!seen[static_cast<size_t>(w)]) {
                seen[static_cast<size_t>(w)] = 1;
                stack.push_back({w, 0});
            }
        } else {
            post.push_back(v);
            stack.pop_back();
        }
    }
    std::vector<int> rpo(post.rbegin(), post.rend());
    for (size_t i = 0; i < rpo.size(); ++i) rpoIndex[static_cast<size_t>(rpo[i])] = static_cast<int>(i);
    auto intersect = [&](int a, int b) {
        while (a != b) {
            while (rpoIndex[static_cast<size_t>(a)] > rpoIndex[static_cast<size_t>(b)]) a = idom[static_cast<size_t>(a)];
            while (rpoIndex[static_cast<size_t>(b)] > rpoIndex[static_cast<size_t>(a)]) b = idom[static_cast<size_t>(b)];
        }
        return a;
    };
    idom[static_cast<size_t>(start)] = start;
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 1; i < rpo.size(); ++i) {
            const int b = rpo[i];
            int nidom = -1;
            for (int p : pred[static_cast<size_t>(b)]) {
                if (idom[static_cast<size_t>(p)] < 0) continue;
                nidom = nidom < 0 ? p : intersect(p, nidom);
            }
            if (nidom >= 0 && idom[static_cast<size_t>(b)] != nidom) {
                idom[static_cast<size_t>(b)] = nidom;
                changed = true;
            }
        }
    }
    return idom;
}

// ---------------------------------------------------------------- the check

int Report::errors() const {
    return static_cast<int>(std::count_if(problems.begin(), problems.end(), [](const Problem& p) { return p.severity == Severity::Error; }));
}

int Report::warnings() const {
    return static_cast<int>(std::count_if(problems.begin(), problems.end(), [](const Problem& p) { return p.severity == Severity::Warning; }));
}

namespace {

struct Checker {
    const Graph& g;
    Report& r;
    Needs nd;
    size_t n;
    int start, goal;

    Checker(const Graph& graph, Report& report) : g(graph), r(report), nd(graph), n(graph.size()), start(graph.start()), goal(graph.goal()) {}

    void add(Severity s, std::string code, std::string message, std::string fix, std::vector<int> nodes) {
        r.problems.push_back({s, std::move(code), std::move(message), std::move(fix), std::move(nodes)});
    }

    std::vector<uint8_t> reach(const std::vector<uint8_t>& banned, const std::vector<uint8_t>& forced = {}, int players = 0) const {
        return fixpoint(g, nd, banned, forced, players > 0 ? players : g.players);
    }
    std::vector<uint8_t> without(int node) const {
        std::vector<uint8_t> banned(n, 0);
        banned[static_cast<size_t>(node)] = 1;
        return reach(banned);
    }

    // ---- cycles (Kahn over the hard needs; walking loops are fine)
    std::vector<std::vector<int>> cycles;
    void findCycles() {
        std::vector<int> indeg(nd.hardTotal);
        std::vector<int> q;
        for (size_t v = 0; v < n; ++v)
            if (indeg[v] == 0) q.push_back(static_cast<int>(v));
        for (size_t h = 0; h < q.size(); ++h)
            for (int w : nd.hardOut[static_cast<size_t>(q[h])])
                if (--indeg[static_cast<size_t>(w)] == 0) q.push_back(w);
        if (q.size() == n) return;
        std::vector<int> mark(n, 0); // 0 not seen, k = seen in walk k
        int walk = 0;
        for (size_t v0 = 0; v0 < n && cycles.size() < 8; ++v0) {
            if (indeg[v0] == 0 || mark[v0]) continue;
            ++walk;
            std::vector<int> path;
            int v = static_cast<int>(v0);
            while (true) {
                if (mark[static_cast<size_t>(v)] == walk) { // closed a loop in this walk
                    const auto at = std::find(path.begin(), path.end(), v);
                    std::vector<int> cyc(at, path.end());
                    std::reverse(cyc.begin(), cyc.end()); // in "comes first" order
                    cycles.push_back(cyc);
                    break;
                }
                if (mark[static_cast<size_t>(v)] != 0) break; // runs into a loop already named
                mark[static_cast<size_t>(v)] = walk;
                path.push_back(v);
                int next = -1;
                for (int p : nd.hardIn[static_cast<size_t>(v)])
                    if (indeg[static_cast<size_t>(p)] > 0) { next = p; break; }
                if (next < 0) break;
                v = next;
            }
        }
    }

    // ---- why the goal can't be reached: walk back along unmet needs
    std::string whyNot(int v, std::vector<int>& chain) {
        std::vector<uint8_t> onPath(n, 0);
        std::string text;
        while (true) {
            chain.push_back(v);
            onPath[static_cast<size_t>(v)] = 1;
            const Node& node = g.node(v);
            if (node.minPlayers > g.players)
                return text + quoted(node) + " needs " + std::to_string(node.minPlayers) + " players and " +
                       std::to_string(g.players) + (g.players == 1 ? " is" : " are") + " playing";
            int next = -1;
            std::string how;
            const auto& hi = nd.hardIn[static_cast<size_t>(v)];
            int metHard = 0;
            for (int p : hi) metHard += r.reached[static_cast<size_t>(p)] ? 1 : 0;
            const bool hardOk = hi.empty() || (node.any ? metHard >= 1 : metHard >= static_cast<int>(hi.size()));
            if (!hardOk) {
                for (int p : hi)
                    if (!r.reached[static_cast<size_t>(p)]) { next = p; break; }
                how = " needs ";
            } else {
                for (int p : nd.walkIn[static_cast<size_t>(v)])
                    if (!r.reached[static_cast<size_t>(p)]) { next = p; break; }
                how = " is only reached from ";
            }
            if (next < 0) return text + quoted(node) + " can't be reached";
            text += quoted(node) + how + quoted(g.node(next));
            if (onPath[static_cast<size_t>(next)]) return text + ", which needs it back (a loop)";
            text += ", ";
            v = next;
        }
    }

    void run() {
        r.reached.assign(n, 0);
        r.helps.assign(n, 0);
        r.required.assign(n, 0);
        r.layer.assign(n, -1);
        r.actOf.assign(n, -1);
        if (start < 0) add(Severity::Error, "no-start", "There is no start node.", "Add a node with \"kind\": \"start\".", {});
        if (goal < 0) add(Severity::Error, "no-goal", "There is no goal node.", "Add a node with \"kind\": \"goal\" (or name it in \"goal\").", {});
        if (start < 0 || goal < 0) return finish();

        r.reached = reach({}, {}, 0);
        findCycles();
        helps();
        keysAndLocks();
        if (!r.reached[static_cast<size_t>(goal)]) {
            std::vector<int> chain;
            const std::string why = whyNot(goal, chain);
            add(Severity::Error, "goal-unreached", "The goal " + quoted(g.node(goal)) + " can't be reached: " + why + ".",
                "Give what is missing another way in, or take the loop apart.", chain);
        } else {
            required();
            coop();
            usedUp();
        }
        deadNodes();
        if (r.reached[static_cast<size_t>(goal)]) shape();
        finish();
    }

    void reportCycles(const std::set<int>& explained) {
        for (const auto& c : cycles) {
            bool skip = false;
            for (int v : c) skip = skip || explained.count(v) > 0;
            if (skip) continue;
            std::vector<std::string> steps;
            steps.reserve(c.size());
            for (size_t i = 0; i < c.size(); ++i)
                steps.push_back(quoted(g.node(c[(i + 1) % c.size()])) + " needs " + quoted(g.node(c[i])));
            bool any = false, matters = false;
            for (int v : c) {
                any = any || r.reached[static_cast<size_t>(v)];
                matters = matters || r.helps[static_cast<size_t>(v)];
            }
            // A loop is an error when the goal needs one of its nodes; a loop off to the side is
            // content nobody can play (a warning).
            add(any || !matters ? Severity::Warning : Severity::Error, "cycle",
                list(steps) + (any ? ": a loop that only works because one of them has another way in."
                                   : ", so none of them can ever happen."),
                "Take one of these needs away, or give one of them another way in.", c);
        }
    }

    // Ancestors of the goal: hard needs backwards, walking ways both ways unless one-way.
    void helps() {
        std::vector<int> q{goal};
        r.helps[static_cast<size_t>(goal)] = 1;
        for (size_t h = 0; h < q.size(); ++h) {
            const int v = q[h];
            for (int e : g.in(v)) {
                const int p = g.edges()[static_cast<size_t>(e)].from;
                if (!r.helps[static_cast<size_t>(p)]) { r.helps[static_cast<size_t>(p)] = 1; q.push_back(p); }
            }
            // A two-way walk is also a way from the far end to here (a door on a second way round to the boss gates a way to the goal).
            for (int e : g.out(v)) {
                const Edge& ed = g.edges()[static_cast<size_t>(e)];
                if (ed.kind != EdgeKind::LeadsTo || ed.oneWay) continue;
                if (!r.helps[static_cast<size_t>(ed.to)]) { r.helps[static_cast<size_t>(ed.to)] = 1; q.push_back(ed.to); }
            }
        }
    }

    void keysAndLocks() {
        std::set<int> explained;
        for (size_t li = 0; li < n; ++li) {
            const int lock = static_cast<int>(li);
            if (g.node(lock).kind != NodeKind::Lock) continue;
            std::vector<int> keys;
            for (int e : g.in(lock)) {
                const Edge& ed = g.edges()[static_cast<size_t>(e)];
                if (ed.kind == EdgeKind::Unlocks || ed.kind == EdgeKind::Uses) keys.push_back(ed.from);
            }
            if (nd.hardTotal[li] == 0) {
                add(Severity::Warning, "lock-no-key", "Nothing opens " + quoted(g.node(lock)) + ".",
                    "Add a key that \"unlocks\" it, or make it a task.", {lock});
                continue;
            }
            if (keys.empty()) continue;
            std::vector<uint8_t> banned(n, 0), forced(n, 0);
            banned[li] = 1;
            forced[li] = 1;
            const auto shut = reach(banned);
            const auto open = reach({}, forced);
            std::vector<int> behind;
            bool anyFree = false;
            for (int k : keys) {
                if (shut[static_cast<size_t>(k)]) anyFree = true;
                else if (open[static_cast<size_t>(k)]) behind.push_back(k);
            }
            if (anyFree || behind.empty()) continue;
            std::vector<std::string> names;
            names.reserve(behind.size());
            for (int k : behind) names.push_back(quoted(g.node(k)));
            std::vector<int> nodes{lock};
            nodes.insert(nodes.end(), behind.begin(), behind.end());
            add(Severity::Error, "key-behind-lock",
                "The key " + list(names) + " is behind its own lock " + quoted(g.node(lock)) + ": you need to open it to get the key that opens it.",
                "Move the key in front of the lock, or add another key the player can get first.", nodes);
            explained.insert(lock);
            for (int k : behind) explained.insert(k);
        }
        reportCycles(explained);
    }

    void required() {
        for (size_t v = 0; v < n; ++v) {
            if (!r.reached[v]) continue;
            if (static_cast<int>(v) == goal || static_cast<int>(v) == start) { r.required[v] = 1; continue; }
            r.required[v] = without(static_cast<int>(v))[static_cast<size_t>(goal)] ? 0 : 1;
        }
    }

    // Co-op is a bonus: the goal must be reachable by one player alone.
    void coop() {
        if (g.players <= 1) return;
        const auto alone = reach({}, {}, 1);
        if (alone[static_cast<size_t>(goal)]) return;
        std::vector<int> group;
        for (size_t v = 0; v < n; ++v)
            if (r.required[v] && g.node(static_cast<int>(v)).minPlayers > 1) group.push_back(static_cast<int>(v));
        if (group.empty())
            for (size_t v = 0; v < n; ++v)
                if (g.node(static_cast<int>(v)).minPlayers > 1 && r.reached[v]) group.push_back(static_cast<int>(v));
        std::vector<std::string> names;
        names.reserve(group.size());
        for (int v : group) names.push_back(quoted(g.node(v)));
        add(Severity::Error, "coop-required",
            "The goal can only be reached with more than one player: " + list(names) + (group.size() == 1 ? " needs" : " need") +
                " several players. Co-op should be a bonus, never the only way.",
            "Give " + (names.empty() ? std::string("it") : names.front()) + " a way for one player (a heavier block for the button, a lever), or mark it optional.",
            group);
    }

    // Items that get used up: too few copies, or still needed after something used them up.
    void usedUp() {
        for (size_t ii = 0; ii < n; ++ii) {
            const int item = static_cast<int>(ii);
            const Node& it = g.node(item);
            if (it.refill || !r.reached[ii]) continue;
            std::vector<int> users, keepers;
            for (int e : g.out(item)) {
                const Edge& ed = g.edges()[static_cast<size_t>(e)];
                if (!r.reached[static_cast<size_t>(ed.to)]) continue;
                if (ed.kind == EdgeKind::Uses) users.push_back(ed.to);
                else if (ed.kind == EdgeKind::Needs || ed.kind == EdgeKind::Unlocks) keepers.push_back(ed.to);
            }
            if (users.empty()) continue;
            const int copies = it.count;
            // Each thing that needs the item (to use up or to hold): can `copies` others use it
            // up before it, in some order the player may pick?
            auto check = [&](int victim, bool usesIt) {
                const auto shut = without(victim);
                std::vector<int> first;
                for (int u : users)
                    if (u != victim && shut[static_cast<size_t>(u)]) first.push_back(u);
                if (static_cast<int>(first.size()) < copies) return false;
                const bool needed = r.required[static_cast<size_t>(victim)] != 0;
                if (!needed && g.node(victim).optional) return false;
                std::vector<std::string> names;
                for (int k = 0; k < copies && k < static_cast<int>(first.size()); ++k) names.push_back(quoted(g.node(first[static_cast<size_t>(k)])));
                const std::string countText = copies == 1 ? "the only " + quoted(it) : "all " + std::to_string(copies) + " of " + quoted(it);
                std::string msg = "Soft lock: if you use " + countText + " on " + list(names) + " first, you can't " +
                                  (usesIt ? "open " : "do ") + quoted(g.node(victim)) + " any more";
                msg += needed ? ", and the goal needs it." : ".";
                bool all = needed;
                for (int k = 0; k < copies && k < static_cast<int>(first.size()); ++k) all = all && r.required[static_cast<size_t>(first[static_cast<size_t>(k)])];
                if (all) msg += " The goal needs all of them and there " + std::string(copies == 1 ? "is only one" : "are too few") + ", so every order gets stuck.";
                std::vector<int> nodes{item, victim};
                nodes.insert(nodes.end(), first.begin(), first.end());
                add(needed ? Severity::Error : Severity::Warning, usesIt ? "used-up-twice" : "needed-after-use", msg,
                    "Add another " + quoted(it) + " (\"count\": " + std::to_string(copies + 1) + "), make it come back (\"refill\": true), make " +
                        quoted(g.node(first.front())) + " keep it (\"needs\" instead of \"uses\")" +
                        (all ? std::string(".") : ", or make " + quoted(g.node(first.front())) + " need " + quoted(g.node(victim)) + " first."),
                    nodes);
                return true;
            };
            bool reported = false;
            for (int k : keepers)
                if (!reported) reported = check(k, false);
            if (static_cast<int>(users.size()) > copies)
                for (int u : users)
                    if (!reported) reported = check(u, true);
        }
    }

    void deadNodes() {
        const auto crowd = reach({}, {}, 8);
        for (size_t v = 0; v < n; ++v) {
            const int vi = static_cast<int>(v);
            const Node& node = g.node(vi);
            if (vi == goal || vi == start) continue;
            if (!r.reached[v]) {
                bool named = false;
                for (const Problem& p : r.problems)
                    named = named || std::find(p.nodes.begin(), p.nodes.end(), vi) != p.nodes.end();
                if (named) continue;
                if (node.minPlayers > g.players) {
                    add(Severity::Note, "needs-players", quoted(node) + " needs " + std::to_string(node.minPlayers) + " players (" +
                        std::to_string(g.players) + " playing).", "", {vi});
                    continue;
                }
                if (crowd[v]) {
                    add(Severity::Note, "needs-players", quoted(node) + " comes after a step for more players.", "", {vi});
                    continue;
                }
                add(node.optional ? Severity::Note : Severity::Warning, "never-reached", quoted(node) + " can never be done: no order of play reaches it.",
                    "Connect it to something the player can reach, or remove it.", {vi});
            } else if (!r.helps[v] && !node.optional && r.reached[static_cast<size_t>(goal)]) {
                add(Severity::Warning, "no-use", quoted(node) + " doesn't help finish the game.",
                    "Make something on the way need it, or mark it \"optional\": true if it is a side quest.", {vi});
            }
        }
    }

    // ---- layers, critical path, acts, diamonds, sub-plots
    void shape() {
        std::vector<int> via;
        const auto steps = earliest(g, nd, r.reached, [](int) { return 1.0f; }, via);
        int maxLayer = 0;
        for (size_t v = 0; v < n; ++v)
            if (steps[v] >= 0.0f) {
                r.layer[v] = static_cast<int>(std::lround(steps[v]));
                maxLayer = std::max(maxLayer, r.layer[v]);
            }
        r.widths.assign(static_cast<size_t>(maxLayer) + 1, 0);
        for (size_t v = 0; v < n; ++v)
            if (r.layer[v] >= 0) ++r.widths[static_cast<size_t>(r.layer[v])];
        for (size_t v = 0; v < n; ++v)
            if (r.layer[v] >= 0) r.order.push_back(static_cast<int>(v));
        std::stable_sort(r.order.begin(), r.order.end(), [&](int a, int b) { return r.layer[static_cast<size_t>(a)] < r.layer[static_cast<size_t>(b)]; });

        bool timed = false;
        for (const Node& node : g.nodes()) timed = timed || node.minutes > 0.0f;
        std::vector<int> cvia = via;
        std::vector<float> value = steps;
        if (timed) value = earliest(g, nd, r.reached, [&](int v) { return g.node(v).minutes; }, cvia);
        for (int v = goal; v >= 0; v = cvia[static_cast<size_t>(v)]) {
            r.critical.push_back(v);
            if (v == start || r.critical.size() > n) break;
        }
        std::reverse(r.critical.begin(), r.critical.end());
        r.criticalSteps = static_cast<int>(r.critical.size());
        r.criticalMinutes = timed ? value[static_cast<size_t>(goal)] : 0.0f;

        acts();
        subPlots();
    }

    // Acts end in choke points (Gilbert 2014): the dominators of the goal, every way passes them.
    // A choke point straight after another (a corridor of single rooms) doesn't make an act of
    // its own: empty acts join the next one, and empty ones at the end join the last.
    void acts() {
        const auto idom = dominators(g, r.reached, start);
        for (int v = goal; v >= 0; v = idom[static_cast<size_t>(v)]) {
            r.chokes.push_back(v);
            if (v == start || r.chokes.size() > n) break;
        }
        std::reverse(r.chokes.begin(), r.chokes.end());
        if (r.chokes.size() < 2 || r.chokes.front() != start) return;
        std::vector<int> chokeAt(n, -1);
        for (size_t i = 0; i < r.chokes.size(); ++i) chokeAt[static_cast<size_t>(r.chokes[i])] = static_cast<int>(i);
        // Raw segment per node: segment i runs from choke i to choke i + 1.
        const size_t segments = r.chokes.size() - 1;
        std::vector<std::vector<int>> seg(segments);
        std::vector<int> inner(segments, 0);
        for (size_t v = 0; v < n; ++v) {
            if (!r.reached[v] || idom[v] < 0 || static_cast<int>(v) == start) continue;
            size_t s;
            if (chokeAt[v] > 0) s = static_cast<size_t>(chokeAt[v] - 1);
            else {
                int u = idom[v];
                while (chokeAt[static_cast<size_t>(u)] < 0 && u != start) u = idom[static_cast<size_t>(u)];
                s = std::min(static_cast<size_t>(chokeAt[static_cast<size_t>(u)]), segments - 1);
                ++inner[s];
            }
            seg[s].push_back(static_cast<int>(v));
        }
        // Merge: a segment with nothing inside joins the next; trailing empty ones join the last act.
        std::vector<std::pair<size_t, size_t>> spans; // [first, last] segment
        size_t from = 0;
        for (size_t s = 0; s < segments; ++s) {
            if (inner[s] == 0 && s + 1 < segments) continue;
            if (inner[s] == 0 && !spans.empty()) spans.back().second = s;
            else spans.push_back({from, s});
            from = s + 1;
        }
        for (const auto& [first, last] : spans) {
            Act act;
            act.opens = r.chokes[first];
            act.closes = r.chokes[last + 1];
            for (size_t s = first; s <= last; ++s) {
                act.nodes.insert(act.nodes.end(), seg[s].begin(), seg[s].end());
                for (int v : seg[s]) r.actOf[static_cast<size_t>(v)] = static_cast<int>(r.acts.size());
            }
            r.acts.push_back(std::move(act));
        }
        r.actOf[static_cast<size_t>(start)] = 0;
        for (size_t a = 0; a < r.acts.size(); ++a) diamond(r.acts[a], static_cast<int>(a));
    }

    // Small diamonds are good (Gilbert 2014; The Dreams of Gerontius 2019): a solve opens two to
    // four things that narrow back to one. Score per layer between the choke points: 1 for 2-4
    // wide, 0.6 for 5-6, 0.2 for wider, 0 for a single node (a line); the act's score is the mean.
    // Choke points inside a merged act are narrow on purpose: they count for the "linear" warning,
    // not for the score.
    void diamond(Act& act, int index) {
        std::map<int, std::pair<int, bool>> perLayer; // layer -> (nodes, has a choke point)
        for (int v : act.nodes) {
            const auto vi = static_cast<size_t>(v);
            if (v == act.closes || r.layer[vi] < 0) continue;
            auto& slot = perLayer[r.layer[vi]];
            ++slot.first;
            slot.second = slot.second || std::find(r.chokes.begin(), r.chokes.end(), v) != r.chokes.end();
        }
        int maxWidth = 0, run = 0, longestRun = 0, scored = 0;
        float sum = 0.0f;
        for (const auto& [layer, slot] : perLayer) {
            (void)layer;
            const int w = slot.first;
            run = w == 1 ? run + 1 : 0;
            longestRun = std::max(longestRun, run);
            if (slot.second) continue;
            act.widths.push_back(w);
            maxWidth = std::max(maxWidth, w);
            sum += w == 1 ? 0.0f : (w <= 4 ? 1.0f : (w <= 6 ? 0.6f : 0.2f));
            ++scored;
        }
        const std::string name = "Act " + std::to_string(index + 1) + " (" + quoted(g.node(act.opens)) + " to " + quoted(g.node(act.closes)) + ")";
        if (longestRun >= 4)
            add(Severity::Warning, "linear", name + " has a line of " + std::to_string(longestRun) + " steps with nothing else to try.",
                "Let one solve open two or three things at once (an and-join), so a stuck player has something else to do.", {act.opens, act.closes});
        if (scored == 0) {
            act.shape = "single step";
            return;
        }
        act.diamond = sum / static_cast<float>(scored);
        if (maxWidth > 6) act.shape = "too wide";
        else if (maxWidth == 1) act.shape = "linear";
        else if (act.diamond >= 0.75f) act.shape = "diamond";
        else act.shape = "mixed";
        if (maxWidth > 6)
            add(Severity::Warning, "too-wide", name + " has " + std::to_string(maxWidth) + " things open at once: easy to get lost.",
                "Split it with a choke point (one node every way passes).", {act.opens, act.closes});
    }

    // Sub-plots (Weinberg on Day of the Tentacle): the goal's own sub-goals and what feeds each.
    void subPlots() {
        for (size_t v = 0; v < n; ++v)
            if (g.node(static_cast<int>(v)).kind == NodeKind::Goal && static_cast<int>(v) != goal && r.reached[v]) r.subGoals.push_back(static_cast<int>(v));
        if (r.subGoals.size() < 2) {
            r.subGoals.clear();
            int v = goal;
            for (size_t guard = 0; guard < n; ++guard) {
                std::vector<int> before;
                for (int p : nd.hardIn[static_cast<size_t>(v)])
                    if (p != start && r.reached[static_cast<size_t>(p)] && std::find(before.begin(), before.end(), p) == before.end()) before.push_back(p);
                if (before.size() >= 2) { r.subGoals = before; break; }
                if (before.empty()) break;
                v = before.front();
            }
        }
        if (r.subGoals.size() < 2) return;
        std::vector<int> feeds(n, 0);
        for (int s : r.subGoals) {
            std::vector<uint8_t> seen(n, 0);
            std::vector<int> q{s};
            seen[static_cast<size_t>(s)] = 1;
            for (size_t h = 0; h < q.size(); ++h)
                for (int p : nd.hardIn[static_cast<size_t>(q[h])])
                    if (!seen[static_cast<size_t>(p)]) { seen[static_cast<size_t>(p)] = 1; q.push_back(p); }
            for (size_t v = 0; v < n; ++v) feeds[v] += seen[v];
        }
        int any = 0;
        for (size_t v = 0; v < n; ++v) {
            const int vi = static_cast<int>(v);
            if (vi == start || !feeds[v] || std::find(r.chokes.begin(), r.chokes.end(), vi) != r.chokes.end()) continue;
            ++any;
            if (feeds[v] > 1) r.shared.push_back(vi);
        }
        r.coupling = any > 0 ? static_cast<float>(r.shared.size()) / static_cast<float>(any) : 0.0f;
        if (r.coupling > 0.3f) {
            std::vector<std::string> names;
            names.reserve(r.subGoals.size());
            for (int s : r.subGoals) names.push_back(quoted(g.node(s)));
            add(Severity::Note, "tangled", "The sub-plots " + list(names) + " share " + std::to_string(r.shared.size()) +
                " of their " + std::to_string(any) + " steps: their stories run into each other.",
                "Keep each sub-plot's steps in its own branch where you can.", r.shared);
        }
    }

    void finish() {
        std::stable_sort(r.problems.begin(), r.problems.end(), [](const Problem& a, const Problem& b) { return a.severity < b.severity; });
        r.ok = r.errors() == 0;
    }
};

} // namespace

Report check(const Graph& graph) {
    Report r;
    Checker c(graph, r);
    c.run();
    return r;
}

// ---------------------------------------------------------------- text and JSON reports

std::string Report::text(const Graph& graph) const {
    std::ostringstream o;
    const std::string title = graph.name.empty() ? "graph" : graph.name;
    o << title << ": " << (ok ? "OK, it can be finished" : "NOT OK") << " (" << graph.size() << " nodes, " << graph.edges().size()
      << " edges, " << errors() << " errors, " << warnings() << " warnings";
    if (graph.players > 1) o << ", " << graph.players << " players";
    o << ")\n";
    for (const Problem& p : problems) {
        o << "  " << toString(p.severity) << " [" << p.code << "] " << p.message << "\n";
        if (!p.fix.empty()) o << "      fix: " << p.fix << "\n";
    }
    if (!critical.empty()) {
        o << "Critical path (" << criticalSteps << " steps";
        if (criticalMinutes > 0.0f) o << ", about " << fmt(criticalMinutes) << " minutes";
        o << "):";
        for (size_t i = 0; i < critical.size(); ++i) o << (i ? " > " : " ") << graph.node(critical[i]).name();
        o << "\n";
    }
    if (!widths.empty()) {
        o << "Layers (things open at once):";
        for (int w : widths) o << " " << w;
        o << "\n";
    }
    for (size_t a = 0; a < acts.size(); ++a) {
        const Act& act = acts[a];
        o << "Act " << a + 1 << ": " << graph.node(act.opens).name() << " to " << graph.node(act.closes).name() << ", " << act.nodes.size()
          << " nodes, " << act.shape;
        if (!act.widths.empty()) o << ", diamond " << fmt(act.diamond);
        o << "\n";
    }
    if (!subGoals.empty()) {
        o << "Sub-plots:";
        for (int s : subGoals) o << " " << graph.node(s).name() << ";";
        o << " coupling " << fmt(coupling) << " (" << shared.size() << " shared)\n";
    }
    return o.str();
}

nlohmann::json Report::toJson(const Graph& graph) const {
    auto ids = [&](const std::vector<int>& v) {
        nlohmann::json a = nlohmann::json::array();
        for (int i : v) a.push_back(graph.node(i).id);
        return a;
    };
    nlohmann::json j = {{"ok", ok}, {"errors", errors()}, {"warnings", warnings()}};
    nlohmann::json ps = nlohmann::json::array();
    for (const Problem& p : problems)
        ps.push_back({{"severity", toString(p.severity)}, {"code", p.code}, {"message", p.message}, {"fix", p.fix}, {"nodes", ids(p.nodes)}});
    j["problems"] = std::move(ps);
    j["widths"] = widths;
    j["order"] = ids(order);
    j["critical"] = {{"nodes", ids(critical)}, {"steps", criticalSteps}, {"minutes", criticalMinutes}};
    j["chokes"] = ids(chokes);
    nlohmann::json as = nlohmann::json::array();
    for (const Act& a : acts)
        as.push_back({{"opens", graph.node(a.opens).id}, {"closes", graph.node(a.closes).id}, {"nodes", ids(a.nodes)}, {"widths", a.widths},
                      {"diamond", a.diamond}, {"shape", a.shape}});
    j["acts"] = std::move(as);
    j["subGoals"] = ids(subGoals);
    j["shared"] = ids(shared);
    j["coupling"] = coupling;
    nlohmann::json layers = nlohmann::json::object();
    for (size_t v = 0; v < graph.size(); ++v) layers[graph.node(static_cast<int>(v)).id] = layer[v];
    j["layers"] = std::move(layers);
    return j;
}

// ---------------------------------------------------------------- DOT

namespace {

std::string esc(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') { out += "\\n"; continue; }
        out += c;
    }
    return out;
}

const char* shapeOf(NodeKind k) {
    switch (k) {
    case NodeKind::Start: return "circle";
    case NodeKind::Goal: return "doublecircle";
    case NodeKind::Task: return "box";
    case NodeKind::Puzzle: return "box3d";
    case NodeKind::Item: return "ellipse";
    case NodeKind::Key: return "ellipse";
    case NodeKind::Lock: return "octagon";
    case NodeKind::Area: return "tab";
    case NodeKind::Event: return "hexagon";
    case NodeKind::Beat: return "note";
    case NodeKind::And: return "diamond";
    case NodeKind::Or: return "diamond";
    case NodeKind::Slay: return "invhouse";
    case NodeKind::Button: return "cylinder";
    }
    return "box";
}

const char* fillOf(NodeKind k) {
    switch (k) {
    case NodeKind::Start: return "#c8e6c9";
    case NodeKind::Goal: return "#ffe082";
    case NodeKind::Key:
    case NodeKind::Item: return "#bbdefb";
    case NodeKind::Lock: return "#d7ccc8";
    case NodeKind::Area: return "#eeeeee";
    case NodeKind::Slay: return "#ffccbc";
    case NodeKind::Button: return "#e1bee7";
    case NodeKind::Beat: return "#fff9c4";
    default: return "#ffffff";
    }
}

} // namespace

std::string toDot(const Graph& graph, const Report* report) {
    std::ostringstream o;
    const size_t n = graph.size();
    std::vector<uint8_t> bad(n, 0), crit(n, 0);
    std::set<std::pair<int, int>> critEdges;
    if (report) {
        for (const Problem& p : report->problems)
            if (p.severity == Severity::Error)
                for (int v : p.nodes) bad[static_cast<size_t>(v)] = 1;
        for (size_t i = 0; i < report->critical.size(); ++i) {
            crit[static_cast<size_t>(report->critical[i])] = 1;
            if (i > 0) critEdges.insert({report->critical[i - 1], report->critical[i]});
        }
    }
    o << "digraph \"" << esc(graph.name.empty() ? "dependencies" : graph.name) << "\" {\n";
    o << "  rankdir=LR;\n  node [fontname=\"Helvetica\", fontsize=11, style=filled];\n  edge [fontname=\"Helvetica\", fontsize=9];\n";
    if (report) {
        std::string title = graph.name + (report->ok ? ": OK" : ": NOT OK");
        o << "  label=\"" << esc(title) << "\"; labelloc=t; fontname=\"Helvetica\";\n";
    }
    auto nodeLine = [&](size_t v, const char* indent) {
        const Node& node = graph.node(static_cast<int>(v));
        std::string label = node.name();
        if (node.kind == NodeKind::And) label = "AND";
        if (node.kind == NodeKind::Or) label = "OR";
        if (node.kind == NodeKind::Slay && node.amount > 0) label += "\n(slay " + std::to_string(node.amount) + ")";
        if (node.kind == NodeKind::Button && node.amount > 1) label += "\n(weight " + std::to_string(node.amount) + ")";
        if (node.minPlayers > 1) label += "\n(" + std::to_string(node.minPlayers) + " players)";
        if (node.count > 1 && (node.kind == NodeKind::Item || node.kind == NodeKind::Key)) label += " x" + std::to_string(node.count);
        if (node.minutes > 0.0f) label += "\n" + fmt(node.minutes) + " min";
        o << indent << "\"" << esc(node.id) << "\" [label=\"" << esc(label) << "\", shape=" << shapeOf(node.kind) << ", fillcolor=\""
          << (bad[v] ? "#ff8a80" : fillOf(node.kind)) << "\"";
        if (report && !report->reached[v]) o << ", style=\"filled,dashed\", fontcolor=\"#757575\", color=\"#9e9e9e\"";
        if (crit[v]) o << ", penwidth=2.5";
        if (bad[v]) o << ", color=\"#c62828\"";
        if (node.optional) o << ", style=\"filled,dotted\"";
        o << "];\n";
    };
    std::vector<uint8_t> written(n, 0);
    if (report && !report->acts.empty()) {
        for (size_t a = 0; a < report->acts.size(); ++a) {
            const Act& act = report->acts[a];
            o << "  subgraph cluster_act" << a + 1 << " {\n    label=\"Act " << a + 1 << ": " << esc(act.shape);
            if (!act.widths.empty()) o << ", diamond " << fmt(act.diamond);
            o << "\"; style=rounded; color=\"#90a4ae\";\n";
            for (int v : act.nodes)
                if (!written[static_cast<size_t>(v)]) { nodeLine(static_cast<size_t>(v), "    "); written[static_cast<size_t>(v)] = 1; }
            o << "  }\n";
        }
    }
    for (size_t v = 0; v < n; ++v)
        if (!written[v]) nodeLine(v, "  ");
    for (const Edge& e : graph.edges()) {
        o << "  \"" << esc(graph.node(e.from).id) << "\" -> \"" << esc(graph.node(e.to).id) << "\" [";
        std::string label = e.label;
        switch (e.kind) {
        case EdgeKind::Needs: break;
        case EdgeKind::Uses: o << "style=dashed, color=\"#d84315\", "; if (label.empty()) label = "used up"; break;
        case EdgeKind::Unlocks: o << "color=\"#1565c0\", "; if (label.empty()) label = "opens"; break;
        case EdgeKind::LeadsTo: o << "style=dotted, arrowhead=vee, " << (e.oneWay ? "" : "dir=both, arrowtail=vee, "); break;
        }
        if (!label.empty()) o << "label=\"" << esc(label) << "\", ";
        if (critEdges.count({e.from, e.to})) o << "penwidth=2.5, ";
        o << "tooltip=\"" << toString(e.kind) << "\"];\n";
    }
    o << "}\n";
    return o.str();
}

} // namespace khy::dep
