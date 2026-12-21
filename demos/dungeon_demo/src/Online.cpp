// Task 181: online co-op in the dungeon (Online.h).
#include "Online.h"

#include "Coop.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <typeindex>

namespace dungeon {

namespace {

constexpr const char* kCharacter = "dungeon";   // a player's body (a RemoteBody here)
constexpr int kFirstBotSlot = 2;                // NetModule slots: 0 you, 1 your split-screen partner, 2.. the host's bots
constexpr float kSnap = 2.5f;                   // further off than this: jump there
constexpr float kApart = 0.8f;                  // two bodies' feet at least this far apart (two 0.3 m capsules and a gap)

// The yaw a NetPlayerState carries (degrees, 0 = -Z, Locomotion::facingYaw's convention).
glm::vec3 facingOf(float yawDeg) {
    const float r = glm::radians(yawDeg);
    return glm::vec3(std::sin(r), 0.0f, -std::cos(r));
}
float yawOf(const glm::vec3& f) { return glm::degrees(std::atan2(f.x, -f.z)); }

// Lua table {key = value} of plain options (strings, numbers, booleans) to text.
std::map<std::string, std::string> optionsOf(lua_State* L, int index) {
    std::map<std::string, std::string> out;
    if (!lua_istable(L, index)) return out;
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING && (lua_isstring(L, -1) || lua_isboolean(L, -1))) {
            const std::string k = lua_tostring(L, -2);
            if (lua_isboolean(L, -1)) out[k] = lua_toboolean(L, -1) ? "1" : "0";
            else out[k] = lua_tostring(L, -1);
        }
        lua_pop(L, 1);
    }
    return out;
}

} // namespace

std::vector<khy::ModuleDependency> OnlineModule::dependencies() const {
    return { { std::type_index(typeid(khy::NetModule)), true, "hosting and joining, the players' states" },
             { std::type_index(typeid(starter::PlayerModule)), true, "you" },
             { std::type_index(typeid(PartnerModule)), false, "your split-screen partner goes online too" },
             { std::type_index(typeid(RemoteBodySlot<0>)), true, "a friend's body" },
             { std::type_index(typeid(RemoteBodySlot<1>)), true, "a friend's body" },
             { std::type_index(typeid(RemoteBodySlot<2>)), true, "a friend's body" },
             { std::type_index(typeid(khy::GameShellModule)), false, "Host online on the title menu" },
             { std::type_index(typeid(khy::RigidBodyModule)), false, "a free spot to spawn on, clear of the others" },
             { std::type_index(typeid(khy::ScriptModule)), false, "the online.* Lua bindings" } };
}

void OnlineModule::init(khy::Application& app) {
    m_app = &app;
    m_net = app.getModule<khy::NetModule>();
    m_scripts = app.getModule<khy::ScriptModule>();
    m_player = app.getModule<starter::PlayerModule>();
    m_partner = app.getModule<PartnerModule>();
    m_bodies = { app.getModule<RemoteBodySlot<0>>(), app.getModule<RemoteBodySlot<1>>(), app.getModule<RemoteBodySlot<2>>() };
    for (int i = 0; i < kBodies; ++i) {
        if (!m_bodies[static_cast<size_t>(i)]) continue;
        m_bodies[static_cast<size_t>(i)]->drive = [this, i](khy::Locomotion::Input& in, float dt) { drive(i, in, dt); };
    }
    // Everyone is a starter body here (RemoteBody), with its own character in the physics: the
    // engine's capsule stand-ins would be a second one in the same place.
    m_net->standIns = false;
    m_net->playerCharacter = kCharacter;
    m_logErrors = khy::dev::flag("KHY_OPTION_NETLOG");
    // The host put you back (a move it refused: through a wall, a flight): you are where it says.
    m_net->onCorrection = [this](const glm::vec3& at) {
        m_player->teleport(at);
        m_local[0].last = at;
        khy::log::get(name())->info("online: the host put you back at {:.1f}, {:.1f}, {:.1f}", at.x, at.y, at.z);
    };
    m_net->onLocalCorrection = [this](int slot, const glm::vec3& at) {
        if (slot == 1 && m_partner && m_partner->started()) {
            m_partner->teleport(at);
            m_local[1].last = at;
        }
    };
    m_net->onPlayer = [this](uint8_t id, bool joined) {
        khy::log::get(name())->info("online: player {} {}", id, joined ? "joined" : "left");
    };
    setupMenus();
    registerLua();
}

