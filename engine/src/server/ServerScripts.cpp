#include "khy/server/ServerScripts.h"
#include "khy/Concat.h"
#include "khy/JsonRead.h"
#include "khy/LuaAux.h"

#include "khy/net/ScriptSpawns.h"
#include "khy/server/Leaderboard.h"

#if KHY_ENABLE_JOLT
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptBodySpawn.h"
#endif

#include <glm/gtc/quaternion.hpp>
#include <lua.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace khy::server {

namespace {

// Players as the in-game host has them (NetModule): a kinematic capsule
// that pushes what the scripts spawned.
constexpr float kCapsuleRadius = 0.3f, kCapsuleHalfHeight = 0.6f, kCapsuleCentre = 0.9f;
constexpr float kSnapDistance = 2.0f;

bool serverRealm(const std::string& path) {
    const std::string file = std::filesystem::path(path).filename().string();
    return file.rfind("sv_", 0) == 0 || file.rfind("sh_", 0) == 0;
}

uint64_t unixTime() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

std::vector<uint8_t> scriptMessage(const char* name, size_t len, const std::string& bytes) {
    std::vector<uint8_t> payload(name, name + len);
    payload.push_back(0);
    payload.insert(payload.end(), bytes.begin(), bytes.end());
    return payload;
}

} // namespace

ServerScripts::ServerScripts(std::string folder, net::NetServer& net, Services services)
    : m_folder(std::move(folder)), m_net(net), m_services(std::move(services)), m_vm(std::make_unique<ScriptVM>()) {
    m_vm->printSink = [this](const std::string& source, const std::string& text) {
        const std::string file = std::filesystem::path(source).filename().string();
        if (log) log("script " + (file.empty() ? source : file) + ": " + text);
    };
    m_vm->onUnload = [this](const std::string& source) { release(source); };
    bind();
}

ServerScripts::~ServerScripts() { shutdown(); }

uint16_t ServerScripts::nextNetId() {
    // Spawn ids live from 0x8000 up; skip ones still in use after a wrap.
    for (int tries = 0; tries < 0x8000; ++tries) {
        const uint16_t id = m_nextNet;
        m_nextNet = m_nextNet == 0xFFFF ? 0x8000 : static_cast<uint16_t>(m_nextNet + 1);
        if (std::any_of(m_bodies.begin(), m_bodies.end(), [id](const Body& b) { return b.netId == id; })) continue;
#if KHY_ENABLE_JOLT
        if (m_breakables && m_breakables->idOfNet(id)) continue;
#endif
        return id;
    }
    return 0;
}

bool ServerScripts::load(std::string* error) {
    std::error_code ec;
    if (!std::filesystem::is_directory(m_folder, ec)) {
        if (error) *error = "scripts: no folder '" + m_folder + "'";
        return false;
    }
    std::vector<std::string> found;
    for (const auto& e : std::filesystem::directory_iterator(m_folder, ec))
        if (e.is_regular_file() && e.path().extension() == ".lua" && serverRealm(e.path().generic_string())) found.push_back(e.path().generic_string());
    if (ec) {
        if (error) *error = "scripts: can't read '" + m_folder + "': " + ec.message();
        return false;
    }
    std::sort(found.begin(), found.end());
    // The game's rules first, so the scripts can add to them.
    std::string why;
    const int rules = loadGameRulesFile(m_rules, m_folder, &why);
    if (rules < 0 && warn) warn("game rules not used: " + why);
    else if (rules > 0 && log) log(std::to_string(rules) + " game rule(s) from game_rules");
    for (const std::string& path : found) {
        m_vm->runFile(path);
        m_files.push_back(path);
    }
    report();
    return true;
}

std::vector<std::string> ServerScripts::scripts() const {
    std::vector<std::string> out;
    out.reserve(m_files.size());
    for (const std::string& f : m_files) out.push_back(std::filesystem::path(f).filename().string());
    return out;
}

void ServerScripts::report() {
    const auto& errors = m_vm->errors();
    for (size_t i = m_errorsSeen; i < errors.size(); ++i) {
        const std::string file = std::filesystem::path(errors[i].source).filename().string();
        const std::string line = "script " + (file.empty() ? errors[i].source : file) + ": " + errors[i].message;
        if (warn) warn(line);
        else if (log) log(line);
    }
    m_errorsSeen = errors.size();
    // Keep the list from growing without end on a script that fails every tick.
    if (errors.size() > 1000) {
        m_vm->clearErrors();
        m_errorsSeen = 0;
    }
}

void ServerScripts::tick(float dt, uint64_t tickIndex) {
    syncCapsules(dt);
    m_vm->callHook("Tick", dt, tickIndex);
    report();
}

void ServerScripts::update(double now, float dt) {
    m_time = now;
    m_dt = dt;
    if (!m_inited) {
        m_inited = true;
        m_vm->callHook("Init");
        rebuildRestLeft();
    }
#if KHY_ENABLE_JOLT
    if (RigidWorld* w = m_services.world) {
        // Always taken, so contacts don't pile up while no script listens.
        const std::vector<RigidWorld::Contact> contacts = w->takeContacts();
        if (m_breakables) {
            for (uint32_t id : m_breakables->update(dt, contacts)) m_vm->callHook("Break", int(id));
            sendBreaks();
        }
        if (m_vm->hookCount("Contact") > 0) {
            int n = 0;
            for (const RigidWorld::Contact& c : contacts) {
                if (n++ >= maxContactsPerTick) break;
                m_vm->callHookWith("Contact", [&](lua_State* L) {
                    lua_createtable(L, 0, 6);
                    lua_pushinteger(L, lua_Integer(c.a));
                    lua_setfield(L, -2, "a");
                    lua_pushinteger(L, lua_Integer(c.b));
                    lua_setfield(L, -2, "b");
                    lua_pushnumber(L, static_cast<lua_Number>(c.speed));
                    lua_setfield(L, -2, "speed");
                    lua_pushinteger(L, lua_Integer(c.materialA));
                    lua_setfield(L, -2, "materialA");
                    lua_pushinteger(L, lua_Integer(c.materialB));
                    lua_setfield(L, -2, "materialB");
                    ScriptVM::pushVec3(L, c.point);
                    lua_setfield(L, -2, "pos");
                    return 1;
                });
            }
        }
    }
#endif
    m_vm->updateTimers(now);
    auto inbox = std::move(m_inbox);
    m_inbox.clear();
    for (const Message& m : inbox) {
        m_vm->callHookWith("NetMessage", [&](lua_State* L) {
            lua_pushlstring(L, m.name.data(), m.name.size());
            std::string err;
            if (!ScriptVM::decodeValue(L, m.data, err)) {
                if (warn) warn("script message '" + m.name + "' from player " + std::to_string(m.from) + " is damaged (" + err + "): data is nil");
                lua_pushnil(L);
            }
            lua_pushinteger(L, m.from);
            return 3;
        });
    }
    m_calls->update(now);
    m_vm->callHook("Think", dt);
    m_tables->update(); // what this tick changed goes out
#if KHY_ENABLE_JOLT
    if (RigidWorld* w = m_services.world) {
        std::vector<net::NetBodyState> states;
        for (const Body& b : m_bodies) {
            if (!b.netId || !b.dynamic) continue;
            net::NetBodyState s;
            s.id = b.netId;
            s.position = w->position(b.id);
            s.rotation = w->rotation(b.id);
            s.velocity = w->velocity(b.id);
            s.sleeping = !w->isActive(b.id);
            states.push_back(s);
        }
        m_net.setBodies(states);
    }
#endif
    report();
}

