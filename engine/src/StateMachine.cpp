// Credit: hierarchical states, parallel (orthogonal) regions and history are D. Harel 1987, "Statecharts: a
// visual formalism for complex systems" (Science of Computer Programming 8(3), doi:10.1016/0167-6423(87)90035-9);
// the behaviour tree conditions and blackboard are M. Colledanchise and P. Ogren 2018, "Behavior Trees in Robotics
// and AI: An Introduction" (arXiv:1709.00084). Idea only, nothing copied.
#include "khy/StateMachine.h"

#include "khy/Animator.h"
#include "khy/Concat.h"
#include "khy/Index.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace khy::fsm {

using nlohmann::json;

const char* kindName(Kind k) {
    switch (k) {
    case Kind::Leaf: return "leaf";
    case Kind::Compound: return "compound";
    case Kind::Parallel: return "parallel";
    }
    return "?";
}

const char* historyName(History h) {
    switch (h) {
    case History::None: return "none";
    case History::Shallow: return "shallow";
    case History::Deep: return "deep";
    }
    return "?";
}

// ============================================================== Definition

Definition::Definition() {
    State root;
    root.name = "root";
    root.kind = Kind::Compound;
    m_states.push_back(std::move(root));
    m_byName["root"] = kRoot;
}

StateId Definition::add(const std::string& name, StateId parent, Kind kind) {
    m_final = false;
    if (name.empty() || m_byName.count(name) || parent < 0 || size_t(parent) >= m_states.size() || m_states.size() >= kMaxStates)
        return kNoState;
    const StateId id = StateId(m_states.size());
    State s;
    s.name = name;
    s.parent = parent;
    s.kind = kind;
    m_states.push_back(std::move(s));
    State& p = m_states[size_t(parent)];
    if (p.kind == Kind::Leaf) p.kind = Kind::Compound;
    p.children.push_back(id);
    if (p.initial == kNoState) p.initial = id;
    m_byName[name] = id;
    return id;
}

StateId Definition::add(const std::string& name, const std::string& parent, Kind kind) {
    const StateId p = find(parent);
    return p == kNoState ? kNoState : add(name, p, kind);
}

void Definition::setKind(StateId s, Kind k) {
    m_final = false;
    m_states[size_t(s)].kind = k;
}
void Definition::setInitial(StateId parent, StateId child) {
    m_final = false;
    m_states[size_t(parent)].initial = child;
}
void Definition::setHistory(StateId s, History h) {
    m_final = false;
    m_states[size_t(s)].history = h;
}
void Definition::setAnim(StateId s, const std::string& anim, float fade, bool loop, float speed) {
    State& st = m_states[size_t(s)];
    st.anim = anim;
    st.fade = fade;
    st.loop = loop;
    st.speed = speed;
}

int Definition::add(Transition t) {
    m_final = false;
    if (m_transitions.size() >= kMaxTransitions) return -1;
    m_transitions.push_back(std::move(t));
    return int(m_transitions.size()) - 1;
}

int Definition::on(StateId from, const std::string& event, StateId to, Guard guard) {
    Transition t;
    t.from = from;
    t.to = to;
    t.event = event.empty() ? -1 : eventId(event);
    t.guard = std::move(guard);
    return add(std::move(t));
}
int Definition::on(const std::string& from, const std::string& event, const std::string& to, Guard guard) {
    return on(find(from), event, find(to), std::move(guard));
}
int Definition::when(StateId from, Guard guard, StateId to) { return on(from, std::string(), to, std::move(guard)); }
int Definition::push(StateId from, const std::string& event, StateId to, Guard guard) {
    Transition t;
    t.from = from;
    t.to = to;
    t.event = event.empty() ? -1 : eventId(event);
    t.op = Op::Push;
    t.guard = std::move(guard);
    return add(std::move(t));
}
int Definition::pop(StateId from, const std::string& event, Guard guard) {
    Transition t;
    t.from = from;
    t.event = event.empty() ? -1 : eventId(event);
    t.op = Op::Pop;
    t.guard = std::move(guard);
    return add(std::move(t));
}

int Definition::eventId(const std::string& event) {
    auto it = m_eventIds.find(event);
    if (it != m_eventIds.end()) return it->second;
    const int id = int(m_events.size());
    m_events.push_back(event);
    m_eventIds[event] = id;
    return id;
}

int Definition::findEvent(const std::string& event) const {
    auto it = m_eventIds.find(event);
    return it == m_eventIds.end() ? -1 : it->second;
}

StateId Definition::find(const std::string& nameOrPath) const {
    auto it = m_byName.find(nameOrPath);
    if (it != m_byName.end()) return it->second;
    // "Combat.Attack": walk down by child names (works before finalize too).
    StateId at = kRoot;
    size_t start = 0;
    while (start <= nameOrPath.size()) {
        const size_t dot = nameOrPath.find('.', start);
        const std::string part = nameOrPath.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        StateId next = kNoState;
        for (StateId c : m_states[size_t(at)].children)
            if (m_states[size_t(c)].name == part) next = c;
        if (next == kNoState) return kNoState;
        at = next;
        if (dot == std::string::npos) return at;
        start = dot + 1;
    }
    return kNoState;
}

StateId Definition::layerState(StateId s) const {
    for (StateId p = s; p != kNoState && size_t(p) < m_states.size(); p = m_states[size_t(p)].parent)
        if (m_states[size_t(p)].layer.index >= 0) return p;
    return kNoState;
}

bool Definition::isAncestor(StateId ancestor, StateId s) const {
    for (StateId p = s; p != kNoState; p = m_states[size_t(p)].parent)
        if (p == ancestor) return true;
    return false;
}

StateId Definition::commonAncestor(StateId a, StateId b) const {
    while (m_states[size_t(a)].depth > m_states[size_t(b)].depth) a = m_states[size_t(a)].parent;
    while (m_states[size_t(b)].depth > m_states[size_t(a)].depth) b = m_states[size_t(b)].parent;
    while (a != b) {
        a = m_states[size_t(a)].parent;
        b = m_states[size_t(b)].parent;
    }
    return a;
}

