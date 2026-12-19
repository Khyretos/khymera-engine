#include "LocalPlayers.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EngineSettings.h"
#include "khy/InputEvent.h"
#include "khy/Log.h"
#include "khy/ScriptVM.h"
#include "khy/Lobby.h"
#include "khy/LuaAux.h"
#include "khy/Parse.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <string_view>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <typeindex>
#include <utility>

namespace starter {

LocalPlayersModule::LocalPlayersModule(int maxPlayers) : m_max(std::clamp(maxPlayers, 1, kMax)) {}

std::vector<khy::ModuleDependency> LocalPlayersModule::dependencies() const {
    std::vector<khy::ModuleDependency> d = { { std::type_index(typeid(khy::InputModule)), true, "one input player per player" },
                                             { std::type_index(typeid(PlayerModule)), true, "player 1" },
                                             { std::type_index(typeid(khy::RigidBodyModule)), true, "a free spot beside player 1" },
                                             { std::type_index(typeid(khy::LobbyModule)), false, "a controller pressing A joins" },
                                             { std::type_index(typeid(khy::ScriptModule)), false, "the players.* Lua bindings" } };
    if (m_max >= 2) d.push_back({ std::type_index(typeid(LocalPlayer<2>)), true, "player 2" });
    if (m_max >= 3) d.push_back({ std::type_index(typeid(LocalPlayer<3>)), true, "player 3" });
    if (m_max >= 4) d.push_back({ std::type_index(typeid(LocalPlayer<4>)), true, "player 4" });
    return d;
}

void LocalPlayersModule::init(khy::Application& app) {
    m_app = &app;
    m_input = app.getModule<khy::InputModule>();
    m_lobby = app.getModule<khy::LobbyModule>();
    m_players[0] = app.getModule<PlayerModule>();
    if (m_max >= 2) m_players[1] = app.getModule<LocalPlayer<2>>();
    if (m_max >= 3) m_players[2] = app.getModule<LocalPlayer<3>>();
    if (m_max >= 4) m_players[3] = app.getModule<LocalPlayer<4>>();
    if (const char* s = khy::dev::env("KHY_OPTION_SPLIT")) stacked = std::string_view(s) == "stacked";
    if (const char* w = khy::dev::env("KHY_OPTION_LOCAL_WINDOWS"); w && std::string_view(w) == "1") {
        m_windows = m_windowsForced = true; // for one run, whatever the setting says
        khy::log::get(name())->info("local players: separate windows (KHY_OPTION_LOCAL_WINDOWS=1)");
    }
    if (m_lobby) {
        khy::Lobby& l = m_lobby->lobby();
        // A controller (or the keyboard, once player 1 took a controller) joins during the game; they come in on the
        // next frame, beside player 1. A game's own handler (set before) still hears it.
        auto before = l.onJoin;
        l.onJoin = [this, before](int seat) {
            ++m_pendingJoins;
            if (before) before(seat);
        };
    }
    registerLua();
}

// Player 1 has the device they first touch (as the dungeon demo's co-op): with no start menu the lobby pins only a
// controller, so a friend's pad plugged in first could never join; the keyboard pins it.
void LocalPlayersModule::onInput(const khy::InputEvent& e) {
    // A player closed their own window (G640): they leave, as players.leave(i) (pressing A on their pad brings them,
    // and a new window, back).
    if (e.type == khy::EventType::WindowClosed && e.window != 0) {
        for (int i = 1; i < m_max; ++i)
            if (m_windowId[static_cast<size_t>(i)] == e.window) {
                m_windowId[static_cast<size_t>(i)] = 0; // the engine closes it
                khy::log::get(name())->info("local players: player {} closed their window", i + 1);
                leave(i);
            }
        return;
    }
    if (!m_lobby) return;
    khy::Lobby& l = m_lobby->lobby();
    if (l.seat(0).device != khy::Lobby::Device::Any) return;
    if (e.type == khy::EventType::KeyDown || e.type == khy::EventType::MouseDown) {
        l.setSeatDevice(0, khy::Lobby::Device::KeyboardMouse);
    } else if (e.type == khy::EventType::PadButtonDown) {
        for (const khy::InputDevices::Device& d : m_input->devices().devices())
            if (d.connected && d.sdlId == e.device) {
                l.setSeatDevice(0, khy::Lobby::Device::Pad, d.ref);
                break;
            }
    }
}

int LocalPlayersModule::count() const {
    int n = 0;
    for (int i = 0; i < m_max; ++i) n += in(i) ? 1 : 0;
    return n;
}

PlayerModule* LocalPlayersModule::player(int index) const { return index >= 0 && index < m_max ? m_players[static_cast<size_t>(index)] : nullptr; }

bool LocalPlayersModule::in(int index) const {
    const PlayerModule* p = player(index);
    return p && p->started() && !p->parked();
}

glm::vec3 LocalPlayersModule::freeSpot(float* yaw) const {
    // In a line beside player 1, where there is room: left, right, then a step further out each side; behind and in
    // front last. Not behind first: there a player stands between player 1 and player 1's camera.
    const PlayerModule& p1 = *m_players[0];
    const glm::vec3 at = p1.position();
    const glm::vec3 f = p1.facing();
    const glm::vec3 r(-f.z, 0.0f, f.x);
    *yaw = glm::degrees(std::atan2(f.x, -f.z));
    const khy::RigidWorld& world = m_app->getModule<khy::RigidBodyModule>()->world();
    for (const glm::vec3& d : { -r, r, -r * 2.0f, r * 2.0f, -f, f, -f * 2.0f, f * 2.0f }) {
        const float step = 1.2f * glm::length(d);
        const glm::vec3 dir = d / glm::length(d);
        const glm::vec3 spot = at + dir * step;
        bool taken = false;
        for (int i = 1; i < m_max; ++i)
            if (in(i) && glm::length(glm::vec2(player(i)->position().x - spot.x, player(i)->position().z - spot.z)) < 0.8f) taken = true;
        if (taken) continue;
        if (!world.raycast(at + glm::vec3(0.0f, 0.9f, 0.0f), dir, step + 0.6f).hit) return spot + glm::vec3(0.0f, 0.1f, 0.0f);
    }
    return at + glm::vec3(0.0f, 0.1f, 0.0f);
}

int LocalPlayersModule::join(int inputPlayer) {
    if (!in(0)) return -1;
    int index = -1;
    for (int i = 1; i < m_max; ++i)
        if (!in(i)) {
            index = i;
            break;
        }
    if (index < 0) return -1;
    PlayerModule& p = *m_players[static_cast<size_t>(index)];
    if (inputPlayer >= 0) m_noDevice[static_cast<size_t>(index)] = false; // on a device of their own
    if (inputPlayer < 0 && p.inputPlayer > 0 && m_noDevice[static_cast<size_t>(index)]) {
        inputPlayer = p.inputPlayer; // back in on the input player they had (on no device): no new one each time
    } else if (inputPlayer < 0) {
        // On no device: a new input player listening to nothing (stands still; pictures and tests).
        m_noDevice[static_cast<size_t>(index)] = true;
        inputPlayer = std::max(m_input->players(), index);
        m_input->setPlayers(std::min(inputPlayer + 1, 8));
        inputPlayer = std::min(inputPlayer, 7);
        m_input->assignDevices(inputPlayer, { khy::Lobby::kNoDevice });
    }
    p.inputPlayer = inputPlayer;
    float yaw = 0.0f;
    const glm::vec3 spot = freeSpot(&yaw);
    p.start(spot, yaw);
    if (onJoin) onJoin(p, index);
    p.bindLua("player" + std::to_string(index + 1));
    if (auto* s = m_app->getModule<khy::ScriptModule>()) {
        khy::ScriptVM& vm = s->vm();
        lua_State* L = vm.state();
        lua_getglobal(L, "players");
        if (lua_istable(L, -1)) {
            lua_getglobal(L, p.luaTable().c_str());
            lua_rawseti(L, -2, index + 1);
        }
        lua_pop(L, 1);
        vm.callHook("PlayerJoined", index + 1);
    }
    khy::log::get(name())->info("local players: player {} joined (input player {}) at {:.1f}, {:.1f}: {} on this screen", index + 1, inputPlayer,
                                spot.x, spot.z, count());
    return index;
}

void LocalPlayersModule::leave(int index) {
    if (index <= 0 || !in(index)) return;
    m_players[static_cast<size_t>(index)]->park();
    if (auto* s = m_app->getModule<khy::ScriptModule>()) {
        lua_State* L = s->vm().state();
        lua_getglobal(L, "players");
        if (lua_istable(L, -1)) {
            lua_pushnil(L);
            lua_rawseti(L, -2, index + 1);
        }
        lua_pop(L, 1);
        s->vm().callHook("PlayerLeft", index + 1);
    }
    khy::log::get(name())->info("local players: player {} left: {} on this screen", index + 1, count());
}

void LocalPlayersModule::update(const khy::UpdateContext&) {
    if (m_firstFrame) {
        m_firstFrame = false;
        if (const char* c = khy::dev::env("KHY_OPTION_PLAYERS")) {
            m_forcedJoins = std::clamp(khy::toInt(c), 1, m_max) - 1;
            m_forcedIn = 30; // half a second: once the scripts have put player 1 at the start
        }
    }
    if (m_forcedJoins > 0 && m_forcedIn > 0 && --m_forcedIn == 0) {
        while (m_forcedJoins > 0) {
            --m_forcedJoins;
            join(-1);
        }
    }
    if (m_pendingJoins > 0 && m_lobby) {
        // One InputModule player per joined seat, each on its own devices; the new seats are the last ones.
        m_lobby->applyInput();
        const std::vector<int> seats = m_lobby->lobby().joinedSeats();
        while (m_pendingJoins > 0) {
            --m_pendingJoins;
            const int next = count();
            if (next >= m_max || next >= static_cast<int>(seats.size())) break;
            join(std::max(1, m_lobby->playerOf(seats[static_cast<size_t>(next)])));
        }
        m_pendingJoins = 0;
    }
    updateWindows();
    updateViews();
}

void LocalPlayersModule::onSettingsChanged(const khy::EngineSettings& settings) {
    if (m_windowsForced) return;
    const bool on = settings.gameplay.localPlayers == "windows";
    if (on != m_windows) khy::log::get(name())->info("local players: {} (setting)", on ? "separate windows" : "split screen");
    setWindows(on);
}

void LocalPlayersModule::setWindows(bool on) {
    if (on && !m_windows) m_windowsRefused = false; // asked again: try again
    m_windows = on;
}

int LocalPlayersModule::windowOf(int index) const { return index > 0 && index < m_max ? m_windowId[static_cast<size_t>(index)] : 0; }

// Opens a window for each player in who has none (separate windows on), closes the windows of the players who left or
// when they go off. The windows open on the screens after the main window's, one each while there are screens.
void LocalPlayersModule::updateWindows() {
    for (int i = 1; i < m_max; ++i) {
        int& id = m_windowId[static_cast<size_t>(i)];
        const bool want = m_windows && !m_windowsRefused && in(i);
        if (want && id == 0) {
            khy::Window& mainWindow = m_app->window();
            int w = 0, h = 0;
            mainWindow.size(w, h);
            const int screens = static_cast<int>(mainWindow.displays().size());
            const int display = screens > 1 && mainWindow.displayIndex() >= 0 ? (mainWindow.displayIndex() + i) % screens : -1;
            const std::string title = (mainWindow.title().empty() ? std::string("Player") : mainWindow.title()) + ": player " + std::to_string(i + 1);
            id = m_app->openWindow(title, w > 0 ? w : 1280, h > 0 ? h : 720, display);
            if (id == 0) {
                m_windowsRefused = true;
                khy::log::get(name())->warn("local players: player {}'s window would not open (the reason is above): split screen", i + 1);
            } else {
                khy::log::get(name())->info("local players: player {} in window {} ({} x {} points, display {})", i + 1, id, w, h, display);
            }
        } else if (!want && id != 0) {
            m_app->closeWindow(id);
            khy::log::get(name())->info("local players: window {} of player {} closed", id, i + 1);
            id = 0;
        }
    }
}

khy::ViewRect LocalPlayersModule::mainRect(int index) const {
    std::vector<bool> on(static_cast<size_t>(m_max));
    for (int i = 0; i < m_max; ++i) on[static_cast<size_t>(i)] = in(i) && m_windowId[static_cast<size_t>(i)] == 0;
    return khy::playerViews(on, m_split, !stacked)[static_cast<size_t>(index)];
}

khy::ViewRect LocalPlayersModule::view(int index) const {
    if (index < 0 || index >= m_max) return khy::ViewRect{};
    if (const int id = windowOf(index); id != 0 && in(index)) return m_app->windowInMain(id);
    return mainRect(index);
}

void LocalPlayersModule::updateViews() {
    std::vector<khy::Application::View>& views = m_app->views();
    int own = 0; // players in a window of their own
    for (int i = 1; i < m_max; ++i) own += in(i) && windowOf(i) != 0 ? 1 : 0;
    // Split off: player 1's view, in the main window and in every player's own window (a cut scene on every screen).
    const int n = m_split ? count() : 1 + own;
    if (n <= 1) {
        if (m_lastViews > 1) views.clear(); // back to the window's own camera
        m_lastViews = 1;
        return;
    }
    views.resize(static_cast<size_t>(n));
    // KHY_VIEW_CUTOUT=nearest: every view takes the cutout of the player nearest its camera, as before G614 (proof films)
    static const bool nearest = [] {
        const char* e = khy::dev::env("KHY_VIEW_CUTOUT");
        return e && std::string_view(e) == "nearest";
    }();
    size_t v = 0;
    for (int i = 0; i < m_max && v < views.size(); ++i) {
        if (!in(i)) continue;
        const int window = windowOf(i);
        if (!m_split && i != 0 && window == 0) continue;
        const PlayerModule& shown = *m_players[static_cast<size_t>(m_split ? i : 0)];
        views[v].camera = shown.camera();
        views[v].rect = window != 0 ? khy::ViewRect{} : mainRect(i); // a window of its own: all of it
        views[v].window = window;
        views[v].cutout = nearest ? -1 : shown.inputPlayer; // its own walls cut away, not the nearest player's (G614)
        ++v;
    }
    views.resize(v);
    m_lastViews = n;
}

void LocalPlayersModule::registerLua() {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    // players.count() -> how many play now.
    vm.registerFunction("players", "count", [this](lua_State* L) {
        lua_pushinteger(L, count());
        return 1;
    });
    // players.max() -> how many may play.
    vm.registerFunction("players", "max", [this](lua_State* L) {
        lua_pushinteger(L, m_max);
        return 1;
    });
    // players.view(i) -> x, y, w, h of player i's part of the window (0..1, from the top left).
    vm.registerFunction("players", "view", [this](lua_State* L) {
        const khy::ViewRect r = view(static_cast<int>(luaL_checkinteger(L, 1)) - 1);
        for (float x : { r.x, r.y, r.w, r.h }) lua_pushnumber(L, static_cast<lua_Number>(x));
        return 4;
    });
    // players.join() -> the index of a player brought in standing (on no device), or nil when all are in.
    vm.registerFunction("players", "join", [this](lua_State* L) {
        const int i = join(-1);
        if (i < 0) lua_pushnil(L);
        else lua_pushinteger(L, i + 1);
        return 1;
    });
    // players.leave(i): player i (2 ..) out.
    vm.registerFunction("players", "leave", [this](lua_State* L) {
        leave(static_cast<int>(luaL_checkinteger(L, 1)) - 1);
        return 0;
    });
    // players.split(on): false one view (player 1's), true one per player.
    vm.registerFunction("players", "split", [this](lua_State* L) {
        setSplit(lua_toboolean(L, 1) != 0);
        return 0;
    });
    // players.windows([on]) -> whether players 2 to 4 get OS windows of their own (G640); on/off for the rest of the run.
    vm.registerFunction("players", "windows", [this](lua_State* L) {
        if (lua_isboolean(L, 1)) setWindows(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, m_windows && !m_windowsRefused);
        return 1;
    });
    // players.window(i) -> the window player i is shown in: 0 the main one, else its id (window.close, window.place).
    vm.registerFunction("players", "window", [this](lua_State* L) {
        lua_pushinteger(L, windowOf(static_cast<int>(luaL_checkinteger(L, 1)) - 1));
        return 1;
    });
    // players[1] is `player` (made by PlayerModule's init, before this).
    lua_State* L = vm.state();
    lua_getglobal(L, "players");
    lua_getglobal(L, "player");
    if (lua_istable(L, -2) && lua_istable(L, -1)) lua_rawseti(L, -2, 1);
    else lua_pop(L, 1);
    lua_pop(L, 1);
}

void LocalPlayersModule::shutdown() {
    if (m_app && m_lastViews > 1) m_app->views().clear();
    for (int& id : m_windowId)
        if (m_app && id != 0) m_app->closeWindow(std::exchange(id, 0));
}

LocalPlayersModule& addLocalPlayers(khy::Application& app, int maxPlayers) {
    maxPlayers = std::clamp(maxPlayers, 1, LocalPlayersModule::kMax);
    if (maxPlayers >= 2) app.addModule<LocalPlayer<2>>();
    if (maxPlayers >= 3) app.addModule<LocalPlayer<3>>();
    if (maxPlayers >= 4) app.addModule<LocalPlayer<4>>();
    return app.addModule<LocalPlayersModule>(maxPlayers);
}

} // namespace starter
