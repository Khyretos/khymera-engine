#include "khy/ScriptStateMachine.h"
#include "khy/DataFile.h"
#include "khy/LuaAux.h"

#include "khy/ScriptVM.h"
#include "khy/Concat.h"
#include "khy/Log.h"

#include <lua.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace khy {

using nlohmann::json;
using fsm::StateId;

namespace {

bool readValue(lua_State* L, int index, ai::Blackboard::Value& out) {
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN: out = lua_toboolean(L, index) != 0; return true;
    case LUA_TNUMBER: {
        const double d = lua_tonumber(L, index);
        if (!std::isfinite(d)) return false;
        out = d;
        return true;
    }
    case LUA_TSTRING: out = std::string(lua_tostring(L, index)); return true;
    case LUA_TTABLE: out = ScriptVM::toVec3(L, index); return true;
    default: return false;
    }
}

void pushValue(lua_State* L, const ai::Blackboard::Value& v) {
    if (const bool* b = std::get_if<bool>(&v)) lua_pushboolean(L, *b);
    else if (const double* d = std::get_if<double>(&v)) lua_pushnumber(L, *d);
    else if (const std::string* s = std::get_if<std::string>(&v)) lua_pushlstring(L, s->data(), s->size());
    else ScriptVM::pushVec3(L, std::get<glm::vec3>(v));
}

bool isFunctionName(const json& j) { return j.is_string() && j.get<std::string>().rfind("lua#", 0) == 0; }

// The enter / exit / update functions of every state, taken out of the spec
// (Definition::fromJson doesn't know them): state name -> {kind -> "lua#N"}.
bool takeStateFunctions(json& states, std::map<std::string, std::map<std::string, std::string>>& out, const std::string& where,
                        std::string& error) {
    if (!states.is_array()) return true; // fromJson says what is wrong
    for (size_t k = 0; k < states.size(); ++k) {
        json& s = states[k];
        if (!s.is_object()) continue;
        const std::string name = s.contains("name") && s["name"].is_string() ? s["name"].get<std::string>() : std::string();
        for (const char* kind : { "enter", "exit", "update" }) {
            if (!s.contains(kind)) continue;
            if (!isFunctionName(s[kind])) {
                error = khy::concat(where, "[", std::to_string(k + 1), "] '", name, "': ", kind, " is a function");
                return false;
            }
            out[name][kind] = s[kind].get<std::string>();
            s.erase(kind);
        }
        if (s.contains("states") && !takeStateFunctions(s["states"], out, where + "[" + std::to_string(k + 1) + "].states", error)) return false;
    }
    return true;
}

} // namespace

fsm::StateMachine* ScriptStateMachine::machine(int id) {
    Machine* m = find(id);
    return m ? m->sm.get() : nullptr;
}

std::vector<ScriptStateMachine::MachineInfo> ScriptStateMachine::machines() const {
    std::vector<MachineInfo> out;
    out.reserve(m_machines.size());
    for (const auto& [id, m] : m_machines) {
        MachineInfo info;
        info.id = id;
        info.source = m->source;
        info.definition = m->def && m->def->def ? m->def->def->name() : std::string();
        info.thing = m->thing;
        info.model = m->hasModel ? m->model : 0;
        info.autoStep = m->autoStep;
        info.machine = m->sm.get();
        info.behaviours = m->trees;
        out.push_back(std::move(info));
    }
    return out;
}

bool ScriptStateMachine::send(int id, const std::string& event, bool* taken, std::string* error) {
    Machine* m = find(id);
    if (!m) {
        if (error) *error = "no state machine " + std::to_string(id);
        return false;
    }
    bool took = false;
    std::string why;
    const bool ok = run(*m, nullptr, [m, &event, &took] { took = m->sm->send(event); }, why);
    if (taken) *taken = took;
    if (error) *error = why;
    return ok;
}

