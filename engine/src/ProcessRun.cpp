// Credit: see khy/ProcessRun.h.
#include "khy/ProcessRun.h"
#include "khy/JsonRead.h"

#include <algorithm>
#include <utility>

namespace khy {

namespace {
constexpr int kMaxDepth = 10000; // a loop that never waits would run for ever: the validator forbids it, this stops it anyway
}

ProcessRun::ProcessRun(const Process& process, ProcessHost* host) : m_process(process), m_host(host) {
    for (size_t i = 0; i < process.nodes.size(); ++i) m_index[process.nodes[i].id] = static_cast<int>(i);
}

int ProcessRun::indexOf(const std::string& id) const {
    const auto it = m_index.find(id);
    return it == m_index.end() ? -1 : it->second;
}

std::vector<int> ProcessRun::outsOf(int node, bool recover) const {
    std::vector<int> out;
    for (size_t i = 0; i < m_process.edges.size(); ++i) {
        const ProcessEdge& e = m_process.edges[i];
        if (e.recover == recover && indexOf(e.from) == node) out.push_back(static_cast<int>(i));
    }
    return out;
}

void ProcessRun::note(ProcessEvent::Kind kind, const std::string& node, const std::string& text) { m_events.push_back({ kind, node, text }); }

std::vector<ProcessEvent> ProcessRun::takeEvents() { return std::exchange(m_events, {}); }

std::vector<std::string> ProcessRun::tokens() const {
    std::vector<std::string> out;
    out.reserve(m_tokens.size());
    for (const Token& t : m_tokens) out.push_back(m_process.nodes[static_cast<size_t>(t.node)].id);
    for (const auto& [node, edges] : m_arrived)
        for (size_t k = 0; k < edges.size(); ++k) out.push_back(m_process.nodes[static_cast<size_t>(node)].id);
    return out;
}

bool ProcessRun::conditionHolds(const std::string& text) const {
    Condition c;
    return Condition::parse(text, c) && c.test(m_facts);
}

bool ProcessRun::start() {
    if (m_started) return false;
    for (size_t i = 0; i < m_process.nodes.size(); ++i)
        if (m_process.nodes[i].kind == ProcessKind::Start && m_process.nodes[i].parent.empty()) {
            m_started = true;
            enter(static_cast<int>(i), -1, -1, 0);
            return true;
        }
    return false;
}

void ProcessRun::finish(const std::string& outcome) {
    if (!m_outcome.empty()) return;
    m_outcome = outcome;
    m_tokens.clear();
    m_arrived.clear();
    m_kept.clear();
    note(ProcessEvent::Kind::Ended, "", outcome);
}

// A token arrives at a node: it is made, and settles (passes through at once, or waits).
void ProcessRun::enter(int node, int act, int from, int group) {
    if (!m_outcome.empty()) return;
    if (++m_depth > kMaxDepth) {
        note(ProcessEvent::Kind::Failed, m_process.nodes[static_cast<size_t>(node)].id, "the diagram repeats without waiting");
        finish("lose");
        return;
    }
    Token t;
    t.node = node;
    t.act = act;
    t.from = from;
    t.group = group;
    const std::string& id = m_process.nodes[static_cast<size_t>(node)].id;
    if (std::find(m_path.begin(), m_path.end(), id) == m_path.end()) m_path.push_back(id);
    note(ProcessEvent::Kind::Entered, id);
    settle(t);
}

// Moves a token on through the given edges (one token each; All splits to every one).
void ProcessRun::leave(const Token& token, int edgeIndex) {
    const ProcessEdge& e = m_process.edges[static_cast<size_t>(edgeIndex)];
    note(ProcessEvent::Kind::Left, m_process.nodes[static_cast<size_t>(token.node)].id);
    enter(indexOf(e.to), token.act, edgeIndex, token.group);
}

void ProcessRun::failToken(const Token& t, const std::string& on, const std::string& why) {
    const std::string& id = m_process.nodes[static_cast<size_t>(t.node)].id;
    note(ProcessEvent::Kind::Failed, id, why);
    for (int ei : outsOf(t.node, true)) {
        const ProcessEdge& e = m_process.edges[static_cast<size_t>(ei)];
        if (e.on.empty() || e.on == "any" || e.on == on) {
            note(ProcessEvent::Kind::Left, id);
            if (t.count > 0.0 || t.total > 0.0) m_kept[t.node] = Kept{ t.count, t.total };
            // The Recover path stays in the token's First race: if it comes back, the race's other ways still
            // cancel it (and it cancels them), as the token it replaces did.
            enter(indexOf(e.to), t.act, ei, t.group);
            return;
        }
    }
    if (t.act >= 0) { // inside an act: the act itself may recover
        Token actToken;
        actToken.node = t.act;
        actToken.act = m_process.nodes[static_cast<size_t>(t.act)].parent.empty() ? -1 : indexOf(m_process.nodes[static_cast<size_t>(t.act)].parent);
        // the act's other tokens stop
        m_tokens.erase(std::remove_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.act == t.act; }), m_tokens.end());
        failToken(actToken, on, why);
        return;
    }
    finish("lose"); // nothing recovers: the game is lost
}

