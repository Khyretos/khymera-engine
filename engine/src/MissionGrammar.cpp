// Credit: see khy/MissionGrammar.h.
#include "khy/MissionGrammar.h"

#include "khy/DungeonRules.h"
#include "khy/JsonRead.h"
#include "khy/Log.h"
#include "khy/Random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>

namespace khy::dep::mission {

namespace {

const char* kDefault = R"JSON({
  "name": "three-acts",
  "start": "Dungeon",
  "skills": ["sword", "bow", "bombs", "hookshot", "boomerang", "lantern"],
  "terminals": {
    "Entrance":  { "kind": "start", "label": "Entrance" },
    "Guardian":  { "kind": "slay", "label": "Threshold guardian", "amount": 2, "perLevel": 1, "minutes": 1.0 },
    "Slay":      { "kind": "slay", "label": "Fight {n}", "amount": 2, "perLevel": 1, "minutes": 1.5 },
    "Torches":   { "kind": "puzzle", "label": "Light the torches {n}", "minutes": 2.0 },
    "Plate":     { "kind": "button", "label": "Push the crate onto the plate {n}", "amount": 1, "minutes": 1.5 },
    "Explore":   { "kind": "task", "label": "Explore {n}", "minutes": 1.0 },
    "Hub":       { "kind": "task", "label": "Crossroads {n}", "minutes": 0.3 },
    "Key":       { "kind": "key", "label": "Small key {n}", "minutes": 0.3 },
    "Lock":      { "kind": "lock", "label": "Locked door {n}", "minutes": 0.3 },
    "MidBoss":   { "kind": "slay", "label": "Mid-boss", "amount": 4, "minutes": 3.0 },
    "MidItem":   { "kind": "item", "label": "Tool from the mid-boss", "minutes": 0.3 },
    "BossFight": { "kind": "slay", "label": "Boss fight", "amount": 6, "minutes": 4.0 },
    "Boss":      { "kind": "goal", "label": "The boss falls" },
    "Learn":     { "kind": "task", "label": "Learn the {skill} in a safe room", "minutes": 1.0, "tags": ["skill", "learn"] },
    "Repeat":    { "kind": "task", "label": "Use the {skill} again ({n})", "minutes": 1.0, "tags": ["skill", "repeat"] },
    "Combine":   { "kind": "task", "label": "Use the {skill} together with the {prev}", "minutes": 1.5, "tags": ["skill", "combine"] },
    "Prove":     { "kind": "slay", "label": "Prove the {skill} against a foe", "amount": 2, "perLevel": 1, "minutes": 1.5, "tags": ["skill", "test"] }
  },
  "rules": [
    { "name": "dungeon-small", "lhs": "Dungeon", "maxTarget": 25,
      "nodes": ["Entrance", {"symbol": "Guardian", "level": "0"}, {"symbol": "Lesson", "level": "0"}, {"symbol": "Act", "level": "0"}, {"symbol": "BossFight", "level": "0"}, "Boss"],
      "edges": [[0,1],[1,2],[2,3],[3,4],[4,5]] },
    { "name": "dungeon", "lhs": "Dungeon", "minTarget": 26,
      "nodes": ["Entrance", {"symbol": "Guardian", "level": "0"}, {"symbol": "Lesson", "level": "0"}, {"symbol": "Act", "level": "0"},
                {"symbol": "MidBoss", "level": "1"}, {"symbol": "MidItem", "level": "1"}, {"symbol": "Lesson", "level": "1"}, {"symbol": "Act", "level": "1"},
                {"symbol": "Act", "level": "2"}, {"symbol": "BossFight", "level": "2"}, "Boss"],
      "edges": [[0,1],[1,2],[2,3],[3,4],[4,5],[5,6],[6,7],[7,8],[8,9],[9,10], [5,9]] },
    { "name": "lesson-first", "lhs": "Lesson", "maxSkills": 0, "newSkill": true,
      "nodes": ["Learn", "Repeat", "Repeat", "Prove"], "edges": [[0,1],[1,2],[2,3]] },
    { "name": "lesson-next", "lhs": "Lesson", "minSkills": 1, "newSkill": true,
      "nodes": ["Learn", "Repeat", "Repeat", "Combine", "Prove"], "edges": [[0,1],[1,2],[2,3],[3,4]] },
    { "name": "act-task", "lhs": "Act", "weight": 2, "nodes": ["Task"] },
    { "name": "act-chain", "lhs": "Act", "weight": 3, "grow": true, "nodes": ["Task", "Act"], "edges": [[0,1]] },
    { "name": "act-key-lock", "lhs": "Act", "weight": 2, "grow": true,
      "nodes": ["Hub", "Task", "Key", "Lock", "Act"],
      "edges": [ {"from": 0, "to": 1, "kind": "needs"}, {"from": 1, "to": 2, "kind": "needs", "tight": true},
                 {"from": 2, "to": 3, "kind": "unlocks"}, {"from": 0, "to": 3, "kind": "needs"}, {"from": 3, "to": 4, "kind": "needs"} ],
      "entry": [0], "exit": [4] },
    { "name": "task-slay", "lhs": "Task", "weight": 3, "nodes": ["Slay"] },
    { "name": "task-torches", "lhs": "Task", "weight": 1, "nodes": ["Torches"] },
    { "name": "task-plate", "lhs": "Task", "weight": 1, "nodes": ["Plate"] },
    { "name": "task-explore", "lhs": "Task", "weight": 1, "nodes": ["Explore"] }
  ]
})JSON";

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void replaceAll(std::string& s, const std::string& what, const std::string& with) {
    for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + with.size())) s.replace(at, what.size(), with);
}