bool Definition::finalize(std::string& error) {
    m_final = false;
    for (State& s : m_states) s.transitions.clear();
    for (size_t i = 0; i < m_states.size(); ++i) {
        State& s = m_states[i];
        if (i == 0) {
            s.depth = 0;
            s.path.clear();
        } else {
            const State& p = m_states[size_t(s.parent)];
            s.depth = uint16_t(p.depth + 1); // parents always come first (add() needs them to exist)
            s.path = p.path.empty() ? s.name : p.path + "." + s.name;
            if (s.depth > kMaxDepth) {
                error = "state '" + s.name + "': nested deeper than " + std::to_string(kMaxDepth);
                return false;
            }
        }
        const std::string label = i == 0 ? std::string("the machine") : "state '" + s.name + "'";
        if (s.kind != Kind::Leaf && s.children.empty()) {
            if (i == 0) {
                error = "the machine has no states";
                return false;
            }
            s.kind = Kind::Leaf; // "parallel": true on a state that ended up empty: a plain state
        }
        if (s.kind == Kind::Compound) {
            if (s.initial == kNoState) s.initial = s.children.front();
            if (std::find(s.children.begin(), s.children.end(), s.initial) == s.children.end()) {
                const bool known = s.initial >= 0 && size_t(s.initial) < m_states.size();
                error = label + ": initial '" + (known ? m_states[size_t(s.initial)].name : std::string("?")) + "' is not its child";
                return false;
            }
        }
        if (s.kind == Kind::Leaf) s.history = History::None;
    }
    // Animation layers (G158): each layer belongs to one state, so two parts of the machine don't fight over its
    // mask and weight.
    m_layered = false;
    for (size_t i = 0; i < m_states.size(); ++i) {
        const AnimLayerSpec& l = m_states[i].layer;
        if (l.index < 0) continue;
        const std::string label = i == 0 ? std::string("the machine") : "state '" + m_states[i].name + "'";
        if (l.index >= AnimLayerSpec::kMaxLayers) {
            error = label + ": layer is 0 to " + std::to_string(AnimLayerSpec::kMaxLayers - 1);
            return false;
        }
        if (!(l.weight >= 0.0f && l.weight <= 1.0f)) {
            error = label + ": a layer's weight is 0 to 1";
            return false;
        }
        for (size_t k = 0; k < i; ++k)
            if (m_states[k].layer.index == l.index) {
                error = label + ": layer " + std::to_string(l.index) + " is already '" + (k == 0 ? std::string("the machine") : m_states[k].name) + "'s";
                return false;
            }
        m_layered = true;
    }
    for (size_t i = 0; i < m_transitions.size(); ++i) {
        const Transition& t = m_transitions[i];
        const std::string label = "transition " + std::to_string(i + 1);
        if (t.from < 0 || size_t(t.from) >= m_states.size()) {
            error = label + ": it starts at a state that doesn't exist";
            return false;
        }
        if (t.op != Op::Pop && (t.to < 0 || size_t(t.to) >= m_states.size())) {
            error = label + " (from '" + m_states[size_t(t.from)].name + "'): it goes to a state that doesn't exist";
            return false;
        }
        if (t.op != Op::Pop && t.to == kRoot && !t.internal) {
            error = label + " (from '" + m_states[size_t(t.from)].name + "'): it can't go to the root itself";
            return false;
        }
        if (t.event < 0 && t.guard.empty()) {
            error = label + " (from '" + m_states[size_t(t.from)].name + "'): no event and no condition: it would fire every step";
            return false;
        }
        if (t.event >= int(m_events.size())) {
            error = label + ": unknown event";
            return false;
        }
        m_states[size_t(t.from)].transitions.push_back(int(i));
    }
    m_deepFirst.resize(m_states.size());
    for (size_t i = 0; i < m_states.size(); ++i) m_deepFirst[i] = StateId(i);
    std::stable_sort(m_deepFirst.begin(), m_deepFirst.end(),
                     [this](StateId a, StateId b) { return m_states[size_t(a)].depth > m_states[size_t(b)].depth; });
    m_eventStates.assign(m_events.size() + 1, {});
    for (StateId s : m_deepFirst) {
        for (int idx : m_states[size_t(s)].transitions) {
            std::vector<StateId>& list = m_eventStates[toIndex(m_transitions[size_t(idx)].event + 1)];
            if (list.empty() || list.back() != s) list.push_back(s);
        }
    }
    m_final = true;
    return true;
}

// ---- JSON -------------------------------------------------------------------

