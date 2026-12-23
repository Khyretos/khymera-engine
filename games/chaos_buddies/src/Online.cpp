// Chaos Buddies online (Online.h).
#include "Online.h"

#include "PlayerBody.h"

#include "Versus.h"
#include "TeamColor.h"
#include "khy/modules/TeamsModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <typeindex>

namespace chaos {

namespace {

constexpr const char* kCharacter = "chaos"; // a player's body (a RemoteBody here)
constexpr float kSnap = 2.5f;               // further off than this: jump there
constexpr float kAwayBelow = -1.5f;         // a friend under every floor here (fields stand on y 0): away, the copy waits
constexpr float kApart = 0.8f;              // two bodies' feet at least this far apart

// The yaw a NetPlayerState carries (degrees, 0 = -Z, Locomotion::facingYaw's convention).
glm::vec3 facingOf(float yawDeg) {
    const float r = glm::radians(yawDeg);
    return glm::vec3(std::sin(r), 0.0f, -std::cos(r));
}
float yawOf(const glm::vec3& f) {
    const float y = glm::degrees(std::atan2(f.x, -f.z));
    return y < 0.0f ? y + 360.0f : y;
}

} // namespace

std::vector<khy::ModuleDependency> OnlineModule::dependencies() const {
    return { { std::type_index(typeid(khy::NetModule)), true, "hosting and joining, the players' states" },
             { std::type_index(typeid(starter::PlayerModule)), true, "you" },
             { std::type_index(typeid(BlueModule)), false, "player 2 on your screen goes online too" },
             { std::type_index(typeid(RemoteBodySlot<0>)), true, "a friend's body" },
             { std::type_index(typeid(RemoteBodySlot<1>)), true, "a friend's body" },
             { std::type_index(typeid(RemoteBodySlot<2>)), true, "a friend's body" },
             { std::type_index(typeid(khy::GameShellModule)), false, "Host online on the title menu" },
             { std::type_index(typeid(khy::RigidBodyModule)), false, "a free spot to spawn on, clear of the others" },
             { std::type_index(typeid(khy::ScriptModule)), false, "the cbnet.* Lua bindings" } };
}

void OnlineModule::init(khy::Application& app) {
    m_app = &app;
    m_net = app.getModule<khy::NetModule>();
    m_scripts = app.getModule<khy::ScriptModule>();
    m_player = app.getModule<starter::PlayerModule>();
    m_p2 = app.getModule<BlueModule>();
    m_bodies = { app.getModule<RemoteBodySlot<0>>(), app.getModule<RemoteBodySlot<1>>(), app.getModule<RemoteBodySlot<2>>() };
    for (int i = 0; i < kBodies; ++i)
        if (RemoteBody* b = m_bodies[static_cast<size_t>(i)]) b->drive = [this, i](khy::Locomotion::Input& in, float) { drive(i, in); };
    // Every friend is a CB body here (RemoteBody): the engine's capsule stand-ins would be a second one.
    m_net->standIns = false;
    m_net->playerCharacter = kCharacter;
    m_logErrors = khy::dev::flag("KHY_OPTION_NETLOG");
    // The host put you back (a move it refused): you are where it says.
    m_net->onCorrection = [this](const glm::vec3& at) {
        m_player->teleport(at);
        m_local[0].last = at;
        khy::log::get(name())->info("online: the host put you back at {:.1f}, {:.1f}, {:.1f}", at.x, at.y, at.z);
    };
    m_net->onLocalCorrection = [this](int slot, const glm::vec3& at) {
        if (slot == 1 && m_p2 && m_p2->started()) {
            m_p2->teleport(at);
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
    // (G865, phone a96545f02: the pad-join words showed with no pad and ran off the screen; the lobby's own join line
    // says it, only while a pad is connected: Versus::showTitleLine)
    shell->addMode({ "solo", "Quick game", "Against the rival: pick your colours in the lobby" });
    shell->addMode({ "host", "Host online", "Friends on the same network join from their title menu and play blue" });
    auto host = [this] {
        std::string error;
        if (!m_net->host(0, &error)) khy::log::get(name())->warn("online: can't host: {}", error);
        else khy::log::get(name())->info("online: hosting; friends join from their title menu or with KHY_NET=join:<this PC>");
    };
    shell->onPlay = [this, host](const std::string& mode) {
        if (mode == "host" && m_net->role() == khy::NetModule::Role::Offline) host();
        if (auto* versus = m_app->getModule<VersusModule>()) versus->openLobby(); // G153: the lobby before the match
    };
    shell->addPauseItem("Host online", host, [this] { return m_net->role() == khy::NetModule::Role::Offline; });
    // Friends at other homes (Kees 13 Dec, the friends demo: join codes through a relay, net_relay.txt): the lobby's
    // "Join a friend" row takes the code the host's lobby shows; once it connects the match starts as Start would
    if (auto* lobby = m_app->getModule<khy::LobbyModule>()) {
        lobby->lobby().addTextOption("net.address", "Join a friend", "type the code your friend's game shows", [this, lobby](const std::string& typed) {
            if (typed.empty() || m_net->role() != khy::NetModule::Role::Offline) return;
            lobby->save();
            std::string error;
            if (!m_net->joinTyped(typed, khy::NetModule::kDefaultPort, &error)) {
                lobby->lobby().toast("Can't join: " + error, 5.0f);
                return;
            }
            khy::log::get(name())->info("online: joining with the code typed in the lobby");
            if (auto* versus = m_app->getModule<VersusModule>(); versus && lobby->isOpen()) versus->startFromLobby();
        });
    }
    shell->addPauseItem("Leave the online game", [this] { m_net->leave(); },
                        [this] { return m_net->role() != khy::NetModule::Role::Offline; });
}

void OnlineModule::goneOffline() {
    for (auto& [id, r] : m_remotes)
        if (r.body >= 0) {
            m_bodies[static_cast<size_t>(r.body)]->getOff(); // (out of a vehicle first: a parked body never sits on)
            m_bodies[static_cast<size_t>(r.body)]->park();
        }
    m_remotes.clear();
    m_bodyOwner.fill(0);
    m_local[1].added = false;
    m_placed = false;
    m_scriptPlaced = false;
    m_placeWait = 0.0f;
    for (Local& l : m_local) l.checkClear = true;
    khy::log::get(name())->info("online: offline again");
}

void OnlineModule::update(const khy::UpdateContext& ctx) {
    const bool online = m_net->connected() || m_net->role() == khy::NetModule::Role::Host;
    if (!online && m_wasOnline) goneOffline();
    m_wasOnline = online;
    tintTeams(online);
    showJoinCode();
    if (!online) return;
    keepClear(ctx.dt);
    sendLocal(ctx.dt);
    receiveRemotes();
    if (m_logErrors) logErrors(ctx.dt);
}

// The host's join code (a relay in net_relay.txt or KHY_NET_RELAY) under the lobby's title and as a toast once it comes,
// without the relay's address (every copy of the game asks the same relay); the usual line again when hosting ends.
void OnlineModule::showJoinCode() {
    const bool hosting = m_net->role() == khy::NetModule::Role::Host;
    std::string code = hosting ? m_net->joinCode() : std::string();
    if (const size_t at = code.find('@'); at != std::string::npos) code.resize(at);
    if (code == m_shownCode) return;
    m_shownCode = code;
    auto* lobby = m_app->getModule<khy::LobbyModule>();
    if (!lobby) return;
    auto* versus = m_app->getModule<VersusModule>(); // (the title's line is Versus's: the pad line only with a pad, G842)
    if (code.empty()) {
        if (versus) versus->setHostLine({});
        return;
    }
    if (versus) versus->setHostLine("Friends join with code " + code + ": in their lobby, Join a friend.");
    lobby->lobby().toast("Your join code: " + code, 10.0f);
    khy::log::get(name())->info("online: hosting with join code {}", code);
}

// Team colours (DECISIONS D15, TeamColor.h, as Versus.cpp paints them): the host plays red, every joiner blue (scripts/online.lua).
// A joiner's own body turns blue (Versus tinted it red at the start) and back to red offline; each friend's body gets its
// team's colour once it is made here (soucouyant 2026-11-28: the joiner was red on its own screen).
// The team's colours from the lobby (Versus.cpp teamColours, Kees 2026-12-05), else plain red / blue.
// (Each machine uses its own lobby's picks for now: the host's are not sent to joiners yet.)
void OnlineModule::paintSide(khy::ModelModule& models, khy::ModelModule::InstanceId body, bool blue) {
    if (auto* versus = m_app->getModule<VersusModule>()) {
        glm::vec3 main, trim;
        versus->teamColours(blue ? 1 : 0, main, trim);
        chaos::paintColours(models, body, main, trim);
        return;
    }
    glm::vec3 main(0.5f), trim(0.5f); // no lobby: the teams' own colours (data/teams.json, khy::TeamsModule)
    if (auto* teams = m_app->getModule<khy::TeamsModule>()) teams->coloursOf(blue ? 1 : 0, main, trim);
    else {
        const khy::Teams defaults;
        main = defaults.colour(defaults.teams()[blue ? 1 : 0].main);
        trim = defaults.colour(defaults.teams()[blue ? 1 : 0].trim);
    }
    chaos::paintColours(models, body, main, trim);
}

glm::vec3 OnlineModule::sideMain(bool blue) const {
    glm::vec3 main(-1.0f), trim(-1.0f);
    if (auto* versus = m_app->getModule<VersusModule>()) versus->teamColours(blue ? 1 : 0, main, trim);
    return main;
}

// Each body in its side's colours; painted again when the body or the colour changed: a joiner takes the host's colours
// (cblobby.setNetTeams) after the friend's body was first painted in this PC's own (CB 2-PC run 6bd17ecb5: the host's
// body stood red at the win on the joiner's screen while the host's team is Green; run f4983b9d1 happened in order).
void OnlineModule::tintTeams(bool online) {
    auto* models = m_app->getModule<khy::ModelModule>();
    if (!models) return;
    const bool blue = online && m_net->role() == khy::NetModule::Role::Client;
    if (const auto me = m_player->bodyInstance(); me) {
        const glm::vec3 main = sideMain(blue);
        if (me != m_tintedSelf || blue != m_selfBlue || main != m_selfMain) {
            paintSide(*models, me, blue);
            m_tintedSelf = me;
            m_selfBlue = blue;
            m_selfMain = main;
        }
    }
    for (auto& [id, r] : m_remotes) {
        if (r.body < 0) continue;
        const auto inst = m_bodies[static_cast<size_t>(r.body)]->bodyInstance();
        if (!inst) continue;
        const glm::vec3 main = sideMain(id != kHostId);
        if (inst == r.tinted && main == r.tintedMain) continue;
        paintSide(*models, inst, id != kHostId);
        r.tinted = inst;
        r.tintedMain = main;
    }
}

// Under every floor of a match (fields stand on y 0): the menu scene keeps its player on a slab down there (lobby_room.lua).
bool OnlineModule::away(const glm::vec3& feet) { return feet.y < -1.5f; }

void OnlineModule::sendLocal(float dt) {
    auto stateOf = [dt](const starter::PlayerModule& p, Local& l) {
        khy::net::NetPlayerState st;
        st.position = p.position();
        bool jumped = false;
        if (l.hasLast && dt > 1e-4f) st.velocity = (st.position - l.last) / dt;
        if (l.hasLast && glm::length(st.position - l.last) > 3.0f) jumped = true; // a teleport (a respawn), not a run
        if (jumped || glm::length(st.velocity) > 30.0f) st.velocity = glm::vec3(0.0f);
        if (jumped) l.checkClear = true;
        l.last = st.position;
        l.hasLast = true;
        st.yaw = yawOf(p.facing());
        st.speed = std::clamp(glm::length(glm::vec2(st.velocity.x, st.velocity.z)), 0.0f, 20.0f);
        if (const khy::Locomotion* loco = p.locomotion()) st.state = static_cast<uint8_t>(loco->state());
        st.flags = static_cast<uint8_t>(std::clamp(p.posture(), 0, 2)); // bits 0-1: the posture
        // The host's movement checks let a jump through only when it says so (kPlayerTeleported).
        if (jumped) st.flags |= khy::net::kPlayerTeleported;
        st.extra = { l.held, l.flags };
        return st;
    };
    // A joiner not placed yet sends nothing: the host would make its body where it stands now.
    if (m_net->role() == khy::NetModule::Role::Client && !m_placed) return;
    const khy::net::NetPlayerState mine = stateOf(*m_player, m_local[0]);
    if (away(mine.position)) return; // in the lobby: the others first hear of this player once it stands in the match
    m_net->setLocalPlayer(0, mine);
    if (m_p2 && m_p2->started()) {
        if (!m_local[1].added) {
            m_net->addLocalPlayer(1, m_net->playerName + " 2", kCharacter);
            m_local[1].added = true;
        }
        m_net->setLocalPlayer(1, stateOf(*m_p2, m_local[1]));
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
    for (auto it = m_remotes.begin(); it != m_remotes.end();) {
        const uint8_t id = it->first;
        const bool still = std::any_of(players.begin(), players.end(), [id](const khy::net::RemotePlayer& p) { return p.id == id && p.hasState; });
        if (still) {
            ++it;
            continue;
        }
        if (it->second.body >= 0) {
            m_bodies[static_cast<size_t>(it->second.body)]->getOff();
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
        if (p.character != kCharacter || r.body >= 0) continue;
        for (int i = 0; i < kBodies; ++i) {
            if (m_bodyOwner[static_cast<size_t>(i)] != 0 || !m_bodies[static_cast<size_t>(i)]) continue;
            m_bodyOwner[static_cast<size_t>(i)] = p.id + 1;
            r.body = i;
            m_bodies[static_cast<size_t>(i)]->start(p.state.position + glm::vec3(0.0f, 0.05f, 0.0f), p.state.yaw);
            khy::log::get(name())->info("online: {} is in the arena with you (body {})", p.name, i + 1);
            break;
        }
        if (r.body < 0 && r.fresh) khy::log::get(name())->warn("online: no body left for {} (at most {} others)", p.name, kBodies);
        r.fresh = false;
    }
}

// A friend's body goes where the network says, at their speed; too far off, there at once.
void OnlineModule::drive(int body, khy::Locomotion::Input& in) {
    const int owner = m_bodyOwner[static_cast<size_t>(body)];
    Remote* r = owner ? remoteOf(static_cast<uint8_t>(owner - 1)) : nullptr;
    RemoteBody* b = m_bodies[static_cast<size_t>(body)];
    if (!r || !b || !b->locomotion()) return;
    if (b->isRiding()) return; // in a vehicle (cbnet.ride): the seat carries the body, the vehicle follows its driver
    khy::Locomotion& loco = *b->locomotion();
    const khy::net::NetPlayerState& st = r->state;
    // The host in its menu scene (Back to the lobby between matches) parks its body far under its lobby room, and on the
    // way it drops through the empty scene for a moment: here that is no place, so the body waits where it stood (CB
    // 2-PC runs 07d288a7a and 6bd17ecb5: "Remote 1" fell out of the level at 0, -5.9, 6). A real fall off the world's
    // edge waits at the edge until the friend's own respawn (bounds.lua, under y -6) puts them back.
    if (st.position.y < kAwayBelow) return;
    const glm::vec3 err = st.position - b->position();
    if ((glm::length(err) > kSnap || (st.flags & khy::net::kPlayerTeleported)) && clearOfOthers(st.position, b)) {
        loco.teleport(st.position + glm::vec3(0.0f, 0.05f, 0.0f));
        return;
    }
    // Their velocity, plus closing what's left of the gap in about a quarter second.
    const glm::vec3 want = glm::vec3(st.velocity.x, 0.0f, st.velocity.z) + glm::vec3(err.x, 0.0f, err.z) * 4.0f;
    const float speed = glm::length(want);
    const khy::Locomotion::Settings& s = loco.settings();
    if (speed < 0.12f) {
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
    const auto there = static_cast<khy::Locomotion::State>(std::min<uint8_t>(st.state, 6));
    if (there != khy::Locomotion::State::Ground && loco.state() == khy::Locomotion::State::Ground && (st.velocity.y > 1.0f || err.y > 0.35f))
        in.goUp = true;
    b->setCrouch((st.flags & 3u) == 1u);
}

std::vector<glm::vec3> OnlineModule::othersThan(const void* self) const {
    std::vector<glm::vec3> out;
    if (self != m_player && m_player && m_player->started()) out.push_back(m_player->position());
    if (self != static_cast<const void*>(m_p2) && m_p2 && m_p2->started()) out.push_back(m_p2->position());
    const RemoteBody* selfBody = nullptr;
    for (const RemoteBody* b : m_bodies) {
        if (b == self) selfBody = b;
        else if (b && b->started() && !b->parked()) out.push_back(b->position());
    }
    // Where the network has every other player (a body not made yet, or a few frames behind).
    for (const khy::net::RemotePlayer& p : m_net->remotePlayers()) {
        if (!p.hasState) continue;
        if (selfBody) {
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
    const std::array<glm::vec3, 8> dirs = { -r, r, -f, f, glm::normalize(-f - r), glm::normalize(-f + r), glm::normalize(f - r), glm::normalize(f + r) };
    for (const float dist : { 1.1f, 1.9f, 2.8f }) {
        for (const glm::vec3& d : dirs) {
            if (world.raycast(at + glm::vec3(0.0f, 0.9f, 0.0f), d, dist + 0.4f).hit) continue;
            if (world.raycast(at + glm::vec3(0.0f, 0.3f, 0.0f), d, dist + 0.4f).hit) continue;
            const glm::vec3 above = at + d * dist + glm::vec3(0.0f, 1.0f, 0.0f);
            const khy::RigidWorld::RayHit floor = world.raycast(above, glm::vec3(0.0f, -1.0f, 0.0f), 2.0f);
            if (!floor.hit || floor.normal.y < 0.7f) continue;
            const glm::vec3 spot(above.x, floor.point.y + 0.05f, above.z);
            if (clearOfOthers(spot, self)) return spot;
        }
    }
    return std::nullopt;
}

void OnlineModule::settle(starter::PlayerModule& p, Local& l, int slot) {
    if (!l.checkClear || !p.started()) return;
    l.checkClear = false;
    const glm::vec3 at = p.position();
    if (clearOfOthers(at, &p)) return;
    if (const auto spot = freeSpotNear(at, p.facing(), &p)) {
        p.teleport(*spot);
        l.last = *spot;
        khy::log::get(name())->info("online: player {} stepped aside to {:.1f}, {:.1f} (someone stood there)", slot + 1, spot->x, spot->z);
    } else {
        khy::log::get(name())->warn("online: player {} stands where someone is and finds no free spot near: the bodies push apart", slot + 1);
    }
}

void OnlineModule::keepClear(float dt) {
    if (m_net->role() == khy::NetModule::Role::Client && !m_placed) {
        if (m_net->localPlayerId(0) == 0 || away(m_player->position())) return; // (in the lobby: placed when the match loads)
        m_placeWait += dt;
        // The script says when it stands at its spawn (cbnet.stepAside); one that never says so,
        // after 10 s.
        if (!m_scriptPlaced && m_placeWait < 10.0f) return;
        if (!m_scriptPlaced) khy::log::get(name())->info("online: the script didn't say where you stand (cbnet.stepAside) in 10 s: the host sees you where you are");
        m_placed = true;
        for (Local& l : m_local) l.checkClear = true;
    }
    if (!away(m_player->position())) settle(*m_player, m_local[0], 0);
    if (m_p2) settle(*m_p2, m_local[1], 1);
}

void OnlineModule::logErrors(float dt) {
    m_logTimer += dt;
    if (m_logTimer < 1.0f) return;
    m_logTimer = 0.0f;
    for (const auto& [id, r] : m_remotes) {
        if (r.body < 0) continue;
        const glm::vec3 d = r.state.position - m_bodies[static_cast<size_t>(r.body)]->position();
        khy::log::get(name())->info("online: {}'s body {:.2f} m from where the network has them ({:.1f} m/s)", r.name, glm::length(d), r.state.speed);
    }
}

void OnlineModule::registerLua() {
    if (!m_scripts) return;
    khy::ScriptVM& vm = m_scripts->vm();
    vm.registerFunction("cbnet", "state", [this](lua_State* L) {
        const khy::NetModule::Role role = m_net->role();
        lua_pushstring(L, role == khy::NetModule::Role::Host ? "host" : role == khy::NetModule::Role::Client ? "client" : "offline");
        lua_pushboolean(L, m_net->connected() || role == khy::NetModule::Role::Host);
        return 2;
    });
    vm.registerFunction("cbnet", "playerId", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_optinteger(L, 1, 0));
        lua_pushinteger(L, (slot >= 0 && slot < khy::NetModule::kMaxLocalPlayers) ? m_net->localPlayerId(slot) : 0);
        return 1;
    });
    vm.registerFunction("cbnet", "setHeld", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_optinteger(L, 3, 0));
        if (slot < 0 || slot > 1) return luaL_error(L, "cbnet.setHeld: slot 0 (player 1) or 1 (player 2)");
        m_local[static_cast<size_t>(slot)].held = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_checkinteger(L, 1), 0, 255));
        m_local[static_cast<size_t>(slot)].flags = static_cast<uint8_t>(std::clamp<lua_Integer>(luaL_optinteger(L, 2, 0), 0, 255));
        return 0;
    });
    vm.registerFunction("cbnet", "remotes", [this](lua_State* L) {
        lua_createtable(L, static_cast<int>(m_remotes.size()), 0);
        int i = 0;
        for (const auto& [id, r] : m_remotes) {
            lua_createtable(L, 0, 10);
            lua_pushinteger(L, id);
            lua_setfield(L, -2, "id");
            lua_pushstring(L, r.name.c_str());
            lua_setfield(L, -2, "name");
            const RemoteBody* b = r.body >= 0 ? m_bodies[static_cast<size_t>(r.body)] : nullptr;
            khy::ScriptVM::pushVec3(L, b ? b->position() : r.state.position);
            lua_setfield(L, -2, "pos");
            khy::ScriptVM::pushVec3(L, b ? b->facing() : facingOf(r.state.yaw));
            lua_setfield(L, -2, "facing");
            lua_pushnumber(L, double(r.state.speed));
            lua_setfield(L, -2, "speed");
            lua_pushinteger(L, r.held);
            lua_setfield(L, -2, "held");
            lua_pushinteger(L, r.flags);
            lua_setfield(L, -2, "flags");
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
    auto bodyOf = [this](lua_State* L) -> RemoteBody* {
        const lua_Integer id = luaL_checkinteger(L, 1);
        Remote* r = (id >= 0 && id <= 255) ? remoteOf(static_cast<uint8_t>(id)) : nullptr;
        return (r && r->body >= 0) ? m_bodies[static_cast<size_t>(r->body)] : nullptr;
    };
    vm.registerFunction("cbnet", "hold", [this, bodyOf](lua_State* L) {
        RemoteBody* b = bodyOf(L);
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
    vm.registerFunction("cbnet", "strike", [bodyOf](lua_State* L) {
        RemoteBody* b = bodyOf(L);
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
        if (!std::isfinite(rate) || rate <= 0.0f || !std::isfinite(hitAt) || hitAt < 0.0f) return luaL_error(L, "cbnet.strike: a rate above 0 and hitAt of 0 or more");
        lua_pushboolean(L, b && b->strike(names, rate, mirror, hitAt) ? 1 : 0);
        return 1;
    });
    // cbnet.setBody(id, body) -> true, or false and why: friend `id`'s body drawn as theirs is on their PC ("male",
    // "female", or a model from models.load with the mannequin's bones: a Human). Kees 13 Dec: online, every friend
    // looked like the male mannequin whatever they picked (scripts/online.lua "cb.body").
    vm.registerFunction("cbnet", "setBody", [bodyOf](lua_State* L) {
        RemoteBody* b = bodyOf(L);
        starter::PlayerBody* body = b ? b->body() : nullptr;
        if (!body || !body->loaded()) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "no body for that friend yet");
            return 2;
        }
        std::string why;
        const bool ok = lua_type(L, 2) == LUA_TNUMBER ? body->setBodyModel(static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 2)), &why)
                                                      : body->setBody(luaL_checkstring(L, 2), &why);
        lua_pushboolean(L, ok ? 1 : 0);
        if (ok) return 1;
        lua_pushstring(L, why.c_str());
        return 2;
    });
    // cbnet.ride(id, vehicle) -> true, or false and why: friend `id`'s body sits in that vehicle (this PC's
    // vehicle.spawn id of the one they drive); cbnet.ride(id, nil) gets it out beside it (scripts/online.lua "cb.vride").
    vm.registerFunction("cbnet", "ride", [bodyOf](lua_State* L) {
        RemoteBody* b = bodyOf(L);
        if (!b) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "no body for that friend yet");
            return 2;
        }
        if (lua_isnoneornil(L, 2)) {
            b->getOff();
            lua_pushboolean(L, 1);
            return 1;
        }
        std::string why;
        const bool ok = b->sitIn(static_cast<int>(luaL_checkinteger(L, 2)), &why);
        lua_pushboolean(L, ok ? 1 : 0);
        if (ok) return 1;
        lua_pushstring(L, why.c_str());
        return 2;
    });
    vm.registerFunction("cbnet", "endStrike", [bodyOf](lua_State* L) {
        if (RemoteBody* b = bodyOf(L)) b->endStrike();
        return 0;
    });
    vm.registerFunction("cbnet", "stepAside", [this](lua_State* L) {
        const int slot = static_cast<int>(luaL_optinteger(L, 1, 0));
        if (slot < 0 || slot > 1) return luaL_error(L, "cbnet.stepAside: slot 0 (player 1) or 1 (player 2)");
        m_local[static_cast<size_t>(slot)].checkClear = true;
        m_scriptPlaced = true;
        return 0;
    });
    // cbnet.shot(name) -> true when asked: the next frame as a PNG in $KHY_NETCHECK_SHOTS.
    // The file is <name>.png (name: letters, digits, - and _ only); the 2-PC run's pictures of the waiting screen and the
    // lobby (scripts/zz_netcheck.lua; a screen recorder there filmed white). false without that folder.
    vm.registerFunction("cbnet", "shot", [this](lua_State* L) {
        size_t len = 0;
        const char* name = luaL_checklstring(L, 1, &len);
        const char* dir = khy::dev::env("KHY_NETCHECK_SHOTS");
        bool plain = len > 0 && len <= 64;
        for (size_t i = 0; i < len && plain; ++i) {
            const unsigned char c = static_cast<unsigned char>(name[i]);
            plain = std::isalnum(c) || c == '-' || c == '_';
        }
        if (!plain) return luaL_error(L, "cbnet.shot: the name must be 1-64 letters, digits, - or _");
        if (!dir || !*dir) {
            lua_pushboolean(L, 0);
            return 1;
        }
        const std::string path = std::string(dir) + "/" + std::string(name, len) + ".png";
        const bool asked = m_app->saveScreenshot(path, [path](bool ok, const std::string& error) {
            if (ok) khy::log::get("Online")->info("online: picture {}", path);
            else khy::log::get("Online")->warn("online: picture {} not saved: {}", path, error);
        });
        lua_pushboolean(L, asked ? 1 : 0);
        return 1;
    });
    vm.registerFunction("cbnet", "replicate", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        khy::ScriptBreakables* rigid = m_scripts->rigidBreakables();
        m_net->clearBreakables();
        int n = 0;
        for (lua_Integer i = 1, len = static_cast<lua_Integer>(lua_rawlen(L, 1)); i <= len; ++i) {
            lua_rawgeti(L, 1, i);
            const auto id = static_cast<uint32_t>(luaL_checkinteger(L, -1));
            lua_pop(L, 1);
            if (rigid) {
                m_net->replicateBreakable(id, rigid->rigid());
                // the same number on every PC, else its pieces can't follow the host's
                khy::log::get(name())->info("online: breakable {} shared, cut {:08x}", id, rigid->rigid().breakableSeed(id));
            } else {
                m_net->replicateBreakable(id);
            }
            ++n;
        }
        lua_pushinteger(L, n);
        return 1;
    });
}

void OnlineModule::shutdown() {
    for (RemoteBody* b : m_bodies)
        if (b) b->drive = nullptr;
}

} // namespace chaos
