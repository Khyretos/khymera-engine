#include "khy/ScriptProcess.h"
#include "khy/DataFile.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace khy {

using nlohmann::json;

struct ScriptProcess::Entry {
    Process process; // before `run`: the run points at it
    std::unique_ptr<ProcessRun> run;
    std::unique_ptr<Host> host;
    std::string source, file;
    int stepRef = 0; // the Lua function process.onStep set (0: none)
};

namespace {

std::string inside(const std::string& folder, const std::string& relative) {
    namespace fs = std::filesystem;
    if (folder.empty() || relative.empty()) return {};
    const fs::path rel(relative);
    if (rel.is_absolute() || rel.has_root_name() || rel.has_root_directory()) return {};
    for (const auto& part : rel)
        if (part == "..") return {};
    return (fs::path(folder) / rel).string();
}

void pushJson(lua_State* L, const json& j) {
    switch (j.type()) {
    case json::value_t::boolean: lua_pushboolean(L, j.get<bool>()); break;
    case json::value_t::number_integer:
    case json::value_t::number_unsigned:
    case json::value_t::number_float: lua_pushnumber(L, j.get<double>()); break;
    case json::value_t::string: {
        const std::string& s = j.get_ref<const std::string&>();
        lua_pushlstring(L, s.data(), s.size());
        break;
    }
    case json::value_t::array:
        lua_createtable(L, static_cast<int>(j.size()), 0);
        for (size_t i = 0; i < j.size(); ++i) {
            pushJson(L, j[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        break;
    case json::value_t::object:
        lua_createtable(L, 0, static_cast<int>(j.size()));
        for (auto it = j.begin(); it != j.end(); ++it) {
            pushJson(L, it.value());
            lua_setfield(L, -2, it.key().c_str());
        }
        break;
    default: lua_pushnil(L); break;
    }
}

} // namespace

// What a step does in the game: the function process.onStep set, called with the kind and the node's settings.
// It returns true (or nothing) to go on, or false and why to fail the step.
struct ScriptProcess::Host : ProcessHost {
    ScriptProcess& owner;
    Entry& entry;
    Host(ScriptProcess& o, Entry& e) : owner(o), entry(e) {}
    bool step(const ProcessNode& node, std::string* error) override {
        if (!entry.stepRef || !owner.m_vm) return true;
        bool ok = true;
        std::string why;
        const bool called = owner.m_vm->callRefResults(
            entry.stepRef, entry.source,
            [&](lua_State* L) {
                lua_pushstring(L, kindName(node.kind));
                json settings = node.settings;
                settings["id"] = node.id;
                pushJson(L, settings);
                return 2;
            },
            2,
            [&](lua_State* L) {
                if (lua_isboolean(L, -2) && !lua_toboolean(L, -2)) {
                    ok = false;
                    why = lua_isstring(L, -1) ? lua_tostring(L, -1) : "the step failed";
                }
            });
        if (!called) {
            if (error) *error = "the step function raised an error";
            return false;
        }
        if (!ok && error) *error = why;
        return ok;
    }
};

ScriptProcess::ScriptProcess(std::string folder) : m_folder(std::move(folder)) {}
ScriptProcess::~ScriptProcess() = default;

void ScriptProcess::release(const std::string& source) {
    for (auto it = m_processes.begin(); it != m_processes.end();) {
        if (it->second->source == source) {
            if (m_vm && it->second->stepRef) m_vm->unref(it->second->stepRef);
            it = m_processes.erase(it);
        } else {
            ++it;
        }
    }
}

std::vector<int> ScriptProcess::ids() const {
    std::vector<int> out;
    out.reserve(m_processes.size());
    for (const auto& [id, e] : m_processes) out.push_back(id);
    return out;
}

const Process* ScriptProcess::process(int id) const {
    const auto it = m_processes.find(id);
    return it == m_processes.end() ? nullptr : &it->second->process;
}

const ProcessRun* ScriptProcess::run(int id) const {
    const auto it = m_processes.find(id);
    return it == m_processes.end() ? nullptr : it->second->run.get();
}

std::string ScriptProcess::sourceOf(int id) const {
    const auto it = m_processes.find(id);
    return it == m_processes.end() ? std::string() : it->second->source;
}

std::string ScriptProcess::fileOf(int id) const {
    const auto it = m_processes.find(id);
    return it == m_processes.end() ? std::string() : it->second->file;
}

// What the run did since the last look waits for the hooks.
void ScriptProcess::collect(int id, Entry& e) {
    for (const ProcessEvent& ev : e.run->takeEvents()) {
        if (m_pending.size() >= kMaxPending) return;
        if (ev.kind == ProcessEvent::Kind::Entered) m_pending.push_back({ id, false, ev.node, {} });
        else if (ev.kind == ProcessEvent::Kind::Ended) m_pending.push_back({ id, true, {}, ev.text });
    }
}

void ScriptProcess::deliver(ScriptVM& vm) {
    if (m_pending.empty()) return;
    std::vector<Item> items;
    items.swap(m_pending);
    for (const Item& item : items) {
        if (!m_processes.count(item.process)) continue; // destroyed since
        vm.callHookWith(item.ended ? "ProcessEnd" : "ProcessEnter", [&](lua_State* L) {
            lua_createtable(L, 0, 3);
            lua_pushinteger(L, item.process);
            lua_setfield(L, -2, "process");
            if (item.ended) {
                lua_pushstring(L, item.outcome.c_str());
                lua_setfield(L, -2, "outcome");
            } else {
                lua_pushstring(L, item.node.c_str());
                lua_setfield(L, -2, "node");
            }
            return 1;
        });
    }
}

void ScriptProcess::update(float dt, ScriptVM& vm) {
    deliver(vm); // what script calls since the last frame produced
    for (auto& [id, entry] : m_processes) {
        if (!entry->run->running()) continue;
        entry->run->update(double(dt));
        collect(id, *entry);
    }
    deliver(vm);
}

void ScriptProcess::signalAll(const std::string& kind, const std::string& key, double amount, double total) {
    for (auto& [id, entry] : m_processes) {
        if (!entry->run->running()) continue;
        entry->run->signal(kind, key, amount, total);
        collect(id, *entry);
    }
}

void ScriptProcess::bind(ScriptVM& vm, ScriptZones& zones) {
    m_vm = &vm;
    // A player walking into a zone is the Area event of every running diagram waiting for that zone.
    const auto before = zones.onEvent;
    zones.onEvent = [this, before](int zone, const std::string& name, ZoneEvent::Type type, const std::string& kind, uint32_t id) {
        if (before) before(zone, name, type, kind, id);
        if (type == ZoneEvent::Type::Enter && kind == "player") signalAll("area", name);
    };

    auto entryArg = [this](lua_State* L, int idx, const char* what) -> std::pair<int, Entry&> {
        const int id = static_cast<int>(luaL_checkinteger(L, idx));
        const auto it = m_processes.find(id);
        if (it == m_processes.end()) khy::luaError(L, "%s: no process %d (it was destroyed, or never loaded)", what, id);
        return { id, *it->second };
    };

    // process.load("processes/city.json") -> process, or nil and why. A diagram with an error is refused with its
    // first message, in words a child can read; warnings are let through.
    vm.registerFunction("process", "load", [this, &vm](lua_State* L) {
        const std::string rel = luaL_checkstring(L, 1);
        auto fail = [&](const std::string& why) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        };
        const std::string path = inside(m_folder, rel);
        if (path.empty()) return fail("the file must be inside the game's folder");
        if (m_processes.size() >= kMaxProcesses) return fail("too many processes are loaded");
        std::ifstream in(path, std::ios::binary);
        if (!in) return fail(path + ": can't open");
        std::stringstream ss;
        ss << in.rdbuf();
        const json j = json::parse(ss.str(), nullptr, false);
        if (j.is_discarded()) return fail(path + ": not valid JSON");
        auto e = std::make_unique<Entry>();
        std::string error;
        if (!Process::fromJson(j, e->process, &error)) return fail(path + ": " + error);
        for (const ProcessProblem& p : e->process.validate())
            if (p.severity == ProcessSeverity::Error) return fail(path + ": " + p.message);
        e->host = std::make_unique<Host>(*this, *e);
        e->run = std::make_unique<ProcessRun>(e->process, e->host.get());
        e->source = vm.currentSource();
        e->file = rel;
        const int id = m_nextId++;
        m_processes[id] = std::move(e);
        lua_pushinteger(L, id);
        return 1;
    });
    // process.start(p): puts the first token on the Start. False when it has no Start or is running already.
    vm.registerFunction("process", "start", [this, entryArg](lua_State* L) {
        auto [id, e] = entryArg(L, 1, "process.start");
        const bool ok = e.run->start();
        collect(id, e);
        lua_pushboolean(L, ok);
        return 1;
    });
    // process.signal(p, kind, key [, amount [, total]]): "collect", "defeat", "destroy" or "message" happened
    // ("area" and Timer need no call). `total` is the size of a Destroy set when its goal is a percent.
    vm.registerFunction("process", "signal", [this, entryArg](lua_State* L) {
        auto [id, e] = entryArg(L, 1, "process.signal");
        const std::string kind = luaL_checkstring(L, 2), key = luaL_checkstring(L, 3);
        const double amount = luaL_optnumber(L, 4, 1.0), total = luaL_optnumber(L, 5, 0.0);
        if (!std::isfinite(amount) || !std::isfinite(total)) khy::luaError(L, "process.signal: amount and total must be numbers");
        e.run->signal(kind, key, amount, total);
        collect(id, e);
        return 0;
    });
    // process.fail(p, "die" | "timeout" | "error"): tokens on steps with a matching Recover edge take it, else the game is lost.
    vm.registerFunction("process", "fail", [this, entryArg](lua_State* L) {
        auto [id, e] = entryArg(L, 1, "process.fail");
        e.run->fail(luaL_checkstring(L, 2));
        collect(id, e);
        return 0;
    });
    // process.needsDone(p, nodeId): the Needs group's goal was reached.
    vm.registerFunction("process", "needsDone", [this, entryArg](lua_State* L) {
        auto [id, e] = entryArg(L, 1, "process.needsDone");
        e.run->needsDone(luaL_checkstring(L, 2));
        collect(id, e);
        return 0;
    });
    // process.fact(p, name [, value]): the numbers Either, Any and Loop conditions read.
    vm.registerFunction("process", "fact", [entryArg](lua_State* L) {
        Entry& e = entryArg(L, 1, "process.fact").second;
        const std::string name = luaL_checkstring(L, 2);
        if (!lua_isnoneornil(L, 3)) {
            const double v = luaL_checknumber(L, 3);
            if (!std::isfinite(v)) khy::luaError(L, "process.fact: a number");
            e.run->facts()[name] = v;
            return 0;
        }
        const auto it = e.run->facts().find(name);
        lua_pushnumber(L, it == e.run->facts().end() ? 0.0 : it->second);
        return 1;
    });
    // process.onStep(p, function(kind, settings) return true | false, why end): what Do, Generate, Camera, Rule and
    // Table steps do in this game. Without it every step succeeds and moves on.
    vm.registerFunction("process", "onStep", [&vm, entryArg](lua_State* L) {
        Entry& e = entryArg(L, 1, "process.onStep").second;
        luaL_checktype(L, 2, LUA_TFUNCTION);
        if (e.stepRef) vm.unref(e.stepRef);
        e.stepRef = vm.ref(L, 2);
        return 0;
    });
    vm.registerFunction("process", "running", [entryArg](lua_State* L) {
        lua_pushboolean(L, entryArg(L, 1, "process.running").second.run->running());
        return 1;
    });
    // process.outcome(p) -> "" while it runs, then "win" or "lose"
    vm.registerFunction("process", "outcome", [entryArg](lua_State* L) {
        lua_pushstring(L, entryArg(L, 1, "process.outcome").second.run->outcome().c_str());
        return 1;
    });
    // process.tokens(p) -> the node ids the tokens wait on
    vm.registerFunction("process", "tokens", [entryArg](lua_State* L) {
        const std::vector<std::string> t = entryArg(L, 1, "process.tokens").second.run->tokens();
        lua_createtable(L, static_cast<int>(t.size()), 0);
        for (size_t i = 0; i < t.size(); ++i) {
            lua_pushstring(L, t[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // process.save(p) -> text of its state (to keep in a save slot); process.restore(p, text) -> true, or false and why
    vm.registerFunction("process", "save", [entryArg](lua_State* L) {
        const std::string text = entryArg(L, 1, "process.save").second.run->saveState().dump();
        lua_pushlstring(L, text.data(), text.size());
        return 1;
    });
    vm.registerFunction("process", "restore", [entryArg](lua_State* L) {
        Entry& e = entryArg(L, 1, "process.restore").second;
        const json j = datafile::parseJsonSafe(luaL_checkstring(L, 2));
        std::string error;
        if (j.is_discarded()) error = "not valid JSON";
        else if (e.run->loadState(j, &error)) {
            lua_pushboolean(L, 1);
            return 1;
        }
        lua_pushboolean(L, 0);
        lua_pushstring(L, error.c_str());
        return 2;
    });
    vm.registerFunction("process", "destroy", [this, &vm, entryArg](lua_State* L) {
        auto [id, e] = entryArg(L, 1, "process.destroy");
        if (e.stepRef) vm.unref(e.stepRef);
        m_processes.erase(id);
        return 0;
    });
    // ---- kidsmenu.*: the kids' build menu (khy/KidsMenu.h), a pad's six inputs in, a table to draw out.
    // kidsmenu.names(kind, {"castle", "tower"}): the names a kid can pick from ("zone", "item", "set", "group").
    vm.registerFunction("kidsmenu", "names", [this](lua_State* L) {
        const std::string kind = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);
        std::vector<std::string> list;
        const int n = static_cast<int>(lua_rawlen(L, 2));
        for (int i = 1; i <= n && i <= 200; ++i) {
            lua_rawgeti(L, 2, i);
            if (lua_isstring(L, -1)) list.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        m_menu.setNames(kind, std::move(list));
        return 0;
    });
    vm.registerFunction("kidsmenu", "open", [this](lua_State*) {
        m_menu.open();
        return 0;
    });
    // kidsmenu.input("up" | "down" | "left" | "right" | "accept" | "back") -> true when the screen changed
    vm.registerFunction("kidsmenu", "input", [this](lua_State* L) {
        MenuInput in;
        const std::string name = luaL_checkstring(L, 1);
        if (!menuInputFromName(name, in)) khy::luaError(L, "kidsmenu.input: '%s' is not up, down, left, right, accept or back", name.c_str());
        lua_pushboolean(L, m_menu.input(in));
        return 1;
    });
    // kidsmenu.view() -> {title, hint, message, focus (1-based), finishable, done, rows = {{text, value, focus, changes}}}
    vm.registerFunction("kidsmenu", "view", [this](lua_State* L) {
        const MenuView v = m_menu.view();
        lua_createtable(L, 0, 7);
        lua_pushstring(L, v.title.c_str());
        lua_setfield(L, -2, "title");
        lua_pushstring(L, v.hint.c_str());
        lua_setfield(L, -2, "hint");
        lua_pushstring(L, v.message.c_str());
        lua_setfield(L, -2, "message");
        lua_pushinteger(L, v.focus + 1);
        lua_setfield(L, -2, "focus");
        lua_pushboolean(L, v.finishable);
        lua_setfield(L, -2, "finishable");
        lua_pushboolean(L, v.done);
        lua_setfield(L, -2, "done");
        lua_createtable(L, static_cast<int>(v.rows.size()), 0);
        for (size_t i = 0; i < v.rows.size(); ++i) {
            lua_createtable(L, 0, 4);
            lua_pushstring(L, v.rows[i].text.c_str());
            lua_setfield(L, -2, "text");
            lua_pushstring(L, v.rows[i].value.c_str());
            lua_setfield(L, -2, "value");
            lua_pushboolean(L, v.rows[i].focus);
            lua_setfield(L, -2, "focus");
            lua_pushboolean(L, v.rows[i].changes);
            lua_setfield(L, -2, "changes");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "rows");
        return 1;
    });
    vm.registerFunction("kidsmenu", "done", [this](lua_State* L) {
        lua_pushboolean(L, m_menu.done());
        return 1;
    });
    // kidsmenu.save("process.gpmn.json") -> true, or nil and why: writes the game the kid made into the game's folder,
    // for process.load.
    vm.registerFunction("kidsmenu", "save", [this](lua_State* L) {
        const std::string path = inside(m_folder, luaL_checkstring(L, 1));
        if (path.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, "the file must be inside the game's folder");
            return 2;
        }
        std::string error;
        if (!m_menu.edit().save(path, &error)) {
            lua_pushnil(L);
            lua_pushstring(L, error.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("process", "exists", [this](lua_State* L) {
        lua_pushboolean(L, m_processes.count(static_cast<int>(luaL_checkinteger(L, 1))) != 0);
        return 1;
    });
}

} // namespace khy