namespace {

bool valueFromJson(const json& j, ai::Blackboard::Value& out) {
    if (j.is_boolean()) out = j.get<bool>();
    else if (j.is_number()) {
        const double d = j.get<double>();
        if (!std::isfinite(d)) return false;
        out = d;
    } else if (j.is_string()) out = j.get<std::string>();
    else if (j.is_array() && j.size() == 3 && j[0].is_number() && j[1].is_number() && j[2].is_number())
        out = glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
    else if (j.is_object() && j.size() == 1 && j.contains("vec"))
        return valueFromJson(j["vec"], out);
    else return false;
    return true;
}

json valueToJson(const ai::Blackboard::Value& v) {
    if (const bool* b = std::get_if<bool>(&v)) return *b;
    if (const double* d = std::get_if<double>(&v)) return *d;
    if (const std::string* s = std::get_if<std::string>(&v)) return *s;
    const glm::vec3 p = std::get<glm::vec3>(v);
    return json{ { "vec", { p.x, p.y, p.z } } };
}

bool checkKeys(const json& j, std::initializer_list<const char*> allowed, const std::string& where, std::string& error) {
    for (auto it = j.begin(); it != j.end(); ++it) {
        bool ok = false;
        for (const char* a : allowed) ok = ok || it.key() == a;
        if (!ok) {
            error = where + ": unknown key '" + it.key() + "'";
            return false;
        }
    }
    return true;
}

// "layer": 1, or { "index": 1, "mask": ["spine_01"], "weight": 0.8, "additive": false } (G158).
bool parseLayer(const json& j, const std::string& where, AnimLayerSpec& out, std::string& error) {
    AnimLayerSpec l;
    if (j.is_number_integer()) {
        l.index = j.get<int>();
    } else if (j.is_object()) {
        if (!checkKeys(j, { "index", "mask", "weight", "additive" }, where + " layer", error)) return false;
        if (!j.contains("index") || !j["index"].is_number_integer()) {
            error = where + ": a layer needs its \"index\" (0 the base layer, 1 and up over it)";
            return false;
        }
        l.index = j["index"].get<int>();
        if (j.contains("mask")) {
            const json& m = j["mask"];
            if (m.is_string()) l.mask.push_back(m.get<std::string>());
            else if (m.is_array()) {
                for (const json& b : m) {
                    if (!b.is_string() || b.get<std::string>().empty()) {
                        error = where + ": a layer's mask lists bone names";
                        return false;
                    }
                    l.mask.push_back(b.get<std::string>());
                }
            } else {
                error = where + ": a layer's mask lists bone names";
                return false;
            }
        }
        if (j.contains("weight")) {
            if (!j["weight"].is_number()) {
                error = where + ": a layer's weight is 0 to 1";
                return false;
            }
            l.weight = j["weight"].get<float>();
        }
        if (j.contains("additive")) {
            if (!j["additive"].is_boolean()) {
                error = where + ": additive is true or false";
                return false;
            }
            l.additive = j["additive"].get<bool>();
        }
    } else {
        error = where + ": layer is a number or { \"index\": 1, \"mask\": [...], \"weight\": 1, \"additive\": false }";
        return false;
    }
    if (l.index < 0 || l.index >= AnimLayerSpec::kMaxLayers) {
        error = where + ": layer is 0 to " + std::to_string(AnimLayerSpec::kMaxLayers - 1);
        return false;
    }
    if (!(l.weight >= 0.0f && l.weight <= 1.0f)) {
        error = where + ": a layer's weight is 0 to 1";
        return false;
    }
    out = std::move(l);
    return true;
}

struct PendingTransition {
    StateId from;
    std::string event; // "" = automatic
    json spec;         // a target name, or an object
    std::string where;
};

bool parseState(Definition& def, const json& j, StateId parent, const std::string& where, int depth, std::vector<PendingTransition>& pending,
                std::vector<std::pair<StateId, std::string>>& initials, std::string& error) {
    if (depth > Definition::kMaxDepth) {
        error = where + ": nested too deep";
        return false;
    }
    if (!j.is_object()) {
        error = where + ": a state is an object like {\"name\": \"Idle\"}";
        return false;
    }
    if (!checkKeys(j, { "name", "initial", "parallel", "history", "states", "on", "always", "after", "go", "anim", "fade", "speed", "loop", "tags",
                        "layer", "behaviour" },
                   where, error))
        return false;
    if (!j.contains("name") || !j["name"].is_string() || j["name"].get<std::string>().empty()) {
        error = where + ": every state needs a \"name\"";
        return false;
    }
    const std::string name = j["name"].get<std::string>();
    const std::string here = where + " '" + name + "'";
    if (def.find(name) != kNoState) {
        error = here + ": the name is used twice";
        return false;
    }
    const bool parallel = j.value("parallel", false);
    const StateId id = def.add(name, parent, parallel ? Kind::Parallel : Kind::Leaf);
    if (id == kNoState) {
        error = here + ": too many states (at most " + std::to_string(Definition::kMaxStates) + ")";
        return false;
    }
    State& s = def.state(id);
    if (j.contains("history")) {
        const std::string h = j["history"].is_string() ? j["history"].get<std::string>() : std::string();
        if (h == "shallow") s.history = History::Shallow;
        else if (h == "deep") s.history = History::Deep;
        else if (h == "none") s.history = History::None;
        else {
            error = here + ": history is \"none\", \"shallow\" or \"deep\"";
            return false;
        }
    }
    if (j.contains("anim")) {
        if (!j["anim"].is_string()) {
            error = here + ": anim is a name";
            return false;
        }
        s.anim = j["anim"].get<std::string>();
    }
    if (j.contains("fade")) {
        if (!j["fade"].is_number() || j["fade"].get<double>() < 0.0) {
            error = here + ": fade is seconds, 0 or more";
            return false;
        }
        s.fade = j["fade"].get<float>();
    }
    if (j.contains("speed")) {
        if (!j["speed"].is_number()) {
            error = here + ": speed is a number";
            return false;
        }
        s.speed = j["speed"].get<float>();
    }
    if (j.contains("loop")) s.loop = j["loop"].is_boolean() ? j["loop"].get<bool>() : true;
    if (j.contains("layer") && !parseLayer(j["layer"], here, s.layer, error)) return false;
    if (j.contains("behaviour")) {
        if (!j["behaviour"].is_string()) {
            error = here + ": behaviour is the name of a behaviour tree (bt.define)";
            return false;
        }
        s.behaviour = j["behaviour"].get<std::string>();
    }
    if (j.contains("tags")) {
        if (!j["tags"].is_object()) {
            error = here + ": tags is an object of texts";
            return false;
        }
        for (auto it = j["tags"].begin(); it != j["tags"].end(); ++it) s.tags[it.key()] = it->is_string() ? it->get<std::string>() : it->dump();
    }
    if (j.contains("initial")) {
        if (!j["initial"].is_string()) {
            error = here + ": initial is the name of one of its states";
            return false;
        }
        initials.emplace_back(id, j["initial"].get<std::string>());
    }
    if (j.contains("on")) {
        if (!j["on"].is_object()) {
            error = here + ": \"on\" maps an event to where it goes: {\"jump\": \"Jump\"}";
            return false;
        }
        for (auto it = j["on"].begin(); it != j["on"].end(); ++it) {
            if (it->is_array())
                for (size_t k = 0; k < it->size(); ++k) pending.push_back({ id, it.key(), (*it)[k], here + " on." + it.key() + "[" + std::to_string(k + 1) + "]" });
            else pending.push_back({ id, it.key(), *it, here + " on." + it.key() });
        }
    }
    if (j.contains("always")) {
        if (!j["always"].is_array()) {
            error = here + ": \"always\" is a list of transitions";
            return false;
        }
        for (size_t k = 0; k < j["always"].size(); ++k)
            pending.push_back({ id, std::string(), j["always"][k], here + " always[" + std::to_string(k + 1) + "]" });
    }
    if (j.contains("go") || j.contains("after")) {
        if (!j.contains("go") || !j["go"].is_string() || !j.contains("after") || !j["after"].is_number()) {
            error = here + ": a timed transition needs both \"after\" (seconds) and \"go\" (a state)";
            return false;
        }
        pending.push_back({ id, std::string(), json{ { "to", j["go"] }, { "after", j["after"] } }, here + " after" });
    }
    if (j.contains("states")) {
        if (!j["states"].is_array()) {
            error = here + ": \"states\" is a list";
            return false;
        }
        for (size_t k = 0; k < j["states"].size(); ++k)
            if (!parseState(def, j["states"][k], id, here + ".states[" + std::to_string(k + 1) + "]", depth + 1, pending, initials, error)) return false;
    }
    return true;
}

bool parseTransition(Definition& def, const PendingTransition& p, std::string& error) {
    Transition t;
    t.from = p.from;
    t.event = p.event.empty() ? -1 : def.eventId(p.event);
    std::string target;
    if (p.spec.is_string()) target = p.spec.get<std::string>();
    else if (p.spec.is_object()) {
        if (!checkKeys(p.spec, { "to", "push", "pop", "key", "op", "value", "expected", "when", "after", "internal" }, p.where, error)) return false;
        const int targets = int(p.spec.contains("to")) + int(p.spec.contains("push")) + int(p.spec.value("pop", false));
        if (targets != 1) {
            error = p.where + ": give exactly one of \"to\", \"push\" or \"pop\": true";
            return false;
        }
        if (p.spec.contains("to")) target = p.spec["to"].is_string() ? p.spec["to"].get<std::string>() : std::string();
        else if (p.spec.contains("push")) {
            t.op = Op::Push;
            target = p.spec["push"].is_string() ? p.spec["push"].get<std::string>() : std::string();
        } else t.op = Op::Pop;
        if (t.op != Op::Pop && target.empty()) {
            error = p.where + ": the target is a state's name";
            return false;
        }
        Guard& g = t.guard;
        if (p.spec.contains("key")) {
            if (!p.spec["key"].is_string()) {
                error = p.where + ": key is a blackboard name";
                return false;
            }
            g.key = p.spec["key"].get<std::string>();
            if (p.spec.contains("op")) {
                if (!p.spec["op"].is_string() || !ai::btOpFromName(p.spec["op"].get<std::string>(), g.op)) {
                    error = p.where + ": op is one of == != < <= > >=";
                    return false;
                }
                if (!p.spec.contains("value") || !valueFromJson(p.spec["value"], g.value)) {
                    error = p.where + ": a compare needs a \"value\" (number, true/false, text or [x, y, z])";
                    return false;
                }
                g.hasOp = true;
            } else if (p.spec.contains("value")) {
                // key + value without op: equality
                if (!valueFromJson(p.spec["value"], g.value)) {
                    error = p.where + ": value is a number, true/false, text or [x, y, z]";
                    return false;
                }
                g.hasOp = true;
            }
            g.expected = p.spec.value("expected", true);
        } else if (p.spec.contains("op") || p.spec.contains("value")) {
            error = p.where + ": a compare needs a \"key\"";
            return false;
        }
        if (p.spec.contains("when")) {
            if (!p.spec["when"].is_string()) {
                error = p.where + ": when is the name of a condition";
                return false;
            }
            g.condition = p.spec["when"].get<std::string>();
        }
        if (p.spec.contains("after")) {
            if (!p.spec["after"].is_number() || p.spec["after"].get<double>() < 0.0) {
                error = p.where + ": after is seconds";
                return false;
            }
            g.after = p.spec["after"].get<float>();
        }
        t.internal = p.spec.value("internal", false);
    } else {
        error = p.where + ": a transition is a state's name or an object like {\"to\": \"Run\"}";
        return false;
    }
    if (t.op != Op::Pop) {
        t.to = def.find(target);
        if (t.to == kNoState) {
            error = p.where + ": there is no state '" + target + "'";
            return false;
        }
    }
    if (t.event < 0 && t.guard.empty()) {
        error = p.where + ": an automatic transition needs a key, a \"when\" or an \"after\"";
        return false;
    }
    if (def.add(std::move(t)) < 0) {
        error = p.where + ": too many transitions";
        return false;
    }
    return true;
}

} // namespace

