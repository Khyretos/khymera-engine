#include "kke/MachineDoc.h"

#include <algorithm>
#include <functional>
#include <fstream>
#include <sstream>

namespace kke::editor {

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
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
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
    if (event.empty()) return "an event has a name";
    json next = m_spec;
    next["transitions"][index]["event"] = event;
    return commit(std::move(next));
}

std::string MachineDoc::removeTransition(size_t index) {
    if (index >= transitionCount()) return "there is no transition " + std::to_string(index + 1);
    json next = m_spec;
    next["transitions"].erase(next["transitions"].begin() + std::ptrdiff_t(index));
    if (next["transitions"].empty()) next.erase("transitions");
    return commit(std::move(next));
}

} // namespace kke::editor