void ProcessRun::settle(Token t, bool ready) {
    const ProcessNode& n = m_process.nodes[static_cast<size_t>(t.node)];
    const std::vector<int> outs = outsOf(t.node, false);
    switch (n.kind) {
    case ProcessKind::Start:
        for (int ei : outs) leave(t, ei);
        return;
    case ProcessKind::Win:
        if (t.act >= 0) { // the act is done: its tokens go, and its own outgoing edges carry on
            const int act = t.act;
            m_tokens.erase(std::remove_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.act == act; }), m_tokens.end());
            Token actToken;
            actToken.node = act;
            actToken.act = m_process.nodes[static_cast<size_t>(act)].parent.empty() ? -1 : indexOf(m_process.nodes[static_cast<size_t>(act)].parent);
            for (int ei : outsOf(act, false)) leave(actToken, ei);
            return;
        }
        note(ProcessEvent::Kind::Left, n.id);
        finish("win");
        return;
    case ProcessKind::Lose:
        if (t.act >= 0) {
            failToken(t, "any", "lost inside an act");
            return;
        }
        note(ProcessEvent::Kind::Left, n.id);
        finish("lose");
        return;
    case ProcessKind::Do: case ProcessKind::Generate: case ProcessKind::Camera: case ProcessKind::Rule: case ProcessKind::Table: {
        std::string error;
        if (m_host && !m_host->step(n, &error)) {
            failToken(t, "error", error.empty() ? "the step failed" : error);
            return;
        }
        for (int ei : outs) leave(t, ei);
        return;
    }
    case ProcessKind::Either: case ProcessKind::Loop: {
        if (n.kind == ProcessKind::Loop && !ready) { // a loop waits one update before it asks (so it never spins inside one tick)
            m_tokens.push_back(t);
            return;
        }
        // The first way whose condition holds, else the way with none. A Loop reads `until`: "done" way when it holds, else "again".
        int chosen = -1;
        if (n.kind == ProcessKind::Loop) {
            const bool done = n.settings.contains("until") && n.settings["until"].is_string() && conditionHolds(n.settings["until"].get<std::string>());
            for (int ei : outs)
                if (m_process.edges[static_cast<size_t>(ei)].when == (done ? "done" : "again")) chosen = ei;
        } else {
            for (int ei : outs) {
                const std::string& when = m_process.edges[static_cast<size_t>(ei)].when;
                if (!when.empty() && conditionHolds(when)) { chosen = ei; break; }
            }
            if (chosen < 0)
                for (int ei : outs)
                    if (m_process.edges[static_cast<size_t>(ei)].when.empty()) { chosen = ei; break; }
        }
        if (chosen < 0 && !outs.empty() && n.kind == ProcessKind::Either) chosen = outs.front(); // nothing says which: the first
        if (chosen < 0) {
            failToken(t, "error", "'" + n.id + "' has no way to go");
            return;
        }
        leave(t, chosen);
        return;
    }
    case ProcessKind::Any: {
        bool any = false;
        for (int ei : outs) {
            const std::string& when = m_process.edges[static_cast<size_t>(ei)].when;
            if (when.empty() || conditionHolds(when)) {
                any = true;
                leave(t, ei);
            }
        }
        if (!any && !outs.empty()) leave(t, outs.front());
        return;
    }
    case ProcessKind::All: {
        int incoming = 0;
        for (const ProcessEdge& e : m_process.edges)
            if (!e.recover && indexOf(e.to) == t.node) ++incoming;
        if (incoming > 1) { // a join: wait for a token from every incoming edge
            std::vector<int>& arrived = m_arrived[t.node];
            if (std::find(arrived.begin(), arrived.end(), t.from) == arrived.end()) arrived.push_back(t.from);
            if (static_cast<int>(arrived.size()) < incoming) return;
            m_arrived.erase(t.node);
        }
        for (int ei : outs) leave(t, ei);
        return;
    }
    case ProcessKind::First: {
        const int group = m_nextGroup++;
        t.group = group;
        for (int ei : outs) {
            const ProcessEdge& e = m_process.edges[static_cast<size_t>(ei)];
            note(ProcessEvent::Kind::Left, n.id);
            enter(indexOf(e.to), t.act, ei, group);
        }
        return;
    }
    case ProcessKind::Act: {
        for (size_t i = 0; i < m_process.nodes.size(); ++i)
            if (m_process.nodes[i].kind == ProcessKind::Start && m_process.nodes[i].parent == n.id) {
                m_tokens.push_back(t); // the act itself holds a token while it runs (the live view shows it)
                enter(static_cast<int>(i), t.node, -1, 0);
                return;
            }
        failToken(t, "error", "act '" + n.id + "' has no Start");
        return;
    }
    default: // events and Needs: they wait
        if (const auto kept = m_kept.find(t.node); kept != m_kept.end()) { // back from its Recover path: what it had counted
            t.count = kept->second.count;
            t.total = kept->second.total;
            m_kept.erase(kept);
        }
        m_tokens.push_back(t);
        return;
    }
}