void ServerScripts::shutdown() {
    if (!m_vm) return;
    m_vm->callHook("Shutdown");
    report();
    for (const std::string& f : m_files) m_vm->unload(f);
    m_vm->unload("console"); // what `lua` lines made
    m_files.clear();
    m_calls.reset(); // their callbacks live in the vm
    m_tables.reset();
#if KHY_ENABLE_JOLT
    m_breakables.reset();
#endif
#if KHY_ENABLE_JOLT
    if (RigidWorld* w = m_services.world)
        for (const auto& [id, body] : m_capsules) w->remove(body);
#endif
    m_capsules.clear();
    m_vm.reset();
}

void ServerScripts::playerJoined(uint8_t id, const std::string& name) {
    m_names[id] = name;
    m_vm->callHook("PlayerJoin", int(id), name);
    report();
}

void ServerScripts::playerLeft(uint8_t id) {
    const std::string name = m_names.count(id) ? m_names[id] : std::string();
    m_names.erase(id);
    m_tables->playerLeft(id);
#if KHY_ENABLE_JOLT
    if (auto it = m_capsules.find(id); it != m_capsules.end()) {
        if (m_services.world) m_services.world->remove(it->second);
        m_capsules.erase(it);
    }
#endif
    m_vm->callHook("PlayerLeave", int(id), name);
    report();
}

void ServerScripts::netMessage(const net::GameEventMsg& e) {
    if (e.kind == script_net::kScriptCall) {
        m_calls->callReceived(e.fromPlayer, e.payload);
        return;
    }
    if (e.kind == net::kTableSubscribe || e.kind == net::kTableUnsubscribe) {
        m_tables->received(e.kind, e.fromPlayer, e.payload);
        return;
    }
    if (e.kind != script_net::kScriptEvent) return;
    // name \0 value-bytes (ScriptVM::encodeValue); anything else is dropped.
    const auto zero = std::find(e.payload.begin(), e.payload.end(), uint8_t(0));
    if (zero == e.payload.end() || zero == e.payload.begin() || zero - e.payload.begin() > 64) {
        if (warn) warn("dropped a script message from player " + std::to_string(e.fromPlayer) + ": no name");
        return;
    }
    if (m_inbox.size() >= maxMessagesWaiting) {
        if (warn) warn("dropped a script message from player " + std::to_string(e.fromPlayer) + ": " + std::to_string(maxMessagesWaiting) + " already waiting");
        return;
    }
    m_inbox.push_back({ std::string(e.payload.begin(), zero), std::string(zero + 1, e.payload.end()), e.fromPlayer });
}

void ServerScripts::syncCapsules(float dt) {
#if KHY_ENABLE_JOLT
    RigidWorld* w = m_services.world;
    if (!w) return;
    const std::vector<net::RemotePlayer> players = m_net.players(m_time);
    for (auto it = m_capsules.begin(); it != m_capsules.end();) {
        // A spectator (net.solid(player, false)) doesn't touch the ball.
        const bool present = m_net.solid(it->first) &&
                             std::any_of(players.begin(), players.end(), [&](const net::RemotePlayer& p) { return p.id == it->first && p.hasState; });
        if (present) { ++it; continue; }
        w->remove(it->second);
        it = m_capsules.erase(it);
    }
    const glm::quat upright(1.0f, 0.0f, 0.0f, 0.0f);
    for (const net::RemotePlayer& p : players) {
        if (!p.hasState || !m_net.solid(p.id)) continue;
        const glm::vec3 centre = p.state.position + glm::vec3(0.0f, kCapsuleCentre, 0.0f);
        auto it = m_capsules.find(p.id);
        if (it == m_capsules.end()) {
            RigidWorld::BodyDesc d;
            d.shape = RigidWorld::Shape::Capsule;
            d.radius = kCapsuleRadius;
            d.halfHeight = kCapsuleHalfHeight;
            d.motion = RigidWorld::Motion::Kinematic;
            d.position = centre;
            const RigidWorld::BodyId b = w->add(d);
            if (b != RigidWorld::kNoBody) m_capsules[p.id] = b;
            continue;
        }
        if (glm::length(w->position(it->second) - centre) > kSnapDistance) w->setTransform(it->second, centre, upright);
        else w->moveKinematic(it->second, centre, upright, dt);
    }
#else
    (void)dt;
#endif
}

bool ServerScripts::runAtomically(const std::function<bool()>& run) {
    m_inCall = true;
    m_tables->server().beginUndo();
    const bool ok = m_services.store ? m_services.store->transaction(run) : run();
    m_inCall = false;
    if (ok) m_tables->server().endUndo();
    else m_tables->server().rollback();
    std::vector<std::function<void()>> held = std::move(m_held);
    m_held.clear();
    if (ok) {
        for (const auto& f : held) f();
    } else {
        // Its spawns were never announced: they just go.
#if KHY_ENABLE_JOLT
        for (uint32_t id : m_boxesInCall)
            if (m_breakables) {
                m_breakables->setNetId(id, 0);
                m_breakables->remove(id);
            }
#endif
        for (uint32_t id : m_spawnedInCall) {
#if KHY_ENABLE_JOLT
            if (m_services.world) m_services.world->remove(id);
#endif
            std::erase_if(m_bodies, [id](const Body& b) { return b.id == id; });
        }
        if (m_boardsBefore && m_services.leaderboards) *m_services.leaderboards = *m_boardsBefore;
    }
    m_spawnedInCall.clear();
    m_boxesInCall.clear();
    m_boardsBefore.reset();
    return ok;
}