std::shared_ptr<Definition> Definition::fromJson(const json& spec, std::string& error) try {
    if (!spec.is_object()) {
        error = "a machine is an object with \"states\"";
        return nullptr;
    }
    if (!checkKeys(spec, { "name", "initial", "parallel", "history", "states", "transitions" }, "machine", error)) return nullptr;
    if (!spec.contains("states") || !spec["states"].is_array() || spec["states"].empty()) {
        error = "machine: \"states\" is a list with at least one state";
        return nullptr;
    }
    auto def = std::make_shared<Definition>();
    if (spec.contains("name")) def->m_name = spec["name"].is_string() ? spec["name"].get<std::string>() : std::string();
    std::vector<PendingTransition> pending;
    std::vector<std::pair<StateId, std::string>> initials;
    for (size_t k = 0; k < spec["states"].size(); ++k)
        if (!parseState(*def, spec["states"][k], kRoot, "states[" + std::to_string(k + 1) + "]", 1, pending, initials, error)) return nullptr;
    if (spec.value("parallel", false)) def->m_states[0].kind = Kind::Parallel;
    if (spec.contains("history")) {
        error = "machine: history goes on a state, not on the machine";
        return nullptr;
    }
    if (spec.contains("initial")) {
        if (!spec["initial"].is_string()) {
            error = "machine: initial is the name of a top-level state";
            return nullptr;
        }
        initials.emplace_back(kRoot, spec["initial"].get<std::string>());
    }
    for (const auto& [parent, name] : initials) {
        const StateId child = def->find(name);
        const State& p = def->state(parent);
        if (child == kNoState || def->state(child).parent != parent) {
            error = (parent == kRoot ? std::string("machine") : "state '" + p.name + "'") + ": initial '" + name + "' is not one of its states";
            return nullptr;
        }
        if (p.kind == Kind::Parallel) {
            error = "state '" + p.name + "': a parallel state runs all its states, it has no initial one";
            return nullptr;
        }
        def->setInitial(parent, child);
    }
    if (spec.contains("transitions")) {
        if (!spec["transitions"].is_array()) {
            error = "machine: \"transitions\" is a list";
            return nullptr;
        }
        for (size_t k = 0; k < spec["transitions"].size(); ++k) {
            const json& t = spec["transitions"][k];
            const std::string where = "transitions[" + std::to_string(k + 1) + "]";
            if (!t.is_object() || !t.contains("from") || !t["from"].is_string()) {
                error = where + ": needs \"from\" (a state, or \"*\" for anywhere)";
                return nullptr;
            }
            const std::string from = t["from"].get<std::string>();
            const StateId f = from == "*" ? kRoot : def->find(from);
            if (f == kNoState) {
                error = concat(where, ": there is no state '", from, "'");
                return nullptr;
            }
            json rest = t;
            rest.erase("from");
            std::string event;
            if (rest.contains("event")) {
                if (!rest["event"].is_string() || rest["event"].get<std::string>().empty()) {
                    error = where + ": event is a name";
                    return nullptr;
                }
                event = rest["event"].get<std::string>();
                rest.erase("event");
            }
            pending.push_back({ f, event, rest, where });
        }
    }
    for (const PendingTransition& p : pending)
        if (!parseTransition(*def, p, error)) return nullptr;
    if (!def->finalize(error)) return nullptr;
    return def;
} catch (const std::exception& e) {
    jsonread::refused(&error, e);
    return nullptr;
}

json Definition::toJson() const {
    std::function<json(StateId)> stateJson = [&](StateId id) {
        const State& s = m_states[size_t(id)];
        json j;
        j["name"] = s.name;
        if (s.kind == Kind::Parallel) j["parallel"] = true;
        if (s.history != History::None) j["history"] = historyName(s.history);
        if (s.kind == Kind::Compound && s.initial != s.children.front()) j["initial"] = m_states[size_t(s.initial)].name;
        if (!s.anim.empty()) {
            j["anim"] = s.anim;
            j["fade"] = double(std::lround(double(s.fade) * 1000.0)) / 1000.0; // 0.2, not 0.20000000298
            if (!s.loop) j["loop"] = false;
            if (s.speed != 1.0f) j["speed"] = double(std::lround(double(s.speed) * 1000.0)) / 1000.0;
        }
        if (s.layer.index >= 0) {
            if (s.layer.mask.empty() && s.layer.weight == 1.0f && !s.layer.additive) {
                j["layer"] = s.layer.index;
            } else {
                json l;
                l["index"] = s.layer.index;
                if (!s.layer.mask.empty()) l["mask"] = s.layer.mask;
                if (s.layer.weight != 1.0f) l["weight"] = double(std::lround(double(s.layer.weight) * 1000.0)) / 1000.0;
                if (s.layer.additive) l["additive"] = true;
                j["layer"] = std::move(l);
            }
        }
        if (!s.behaviour.empty()) j["behaviour"] = s.behaviour;
        if (!s.tags.empty()) j["tags"] = s.tags;
        if (!s.children.empty()) {
            json kids = json::array();
            for (StateId c : s.children) kids.push_back(stateJson(c));
            j["states"] = std::move(kids);
        }
        return j;
    };
    json out;
    if (!m_name.empty()) out["name"] = m_name;
    const State& root = m_states[0];
    if (root.kind == Kind::Parallel) out["parallel"] = true;
    if (root.kind == Kind::Compound && !root.children.empty() && root.initial != root.children.front()) out["initial"] = m_states[size_t(root.initial)].name;
    json states = json::array();
    for (StateId c : root.children) states.push_back(stateJson(c));
    out["states"] = std::move(states);
    json transitions = json::array();
    for (const Transition& t : m_transitions) {
        json j;
        j["from"] = t.from == kRoot ? std::string("*") : m_states[size_t(t.from)].name;
        if (t.event >= 0) j["event"] = m_events[size_t(t.event)];
        if (t.op == Op::Pop) j["pop"] = true;
        else j[t.op == Op::Push ? "push" : "to"] = m_states[size_t(t.to)].name;
        const Guard& g = t.guard;
        if (!g.key.empty()) {
            j["key"] = g.key;
            if (g.hasOp) {
                j["op"] = ai::btOpName(g.op);
                j["value"] = valueToJson(g.value);
            } else if (!g.expected) j["expected"] = false;
        }
        if (!g.condition.empty()) j["when"] = g.condition;
        if (g.after > 0.0f) j["after"] = g.after;
        if (t.internal) j["internal"] = true;
        // A C++ guard function has no text form: it is left out.
        transitions.push_back(std::move(j));
    }
    if (!transitions.empty()) out["transitions"] = std::move(transitions);
    return out;
}