void OnlineModule::setupMenus() {
    auto* shell = m_app->getModule<khy::GameShellModule>();
    if (!shell) return;
    // Play: alone, or hosting (friends then see "Join <name>" on their title menu, on the LAN or
    // the same VPN). The title's own "Join <name>" rows join a friend.
#if KHY_NET_UDP // a browser can't host: Play starts the dungeon at once
    shell->addMode({ "solo", "Play", "The dungeon by yourself (a controller pressing A brings a second player in)" });
    shell->addMode({ "host", "Host online", "Friends on the same network join from their title menu (up to 4 players)" });
#endif
    shell->onPlay = [this](const std::string& mode) {
        if (mode != "host" || m_net->role() != khy::NetModule::Role::Offline) return;
        std::string error;
        if (!m_net->host(0, &error)) khy::log::get(name())->warn("online: can't host: {}", error);
        else khy::log::get(name())->info("online: hosting; friends join from their title menu or with KHY_NET=join:<this PC>");
    };
#if KHY_NET_UDP
    shell->addPauseItem("Host online", [this] {
        std::string error;
        if (!m_net->host(0, &error)) khy::log::get(name())->warn("online: can't host: {}", error);
    }, [this] { return m_net->role() == khy::NetModule::Role::Offline; });
#endif
    shell->addPauseItem("Leave the online game", [this] { m_net->leave(); },
                        [this] { return m_net->role() != khy::NetModule::Role::Offline; });
}

void OnlineModule::update(const khy::UpdateContext& ctx) {
    if (m_reloadPending) {
        // The host's world differs from the one built here: build it (the scripts read the
        // host's options through online.option now).
        m_reloadPending = false;
        if (m_scripts) {
            khy::log::get(name())->info("online: building the host's dungeon");
            m_scripts->reloadAll();
        }
    }
    const bool online = m_net->connected() || m_net->role() == khy::NetModule::Role::Host;
    if (!online && m_wasOnline) {
        // Back to playing alone: the others go, and the next host's world is adopted afresh.
        for (auto& [id, r] : m_remotes)
            if (r.body >= 0) m_bodies[static_cast<size_t>(r.body)]->park();
        m_remotes.clear();
        m_bodyOwner.fill(0);
        m_local[1].added = false;
        m_bots.clear();
        m_adopted = false;
        m_placed = false;
        m_scriptPlaced = false;
        m_placeWait = 0.0f;
        for (Local& l : m_local) l.checkClear = true;
        khy::log::get(name())->info("online: offline again");
    }
    m_wasOnline = online;
    if (!online) return;
    keepClear(ctx.dt);
    sendLocal(ctx.dt);
    receiveRemotes();
    if (m_logErrors) logErrors(ctx.dt);
}

void OnlineModule::sendLocal(float dt) {
    auto stateOf = [dt](const starter::PlayerModule& p, Local& l) {
        khy::net::NetPlayerState st;
        st.position = p.position();
        bool jumped = false;
        if (l.hasLast && dt > 1e-4f) st.velocity = (st.position - l.last) / dt;
        if (l.hasLast && glm::length(st.position - l.last) > 3.0f) jumped = true; // a teleport (a reset, the script's start), not a run
        if (jumped || glm::length(st.velocity) > 30.0f) st.velocity = glm::vec3(0.0f);
        if (jumped) l.checkClear = true; // landed somewhere new: off anyone standing there (keepClear)
        l.last = st.position;
        l.hasLast = true;
        st.yaw = yawOf(p.facing());
        if (st.yaw < 0.0f) st.yaw += 360.0f;
        st.speed = std::clamp(glm::length(glm::vec2(st.velocity.x, st.velocity.z)), 0.0f, 20.0f);
        if (const khy::Locomotion* loco = p.locomotion()) st.state = static_cast<uint8_t>(loco->state());
        st.flags = static_cast<uint8_t>(std::clamp(p.posture(), 0, 2)); // bits 0-1: the posture
        // The host's movement checks let a jump through the level through only when it says so
        // (NetServer: kPlayerTeleported, at most one every 2 s); else it would send you back.
        if (jumped) st.flags |= khy::net::kPlayerTeleported;
        st.extra = { l.held, l.flags };
        return st;
    };
    // A joiner not placed yet (keepClear) sends nothing: the host would make its body where it
    // stands now, perhaps inside someone.
    if (m_net->role() == khy::NetModule::Role::Client && !m_placed) return;
    m_net->setLocalPlayer(0, stateOf(*m_player, m_local[0]));
    const bool partnerIn = m_partner && m_partner->started();
    if (partnerIn) {
        if (!m_local[1].added) {
            m_net->addLocalPlayer(1, m_net->playerName + " 2", kCharacter);
            m_local[1].added = true;
        }
        m_net->setLocalPlayer(1, stateOf(*m_partner, m_local[1]));
    } else if (m_local[1].added) {
        m_net->removeLocalPlayer(1);
        m_local[1].added = false;
    }
}