void ServerScripts::effect(std::function<void()> f) {
    if (m_inCall) m_held.push_back(std::move(f));
    else f();
}

void ServerScripts::release(const std::string& source) {
    if (m_calls) m_calls->release(source);
    if (m_tables) m_tables->release(source);
    for (const Body& b : m_bodies) {
        if (b.source != source) continue;
        if (b.netId) m_net.despawn(b.netId);
#if KHY_ENABLE_JOLT
        if (m_services.world) m_services.world->remove(b.id);
#endif
    }
    std::erase_if(m_bodies, [&](const Body& b) { return b.source == source; });
#if KHY_ENABLE_JOLT
    for (const Walker& c : m_walkers)
        if (c.source == source && m_services.world) m_services.world->removeCharacter(c.id);
    std::erase_if(m_walkers, [&](const Walker& c) { return c.source == source; });
    if (m_breakables) m_breakables->release(source);
#endif
}

std::string ServerScripts::command(const std::string& cmd, const std::string& arg) {
    if (cmd == "scripts") {
        std::string s;
        const auto& stopped = m_vm->stoppedScripts();
        for (const std::string& f : m_files) {
            size_t bodies = 0;
            for (const Body& b : m_bodies) bodies += b.source == f;
            const bool stop = std::find(stopped.begin(), stopped.end(), f) != stopped.end();
            s += (s.empty() ? "" : "\n") + std::filesystem::path(f).filename().string() + (stop ? "  STOPPED" : "") + "  " + std::to_string(bodies) +
                 " bodies  " + std::to_string(static_cast<int>(m_vm->cpuSeconds(f) * 1000.0)) + " ms of Lua so far";
        }
        return s.empty() ? "no server scripts (sv_*.lua, sh_*.lua) in '" + m_folder + "'" : s;
    }
    if (cmd == "reload") {
        // New files too: a script added while the server runs.
        std::error_code ec;
        std::vector<std::string> found;
        for (const auto& e : std::filesystem::directory_iterator(m_folder, ec))
            if (e.is_regular_file() && e.path().extension() == ".lua" && serverRealm(e.path().generic_string())) found.push_back(e.path().generic_string());
        std::sort(found.begin(), found.end());
        size_t n = 0;
        for (const std::string& path : found) {
            if (!arg.empty() && std::filesystem::path(path).filename().string() != arg) continue;
            if (std::find(m_files.begin(), m_files.end(), path) == m_files.end()) {
                m_files.push_back(path);
                m_vm->runFile(path);
            } else {
                m_vm->reloadFile(path);
            }
            ++n;
        }
        // Deleted since: unloaded.
        for (auto it = m_files.begin(); it != m_files.end();) {
            if (arg.empty() && std::find(found.begin(), found.end(), *it) == found.end()) {
                m_vm->unload(*it);
                it = m_files.erase(it);
            } else {
                ++it;
            }
        }
        const size_t errorsBefore = m_errorsSeen;
        report();
        if (!arg.empty() && n == 0) return "no server script '" + arg + "' (scripts lists them)";
        return "reloaded " + std::to_string(n) + " script(s)" + (m_vm->errors().size() > errorsBefore ? " (with errors, above)" : "");
    }
    if (cmd == "lua") {
        if (arg.empty()) return "usage: lua <code>";
        const bool ok = m_vm->runString(arg, "console");
        report();
        return ok ? "ok" : "error (above)";
    }
    return {};
}

// ---------------------------------------------------------------- bindings

