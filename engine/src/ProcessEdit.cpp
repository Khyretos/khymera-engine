// Credit: see khy/ProcessEdit.h.
#include "khy/Isolation.h"
#include "khy/ProcessEdit.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace khy {

using nlohmann::json;

ProcessDrawing layoutProcess(const Process& p, const std::string& scope) {
    ProcessDrawing d;
    std::vector<const ProcessNode*> nodes;
    std::map<std::string, int> index;
    for (const ProcessNode& n : p.nodes)
        if (n.parent == scope) {
            index[n.id] = static_cast<int>(nodes.size());
            nodes.push_back(&n);
        }
    const int n = static_cast<int>(nodes.size());
    if (n == 0) return d;
    bool saved = true;
    for (const ProcessNode* node : nodes) saved = saved && p.layout.count(node->id);
    if (saved) {
        d.fromLayout = true;
        float maxX = 0, maxY = 0;
        for (const ProcessNode* node : nodes) {
            const glm::vec2 at = p.layout.at(node->id);
            d.pos[node->id] = at;
            maxX = std::max(maxX, at.x);
            maxY = std::max(maxY, at.y);
        }
        d.layers = static_cast<int>(maxX) + 1;
        d.rows = maxY + 1.0f;
        return d;
    }
    std::vector<std::vector<int>> out(static_cast<size_t>(n)), in(static_cast<size_t>(n));
    for (const ProcessEdge& e : p.edges) {
        const auto a = index.find(e.from), b = index.find(e.to);
        if (a == index.end() || b == index.end() || a->second == b->second) continue;
        out[static_cast<size_t>(a->second)].push_back(b->second);
    }
    // Drop the edges that go back (a loop), so every node gets a layer: a depth-first walk from the Starts, then from what is left.
    std::vector<int> colour(static_cast<size_t>(n), 0);
    std::set<std::pair<int, int>> back;
    std::vector<int> order;
    auto walk = [&](auto&& self, int u) -> void {
        colour[static_cast<size_t>(u)] = 1;
        for (int v : out[static_cast<size_t>(u)]) {
            if (colour[static_cast<size_t>(v)] == 1) back.insert({ u, v });
            else if (colour[static_cast<size_t>(v)] == 0) self(self, v);
        }
        colour[static_cast<size_t>(u)] = 2;
        order.push_back(u); // finished: reverse of this is a topological order of what is left
    };
    for (int i = 0; i < n; ++i)
        if (nodes[static_cast<size_t>(i)]->kind == ProcessKind::Start && colour[static_cast<size_t>(i)] == 0) walk(walk, i);
    for (int i = 0; i < n; ++i)
        if (colour[static_cast<size_t>(i)] == 0) walk(walk, i);
    std::reverse(order.begin(), order.end());
    std::vector<int> layer(static_cast<size_t>(n), 0);
    for (int u : order)
        for (int v : out[static_cast<size_t>(u)])
            if (!back.count({ u, v })) {
                layer[static_cast<size_t>(v)] = std::max(layer[static_cast<size_t>(v)], layer[static_cast<size_t>(u)] + 1);
                in[static_cast<size_t>(v)].push_back(u);
            }
    int layers = 0;
    for (int l : layer) layers = std::max(layers, l + 1);
    // Rows: layer by layer, each node's place follows the average row of what leads into it.
    std::vector<std::vector<int>> byLayer(static_cast<size_t>(layers));
    for (int i = 0; i < n; ++i) byLayer[static_cast<size_t>(layer[static_cast<size_t>(i)])].push_back(i);
    std::vector<float> row(static_cast<size_t>(n), 0.0f);
    size_t widest = 0;
    for (const auto& l : byLayer) widest = std::max(widest, l.size());
    for (size_t li = 0; li < byLayer.size(); ++li) {
        std::vector<int>& l = byLayer[li];
        auto bary = [&](int u) {
            const std::vector<int>& from = in[static_cast<size_t>(u)];
            if (from.empty()) return -1.0f;
            float s = 0;
            for (int f : from) s += row[static_cast<size_t>(f)];
            return s / static_cast<float>(from.size());
        };
        std::stable_sort(l.begin(), l.end(), [&](int a, int b) {
            const float x = bary(a), y = bary(b);
            return x != y ? x < y : a < b;
        });
        const float pad = static_cast<float>(widest - l.size()) * 0.5f;
        for (size_t k = 0; k < l.size(); ++k) row[static_cast<size_t>(l[k])] = pad + static_cast<float>(k);
    }
    for (int i = 0; i < n; ++i) d.pos[nodes[static_cast<size_t>(i)]->id] = glm::vec2(static_cast<float>(layer[static_cast<size_t>(i)]), row[static_cast<size_t>(i)]);
    d.layers = layers;
    d.rows = static_cast<float>(widest);
    return d;
}