OnlineModule::Remote* OnlineModule::remoteOf(uint8_t id) {
    auto it = m_remotes.find(id);
    return it == m_remotes.end() ? nullptr : &it->second;
}

void OnlineModule::receiveRemotes() {
    const std::vector<khy::net::RemotePlayer>& players = m_net->remotePlayers();
    // Gone: their body leaves the world.
    for (auto it = m_remotes.begin(); it != m_remotes.end();) {
        const uint8_t id = it->first;
        const bool still = std::any_of(players.begin(), players.end(), [id](const khy::net::RemotePlayer& p) { return p.id == id && p.hasState; });
        if (still) {
            ++it;
            continue;
        }
        if (it->second.body >= 0) {
            m_bodies[static_cast<size_t>(it->second.body)]->park();
            m_bodyOwner[static_cast<size_t>(it->second.body)] = 0;
        }
        khy::log::get(name())->info("online: {} left", it->second.name);
        it = m_remotes.erase(it);
    }
    for (const khy::net::RemotePlayer& p : players) {
        if (!p.hasState) continue;
        Remote& r = m_remotes[p.id];
        r.id = p.id;
        r.name = p.name;
        r.character = p.character;
        r.state = p.state;
        r.held = p.state.extra.size() > 0 ? p.state.extra[0] : 0;
        r.flags = p.state.extra.size() > 1 ? p.state.extra[1] : 0;
        r.health = p.state.extra.size() > 2 ? p.state.extra[2] : 0;
        if (p.character != kCharacter || r.body >= 0) continue; // a bot (the script draws it), or placed
        for (int i = 0; i < kBodies; ++i) {
            if (m_bodyOwner[static_cast<size_t>(i)] != 0 || !m_bodies[static_cast<size_t>(i)]) continue;
            m_bodyOwner[static_cast<size_t>(i)] = p.id + 1;
            r.body = i;
            m_bodies[static_cast<size_t>(i)]->start(p.state.position + glm::vec3(0.0f, 0.05f, 0.0f), p.state.yaw);
            khy::log::get(name())->info("online: {} is in the dungeon with you (body {})", p.name, i + 1);
            break;
        }
        if (r.body < 0 && r.fresh) khy::log::get(name())->warn("online: no body left for {} (at most {} others)", p.name, kBodies);
        r.fresh = false;
    }
}

// A friend's body goes where the network says, at their speed: walk, run or sprint like they do,
// jump when they jumped, face where they face standing still. Too far off: there at once.
void OnlineModule::drive(int body, khy::Locomotion::Input& in, float /*dt*/) {
    const int owner = m_bodyOwner[static_cast<size_t>(body)];
    Remote* r = owner ? remoteOf(static_cast<uint8_t>(owner - 1)) : nullptr;
    RemoteBody* b = m_bodies[static_cast<size_t>(body)];
    if (!r || !b || !b->locomotion()) return;
    khy::Locomotion& loco = *b->locomotion();
    const khy::net::NetPlayerState& st = r->state;
    const glm::vec3 feet = b->position();
    const glm::vec3 err = st.position - feet;
    // Task 181b: never into someone (they'd stand in each other): then it walks there instead,
    // and bumps (the bodies are solid to each other).
    if ((glm::length(err) > kSnap || (st.flags & khy::net::kPlayerTeleported)) && clearOfOthers(st.position, b)) {
        loco.teleport(st.position + glm::vec3(0.0f, 0.05f, 0.0f));
        return;
    }
    // Their velocity, plus closing what's left of the gap in about a quarter second.
    glm::vec3 want = glm::vec3(st.velocity.x, 0.0f, st.velocity.z) + glm::vec3(err.x, 0.0f, err.z) * 4.0f;
    const float speed = glm::length(want);
    const khy::Locomotion::Settings& s = loco.settings();
    if (speed < 0.12f) {
        // Standing: turn to where they face (a slow step turns the body, like a tour's face step).
        const glm::vec3 f = facingOf(st.yaw);
        if (glm::dot(f, b->facing()) < 0.97f) loco.setFacing(f);
    } else {
        const glm::vec3 dir = want / speed;
        if (speed <= s.walkSpeed * 1.1f) {
            in.slow = true;
            in.move = dir * std::min(1.0f, speed / s.walkSpeed);
        } else if (speed <= s.runSpeed * 1.05f) {
            in.move = dir * std::min(1.0f, speed / s.runSpeed);
        } else {
            in.fast = true;
            in.move = dir * std::min(1.0f, speed / s.sprintSpeed);
        }
    }
    // Up in the air going up while this body is on the ground: they jumped (or vaulted, climbed:
    // Locomotion turns "go up" into what fits here, as it did there).
    const auto there = static_cast<khy::Locomotion::State>(std::min<uint8_t>(st.state, 6));
    if (there != khy::Locomotion::State::Ground && loco.state() == khy::Locomotion::State::Ground && (st.velocity.y > 1.0f || err.y > 0.35f))
        in.goUp = true;
    b->setCrouch((st.flags & 3u) == 1u);
}