void ServerScripts::bind() {
    ScriptVM& vm = *m_vm;
    vm.registerFunction("khy", "log", [this](lua_State* L) {
        std::string out;
        for (int i = 1; i <= lua_gettop(L); ++i) {
            if (i > 1) out += ' ';
            size_t len = 0;
            const char* s = luaL_tolstring(L, i, &len);
            out.append(s, len);
            lua_pop(L, 1);
        }
        if (log) log("script " + std::filesystem::path(m_vm->currentSource()).filename().string() + ": " + out);
        return 0;
    });
    vm.registerFunction("khy", "time", [this](lua_State* L) { lua_pushnumber(L, m_time); return 1; });
    vm.registerFunction("khy", "dt", [this](lua_State* L) { lua_pushnumber(L, static_cast<lua_Number>(m_dt)); return 1; });

    // net.* as in a game (docs/SCRIPTING.md), from the server's side.
    vm.registerFunction("net", "role", [](lua_State* L) { lua_pushstring(L, "server"); return 1; });
    vm.registerFunction("net", "time", [this](lua_State* L) { lua_pushnumber(L, m_net.sessionTime()); return 1; }); // the shared clock (clients: NetClient::serverTime)
    vm.registerFunction("net", "isServer", [](lua_State* L) { lua_pushboolean(L, 1); return 1; });
    vm.registerFunction("net", "connected", [this](lua_State* L) { lua_pushboolean(L, m_net.running()); return 1; });
    vm.registerFunction("net", "playerId", [](lua_State* L) { lua_pushinteger(L, 0); return 1; }); // the server, as the host is
    // net.players() -> { { id = 1, name = "Kees", pos = Vec }, ... }
    vm.registerFunction("net", "players", [this](lua_State* L) {
        const std::vector<net::RemotePlayer> players = m_net.players(m_time);
        lua_createtable(L, int(players.size()), 0);
        for (size_t i = 0; i < players.size(); ++i) {
            lua_createtable(L, 0, 3);
            lua_pushinteger(L, players[i].id);
            lua_setfield(L, -2, "id");
            lua_pushstring(L, players[i].name.c_str());
            lua_setfield(L, -2, "name");
            if (players[i].hasState) {
                ScriptVM::pushVec3(L, players[i].state.position);
                lua_setfield(L, -2, "pos");
            }
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // net.send(name, data [, player]): to every player, or to one.
    vm.registerFunction("net", "send", [this](lua_State* L) {
        size_t len = 0;
        const char* name = luaL_checklstring(L, 1, &len);
        if (len == 0 || len > 64 || std::memchr(name, 0, len)) return luaL_error(L, "net.send: the name must be 1-64 characters");
        std::string bytes, err;
        if (!ScriptVM::encodeValue(L, 2, bytes, err, net::kMaxEventBytes - 1 - len)) return luaL_error(L, "net.send: %s", err.c_str());
        std::vector<uint8_t> payload = scriptMessage(name, len, bytes);
        if (lua_isnoneornil(L, 3)) {
            effect([this, message = std::move(payload)] { m_net.sendEvent(script_net::kScriptEvent, message); });
        } else {
            const lua_Integer to = luaL_checkinteger(L, 3);
            if (to < 1 || to > 255 || !m_names.count(uint8_t(to))) {
                lua_pushboolean(L, 0);
                return 1;
            }
            effect([this, to, message = std::move(payload)] { m_net.sendEventTo(uint8_t(to), script_net::kScriptEvent, message); });
        }
        lua_pushboolean(L, 1);
        return 1;
    });

    // Groups (docs/NETWORKING.md "Groups"): rooms in one server, like courts.
    auto playerArg = [this](lua_State* L, const char* what) {
        const lua_Integer id = luaL_checkinteger(L, 1);
        if (id < 1 || id > 255 || !m_names.count(uint8_t(id))) khy::luaError(L, "%s: no player %d here", what, int(id));
        return uint8_t(id);
    };
    auto groupArg = [](lua_State* L, int index, const char* what) {
        const lua_Integer g = luaL_checkinteger(L, index);
        if (g < 0 || g > 65535) khy::luaError(L, "%s: a group is 0 to 65535", what);
        return uint16_t(g);
    };
    vm.registerFunction("net", "setGroup", [this, playerArg, groupArg](lua_State* L) {
        m_net.setGroup(playerArg(L, "net.setGroup"), groupArg(L, 2, "net.setGroup"));
        return 0;
    });
    vm.registerFunction("net", "group", [this](lua_State* L) {
        lua_pushinteger(L, m_net.group(uint8_t(std::clamp<lua_Integer>(luaL_checkinteger(L, 1), 0, 255))));
        return 1;
    });
    vm.registerFunction("net", "showGroups", [this, playerArg, groupArg](lua_State* L) {
        const uint8_t id = playerArg(L, "net.showGroups");
        std::vector<uint16_t> groups;
        if (!lua_isnoneornil(L, 2)) {
            luaL_checktype(L, 2, LUA_TTABLE);
            for (lua_Integer i = 1, n = lua_Integer(lua_rawlen(L, 2)); i <= n && i <= 64; ++i) {
                lua_rawgeti(L, 2, i);
                groups.push_back(groupArg(L, -1, "net.showGroups"));
                lua_pop(L, 1);
            }
        }
        m_net.showGroups(id, std::move(groups));
        return 0;
    });
    vm.registerFunction("net", "solid", [this, playerArg](lua_State* L) {
        m_net.setSolid(playerArg(L, "net.solid"), lua_toboolean(L, 2));
        return 0;
    });

    // server.*: what only a server script does.
    vm.registerFunction("server", "name", [this](lua_State* L) { lua_pushstring(L, m_services.serverName.c_str()); return 1; });
    vm.registerFunction("server", "say", [this](lua_State* L) {
        size_t len = 0;
        const char* text = luaL_checklstring(L, 1, &len);
        len = std::min(len, net::kMaxEventBytes);
        effect([this, msg = std::vector<uint8_t>(text, text + len)] { m_net.sendEvent(net::kEventServerMessage, msg); });
        return 0;
    });
    vm.registerFunction("server", "kick", [this](lua_State* L) {
        const lua_Integer id = luaL_checkinteger(L, 1);
        const std::string reason = luaL_optstring(L, 2, "kicked by the server");
        if (id < 1 || id > 255 || !m_names.count(uint8_t(id)) || !m_services.kick) {
            lua_pushboolean(L, 0);
            return 1;
        }
        effect([this, id, reason] { m_services.kick(uint8_t(id), reason); });
        lua_pushboolean(L, 1);
        return 1;
    });
    if (m_services.leaderboards) {
        // server.score(board, player, score): player is an id here or a name.
        vm.registerFunction("server", "score", [this](lua_State* L) {
            const std::string board = luaL_checkstring(L, 1);
            std::string player;
            if (lua_isinteger(L, 2)) {
                const lua_Integer id = lua_tointeger(L, 2);
                if (id < 1 || id > 255 || !m_names.count(uint8_t(id))) return luaL_error(L, "server.score: no player %d here", int(id));
                player = m_names[uint8_t(id)];
            } else {
                player = luaL_checkstring(L, 2);
            }
            const lua_Number score = luaL_checknumber(L, 3);
            if (!Leaderboard::validBoardName(board)) return luaL_error(L, "server.score: '%s' isn't a board name", board.c_str());
            if (player.empty() || score != score || score < -2147483648.0 || score > 2147483647.0)
                return luaL_error(L, "server.score: needs a player and a whole number score");
            if (m_inCall && !m_boardsBefore) m_boardsBefore = std::make_unique<Leaderboard>(*m_services.leaderboards);
            // A shared leaderboard hears of it only once the call succeeded (effect).
            Leaderboard& boards = *m_services.leaderboards;
            const auto forward = std::move(boards.onSubmit);
            boards.onSubmit = {};
            const uint64_t when = unixTime();
            const bool in = boards.submit(board, player, int32_t(score), when);
            boards.onSubmit = forward;
            if (in && forward) effect([forward, board, player, s = int32_t(score), when] { forward(board, player, s, when); });
            lua_pushboolean(L, in);
            return 1;
        });
        // server.top(board [, n]) -> { { name = "Kees", score = 12 }, ... }
        vm.registerFunction("server", "top", [this](lua_State* L) {
            const std::string board = luaL_checkstring(L, 1);
            const auto n = size_t(std::clamp<lua_Integer>(luaL_optinteger(L, 2, 10), 1, 100));
            const auto entries = m_services.leaderboards->top(board, n);
            lua_createtable(L, int(entries.size()), 0);
            for (size_t i = 0; i < entries.size(); ++i) {
                lua_createtable(L, 0, 2);
                lua_pushstring(L, entries[i].name.c_str());
                lua_setfield(L, -2, "name");
                lua_pushinteger(L, entries[i].score);
                lua_setfield(L, -2, "score");
                lua_rawseti(L, -2, lua_Integer(i) + 1);
            }
            return 1;
        });
    }
    m_calls = std::make_unique<ScriptCalls>(vm, ScriptCalls::Link{
        [] { return true; },
        {},
        [this](int player, const std::vector<uint8_t>& bytes) { m_net.sendEventTo(uint8_t(player), script_net::kScriptReply, bytes); },
        [] { return 0; }, // the server, as the host is
        [this](const std::function<bool()>& run) { return runAtomically(run); },
    });
    m_calls->maxPayloadBytes = net::kMaxEventBytes;
    m_calls->warn = [this](const std::string& line) {
        if (warn) warn(line);
        else if (log) log(line);
    };
    m_calls->bind();
    net::TableLimits limits;
    limits.maxEventBytes = net::kMaxEventBytes;
    m_tables = std::make_unique<ScriptTables>(vm, ScriptTables::Link{
        [] { return true; },
        [] { return false; },
        {},
        [this](int player, const std::vector<uint8_t>& bytes) { m_net.sendEventTo(uint8_t(player), net::kTableRows, bytes); },
    }, limits);
    m_tables->bind();
    bindPhysics();
    bindBreakables();
    bindGameRules(vm, m_rules);
    if (m_services.store) {
        m_store = std::make_unique<ScriptStore>(*m_services.store, m_services.game);
        m_store->bind(vm);
    }
}

void ServerScripts::bindPhysics() {
#if KHY_ENABLE_JOLT
    RigidWorld* w = m_services.world;
    if (!w) return;
    ScriptVM& vm = *m_vm;
    // physics.box, sphere, capsule, wedge and hull: the same options as in a game (khy/ScriptBodySpawn.h).
    auto spawn = [this](lua_State* L, script_body::Kind kind) {
        const std::string src = m_vm->currentSource();
        const size_t mine = static_cast<size_t>(std::count_if(m_bodies.begin(), m_bodies.end(), [&](const Body& b) { return b.source == src; }));
        if (mine >= maxBodiesPerScript) return luaL_error(L, "physics: this script already has %d bodies (maxBodiesPerScript)", int(maxBodiesPerScript));
        script_net::BodySpawn d;
        script_body::read(L, 1, kind, d);
        const auto group = uint16_t(std::clamp(ScriptVM::fieldNumber(L, 1, "group", 0.0f), 0.0f, 65535.0f));
        const uint32_t id = spawnBody(d, group, src, nextKey(src));
        if (!id) return luaL_error(L, "physics: body limit reached");
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    };
    auto owned = [this](lua_State* L, int idx) -> uint32_t {
        const auto id = uint32_t(luaL_checkinteger(L, idx));
        for (const Body& b : m_bodies)
            if (b.id == id) return id;
        khy::luaError(L, "physics: %d is not a body spawned by a script", int(id));
        return 0;
    };
    vm.registerFunction("physics", "box", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Box); });
    vm.registerFunction("physics", "sphere", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Sphere); });
    vm.registerFunction("physics", "capsule", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Capsule); });
    vm.registerFunction("physics", "wedge", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Wedge); });
    vm.registerFunction("physics", "hull", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Hull); });
    vm.registerFunction("physics", "remove", [this, w, owned](lua_State* L) {
        const uint32_t id = owned(L, 1);
        effect([this, w, id] {
            for (const Body& b : m_bodies)
                if (b.id == id && b.netId) m_net.despawn(b.netId);
            w->remove(id);
            std::erase_if(m_bodies, [id](const Body& b) { return b.id == id; });
        });
        return 0;
    });
    // physics.setColor, setSize and setRadius: the same as in a game. The change is made when the script's turn ends, and the
    // body's description (what a late joiner is sent) is changed with it, so every player sees the new look.
    auto relook = [this, w](uint32_t id, const std::function<bool(script_net::BodySpawn&)>& change) {
        effect([this, w, id, change] {
            for (Body& b : m_bodies) {
                if (b.id != id) continue;
                auto d = script_net::decodeBody(b.desc);
                if (!d || !change(*d)) return;
                if (d->shape == script_net::BodySpawn::Shape::Box) w->setBoxHalfExtents(id, d->halfExtents);
                else if (d->shape == script_net::BodySpawn::Shape::Sphere) w->setSphereRadius(id, d->radius);
                b.desc = script_net::encode(*d);
                if (b.netId) m_net.spawn(net::SpawnMsg{ b.netId, script_net::kSpawnBody, b.desc }, true);
                return;
            }
        });
    };
    vm.registerFunction("physics", "setColor", [relook, owned](lua_State* L) {
        const uint32_t id = owned(L, 1);
        const glm::vec3 c = glm::clamp(ScriptVM::toVec3(L, 2), glm::vec3(0.0f), glm::vec3(1.0f));
        relook(id, [c](script_net::BodySpawn& d) { d.color = c; return true; });
        return 0;
    });
    vm.registerFunction("physics", "setSize", [this, relook, owned](lua_State* L) {
        const uint32_t id = owned(L, 1);
        const glm::vec3 size = ScriptVM::toVec3(L, 2);
        if (!(size.x > 0.0f && size.y > 0.0f && size.z > 0.0f) || !std::isfinite(size.x + size.y + size.z))
            return luaL_error(L, "physics.setSize: the size needs a width, a height and a depth above 0");
        bool box = false;
        for (const Body& b : m_bodies)
            if (b.id == id) {
                const auto d = script_net::decodeBody(b.desc);
                box = d && d->shape == script_net::BodySpawn::Shape::Box;
            }
        const glm::vec3 half = glm::max(size * 0.5f, glm::vec3(0.01f));
        if (box) relook(id, [half](script_net::BodySpawn& d) { d.halfExtents = half; return true; });
        lua_pushboolean(L, box);
        return 1;
    });
    vm.registerFunction("physics", "setRadius", [this, relook, owned](lua_State* L) {
        const uint32_t id = owned(L, 1);
        const float radius = static_cast<float>(luaL_checknumber(L, 2));
        if (!(radius > 0.0f) || !std::isfinite(radius)) return luaL_error(L, "physics.setRadius: the radius needs a number above 0");
        bool ball = false;
        for (const Body& b : m_bodies)
            if (b.id == id) {
                const auto d = script_net::decodeBody(b.desc);
                ball = d && d->shape == script_net::BodySpawn::Shape::Sphere;
            }
        const float r = std::max(radius, 0.005f);
        if (ball) relook(id, [r](script_net::BodySpawn& d) { d.radius = r; return true; });
        lua_pushboolean(L, ball);
        return 1;
    });
    vm.registerFunction("physics", "position", [w, owned](lua_State* L) { ScriptVM::pushVec3(L, w->position(owned(L, 1))); return 1; });
    vm.registerFunction("physics", "velocity", [w, owned](lua_State* L) { ScriptVM::pushVec3(L, w->velocity(owned(L, 1))); return 1; });
    // How a body is turned now: Vec(pitch, yaw, roll) in degrees, and the quaternion {x, y, z, w}.
    vm.registerFunction("physics", "rotation", [w, owned](lua_State* L) {
        const glm::quat q = w->rotation(owned(L, 1));
        ScriptVM::pushVec3(L, script_body::eulerDegrees(q));
        lua_createtable(L, 0, 4);
        lua_pushnumber(L, lua_Number(q.x));
        lua_setfield(L, -2, "x");
        lua_pushnumber(L, lua_Number(q.y));
        lua_setfield(L, -2, "y");
        lua_pushnumber(L, lua_Number(q.z));
        lua_setfield(L, -2, "z");
        lua_pushnumber(L, lua_Number(q.w));
        lua_setfield(L, -2, "w");
        return 2;
    });
    vm.registerFunction("physics", "setPosition", [w, owned](lua_State* L) {
        script_body::teleport(L, *w, owned(L, 1));
        return 0;
    });
    vm.registerFunction("physics", "setVelocity", [w, owned](lua_State* L) { w->setVelocity(owned(L, 1), ScriptVM::toVec3(L, 2)); return 0; });
    vm.registerFunction("physics", "impulse", [w, owned](lua_State* L) {
        const uint32_t id = owned(L, 1);
        w->addImpulse(id, ScriptVM::toVec3(L, 2), lua_istable(L, 3) ? ScriptVM::toVec3(L, 3) : w->position(id));
        return 0;
    });
    vm.registerFunction("physics", "raycast", [w](lua_State* L) {
        const RigidWorld::RayHit h = w->raycast(ScriptVM::toVec3(L, 1), ScriptVM::toVec3(L, 2), float(luaL_optnumber(L, 3, 100.0)));
        if (!h.hit) {
            lua_pushnil(L);
            return 1;
        }
        lua_createtable(L, 0, 5);
        ScriptVM::pushVec3(L, h.point);
        lua_setfield(L, -2, "pos");
        ScriptVM::pushVec3(L, h.normal);
        lua_setfield(L, -2, "normal");
        lua_pushnumber(L, static_cast<lua_Number>(h.distance));
        lua_setfield(L, -2, "distance");
        lua_pushinteger(L, lua_Integer(h.body));
        lua_setfield(L, -2, "body");
        lua_pushinteger(L, lua_Integer(h.material));
        lua_setfield(L, -2, "material");
        return 1;
    });
    vm.registerFunction("physics", "count", [this](lua_State* L) { lua_pushinteger(L, lua_Integer(m_bodies.size())); return 1; });
    // character.*: a walking character a script steers (the game's scripts have the same; docs/api/lua/character.yaml). It lives on
    // the server only: players see it when a script gives them something to see (a body or a model it moves along).
    auto mineWalker = [this](lua_State* L, int idx) -> uint32_t {
        const auto id = uint32_t(luaL_checkinteger(L, idx));
        const std::string src = m_vm->currentSource();
        for (const Walker& c : m_walkers)
            if (c.id == id && c.source == src) return id;
        khy::luaError(L, "character: %d is not a character this script spawned", int(id));
        return 0;
    };
    vm.registerFunction("character", "spawn", [this, w](lua_State* L) {
        const std::string src = m_vm->currentSource();
        const size_t mine = static_cast<size_t>(std::count_if(m_walkers.begin(), m_walkers.end(), [&](const Walker& c) { return c.source == src; }));
        if (mine >= maxCharactersPerScript) return luaL_error(L, "character.spawn: this script already has %d characters (maxCharactersPerScript)", int(maxCharactersPerScript));
        const RigidWorld::CharacterId id = w->addCharacter(script_body::readCharacter(L, 1));
        m_walkers.push_back({ id, src });
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    vm.registerFunction("character", "move", [w, mineWalker](lua_State* L) {
        const uint32_t id = mineWalker(L, 1);
        w->setCharacterInput(id, script_body::readCharacterInput(L, 2));
        return 0;
    });
    vm.registerFunction("character", "position", [w, mineWalker](lua_State* L) { ScriptVM::pushVec3(L, w->characterPosition(mineWalker(L, 1))); return 1; });
    vm.registerFunction("character", "velocity", [w, mineWalker](lua_State* L) { ScriptVM::pushVec3(L, w->characterVelocity(mineWalker(L, 1))); return 1; });
    vm.registerFunction("character", "grounded", [w, mineWalker](lua_State* L) { lua_pushboolean(L, w->characterOnGround(mineWalker(L, 1))); return 1; });
    vm.registerFunction("character", "teleport", [w, mineWalker](lua_State* L) {
        w->teleportCharacter(mineWalker(L, 1), ScriptVM::toVec3(L, 2));
        return 0;
    });
    vm.registerFunction("character", "remove", [this, w, mineWalker](lua_State* L) {
        const uint32_t id = mineWalker(L, 1);
        effect([this, w, id] {
            w->removeCharacter(id);
            std::erase_if(m_walkers, [id](const Walker& c) { return c.id == id; });
        });
        return 0;
    });
    vm.registerFunction("character", "valid", [this](lua_State* L) {
        const auto id = static_cast<uint32_t>(luaL_optinteger(L, 1, 0));
        const std::string src = m_vm->currentSource();
        lua_pushboolean(L, std::any_of(m_walkers.begin(), m_walkers.end(), [&](const Walker& c) { return c.id == id && c.source == src; }));
        return 1;
    });
    vm.registerFunction("character", "count", [this](lua_State* L) { lua_pushinteger(L, lua_Integer(m_walkers.size())); return 1; });
#endif
}

// ------------------------------------------------------------ world saves

namespace {
std::string hex(const std::vector<uint8_t>& bytes) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (uint8_t b : bytes) {
        s += d[b >> 4];
        s += d[b & 15];
    }
    return s;
}
std::optional<std::vector<uint8_t>> unhex(const std::string& s) {
    if (s.size() % 2) return std::nullopt;
    std::vector<uint8_t> out;
    for (size_t i = 0; i < s.size(); i += 2) {
        auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
        const int hi = v(s[i]), lo = v(s[i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        out.push_back(static_cast<uint8_t>(hi * 16 + lo));
    }
    return out;
}
nlohmann::json vec(const glm::vec3& v) { return { v.x, v.y, v.z }; }
nlohmann::json quat(const glm::quat& q) { return { q.w, q.x, q.y, q.z }; }
bool readVec(const nlohmann::json& j, const char* key, glm::vec3& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return false;
    for (const auto& x : *it)
        if (!x.is_number()) return false;
    out = glm::vec3((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>());
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}
bool readQuat(const nlohmann::json& j, const char* key, glm::quat& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 4) return false;
    for (const auto& x : *it)
        if (!x.is_number()) return false;
    out = glm::normalize(glm::quat((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(), (*it)[3].get<float>()));
    return std::isfinite(out.w) && std::isfinite(out.x);
}
} // namespace

std::string ServerScripts::nextKey(const std::string& source) {
    const std::string file = std::filesystem::path(source).filename().string();
    return file + "#" + std::to_string(m_spawnCount[file]++);
}

std::string ServerScripts::saveWorld() const {
    nlohmann::json objects = nlohmann::json::array();
#if KHY_ENABLE_JOLT
    const RigidWorld* w = m_services.world;
    if (w) {
        for (const Body& b : m_bodies) {
            if (b.key.empty() || b.source == "console") continue; // what `lua` lines made isn't the world
            nlohmann::json o{ { "key", b.key }, { "source", b.source }, { "kind", "body" }, { "desc", hex(b.desc) }, { "group", b.group } };
            if (b.dynamic) {
                o["pos"] = vec(w->position(b.id));
                o["rot"] = quat(w->rotation(b.id));
                o["vel"] = vec(w->velocity(b.id));
                o["spin"] = vec(w->angularVelocity(b.id));
            }
            objects.push_back(std::move(o));
        }
        if (m_breakables) {
            const RigidBreakables& rigid = m_breakables->rigid();
            for (const auto& [id, key] : m_boxKeys) {
                const std::vector<uint8_t>* desc = m_breakables->descOf(id);
                const std::string source = m_breakables->sourceOf(id);
                if (!desc || source == "console") continue;
                nlohmann::json o{ { "key", key }, { "source", source }, { "kind", "box" }, { "desc", hex(*desc) } };
                nlohmann::json bonds = nlohmann::json::array();
                for (const auto& [a, b2] : rigid.brokenBorders(id)) bonds.push_back({ a, b2 });
                o["bonds"] = std::move(bonds);
                // Where each piece-body lies: by its first piece.
                nlohmann::json pieces = nlohmann::json::array();
                std::vector<RigidWorld::BodyId> seen;
                const RigidFracture* f = rigid.fracture(id);
                for (uint32_t c = 0; f && c < f->chunks.size(); ++c) {
                    const RigidWorld::BodyId body = rigid.bodyOf(id, c);
                    if (body == RigidWorld::kNoBody || std::find(seen.begin(), seen.end(), body) != seen.end()) continue;
                    seen.push_back(body);
                    pieces.push_back({ { "chunk", c }, { "pos", vec(w->position(body)) }, { "rot", quat(w->rotation(body)) }, { "vel", vec(w->velocity(body)) } });
                }
                o["pieces"] = std::move(pieces);
                objects.push_back(std::move(o));
            }
        }
    }
#endif
    nlohmann::json counts = nlohmann::json::object();
    for (const auto& [file, n] : m_spawnCount) counts[file] = n;
    return nlohmann::json{ { "version", 1 }, { "objects", objects }, { "counts", counts } }.dump();
}

bool ServerScripts::restoreWorld(const std::string& text, std::string* error) try {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || j.value("version", 0) != 1 || !j.contains("objects") || !j["objects"].is_array()) {
        if (error) *error = "not a world save this server reads";
        return false;
    }
    m_restore.clear();
    for (const auto& o : j["objects"])
        if (o.is_object() && o.contains("key") && o["key"].is_string()) m_restore[o["key"].get<std::string>()] = o.dump();
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

// A spawn whose key was saved: where it lay, how it moved, what broke.
void ServerScripts::applySaved(uint32_t id, bool box, const std::string& key) {
#if KHY_ENABLE_JOLT
    auto it = m_restore.find(key);
    if (it == m_restore.end()) return;
    const nlohmann::json o = nlohmann::json::parse(it->second, nullptr, false);
    m_restore.erase(it);
    RigidWorld* w = m_services.world;
    if (!w || o.is_discarded() || jsonread::text(o, "kind") != (box ? "box" : "body")) return;
    ++m_restoredCount;
    if (!box) {
        glm::vec3 p, v, spin;
        glm::quat r;
        if (readVec(o, "pos", p) && readQuat(o, "rot", r)) w->setTransform(id, p, r);
        if (readVec(o, "vel", v)) w->setVelocity(id, v);
        if (readVec(o, "spin", spin)) w->setAngularVelocity(id, spin);
        return;
    }
    RigidBreakables& rigid = m_breakables->rigid();
    std::vector<std::pair<uint32_t, uint32_t>> bonds;
    if (o.contains("bonds") && o["bonds"].is_array())
        for (const auto& b : o["bonds"])
            if (b.is_array() && b.size() == 2 && b[0].is_number_unsigned() && b[1].is_number_unsigned()) bonds.emplace_back(b[0].get<uint32_t>(), b[1].get<uint32_t>());
    if (!bonds.empty()) {
        rigid.applyBrokenBorders(id, bonds);
        m_breakables->setBroken(id); // its Break hook already ran, before the restart
    }
    if (o.contains("pieces") && o["pieces"].is_array())
        for (const auto& p : o["pieces"]) {
            glm::vec3 pos, vel;
            glm::quat rot;
            if (!p.is_object() || !p.contains("chunk") || !p["chunk"].is_number_unsigned()) continue;
            const RigidWorld::BodyId body = rigid.bodyOf(id, p["chunk"].get<uint32_t>());
            if (body == RigidWorld::kNoBody) continue;
            if (readVec(p, "pos", pos) && readQuat(p, "rot", rot)) w->setTransform(body, pos, rot);
            if (readVec(p, "vel", vel)) w->setVelocity(body, vel);
        }
#else
    (void)id;
    (void)box;
    (void)key;
#endif
}

void ServerScripts::rebuildRestLeft() {
#if KHY_ENABLE_JOLT
    const std::map<std::string, std::string> left = std::move(m_restore);
    m_restore.clear();
    for (const auto& [key, text] : left) {
        const nlohmann::json o = nlohmann::json::parse(text, nullptr, false);
        if (o.is_discarded()) continue;
        const std::string source = jsonread::text(o, "source");
        if (std::find(m_files.begin(), m_files.end(), source) == m_files.end()) {
            if (warn) warn(khy::concat("world save: ", key, " belonged to ", source, ", which isn't loaded; not rebuilt"));
            continue;
        }
        const auto desc = unhex(jsonread::text(o, "desc"));
        const std::string kind = jsonread::text(o, "kind");
        // Later spawns of that script number on from here.
        const std::string file = key.substr(0, key.rfind('#'));
        if (const auto n = key.rfind('#'); n != std::string::npos) {
            const uint32_t ordinal = static_cast<uint32_t>(std::strtoul(key.c_str() + n + 1, nullptr, 10));
            m_spawnCount[file] = std::max(m_spawnCount[file], ordinal + 1);
        }
        uint32_t id = 0;
        m_restore[key] = text; // applySaved reads it
        if (kind == "body" && desc) {
            if (const auto b = script_net::decodeBody(*desc)) id = spawnBody(*b, static_cast<uint16_t>(o.contains("group") && o["group"].is_number() ? o["group"].get<int>() : 0), source, key);
        } else if (kind == "box" && desc && m_breakables) {
            if (const auto b = script_net::decodeRigidBox(*desc)) {
                m_pendingKey = key;
                id = m_breakables->make(*b, source);
                m_pendingKey.clear();
            }
        }
        m_restore.erase(key);
        if (!id) {
            if (warn) warn("world save: " + key + " couldn't be rebuilt (damaged, or the world is full)");
            continue;
        }
        m_vm->callHookWith("Restore", [&](lua_State* L) {
            lua_pushinteger(L, lua_Integer(id));
            lua_pushstring(L, kind.c_str());
            lua_pushstring(L, key.c_str());
            return 3;
        });
    }
#endif
}

#if KHY_ENABLE_JOLT
uint32_t ServerScripts::spawnBody(const script_net::BodySpawn& d, uint16_t group, const std::string& source, const std::string& key) {
    RigidWorld* w = m_services.world;
    if (!w) return 0;
    const RigidWorld::BodyDesc bd = script_body::toDesc(d);
    const RigidWorld::BodyId id = w->add(bd);
    if (id == RigidWorld::kNoBody) return 0;
    Body b{ id, source, 0, !d.isStatic, key, script_net::encode(d), group };
    if (m_restore.count(key)) applySaved(id, false, key);
    // Every client builds its copy (ScriptReplication.cpp on their side).
    b.netId = nextNetId();
    if (b.netId) {
        net::SpawnMsg m{ b.netId, script_net::kSpawnBody, b.desc };
        effect([this, group, spawned = std::move(m)] {
            m_net.spawn(spawned, true);
            if (group) m_net.setBodyGroup(spawned.id, group);
        });
    }
    if (m_inCall) m_spawnedInCall.push_back(id);
    m_bodies.push_back(std::move(b));
    return id;
}
#else
uint32_t ServerScripts::spawnBody(const script_net::BodySpawn&, uint16_t, const std::string&, const std::string&) { return 0; }
#endif

// breakable.*: the same pre-cut boxes as a game without FEMFX
// (khy::ScriptBreakables), spawned on every player's machine
// (script_net::kSpawnRigidBox); the server breaks them and sends the bonds.
void ServerScripts::bindBreakables() {
#if KHY_ENABLE_JOLT
    if (!m_services.world) return;
    m_breakables = std::make_unique<ScriptBreakables>(*m_services.world);
    m_breakables->maxPerScript = maxBodiesPerScript;
    m_breakables->onMade = [this](uint32_t id, const std::string& source, const std::vector<uint8_t>& desc) -> uint16_t {
        const std::string key = m_pendingKey.empty() ? nextKey(source) : m_pendingKey;
        m_boxKeys[id] = key;
        if (m_restore.count(key)) applySaved(id, true, key);
        const uint16_t netId = nextNetId();
        if (!netId) return 0;
        net::SpawnMsg m{ netId, script_net::kSpawnRigidBox, desc };
        effect([this, spawned = std::move(m)] { m_net.spawn(spawned, true); });
        if (m_inCall) m_boxesInCall.push_back(id);
        return netId;
    };
    m_breakables->onRemoved = [this](uint32_t id) { m_boxKeys.erase(id); };
    m_breakables->onGone = [this](uint16_t netId) {
        effect([this, netId] {
            m_net.despawn(netId);
            m_net.forgetBreaks(netId);
            m_sentBorders.erase(netId);
        });
    };
    m_breakables->bind(*m_vm);
#endif
}

void ServerScripts::sendBreaks() {
#if KHY_ENABLE_JOLT
    RigidBreakables& rigid = m_breakables->rigid();
    for (const auto& [id, netId] : m_breakables->netIds()) {
        const size_t count = rigid.brokenBorderCount(id);
        size_t& sent = m_sentBorders[netId];
        if (count == sent) continue;
        sent = count;
        std::vector<std::pair<uint16_t, uint16_t>> borders;
        for (const auto& [a, b] : rigid.brokenBorders(id))
            if (a <= net::kMaxChunkId && b <= net::kMaxChunkId) borders.emplace_back(static_cast<uint16_t>(a), static_cast<uint16_t>(b));
        m_net.breakBorders(netId, rigid.breakableSeed(id), borders);
    }
#endif
}

} // namespace khy::server