void ProcessRun::update(double dt) {
    if (!running()) return;
    m_depth = 0;
    std::vector<Token> tokens = m_tokens;
    for (const Token& t : tokens) {
        // the token may have gone since (a sibling fired, an act ended)
        auto it = std::find_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.node == t.node && o.from == t.from && o.group == t.group; });
        if (it == m_tokens.end() || !running()) continue;
        const ProcessNode& n = m_process.nodes[static_cast<size_t>(t.node)];
        if (n.kind == ProcessKind::Timer) {
            it->waited += dt;
            if (it->waited >= n.settings.value("seconds", 0.0)) {
                const Token fired = *it;
                m_tokens.erase(it);
                for (int ei : outsOf(t.node, false)) leave(fired, ei);
                if (fired.group > 0) m_tokens.erase(std::remove_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.group == fired.group; }), m_tokens.end());
            }
        } else if (n.kind == ProcessKind::Loop) {
            const Token again = *it;
            m_tokens.erase(it);
            settle(again, true);
        }
    }
}

void ProcessRun::signal(const std::string& kind, const std::string& key, double amount, double total) {
    if (!running()) return;
    m_depth = 0;
    std::vector<Token> tokens = m_tokens;
    for (const Token& t : tokens) {
        auto it = std::find_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.node == t.node && o.from == t.from && o.group == t.group; });
        if (it == m_tokens.end() || !running()) continue;
        const ProcessNode& n = m_process.nodes[static_cast<size_t>(t.node)];
        const char* matchKey = nullptr;
        switch (n.kind) {
        case ProcessKind::Area: matchKey = "zone"; break;
        case ProcessKind::Collect: matchKey = "item"; break;
        case ProcessKind::Defeat: matchKey = "group"; break;
        case ProcessKind::Destroy: matchKey = "of"; break;
        case ProcessKind::Message: matchKey = "name"; break;
        default: continue;
        }
        if (kind != kindName(n.kind) || !n.settings.contains(matchKey) || !n.settings[matchKey].is_string() || n.settings[matchKey].get<std::string>() != key) continue;
        it->count += amount;
        if (total > 0.0) it->total = total;
        bool fired = false;
        switch (n.kind) {
        case ProcessKind::Area: case ProcessKind::Message: fired = true; break;
        case ProcessKind::Destroy:
            if (n.settings.contains("percent") && n.settings["percent"].is_number()) fired = it->total > 0.0 && 100.0 * it->count / it->total >= n.settings["percent"].get<double>();
            else fired = it->count >= n.settings.value("count", 1.0);
            break;
        default: fired = it->count >= n.settings.value("count", 1.0); break;
        }
        if (!fired) continue;
        const Token done = *it;
        m_tokens.erase(it);
        for (int ei : outsOf(t.node, false)) leave(done, ei);
        if (done.group > 0) m_tokens.erase(std::remove_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.group == done.group; }), m_tokens.end());
    }
}

void ProcessRun::needsDone(const std::string& nodeId) {
    if (!running()) return;
    m_depth = 0;
    const int node = indexOf(nodeId);
    auto it = std::find_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.node == node; });
    if (it == m_tokens.end() || m_process.nodes[static_cast<size_t>(node)].kind != ProcessKind::Needs) return;
    const Token done = *it;
    m_tokens.erase(it);
    for (int ei : outsOf(node, false)) leave(done, ei);
}