bool ScriptStateMachine::go(int id, const std::string& state, std::string* error) {
    Machine* m = find(id);
    if (!m) {
        if (error) *error = "no state machine " + std::to_string(id);
        return false;
    }
    const fsm::StateId s = m->sm->definition().find(state);
    if (s == fsm::kNoState || s == fsm::kRoot) {
        if (error) *error = "the machine has no state '" + state + "'";
        return false;
    }
    std::string why;
    const bool ok = run(*m, nullptr, [m, s] { m->sm->go(s); }, why);
    if (error) *error = why;
    return ok;
}

ScriptStateMachine::Machine* ScriptStateMachine::find(int id) {
    const auto it = m_machines.find(id);
    return it == m_machines.end() ? nullptr : it->second.get();
}

// A Lua value as the JSON Definition::fromJson reads; functions become
// "lua#N" names whose refs `def` keeps.
bool ScriptStateMachine::toSpec(lua_State* L, int index, int depth, LuaDef& def, json& out, std::string& error) {
    index = lua_absindex(L, index);
    if (depth > 64) {
        error = "the table is nested too deep (does it contain itself?)";
        return false;
    }
    if (!lua_checkstack(L, 8)) {
        error = "too deep for Lua's stack";
        return false;
    }
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN: out = lua_toboolean(L, index) != 0; return true;
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) out = int64_t(lua_tointeger(L, index));
        else out = lua_tonumber(L, index);
        return true;
    case LUA_TSTRING: out = std::string(lua_tostring(L, index)); return true;
    case LUA_TFUNCTION: {
        const std::string name = "lua#" + std::to_string(m_nextFn++);
        const int ref = m_vm->ref(L, index);
        def.refs.push_back(ref);
        def.conditions[name] = ref;
        out = name;
        return true;
    }
    case LUA_TTABLE: {
        // Vec(x, y, z) or {x=, y=, z=}: [x, y, z]
        lua_getfield(L, index, "x");
        lua_getfield(L, index, "y");
        lua_getfield(L, index, "z");
        const bool vec = lua_isnumber(L, -3) && lua_isnumber(L, -2) && lua_isnumber(L, -1);
        lua_pop(L, 3);
        if (vec) {
            const glm::vec3 v = ScriptVM::toVec3(L, index);
            out = json::array({ v.x, v.y, v.z });
            return true;
        }
        const lua_Integer n = lua_Integer(lua_rawlen(L, index));
        size_t keys = 0;
        bool allStrings = true;
        lua_pushnil(L);
        while (lua_next(L, index) != 0) {
            ++keys;
            if (lua_type(L, -2) != LUA_TSTRING) allStrings = false;
            lua_pop(L, 1);
        }
        if (n > 0 && keys == size_t(n)) {
            out = json::array();
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, index, i);
                json item;
                const bool ok = toSpec(L, -1, depth + 1, def, item, error);
                lua_pop(L, 1);
                if (!ok) return false;
                out.push_back(std::move(item));
            }
            return true;
        }
        if (!allStrings) {
            error = "a table mixes a list with named fields";
            return false;
        }
        out = json::object();
        lua_pushnil(L);
        while (lua_next(L, index) != 0) {
            const std::string key = lua_tostring(L, -2);
            json item;
            if (!toSpec(L, -1, depth + 1, def, item, error)) {
                lua_pop(L, 2);
                return false;
            }
            out[key] = std::move(item);
            lua_pop(L, 1);
        }
        return true;
    }
    default:
        error = std::string("a ") + luaL_typename(L, index) + " can't be part of a state machine";
        return false;
    }
}

std::shared_ptr<ScriptStateMachine::LuaDef> ScriptStateMachine::build(lua_State* L, int index, const std::string& source, std::string& error) {
    auto def = std::make_shared<LuaDef>();
    def->source = source;
    def->vm = m_vm;
    json spec;
    auto fail = []() -> std::shared_ptr<LuaDef> { return nullptr; }; // def's refs go with it
    if (lua_type(L, index) == LUA_TSTRING) {
        spec = datafile::parseJsonSafe(lua_tostring(L, index));
        if (spec.is_discarded()) {
            error = "the text is not valid JSON";
            return fail();
        }
    } else if (!toSpec(L, index, 0, *def, spec, error)) {
        return fail();
    }
    std::map<std::string, std::map<std::string, std::string>> functions;
    if (spec.is_object() && spec.contains("states") && !takeStateFunctions(spec["states"], functions, "states", error)) return fail();
    def->def = fsm::Definition::fromJson(spec, error);
    if (!def->def) return fail();
    const size_t n = def->def->stateCount();
    def->enter.assign(n, 0);
    def->exit.assign(n, 0);
    def->update.assign(n, 0);
    for (const auto& [state, kinds] : functions) {
        const StateId s = def->def->find(state);
        if (s == fsm::kNoState) continue;
        for (const auto& [kind, name] : kinds) {
            const int ref = def->conditions[name];
            if (kind == "enter") def->enter[size_t(s)] = ref;
            else if (kind == "exit") def->exit[size_t(s)] = ref;
            else def->update[size_t(s)] = ref;
        }
    }
    return def;
}

