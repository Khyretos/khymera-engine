#include "khy/Isolation.h"
#include "khy/MachineDoc.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <fstream>
#include <sstream>

namespace khy::editor {

using json = nlohmann::json;

namespace {

// The state called `name` in a list of states (searching inside too), and the list that holds it.
json* findState(json& states, const std::string& name, json** holder = nullptr) {
    for (json& s : states) {
        if (s.value("name", std::string()) == name) {
            if (holder) *holder = &states;
            return &s;
        }
        if (s.contains("states"))
            if (json* inner = findState(s["states"], name, holder)) return inner;
    }
    return nullptr;
}

void namesIn(const json& state, std::vector<std::string>& out) {
    out.push_back(state.value("name", std::string()));
    if (state.contains("states"))
        for (const json& c : state["states"]) namesIn(c, out);
}

bool validName(const std::string& n) {
    if (n.empty() || n == "*") return false;
    return std::none_of(n.begin(), n.end(), [](char c) { return c == '.' || c == '/' || c == '\n' || c == '\t'; });
}

// A machine, flat: what Definition::toJson writes.
bool canonical(const json& spec, json& flat, std::string& error) {
    auto def = fsm::Definition::fromJson(spec, error);
    if (!def) return false;
    flat = def->toJson();
    return true;
}

// The same JSON with each object's keys in reading order (name first, states and transitions last) instead of alphabetical.
nlohmann::ordered_json readable(const json& j) {
    static const char* const first[] = { "name", "initial", "parallel", "history", "anim", "fade", "speed", "loop", "tags", "from", "event",
                                         "to", "push", "pop", "after", "key", "op", "value", "expected", "when", "internal" };
    static const char* const last[] = { "states", "transitions" };
    if (j.is_array()) {
        nlohmann::ordered_json a = nlohmann::ordered_json::array();
        for (const json& e : j) a.push_back(readable(e));
        return a;
    }
    if (!j.is_object()) return j;
    nlohmann::ordered_json o = nlohmann::ordered_json::object();
    auto take = [&](const char* k) {
        if (j.contains(k)) o[k] = readable(j[k]);
    };
    for (const char* k : first) take(k);
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string& k = it.key();
        if (std::find(std::begin(first), std::end(first), k) != std::end(first) || std::find(std::begin(last), std::end(last), k) != std::end(last)) continue;
        o[k] = readable(it.value());
    }
    for (const char* k : last) take(k);
    return o;
}

} // namespace

MachineDoc MachineDoc::blank(const std::string& name) {
    MachineDoc d;
    d.m_name = name;
    d.m_spec = { { "name", name }, { "states", json::array({ { { "name", "Idle" } } }) } };
    return d;
}

bool MachineDoc::parse(const std::string& text, MachineDoc& out, std::string& error) {
    json spec = json::parse(text, nullptr, false);
    if (spec.is_discarded()) {
        error = "not valid JSON";
        return false;
    }
    json flat;
    if (!canonical(spec, flat, error)) return false;
    MachineDoc d;
    d.m_spec = std::move(flat);
    d.m_name = d.m_spec.value("name", std::string());
    out = std::move(d);
    return true;
}

bool MachineDoc::load(const std::string& path, MachineDoc& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return parse(ss.str(), out, error);
}

bool MachineDoc::save(const std::string& path, std::string& error) {
    std::string e;
    if (!build(e)) {
        error = e;
        return false;
    }
    khy::isolation::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot write " + path;
        return false;
    }
    out << readable(m_spec).dump(2) << "\n";
    if (!out) {
        error = "writing " + path + " failed";
        return false;
    }
    m_dirty = false;
    return true;
}

std::shared_ptr<fsm::Definition> MachineDoc::build(std::string& error) const { return fsm::Definition::fromJson(m_spec, error); }

void MachineDoc::setName(const std::string& name) {
    json next = m_spec;
    if (name.empty()) next.erase("name");
    else next["name"] = name;
    if (commit(std::move(next)).empty()) m_name = name;
}