void ProcessRun::fail(const std::string& on) {
    if (!running()) return;
    m_depth = 0;
    // The tokens that can recover take their Recover edge; if none can, the game is lost.
    std::vector<Token> tokens = m_tokens;
    bool any = false;
    for (const Token& t : tokens)
        for (int ei : outsOf(t.node, true)) {
            const ProcessEdge& e = m_process.edges[static_cast<size_t>(ei)];
            if (e.on.empty() || e.on == "any" || e.on == on) any = true;
        }
    if (!any) {
        note(ProcessEvent::Kind::Failed, "", on);
        finish("lose");
        return;
    }
    for (const Token& t : tokens) {
        auto it = std::find_if(m_tokens.begin(), m_tokens.end(), [&](const Token& o) { return o.node == t.node && o.from == t.from && o.group == t.group; });
        if (it == m_tokens.end() || !running()) continue;
        bool has = false;
        for (int ei : outsOf(t.node, true)) {
            const ProcessEdge& e = m_process.edges[static_cast<size_t>(ei)];
            has = has || e.on.empty() || e.on == "any" || e.on == on;
        }
        if (!has) continue;
        const Token failed = *it;
        m_tokens.erase(it);
        failToken(failed, on, on);
    }
}

nlohmann::json ProcessRun::saveState() const {
    nlohmann::json j;
    j["started"] = m_started;
    j["outcome"] = m_outcome;
    nlohmann::json tokens = nlohmann::json::array();
    for (const Token& t : m_tokens)
        tokens.push_back({ { "node", m_process.nodes[static_cast<size_t>(t.node)].id }, { "waited", t.waited }, { "count", t.count }, { "total", t.total },
                           { "group", t.group }, { "act", t.act < 0 ? "" : m_process.nodes[static_cast<size_t>(t.act)].id }, { "from", t.from } });
    j["tokens"] = tokens;
    nlohmann::json arrived = nlohmann::json::object();
    for (const auto& [node, edges] : m_arrived) arrived[m_process.nodes[static_cast<size_t>(node)].id] = edges;
    j["arrived"] = arrived;
    j["nextGroup"] = m_nextGroup;
    nlohmann::json kept = nlohmann::json::object();
    for (const auto& [node, k] : m_kept) kept[m_process.nodes[static_cast<size_t>(node)].id] = { { "count", k.count }, { "total", k.total } };
    j["kept"] = kept;
    nlohmann::json facts = nlohmann::json::object();
    for (const auto& [k, v] : m_facts) facts[k] = v;
    j["facts"] = facts;
    j["path"] = m_path;
    return j;
}

bool ProcessRun::loadState(const nlohmann::json& j, std::string* error) try {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!j.is_object() || !j.contains("tokens") || !j["tokens"].is_array()) return fail("not a saved process state");
    std::vector<Token> tokens;
    for (const nlohmann::json& tj : j["tokens"]) {
        Token t;
        t.node = indexOf(tj.value("node", std::string()));
        if (t.node < 0) return fail("the saved state names a node that is not in the diagram: '" + tj.value("node", std::string()) + "'");
        t.waited = tj.value("waited", 0.0);
        t.count = tj.value("count", 0.0);
        t.total = tj.value("total", 0.0);
        t.group = tj.value("group", 0);
        t.from = tj.value("from", -1);
        const std::string act = tj.value("act", std::string());
        t.act = act.empty() ? -1 : indexOf(act);
        tokens.push_back(t);
    }
    std::map<int, std::vector<int>> arrived;
    if (j.contains("arrived") && j["arrived"].is_object())
        for (auto it = j["arrived"].begin(); it != j["arrived"].end(); ++it) {
            const int node = indexOf(it.key());
            if (node < 0) return fail("the saved state names a node that is not in the diagram: '" + it.key() + "'");
            arrived[node] = it->get<std::vector<int>>();
        }
    std::map<int, Kept> keptCounts;
    if (j.contains("kept") && j["kept"].is_object())
        for (auto it = j["kept"].begin(); it != j["kept"].end(); ++it) {
            const int node = indexOf(it.key());
            if (node < 0) return fail("the saved state names a node that is not in the diagram: '" + it.key() + "'");
            if (!it->is_object()) return fail("a kept count is {count, total}");
            keptCounts[node] = Kept{ it->value("count", 0.0), it->value("total", 0.0) };
        }
    m_started = j.value("started", false);
    m_outcome = j.value("outcome", std::string());
    m_tokens = std::move(tokens);
    m_arrived = std::move(arrived);
    m_kept = std::move(keptCounts);
    m_nextGroup = j.value("nextGroup", 1);
    m_facts.clear();
    if (j.contains("facts") && j["facts"].is_object())
        for (auto it = j["facts"].begin(); it != j["facts"].end(); ++it) m_facts[it.key()] = it->get<double>();
    m_path = j.value("path", std::vector<std::string>{});
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

} // namespace khy