bool ScriptStateMachine::callFunction(int ref, const std::string& source, const std::function<int(lua_State*)>& push, bool* result) {
    if (ref <= 0) return false;
    Caller* c = m_caller;
    if (c && c->L) {
        if (!c->error.empty()) return false; // an earlier function already failed in this call
        lua_State* L = c->L;
        if (!lua_checkstack(L, 8)) {
            c->error = "out of Lua stack";
            return false;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            c->error = "a function of this machine is gone (the script that made it was unloaded)";
            return false;
        }
        const int nargs = push(L);
        if (lua_pcall(L, nargs, result ? 1 : 0, 0) != LUA_OK) {
            const char* msg = lua_tostring(L, -1);
            c->error = msg ? msg : "error";
            lua_pop(L, 1);
            return false;
        }
        if (result) {
            *result = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        return true;
    }
    if (!result) return m_vm->callRef(ref, source, push);
    bool answer = false;
    const bool ok = m_vm->callRefResults(ref, source, push, 1, [&answer](lua_State* L) { answer = lua_toboolean(L, -1) != 0; });
    *result = ok && answer;
    return ok;
}

void ScriptStateMachine::makeHooks(Machine& m) {
    const int id = m.id;
    auto pushState = [id](StateId s, const fsm::StateMachine& sm) {
        return [id, s, &sm](lua_State* L) {
            lua_pushinteger(L, id);
            const std::string& name = sm.definition().state(s).name;
            lua_pushlstring(L, name.data(), name.size());
            return 2;
        };
    };
    m.hooks.onEnter = [this, &m, pushState](fsm::StateMachine& sm, StateId s) {
        const fsm::Definition& def = sm.definition();
        const fsm::State& st = def.state(s);
        if (m.hasModel && playAnimation) {
            if (!def.layered()) {
                if (!st.anim.empty()) playAnimation(m.model, st, nullptr);
            } else { // G158: every clip goes through the model's layers
                static const fsm::AnimLayerSpec base = [] {
                    fsm::AnimLayerSpec b;
                    b.index = 0;
                    return b;
                }();
                const StateId ls = def.layerState(s);
                const fsm::AnimLayerSpec* layer = ls == fsm::kNoState ? &base : &def.state(ls).layer;
                if (!st.anim.empty() || (st.kind == fsm::Kind::Leaf && layer->index > 0)) playAnimation(m.model, st, layer);
            }
        }
        if (!st.behaviour.empty() && startBehaviour) { // G158: the state runs its tree while it is active
            std::string error;
            if (const int tree = startBehaviour(st.behaviour, error)) m.trees.emplace_back(s, tree);
            else log::get("Script")->warn("fsm {}: state '{}' runs behaviour '{}': {}", m.id, st.name, st.behaviour, error);
        }
        if (const int ref = m.def->enter[size_t(s)]) callFunction(ref, m.def->source, pushState(s, sm), nullptr);
    };
    m.hooks.onExit = [this, &m, pushState](fsm::StateMachine& sm, StateId s) {
        if (const int ref = m.def->exit[size_t(s)]) callFunction(ref, m.def->source, pushState(s, sm), nullptr);
        for (size_t i = m.trees.size(); i-- > 0;)
            if (m.trees[i].first == s) {
                if (stopBehaviour) stopBehaviour(m.trees[i].second);
                m.trees.erase(m.trees.begin() + std::ptrdiff_t(i));
            }
    };
    m.hooks.onUpdate = [this, &m, id](fsm::StateMachine&, StateId s, float dt) {
        if (tickBehaviour)
            for (size_t i = 0; i < m.trees.size(); ++i) {
                if (m.trees[i].first != s) continue;
                std::string error;
                if (!tickBehaviour(m.trees[i].second, dt, error) && error != m.treeError) {
                    m.treeError = error;
                    log::get("Script")->warn("fsm {}: behaviour of '{}': {}", m.id, m.sm->definition().state(s).name, error);
                }
            }
        if (const int ref = m.def->update[size_t(s)])
            callFunction(ref, m.def->source, [id, dt](lua_State* L) {
                lua_pushinteger(L, id);
                lua_pushnumber(L, double(dt));
                return 2;
            }, nullptr);
    };
    m.hooks.condition = [this, &m, id](const fsm::StateMachine&, const std::string& name) {
        int ref = 0;
        std::string source = m.def->source;
        if (const auto it = m.def->conditions.find(name); it != m.def->conditions.end()) ref = it->second;
        else if (const auto nt = m_named.find(name); nt != m_named.end()) {
            source = nt->second.first;
            ref = nt->second.second;
        } else {
            if (m_caller && m_caller->error.empty()) m_caller->error = "no condition '" + name + "' (fsm.condition(name, function) makes one)";
            return false;
        }
        bool yes = false;
        callFunction(ref, source, [id](lua_State* L) {
            lua_pushinteger(L, id);
            return 1;
        }, &yes);
        return yes;
    };
}

void ScriptStateMachine::fireChanged(Machine& m, const std::string& from) {
    const std::string to = m.sm->activePath();
    if (to == from) return;
    auto push = [&m, &to, &from](lua_State* L) {
        lua_createtable(L, 0, 4);
        lua_pushinteger(L, m.id);
        lua_setfield(L, -2, "machine");
        lua_pushlstring(L, to.data(), to.size());
        lua_setfield(L, -2, "state");
        lua_pushlstring(L, from.data(), from.size());
        lua_setfield(L, -2, "from");
        if (m.thing != 0) {
            lua_pushinteger(L, lua_Integer(m.thing));
            lua_setfield(L, -2, "thing");
        }
        return 1;
    };
    Caller* c = m_caller;
    if (c && c->L) {
        if (!c->error.empty()) return;
        lua_State* L = c->L;
        if (!lua_checkstack(L, 8)) return;
        lua_getglobal(L, "hook");
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            return;
        }
        lua_getfield(L, -1, "Run");
        lua_remove(L, -2);
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            return;
        }
        lua_pushliteral(L, "StateChanged");
        const int n = push(L);
        if (lua_pcall(L, 1 + n, 0, 0) != LUA_OK) {
            const char* msg = lua_tostring(L, -1);
            c->error = std::string("StateChanged: ") + (msg ? msg : "error");
            lua_pop(L, 1);
        }
        return;
    }
    m_vm->callHookWith("StateChanged", push);
}