// ============================================================== StateMachine

StateMachine::StateMachine(std::shared_ptr<const Definition> def, const Hooks* hooks) : m_def(std::move(def)), m_hooks(hooks) {
    const size_t n = m_def ? m_def->stateCount() : 0;
    m_current.assign(n, kNoState);
    m_active.assign(n, 0);
    m_history.assign(n, kNoState);
    m_time.assign(n, 0.0f);
    m_blocked.assign(n, 0);
    m_blockedList.reserve(n);
    m_entered.assign(n, 0);
    m_stackCurrent.assign(n * kMaxStack, kNoState);
    m_stackTime.assign(n * kMaxStack, 0.0f);
}

void StateMachine::resetArrays() {
    std::fill(m_current.begin(), m_current.end(), kNoState);
    std::fill(m_active.begin(), m_active.end(), uint8_t(0));
    std::fill(m_history.begin(), m_history.end(), kNoState);
    std::fill(m_time.begin(), m_time.end(), 0.0f);
    m_stackSize = 0;
    m_queueHead = m_queueSize = 0;
}

void StateMachine::callEnter(StateId s) {
    if (!m_hooks || !m_hooks->onEnter) return;
    const StateId was = m_hookState;
    m_hookState = s;
    ++m_hookDepth;
    m_hooks->onEnter(*this, s);
    --m_hookDepth;
    m_hookState = was;
}

void StateMachine::callExit(StateId s) {
    if (!m_hooks || !m_hooks->onExit) return;
    const StateId was = m_hookState;
    m_hookState = s;
    ++m_hookDepth;
    m_hooks->onExit(*this, s);
    --m_hookDepth;
    m_hookState = was;
}

void StateMachine::enterState(StateId s) {
    m_active[size_t(s)] = 1;
    m_entered[size_t(s)] = ++m_serial;
    m_time[size_t(s)] = 0.0f;
    m_current[size_t(s)] = kNoState;
    callEnter(s);
}

void StateMachine::exitState(StateId s) {
    exitChildren(s);
    callExit(s);
    m_active[size_t(s)] = 0;
    const StateId p = m_def->state(s).parent;
    if (p != kNoState) m_history[size_t(p)] = s;
}

void StateMachine::exitChildren(StateId s) {
    const State& st = m_def->state(s);
    if (st.kind == Kind::Compound) {
        const StateId c = m_current[size_t(s)];
        if (c != kNoState && m_active[size_t(c)]) exitState(c);
        m_current[size_t(s)] = kNoState;
    } else if (st.kind == Kind::Parallel) {
        for (auto it = st.children.rbegin(); it != st.children.rend(); ++it)
            if (m_active[size_t(*it)]) exitState(*it);
    }
}

void StateMachine::enterDefault(StateId s, bool deep) {
    enterState(s);
    enterChildren(s, deep);
}

void StateMachine::enterChildren(StateId s, bool deep) {
    const State& st = m_def->state(s);
    if (st.kind == Kind::Compound) {
        const StateId remembered = m_history[size_t(s)];
        const bool useHistory = remembered != kNoState && (deep || st.history != History::None);
        const StateId child = useHistory ? remembered : st.initial;
        m_current[size_t(s)] = child;
        enterDefault(child, useHistory && (deep || st.history == History::Deep));
    } else if (st.kind == Kind::Parallel) {
        for (StateId c : st.children) enterDefault(c, deep);
    }
}

void StateMachine::enterPath(const StateId* path, int count, int i) {
    const StateId s = path[i];
    enterState(s);
    if (i == count - 1) {
        enterChildren(s, false);
        return;
    }
    const StateId next = path[i + 1];
    const State& st = m_def->state(s);
    if (st.kind == Kind::Parallel) {
        for (StateId c : st.children) {
            if (c == next) enterPath(path, count, i + 1);
            else enterDefault(c, false);
        }
    } else {
        m_current[size_t(s)] = next;
        enterPath(path, count, i + 1);
    }
}

void StateMachine::changeTo(StateId source, StateId target, bool internal) {
    const Definition& d = *m_def;
    StateId domain;
    if (internal && d.isAncestor(source, target)) {
        if (target == source) return; // an internal self-transition changes nothing (its hook did the work)
        domain = source;
    } else {
        domain = d.commonAncestor(source, target);
        if (domain == source || domain == target) domain = d.state(domain).parent;
        if (domain == kNoState) domain = kRoot;
    }
    // The path below the domain down to the target.
    StateId path[Definition::kMaxDepth + 2];
    int count = 0;
    for (StateId s = target; s != domain && s != kNoState; s = d.state(s).parent) path[count++] = s;
    std::reverse(path, path + count);
    if (count == 0) { // target == domain (only the root): re-enter its children
        exitChildren(domain);
        enterChildren(domain, false);
        return;
    }
    const State& dom = d.state(domain);
    if (dom.kind == Kind::Parallel) {
        // Only the region holding the target is left and entered again;
        // the other regions keep running.
        const StateId region = path[0];
        if (m_active[size_t(region)]) exitState(region);
        enterPath(path, count, 0);
        return;
    }
    const StateId cur = m_current[size_t(domain)];
    if (cur != kNoState && m_active[size_t(cur)]) exitState(cur);
    m_current[size_t(domain)] = path[0];
    enterPath(path, count, 0);
}

void StateMachine::savePush() {
    const size_t n = m_current.size();
    if (m_stackSize == kMaxStack) {
        // Full: the oldest saved place is forgotten.
        std::move(m_stackCurrent.begin() + std::ptrdiff_t(n), m_stackCurrent.end(), m_stackCurrent.begin());
        std::move(m_stackTime.begin() + std::ptrdiff_t(n), m_stackTime.end(), m_stackTime.begin());
        --m_stackSize;
    }
    std::copy(m_current.begin(), m_current.end(), m_stackCurrent.begin() + std::ptrdiff_t(m_stackSize * n));
    std::copy(m_time.begin(), m_time.end(), m_stackTime.begin() + std::ptrdiff_t(m_stackSize * n));
    ++m_stackSize;
}