std::vector<glm::vec3> OnlineModule::othersThan(const void* self) const {
    std::vector<glm::vec3> out;
    if (self != m_player && m_player && m_player->started()) out.push_back(m_player->position());
    if (self != m_partner && m_partner && m_partner->started()) out.push_back(m_partner->position());
    for (const RemoteBody* b : m_bodies)
        if (b && b != self && b->started() && !b->parked()) out.push_back(b->position());
    // Where the network has every other player and the host's bots (a body not made yet, or
    // behind its owner by a few frames).
    const RemoteBody* selfBody = nullptr;
    for (const RemoteBody* b : m_bodies)
        if (b == self) selfBody = b;
    for (const khy::net::RemotePlayer& p : m_net->remotePlayers()) {
        if (!p.hasState) continue;
        if (selfBody) { // a friend's body: not its own owner's state
            auto it = m_remotes.find(p.id);
            if (it != m_remotes.end() && it->second.body >= 0 && m_bodies[static_cast<size_t>(it->second.body)] == selfBody) continue;
        }
        out.push_back(p.state.position);
    }
    return out;
}

bool OnlineModule::clearOfOthers(const glm::vec3& at, const void* self) const {
    for (const glm::vec3& o : othersThan(self)) {
        if (std::abs(o.y - at.y) > 1.6f) continue; // a floor above or below
        if (glm::length(glm::vec2(o.x - at.x, o.z - at.z)) < kApart) return false;
    }
    return true;
}

std::optional<glm::vec3> OnlineModule::freeSpotNear(const glm::vec3& at, const glm::vec3& facing, const void* self) const {
    auto* rigid = m_app->getModule<khy::RigidBodyModule>();
    if (!rigid) return std::nullopt;
    const khy::RigidWorld& world = rigid->world();
    glm::vec3 f(facing.x, 0.0f, facing.z);
    f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 r(-f.z, 0.0f, f.x);
    // Beside them first (left, right), then behind, in front, the diagonals; near, then further.
    const std::array<glm::vec3, 8> dirs = { -r, r, -f, f, glm::normalize(-f - r), glm::normalize(-f + r), glm::normalize(f - r), glm::normalize(f + r) };
    for (const float dist : { 1.1f, 1.9f, 2.8f }) {
        for (const glm::vec3& d : dirs) {
            // Not through a wall (with room for the body's own radius beyond the spot).
            if (world.raycast(at + glm::vec3(0.0f, 0.9f, 0.0f), d, dist + 0.4f).hit) continue;
            if (world.raycast(at + glm::vec3(0.0f, 0.3f, 0.0f), d, dist + 0.4f).hit) continue;
            // A floor under it, not much higher or lower than here.
            const glm::vec3 above = at + d * dist + glm::vec3(0.0f, 1.0f, 0.0f);
            const khy::RigidWorld::RayHit floor = world.raycast(above, glm::vec3(0.0f, -1.0f, 0.0f), 2.0f);
            if (!floor.hit || floor.normal.y < 0.7f) continue;
            const glm::vec3 spot(above.x, floor.point.y + 0.05f, above.z);
            if (clearOfOthers(spot, self)) return spot;
        }
    }
    return std::nullopt;
}