namespace {

std::string text(const json& s, const char* key) { return s.contains(key) && s[key].is_string() ? s[key].get<std::string>() : std::string(); }
std::string number(const json& s, const char* key, double fallback = 0.0) {
    const double v = s.contains(key) && s[key].is_number() ? s[key].get<double>() : fallback;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
}

json defaultSettings(ProcessKind k) {
    json s = json::object();
    for (const std::string& need : requiredSettings(k)) s[need] = "";
    switch (k) {
    case ProcessKind::Timer: s["seconds"] = 30; break;
    case ProcessKind::Collect: s["count"] = 3; break;
    case ProcessKind::Generate: s["tries"] = 3; break;
    default: break;
    }
    return s;
}

std::string unused(const Process& p, const std::string& stem) {
    for (int i = 1;; ++i) {
        const std::string id = i == 1 && stem == "start" ? stem : stem + std::to_string(i);
        if (!p.find(id)) return id;
    }
}

} // namespace

std::string describeNode(const ProcessNode& n, bool kids) {
    const json& s = n.settings;
    const std::string name = kindName(n.kind);
    auto with = [&](const std::string& what) { return what.empty() ? name : name + " " + what; };
    switch (n.kind) {
    case ProcessKind::Start: return kids ? "Start" : "start";
    case ProcessKind::Win: return kids ? "You win!" : "win";
    case ProcessKind::Lose: return kids ? "You lose" : "lose";
    case ProcessKind::Area: return kids ? "Go to " + (text(s, "zone").empty() ? "a place" : text(s, "zone")) : with(text(s, "zone"));
    case ProcessKind::Collect: return kids ? "Get " + number(s, "count", 1) + " " + text(s, "item") : with(number(s, "count", 1) + " " + text(s, "item"));
    case ProcessKind::Defeat: return kids ? "Beat " + text(s, "group") : with(text(s, "group"));
    case ProcessKind::Destroy:
        if (s.contains("percent")) return kids ? "Break " + number(s, "percent") + "% of " + text(s, "of") : with(number(s, "percent") + "% of " + text(s, "of"));
        return kids ? "Break " + number(s, "count", 1) + " " + text(s, "of") : with(number(s, "count", 1) + " " + text(s, "of"));
    case ProcessKind::Timer: return kids ? "Wait " + number(s, "seconds") + " seconds" : with(number(s, "seconds") + " s");
    case ProcessKind::Message: return kids ? "Wait for " + text(s, "name") : with(text(s, "name"));
    case ProcessKind::Do: return kids ? "Do " + text(s, "call") : with(text(s, "call"));
    case ProcessKind::Generate: return kids ? "Make " + text(s, "what") : with(text(s, "what"));
    case ProcessKind::Camera: return kids ? "Camera: " + text(s, "mode") : with(text(s, "mode"));
    case ProcessKind::Rule: return with(text(s, "rule"));
    case ProcessKind::Table: return with(text(s, "rows"));
    case ProcessKind::Either: return kids ? "Choose one way" : "either";
    case ProcessKind::All: return kids ? "Do all of these" : "all";
    case ProcessKind::Any: return kids ? "Any of these" : "any";
    case ProcessKind::First: return kids ? "Whichever is first" : "first";
    case ProcessKind::Act: return kids ? "Part: " + n.id : "act " + n.id;
    case ProcessKind::Needs: return kids ? "Needs" : "needs";
    case ProcessKind::Loop: return kids ? "Repeat" : with(text(s, "until"));
    }
    return name;
}

ProcessEdit::ProcessEdit() { reset(); }