std::string MachineDoc::commit(json next) {
    json flat;
    std::string error;
    if (!canonical(next, flat, error)) return error;
    m_undo.push_back(std::move(m_spec));
    m_spec = std::move(flat);
    m_redo.clear();
    m_name = m_spec.value("name", std::string());
    m_dirty = true;
    ++m_revision;
    return std::string();
}

void MachineDoc::undo() {
    if (m_undo.empty()) return;
    m_redo.push_back(std::move(m_spec));
    m_spec = std::move(m_undo.back());
    m_undo.pop_back();
    m_name = m_spec.value("name", std::string());
    m_dirty = true;
    ++m_revision;
}

void MachineDoc::redo() {
    if (m_redo.empty()) return;
    m_undo.push_back(std::move(m_spec));
    m_spec = std::move(m_redo.back());
    m_redo.pop_back();
    m_name = m_spec.value("name", std::string());
    m_dirty = true;
    ++m_revision;
}

std::string MachineDoc::addState(const std::string& parent, const std::string& name, bool parallel) {
    if (!validName(name)) return "a state's name is a word (not empty, no dots, no *)";
    json next = m_spec;
    if (parent.empty()) {
        json s = { { "name", name } };
        if (parallel) s["parallel"] = true;
        next["states"].push_back(std::move(s));
    } else {
        json* p = findState(next["states"], parent);
        if (!p) return "there is no state '" + parent + "'";
        json s = { { "name", name } };
        if (parallel) s["parallel"] = true;
        (*p)["states"].push_back(std::move(s));
    }
    return commit(std::move(next));
}

std::string MachineDoc::removeState(const std::string& name) {
    json next = m_spec;
    json* holder = nullptr;
    json* s = findState(next["states"], name, &holder);
    if (!s) return "there is no state '" + name + "'";
    std::vector<std::string> gone;
    namesIn(*s, gone);
    const size_t at = size_t(s - &(*holder)[0]);
    holder->erase(holder->begin() + std::ptrdiff_t(at));
    // A compound state that lost its last child is a plain state again; an initial that pointed at the removed one is dropped.
    std::function<void(json&)> tidy = [&](json& states) {
        for (json& st : states) {
            if (st.contains("states")) {
                if (st["states"].empty()) st.erase("states");
                else tidy(st["states"]);
            }
            if (st.contains("initial") && std::find(gone.begin(), gone.end(), st["initial"].get<std::string>()) != gone.end()) st.erase("initial");
        }
    };
    tidy(next["states"]);
    if (next.contains("initial") && std::find(gone.begin(), gone.end(), next["initial"].get<std::string>()) != gone.end()) next.erase("initial");
    if (next.contains("transitions")) {
        json kept = json::array();
        for (const json& t : next["transitions"]) {
            bool drop = false;
            for (const char* key : { "from", "to", "push" })
                if (t.contains(key) && t[key].is_string() && std::find(gone.begin(), gone.end(), t[key].get<std::string>()) != gone.end()) drop = true;
            if (!drop) kept.push_back(t);
        }
        if (kept.empty()) next.erase("transitions");
        else next["transitions"] = std::move(kept);
    }
    return commit(std::move(next));
}

std::string MachineDoc::renameState(const std::string& from, const std::string& to) {
    if (!validName(to)) return "a state's name is a word (not empty, no dots, no *)";
    json next = m_spec;
    json* s = findState(next["states"], from);
    if (!s) return "there is no state '" + from + "'";
    if (from == to) return std::string();
    if (findState(next["states"], to)) return "there is already a state '" + to + "'";
    (*s)["name"] = to;
    std::function<void(json&)> fix = [&](json& states) {
        for (json& st : states) {
            if (st.contains("initial") && st["initial"] == from) st["initial"] = to;
            if (st.contains("states")) fix(st["states"]);
        }
    };
    fix(next["states"]);
    if (next.contains("initial") && next["initial"] == from) next["initial"] = to;
    if (next.contains("transitions"))
        for (json& t : next["transitions"])
            for (const char* key : { "from", "to", "push" })
                if (t.contains(key) && t[key] == from) t[key] = to;
    return commit(std::move(next));
}