// Task 181b: a body that lands (joins, is teleported) where someone already stands steps aside
// first; the bodies are solid to each other as well, so nothing ever stands in anything.
void OnlineModule::keepClear(float dt) {
    auto settle = [this](starter::PlayerModule& p, Local& l, int slot) {
        if (!l.checkClear || !p.started()) return;
        l.checkClear = false;
        const glm::vec3 at = p.position();
        if (clearOfOthers(at, &p)) return;
        if (const auto spot = freeSpotNear(at, p.facing(), &p)) {
            p.teleport(*spot);
            l.last = *spot; // a step aside, not a run
            khy::log::get(name())->info("online: player {} stepped aside to {:.1f}, {:.1f} (someone stood there)", slot + 1, spot->x, spot->z);
        } else {
            khy::log::get(name())->warn("online: player {} stands where someone is and finds no free spot near: the bodies push apart", slot + 1);
        }
    };
    if (m_net->role() == khy::NetModule::Role::Client && !m_placed) {
        if (m_net->localPlayerId(0) == 0) return;
        // Not seen by the others yet, but they are seen here: the host and the friends already in
        // stand at the start, where this screen's player stands too. Off them before their bodies
        // are made here (receiveRemotes runs after this, from the same states).
        if (m_player->started() && !clearOfOthers(m_player->position(), m_player)) {
            m_local[0].checkClear = true;
            settle(*m_player, m_local[0], 0);
        }
        m_placeWait += dt;
        // The script says when it stands in the host's world (online.stepAside: the dungeon, once
        // the host's world came and it built the host's layout); a script that never says so, after
        // 10 s. Sent before, the host saw it where its own level's start was: in the wfc run that
        // was 12 m off, inside the host's rock, and the host's movement checks sent it back and forth.
        if (!m_scriptPlaced && m_placeWait < 10.0f) return;
        if (!m_scriptPlaced) khy::log::get(name())->info("online: the script didn't say where you stand in the host's world (online.stepAside) in 10 s: the host sees you where you are");
        m_placed = true;
        for (Local& l : m_local) l.checkClear = true;
    }
    settle(*m_player, m_local[0], 0);
    if (m_partner) settle(*m_partner, m_local[1], 1);
}

void OnlineModule::logErrors(float dt) {
    // Task 181b: the two bodies drawn closest together on this screen, every frame; logged with the
    // rest once a second (under 0.6 m their capsules would be inside each other).
    {
        std::vector<glm::vec3> drawn;
        if (m_player && m_player->started()) drawn.push_back(m_player->position());
        if (m_partner && m_partner->started()) drawn.push_back(m_partner->position());
        for (const RemoteBody* b : m_bodies)
            if (b && b->started() && !b->parked()) drawn.push_back(b->position());
        for (size_t i = 0; i < drawn.size(); ++i)
            for (size_t j = i + 1; j < drawn.size(); ++j) {
                if (std::abs(drawn[i].y - drawn[j].y) > 1.6f) continue;
                m_closest = std::min(m_closest, glm::length(glm::vec2(drawn[i].x - drawn[j].x, drawn[i].z - drawn[j].z)));
            }
    }
    m_logTimer += dt;
    if (m_logTimer < 1.0f) return;
    m_logTimer = 0.0f;
    if (m_closest < 1e8f)
        khy::log::get(name())->info("online: the closest two bodies came {:.2f} m apart this second{}", m_closest, m_closest < 0.6f ? " (INSIDE each other)" : "");
    m_closest = 1e9f;
    for (const auto& [id, r] : m_remotes) {
        if (r.body < 0) continue;
        const glm::vec3 d = r.state.position - m_bodies[static_cast<size_t>(r.body)]->position();
        const khy::Locomotion* loco = m_bodies[static_cast<size_t>(r.body)]->locomotion();
        khy::log::get(name())->info("online: {}'s body {:.2f} m from where the network has them ({:+.2f}, {:+.2f}, {:+.2f}; {:.1f} m/s, state {} here {})", r.name,
                                    glm::length(d), d.x, d.y, d.z, r.state.speed, r.state.state, loco ? static_cast<int>(loco->state()) : -1);
    }
}