void StateMachine::enterRestored(StateId s, const StateId* current, const float* time) {
    enterState(s);
    m_time[size_t(s)] = time[s];
    const State& st = m_def->state(s);
    if (st.kind == Kind::Compound) {
        StateId c = current[s];
        if (c == kNoState) c = st.initial;
        m_current[size_t(s)] = c;
        enterRestored(c, current, time);
    } else if (st.kind == Kind::Parallel) {
        for (StateId c : st.children) enterRestored(c, current, time);
    }
}

void StateMachine::reconcile(StateId s, const StateId* current, const float* time) {
    const State& st = m_def->state(s);
    if (st.kind == Kind::Compound) {
        const StateId cur = m_current[size_t(s)];
        StateId want = current[s];
        if (want == kNoState) want = st.initial;
        if (cur == want && cur != kNoState && m_active[size_t(cur)]) {
            reconcile(cur, current, time);
            return;
        }
        if (cur != kNoState && m_active[size_t(cur)]) exitState(cur);
        m_current[size_t(s)] = want;
        enterRestored(want, current, time);
    } else if (st.kind == Kind::Parallel) {
        for (StateId c : st.children) reconcile(c, current, time);
    }
}

bool StateMachine::doPop() {
    if (m_stackSize == 0) return false;
    --m_stackSize;
    const size_t n = m_current.size();
    reconcile(kRoot, m_stackCurrent.data() + m_stackSize * n, m_stackTime.data() + m_stackSize * n);
    return true;
}

void StateMachine::take(int index) {
    const Transition& t = m_def->transitions()[size_t(index)];
    ++m_taken;
    if (m_hooks && m_hooks->onTransition) {
        ++m_hookDepth;
        m_hooks->onTransition(*this, index);
        --m_hookDepth;
    }
    switch (t.op) {
    case Op::Change: changeTo(t.from, t.to, t.internal); break;
    case Op::Push:
        savePush();
        changeTo(t.from, t.to, t.internal);
        break;
    case Op::Pop: doPop(); break;
    }
}

bool StateMachine::guardHolds(const Transition& t) const {
    const Guard& g = t.guard;
    if (g.after > 0.0f && m_time[size_t(t.from)] < g.after) return false;
    if (!g.key.empty()) {
        if (g.hasOp) {
            const ai::Blackboard::Value* v = m_board.find(g.key);
            if (!v || !ai::btCompare(*v, g.op, g.value)) return false;
        } else if (m_board.getBool(g.key) != g.expected) return false;
    }
    if (!g.condition.empty() && !(m_hooks && m_hooks->condition && m_hooks->condition(*this, g.condition))) return false;
    if (g.fn && !g.fn(*this)) return false;
    return t.op != Op::Pop || m_stackSize > 0; // nothing to go back to: a pop doesn't fire
}

bool StateMachine::offer(int event) {
    const Definition& d = *m_def;
    const std::vector<StateId>& states = d.statesFor(event);
    if (states.empty()) return false;
    const uint64_t before = m_serial;
    bool fired = false;
    for (StateId s : states) {
        // Inactive, already answered for by a child, or entered by this very event.
        if (!m_active[size_t(s)] || m_blocked[size_t(s)] || m_entered[size_t(s)] > before) continue;
        for (int idx : d.state(s).transitions) {
            const Transition& t = d.transitions()[size_t(idx)];
            if (t.event != event || !guardHolds(t)) continue;
            // A child answered: its parents don't, for this event.
            for (StateId p = d.state(s).parent; p != kNoState && !m_blocked[size_t(p)]; p = d.state(p).parent) {
                m_blocked[size_t(p)] = 1;
                m_blockedList.push_back(p);
            }
            take(idx);
            fired = true;
            break;
        }
    }
    for (StateId p : m_blockedList) m_blocked[size_t(p)] = 0;
    m_blockedList.clear();
    return fired;
}

bool StateMachine::enqueue(Item item) {
    if (m_queueSize == kMaxQueue) return false;
    m_queue[(m_queueHead + m_queueSize) % kMaxQueue] = item;
    ++m_queueSize;
    if (m_hookDepth == 0) process();
    return true;
}

void StateMachine::apply(const Item& item) {
    switch (item.kind) {
    case Item::Event: offer(item.value); break;
    case Item::Go:
    case Item::Push: {
        // From the deepest active parent of the target: going from
        // Combat.Attack to Combat.Defend leaves Attack only, not Combat.
        const StateId target = StateId(item.value);
        StateId from = m_def->state(target).parent;
        while (from != kRoot && !m_active[size_t(from)]) from = m_def->state(from).parent;
        if (item.kind == Item::Push) savePush();
        changeTo(from, target, true);
        ++m_taken;
        break;
    }
    case Item::Pop:
        if (doPop()) ++m_taken;
        break;
    }
}

void StateMachine::process() {
    if (m_processing || !m_started) return;
    m_processing = true;
    int chain = 0;
    bool autoOn = true;
    for (;;) {
        if (autoOn && offer(-1)) {
            if (++chain >= kMaxChain) {
                ++m_chainHits; // two states keep sending each other back: stop for this step
                autoOn = false;
            }
            continue;
        }
        if (m_queueSize == 0) break;
        const Item item = m_queue[m_queueHead];
        m_queueHead = (m_queueHead + 1) % kMaxQueue;
        --m_queueSize;
        apply(item);
        chain = 0;
    }
    m_processing = false;
}

void StateMachine::start() {
    if (m_started || !m_def || !m_def->finalized()) return;
    m_started = true;
    m_total = 0.0;
    enterDefault(kRoot, false);
    process();
}

void StateMachine::stop() {
    if (!m_started) return;
    exitState(kRoot);
    m_started = false;
    resetArrays();
}

bool StateMachine::send(int event) {
    if (!m_started || event < 0 || size_t(event) >= m_def->eventCount()) return false;
    return enqueue({ Item::Event, event });
}

bool StateMachine::send(const std::string& event) { return send(m_def ? m_def->findEvent(event) : -1); }

void StateMachine::update(float dt) {
    if (!m_started) return;
    if (!(dt >= 0.0f) || !std::isfinite(dt)) dt = 0.0f;
    m_total += double(dt);
    for (size_t i = 0; i < m_active.size(); ++i)
        if (m_active[i]) m_time[i] += dt;
    if (m_hooks && m_hooks->onUpdate) {
        ++m_hookDepth;
        // Definition order is parent first (a parent exists before its children).
        for (size_t i = 0; i < m_active.size(); ++i) {
            if (!m_active[i]) continue;
            const StateId was = m_hookState;
            m_hookState = StateId(i);
            m_hooks->onUpdate(*this, StateId(i), dt);
            m_hookState = was;
        }
        --m_hookDepth;
    }
    process();
}

bool StateMachine::go(StateId target) {
    if (!m_started || target <= kRoot || size_t(target) >= m_active.size()) return false;
    return enqueue({ Item::Go, target });
}

bool StateMachine::pushState(StateId target) {
    if (!m_started || target <= kRoot || size_t(target) >= m_active.size()) return false;
    return enqueue({ Item::Push, target });
}

