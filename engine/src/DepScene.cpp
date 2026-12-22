#include "khy/DepScene.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <map>

namespace khy::dep {

namespace {

bool hasTag(const SceneThing& t, std::initializer_list<const char*> names) {
    for (const std::string& tag : t.tags)
        for (const char* n : names)
            if (tag == n) return true;
    return false;
}

NodeKind kindOf(const SceneThing& t) {
    if (hasTag(t, { "start" })) return NodeKind::Start;
    if (hasTag(t, { "goal", "exit", "win" })) return NodeKind::Goal;
    if (hasTag(t, { "lock", "locked", "door" })) return NodeKind::Lock;
    if (hasTag(t, { "key" })) return NodeKind::Key;
    if (hasTag(t, { "item", "pickup", "inventory" })) return NodeKind::Item;
    if (hasTag(t, { "button" })) return NodeKind::Button;
    if (hasTag(t, { "puzzle" })) return NodeKind::Puzzle;
    if (hasTag(t, { "slay" })) return NodeKind::Slay;
    if (hasTag(t, { "zone", "area" })) return NodeKind::Area;
    return NodeKind::Task;
}

bool endsGame(const Wire& w) {
    return w.input == "win" || w.input == "finish" || w.input == "complete" || w.to == "game" || w.to == "level";
}

bool startsPlay(NodeKind k) {
    return k == NodeKind::Task || k == NodeKind::Item || k == NodeKind::Key || k == NodeKind::Puzzle || k == NodeKind::Button ||
           k == NodeKind::Area || k == NodeKind::Event || k == NodeKind::Beat || k == NodeKind::Slay;
}

} // namespace

Extracted fromScene(const SceneFacts& facts) {
    Extracted out;
    Graph& g = out.graph;
    g.name = facts.name;

    std::map<std::string, const SceneThing*> byName;
    for (const SceneThing& t : facts.things) byName[t.name] = &t;

    // Which names are in the graph: wired, "needs:"/"unlocks:" named, or carrying a role tag.
    std::vector<std::string> names;
    auto want = [&](const std::string& n) {
        if (n.empty() || n == "game" || n == "level") return;
        if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
    };
    for (const SceneThing& t : facts.things) {
        bool role = false;
        for (const std::string& tag : t.tags) {
            if (tag.rfind("needs:", 0) == 0) { want(tag.substr(6)); role = true; }
            else if (tag.rfind("unlocks:", 0) == 0) { want(tag.substr(8)); role = true; }
        }
        if (role || hasTag(t, { "start", "goal", "exit", "win", "lock", "locked", "door", "key", "item", "pickup", "inventory", "button", "puzzle", "slay", "zone", "area" })) want(t.name);
    }
    for (const Wire& w : facts.wires.wires) {
        want(w.from);
        if (!endsGame(w) || (w.to != "game" && w.to != "level")) want(w.to);
    }

    for (const std::string& n : names) {
        Node node;
        node.id = n;
        auto it = byName.find(n);
        if (it == byName.end()) {
            node.kind = NodeKind::Task;
            out.notes.push_back("'" + n + "' is wired or named by a tag but is not a thing in the scene: kept as a plain step.");
        } else {
            node.kind = kindOf(*it->second);
            node.room = it->second->room;
            node.tags = it->second->tags;
        }
        g.addNode(std::move(node));
    }
    size_t ignored = 0;
    for (const SceneThing& t : facts.things)
        if (g.find(t.name) < 0) ++ignored;
    if (ignored) out.notes.push_back(std::to_string(ignored) + " thing(s) left out: no wire, needs: tag or role tag mentions them.");

    auto link = [&](const std::string& from, const std::string& to) {
        const int a = g.find(from), b = g.find(to);
        if (a < 0 || b < 0 || a == b) return;
        const EdgeKind kind = (g.node(a).kind == NodeKind::Key && g.node(b).kind == NodeKind::Lock) ? EdgeKind::Unlocks : EdgeKind::Needs;
        for (const Edge& e : g.edges())
            if (e.from == a && e.to == b) return;
        g.addEdge(from, to, kind);
    };

    for (const SceneThing& t : facts.things)
        for (const std::string& tag : t.tags) {
            if (tag.rfind("needs:", 0) == 0) link(tag.substr(6), t.name);
            else if (tag.rfind("unlocks:", 0) == 0) link(t.name, tag.substr(8));
        }

    auto goalId = [&]() -> std::string {
        for (const Node& n : g.nodes())
            if (n.kind == NodeKind::Goal) return n.id;
        return {};
    };
    for (const Wire& w : facts.wires.wires) {
        if (endsGame(w)) {
            if (goalId().empty()) {
                Node goal;
                goal.id = "goal";
                goal.kind = NodeKind::Goal;
                goal.label = "End of the level";
                g.addNode(std::move(goal));
            }
            link(w.from, goalId());
            if (w.to != "game" && w.to != "level") link(w.from, w.to);
        } else {
            link(w.from, w.to);
        }
    }

    if (g.start() < 0) {
        Node start;
        start.id = "start";
        start.kind = NodeKind::Start;
        start.label = "Start";
        g.addNode(std::move(start));
    }
    const int s = g.start();
    std::vector<int> hasIn(g.size(), 0);
    for (const Edge& e : g.edges()) hasIn[static_cast<size_t>(e.to)] = 1;
    for (size_t i = 0; i < g.size(); ++i)
        if (static_cast<int>(i) != s && !hasIn[i] && startsPlay(g.node(static_cast<int>(i)).kind))
            g.addEdge(g.node(s).id, g.node(static_cast<int>(i)).id, EdgeKind::Needs);

    bool anyGoal = false;
    for (const Node& n : g.nodes()) anyGoal = anyGoal || n.kind == NodeKind::Goal;
    if (!anyGoal) out.notes.push_back("No goal: tag a thing \"goal\" or wire something to the input \"win\", so the check knows what the player is after.");
    return out;
}

// ---------------------------------------------------------------- tokens

const char* toString(Token t) {
    switch (t) {
    case Token::Done: return "done";
    case Token::Available: return "available";
    case Token::Blocked: return "blocked";
    }
    return "blocked";
}

namespace {

// Needs edges into a node, and walking edges (either way unless one way).
void gather(const Graph& g, int node, std::vector<int>& needs, std::vector<int>& walks) {
    for (int ei : g.in(node)) {
        const Edge& e = g.edges()[static_cast<size_t>(ei)];
        (e.kind == EdgeKind::LeadsTo ? walks : needs).push_back(e.from);
    }
    for (int ei : g.out(node)) {
        const Edge& e = g.edges()[static_cast<size_t>(ei)];
        if (e.kind == EdgeKind::LeadsTo && !e.oneWay) walks.push_back(e.to);
    }
}

bool isDone(const Graph& g, const std::set<std::string>& done, int node) {
    return g.node(node).kind == NodeKind::Start || done.count(g.node(node).id) > 0;
}

} // namespace

std::vector<int> missingNeeds(const Graph& g, const std::set<std::string>& done, int node) {
    std::vector<int> needs, walks, out;
    gather(g, node, needs, walks);
    for (int n : needs)
        if (!isDone(g, done, n)) out.push_back(n);
    if (!walks.empty()) {
        bool any = false;
        for (int w : walks) any = any || isDone(g, done, w);
        if (!any) out.insert(out.end(), walks.begin(), walks.end());
    }
    return out;
}

std::vector<Token> tokenView(const Graph& g, const std::set<std::string>& done) {
    std::vector<Token> out(g.size(), Token::Blocked);
    for (size_t i = 0; i < g.size(); ++i) {
        const int n = static_cast<int>(i);
        if (isDone(g, done, n)) { out[i] = Token::Done; continue; }
        std::vector<int> needs, walks;
        gather(g, n, needs, walks);
        bool ok = true;
        const bool anyOf = g.node(n).any || g.node(n).kind == NodeKind::Or;
        if (!needs.empty()) {
            bool some = false, every = true;
            for (int d : needs) { const bool m = isDone(g, done, d); some = some || m; every = every && m; }
            ok = anyOf ? some : every;
        }
        if (ok && !walks.empty()) {
            bool any = false;
            for (int w : walks) any = any || isDone(g, done, w);
            ok = any;
        }
        if (ok && needs.empty() && walks.empty()) ok = false; // nothing leads here
        out[i] = ok ? Token::Available : Token::Blocked;
    }
    return out;
}

// ---------------------------------------------------------------- play orders

nlohmann::json PlayOrder::toJson() const {
    return nlohmann::json{ { "name", name }, { "steps", steps } };
}

bool PlayOrder::fromJson(const nlohmann::json& data, std::string* error) try {
    if (!data.is_object() || !data.contains("steps") || !data["steps"].is_array()) {
        if (error) *error = "a play order is { \"name\": ..., \"steps\": [ node ids ] }";
        return false;
    }
    name = data.value("name", std::string());
    steps.clear();
    for (const auto& s : data["steps"]) {
        if (!s.is_string()) {
            if (error) *error = "every step is a node id (text)";
            return false;
        }
        steps.push_back(s.get<std::string>());
    }
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

std::string replay(const Graph& g, const PlayOrder& order) {
    std::set<std::string> done;
    for (size_t i = 0; i < order.steps.size(); ++i) {
        const std::string& id = order.steps[i];
        const int n = g.find(id);
        if (n < 0) return "step " + std::to_string(i + 1) + " '" + id + "' is not a node of this graph.";
        const std::vector<Token> view = tokenView(g, done);
        if (view[static_cast<size_t>(n)] == Token::Blocked) {
            std::string why;
            for (int m : missingNeeds(g, done, n)) why += (why.empty() ? "" : ", ") + g.node(m).name();
            return "step " + std::to_string(i + 1) + " '" + g.node(n).name() + "' could not be done yet" +
                   (why.empty() ? std::string(": nothing leads to it.") : ": it waits for " + why + ".");
        }
        done.insert(id);
    }
    const int goal = g.goal();
    if (goal >= 0 && done.count(g.node(goal).id) == 0) return "the order ends before the goal '" + g.node(goal).name() + "' is done.";
    return {};
}

} // namespace khy::dep
