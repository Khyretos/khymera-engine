// Credit: see khy/RoomChoice.h.
#include "khy/RoomChoice.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>

namespace khy::dep {

namespace {

uint64_t mix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

uint64_t hashOf(uint64_t seed, const std::string& a, const std::string& b) {
    uint64_t h = mix(seed);
    for (char c : a) h = mix(h ^ static_cast<uint8_t>(c));
    h = mix(h ^ 0xff);
    for (char c : b) h = mix(h ^ static_cast<uint8_t>(c));
    return h;
}

// Puts an option into the slot's node. False when a needed node is missing.
bool apply(Graph& g, int node, const Option& o) {
    Node& n = g.node(node);
    n.kind = o.kind;
    n.amount = o.amount;
    if (o.minutes > 0.0f) n.minutes = o.minutes;
    n.label = o.name;
    for (const std::string& t : o.tags) n.tags.push_back(t);
    for (const std::string& need : o.needs) {
        if (g.find(need) < 0 || !g.addEdge(need, n.id, EdgeKind::Needs)) return false;
    }
    return true;
}

float scoreOf(const Option& o, const PlayerStyle& style) {
    float sum = 0.0f;
    for (const std::string& t : o.tags) sum += 1.0f - style.load(t);
    float s = o.tags.empty() ? 0.5f : sum / static_cast<float>(o.tags.size());
    const float hurt = 1.0f - style.health();
    if (o.relief == "heal") s += 1.5f * hurt;
    if (std::find(o.tags.begin(), o.tags.end(), "fight") != o.tags.end()) s -= 0.8f * hurt;
    return s;
}

} // namespace

void PlayerStyle::finishRoom(const std::vector<std::string>& tags) {
    for (auto& [k, v] : m_load) v *= 0.7f;
    for (const std::string& t : tags) m_load[t] = std::min(1.0f, m_load[t] + 0.3f);
    ++m_rooms;
}

void PlayerStyle::setHealth(float health) { m_health = std::clamp(health, 0.0f, 1.0f); }

void PlayerStyle::setLoad(const std::string& tag, float value) { m_load[tag] = std::clamp(value, 0.0f, 1.0f); }

float PlayerStyle::load(const std::string& tag) const {
    auto it = m_load.find(tag);
    return it == m_load.end() ? 0.0f : it->second;
}

nlohmann::json PlayerStyle::toJson() const {
    nlohmann::json j;
    j["health"] = m_health;
    j["rooms"] = m_rooms;
    nlohmann::json loads = nlohmann::json::object();
    for (const auto& [k, v] : m_load) loads[k] = v;
    j["load"] = loads;
    return j;
}

RoomResolver::RoomResolver(Graph graph, uint64_t seed) : m_graph(std::move(graph)), m_seed(seed) {
    m_baseOk = check(m_graph).ok;
}

bool RoomResolver::addSlot(const std::string& nodeId, const std::string& type, std::vector<Option> options) {
    if (m_graph.find(nodeId) < 0) return false;
    for (const Slot& s : m_slots) if (s.node == nodeId) return false;
    Slot slot;
    slot.node = nodeId;
    slot.type = type;
    slot.options = std::move(options);
    m_slots.push_back(std::move(slot));
    return true;
}

size_t RoomResolver::open() const {
    size_t n = 0;
    for (const Slot& s : m_slots) if (!s.done) ++n;
    return n;
}

Choice RoomResolver::enter(const std::string& room, const PlayerStyle& style) {
    Slot* slot = nullptr;
    for (Slot& s : m_slots) {
        const int idx = m_graph.find(s.node);
        if (s.node == room || (idx >= 0 && m_graph.node(idx).room == room)) { slot = &s; break; }
    }
    if (!slot) return {};
    if (slot->done) {
        Choice again = slot->choice;
        again.fresh = false;
        return again;
    }
    Choice c;
    c.slot = slot->node;
    c.option = "empty";
    c.fresh = true;
    const int node = m_graph.find(slot->node);
    struct Candidate { const Option* option; float score; uint64_t tie; Graph graph; };
    std::vector<Candidate> ok;
    if (m_baseOk) {
        for (const Option& o : slot->options) {
            Graph trial = m_graph;
            if (!apply(trial, node, o)) {
                c.rejected.emplace_back(o.name, "needs a node the graph does not have");
                continue;
            }
            const Report r = check(trial);
            if (!r.ok) {
                std::string why = "makes the game unfinishable";
                for (const Problem& p : r.problems) {
                    if (p.severity == Severity::Error) { why = p.code + ": " + p.message; break; }
                }
                c.rejected.emplace_back(o.name, why);
                continue;
            }
            ok.push_back({&o, scoreOf(o, style), hashOf(m_seed, slot->node, o.name), std::move(trial)});
        }
    }
    if (!ok.empty()) {
        auto best = std::max_element(ok.begin(), ok.end(), [](const Candidate& a, const Candidate& b) {
            if (a.score != b.score) return a.score < b.score;
            return a.tie < b.tie;
        });
        c.option = best->option->name;
        c.score = best->score;
        c.changed = true;
        m_graph = std::move(best->graph);
    }
    slot->done = true;
    slot->choice = c;
    return c;
}

nlohmann::json RoomResolver::toJson() const {
    nlohmann::json out = nlohmann::json::array();
    for (const Slot& s : m_slots) {
        nlohmann::json j;
        j["slot"] = s.node;
        j["type"] = s.type;
        j["open"] = !s.done;
        if (s.done) {
            j["option"] = s.choice.option;
            j["score"] = s.choice.score;
            nlohmann::json rej = nlohmann::json::array();
            for (const auto& [n, why] : s.choice.rejected) rej.push_back({{"option", n}, {"why", why}});
            j["rejected"] = rej;
        }
        out.push_back(std::move(j));
    }
    return out;
}

} // namespace khy::dep