bool ScriptStateMachine::run(Machine& m, lua_State* L, const std::function<void()>& op, std::string& error) {
    if (m.busy) { // from one of its own functions: the machine queues it
        op();
        return true;
    }
    const int id = m.id;
    m.busy = true;
    Caller c;
    c.L = L;
    Caller* previous = m_caller;
    m_caller = &c;
    const std::string from = m.sm->activePath();
    op();
    fireChanged(m, from);
    m_caller = previous;
    if (Machine* again = find(id)) again->busy = false;
    error = c.error;
    return error.empty();
}

void ScriptStateMachine::dropTrees(Machine& m) {
    if (stopBehaviour)
        for (const auto& [state, tree] : m.trees) stopBehaviour(tree);
    m.trees.clear();
}

void ScriptStateMachine::destroy(int id) {
    if (Machine* m = find(id)) dropTrees(*m);
    m_machines.erase(id);
}

ScriptStateMachine::LuaDef::~LuaDef() {
    if (vm)
        for (int r : refs) vm->unref(r);
}

void ScriptStateMachine::release(const std::string& source) {
    // Its machines, and other scripts' machines of its definitions (their
    // functions belong to the script that is going).
    for (auto it = m_machines.begin(); it != m_machines.end();) {
        if (it->second->source == source || it->second->def->source == source) {
            dropTrees(*it->second);
            it = m_machines.erase(it);
        }
        else ++it;
    }
    for (auto it = m_defs.begin(); it != m_defs.end();) {
        if (it->second->source == source) it = m_defs.erase(it);
        else ++it;
    }
    for (auto it = m_named.begin(); it != m_named.end();) {
        if (it->second.first == source) {
            if (m_vm) m_vm->unref(it->second.second);
            it = m_named.erase(it);
        } else ++it;
    }
}