std::string MachineDoc::setAnim(const std::string& state, const std::string& anim, float fade, float speed, bool loop) {
    json next = m_spec;
    json* s = findState(next["states"], state);
    if (!s) return "there is no state '" + state + "'";
    for (const char* key : { "anim", "fade", "speed", "loop" }) s->erase(key);
    if (!anim.empty()) {
        (*s)["anim"] = anim;
        (*s)["fade"] = fade;
        if (speed != 1.0f) (*s)["speed"] = speed;
        if (!loop) (*s)["loop"] = false;
    }
    return commit(std::move(next));
}

std::string MachineDoc::setInitial(const std::string& parent, const std::string& child) {
    json next = m_spec;
    if (parent.empty()) {
        next["initial"] = child;
    } else {
        json* p = findState(next["states"], parent);
        if (!p) return "there is no state '" + parent + "'";
        (*p)["initial"] = child;
    }
    return commit(std::move(next));
}

std::string MachineDoc::setParallel(const std::string& state, bool parallel) {
    json next = m_spec;
    json* s = findState(next["states"], state);
    if (!s) return "there is no state '" + state + "'";
    if (parallel) {
        (*s)["parallel"] = true;
        s->erase("initial"); // a parallel state has no initial child
    } else {
        s->erase("parallel");
    }
    return commit(std::move(next));
}

std::string MachineDoc::addTransition(const std::string& from, const std::string& event, const std::string& to, float after) {
    if (event.empty() && after <= 0.0f) return "a transition waits for an event or for some seconds";
    json t = { { "from", from } };
    if (!event.empty()) t["event"] = event;
    t["to"] = to;
    if (event.empty()) t["after"] = after;
    json next = m_spec;
    next["transitions"].push_back(std::move(t));
    return commit(std::move(next));
}

size_t MachineDoc::transitionCount() const { return m_spec.contains("transitions") ? m_spec["transitions"].size() : 0; }

std::string MachineDoc::setTransitionEvent(size_t index, const std::string& event) {
    if (index >= transitionCount()) return "there is no transition " + std::to_string(index + 1);
    json next = m_spec;
    json& t = next["transitions"][index];
    if (event.empty()) {
        if (transitionGuard(index).empty()) return "an arrow with no event needs a condition or some seconds first";
        t.erase("event");
    } else {
        t["event"] = event;
    }
    return commit(std::move(next));
}

namespace {

// A value as typed in a box: a number, true/false or [x, y, z] when it reads as one, otherwise text ("" quotes optional).
json valueFromText(const std::string& text) {
    json v = json::parse(text, nullptr, false);
    if (!v.is_discarded() && (v.is_number() || v.is_boolean() || v.is_array() || v.is_string())) return v;
    return text;
}

// As a person would type it back: 30 rather than 30.0 (the machine keeps numbers as floats).
std::string valueToText(const json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_number_float()) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%g", v.get<double>());
        return buf;
    }
    return v.dump();
}

} // namespace

ArrowGuard MachineDoc::transitionGuard(size_t index) const {
    ArrowGuard g;
    if (index >= transitionCount()) return g;
    const json& t = m_spec["transitions"][index];
    g.key = t.value("key", std::string());
    g.op = t.value("op", std::string());
    if (t.contains("value")) {
        g.value = valueToText(t["value"]);
        if (g.op.empty()) g.op = "=="; // key + value with no op compares for equality
    }
    g.expected = t.value("expected", true);
    g.when = t.value("when", std::string());
    g.after = t.value("after", 0.0f);
    g.internal = t.value("internal", false);
    return g;
}