// Working graph while rewriting.
struct WNode {
    std::string symbol, label;
    int level = 0;
    bool alive = true;
};
struct WEdge {
    int from, to;
    EdgeKind kind;
    bool tight;
    bool alive = true;
};

bool parseLevel(const std::string& text, int inherit, int& out) {
    if (text == "inherit" || text.empty()) { out = inherit; return true; }
    try {
        size_t used = 0;
        const int v = std::stoi(text, &used);
        if (used != text.size()) return false;
        out = (text[0] == '+') ? inherit + v : v;
        return true;
    } catch (...) { return false; }
}

} // namespace

bool Grammar::nonTerminal(const std::string& symbol) const {
    for (const Rule& r : rules) if (r.lhs == symbol) return true;
    return false;
}

bool fromJson(const nlohmann::json& d, Grammar& out, std::string* error) try {
    auto fail = [&](const std::string& why) { if (error) *error = why; return false; };
    if (!d.is_object()) return fail("a grammar is an object {start, terminals, rules}");
    Grammar g;
    g.name = d.value("name", std::string());
    g.start = d.value("start", std::string("Dungeon"));
    if (d.contains("skills") && d["skills"].is_array()) for (const auto& s : d["skills"]) g.skills.push_back(s.get<std::string>());
    if (d.contains("terminals") && d["terminals"].is_object()) {
        for (const auto& [sym, t] : d["terminals"].items()) {
            Terminal term;
            term.kind = t.value("kind", std::string("task"));
            term.label = t.value("label", std::string());
            term.amount = t.value("amount", 0);
            term.perLevel = t.value("perLevel", 0);
            term.minutes = t.value("minutes", 0.0f);
            if (t.contains("tags") && t["tags"].is_array()) for (const auto& x : t["tags"]) term.tags.push_back(x.get<std::string>());
            g.terminals[sym] = term;
        }
    }
    if (!d.contains("rules") || !d["rules"].is_array()) return fail("a grammar needs a list of rules");
    for (const auto& r : d["rules"]) {
        Rule rule;
        rule.name = r.value("name", std::string());
        rule.lhs = r.value("lhs", std::string());
        if (rule.lhs.empty()) return fail("rule '" + rule.name + "': the left side (lhs) is empty");
        rule.weight = r.value("weight", 1.0f);
        rule.grow = r.value("grow", false);
        rule.newSkill = r.value("newSkill", false);
        rule.minSkills = r.value("minSkills", 0);
        rule.maxSkills = r.value("maxSkills", -1);
        rule.minLevel = r.value("minLevel", 0);
        rule.maxLevel = r.value("maxLevel", 99);
        rule.minTarget = r.value("minTarget", 0);
        rule.maxTarget = r.value("maxTarget", 1000000);
        if (!r.contains("nodes") || !r["nodes"].is_array() || r["nodes"].empty()) return fail("rule '" + rule.name + "': it needs nodes");
        for (const auto& n : r["nodes"]) {
            RhsNode node;
            if (n.is_string()) node.symbol = n.get<std::string>();
            else if (n.is_object()) {
                node.symbol = n.value("symbol", std::string());
                node.level = n.value("level", std::string("inherit"));
                node.label = n.value("label", std::string());
            }
            if (node.symbol.empty()) return fail("rule '" + rule.name + "': a node without a symbol");
            rule.nodes.push_back(node);
        }
        if (r.contains("edges") && r["edges"].is_array()) {
            for (const auto& e : r["edges"]) {
                RhsEdge edge;
                if (e.is_array() && e.size() >= 2) { edge.from = e[0].get<int>(); edge.to = e[1].get<int>(); }
                else if (e.is_object()) {
                    edge.from = e.value("from", -1);
                    edge.to = e.value("to", -1);
                    edge.tight = e.value("tight", false);
                    if (e.contains("kind") && !parseEdgeKind(e["kind"].get<std::string>(), edge.kind))
                        return fail("rule '" + rule.name + "': unknown edge kind '" + e["kind"].get<std::string>() + "'");
                } else return fail("rule '" + rule.name + "': an edge is [from, to] or {from, to, kind, tight}");
                rule.edges.push_back(edge);
            }
        }
        for (const char* key : {"entry", "exit"}) {
            if (!r.contains(key)) continue;
            for (const auto& i : r[key]) (std::string(key) == "entry" ? rule.entry : rule.exit).push_back(i.get<int>());
        }
        g.rules.push_back(std::move(rule));
    }
    out = std::move(g);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

nlohmann::json toJson(const Grammar& g) {
    nlohmann::json j;
    j["name"] = g.name;
    j["start"] = g.start;
    j["skills"] = g.skills;
    nlohmann::json terms = nlohmann::json::object();
    for (const auto& [sym, t] : g.terminals) {
        nlohmann::json x = {{"kind", t.kind}, {"label", t.label}};
        if (t.amount) x["amount"] = t.amount;
        if (t.perLevel) x["perLevel"] = t.perLevel;
        if (t.minutes > 0) x["minutes"] = t.minutes;
        if (!t.tags.empty()) x["tags"] = t.tags;
        terms[sym] = x;
    }
    j["terminals"] = terms;
    nlohmann::json rules = nlohmann::json::array();
    for (const Rule& r : g.rules) {
        nlohmann::json x = {{"name", r.name}, {"lhs", r.lhs}, {"weight", r.weight}};
        if (r.grow) x["grow"] = true;
        if (r.newSkill) x["newSkill"] = true;
        if (r.minSkills) x["minSkills"] = r.minSkills;
        if (r.maxSkills >= 0) x["maxSkills"] = r.maxSkills;
        if (r.minTarget) x["minTarget"] = r.minTarget;
        if (r.maxTarget < 1000000) x["maxTarget"] = r.maxTarget;
        nlohmann::json nodes = nlohmann::json::array();
        for (const RhsNode& n : r.nodes) nodes.push_back({{"symbol", n.symbol}, {"level", n.level}});
        x["nodes"] = nodes;
        nlohmann::json edges = nlohmann::json::array();
        for (const RhsEdge& e : r.edges) edges.push_back({{"from", e.from}, {"to", e.to}, {"kind", toString(e.kind)}, {"tight", e.tight}});
        x["edges"] = edges;
        if (!r.entry.empty()) x["entry"] = r.entry;
        if (!r.exit.empty()) x["exit"] = r.exit;
        rules.push_back(x);
    }
    j["rules"] = rules;
    return j;
}

const Grammar& defaultGrammar() {
    static const Grammar g = [] {
        Grammar out;
        std::string why;
        if (!fromJson(nlohmann::json::parse(kDefault), out, &why)) log::get("Mission")->error("the built-in grammar does not load: {}", why);
        return out;
    }();
    return g;
}

std::vector<std::string> validate(const Grammar& g) {
    std::vector<std::string> bad;
    if (!g.nonTerminal(g.start)) bad.push_back("the start symbol '" + g.start + "' has no rule");
    for (const auto& [sym, t] : g.terminals) {
        NodeKind k;
        if (!parseNodeKind(t.kind, k)) bad.push_back("terminal '" + sym + "': unknown node kind '" + t.kind + "'");
        if (g.nonTerminal(sym)) bad.push_back("'" + sym + "' is both a terminal and has a rule");
    }
    std::map<std::string, std::set<std::string>> endsVia; // non-terminal -> non-terminals its non-grow rules use
    for (const Rule& r : g.rules) {
        const int n = static_cast<int>(r.nodes.size());
        for (const RhsNode& node : r.nodes)
            if (!g.nonTerminal(node.symbol) && !g.terminals.count(node.symbol))
                bad.push_back("rule '" + r.name + "': '" + node.symbol + "' has neither a rule nor a terminal entry");
        for (const RhsEdge& e : r.edges)
            if (e.from < 0 || e.to < 0 || e.from >= n || e.to >= n || e.from == e.to) bad.push_back("rule '" + r.name + "': an edge names a node that is not there");
        for (int i : r.entry) if (i < 0 || i >= n) bad.push_back("rule '" + r.name + "': an entry is not a node");
        for (int i : r.exit) if (i < 0 || i >= n) bad.push_back("rule '" + r.name + "': an exit is not a node");
        if (!r.grow) for (const RhsNode& node : r.nodes) if (g.nonTerminal(node.symbol)) endsVia[r.lhs].insert(node.symbol);
    }
    for (const Rule& r : g.rules) endsVia[r.lhs]; // make sure every non-terminal has a key
    // Every non-terminal needs a rule that does not grow, and the non-growing rules must not loop.
    for (const auto& [sym, uses] : endsVia) {
        (void)uses;
        bool any = false;
        for (const Rule& r : g.rules) any = any || (r.lhs == sym && !r.grow);
        if (!any) bad.push_back("'" + sym + "' has no rule without grow, so it can never end");
    }
    std::map<std::string, int> state; // 0 new, 1 in progress, 2 done
    std::function<bool(const std::string&)> loops = [&](const std::string& s) {
        state[s] = 1;
        for (const std::string& t : endsVia[s]) {
            if (state[t] == 1) return true;
            if (state[t] == 0 && loops(t)) return true;
        }
        state[s] = 2;
        return false;
    };
    for (const auto& [sym, uses] : endsVia) {
        (void)uses;
        if (state[sym] == 0 && loops(sym)) { bad.push_back("rules without grow loop through '" + sym + "', so it may never end"); break; }
    }
    return bad;
}

int targetFor(const std::string& tier, int players) {
    const int p = std::clamp(players, 1, 8);
    if (const gen::rules::Tier* t = gen::rules::findTier(tier)) return gen::rules::roomsFor(*t, p) * 4; // about four steps a room [theory]
    return static_cast<int>(std::lround(24.0 * (1.0 + 0.35 * (p - 1))));
}

namespace {

struct Run {
    const Grammar& g;
    const Options& o;
    Rng rng;
    int target = 0;
    std::vector<WNode> nodes;
    std::vector<WEdge> edges;
    std::vector<std::string> skills; // taught so far
    std::vector<std::string> log;
    std::string error;

    Run(const Grammar& grammar, const Options& options, uint64_t seed, int tgt) : g(grammar), o(options), rng(seed), target(tgt) {}

    int alive() const { int n = 0; for (const WNode& w : nodes) if (w.alive) ++n; return n; }

    const Rule* pick(const WNode& node, bool over, bool relax) {
        std::vector<const Rule*> ok;
        float total = 0.0f;
        for (const Rule& r : g.rules) {
            if (r.lhs != node.symbol) continue;
            if (over && r.grow) continue;
            if (!relax) {
                const int s = static_cast<int>(skills.size());
                if (s < r.minSkills || (r.maxSkills >= 0 && s > r.maxSkills)) continue;
                if (node.level < r.minLevel || node.level > r.maxLevel) continue;
                if (target < r.minTarget || target > r.maxTarget) continue;
            }
            ok.push_back(&r);
            total += std::max(0.0f, r.weight);
        }
        if (ok.empty()) return nullptr;
        if (!over) {
            // Under the size asked for, a symbol that can grow does: otherwise the acts end by chance
            // (a branching process) long before the tier's size is reached.
            std::vector<const Rule*> growing;
            for (const Rule* r : ok) if (r->grow) growing.push_back(r);
            if (!growing.empty()) {
                ok = growing;
                total = 0.0f;
                for (const Rule* r : ok) total += std::max(0.0f, r->weight);
            }
        }
        float at = static_cast<float>(rng.below(100000)) / 100000.0f * total;
        for (const Rule* r : ok) {
            at -= std::max(0.0f, r->weight);
            if (at < 0.0f) return r;
        }
        return ok.back();
    }

    bool apply(int at, const Rule& r) {
        const WNode old = nodes[static_cast<size_t>(at)];
        std::string skill, prev;
        if (r.newSkill) {
            prev = skills.empty() ? std::string("nothing") : skills.back();
            const size_t k = skills.size();
            skill = g.skills.empty() ? "skill " + std::to_string(k + 1) : g.skills[k % g.skills.size()];
            skills.push_back(skill);
        } else if (!skills.empty()) {
            skill = skills.back();
            prev = skills.size() > 1 ? skills[skills.size() - 2] : "nothing";
        }
        std::vector<int> made;
        for (const RhsNode& n : r.nodes) {
            WNode w;
            w.symbol = n.symbol;
            if (!parseLevel(n.level, old.level, w.level)) { error = "rule '" + r.name + "': bad level '" + n.level + "'"; return false; }
            auto t = g.terminals.find(n.symbol);
            w.label = !n.label.empty() ? n.label : (t != g.terminals.end() ? t->second.label : n.symbol);
            replaceAll(w.label, "{skill}", skill);
            replaceAll(w.label, "{prev}", prev);
            made.push_back(static_cast<int>(nodes.size()));
            nodes.push_back(w);
        }
        std::vector<int> entry = r.entry, exit = r.exit;
        if (entry.empty()) entry = {0};
        if (exit.empty()) exit = {static_cast<int>(r.nodes.size()) - 1};
        std::vector<WEdge> in, out;
        for (WEdge& e : edges) {
            if (!e.alive) continue;
            if (e.to == at) { in.push_back(e); e.alive = false; }
            else if (e.from == at) { out.push_back(e); e.alive = false; }
        }
        nodes[static_cast<size_t>(at)].alive = false;
        for (const RhsEdge& e : r.edges) edges.push_back({made[static_cast<size_t>(e.from)], made[static_cast<size_t>(e.to)], e.kind, e.tight});
        for (const WEdge& e : in) for (int x : entry) edges.push_back({e.from, made[static_cast<size_t>(x)], e.kind, e.tight});
        for (const WEdge& e : out) for (int y : exit) edges.push_back({made[static_cast<size_t>(y)], e.to, e.kind, e.tight});
        log.push_back(r.name);
        return true;
    }

    bool expand() {
        WNode start;
        start.symbol = g.start;
        nodes.push_back(start);
        for (int guard = 0; guard < 4000; ++guard) {
            int at = -1;
            for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].alive && g.nonTerminal(nodes[i].symbol)) { at = static_cast<int>(i); break; }
            if (at < 0) return true;
            const bool over = alive() >= target;
            const Rule* r = pick(nodes[static_cast<size_t>(at)], over, false);
            if (!r) r = pick(nodes[static_cast<size_t>(at)], true, true);
            if (!r) { error = "no rule fits '" + nodes[static_cast<size_t>(at)].symbol + "'"; return false; }
            if (!apply(at, *r)) return false;
        }
        error = "the grammar did not end";
        return false;
    }
};

} // namespace