void OnlineModule::registerLua() {
    if (!m_scripts) return;
    khy::ScriptVM& vm = m_scripts->vm();
    // online.state() -> "offline" | "host" | "client", connected
    vm.registerFunction("online", "state", [this](lua_State* L) {
        const khy::NetModule::Role role = m_net->role();
        lua_pushstring(L, role == khy::NetModule::Role::Host ? "host" : role == khy::NetModule::Role::Client ? "client" : "offline");
        lua_pushboolean(L, m_net->connected() || role == khy::NetModule::Role::Host);
        return 2;
    });
    vm.registerFunction("online", "playerId", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_optinteger(L, 1, 0));
        lua_pushinteger(L, (slot >= 0 && slot < khy::NetModule::kMaxLocalPlayers) ? m_net->localPlayerId(slot) : 0);
        return 1;
    });
    // online.setHeld(kind, flags [, slot])
    vm.registerFunction("online", "setHeld", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_optinteger(L, 3, 0));
        if (slot < 0 || slot > 1) return luaL_error(L, "online.setHeld: slot 0 (player 1) or 1 (player 2)");
        m_local[static_cast<size_t>(slot)].held = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_checkinteger(L, 1), 0, 255));
        m_local[static_cast<size_t>(slot)].flags = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, 2, 0), 0, 255));
        return 0;
    });
    // online.remotes() -> every other player (and the host's bots), with where this screen draws them.
    vm.registerFunction("online", "remotes", [this](lua_State* L) {
        lua_createtable(L, static_cast<int>(m_remotes.size()), 0);
        int i = 0;
        for (const auto& [id, r] : m_remotes) {
            lua_createtable(L, 0, 12);
            lua_pushinteger(L, id);
            lua_setfield(L, -2, "id");
            lua_pushstring(L, r.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, r.character.c_str());
            lua_setfield(L, -2, "character");
            const RemoteBody* b = r.body >= 0 ? m_bodies[static_cast<size_t>(r.body)] : nullptr;
            khy::ScriptVM::pushVec3(L, b ? b->position() : r.state.position);
            lua_setfield(L, -2, "pos");
            khy::ScriptVM::pushVec3(L, b ? b->facing() : facingOf(r.state.yaw));
            lua_setfield(L, -2, "facing");
            khy::ScriptVM::pushVec3(L, r.state.position); // where the network has them (a bot: where to draw it)
            lua_setfield(L, -2, "netPos");
            lua_pushnumber(L, double(r.state.yaw));
            lua_setfield(L, -2, "yaw");
            lua_pushnumber(L, double(r.state.speed));
            lua_setfield(L, -2, "speed");
            lua_pushinteger(L, r.state.state);
            lua_setfield(L, -2, "state");
            lua_pushinteger(L, r.held);
            lua_setfield(L, -2, "held");
            lua_pushinteger(L, r.flags);
            lua_setfield(L, -2, "flags");
            lua_pushinteger(L, r.health);
            lua_setfield(L, -2, "health");
            if (b) {
                if (const auto top = b->heldTop()) {
                    khy::ScriptVM::pushVec3(L, *top);
                    lua_setfield(L, -2, "top");
                }
                if (const auto head = b->heldHead()) {
                    khy::ScriptVM::pushVec3(L, *head);
                    lua_setfield(L, -2, "head");
                }
                if (const auto inst = b->bodyInstance()) {
                    lua_pushinteger(L, static_cast<lua_Integer>(inst));
                    lua_setfield(L, -2, "body");
                }
            }
            lua_rawseti(L, -2, ++i);
        }
        return 1;
    });
    auto bodyOf = [this](lua_State* L, const char* what) -> RemoteBody* {
        const lua_Integer id = luaL_checkinteger(L, 1);
        Remote* r = (id >= 0 && id <= 255) ? remoteOf(static_cast<uint8_t>(id)) : nullptr;
        (void)what;
        return (r && r->body >= 0) ? m_bodies[static_cast<size_t>(r->body)] : nullptr;
    };
    // online.hold(id, model [, {grip, radius}]) / online.hold(id, nil) -> true when the body took it
    vm.registerFunction("online", "hold", [this, bodyOf](lua_State* L) {
        RemoteBody* b = bodyOf(L, "online.hold");
        Remote* r = remoteOf(static_cast<uint8_t>(luaL_checkinteger(L, 1)));
        if (!b || !r) {
            lua_pushboolean(L, 0);
            return 1;
        }
        const auto model = lua_isnoneornil(L, 2) ? khy::ModelModule::ModelId(0) : static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 2));
        if (model == r->holding) {
            lua_pushboolean(L, 1);
            return 1;
        }
        float grip = 0.25f, radius = 0.02f;
        if (lua_istable(L, 3)) {
            grip = khy::ScriptVM::fieldNumber(L, 3, "grip", grip);
            radius = khy::ScriptVM::fieldNumber(L, 3, "radius", radius);
        }
        const bool ok = b->hold(model, grip, radius);
        if (ok) r->holding = model;
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    });
    // online.strike(id, clips [, {rate, mirror, hitAt}]) -> true when a clip played on its arms
    vm.registerFunction("online", "strike", [bodyOf](lua_State* L) {
        RemoteBody* b = bodyOf(L, "online.strike");
        std::vector<std::string> names;
        if (lua_istable(L, 2)) {
            const lua_Integer n = luaL_len(L, 2);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 2, i);
                if (const char* c = lua_tostring(L, -1)) names.emplace_back(c);
                lua_pop(L, 1);
            }
        } else if (const char* c = lua_tostring(L, 2)) {
            names.emplace_back(c);
        }
        float rate = 1.0f, hitAt = 0.0f;
        bool mirror = false;
        if (lua_istable(L, 3)) {
            rate = khy::ScriptVM::fieldNumber(L, 3, "rate", rate);
            mirror = khy::ScriptVM::fieldBool(L, 3, "mirror", false);
            hitAt = khy::ScriptVM::fieldNumber(L, 3, "hitAt", 0.0f);
        }
        if (!std::isfinite(rate) || rate <= 0.0f || !std::isfinite(hitAt) || hitAt < 0.0f) return luaL_error(L, "online.strike: a rate above 0 and hitAt of 0 or more");
        lua_pushboolean(L, b && b->strike(names, rate, mirror, hitAt) ? 1 : 0);
        return 1;
    });
    vm.registerFunction("online", "endStrike", [bodyOf](lua_State* L) {
        if (RemoteBody* b = bodyOf(L, "online.endStrike")) b->endStrike();
        return 0;
    });
    // online.option(name) -> has, value: the host's world option, once this screen joined one.
    vm.registerFunction("online", "option", [this](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        if (!m_adopted || m_net->role() != khy::NetModule::Role::Client) {
            lua_pushboolean(L, 0);
            return 1;
        }
        lua_pushboolean(L, 1);
        auto it = m_hostWorld.find(key);
        if (it == m_hostWorld.end() || it->second.empty()) lua_pushnil(L);
        else lua_pushstring(L, it->second.c_str());
        return 2;
    });
    // online.stepAside([slot]): this screen's player 1 (slot 0) or 2 (slot 1) was just put somewhere
    // (the start of the host's dungeon): if someone stands there, a free spot beside it (keepClear).
    vm.registerFunction("online", "stepAside", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_optinteger(L, 1, 0));
        if (slot < 0 || slot > 1) return luaL_error(L, "online.stepAside: slot 0 (player 1) or 1 (player 2)");
        m_local[static_cast<size_t>(slot)].checkClear = true;
        m_scriptPlaced = true; // a joiner: in the host's world now, at its spot: the host may see it
        return 0;
    });
    // online.onHeld(fn): fn(id, top, head, raise) right after a friend's body placed what it holds.
    vm.registerFunction("online", "onHeld", [this](lua_State* L) {
        if (m_onHeldRef) m_scripts->vm().unref(m_onHeldRef);
        m_onHeldRef = 0;
        for (RemoteBody* b : m_bodies)
            if (b) b->onHeldCpp = nullptr;
        if (lua_isnoneornil(L, 1)) return 0;
        luaL_checktype(L, 1, LUA_TFUNCTION);
        m_onHeldRef = m_scripts->vm().ref(L, 1);
        m_onHeldSource = m_scripts->vm().currentSource();
        for (int i = 0; i < kBodies; ++i) {
            RemoteBody* b = m_bodies[static_cast<size_t>(i)];
            if (!b) continue;
            b->onHeldCpp = [this, i](const glm::vec3& top, const glm::vec3& head, float raise) {
                const int owner = m_bodyOwner[static_cast<size_t>(i)];
                if (!owner || !m_onHeldRef || !m_scripts) return;
                m_scripts->vm().callRef(m_onHeldRef, m_onHeldSource, [&](lua_State* S) {
                    lua_pushinteger(S, owner - 1);
                    khy::ScriptVM::pushVec3(S, top);
                    khy::ScriptVM::pushVec3(S, head);
                    lua_pushnumber(S, static_cast<lua_Number>(raise));
                    return 4;
                });
            };
        }
        return 0;
    });
    // online.setWorld(options): host, the options this dungeon was built with.
    vm.registerFunction("online", "setWorld", [this](lua_State* L) {
        m_world = optionsOf(L, 1);
        return 0;
    });
    // online.adopt(options) -> true when the scripts load again to build the host's world.
    vm.registerFunction("online", "adopt", [this](lua_State* L) {
        if (m_net->role() != khy::NetModule::Role::Client) {
            lua_pushboolean(L, 0);
            return 1;
        }
        std::map<std::string, std::string> host = optionsOf(L, 1);
        // force: the scripts load again on the first adopt even when the options match (a script
        // that runs differently as a joiner, the sparring partner: the host's, not one of its own).
        const bool force = lua_toboolean(L, 2) != 0 && !m_adopted;
        // What this screen built from: its own options until now, the host's after the first adopt.
        const std::map<std::string, std::string> built = m_adopted ? m_hostWorld : m_world;
        auto same = [](const std::map<std::string, std::string>& a, const std::map<std::string, std::string>& b) {
            auto value = [](const std::map<std::string, std::string>& m, const std::string& k) {
                auto it = m.find(k);
                return it == m.end() ? std::string() : it->second;
            };
            for (const auto& [k, v] : a) if (value(b, k) != v) return false;
            for (const auto& [k, v] : b) if (value(a, k) != v) return false;
            return true;
        };
        const bool differs = !same(host, built) || force;
        m_hostWorld = std::move(host);
        m_adopted = true;
        if (differs) m_reloadPending = true;
        lua_pushboolean(L, differs ? 1 : 0);
        return 1;
    });
    // online.replicateCrates(ids): the level's breakable boxes break along the host's cuts.
    vm.registerFunction("online", "replicateCrates", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        khy::ScriptBreakables* rigid = m_scripts->rigidBreakables();
        m_net->clearBreakables();
        int n = 0;
        for (lua_Integer i = 1, len = static_cast<lua_Integer>(lua_rawlen(L, 1)); i <= len; ++i) {
            lua_rawgeti(L, 1, i);
            const auto id = static_cast<uint32_t>(luaL_checkinteger(L, -1));
            lua_pop(L, 1);
            if (rigid) m_net->replicateBreakable(id, rigid->rigid());
            else m_net->replicateBreakable(id); // FEMFX breakables
            ++n;
        }
        lua_pushinteger(L, n);
        return 1;
    });
    // online.bot(slot, {pos, facing, state, flags, speed} | nil): host, one of its own characters
    // as a network player (others draw it from online.remotes, character "dungeon.bot").
    vm.registerFunction("online", "bot", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_checkinteger(L, 1));
        if (slot < kFirstBotSlot || slot >= khy::NetModule::kMaxLocalPlayers) return luaL_error(L, "online.bot: slot %d to %d", kFirstBotSlot, khy::NetModule::kMaxLocalPlayers - 1);
        const bool hosting = m_net->role() == khy::NetModule::Role::Host;
        if (lua_isnoneornil(L, 2) || !hosting) {
            if (m_bots[slot]) m_net->removeLocalPlayer(slot);
            m_bots[slot] = false;
            return 0;
        }
        luaL_checktype(L, 2, LUA_TTABLE);
        if (!m_bots[slot]) {
            std::string who = "bot";
            lua_getfield(L, 2, "name");
            if (const char* n = lua_tostring(L, -1)) who = n;
            lua_pop(L, 1);
            m_net->addLocalPlayer(slot, who, "dungeon.bot");
            m_bots[slot] = true;
        }
        khy::net::NetPlayerState st;
        lua_getfield(L, 2, "pos");
        st.position = khy::ScriptVM::toVec3(L, -1, glm::vec3(0.0f));
        lua_pop(L, 1);
        lua_getfield(L, 2, "facing");
        const glm::vec3 f = khy::ScriptVM::toVec3(L, -1, glm::vec3(0.0f, 0.0f, -1.0f));
        lua_pop(L, 1);
        st.yaw = yawOf(f);
        if (st.yaw < 0.0f) st.yaw += 360.0f;
        st.state = static_cast<uint8_t>(std::clamp(khy::ScriptVM::fieldNumber(L, 2, "state", 0.0f), 0.0f, 15.0f));
        st.speed = std::clamp(khy::ScriptVM::fieldNumber(L, 2, "speed", 0.0f), 0.0f, 20.0f);
        const auto flags = static_cast<uint8_t>(std::clamp(khy::ScriptVM::fieldNumber(L, 2, "flags", 0.0f), 0.0f, 255.0f));
        const auto health = static_cast<uint8_t>(std::clamp(khy::ScriptVM::fieldNumber(L, 2, "health", 0.0f), 0.0f, 255.0f));
        st.extra = { 0, flags, health };
        m_net->setLocalPlayer(slot, st);
        return 0;
    });
}

void OnlineModule::shutdown() {
    for (RemoteBody* b : m_bodies)
        if (b) {
            b->drive = nullptr;
            b->onHeldCpp = nullptr;
        }
}

} // namespace dungeon