std::shared_ptr<ScriptStateMachine::LuaDef> ScriptStateMachine::fromFile(const std::string& name, std::string& error) {
    if (name.empty() || name.find_first_of("/\\.") != std::string::npos) return nullptr; // a plain name only
    const std::vector<std::filesystem::path> folders = machineFolders ? machineFolders() : std::vector<std::filesystem::path>{};
    for (const std::filesystem::path& folder : folders) {
        const std::filesystem::path path = folder / (name + ".fsm.json");
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) continue;
        std::ifstream in(path, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        lua_State* L = m_vm ? m_vm->state() : nullptr;
        if (!L) return nullptr;
        const std::string body = text.str();
        lua_pushlstring(L, body.data(), body.size());
        auto def = build(L, -1, "", error);
        lua_pop(L, 1);
        if (!def) {
            error = path.string() + ": " + error;
            return nullptr;
        }
        def->def->setName(name);
        m_files[name] = { path, std::filesystem::last_write_time(path, ec) };
        return def;
    }
    return nullptr;
}

void ScriptStateMachine::reloadFiles() {
    for (auto& [name, file] : m_files) {
        std::error_code ec;
        const auto written = std::filesystem::last_write_time(file.path, ec);
        if (ec || written == file.written) continue;
        file.written = written;
        std::string error;
        const std::shared_ptr<LuaDef> old = m_defs[name];
        std::shared_ptr<LuaDef> def = fromFile(name, error);
        if (!def) {
            log::get("Script")->warn("fsm: {} changed but doesn't load ({}); its machines keep the old one", name, error);
            continue;
        }
        m_defs[name] = def;
        int moved = 0;
        for (auto& entry : m_machines) {
            auto& m = entry.second;
            if (m->def != old || m->busy) continue;
            // the same state when the new machine has it, else its start
            const std::vector<StateId> leaves = m->sm->activeLeaves();
            const std::string where = leaves.empty() ? std::string() : m->sm->definition().state(leaves.front()).name;
            auto board = m->sm->blackboard();
            dropTrees(*m); // the new machine's states start theirs again
            m->def = def;
            m->sm = std::make_unique<fsm::StateMachine>(def->def, &m->hooks);
            m->sm->owner = uint64_t(m->thing);
            m->sm->blackboard() = board;
            makeHooks(*m);
            std::string err;
            run(*m, nullptr, [&] {
                m->sm->start();
                const StateId s = where.empty() ? fsm::kNoState : def->def->find(where);
                if (s != fsm::kNoState && s != fsm::kRoot) m->sm->go(s);
            }, err);
            ++moved;
        }
        log::get("Script")->info("fsm: {} reloaded from {}, {} machine(s) go on with it", name, file.path.filename().string(), moved);
    }
}

void ScriptStateMachine::update(float dt) {
    m_sinceFileCheck += dt;
    if (!m_files.empty() && m_sinceFileCheck >= 0.5f) {
        m_sinceFileCheck = 0.0f;
        reloadFiles();
    }
    m_step.clear();
    for (const auto& [id, m] : m_machines)
        if (m->autoStep && !m->busy) m_step.push_back(id);
    for (int id : m_step) {
        Machine* m = find(id);
        if (!m || m->busy) continue;
        std::string error;
        run(*m, nullptr, [m, dt] { m->sm->update(dt); }, error);
    }
}