bool StateMachine::popState() {
    if (!m_started || m_stackSize == 0) return false;
    return enqueue({ Item::Pop, 0 });
}

bool StateMachine::isIn(const std::string& nameOrPath) const { return isActive(m_def->find(nameOrPath)); }

float StateMachine::timeIn(StateId s) const { return isActive(s) ? m_time[size_t(s)] : 0.0f; }

std::vector<StateId> StateMachine::activeLeaves() const {
    std::vector<StateId> out;
    for (size_t i = 0; i < m_active.size(); ++i)
        if (m_active[i] && m_def->state(StateId(i)).kind == Kind::Leaf) out.push_back(StateId(i));
    return out;
}

std::string StateMachine::activePath() const {
    std::string out;
    for (StateId s : activeLeaves()) {
        if (!out.empty()) out += " | ";
        out += m_def->state(s).path;
    }
    return out;
}

std::string StateMachine::describe() const {
    std::ostringstream o;
    std::function<void(StateId, int)> walk = [&](StateId s, int depth) {
        const State& st = m_def->state(s);
        o << std::string(size_t(depth) * 2, ' ') << (m_active[size_t(s)] ? "* " : "  ") << st.name;
        if (st.kind == Kind::Parallel) o << " (parallel)";
        if (st.history != History::None) o << " (" << historyName(st.history) << " history)";
        if (m_active[size_t(s)] && s != kRoot) {
            o.setf(std::ios::fixed);
            o.precision(2);
            o << "  " << m_time[size_t(s)] << " s";
        }
        o << '\n';
        for (StateId c : st.children) walk(c, depth + 1);
    };
    walk(kRoot, 0);
    if (m_stackSize) o << "pushed: " << m_stackSize << '\n';
    return o.str();
}

// ---- Saving -------------------------------------------------------------------

Snapshot StateMachine::capture() const {
    Snapshot s;
    s.started = m_started;
    s.current = m_current;
    s.active = m_active;
    s.history = m_history;
    s.time = m_time;
    const size_t n = m_current.size();
    for (size_t k = 0; k < m_stackSize; ++k) {
        s.stackCurrent.emplace_back(m_stackCurrent.begin() + std::ptrdiff_t(k * n), m_stackCurrent.begin() + std::ptrdiff_t((k + 1) * n));
        s.stackTime.emplace_back(m_stackTime.begin() + std::ptrdiff_t(k * n), m_stackTime.begin() + std::ptrdiff_t((k + 1) * n));
    }
    for (const std::string& key : m_board.keys()) s.blackboard[key] = *m_board.find(key);
    s.totalTime = m_total;
    return s;
}

bool StateMachine::restore(const Snapshot& s) {
    const size_t n = m_current.size();
    if (s.current.size() != n || s.active.size() != n || s.history.size() != n || s.time.size() != n || s.stackCurrent.size() > kMaxStack ||
        s.stackCurrent.size() != s.stackTime.size())
        return false;
    for (size_t k = 0; k < s.stackCurrent.size(); ++k)
        if (s.stackCurrent[k].size() != n || s.stackTime[k].size() != n) return false;
    m_started = s.started;
    m_current = s.current;
    m_active = s.active;
    m_history = s.history;
    m_time = s.time;
    m_stackSize = s.stackCurrent.size();
    for (size_t k = 0; k < m_stackSize; ++k) {
        std::copy(s.stackCurrent[k].begin(), s.stackCurrent[k].end(), m_stackCurrent.begin() + std::ptrdiff_t(k * n));
        std::copy(s.stackTime[k].begin(), s.stackTime[k].end(), m_stackTime.begin() + std::ptrdiff_t(k * n));
    }
    m_board.clear();
    for (const auto& [key, value] : s.blackboard) m_board.put(key, value);
    m_total = s.totalTime;
    m_queueHead = m_queueSize = 0;
    return true;
}

void StateMachine::rebuildActive() {
    // From m_current: the root, and below every active state its current
    // child (compound, the initial one when it has none) or all children.
    std::fill(m_active.begin(), m_active.end(), uint8_t(0));
    const Definition& d = *m_def;
    m_active[0] = 1;
    for (size_t i = 0; i < m_active.size(); ++i) { // parents come first
        if (!m_active[i]) {
            m_current[i] = kNoState;
            continue;
        }
        const State& st = d.state(StateId(i));
        if (st.kind == Kind::Compound) {
            StateId c = m_current[i];
            if (c == kNoState || d.state(c).parent != StateId(i)) c = st.initial;
            m_current[i] = c;
            m_active[size_t(c)] = 1;
        } else if (st.kind == Kind::Parallel) {
            m_current[i] = kNoState;
            for (StateId c : st.children) m_active[size_t(c)] = 1;
        } else m_current[i] = kNoState;
    }
}

json StateMachine::save() const {
    // By state path, not index, so a save still loads after the machine
    // gains or loses states in the editor.
    const Definition& d = *m_def;
    auto pathOf = [&](StateId s) { return d.state(s).path; };
    auto currentJson = [&](const StateId* current, const float* time, const uint8_t* active) {
        json cur = json::object(), times = json::object();
        for (size_t i = 0; i < m_current.size(); ++i) {
            if (active && !active[i]) continue;
            if (current[i] != kNoState) cur[i == 0 ? std::string("*") : pathOf(StateId(i))] = pathOf(current[i]);
            if (i != 0 && (!active || active[i])) times[pathOf(StateId(i))] = time[i];
        }
        return json{ { "current", cur }, { "time", times } };
    };
    json j;
    j["machine"] = d.name();
    j["started"] = m_started;
    json now = currentJson(m_current.data(), m_time.data(), m_active.data());
    j["current"] = now["current"];
    j["time"] = now["time"];
    json hist = json::object();
    for (size_t i = 0; i < m_history.size(); ++i)
        if (m_history[i] != kNoState) hist[i == 0 ? std::string("*") : pathOf(StateId(i))] = pathOf(m_history[i]);
    j["history"] = hist;
    json stack = json::array();
    const size_t n = m_current.size();
    for (size_t k = 0; k < m_stackSize; ++k) {
        // A saved place: the current child of every compound that was active then.
        std::vector<uint8_t> act(n, 0);
        const StateId* cur = m_stackCurrent.data() + k * n;
        act[0] = 1;
        for (size_t i = 0; i < n; ++i) {
            if (!act[i]) continue;
            const State& st = d.state(StateId(i));
            if (st.kind == Kind::Compound && cur[i] != kNoState) act[size_t(cur[i])] = 1;
            else if (st.kind == Kind::Parallel)
                for (StateId c : st.children) act[size_t(c)] = 1;
        }
        stack.push_back(currentJson(cur, m_stackTime.data() + k * n, act.data()));
    }
    j["stack"] = stack;
    json bb = json::object();
    for (const std::string& key : m_board.keys()) bb[key] = valueToJson(*m_board.find(key));
    j["blackboard"] = bb;
    j["total"] = m_total;
    return j;
}

