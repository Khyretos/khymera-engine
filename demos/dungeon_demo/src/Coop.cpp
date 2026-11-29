// Task 179: two players in the dungeon on one screen (Coop.h).
#include "Coop.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Lobby.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/Viewports.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <typeindex>

namespace dungeon {

std::vector<khy::ModuleDependency> CoopModule::dependencies() const {
    return { { std::type_index(typeid(khy::InputModule)), true, "one input player per player" },
             { std::type_index(typeid(khy::LobbyModule)), true, "press A to join" },
             { std::type_index(typeid(starter::PlayerModule)), true, "player 1" },
             { std::type_index(typeid(PartnerModule)), true, "player 2" },
             { std::type_index(typeid(khy::RigidBodyModule)), true, "a free spot beside player 1" },
             { std::type_index(typeid(khy::ScriptModule)), false, "the coop.* Lua bindings" } };
}

void CoopModule::init(khy::Application& app) {
    m_app = &app;
    m_input = app.getModule<khy::InputModule>();
    m_lobby = app.getModule<khy::LobbyModule>();
    m_player = app.getModule<starter::PlayerModule>();
    m_partner = app.getModule<PartnerModule>();
    if (const char* s = khy::dev::env("KHY_OPTION_SPLIT")) m_stacked = std::string_view(s) == "stacked";
    khy::Lobby& l = m_lobby->lobby();
    l.setMaxCpus(0);
    // A second controller (or the keyboard, when player 1 took a controller) joins during the
    // game; the partner comes in on the next frame, beside player 1.
    l.onJoin = [this](int) { m_joinPending = true; };
    registerLua();
}

// Player 1 has the device they first touch. With the menu closed the lobby only pins a
// controller (a game without a menu gives player 1 the keyboard and the first controller), so
// the friend's pad, if it was the first one plugged in, could never join: the keyboard pins it.
void CoopModule::onInput(const khy::InputEvent& e) {
    if (!m_lobby) return;
    khy::Lobby& l = m_lobby->lobby();
    if (l.seat(0).device != khy::Lobby::Device::Any) return;
    if (e.type == khy::EventType::KeyDown || e.type == khy::EventType::MouseDown) {
        l.setSeatDevice(0, khy::Lobby::Device::KeyboardMouse);
        khy::log::get(name())->info("coop: player 1 is on the keyboard and mouse; a controller pressing A joins as player 2");
    } else if (e.type == khy::EventType::PadButtonDown) {
        for (const khy::InputDevices::Device& d : m_input->devices().devices())
            if (d.connected && d.sdlId == e.device) {
                l.setSeatDevice(0, khy::Lobby::Device::Pad, d.ref);
                khy::log::get(name())->info("coop: player 1 is on {}; another controller (or Enter) joins as player 2", d.label());
                break;
            }
    }
}

void CoopModule::update(const khy::UpdateContext& ctx) {
    if (m_firstFrame) {
        m_firstFrame = false;
        // No start menu here: the title menu (GameShellModule) starts the dungeon; the lobby
        // only takes joins and shows its toasts.
        m_lobby->close();
        if (const char* c = khy::dev::env("KHY_OPTION_COOP"); c && khy::toInt(c) >= 2) m_forcedJoinIn = 30;
    }
    // KHY_OPTION_COOP=2: in after half a second, once the script has put player 1 at the start.
    if (m_forcedJoinIn > 0 && --m_forcedJoinIn == 0) m_joinPending = true;
    if (m_joinPending && !partnerIn()) {
        m_joinPending = false;
        bringPartnerIn();
    }
    updateViews();
    // With KHY_OPTION_COOP set, where both are every 2 s: a run shows one player's stick moves
    // only that player.
    if (m_forcedJoinIn == 0 && partnerIn() && khy::dev::env("KHY_OPTION_COOP")) {
        m_logTimer += ctx.dt;
        if (m_logTimer >= 2.0f) {
            m_logTimer = 0.0f;
            const glm::vec3 a = m_player->position(), b = m_partner->position();
            khy::log::get(name())->info("coop: player 1 at {:.2f}, {:.2f}; player 2 at {:.2f}, {:.2f}", a.x, a.z, b.x, b.z);
        }
    }
}

void CoopModule::bringPartnerIn() {
    khy::Lobby& l = m_lobby->lobby();
    const std::vector<int> seats = l.joinedSeats();
    if (seats.size() >= 2) {
        // One InputModule player per seat, each on its own devices.
        m_lobby->applyInput();
        m_partner->inputPlayer = std::max(1, m_lobby->playerOf(seats[1]));
    } else {
        // KHY_OPTION_COOP=2 with no second controller: a partner that stands still (pictures).
        m_input->setPlayers(2);
        m_input->assignDevices(1, { khy::Lobby::kNoDevice });
        m_partner->inputPlayer = 1;
    }
    // Beside player 1, where there is room: behind, left, right, then in front.
    const glm::vec3 at = m_player->position();
    const glm::vec3 f = m_player->facing();
    const glm::vec3 r(-f.z, 0.0f, f.x);
    const std::array<glm::vec3, 4> tries = { -f, -r, r, f };
    const khy::RigidWorld& world = m_app->getModule<khy::RigidBodyModule>()->world();
    glm::vec3 spot = at + glm::vec3(0.0f, 0.1f, 0.0f);
    for (const glm::vec3& d : tries) {
        const khy::RigidWorld::RayHit h = world.raycast(at + glm::vec3(0.0f, 0.9f, 0.0f), d, 1.8f);
        if (!h.hit) {
            spot = at + d * 1.2f + glm::vec3(0.0f, 0.1f, 0.0f);
            break;
        }
    }
    const float yaw = glm::degrees(std::atan2(f.x, -f.z));
    m_partner->start(spot, yaw);
    khy::log::get(name())->info("coop: player 2 joined (input player {}), at {:.1f}, {:.1f}: split screen", m_partner->inputPlayer,
                                spot.x, spot.z);
}

void CoopModule::updateViews() {
    std::vector<khy::Application::View>& views = m_app->views();
    if (!partnerIn()) {
        if (!views.empty()) views.clear();
        return;
    }
    const std::vector<khy::ViewRect> rects = khy::splitScreen(2, !m_stacked);
    views.resize(2);
    views[0].camera = m_player->camera();
    views[0].rect = rects[0];
    views[1].camera = m_partner->camera();
    views[1].rect = rects[1];
}

void CoopModule::registerLua() {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    // coop.players() -> 1, or 2 once someone joined.
    vm.registerFunction("coop", "players", [this](lua_State* L) {
        lua_pushinteger(L, partnerIn() ? 2 : 1);
        return 1;
    });
    // coop.position() -> the partner's feet (nil before they join).
    vm.registerFunction("coop", "position", [this](lua_State* L) {
        if (!partnerIn()) return 0;
        khy::ScriptVM::pushVec3(L, m_partner->position());
        return 1;
    });
    vm.registerFunction("coop", "facing", [this](lua_State* L) {
        if (!partnerIn()) return 0;
        khy::ScriptVM::pushVec3(L, m_partner->facing());
        return 1;
    });
    vm.registerFunction("coop", "teleport", [this](lua_State* L) {
        if (partnerIn()) m_partner->teleport(khy::ScriptVM::toVec3(L, 1, m_partner->position()));
        return 0;
    });
    // coop.pressed(action) -> the partner pressed it this frame (their own controller only).
    vm.registerFunction("coop", "pressed", [this](lua_State* L) {
        const char* action = luaL_checkstring(L, 1);
        const int p = m_partner->inputPlayer;
        lua_pushboolean(L, partnerIn() && p < m_input->players() && m_input->map(p).pressed(action));
        return 1;
    });
    // coop.hold(model [, {grip = 0.25, radius = 0.02}]) -> true; coop.hold(nil) puts it away.
    vm.registerFunction("coop", "hold", [this](lua_State* L) {
        if (!partnerIn()) {
            lua_pushboolean(L, false);
            return 1;
        }
        if (lua_isnoneornil(L, 1)) {
            lua_pushboolean(L, m_partner->hold(0));
            return 1;
        }
        const auto model = static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1));
        float grip = 0.25f, radius = 0.02f;
        if (lua_istable(L, 2)) {
            grip = khy::ScriptVM::fieldNumber(L, 2, "grip", grip);
            radius = khy::ScriptVM::fieldNumber(L, 2, "radius", radius);
        }
        lua_pushboolean(L, m_partner->hold(model, grip, radius));
        return 1;
    });
    // coop.held() -> the held item's top, the middle of its head and how far it is raised, or nil.
    vm.registerFunction("coop", "held", [this](lua_State* L) {
        if (!partnerIn()) return 0;
        const std::optional<glm::vec3> top = m_partner->heldTop(), head = m_partner->heldHead();
        if (!top || !head) return 0;
        khy::ScriptVM::pushVec3(L, *top);
        khy::ScriptVM::pushVec3(L, *head);
        return 2;
    });
    // coop.onHeld(fn): fn(top, head, raise) each frame the partner holds something, right after
    // their body placed it (as player.onHeld). coop.onHeld(nil) stops it.
    vm.registerFunction("coop", "onHeld", [this](lua_State* L) {
        auto* s = m_app->getModule<khy::ScriptModule>();
        if (m_onHeldRef) s->vm().unref(m_onHeldRef);
        m_onHeldRef = 0;
        m_partner->onHeldCpp = nullptr;
        if (lua_isnoneornil(L, 1)) return 0;
        luaL_checktype(L, 1, LUA_TFUNCTION);
        m_onHeldRef = s->vm().ref(L, 1);
        m_onHeldSource = s->vm().currentSource();
        m_partner->onHeldCpp = [this](const glm::vec3& top, const glm::vec3& head, float raise) {
            auto* sm = m_app->getModule<khy::ScriptModule>();
            if (!sm || !m_onHeldRef) return;
            sm->vm().callRef(m_onHeldRef, m_onHeldSource, [&](lua_State* S) {
                khy::ScriptVM::pushVec3(S, top);
                khy::ScriptVM::pushVec3(S, head);
                lua_pushnumber(S, static_cast<lua_Number>(raise));
                return 3;
            });
        };
        return 0;
    });
}

void CoopModule::shutdown() {
    if (m_partner) m_partner->onHeldCpp = nullptr;
    if (m_app) m_app->views().clear();
}

} // namespace dungeon
