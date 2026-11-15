// gen.*: the world generators for Lua (kke/ScriptGen.h, docs/WORLD_GENERATORS.md, task 170).
#include "kke/ScriptGen.h"

#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"

#include <lua.h>

#include <cmath>
#include <cstdio>
#include <utility>

namespace kke {

namespace {

std::shared_ptr<const gen::Generator> generatorAt(lua_State* L, int index, const char* what) {
    const char* name = luaL_checkstring(L, index);
    const gen::Generator* g = gen::registry().find(name);
    if (!g) {
        const std::string near = gen::registry().closest(name);
        std::string names;
        for (const gen::Generator* x : gen::registry().all()) names += (names.empty() ? "" : ", ") + x->name;
        luaError(L, "%s: no generator '%s'%s; there are %s", what, name, near.empty() ? "" : (" (did you mean '" + near + "'?)").c_str(), names.c_str());
    }
    // A copy: the job keeps it even if a script registers another under the same name meanwhile.
    return std::make_shared<const gen::Generator>(*g);
}

// The parameter table as text, the way the command line gives it; "stopAfter" is the run's own.
gen::Params paramsAt(lua_State* L, int index, const gen::Generator& g, const char* what, std::string* stopAfter) {
    std::map<std::string, std::string> given;
    if (lua_istable(L, index)) {
        index = lua_absindex(L, index);
        lua_pushnil(L);
        while (lua_next(L, index) != 0) {
            if (lua_type(L, -2) != LUA_TSTRING) luaError(L, "%s: parameters are named (seed = 42), not listed", what);
            const std::string key = lua_tostring(L, -2);
            std::string value;
            switch (lua_type(L, -1)) {
            case LUA_TBOOLEAN: value = lua_toboolean(L, -1) ? "true" : "false"; break;
            case LUA_TNUMBER:
                if (lua_isinteger(L, -1)) {
                    value = std::to_string(static_cast<long long>(lua_tointeger(L, -1)));
                } else {
                    const double d = lua_tonumber(L, -1);
                    const gen::Param* p = g.param(key);
                    char buf[40];
                    if (p && p->type == gen::ParamType::Int && std::fabs(d - std::round(d)) < 1e-9)
                        std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(std::llround(d)));
                    else
                        std::snprintf(buf, sizeof buf, "%.17g", d);
                    value = buf;
                }
                break;
            case LUA_TSTRING: value = lua_tostring(L, -1); break;
            default: luaError(L, "%s: %s should be a number, true/false or a string, not %s", what, key.c_str(), luaL_typename(L, -1));
            }
            if (key == "stopAfter") {
                if (stopAfter) *stopAfter = value;
            } else {
                given[key] = std::move(value);
            }
            lua_pop(L, 1);
        }
    } else if (!lua_isnoneornil(L, index)) {
        luaError(L, "%s: the parameters should be a table ({seed = 42, ...}), not %s", what, luaL_typename(L, index));
    }
    gen::Params out;
    std::string error;
    if (!gen::resolve(g, given, out, error)) luaError(L, "%s: %s", what, error.c_str());
    return out;
}

void pushSchema(lua_State* L, const gen::Generator& g) {
    lua_createtable(L, static_cast<int>(g.params.size()), 0);
    for (size_t i = 0; i < g.params.size(); ++i) {
        const gen::Param& p = g.params[i];
        lua_newtable(L);
        lua_pushstring(L, p.name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushstring(L, gen::paramTypeName(p.type));
        lua_setfield(L, -2, "type");
        lua_pushstring(L, p.tip.c_str());
        lua_setfield(L, -2, "tip");
        switch (p.type) {
        case gen::ParamType::Int:
            lua_pushinteger(L, static_cast<lua_Integer>(p.def));
            lua_setfield(L, -2, "default");
            break;
        case gen::ParamType::Float:
            lua_pushnumber(L, p.def);
            lua_setfield(L, -2, "default");
            break;
        case gen::ParamType::Bool:
            lua_pushboolean(L, p.def != 0.0);
            lua_setfield(L, -2, "default");
            break;
        case gen::ParamType::Text:
        case gen::ParamType::Choice:
            lua_pushstring(L, p.defText.c_str());
            lua_setfield(L, -2, "default");
            break;
        }
        if ((p.type == gen::ParamType::Int || p.type == gen::ParamType::Float) && p.lo < p.hi) {
            lua_pushnumber(L, p.lo);
            lua_setfield(L, -2, "min");
            lua_pushnumber(L, p.hi);
            lua_setfield(L, -2, "max");
        }
        if (!p.choices.empty()) {
            lua_createtable(L, static_cast<int>(p.choices.size()), 0);
            for (size_t c = 0; c < p.choices.size(); ++c) {
                lua_pushstring(L, p.choices[c].c_str());
                lua_rawseti(L, -2, static_cast<lua_Integer>(c) + 1);
            }
            lua_setfield(L, -2, "choices");
        }
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
}

void pushGenerator(lua_State* L, const gen::Generator& g) {
    lua_newtable(L);
    lua_pushstring(L, g.name.c_str());
    lua_setfield(L, -2, "name");
    lua_pushstring(L, g.title.c_str());
    lua_setfield(L, -2, "title");
    lua_pushstring(L, g.tip.c_str());
    lua_setfield(L, -2, "tip");
    lua_pushinteger(L, g.version);
    lua_setfield(L, -2, "version");
    lua_createtable(L, static_cast<int>(g.stages.size()), 0);
    for (size_t i = 0; i < g.stages.size(); ++i) {
        lua_pushstring(L, g.stages[i].name.c_str());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "stages");
    pushSchema(L, g);
    lua_setfield(L, -2, "params");
}

void setString(lua_State* L, const char* key, const std::string& v) {
    lua_pushlstring(L, v.data(), v.size());
    lua_setfield(L, -2, key);
}

void setNumber(lua_State* L, const char* key, double v) {
    lua_pushnumber(L, v);
    lua_setfield(L, -2, key);
}

void setInt(lua_State* L, const char* key, long long v) {
    lua_pushinteger(L, static_cast<lua_Integer>(v));
    lua_setfield(L, -2, key);
}

void setVec(lua_State* L, const char* key, const glm::vec3& v) {
    ScriptVM::pushVec3(L, v);
    lua_setfield(L, -2, key);
}

} // namespace

ScriptGen::ScriptGen() = default;
ScriptGen::~ScriptGen() = default;

BackgroundJobs& ScriptGen::jobs() {
    if (!m_jobs) m_jobs = std::make_unique<BackgroundJobs>(1);
    return *m_jobs;
}

void ScriptGen::pushResult(lua_State* L, const gen::Generator& g, const gen::Params& params, const gen::Result& r) {
    const gen::Layout& l = r.layout;
    lua_newtable(L);
    lua_pushboolean(L, r.ok);
    lua_setfield(L, -2, "ok");
    if (!r.ok) setString(L, "error", r.error);
    setString(L, "generator", g.name);
    setInt(L, "version", g.version);
    setInt(L, "seed", static_cast<long long>(params.seed()));
    setString(L, "command", gen::toCommand(g, params));
    setString(L, "lua", gen::toLua(g, params));
    setNumber(L, "ms", r.ms);
    if (!r.ok) return;
    setString(L, "fingerprint", gen::fingerprintHex(l));
    setInt(L, "width", l.width);
    setInt(L, "height", l.height);
    setNumber(L, "cell", l.cell);
    setString(L, "legend", l.legend);
    lua_createtable(L, static_cast<int>(l.rows.size()), 0);
    for (size_t i = 0; i < l.rows.size(); ++i) {
        lua_pushlstring(L, l.rows[i].data(), l.rows[i].size());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "map");
    // Nodes and links, 1-based like Lua tables.
    lua_createtable(L, static_cast<int>(l.nodes.size()), 0);
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const gen::Node& n = l.nodes[i];
        lua_newtable(L);
        setString(L, "kind", n.kind);
        setInt(L, "x", n.cell.x + 1);
        setInt(L, "y", n.cell.y + 1);
        setInt(L, "w", n.size.x);
        setInt(L, "h", n.size.y);
        setInt(L, "depth", n.depth);
        setInt(L, "keyLevel", n.keyLevel);
        setNumber(L, "intensity", n.intensity);
        lua_createtable(L, 0, static_cast<int>(n.tags.size()));
        for (const std::string& t : n.tags) {
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, t.c_str());
        }
        lua_setfield(L, -2, "tags");
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "nodes");
    lua_createtable(L, static_cast<int>(l.links.size()), 0);
    for (size_t i = 0; i < l.links.size(); ++i) {
        const gen::Link& k = l.links[i];
        lua_newtable(L);
        setInt(L, "a", k.a + 1);
        setInt(L, "b", k.b + 1);
        setInt(L, "lock", k.lock);
        lua_pushboolean(L, k.oneWay);
        lua_setfield(L, -2, "oneWay");
        lua_pushboolean(L, k.loop);
        lua_setfield(L, -2, "loop");
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "links");
    lua_createtable(L, static_cast<int>(l.markers.size()), 0);
    for (size_t i = 0; i < l.markers.size(); ++i) {
        const gen::Marker& m = l.markers[i];
        lua_newtable(L);
        setString(L, "kind", m.kind);
        setVec(L, "pos", m.pos);
        setNumber(L, "yaw", m.yaw);
        setInt(L, "node", m.node + 1); // 0: none
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "markers");
    lua_createtable(L, static_cast<int>(l.placements.size()), 0);
    for (size_t i = 0; i < l.placements.size(); ++i) {
        const gen::Placement& p = l.placements[i];
        lua_newtable(L);
        setString(L, "asset", p.asset);
        setString(L, "pack", p.pack);
        setVec(L, "pos", p.pos);
        setNumber(L, "yaw", p.yaw);
        setVec(L, "scale", p.scale);
        lua_pushboolean(L, p.collide);
        lua_setfield(L, -2, "collide");
        // Why it is here (task 158-8): gen.place keeps it for the editor's Generated by.
        if (!p.stage.empty()) setString(L, "stage", p.stage);
        if (!p.rule.empty()) setString(L, "rule", p.rule);
        if (!p.source.empty()) setString(L, "source", p.source);
        if (p.cell.x >= 0) {
            setInt(L, "cellX", p.cell.x + 1);
            setInt(L, "cellY", p.cell.y + 1);
        }
        setInt(L, "node", p.node + 1); // 0: none
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "placements");
    lua_createtable(L, static_cast<int>(l.colliders.size()), 0);
    for (size_t i = 0; i < l.colliders.size(); ++i) {
        lua_newtable(L);
        setVec(L, "pos", l.colliders[i].centre);
        setVec(L, "size", l.colliders[i].half * 2.0f);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "colliders");
    lua_newtable(L);
    for (const auto& [k, v] : l.stats) setNumber(L, k.c_str(), v);
    lua_setfield(L, -2, "stats");
    lua_createtable(L, static_cast<int>(l.notes.size()), 0);
    for (size_t i = 0; i < l.notes.size(); ++i) {
        lua_pushstring(L, l.notes[i].c_str());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    lua_setfield(L, -2, "notes");
    lua_newtable(L);
    for (const gen::StageTime& t : l.timings) setNumber(L, t.stage.c_str(), t.ms);
    lua_setfield(L, -2, "timings");
    if (l.hasSpawn) {
        setVec(L, "spawn", l.spawn);
        setNumber(L, "spawnYaw", l.spawnYaw);
    }
}

void ScriptGen::keep(const Job& job, gen::Result result) {
    if (m_kept.size() >= kMaxKept) m_kept.erase(m_kept.begin());
    m_kept.push_back({ job.source, job.generator, job.params, std::make_shared<const gen::Result>(std::move(result)) });
}

void ScriptGen::bind(ScriptVM& vm) {
    m_vm = &vm;
    // gen.list() -> every generator: {name, title, tip, version, stages, params}
    vm.registerFunction("gen", "list", [](lua_State* L) {
        const auto all = gen::registry().all();
        lua_createtable(L, static_cast<int>(all.size()), 0);
        for (size_t i = 0; i < all.size(); ++i) {
            pushGenerator(L, *all[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // gen.params(name) -> its parameter schema
    vm.registerFunction("gen", "params", [](lua_State* L) {
        auto g = generatorAt(L, 1, "gen.params");
        pushSchema(L, *g);
        return 1;
    });
    // gen.run(name, params) -> result, here and now
    vm.registerFunction("gen", "run", [this](lua_State* L) {
        auto g = generatorAt(L, 1, "gen.run");
        gen::RunOptions options;
        const gen::Params params = paramsAt(L, 2, *g, "gen.run", &options.stopAfter);
        gen::Result r = gen::run(*g, params, options);
        pushResult(L, *g, params, r);
        Job kept;
        kept.source = m_vm->currentSourceCopy();
        kept.generator = g;
        kept.params = params;
        keep(kept, std::move(r));
        return 1;
    });
    // gen.start(name, params [, done]) -> job, on a worker thread
    vm.registerFunction("gen", "start", [this](lua_State* L) {
        Job job;
        job.generator = generatorAt(L, 1, "gen.start");
        gen::RunOptions options;
        job.params = paramsAt(L, 2, *job.generator, "gen.start", &options.stopAfter);
        job.source = m_vm->currentSourceCopy();
        job.cancel = std::make_shared<std::atomic<bool>>(false);
        if (lua_isfunction(L, 3)) job.callback = m_vm->ref(L, 3);
        auto g = job.generator;
        auto params = job.params;
        auto cancel = job.cancel;
        job.ticket = jobs().submit([g, params, cancel, options]() mutable {
            options.cancel = cancel.get();
            return gen::run(*g, params, options);
        });
        const int id = m_nextId++;
        m_running.emplace(id, std::move(job));
        lua_pushinteger(L, id);
        return 1;
    });
    // gen.poll(job) -> result once finished, nil while it runs
    vm.registerFunction("gen", "poll", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = m_running.find(id);
        if (it == m_running.end()) luaError(L, "gen.poll: %d is not a job that is running or waiting to be read", id);
        if (!it->second.ticket->done()) {
            lua_pushnil(L);
            return 1;
        }
        Job job = std::move(it->second);
        m_running.erase(it);
        gen::Result r = job.ticket->take();
        pushResult(L, *job.generator, job.params, r);
        if (job.callback) m_vm->unref(job.callback);
        keep(job, std::move(r));
        return 1;
    });
    // gen.cancel(job): stops between two stages
    vm.registerFunction("gen", "cancel", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = m_running.find(id);
        if (it != m_running.end()) {
            it->second.cancel->store(true, std::memory_order_release);
            it->second.ticket->cancel();
            if (it->second.callback) m_vm->unref(it->second.callback);
            m_running.erase(it);
        }
        return 0;
    });
    // gen.command(name, params) -> "./kke gen dungeon --seed 42 ..." (only what differs from the defaults)
    vm.registerFunction("gen", "command", [](lua_State* L) {
        auto g = generatorAt(L, 1, "gen.command");
        const gen::Params params = paramsAt(L, 2, *g, "gen.command", nullptr);
        lua_pushstring(L, gen::toCommand(*g, params).c_str());
        return 1;
    });
}

void ScriptGen::update(ScriptVM& vm) {
    std::vector<int> finished;
    for (const auto& [id, job] : m_running)
        if (job.callback != 0 && job.ticket->done()) finished.push_back(id);
    // One at a time, looked up again: a callback may start or cancel jobs.
    for (int id : finished) {
        auto it = m_running.find(id);
        if (it == m_running.end()) continue;
        Job job = std::move(it->second);
        m_running.erase(it);
        gen::Result r = job.ticket->take();
        vm.callRef(job.callback, job.source, [&](lua_State* L) {
            pushResult(L, *job.generator, job.params, r);
            return 1;
        });
        vm.unref(job.callback);
        keep(job, std::move(r));
    }
}

void ScriptGen::release(const std::string& source) {
    for (auto it = m_running.begin(); it != m_running.end();) {
        if (it->second.source == source) {
            it->second.cancel->store(true, std::memory_order_release);
            it->second.ticket->cancel();
            if (it->second.callback && m_vm) m_vm->unref(it->second.callback);
            it = m_running.erase(it);
        } else {
            ++it;
        }
    }
    std::erase_if(m_kept, [&](const Kept& k) { return k.source == source; });
}

} // namespace kke
