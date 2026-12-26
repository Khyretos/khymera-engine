#include "khy/Process.h"
#include "khy/DepGraph.h"
#include "khy/JsonRead.h"
#include "khy/RuleBook.h"

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace khy {

namespace {

struct KindInfo {
    ProcessKind kind;
    const char* name;
    std::vector<std::string> required;
};

const std::vector<KindInfo>& kinds() {
    static const std::vector<KindInfo> k = {
        { ProcessKind::Start, "start", {} },
        { ProcessKind::Win, "win", {} },
        { ProcessKind::Lose, "lose", {} },
        { ProcessKind::Area, "area", { "zone" } },
        { ProcessKind::Collect, "collect", { "item", "count" } },
        { ProcessKind::Defeat, "defeat", { "group" } },
        { ProcessKind::Destroy, "destroy", { "of" } },
        { ProcessKind::Timer, "timer", { "seconds" } },
        { ProcessKind::Message, "message", { "name" } },
        { ProcessKind::Do, "do", { "call" } },
        { ProcessKind::Generate, "generate", { "what", "book" } },
        { ProcessKind::Camera, "camera", { "mode" } },
        { ProcessKind::Rule, "rule", { "rule" } },
        { ProcessKind::Table, "table", { "rows" } },
        { ProcessKind::Either, "either", {} },
        { ProcessKind::All, "all", {} },
        { ProcessKind::Any, "any", {} },
        { ProcessKind::First, "first", {} },
        { ProcessKind::Act, "act", {} },
        { ProcessKind::Needs, "needs", { "graph" } },
        { ProcessKind::Loop, "loop", { "until" } },
    };
    return k;
}

const KindInfo& info(ProcessKind k) {
    for (const KindInfo& i : kinds())
        if (i.kind == k) return i;
    return kinds().front();
}

} // namespace

const char* kindName(ProcessKind k) { return info(k).name; }

bool kindFromName(const std::string& name, ProcessKind& out) {
    for (const KindInfo& i : kinds())
        if (name == i.name) {
            out = i.kind;
            return true;
        }
    return false;
}

bool isEnd(ProcessKind k) { return k == ProcessKind::Win || k == ProcessKind::Lose; }
bool isEvent(ProcessKind k) {
    switch (k) {
    case ProcessKind::Area: case ProcessKind::Collect: case ProcessKind::Defeat: case ProcessKind::Destroy:
    case ProcessKind::Timer: case ProcessKind::Message: return true;
    default: return false;
    }
}
bool isGateway(ProcessKind k) { return k == ProcessKind::Either || k == ProcessKind::All || k == ProcessKind::Any || k == ProcessKind::First; }
std::vector<std::string> requiredSettings(ProcessKind k) { return info(k).required; }

const ProcessNode* Process::find(const std::string& id) const {
    for (const ProcessNode& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

bool Process::fromJson(const nlohmann::json& j, Process& out, std::string* error) try {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    out = Process{};
    if (!j.is_object() || !j.contains("gpmn")) return fail("not a GPMN file (no \"gpmn\" version)");
    if (!j["gpmn"].is_number_integer() || j["gpmn"].get<int>() != 1) return fail("this file is a newer GPMN version than the engine reads (1)");
    if (j.contains("name") && j["name"].is_string()) out.name = j["name"].get<std::string>();
    if (!j.contains("process") || !j["process"].is_object()) return fail("no \"process\" section");
    const nlohmann::json& p = j["process"];
    std::set<std::string> seen;
    if (p.contains("nodes")) {
        if (!p["nodes"].is_array()) return fail("\"nodes\" is a list");
        for (const nlohmann::json& nj : p["nodes"]) {
            if (!nj.is_object() || !nj.contains("id") || !nj["id"].is_string() || nj["id"].get<std::string>().empty()) return fail("every node needs an id");
            ProcessNode n;
            n.id = nj["id"].get<std::string>();
            if (!seen.insert(n.id).second) return fail("two nodes are called '" + n.id + "'");
            if (!nj.contains("kind") || !nj["kind"].is_string()) return fail("node '" + n.id + "' has no kind");
            const std::string kind = nj["kind"].get<std::string>();
            if (!kindFromName(kind, n.kind)) return fail("node '" + n.id + "': unknown kind '" + kind + "'");
            for (auto it = nj.begin(); it != nj.end(); ++it) {
                if (it.key() == "id" || it.key() == "kind") continue;
                if (it.key() == "parent" && it->is_string()) n.parent = it->get<std::string>();
                else n.settings[it.key()] = *it;
            }
            out.nodes.push_back(std::move(n));
        }
    }
    if (p.contains("edges")) {
        if (!p["edges"].is_array()) return fail("\"edges\" is a list");
        for (const nlohmann::json& ej : p["edges"]) {
            if (!ej.is_object() || !ej.contains("from") || !ej.contains("to") || !ej["from"].is_string() || !ej["to"].is_string()) return fail("every edge needs \"from\" and \"to\"");
            ProcessEdge e;
            e.from = ej["from"].get<std::string>();
            e.to = ej["to"].get<std::string>();
            e.recover = ej.value("recover", false);
            e.on = ej.value("on", std::string());
            e.when = ej.value("when", std::string());
            out.edges.push_back(std::move(e));
        }
    }
    if (j.contains("layout") && j["layout"].is_object())
        for (auto it = j["layout"].begin(); it != j["layout"].end(); ++it)
            if (it->is_object()) out.layout[it.key()] = { it->value("x", 0.0f), it->value("y", 0.0f) };
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

nlohmann::json Process::toJson() const {
    nlohmann::json j;
    j["gpmn"] = 1;
    j["name"] = name;
    nlohmann::json nodesJ = nlohmann::json::array(), edgesJ = nlohmann::json::array();
    for (const ProcessNode& n : nodes) {
        nlohmann::json nj = n.settings.is_object() ? n.settings : nlohmann::json::object();
        nj["id"] = n.id;
        nj["kind"] = kindName(n.kind);
        if (!n.parent.empty()) nj["parent"] = n.parent;
        nodesJ.push_back(std::move(nj));
    }
    for (const ProcessEdge& e : edges) {
        nlohmann::json ej;
        ej["from"] = e.from;
        ej["to"] = e.to;
        if (e.recover) ej["recover"] = true;
        if (!e.on.empty()) ej["on"] = e.on;
        if (!e.when.empty()) ej["when"] = e.when;
        edgesJ.push_back(std::move(ej));
    }
    j["process"] = { { "nodes", std::move(nodesJ) }, { "edges", std::move(edgesJ) } };
    nlohmann::json layoutJ = nlohmann::json::object();
    for (const auto& [id, p] : layout) layoutJ[id] = { { "x", p.x }, { "y", p.y } };
    j["layout"] = std::move(layoutJ);
    return j;
}

// ---- the validator ---------------------------------------------------------------------

namespace {

// One scope of a diagram: the nodes with the same parent, and the edges between them.
struct Scope {
    std::string parent;
    std::vector<int> nodes;  // indices into Process::nodes
    std::vector<int> edges;  // indices into Process::edges (both ends in the scope)
};

constexpr int kMaxTokens = 8;

// A marking: how many tokens lie on each edge (an edge slot per normal edge, one extra "entry" slot for the
// token that is about to start). Small counts, so a string of bytes is the key.
using Marking = std::vector<uint8_t>;

struct Net {
    // transitions: consume (slot indices), produce (slot indices)
    struct Transition {
        std::vector<int> take, give;
        int node = -1;           // the node that fires (local to the scope)
    };
    std::vector<Transition> transitions;
    int slots = 0;
    std::vector<int> slotTo;     // the node a slot's token waits at (-1 for none)
};

std::string key(const Marking& m) { return std::string(m.begin(), m.end()); }

} // namespace

std::vector<ProcessProblem> Process::validate(size_t maxStates) const {
    std::vector<ProcessProblem> out;
    auto add = [&](ProcessSeverity sev, const char* code, const std::string& node, const std::string& message) {
        out.push_back({ sev, code, node, message });
    };
    auto err = [&](const char* code, const std::string& node, const std::string& message) { add(ProcessSeverity::Error, code, node, message); };
    auto warn = [&](const char* code, const std::string& node, const std::string& message) { add(ProcessSeverity::Warning, code, node, message); };

    std::unordered_map<std::string, int> index;
    for (size_t i = 0; i < nodes.size(); ++i) index[nodes[i].id] = static_cast<int>(i);

    // Structure that has to hold before anything else can be said.
    bool broken = false;
    for (const ProcessEdge& e : edges) {
        if (!index.count(e.from)) { err("edge-unknown-node", e.from, "an edge starts at '" + e.from + "', which is not in the diagram"); broken = true; }
        if (!index.count(e.to)) { err("edge-unknown-node", e.to, "an edge ends at '" + e.to + "', which is not in the diagram"); broken = true; }
    }
    for (const ProcessNode& n : nodes) {
        if (!n.parent.empty()) {
            const auto it = index.find(n.parent);
            if (it == index.end() || nodes[static_cast<size_t>(it->second)].kind != ProcessKind::Act) {
                err("parent-not-act", n.id, "'" + n.id + "' is inside '" + n.parent + "', which is not an act");
                broken = true;
            }
        }
        for (const std::string& need : requiredSettings(n.kind))
            if (!n.settings.contains(need)) err("settings-missing", n.id, "'" + n.id + "' (" + kindName(n.kind) + ") needs \"" + need + "\"");
        if (n.kind == ProcessKind::Needs && n.settings.contains("graph")) {
            // A case-style group: its own dependency graph (docs/DEPENDENCY_GRAPHS.md), checked as it is.
            dep::Graph g;
            std::string why;
            if (!dep::fromJson(n.settings["graph"], g, &why)) {
                err("needs-ok", n.id, "'" + n.id + "': the needs group is not a dependency graph: " + why);
            } else {
                for (const dep::Problem& p : dep::check(g).problems)
                    if (p.severity == dep::Severity::Error) err("needs-ok", n.id, "'" + n.id + "' (needs): " + p.message + (p.fix.empty() ? "" : " " + p.fix));
            }
        }
        if (n.kind == ProcessKind::Generate) {
            // A generated place must keep a rule book, and a book that can fail needs another try.
            if (n.settings.contains("book") && n.settings["book"].is_string()) {
                const std::string book = n.settings["book"].get<std::string>();
                if (!rulebook::findBook(book)) err("generated-ok", n.id, "'" + n.id + "': there is no rule book called '" + book + "'");
                else if (book == "none") err("generated-ok", n.id, "'" + n.id + "' uses the book 'none', which checks nothing: pick a rule book so the place can always be finished");
            }
            if (n.settings.contains("tries") && !(n.settings["tries"].is_number() && n.settings["tries"].get<double>() >= 1.0))
                err("generated-ok", n.id, "'" + n.id + "': tries must be at least 1, or a place that breaks its book is never made again");
        }
        if (n.kind == ProcessKind::Timer && n.settings.contains("seconds") && !(n.settings["seconds"].is_number() && n.settings["seconds"].get<double>() > 0.0))
            err("settings-bad", n.id, "'" + n.id + "': a timer needs seconds above 0");
    }
    for (const ProcessEdge& e : edges) {
        const auto a = index.find(e.from), b = index.find(e.to);
        if (a != index.end() && b != index.end() && nodes[static_cast<size_t>(a->second)].parent != nodes[static_cast<size_t>(b->second)].parent) {
            err("edge-crosses-act", e.from, "an edge from '" + e.from + "' to '" + e.to + "' goes in or out of an act; use the act itself");
            broken = true;
        }
    }
    if (broken) return out;

    // Scopes: the top level and every act.
    std::vector<Scope> scopes;
    {
        std::map<std::string, size_t> at;
        scopes.push_back({ "", {}, {} });
        at[""] = 0;
        for (const ProcessNode& n : nodes)
            if (n.kind == ProcessKind::Act) {
                at[n.id] = scopes.size();
                scopes.push_back({ n.id, {}, {} });
            }
        for (size_t i = 0; i < nodes.size(); ++i) scopes[at[nodes[i].parent]].nodes.push_back(static_cast<int>(i));
        for (size_t i = 0; i < edges.size(); ++i) {
            const int a = index[edges[i].from];
            scopes[at[nodes[static_cast<size_t>(a)].parent]].edges.push_back(static_cast<int>(i));
        }
    }

    for (const Scope& scope : scopes) {
        const std::string where = scope.parent.empty() ? "the diagram" : "act '" + scope.parent + "'";
        // has-start, has-end
        std::vector<int> starts, ends;
        for (int ni : scope.nodes) {
            if (nodes[static_cast<size_t>(ni)].kind == ProcessKind::Start) starts.push_back(ni);
            if (isEnd(nodes[static_cast<size_t>(ni)].kind)) ends.push_back(ni);
        }
        if (scope.nodes.empty()) {
            if (!scope.parent.empty()) err("has-start", scope.parent, where + " is empty: give it a Start and an end");
            else err("has-start", "", "the diagram is empty: add a Start and a Win");
            continue;
        }
        if (starts.empty()) { err("has-start", scope.parent, where + " has no Start"); continue; }
        if (starts.size() > 1) { err("has-start", nodes[static_cast<size_t>(starts[1])].id, where + " has more than one Start"); continue; }
        if (ends.empty()) { err("has-end", scope.parent, where + " has no Win or Lose, so it can never finish"); continue; }

        // Normal edges, by node.
        std::map<int, std::vector<int>> outs, ins, recovers; // node -> edge indices
        for (int ei : scope.edges) {
            const ProcessEdge& e = edges[static_cast<size_t>(ei)];
            const int a = index[e.from], b = index[e.to];
            if (e.recover) recovers[a].push_back(ei);
            else {
                outs[a].push_back(ei);
                ins[b].push_back(ei);
            }
        }

        // path-ends, end-with-way-out, start-with-way-in
        for (int ni : scope.nodes) {
            const ProcessNode& n = nodes[static_cast<size_t>(ni)];
            if (isEnd(n.kind) && !outs[ni].empty()) err("path-ends", n.id, "'" + n.id + "' is an end but has a way out");
            if (!isEnd(n.kind) && outs[ni].empty()) err("path-ends", n.id, "'" + n.id + "' (" + kindName(n.kind) + ") is a dead end: connect it onward, or finish with a Win or Lose");
            if (n.kind == ProcessKind::Start && !ins[ni].empty()) err("path-ends", n.id, "'" + n.id + "': nothing can lead into a Start");
        }

        // reachable (graph walk over normal and recover edges)
        std::set<int> seen;
        std::deque<int> todo{ starts[0] };
        seen.insert(starts[0]);
        while (!todo.empty()) {
            const int a = todo.front();
            todo.pop_front();
            for (const auto* group : { &outs, &recovers })
                if (const auto it = group->find(a); it != group->end())
                    for (int ei : it->second) {
                        const int b = index[edges[static_cast<size_t>(ei)].to];
                        if (seen.insert(b).second) todo.push_back(b);
                    }
        }
        for (int ni : scope.nodes)
            if (!seen.count(ni)) warn("reachable", nodes[static_cast<size_t>(ni)].id, "'" + nodes[static_cast<size_t>(ni)].id + "' can never be reached from the Start");

        // finite: a loop of nodes that never wait for anything repeats inside one moment of play
        {
            // nodes that wait: events, and Acts / Needs / Loop (they take time)
            auto waits = [&](int ni) {
                const ProcessKind k = nodes[static_cast<size_t>(ni)].kind;
                return isEvent(k) || k == ProcessKind::Act || k == ProcessKind::Needs || k == ProcessKind::Loop;
            };
            std::map<int, int> color; // 0 new, 1 on the path, 2 done
            bool reported = false;
            std::vector<int> stack;
            std::function<void(int)> dfs = [&](int a) {
                color[a] = 1;
                if (const auto it = outs.find(a); it != outs.end())
                    for (int ei : it->second) {
                        const int b = index[edges[static_cast<size_t>(ei)].to];
                        if (waits(b)) continue;
                        if (color[b] == 1 && !reported) {
                            err("finite", nodes[static_cast<size_t>(b)].id, "'" + nodes[static_cast<size_t>(b)].id + "' is in a loop that never waits for anything: it would repeat for ever. Put an event (a timer, for example) in the loop");
                            reported = true;
                        } else if (color[b] == 0) dfs(b);
                    }
                color[a] = 2;
            };
            for (int ni : scope.nodes)
                if (!waits(ni) && color[ni] == 0) dfs(ni);
        }

        // recoverable: a step marked canFail needs a way out when it fails
        for (int ni : scope.nodes) {
            const ProcessNode& n = nodes[static_cast<size_t>(ni)];
            const bool canFail = n.settings.is_object() && n.settings.value("canFail", false);
            if (canFail && recovers[ni].empty() && scope.parent.empty())
                err("recoverable", n.id, "'" + n.id + "' can fail but has no Recover path: add one (respawn, reset, back to the entrance)");
            else if (canFail && recovers[ni].empty()) {
                // inside an act: the act's own Recover covers it
                bool covered = false;
                for (const ProcessEdge& e : edges)
                    if (e.recover && e.from == scope.parent) covered = true;
                if (!covered) err("recoverable", n.id, "'" + n.id + "' can fail but neither it nor its act has a Recover path");
            }
        }

        // The state search: workflow-net soundness (van der Aalst 1998). Slots are the normal edges of the scope plus one for the entry.
        Net net;
        std::map<int, int> slotOfEdge;
        for (int ei : scope.edges)
            if (!edges[static_cast<size_t>(ei)].recover) slotOfEdge[ei] = net.slots++;
        const int entry = net.slots++;
        // a Recover edge is a token path too: its own slot
        std::map<int, int> slotOfRecover;
        for (int ei : scope.edges)
            if (edges[static_cast<size_t>(ei)].recover) slotOfRecover[ei] = net.slots++;
        net.slotTo.assign(static_cast<size_t>(net.slots), -1);
        for (const auto& [ei, s] : slotOfEdge) net.slotTo[static_cast<size_t>(s)] = index[edges[static_cast<size_t>(ei)].to];
        for (const auto& [ei, s] : slotOfRecover) net.slotTo[static_cast<size_t>(s)] = index[edges[static_cast<size_t>(ei)].to];
        net.slotTo[static_cast<size_t>(entry)] = starts[0];
        for (int ni : scope.nodes) {
            const ProcessNode& n = nodes[static_cast<size_t>(ni)];
            std::vector<int> inSlots;
            if (n.kind == ProcessKind::Start) inSlots.push_back(entry);
            for (int ei : ins[ni]) inSlots.push_back(slotOfEdge[ei]);
            for (const auto& [ei, s] : slotOfRecover)
                if (index[edges[static_cast<size_t>(ei)].to] == ni) inSlots.push_back(s);
            std::vector<int> outSlots;
            for (int ei : outs[ni]) outSlots.push_back(slotOfEdge[ei]);
            std::vector<std::vector<int>> takes;
            if (n.kind == ProcessKind::All && inSlots.size() > 1) takes.push_back(inSlots); // a join waits for every path
            else
                for (int s : inSlots) takes.push_back({ s });
            for (const std::vector<int>& take : takes) {
                if (isEnd(n.kind) || outSlots.empty()) {
                    net.transitions.push_back({ take, {}, ni });
                } else if (n.kind == ProcessKind::Either || n.kind == ProcessKind::First) {
                    for (int s : outSlots) net.transitions.push_back({ take, { s }, ni });
                } else if (n.kind == ProcessKind::Any) {
                    for (int s : outSlots) net.transitions.push_back({ take, { s }, ni });
                    if (outSlots.size() > 1) net.transitions.push_back({ take, outSlots, ni });
                } else {
                    net.transitions.push_back({ take, outSlots, ni }); // a split to every way (BPMN: more than one way out runs them all)
                }
            }
            // Recover: while a token waits at this step, it can leave by a Recover edge instead
            for (int ei : recovers[ni]) {
                for (int s : inSlots) net.transitions.push_back({ { s }, { slotOfRecover[ei] }, ni });
            }
        }
        // (a Recover edge's slot is taken by the target node's transitions above)

        Marking start(static_cast<size_t>(net.slots), 0);
        start[static_cast<size_t>(entry)] = 1;
        std::unordered_map<std::string, int> id;
        std::vector<Marking> states;
        std::vector<std::vector<int>> succ;
        id[key(start)] = 0;
        states.push_back(start);
        succ.emplace_back();
        bool tooBig = false;
        for (size_t si = 0; si < states.size() && !tooBig; ++si) {
            const Marking m = states[si];
            for (const Net::Transition& t : net.transitions) {
                bool enabled = true;
                for (int s : t.take) enabled = enabled && m[static_cast<size_t>(s)] > 0;
                if (!enabled) continue;
                Marking next = m;
                for (int s : t.take) --next[static_cast<size_t>(s)];
                for (int s : t.give) ++next[static_cast<size_t>(s)];
                int total = 0;
                for (uint8_t c : next) total += c;
                if (total > kMaxTokens) continue; // an unbounded loop of splits: not followed
                const std::string k = key(next);
                auto it = id.find(k);
                if (it == id.end()) {
                    if (states.size() >= maxStates) { tooBig = true; break; }
                    it = id.emplace(k, static_cast<int>(states.size())).first;
                    states.push_back(next);
                    succ.emplace_back();
                }
                succ[si].push_back(it->second);
            }
        }
        if (tooBig) {
            err("too-big", scope.parent, where + " is too big to check (more than " + std::to_string(maxStates) + " states): split it into acts");
            continue;
        }
        // Final: no tokens left. Backwards from the finals; every reachable state must be in that set.
        std::vector<std::vector<int>> pred(states.size());
        for (size_t s = 0; s < states.size(); ++s)
            for (int t : succ[s]) pred[static_cast<size_t>(t)].push_back(static_cast<int>(s));
        std::vector<char> canFinish(states.size(), 0);
        std::deque<int> back;
        for (size_t s = 0; s < states.size(); ++s) {
            bool empty = true;
            for (uint8_t c : states[s]) empty = empty && c == 0;
            if (empty) {
                canFinish[s] = 1;
                back.push_back(static_cast<int>(s));
            }
        }
        while (!back.empty()) {
            const int s = back.front();
            back.pop_front();
            for (int p : pred[static_cast<size_t>(s)])
                if (!canFinish[static_cast<size_t>(p)]) {
                    canFinish[static_cast<size_t>(p)] = 1;
                    back.push_back(p);
                }
        }
        // Report the first stuck state (the nearest to the start, as the search found them in order).
        // (a state with no way on at all says most: where the tokens are waiting)
        size_t stuck = states.size();
        for (size_t s = 0; s < states.size() && stuck == states.size(); ++s)
            if (!canFinish[s] && succ[s].empty()) stuck = s;
        for (size_t s = 0; s < states.size() && stuck == states.size(); ++s)
            if (!canFinish[s]) stuck = s;
        for (size_t s = stuck; s < states.size(); ++s)
            if (!canFinish[s]) {
                std::string who;
                std::string firstNode;
                for (size_t slot = 0; slot < states[s].size(); ++slot)
                    if (states[s][slot] > 0 && net.slotTo[slot] >= 0) {
                        const std::string& nid = nodes[static_cast<size_t>(net.slotTo[slot])].id;
                        if (firstNode.empty()) firstNode = nid;
                        if (who.find("'" + nid + "'") == std::string::npos) who += (who.empty() ? "" : ", ") + std::string("'") + nid + "'";
                    }
                err("sound", firstNode, "the game can get stuck: with tokens waiting at " + who + " no end can be reached. A join may wait for a path that never arrives, or a loop has no way out");
                break;
            }
        // can-win: is a Win ever fired?
        bool hasWin = false;
        for (int ni : ends) hasWin = hasWin || nodes[static_cast<size_t>(ni)].kind == ProcessKind::Win;
        if (hasWin) {
            bool winReached = false;
            for (size_t s = 0; s < states.size() && !winReached; ++s)
                for (const Net::Transition& t : net.transitions)
                    if (nodes[static_cast<size_t>(t.node)].kind == ProcessKind::Win) {
                        bool enabled = true;
                        for (int sl : t.take) enabled = enabled && states[s][static_cast<size_t>(sl)] > 0;
                        if (enabled) {
                            winReached = true;
                            break;
                        }
                    }
            if (!winReached) warn("can-win", scope.parent, where + ": no way of playing reaches a Win");
        }
    }
    return out;
}

bool Process::ok(size_t maxStates) const {
    for (const ProcessProblem& p : validate(maxStates))
        if (p.severity == ProcessSeverity::Error) return false;
    return true;
}

} // namespace khy