void ProcessEdit::reset(const std::string& name) {
    m_process = Process{};
    m_process.name = name;
    ProcessNode s, w;
    s.id = "start";
    s.kind = ProcessKind::Start;
    w.id = "win";
    w.kind = ProcessKind::Win;
    m_process.nodes = { s, w };
    m_process.edges.push_back({ "start", "win", false, {}, {} });
    m_undo.clear();
    m_redo.clear();
    m_changed = false;
    touched();
}

bool ProcessEdit::load(const json& j, std::string* error) {
    Process p;
    if (!Process::fromJson(j, p, error)) return false;
    m_process = std::move(p);
    m_undo.clear();
    m_redo.clear();
    m_changed = false;
    touched();
    return true;
}

bool ProcessEdit::sample(const std::string& name) {
    auto node = [](const char* id, const char* kind, json settings = json::object()) {
        settings["id"] = id;
        settings["kind"] = kind;
        return settings;
    };
    auto way = [](const char* a, const char* b, bool recover = false) {
        json e = { { "from", a }, { "to", b } };
        if (recover) e["recover"] = true;
        return e;
    };
    json nodes = json::array(), edges = json::array();
    if (name == "good") {
        nodes = json::array({ node("start", "start"), node("race", "first"), node("clock", "timer", { { "seconds", 120 } }), node("late", "lose"),
                              node("split", "all"), node("coins", "collect", { { "item", "coin" }, { "count", 5 } }),
                              node("exit", "area", { { "zone", "exit" } }), node("join", "all"), node("win", "win") });
        edges = json::array({ way("start", "race"), way("race", "clock"), way("clock", "late"), way("race", "split"), way("split", "coins"), way("split", "exit"),
                              way("coins", "join"), way("exit", "join"), way("join", "win") });
    } else if (name == "broken") {
        nodes = json::array({ node("start", "start"), node("pick", "either"), node("coins", "collect", { { "item", "coin" }, { "count", 5 } }),
                              node("exit", "area", { { "zone", "exit" } }), node("join", "all"), node("win", "win") });
        edges = json::array({ way("start", "pick"), way("pick", "coins"), way("pick", "exit"), way("coins", "join"), way("exit", "join"), way("join", "win") });
    } else {
        return false;
    }
    return load({ { "gpmn", 1 }, { "name", name == "good" ? "Coins and the exit" : "A join that never arrives" }, { "process", { { "nodes", nodes }, { "edges", edges } } } });
}

bool ProcessEdit::open(const std::string& file, std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = file + ": can't open";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    const json j = json::parse(ss.str(), nullptr, false);
    if (j.is_discarded()) {
        if (error) *error = file + ": not valid JSON";
        return false;
    }
    return load(j, error);
}

bool ProcessEdit::save(const std::string& file, std::string* error) {
    khy::isolation::ofstream out(file, std::ios::binary);
    if (!out) {
        if (error) *error = file + ": can't write";
        return false;
    }
    out << m_process.toJson().dump(2) << '\n';
    m_changed = false;
    return true;
}

void ProcessEdit::touched() {
    m_checked = false;
    ++m_revision;
}

void ProcessEdit::remember() {
    m_undo.push_back(m_process.toJson());
    if (m_undo.size() > 100) m_undo.erase(m_undo.begin());
    m_redo.clear();
    m_changed = true;
}

const std::vector<ProcessProblem>& ProcessEdit::problems() {
    if (!m_checked) {
        m_problems = m_process.validate();
        m_checked = true;
    }
    return m_problems;
}

bool ProcessEdit::finishable() {
    for (const ProcessProblem& p : problems())
        if (p.severity == ProcessSeverity::Error) return false;
    return true;
}

std::string ProcessEdit::firstError() {
    for (const ProcessProblem& p : problems())
        if (p.severity == ProcessSeverity::Error) return p.message;
    return {};
}

std::string ProcessEdit::addNode(ProcessKind kind, const std::string& scope, std::string* why) {
    if (!scope.empty()) {
        const ProcessNode* act = m_process.find(scope);
        if (!act || act->kind != ProcessKind::Act) {
            if (why) *why = "'" + scope + "' is not an act, so nothing can go inside it.";
            return {};
        }
    }
    if (kind == ProcessKind::Start)
        for (const ProcessNode& n : m_process.nodes)
            if (n.kind == ProcessKind::Start && n.parent == scope) {
                if (why) *why = "There is a start here already.";
                return {};
            }
    remember();
    ProcessNode node;
    node.kind = kind;
    node.parent = scope;
    node.id = unused(m_process, kindName(kind));
    node.settings = defaultSettings(kind);
    m_process.nodes.push_back(node);
    touched();
    return node.id;
}