bool StateMachine::load(const json& j, std::string& error) try {
    if (!j.is_object() || !j.contains("current") || !j["current"].is_object()) {
        error = "not a saved state machine";
        return false;
    }
    const Definition& d = *m_def;
    const size_t n = m_current.size();
    auto readCurrent = [&](const json& cur, const json& times, StateId* outCurrent, float* outTime) {
        std::fill(outCurrent, outCurrent + n, kNoState);
        std::fill(outTime, outTime + n, 0.0f);
        if (cur.is_object())
            for (auto it = cur.begin(); it != cur.end(); ++it) {
                const StateId p = it.key() == "*" ? kRoot : d.find(it.key());
                const StateId c = it->is_string() ? d.find(it->get<std::string>()) : kNoState;
                if (p != kNoState && c != kNoState && d.state(c).parent == p) outCurrent[p] = c; // states renamed since: skipped
            }
        if (times.is_object())
            for (auto it = times.begin(); it != times.end(); ++it) {
                const StateId s = d.find(it.key());
                if (s != kNoState && it->is_number()) outTime[s] = it->get<float>();
            }
    };
    std::vector<StateId> cur(n);
    std::vector<float> time(n);
    readCurrent(j["current"], j.value("time", json::object()), cur.data(), time.data());
    const json stack = j.value("stack", json::array());
    if (!stack.is_array() || stack.size() > kMaxStack) {
        error = "the saved push stack is too deep";
        return false;
    }
    std::vector<StateId> hist(n, kNoState);
    if (j.contains("history") && j["history"].is_object())
        for (auto it = j["history"].begin(); it != j["history"].end(); ++it) {
            const StateId p = it.key() == "*" ? kRoot : d.find(it.key());
            const StateId c = it->is_string() ? d.find(it->get<std::string>()) : kNoState;
            if (p != kNoState && c != kNoState && d.state(c).parent == p) hist[size_t(p)] = c;
        }
    ai::Blackboard board;
    if (j.contains("blackboard") && j["blackboard"].is_object())
        for (auto it = j["blackboard"].begin(); it != j["blackboard"].end(); ++it) {
            ai::Blackboard::Value v;
            if (valueFromJson(*it, v)) board.put(it.key(), v);
        }
    // Everything read: now change the machine (no hooks run: a load puts it
    // back as it was, it doesn't play the way there).
    m_queueHead = m_queueSize = 0;
    m_started = j.value("started", true);
    m_current = cur;
    m_time = time;
    m_history = hist;
    if (m_started) rebuildActive();
    else std::fill(m_active.begin(), m_active.end(), uint8_t(0));
    for (size_t i = 0; i < n; ++i)
        if (!m_active[i]) m_time[i] = 0.0f;
    m_stackSize = stack.size();
    for (size_t k = 0; k < m_stackSize; ++k) {
        const json& e = stack[k];
        readCurrent(e.value("current", json::object()), e.value("time", json::object()), m_stackCurrent.data() + k * n, m_stackTime.data() + k * n);
    }
    m_board = std::move(board);
    m_total = j.value("total", 0.0);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(&error, e);
}

// ============================================================== MachineSet

MachineSet::MachineSet(std::shared_ptr<const Definition> def, Hooks hooks)
    : m_def(std::move(def)), m_userHooks(std::move(hooks)), m_counts(m_def ? m_def->stateCount() : 0, 0u) {
    m_hooks.onEnter = [this](StateMachine& m, StateId s) {
        ++m_counts[size_t(s)];
        if (m_userHooks.onEnter) m_userHooks.onEnter(m, s);
    };
    m_hooks.onExit = [this](StateMachine& m, StateId s) {
        if (m_counts[size_t(s)]) --m_counts[size_t(s)];
        if (m_userHooks.onExit) m_userHooks.onExit(m, s);
    };
    m_hooks.onUpdate = [this](StateMachine& m, StateId s, float dt) {
        if (m_userHooks.onUpdate) m_userHooks.onUpdate(m, s, dt);
    };
    m_hooks.onTransition = [this](StateMachine& m, int t) {
        if (m_userHooks.onTransition) m_userHooks.onTransition(m, t);
    };
    m_hooks.condition = [this](const StateMachine& m, const std::string& name) {
        return m_userHooks.condition ? m_userHooks.condition(m, name) : false;
    };
}

MachineSet::Handle MachineSet::add(uint64_t owner) {
    if (!m_def || !m_def->finalized() || m_owners.count(owner)) return {};
    uint32_t index;
    if (!m_free.empty()) {
        index = m_free.back();
        m_free.pop_back();
    } else {
        index = uint32_t(m_slots.size());
        m_slots.emplace_back();
    }
    Slot& slot = m_slots[index];
    slot.machine = std::make_unique<StateMachine>(m_def, &m_hooks);
    slot.machine->owner = owner;
    m_owners[owner] = index;
    slot.machine->start();
    return { index, slot.generation };
}

bool MachineSet::remove(Handle h) {
    StateMachine* m = get(h);
    if (!m) return false;
    m->stop();
    m_owners.erase(m->owner);
    Slot& slot = m_slots[h.index];
    slot.machine.reset();
    ++slot.generation;
    m_free.push_back(h.index);
    return true;
}

StateMachine* MachineSet::get(Handle h) {
    if (h.index >= m_slots.size() || m_slots[h.index].generation != h.generation) return nullptr;
    return m_slots[h.index].machine.get();
}

const StateMachine* MachineSet::get(Handle h) const {
    if (h.index >= m_slots.size() || m_slots[h.index].generation != h.generation) return nullptr;
    return m_slots[h.index].machine.get();
}

MachineSet::Handle MachineSet::find(uint64_t owner) const {
    auto it = m_owners.find(owner);
    if (it == m_owners.end()) return {};
    return { it->second, m_slots[it->second].generation };
}

void MachineSet::update(float dt) {
    for (Slot& s : m_slots)
        if (s.machine) s.machine->update(dt);
}

void MachineSet::broadcast(const std::string& event) {
    const int id = m_def ? m_def->findEvent(event) : -1;
    if (id < 0) return;
    for (Slot& s : m_slots)
        if (s.machine) s.machine->send(id);
}

size_t MachineSet::countIn(StateId s) const { return s >= 0 && size_t(s) < m_counts.size() ? m_counts[size_t(s)] : 0; }

void MachineSet::forEach(const std::function<void(StateMachine&)>& fn) {
    for (Slot& s : m_slots)
        if (s.machine) fn(*s.machine);
}

// ============================================================== Animation

Hooks animationHooks(AnimationTarget target, Hooks next) {
    Hooks h = next;
    h.onEnter = [animTarget = std::move(target), enter = std::move(next.onEnter)](StateMachine& m, StateId s) {
        const State& st = m.definition().state(s);
        if (!st.anim.empty() && animTarget.play) animTarget.play(st);
        if (enter) enter(m, s);
    };
    return h;
}

AnimationTarget animatorTarget(Animator& animator) {
    AnimationTarget t;
    t.play = [&animator](const State& st) {
        const int i = animator.findState(st.anim);
        if (i >= 0) animator.play(i, st.fade);
    };
    return t;
}

} // namespace khy::fsm