std::string MachineDoc::setTransitionGuard(size_t index, const ArrowGuard& g) {
    if (index >= transitionCount()) return "there is no transition " + std::to_string(index + 1);
    if (g.key.empty() && !g.op.empty()) return "a compare needs the name of a value (the key)";
    if (!g.op.empty() && g.value.empty()) return "a compare needs a value to compare with";
    if (g.after < 0.0f) return "seconds are 0 or more";
    json next = m_spec;
    json& t = next["transitions"][index];
    if (!t.contains("event") && !t.contains("pop") && g.empty()) return "an arrow with no event needs a condition or some seconds";
    for (const char* k : { "key", "op", "value", "expected", "when", "after", "internal" }) t.erase(k);
    if (!g.key.empty()) {
        t["key"] = g.key;
        if (!g.op.empty()) {
            t["op"] = g.op;
            t["value"] = valueFromText(g.value);
        } else if (!g.expected) {
            t["expected"] = false;
        }
    }
    if (!g.when.empty()) t["when"] = g.when;
    if (g.after > 0.0f) t["after"] = g.after;
    if (g.internal) t["internal"] = true;
    return commit(std::move(next));
}

std::string MachineDoc::link(const std::string& from, const std::string& to, size_t* index) {
    if (from == to) return "drag onto another state to make an arrow";
    std::string base = to;
    if (!base.empty()) base[0] = char(std::tolower(static_cast<unsigned char>(base[0])));
    std::string event = base;
    for (int n = 2;; ++n) {
        bool taken = false;
        if (m_spec.contains("transitions"))
            for (const json& t : m_spec["transitions"])
                if (t.value("from", std::string()) == from && t.value("event", std::string()) == event) taken = true;
        if (!taken) break;
        event = base + std::to_string(n);
    }
    const size_t at = transitionCount();
    std::string error = addTransition(from, event, to);
    if (error.empty() && index) *index = at;
    return error;
}

std::string MachineDoc::setLayer(const std::string& state, const fsm::AnimLayerSpec& layer) {
    json next = m_spec;
    json* s = findState(next["states"], state);
    if (!s) return "there is no state '" + state + "'";
    s->erase("layer");
    if (layer.index >= 0) {
        if (layer.mask.empty() && layer.weight == 1.0f && !layer.additive) {
            (*s)["layer"] = layer.index;
        } else {
            json l;
            l["index"] = layer.index;
            if (!layer.mask.empty()) l["mask"] = layer.mask;
            if (layer.weight != 1.0f) l["weight"] = layer.weight;
            if (layer.additive) l["additive"] = true;
            (*s)["layer"] = std::move(l);
        }
    }
    return commit(std::move(next));
}

fsm::AnimLayerSpec MachineDoc::layer(const std::string& state) const {
    std::string error;
    const std::shared_ptr<fsm::Definition> def = build(error);
    if (!def) return {};
    const fsm::StateId s = def->find(state);
    return s == fsm::kNoState ? fsm::AnimLayerSpec{} : def->state(s).layer;
}

std::string MachineDoc::setBehaviour(const std::string& state, const std::string& behaviour) {
    json next = m_spec;
    json* s = findState(next["states"], state);
    if (!s) return "there is no state '" + state + "'";
    if (behaviour.empty()) s->erase("behaviour");
    else (*s)["behaviour"] = behaviour;
    return commit(std::move(next));
}

std::string MachineDoc::setTag(const std::string& state, const std::string& key, const std::string& value) {
    if (key.empty()) return "a tag has a name";
    json next = m_spec;
    json* s = findState(next["states"], state);
    if (!s) return "there is no state '" + state + "'";
    if (value.empty()) {
        if (!s->contains("tags") || !(*s)["tags"].contains(key)) return std::string();
        (*s)["tags"].erase(key);
        if ((*s)["tags"].empty()) s->erase("tags");
    } else {
        (*s)["tags"][key] = value;
    }
    return commit(std::move(next));
}

std::string MachineDoc::removeTransition(size_t index) {
    if (index >= transitionCount()) return "there is no transition " + std::to_string(index + 1);
    json next = m_spec;
    next["transitions"].erase(next["transitions"].begin() + std::ptrdiff_t(index));
    if (next["transitions"].empty()) next.erase("transitions");
    return commit(std::move(next));
}

} // namespace khy::editor