Mission generate(const Grammar& grammar, const Options& options) {
    Mission m;
    const std::vector<std::string> bad = validate(grammar);
    if (!bad.empty()) {
        m.error = "the grammar is not valid: " + bad.front();
        return m;
    }
    const int players = std::clamp(options.players, 1, 8);
    const int target = options.target > 0 ? options.target : targetFor(options.tier, players);
    for (int attempt = 0; attempt < std::max(1, options.tries); ++attempt) {
        m.attempts = attempt + 1;
        Run run(grammar, options, options.seed + static_cast<uint64_t>(attempt) * 0x9e3779b9ull, target);
        if (!run.expand()) { m.error = run.error; continue; }
        // Ids and numbers in creation order.
        Graph graph;
        graph.name = grammar.name.empty() ? "mission" : grammar.name;
        graph.players = players;
        std::map<std::string, int> counter;
        std::vector<std::string> ids(run.nodes.size());
        int maxLevel = 0;
        std::vector<int> levelOf(run.nodes.size(), 0);
        for (size_t i = 0; i < run.nodes.size(); ++i) {
            const WNode& w = run.nodes[i];
            if (!w.alive) continue;
            const Terminal& t = grammar.terminals.at(w.symbol);
            Node node;
            if (!parseNodeKind(t.kind, node.kind)) log::get("Mission")->warn("terminal {} has the unknown kind \"{}\"", w.symbol, t.kind); // the node keeps its default kind
            const int n = ++counter[w.symbol];
            node.id = node.kind == NodeKind::Start ? "start" : lower(w.symbol) + "-" + std::to_string(n);
            node.label = w.label;
            replaceAll(node.label, "{n}", std::to_string(n));
            if (node.kind == NodeKind::Slay) {
                const double scale = 1.0 + 0.5 * (players - 1);
                node.amount = std::max(1, static_cast<int>(std::lround((t.amount + t.perLevel * w.level) * scale)));
            } else {
                node.amount = t.amount;
            }
            node.minutes = t.minutes * (1.0f + 0.1f * static_cast<float>(w.level));
            node.tags = t.tags;
            node.tags.push_back("level:" + std::to_string(w.level));
            node.act = "Act " + std::to_string(w.level + 1);
            ids[i] = node.id;
            levelOf[i] = w.level;
            maxLevel = std::max(maxLevel, w.level);
            graph.addNode(node);
        }
        m.levels = maxLevel + 1;
        for (const WEdge& e : run.edges) {
            if (!e.alive || ids[static_cast<size_t>(e.from)].empty() || ids[static_cast<size_t>(e.to)].empty()) continue;
            graph.addEdge(ids[static_cast<size_t>(e.from)], ids[static_cast<size_t>(e.to)], e.kind);
            if (e.tight) m.tight.insert({ids[static_cast<size_t>(e.from)], ids[static_cast<size_t>(e.to)]});
        }
        if (players >= 2) {
            // One optional co-op chest an act, hanging off a step of that act; the goal never waits for it.
            for (int lv = 0; lv <= maxLevel; ++lv) {
                std::vector<size_t> cand;
                for (size_t i = 0; i < run.nodes.size(); ++i) {
                    if (!run.nodes[i].alive || levelOf[i] != lv) continue;
                    const NodeKind k = graph.node(graph.find(ids[i])).kind;
                    bool guardsKey = false; // a test with a key behind it stays a dead end, nothing hangs off it
                    for (const auto& t : m.tight) guardsKey = guardsKey || t.first == ids[i];
                    bool beforeGoal = false; // the boss room stays closed: the chest does not hang off the fight before it
                    for (int e : graph.out(graph.find(ids[i]))) beforeGoal = beforeGoal || graph.node(graph.edges()[static_cast<size_t>(e)].to).kind == NodeKind::Goal;
                    if (!guardsKey && !beforeGoal && (k == NodeKind::Task || k == NodeKind::Slay || k == NodeKind::Puzzle || k == NodeKind::Button)) cand.push_back(i);
                }
                if (cand.empty()) continue;
                Node chest;
                chest.id = "coop-chest-" + std::to_string(lv + 1);
                chest.kind = NodeKind::Task;
                chest.label = "Co-op chest (two players)";
                chest.minPlayers = 2;
                chest.optional = true;
                chest.minutes = 0.5f;
                chest.act = "Act " + std::to_string(lv + 1);
                chest.tags = {"coop", "level:" + std::to_string(lv)};
                graph.addNode(chest);
                graph.addEdge(ids[cand[run.rng.below(static_cast<uint32_t>(cand.size()))]], chest.id, EdgeKind::Needs);
            }
        }
        // Side rooms (forks): optional dead ends hung off the steps of each act, so the way to the boss is not the only way to go.
        for (int lv = 0; lv <= maxLevel && options.sideRooms > 0; ++lv) {
            std::vector<size_t> cand;
            for (size_t i = 0; i < run.nodes.size(); ++i) {
                if (!run.nodes[i].alive || levelOf[i] != lv) continue;
                const NodeKind k = graph.node(graph.find(ids[i])).kind;
                bool guardsKey = false;
                for (const auto& t : m.tight) guardsKey = guardsKey || t.first == ids[i];
                bool beforeGoal = false;
                for (int e : graph.out(graph.find(ids[i]))) beforeGoal = beforeGoal || graph.node(graph.edges()[static_cast<size_t>(e)].to).kind == NodeKind::Goal;
                // A room has four sides, one of them the way in: never more than two ways out of a step (its next step and a side room).
                if (graph.out(graph.find(ids[i])).size() >= 2) continue;
                if (!guardsKey && !beforeGoal && (k == NodeKind::Task || k == NodeKind::Slay || k == NodeKind::Puzzle || k == NodeKind::Button)) cand.push_back(i);
            }
            if (cand.empty()) continue;
            for (int n = 0; n < options.sideRooms; ++n) {
                Node side;
                side.id = "side-room-" + std::to_string(lv + 1) + "-" + std::to_string(n + 1);
                side.kind = NodeKind::Task;
                side.label = "Side room (a chest off the way)";
                side.optional = true;
                side.minutes = 0.5f;
                side.act = "Act " + std::to_string(lv + 1);
                side.tags = {"side", "level:" + std::to_string(lv)};
                graph.addNode(side);
                const size_t pick = run.rng.below(static_cast<uint32_t>(cand.size()));
                graph.addEdge(ids[cand[pick]], side.id, EdgeKind::Needs);
                cand.erase(cand.begin() + static_cast<std::ptrdiff_t>(pick)); // one side room a step
                if (cand.empty()) break;
            }
        }
        const Report rep = check(graph);
        if (!rep.ok) {
            std::string why = "check failed";
            for (const Problem& p : rep.problems) if (p.severity == Severity::Error) { why = p.code + ": " + p.message; break; }
            m.error = why;
            continue;
        }
        m.ok = true;
        m.graph = std::move(graph);
        m.report = rep;
        m.log = run.log;
        m.error.clear();
        return m;
    }
    return m;
}

} // namespace khy::dep::mission