std::string ProcessEdit::link(const std::string& from, const std::string& to, bool recover, const std::string& on, const std::string& when) {
    const ProcessNode* a = m_process.find(from);
    const ProcessNode* b = m_process.find(to);
    if (!a || !b) return "Pick two things to join.";
    if (from == to) return "A thing cannot lead to itself.";
    if (b->kind == ProcessKind::Start) return "A game cannot go back into Start.";
    if (isEnd(a->kind)) return "A game stops at the end, so nothing can follow it.";
    if (a->parent != b->parent) return "A way cannot cross the edge of an act. Join the act itself instead.";
    for (const ProcessEdge& e : m_process.edges)
        if (e.from == from && e.to == to && e.recover == recover) return "These two are joined already.";
    remember();
    m_process.edges.push_back({ from, to, recover, recover ? (on.empty() ? "any" : on) : std::string(), when });
    touched();
    return {};
}

bool ProcessEdit::unlink(size_t edge) {
    if (edge >= m_process.edges.size()) return false;
    remember();
    m_process.edges.erase(m_process.edges.begin() + static_cast<std::ptrdiff_t>(edge));
    touched();
    return true;
}

bool ProcessEdit::removeNode(const std::string& id) {
    if (!m_process.find(id)) return false;
    remember();
    std::set<std::string> gone = { id };
    for (bool grew = true; grew;) { // an Act's inside goes with it, however deep
        grew = false;
        for (const ProcessNode& n : m_process.nodes)
            if (!gone.count(n.id) && gone.count(n.parent)) grew = gone.insert(n.id).second || grew;
    }
    m_process.nodes.erase(std::remove_if(m_process.nodes.begin(), m_process.nodes.end(), [&](const ProcessNode& n) { return gone.count(n.id) > 0; }),
                          m_process.nodes.end());
    m_process.edges.erase(std::remove_if(m_process.edges.begin(), m_process.edges.end(), [&](const ProcessEdge& e) { return gone.count(e.from) || gone.count(e.to); }),
                          m_process.edges.end());
    for (const std::string& g : gone) m_process.layout.erase(g);
    touched();
    return true;
}

bool ProcessEdit::setSetting(const std::string& id, const std::string& key, const json& value) {
    for (ProcessNode& n : m_process.nodes)
        if (n.id == id) {
            if (key == "id" || key == "kind" || key == "parent") return false;
            if (n.settings.contains(key) && n.settings[key] == value) return true;
            remember();
            n.settings[key] = value;
            touched();
            return true;
        }
    return false;
}

bool ProcessEdit::setWhen(size_t edge, const std::string& when) {
    if (edge >= m_process.edges.size()) return false;
    if (m_process.edges[edge].when == when) return true;
    remember();
    m_process.edges[edge].when = when;
    touched();
    return true;
}

bool ProcessEdit::move(const std::string& id, glm::vec2 at) {
    if (!m_process.find(id)) return false;
    m_process.layout[id] = at;
    m_changed = true;
    ++m_revision; // a view only: the check stays
    return true;
}

void ProcessEdit::tidy(const std::string& scope) {
    Process copy = m_process;
    for (const ProcessNode& n : copy.nodes)
        if (n.parent == scope) copy.layout.erase(n.id);
    const ProcessDrawing d = layoutProcess(copy, scope);
    remember();
    for (const auto& [id, at] : d.pos) m_process.layout[id] = at;
    ++m_revision;
}

bool ProcessEdit::undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back(m_process.toJson());
    Process p;
    if (!Process::fromJson(m_undo.back(), p)) return false;
    m_undo.pop_back();
    m_process = std::move(p);
    m_changed = true;
    touched();
    return true;
}

bool ProcessEdit::redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back(m_process.toJson());
    Process p;
    if (!Process::fromJson(m_redo.back(), p)) return false;
    m_redo.pop_back();
    m_process = std::move(p);
    m_changed = true;
    touched();
    return true;
}

} // namespace khy