void ScriptStateMachine::bind(ScriptVM& vm) {
    m_vm = &vm;
    auto machineArg = [this](lua_State* L, int idx, const char* what) -> Machine& {
        const int id = static_cast<int>(luaL_checkinteger(L, idx));
        Machine* m = find(id);
        if (!m) khy::luaError(L, "%s: no state machine %d (destroyed, or its script was reloaded)", what, id);
        return *m;
    };
    auto stateArg = [](lua_State* L, int idx, const Machine& m, const char* what) -> StateId {
        const char* name = luaL_checkstring(L, idx);
        const StateId s = m.sm->definition().find(name);
        if (s == fsm::kNoState || s == fsm::kRoot) khy::luaError(L, "%s: the machine has no state '%s'", what, name);
        return s;
    };
    // Runs op with Lua functions allowed, raising their first error to the caller.
    auto runOrRaise = [this](lua_State* L, Machine& m, const char* what, const std::function<void()>& op) {
        std::string error;
        if (!run(m, L, op, error)) khy::luaError(L, "%s: %s", what, error.c_str());
    };

    using namespace api_type;
    auto api = [](const char* name, const char* label, const char* doc, std::vector<ApiParam> params, ApiParam result = {}, bool pure = false) {
        ApiFunction f;
        f.table = "fsm";
        f.name = name;
        f.label = label;
        f.doc = doc;
        f.category = "State machines";
        f.params = std::move(params);
        f.result = std::move(result);
        f.pure = pure;
        return f;
    };
    const ApiParam machineParam{ "machine", Number, "Machine", "" };

    // fsm.define(name, spec): a machine shape fsm.create can make by name.
    vm.registerFunction("fsm", "define", [this, &vm](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (!lua_istable(L, 2) && !lua_isstring(L, 2)) khy::luaError(L, "fsm.define: the machine is a table or a JSON text");
        std::string error;
        auto def = build(L, 2, vm.currentSource(), error);
        if (!def) khy::luaError(L, "fsm.define: %s", error.c_str());
        def->def->setName(name);
        m_defs[name] = std::move(def);
        return 0;
    });

    // fsm.condition(name, function(m) -> bool): a condition any machine's "when" can name.
    vm.registerFunction("fsm", "condition", [this, &vm](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TFUNCTION);
        if (const auto it = m_named.find(name); it != m_named.end()) vm.unref(it->second.second);
        m_named[name] = { vm.currentSource(), vm.ref(L, 2) };
        return 0;
    });

    // fsm.create(name | spec [, {thing=, model=, auto=true}]) -> machine
    vm.registerFunction(api("create", "Start a state machine", "Starts a machine made with fsm.define (it steps by itself every frame)",
                            { ApiParam{ "name", Text, "Machine", "" }, ApiParam{ "thing", Thing, "For", "nil" } }, machineParam),
                        [this, &vm](lua_State* L) {
        if (m_machines.size() >= kMaxMachines) khy::luaError(L, "fsm.create: %d machines already (fsm.destroy the ones you don't need)", int(kMaxMachines));
        std::shared_ptr<LuaDef> def;
        if (lua_type(L, 1) == LUA_TSTRING && lua_tostring(L, 1)[0] != '{') {
            const std::string name = lua_tostring(L, 1);
            const auto it = m_defs.find(name);
            if (it != m_defs.end()) {
                def = it->second;
            } else {
                // a saved machine (animation/<name>.fsm.json, the editor's)
                std::string error;
                def = fromFile(name, error);
                if (!def && !error.empty()) khy::luaError(L, "fsm.create: %s", error.c_str());
                if (!def) khy::luaError(L, "fsm.create: no machine called '%s' (fsm.define it first, or save animation/%s.fsm.json)", name.c_str(), name.c_str());
                m_defs[name] = def;
            }
        } else {
            if (!lua_istable(L, 1) && !lua_isstring(L, 1)) khy::luaError(L, "fsm.create: give a machine's name, a table or a JSON text");
            std::string error;
            def = build(L, 1, vm.currentSource(), error);
            if (!def) khy::luaError(L, "fsm.create: %s", error.c_str());
        }
        auto m = std::make_unique<Machine>();
        m->id = m_nextId++;
        m->source = vm.currentSource();
        m->def = def;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "thing");
            if (lua_isinteger(L, -1)) m->thing = lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "model");
            if (lua_isinteger(L, -1)) {
                m->model = uint64_t(lua_tointeger(L, -1));
                m->hasModel = true;
            }
            lua_pop(L, 1);
            m->autoStep = ScriptVM::fieldBool(L, 2, "auto", true);
        } else if (lua_isinteger(L, 2)) {
            m->thing = lua_tointeger(L, 2); // the node graph's "For" pin
        }
        m->sm = std::make_unique<fsm::StateMachine>(def->def, &m->hooks);
        m->sm->owner = uint64_t(m->thing);
        makeHooks(*m);
        Machine& ref = *m;
        m_machines[m->id] = std::move(m);
        const int id = ref.id;
        std::string error;
        if (!run(ref, L, [&ref] { ref.sm->start(); }, error)) {
            destroy(id);
            khy::luaError(L, "fsm.create: %s", error.c_str());
        }
        lua_pushinteger(L, id);
        return 1;
    });

    vm.registerFunction(api("send", "Send an event", "Tells a state machine something happened (\"see\", \"hit\"); it changes state if a transition listens",
                            { machineParam, ApiParam{ "event", Text, "Event", "\"go\"" } }, ApiParam{ "taken", Bool, "Known", "" }),
                        [machineArg, runOrRaise](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.send");
        const std::string event = luaL_checkstring(L, 2);
        bool taken = false;
        runOrRaise(L, m, "fsm.send", [&] { taken = m.sm->send(event); });
        lua_pushboolean(L, taken);
        return 1;
    });

    vm.registerFunction("fsm", "update", [machineArg, runOrRaise](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.update");
        const double dt = luaL_checknumber(L, 2);
        if (!std::isfinite(dt) || dt < 0.0) khy::luaError(L, "fsm.update: the time step is seconds, 0 or more");
        runOrRaise(L, m, "fsm.update", [&] { m.sm->update(float(dt)); });
        return 0;
    });

    vm.registerFunction(api("go", "Change state", "Puts a state machine in this state now, from wherever it is",
                            { machineParam, ApiParam{ "state", Text, "State", "" } }),
                        [machineArg, stateArg, runOrRaise](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.go");
        const StateId s = stateArg(L, 2, m, "fsm.go");
        runOrRaise(L, m, "fsm.go", [&] { m.sm->go(s); });
        return 0;
    });

    vm.registerFunction(api("push", "Push a state", "Goes to this state and remembers where it was, for Go back (a pause menu, a stagger)",
                            { machineParam, ApiParam{ "state", Text, "State", "" } }),
                        [machineArg, stateArg, runOrRaise](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.push");
        const StateId s = stateArg(L, 2, m, "fsm.push");
        runOrRaise(L, m, "fsm.push", [&] { m.sm->pushState(s); });
        return 0;
    });

    vm.registerFunction(api("pop", "Go back", "Goes back to where the machine was before the last Push a state", { machineParam },
                            ApiParam{ "done", Bool, "Went back", "" }),
                        [machineArg, runOrRaise](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.pop");
        bool done = false;
        runOrRaise(L, m, "fsm.pop", [&] { done = m.sm->popState(); });
        lua_pushboolean(L, done);
        return 1;
    });

    vm.registerFunction(api("is", "Is in state", "Whether the machine is in this state (a parent state counts while any of its states is)",
                            { machineParam, ApiParam{ "state", Text, "State", "" } }, ApiParam{ "yes", Bool, "Yes", "" }, true),
                        [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.is");
        lua_pushboolean(L, m.sm->isIn(luaL_checkstring(L, 2)));
        return 1;
    });

    vm.registerFunction(api("state", "Current state", "Where the machine is: \"Combat.Attack\" (\"Legs.Run | Arms.Aim\" with parallel states)",
                            { machineParam }, ApiParam{ "state", Text, "State", "" }, true),
                        [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.state");
        const std::string p = m.sm->activePath();
        lua_pushlstring(L, p.data(), p.size());
        return 1;
    });

    // fsm.time(m [, state]) -> seconds in that state (default: the deepest active one)
    vm.registerFunction("fsm", "time", [machineArg, stateArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.time");
        if (lua_isnoneornil(L, 2)) {
            const std::vector<StateId> leaves = m.sm->activeLeaves();
            lua_pushnumber(L, leaves.empty() ? 0.0 : double(m.sm->timeIn(leaves.front())));
        } else {
            lua_pushnumber(L, double(m.sm->timeIn(stateArg(L, 2, m, "fsm.time"))));
        }
        return 1;
    });

    vm.registerFunction("fsm", "set", [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.set");
        const std::string key = luaL_checkstring(L, 2);
        if (lua_isnil(L, 3)) {
            m.sm->blackboard().erase(key);
            return 0;
        }
        ai::Blackboard::Value v;
        if (!readValue(L, 3, v)) khy::luaError(L, "fsm.set: a value is a number, boolean, string or Vec(x, y, z)");
        m.sm->blackboard().put(key, std::move(v));
        return 0;
    });

    vm.registerFunction("fsm", "get", [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.get");
        const ai::Blackboard::Value* v = m.sm->blackboard().find(luaL_checkstring(L, 2));
        if (!v) lua_pushnil(L);
        else pushValue(L, *v);
        return 1;
    });

    // fsm.save(m) -> JSON text; fsm.load(m, text) -> true, or false and why
    vm.registerFunction("fsm", "save", [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.save");
        const std::string text = m.sm->save().dump();
        lua_pushlstring(L, text.data(), text.size());
        return 1;
    });

    vm.registerFunction("fsm", "load", [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.load");
        if (m.busy) khy::luaError(L, "fsm.load: not from inside the machine's own functions");
        const json j = datafile::parseJsonSafe(luaL_checkstring(L, 2));
        std::string error = "not valid JSON";
        if (!j.is_discarded() && m.sm->load(j, error)) {
            lua_pushboolean(L, 1);
            return 1;
        }
        lua_pushboolean(L, 0);
        lua_pushlstring(L, error.data(), error.size());
        return 2;
    });

    // fsm.spec(name | m) -> the machine's shape as JSON text (what the editor saves)
    vm.registerFunction("fsm", "spec", [this](lua_State* L) {
        std::shared_ptr<const fsm::Definition> def;
        if (lua_isinteger(L, 1)) {
            if (Machine* m = find(int(lua_tointeger(L, 1)))) def = m->def->def;
        } else if (lua_isstring(L, 1)) {
            if (const auto it = m_defs.find(lua_tostring(L, 1)); it != m_defs.end()) def = it->second->def;
        }
        if (!def) khy::luaError(L, "fsm.spec: no such machine");
        const std::string text = def->toJson().dump(2);
        lua_pushlstring(L, text.data(), text.size());
        return 1;
    });

    vm.registerFunction("fsm", "describe", [machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.describe");
        const std::string text = m.sm->describe();
        lua_pushlstring(L, text.data(), text.size());
        return 1;
    });

    vm.registerFunction("fsm", "destroy", [this, machineArg](lua_State* L) {
        Machine& m = machineArg(L, 1, "fsm.destroy");
        if (m.busy) khy::luaError(L, "fsm.destroy: not from inside the machine's own functions");
        destroy(m.id);
        return 0;
    });

    vm.registerFunction("fsm", "exists", [this](lua_State* L) {
        lua_pushboolean(L, find(static_cast<int>(luaL_checkinteger(L, 1))) != nullptr);
        return 1;
    });

    vm.registerFunction("fsm", "count", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_machines.size()));
        return 1;
    });

    ApiEvent changed;
    changed.name = "StateChanged";
    changed.label = "When a state machine changes state";
    changed.doc = "A machine went to another state (after a step that changed it: where it ended up)";
    changed.fields = { ApiParam{ "machine", Number, "Machine", "" }, ApiParam{ "state", Text, "New state", "" }, ApiParam{ "from", Text, "Old state", "" },
                       ApiParam{ "thing", Thing, "Whose", "" } };
    changed.subject = "thing";
    vm.describeEvent(changed);
}

} // namespace khy
