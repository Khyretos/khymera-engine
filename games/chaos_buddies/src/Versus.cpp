// Chaos Buddies MVP 1.11b: two players on one screen (Versus.h).
#include "Versus.h"
#include "TeamColor.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/DevTools.h"
#include "khy/Lobby.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/Parse.h"
#include "khy/Viewports.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <typeindex>
#include <cctype>
#include <vector>

namespace chaos {

namespace {
// The colours a player can pick (G153), the team colours first.
struct Paint { const char* name; glm::vec3 rgb; };
constexpr Paint kPaints[] = { { "Red", kTeamRed }, { "Blue", kTeamBlue }, { "Green", { 0.2f, 0.72f, 0.3f } },
                              { "Yellow", { 0.98f, 0.8f, 0.15f } }, { "Orange", { 0.98f, 0.5f, 0.1f } }, { "Purple", { 0.55f, 0.28f, 0.85f } },
                              { "Pink", { 0.98f, 0.45f, 0.7f } }, { "Teal", { 0.1f, 0.7f, 0.7f } }, { "White", { 0.92f, 0.92f, 0.9f } },
                              { "Grey", kTeamJoints }, { "Black", { 0.08f, 0.08f, 0.09f } } };
std::vector<std::string> colourNames() {
    std::vector<std::string> out;
    for (const Paint& p : kPaints) out.emplace_back(p.name);
    return out;
}
std::vector<glm::vec3> colourSwatches() {
    std::vector<glm::vec3> out;
    for (const Paint& p : kPaints) out.push_back(p.rgb);
    return out;
}
constexpr int kPaintCount = static_cast<int>(std::size(kPaints));
constexpr int kGrey = 9, kRed = 0, kBlue = 1, kGreen = 2, kYellow = 3, kOrange = 4, kPurple = 5, kPink = 6, kTeal = 7;
glm::vec3 paintAt(int i) { return kPaints[static_cast<size_t>(std::clamp(i, 0, static_cast<int>(std::size(kPaints)) - 1))].rgb; }
} // namespace

std::vector<khy::ModuleDependency> VersusModule::dependencies() const {
    return { { std::type_index(typeid(khy::InputModule)), true, "one input player per player" },
             { std::type_index(typeid(khy::LobbyModule)), true, "press A to join" },
             { std::type_index(typeid(starter::PlayerModule)), true, "player 1" },
             { std::type_index(typeid(BlueModule)), true, "player 2" },
             { std::type_index(typeid(khy::ScriptModule)), false, "the p2.* Lua calls" } };
}

void VersusModule::init(khy::Application& app) {
    m_app = &app;
    m_input = app.getModule<khy::InputModule>();
    m_lobby = app.getModule<khy::LobbyModule>();
    m_p1 = app.getModule<starter::PlayerModule>();
    m_p2 = app.getModule<BlueModule>();
    if (const char* s = khy::dev::env("KHY_OPTION_SPLIT")) m_stacked = std::string_view(s) == "stacked";
    // Touch (phone check 2026-12-01): the match's own moves, not the guess, which took every action on pad A and put
    // "Play again" (win screen) and "Match setup" (lobby) buttons on the play screen. Ids the scripts define later
    // (input.define) join the layout when they come.
    if (m_input) {
        // Pad X interacts, pad Y drops the item in your hand (Kees 2026-12-09: "We could use Y to unequip the items ... you
        // drop the item in front of you on the ground"; scripts/items.lua cb_drop). The engine's default puts interact on
        // Y (North): moved to X (West) for every player, before and after the saved bindings load (an old file kept Y).
        auto moveInteract = [this] {
            const khy::InputSource north = khy::InputModule::pad(khy::PadButton::North), west = khy::InputModule::pad(khy::PadButton::West);
            for (int p = 0; p < m_input->players(); ++p) {
                khy::InputMap& m = m_input->map(p);
                for (size_t i : m.bindingsFor("interact"))
                    if (m.binding(i).source == north) m.binding(i).source = west;
                // The right stick click steps the cameras (first / close / far, scripts/camera_modes.lua; Kees 2026-12-09
                // 22:01). It once set off C4 and was taken off camera.toggle here; C4 moved to the use button, and Kees
                // 10 Dec found the click did nothing. Put back where a saved bindings file from then lacks it.
                const khy::InputSource rs = khy::InputModule::pad(khy::PadButton::RightStick);
                bool hasRs = false;
                for (size_t i : m.bindingsFor("camera.toggle"))
                    if (m.binding(i).source == rs) hasRs = true;
                if (!hasRs) m.addBinding(khy::InputModule::bind("camera.toggle", rs));
            }
        };
        moveInteract();
        m_input->commitDefaults();
        moveInteract();
        khy::TouchLayoutOptions touch;
        touch.buttons = { "jump", "cb_slap", "interact", "crouch", "cb_stow", "cb_detonate" };
        m_input->setTouchLayout(touch);
    }
    khy::Lobby& l = m_lobby->lobby();
    l.setMaxCpus(0);
    // G153 (Kees 2026-11-29): each player's colours, and player 1's room and mode. The rooms themselves come next;
    // the choice is kept (chaos_lobby.json) and handed to the scripts (hook "CbLobbyStart").
    l.addLookField({ "colour", "Main colour", colourNames(), colourSwatches() });
    l.addLookField({ "trim", "Second colour", colourNames(), colourSwatches() });
    // Kees 9 Dec 20:44 ("I don't see the option to select ... your base model"): each player's body on their own card,
    // male or female (scripts/body_pick.lua draws it, player.setBody)
    l.addLookField({ "body", "Body", { "Male", "Female" }, {} });
    l.addOption({ "room", "Lobby room", { "Site office", "Garage clubhouse", "Treehouse" }, 0, true, {}, {} });
    // Sandbox (Kees 2026-12-06 12:10: "infinitely build stuff and destroy, kill each other... a decision of the players"):
    // nobody wins, there is no clock, and a knocked-down base stands again (scripts/rules.lua); its win and time rows hide.
    l.addOption({ "mode", "Game", { "Quick game", "Sandbox" }, 0, true, {}, [this](int v) {
                     for (const char* id : { "win", "time" })
                         if (khy::Lobby::Option* r = m_lobby->lobby().option(id)) r->visible = v == 0;
                 } });
    // the match setup (Kees's setup screen, scripts/setup.lua, 2026-11-27): the choices live here in the lobby now, and
    // setup.lua hands them to the match scripts (shared.cb.setup) and reloads them when one changes
    // Random: a map made from a seed (scripts/_mapgen.lua); "Roll again" under it makes another
    // Ring (Kees 2026-12-08): four bases round a town in the middle that breaks (_mapgen.lua ringmap, town.lua)
    l.addOption({ "map", "Map", { "Arena", "Map 1", "Random", "Ring" }, 0, true, {}, [this](int v) {
                     if (khy::Lobby::Option* r = m_lobby->lobby().option("reroll")) r->visible = v == 2;
                 } });
    l.addOption({ "reroll", "Random map", { "Roll again" }, 0, false, [this] { ++m_rerolls; }, {} });
    // Teams (Kees 2026-12-09: "the maps should be able to handle from 1 to 4 teams, and it doesn't matter how big or small
    // the map is ... you don't need to tie them together"): how many bases the map is built with, on every map
    // (scripts/_mapgen.lua shared.cb.mapForTeams). 1: your base alone (no CPU rival).
    // up to 8 (G506: the Ring has room for 8 bases, every 45 degrees; the other maps take 4 and leave the rest out)
    l.addOption({ "teams", "Teams", { "1", "2", "3", "4", "5", "6", "7", "8" }, 1, true, {}, {} });
    // Team size (Kees 2026-12-08: "the enemy team should always have the same amount of characters as the main team"):
    // No CPUs, or 1 to 4 on every team in play. The CPU team is the rival and more CPUs; your team is you (and player 2)
    // and CPU buddies up to the same size (scripts/ally.lua). The id stays "rival" (setup.lua; not "cpus": the engine's
    // own CPU row, kept off).
    l.addOption({ "rival", "Team size", { "No CPUs", "1", "2", "3", "4" }, 1, true, {}, {} });
    l.addOption({ "crates", "Crate drops", { "Few", "Normal", "Lots" }, 1, true, {}, {} });
    l.addOption({ "win", "Win when a base is", { "50% down", "75% down", "90% down", "100% down" }, 2, true, {}, {} });
    l.addOption({ "time", "Time limit", { "None", "5 min", "10 min", "15 min" }, 0, true, {}, {} });
    // Kees 2026-12-09: "when you die, you should lose your items ... a setting for in game as well" (scripts/health.lua)
    l.addOption({ "dropdeath", "Drop items on death", { "On", "Off" }, 0, true, {}, {} });
    // G580 (Kees 2026-12-10 22:33: "explosion power ... at least double ... that would be like 100% and then you should be
    // able to lower the percentage ... solely for the base"): how hard blasts break the bases (scripts/items.lua)
    l.addOption({ "blastpower", "Explosion power", { "25%", "50%", "75%", "100%", "125%", "150%" }, 3, true, {}, {} });
    // the other team's colour when no second player picks it (Kees 2026-12-05): Auto (blue, or the next colour free)
    {
        std::vector<std::string> foes{ "Auto" };
        for (const std::string& n : colourNames()) foes.push_back(n);
        l.addOption({ "foes", "Other team's colour", foes, 0, true, {}, {} });
    }
    // a saved lobby keeps every pick as made, the same colour twice too (Kees 2026-12-09: "you cannot pick the same
    // secondary color as the main color which is stupid"); only a fresh install starts on the defaults
    if (!m_lobby->load()) defaultLooks();
    // KHY_OPTION_TEAM_COLOURS=Green,Orange (pictures and tests): player 1's main colour and the "Other team's colour"
    // row, by name, as if picked in the lobby (a clash is moved on by keepTeamsApart like a pick)
    if (const char* tc = khy::dev::env("KHY_OPTION_TEAM_COLOURS"); tc && *tc) {
        khy::Lobby& l = m_lobby->lobby();
        const std::vector<std::string> names = colourNames();
        std::string_view rest(tc);
        for (int part = 0; part < 2 && !rest.empty(); ++part) {
            const size_t comma = rest.find(',');
            const std::string word(rest.substr(0, comma));
            rest = comma == std::string_view::npos ? std::string_view() : rest.substr(comma + 1);
            for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                if (names[static_cast<size_t>(i)].size() != word.size()) continue;
                bool same = true;
                for (size_t k = 0; k < word.size(); ++k) same = same && std::tolower(static_cast<unsigned char>(word[k])) == std::tolower(static_cast<unsigned char>(names[static_cast<size_t>(i)][k]));
                if (!same) continue;
                if (part == 0) { l.setLook(0, 0, i); m_lastMain[0] = i; }
                else if (khy::Lobby::Option* foes = l.option("foes")) foes->value = i + 1;
            }
        }
        keepTeamsApart();
        const auto t = teamPaints();
        khy::log::get(name())->info("team colours (KHY_OPTION_TEAM_COLOURS): red team {}, blue team {}", kPaints[static_cast<size_t>(t[0][0])].name, kPaints[static_cast<size_t>(t[1][0])].name);
    }
    if (khy::Lobby::Option* r = l.option("reroll")) r->visible = l.option("map") && l.option("map")->value == 2; // a kept Random
    m_lobby->setTitle("CHAOS BUDDIES", "Another controller? Press {a} on it to join.");
    l.onJoin = [this](int) {
        m_joinPending = true;
        // Kees 2026-12-10: a player who joins while a match runs plays on player 1's team; joins in the lobby play the other team
        m_joinAtStart = m_lobby->isOpen();
        if (auto* sm = m_app->getModule<khy::ScriptModule>()) sm->vm().callHook("CbLobbyJoined"); // the room shows them
    };
    registerLua();
}

// Player 1 keeps the device they touch first, so the other one can join.
void VersusModule::onInput(const khy::InputEvent& e) {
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

void VersusModule::update(const khy::UpdateContext&) {
    if (m_firstFrame) {
        m_firstFrame = false;
        m_lobby->close(); // no lobby menu: it only takes joins and shows its toasts
        loadLobbyLook();
        // Pause > Main menu (Kees 2026-12-09: "you should like just close out the whole map, like unload the map and load in
        // the scene of the guys again"): the scripts hear CbMainMenu and load the menu scene (setup.lua); the title shows over it.
        if (auto* shell = m_app->getModule<khy::GameShellModule>(); shell && !shell->onMainMenu)
            shell->onMainMenu = [this] {
                if (m_lobby && m_lobby->isOpen()) m_lobby->close();
                if (auto* sm = m_app->getModule<khy::ScriptModule>()) sm->vm().callHook("CbMainMenu");
            };
        // KHY_OPTION_LOBBY_ROOM=0|1|2: that room picked (pictures of each room's look)
        if (const char* r = khy::dev::env("KHY_OPTION_LOBBY_ROOM"))
            if (khy::Lobby::Option* room = m_lobby->lobby().option("room")) room->value = std::clamp(khy::toInt(r), 0, 2);
        if (const char* c = khy::dev::env("KHY_OPTION_COOP"); c && khy::toInt(c) >= 2) m_forcedJoinIn = 30;
        // KHY_OPTION_COOP_AT=<s>: that player 2 comes in s seconds into the match instead, as a join while it runs (player
        // 1's team: the proof of Kees 2026-12-10 "if you join mid-game, you will join in the same team")
        if (const char* at = khy::dev::env("KHY_OPTION_COOP_AT"); at && m_forcedJoinIn > 0) {
            m_forcedJoinIn = std::max(30, khy::toInt(at) * 60);
            m_forcedMidMatch = true;
        }
        // KHY_OPTION_LOBBY=1: the lobby at the start, as Play opens it (pictures); =start: and Start pressed 3 s later
        if (const char* lo = khy::dev::env("KHY_OPTION_LOBBY"); lo && *lo && std::string_view(lo) != "0") {
            // as Play > Quick game does: the title menu goes (it stood under the lobby's big title, BUILD 1280x720 film 2026-12-07)
            if (auto* shell = m_app->getModule<khy::GameShellModule>()) shell->closeMenu();
            openLobby();
            if (std::string_view(lo) == "start") m_lobbyStartIn = 60;
        }
    }
    // One menu look for every room: the yellow Chaos Buddies one (data/lobby.rcss, data/menu.rcss class "site"). Kees
    // 2026-12-09: "the yellow one of Chaos Buddies ... all the other styles, you can just remove it". The room picked
    // still moves the lobby's 3D room (CbLobbyRoom, scripts/lobby_room.lua).
    if (m_lobby->theme() != "site") {
        m_lobby->setTheme("site");
        if (auto* shell = m_app->getModule<khy::GameShellModule>()) shell->setTheme("site"); // the title and pause menu too
    }
    if (const khy::Lobby::Option* room = m_lobby->lobby().option("room")) {
        const int r = std::clamp(room->value, 0, 2);
        if (r != m_roomShown) {
            m_roomShown = r;
            if (m_lobby->isOpen())
                if (auto* sm = m_app->getModule<khy::ScriptModule>()) sm->vm().callHook("CbLobbyRoom", room->choices[static_cast<size_t>(r)]);
        }
    }
    if (m_lobby->isOpen()) keepTeamsApart();
    if (m_lobby->isOpen() && (m_lobby->lobby().takeStart() || (m_lobbyStartIn > 0 && --m_lobbyStartIn == 0))) startFromLobby();
    if (m_forcedJoinIn > 0 && --m_forcedJoinIn == 0) { m_joinPending = true; m_joinAtStart = !m_forcedMidMatch; }
    // while the lobby is up everyone shares its one view of the room; the split comes with Start
    if (m_walkingOut > 0 && --m_walkingOut == 0) khy::log::get(name())->warn("lobby: no walk-out ended in 20 s, the match view comes anyway");
    if (m_joinPending && !in() && !inLobbyView()) {
        m_joinPending = false;
        bringIn();
    }
    // Team colours on the mannequins (DECISIONS D15, TeamColor.h): player 1 red, player 2 blue.
    if (auto* models = m_app->getModule<khy::ModelModule>()) {
        if (!m_tinted1 && m_p1->bodyInstance()) {
            const auto t = teamPaints();
            chaos::paintColours(*models, m_p1->bodyInstance(), paintAt(t[0][0]), paintAt(t[0][1]));
            m_tinted1 = true;
        }
        if (!m_tinted2 && in() && m_p2->bodyInstance()) {
            const auto t = teamPaints();
            const size_t k = m_p2SameTeam ? 0 : 1;
            chaos::paintColours(*models, m_p2->bodyInstance(), paintAt(t[k][0]), paintAt(t[k][1]));
            m_tinted2 = true;
        }
        if (m_fromLobby) paintPlayers();
    }
    updateViews();
}

// G153: the lobby's face and data/lobby.rcss. One look since Kees 2026-12-09 (the yellow one), whatever the room.
bool VersusModule::inLobbyView() const { return m_lobby->isOpen() || m_walkingOut > 0; }

void VersusModule::loadLobbyLook() {
    auto* ui = m_app->getModule<khy::UiModule>();
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!ui || !scripts) return;
    const std::filesystem::path game = scripts->gameFolder();
    ui->loadFont((game / "fonts" / "BlackOpsOne-Regular.ttf").string()); // (the yellow look's one face; Kees 2026-12-09)
    std::string rcss;
    if (khy::datafile::readText(game / "data" / "lobby.rcss", rcss)) m_lobby->setStyle(std::move(rcss));
    else khy::log::get(name())->warn("lobby: no data/lobby.rcss, the lobby keeps the engine's look");
    if (auto* shell = m_app->getModule<khy::GameShellModule>()) {
        std::string menu;
        if (khy::datafile::readText(game / "data" / "menu.rcss", menu)) shell->setStyle(std::move(menu));
        // G589 (Kees 2026-12-10 22:50): in a match Select holds the scoreboard (scripts/scoreboard.lua); Start pauses.
        // In the lobby Select still opens the menu (the lobby's Start starts the game).
        shell->selectIsTheGames = [this] { return !(m_lobby && m_lobby->isOpen()); };
    }
}

// Player 1's and 2's colours when never picked (Lobby starts seat s on choice s of every field): the team colour on grey.
// Only when no saved lobby was read, once: run again on every open, it took a picked red on red (seat 0) or blue on blue
// (seat 1) for "never picked" and put the grey back (Kees 2026-12-09). Done when the lobby is made, before the scripts
// read the colours: done only when it opened (the first frame), a
// fresh install's first Quick game saw the colours change under it and built the whole field again (CB load time
// 2026-12-07, PC n93: the field built twice).
void VersusModule::defaultLooks() {
    khy::Lobby& l = m_lobby->lobby();
    for (int s = 0; s < 2; ++s) {
        const std::vector<int>& look = l.seat(s).look;
        if (look.size() >= 2 && look[0] == s && look[1] == s) {
            l.setLook(s, 0, s == 0 ? 0 : 1);
            l.setLook(s, 1, 9);
            l.setLook(s, 2, 0); // male until picked (a new field starts each seat on a different choice)
        }
    }
}

void VersusModule::openLobby() {
    if (!m_lobby) return;
    // player 2's default colours are blue on grey (seat 1), player 1's red on grey (seat 0)
    khy::Lobby& l = m_lobby->lobby();
    m_lobby->open();
    // the match HUD steps aside while the lobby card is up (hud.lua listens)
    if (auto* sm = m_app->getModule<khy::ScriptModule>()) {
        const khy::Lobby::Option* room = l.option("room");
        sm->vm().callHook("CbLobbyOpen", room && !room->choices.empty() ? room->choices[static_cast<size_t>(room->value)] : std::string());
    }
    khy::log::get(name())->info("lobby: open (Quick game)");
}

void VersusModule::startFromLobby() {
    khy::Lobby& l = m_lobby->lobby();
    m_lobby->close();
    m_lobby->save();
    m_fromLobby = true;
    m_walkingOut = 20 * 60; // the room's walk-out (scripts/lobby_room.lua) ends it with cblobby.done(); 20 s at most
    if (l.joinedSeats().size() >= 2 && !in()) { m_joinPending = true; m_joinAtStart = true; }
    const khy::Lobby::Option* room = l.option("room");
    const khy::Lobby::Option* mode = l.option("mode");
    const std::string roomName = room && !room->choices.empty() ? room->choices[static_cast<size_t>(room->value)] : "";
    const std::string modeName = mode && !mode->choices.empty() ? mode->choices[static_cast<size_t>(mode->value)] : "";
    khy::log::get(name())->info("lobby: start, {} player(s), room {}, {}", l.joinedSeats().size(), roomName, modeName);
    if (auto* s = m_app->getModule<khy::ScriptModule>()) s->vm().callHook("CbLobbyStart", roomName, modeName);
}

// Each player in their team's colours (Kees 2026-12-05: a team wears the team's colours; player 1's team is the colours
// player 1 picked, player 2 plays the other team).
void VersusModule::paintPlayers() {
    auto* models = m_app->getModule<khy::ModelModule>();
    if (!models) return;
    const auto t = teamPaints();
    if (m_p1->bodyInstance()) paintColours(*models, m_p1->bodyInstance(), paintAt(t[0][0]), paintAt(t[0][1]));
    const size_t k = m_p2SameTeam ? 0 : 1;
    if (in() && m_p2->bodyInstance()) paintColours(*models, m_p2->bodyInstance(), paintAt(t[k][0]), paintAt(t[k][1]));
}

void VersusModule::teamColours(int team, glm::vec3& main, glm::vec3& trim) const {
    const auto t = teamPaints();
    const auto& c = t[static_cast<size_t>(std::clamp(team, 0, kMaxTeams - 1))];
    main = paintAt(c[0]);
    trim = paintAt(c[1]);
}

std::array<std::array<int, 2>, VersusModule::kMaxTeams> VersusModule::teamPaints() const {
    std::array<std::array<int, 2>, kMaxTeams> t{ { { kRed, kGrey }, { kBlue, kGrey }, { kGreen, kGrey }, { kYellow, kGrey },
                                                   { kOrange, kGrey }, { kPurple, kGrey }, { kPink, kGrey }, { kTeal, kGrey } } };
    khy::Lobby& l = m_lobby->lobby();
    const std::vector<int> seats = l.joinedSeats();
    auto lookOf = [&](int seat, std::array<int, 2>& out) {
        const std::vector<int>& look = l.seat(seat).look;
        if (look.size() >= 2) out = { std::clamp(look[0], 0, kPaintCount - 1), std::clamp(look[1], 0, kPaintCount - 1) };
    };
    lookOf(seats.empty() ? 0 : seats[0], t[0]);
    if (seats.size() >= 2) lookOf(seats[1], t[1]);
    else if (const khy::Lobby::Option* foes = l.option("foes"); foes && foes->value > 0) t[1][0] = std::clamp(foes->value - 1, 0, kPaintCount - 1);
    // no two teams the same main colour: a later team moves on to the next free one (red's own pick always stands)
    for (size_t i = 1; i < t.size(); ++i) {
        auto taken = [&](int c) {
            for (size_t j = 0; j < i; ++j) if (t[j][0] == c) return true;
            return false;
        };
        for (int n = 0; n < kPaintCount && taken(t[i][0]); ++n) t[i][0] = (t[i][0] + 1) % kPaintCount;
    }
    return t;
}

void VersusModule::keepTeamsApart() {
    khy::Lobby& l = m_lobby->lobby();
    const std::vector<int> seats = l.joinedSeats();
    auto mainOf = [&](int seat) {
        const std::vector<int>& look = l.seat(seat).look;
        return look.empty() ? -1 : look[0];
    };
    const int s0 = seats.empty() ? 0 : seats[0];
    const int m0 = mainOf(s0);
    // a second player picks the other team's colours themselves: the row is only there without one
    if (khy::Lobby::Option* foes = l.option("foes")) foes->visible = seats.size() < 2;
    // which way a pick moved (Right = +1): it steps on past the colour the other team has
    auto stepPast = [&](int now, int was, int other) {
        if (now != other) return now;
        const int dir = (was >= 0 && ((now - was + kPaintCount) % kPaintCount) > kPaintCount / 2) ? -1 : 1;
        return (now + dir + kPaintCount) % kPaintCount;
    };
    if (seats.size() >= 2) {
        const int s1 = seats[1];
        const int m1 = mainOf(s1);
        if (m0 >= 0 && m0 == m1) {
            if (m0 != m_lastMain[0] && m1 == m_lastMain[1]) l.setLook(s0, 0, stepPast(m0, m_lastMain[0], m1)); // player 1 moved onto it
            else l.setLook(s1, 0, stepPast(m1, m_lastMain[1], m0));
        }
        m_lastMain = { mainOf(s0), mainOf(s1) };
    } else if (khy::Lobby::Option* foes = l.option("foes"); foes && foes->value > 0 && foes->value - 1 == m0) {
        const int was = m_lastFoes > 0 ? m_lastFoes - 1 : -1;
        if (m0 != m_lastMain[0] && foes->value == m_lastFoes) l.setLook(s0, 0, stepPast(m0, m_lastMain[0], foes->value - 1));
        else foes->value = stepPast(foes->value - 1, was, m0) + 1;
        m_lastMain[0] = mainOf(s0);
    } else {
        m_lastMain[0] = m0;
    }
    if (const khy::Lobby::Option* foes = l.option("foes")) m_lastFoes = foes->value;
}

void VersusModule::bringIn() {
    khy::Lobby& l = m_lobby->lobby();
    const std::vector<int> seats = l.joinedSeats();
    if (seats.size() >= 2) {
        m_lobby->applyInput();
        m_p2->inputPlayer = std::max(1, m_lobby->playerOf(seats[1]));
    } else {
        // KHY_OPTION_COOP=2 with no second controller: a player 2 that stands still (pictures).
        m_input->setPlayers(2);
        m_input->assignDevices(1, { khy::Lobby::kNoDevice });
        m_p2->inputPlayer = 1;
    }
    // Next to player 1 for one frame: the scripts put them at the blue spawn
    // (hook "CbPlayerJoined", scripts/arena.lua).
    m_p2SameTeam = !m_joinAtStart;
    m_joinAtStart = false;
    m_tinted2 = false;
    m_p2->start(m_p1->position() + glm::vec3(0.0f, 0.1f, 1.5f), 0.0f);
    khy::log::get(name())->info("versus: player 2 joined (input player {}): split screen, {}", m_p2->inputPlayer,
        m_p2SameTeam ? "player 1's team (joined mid-match)" : "the other team");
    if (auto* s = m_app->getModule<khy::ScriptModule>()) s->vm().callHook("CbPlayerJoined", 2, m_p2SameTeam);
}

void VersusModule::updateViews() {
    std::vector<khy::Application::View>& views = m_app->views();
    if (!in() || inLobbyView()) {
        if (!views.empty()) views.clear();
        return;
    }
    const std::vector<khy::ViewRect> rects = khy::splitScreen(2, !m_stacked);
    views.resize(2);
    views[0].camera = m_p1->camera();
    views[0].rect = rects[0];
    views[1].camera = m_p2->camera();
    views[1].rect = rects[1];
}

void VersusModule::registerLua() {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    // cblobby.seats() -> {{main = Vec, trim = Vec}, ...}: each joined player's colours in the lobby, in seat order
    // (scripts/lobby_room.lua dresses the mannequins in the room with them)
    vm.registerFunction("cblobby", "seats", [this](lua_State* L) {
        khy::Lobby& l = m_lobby->lobby();
        const std::vector<int> seats = l.joinedSeats();
        const auto teams = teamPaints(); // (a seat wears its team's colours: seat 1 the first team, seat 2 the other)
        lua_createtable(L, static_cast<int>(seats.size()), 0);
        for (size_t i = 0; i < seats.size(); ++i) {
            const std::array<int, 2>& c = teams[std::min<size_t>(i, 1)];
            lua_createtable(L, 0, 3);
            khy::ScriptVM::pushVec3(L, paintAt(c[0]));
            lua_setfield(L, -2, "main");
            khy::ScriptVM::pushVec3(L, paintAt(c[1]));
            lua_setfield(L, -2, "trim");
            // the body picked on that player's card (look field 2): "male" or "female"
            const std::vector<int>& look = l.seat(seats[i]).look;
            lua_pushstring(L, look.size() >= 3 && look[2] == 1 ? "female" : "male");
            lua_setfield(L, -2, "body");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // cblobby.teams() -> {red = {main = Vec, trim = Vec, name = "Red", index = 0, trimIndex = 9}, blue = ..., green, yellow}:
    // each team's colours (teamPaints: player 1's picks for red, player 2's or the "Other team" row for blue, never two
    // the same). scripts/_colours.lua hands them to the bases, the HUD, the rival and the allies.
    vm.registerFunction("cblobby", "teams", [this](lua_State* L) {
        const auto t = teamPaints();
        // (the level's team words: scripts/_colours.lua, _mapgen.lua TEAM_ORDER)
        static const char* const kIds[kMaxTeams] = { "red", "blue", "green", "yellow", "orange", "purple", "pink", "teal" };
        lua_createtable(L, 0, kMaxTeams);
        for (size_t i = 0; i < t.size(); ++i) {
            lua_createtable(L, 0, 5);
            khy::ScriptVM::pushVec3(L, paintAt(t[i][0]));
            lua_setfield(L, -2, "main");
            khy::ScriptVM::pushVec3(L, paintAt(t[i][1]));
            lua_setfield(L, -2, "trim");
            lua_pushstring(L, kPaints[static_cast<size_t>(t[i][0])].name);
            lua_setfield(L, -2, "name");
            lua_pushinteger(L, t[i][0]);
            lua_setfield(L, -2, "index");
            lua_pushinteger(L, t[i][1]);
            lua_setfield(L, -2, "trimIndex");
            lua_setfield(L, -2, kIds[i]);
        }
        return 1;
    });
    // cblobby.options() -> {room = 0, map = 0, rival = 1, ...}: each lobby row's choice (from 0), for setup.lua
    vm.registerFunction("cblobby", "options", [this](lua_State* L) {
        khy::Lobby& l = m_lobby->lobby();
        lua_createtable(L, 0, 9);
        for (const char* id : { "room", "mode", "map", "teams", "rival", "crates", "win", "time", "foes" }) {
            if (const khy::Lobby::Option* o = l.option(id)) {
                lua_pushinteger(L, o->value);
                lua_setfield(L, -2, id);
            }
        }
        return 1;
    });
    // cblobby.set(id, value): picks a lobby row's choice (from 0) as the arrows do, for tests and proofs
    // (KHY_OPTION_PROOF=lobbylive); its change callback runs (the Game row hides Win and Time in Sandbox)
    vm.registerFunction("cblobby", "set", [this](lua_State* L) {
        khy::Lobby::Option* o = m_lobby->lobby().option(luaL_checkstring(L, 1));
        if (!o) return luaL_error(L, "cblobby.set: no lobby row '%s'", lua_tostring(L, 1));
        const int v = int(luaL_checkinteger(L, 2));
        if (v < 0 || v >= int(o->choices.size())) return luaL_error(L, "cblobby.set: '%s' has %d choices", lua_tostring(L, 1), int(o->choices.size()));
        o->value = v;
        if (o->onChange) o->onChange(v);
        return 0;
    });
    // cblobby.rerolls() -> how many times "Roll again" was pressed (setup.lua: a change rolls the Random map again)
    vm.registerFunction("cblobby", "rerolls", [this](lua_State* L) {
        lua_pushinteger(L, m_rerolls);
        return 1;
    });
    // cblobby.isOpen() -> true while the lobby card is up (a script loaded again then shows the room at once)
    vm.registerFunction("cblobby", "isOpen", [this](lua_State* L) {
        lua_pushboolean(L, m_lobby->isOpen());
        return 1;
    });
    // cblobby.room() -> the lobby room picked ("Site office", ...)
    vm.registerFunction("cblobby", "room", [this](lua_State* L) {
        const khy::Lobby::Option* room = m_lobby->lobby().option("room");
        const std::string name = room && !room->choices.empty() ? room->choices[static_cast<size_t>(room->value)] : std::string();
        lua_pushstring(L, name.c_str());
        return 1;
    });
    // cblobby.open(): the lobby again (the win screen's "Back to the lobby")
    vm.registerFunction("cblobby", "open", [this](lua_State*) {
        openLobby();
        return 0;
    });
    // Walking about in the lobby room (engine LobbyModule roam; scripts/lobby_play.lua moves the bodies). i: the
    // joined player, from 1, as in cblobby.seats().
    // cblobby.roamAllowed(on): Y / Tab toggles a player between the menu and their body (lobby_room.lua turns it on)
    vm.registerFunction("cblobby", "roamAllowed", [this](lua_State* L) {
        m_lobby->setRoamAllowed(lua_toboolean(L, 1) != 0);
        return 0;
    });
    auto seatAt = [this](lua_State* L) {
        const std::vector<int> seats = m_lobby->lobby().joinedSeats();
        const lua_Integer i = luaL_optinteger(L, 1, 1);
        return i >= 1 && i <= static_cast<lua_Integer>(seats.size()) ? seats[static_cast<size_t>(i - 1)] : -1;
    };
    // cblobby.roaming(i) -> whether player i walks about now
    vm.registerFunction("cblobby", "roaming", [this, seatAt](lua_State* L) {
        lua_pushboolean(L, m_lobby->roaming(seatAt(L)));
        return 1;
    });
    // cblobby.move(i) -> x, y: player i's walk stick (-1..1; y forward, away from the camera)
    vm.registerFunction("cblobby", "move", [this, seatAt](lua_State* L) {
        const glm::vec2 m = m_lobby->roamMove(seatAt(L));
        lua_pushnumber(L, m.x);
        lua_pushnumber(L, m.y);
        return 2;
    });
    // cblobby.act(i) -> true once per press of player i's act button (A / F / Space) while walking
    vm.registerFunction("cblobby", "act", [this, seatAt](lua_State* L) {
        lua_pushboolean(L, m_lobby->takeRoamAction(seatAt(L)));
        return 1;
    });
    // cblobby.done(): the walk out of the lobby room is over: the match's own view (and split screen) from now
    vm.registerFunction("cblobby", "done", [this](lua_State*) {
        m_walkingOut = 0;
        return 0;
    });
    vm.registerFunction("p2", "joined", [this](lua_State* L) {
        lua_pushboolean(L, in());
        return 1;
    });
    vm.registerFunction("p2", "position", [this](lua_State* L) {
        if (!in()) return 0;
        khy::ScriptVM::pushVec3(L, m_p2->position());
        return 1;
    });
    vm.registerFunction("p2", "facing", [this](lua_State* L) {
        if (!in()) return 0;
        khy::ScriptVM::pushVec3(L, m_p2->facing());
        return 1;
    });
    // p2.teleport(pos [, facing])
    vm.registerFunction("p2", "teleport", [this](lua_State* L) {
        if (!in()) return 0;
        m_p2->teleport(khy::ScriptVM::toVec3(L, 1, m_p2->position()));
        m_p2->face(khy::ScriptVM::toVec3(L, 2, glm::vec3(NAN)));
        return 0;
    });
    // p2.push(velocity): as player.push, for player 2
    vm.registerFunction("p2", "push", [this](lua_State* L) {
        if (!in() || !m_p2->locomotion()) return 0;
        m_p2->locomotion()->push(khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f)));
        return 0;
    });
    auto map = [this]() -> const khy::InputMap* {
        const int p = m_p2->inputPlayer;
        if (!in() || p >= m_input->players()) return nullptr;
        return &m_input->map(p);
    };
    vm.registerFunction("p2", "pressed", [map](lua_State* L) {
        const char* action = luaL_checkstring(L, 1);
        const khy::InputMap* m = map();
        lua_pushboolean(L, m && m->pressed(action));
        return 1;
    });
    vm.registerFunction("p2", "held", [map](lua_State* L) {
        const char* action = luaL_checkstring(L, 1);
        const khy::InputMap* m = map();
        lua_pushboolean(L, m && m->held(action));
        return 1;
    });
    // p2.hold(model [, low]) / p2.hold(nil)
    vm.registerFunction("p2", "hold", [this](lua_State* L) {
        if (!in()) {
            lua_pushboolean(L, false);
            return 1;
        }
        const auto model = lua_isnoneornil(L, 1) ? khy::ModelModule::ModelId(0)
                                                 : static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1));
        const bool low = lua_toboolean(L, 2) != 0; // held at the side, arm hanging (player.hold {low})
        lua_pushboolean(L, m_p2->hold(model, 0.25f, 0.02f, std::nullopt, low));
        return 1;
    });
    // p2.holdAdjust(16 numbers | nil): as player.holdAdjust
    vm.registerFunction("p2", "holdAdjust", [this](lua_State* L) {
        if (!in()) return 0;
        glm::mat4 m(1.0f);
        if (lua_istable(L, 1)) {
            for (int i = 0; i < 16; ++i) {
                lua_rawgeti(L, 1, i + 1);
                const lua_Number v = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(v)) return luaL_error(L, "p2.holdAdjust: 16 numbers");
                m[i / 4][i % 4] = static_cast<float>(v);
            }
        }
        m_p2->holdAdjust(m);
        return 0;
    });
    // p2.carry(size [, color]) / p2.carry(nil) / p2.carry() -> centre: as player.carry
    vm.registerFunction("p2", "carry", [this](lua_State* L) {
        if (!in()) return 0;
        if (lua_gettop(L) == 0) {
            if (m_p2->carrying() <= 0.0f) return 0;
            khy::ScriptVM::pushVec3(L, m_p2->carryCentre());
            return 1;
        }
        if (lua_isnil(L, 1)) m_p2->carry(0.0f);
        else m_p2->carry(float(luaL_checknumber(L, 1)), khy::ScriptVM::toVec3(L, 2, glm::vec3(0.78f, 0.3f, 0.22f)), lua_isnoneornil(L, 3) || lua_toboolean(L, 3));
        return 0;
    });
    vm.registerFunction("p2", "grip", [this](lua_State* L) {
        const char* g = m_p2->gripState();
        if (!g) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushstring(L, g);
        lua_pushnumber(L, lua_Number(m_p2->gripEdge()));
        return 2;
    });
    // p2.jumpCharge() -> load, kind (as player.jumpCharge): player 2's own charge bar (Kees 10 Dec 17:01: "the second
    // player did not have the loading bar for the jump")
    vm.registerFunction("p2", "jumpCharge", [this](lua_State* L) {
        float load = 0.0f;
        const char* kind = nullptr;
        if (!m_p2->jumpCharge(load, kind)) return 0;
        lua_pushnumber(L, load);
        lua_pushstring(L, kind);
        return 2;
    });
    // p2.slide() -> "slide" | "slidejump" | nil (as player.slide)
    vm.registerFunction("p2", "slide", [this](lua_State* L) {
        const char* s = m_p2->slideState();
        if (s) lua_pushstring(L, s);
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("p2", "loseGrip", [this](lua_State* L) {
        lua_pushboolean(L, m_p2->loseGrip());
        return 1;
    });
    vm.registerFunction("p2", "down", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_p2->setDown(lua_toboolean(L, 1));
        lua_pushboolean(L, m_p2->down());
        return 1;
    });
    vm.registerFunction("p2", "body", [this](lua_State* L) {
        const auto id = m_p2->bodyInstance();
        if (id) lua_pushinteger(L, static_cast<lua_Integer>(id));
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("p2", "speedScale", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_p2->setSpeedScale(float(luaL_checknumber(L, 1)));
        if (lua_istable(L, 2)) { // {sprint = false}: as player.speedScale (G564)
            lua_getfield(L, 2, "sprint");
            if (lua_isboolean(L, -1)) m_p2->setSprintAllowed(lua_toboolean(L, -1) != 0);
            lua_pop(L, 1);
        }
        lua_pushnumber(L, lua_Number(m_p2->speedScale()));
        return 1;
    });
    // p2.still([on]) -> on: as player.still (the shop menu has their pad)
    vm.registerFunction("p2", "still", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_p2->setControlsTaken(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, m_p2->controlsTaken());
        return 1;
    });
    // p2.reach(pos, {hand = "left"|"right", hold = 0.6}) -> true: as player.reach
    vm.registerFunction("p2", "reach", [this](lua_State* L) {
        const glm::vec3 at = khy::ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return luaL_error(L, "p2.reach: pos must be a Vec");
        int hand = -1;
        float holdFor = 0.6f, weight = -1.0f;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "hand");
            if (const char* h = lua_tostring(L, -1)) hand = std::string(h) == "left" ? 0 : (std::string(h) == "right" ? 1 : -1);
            lua_pop(L, 1);
            holdFor = khy::ScriptVM::fieldNumber(L, 2, "hold", holdFor);
            weight = khy::ScriptVM::fieldNumber(L, 2, "weight", weight);
        }
        if (!std::isfinite(weight)) return luaL_error(L, "p2.reach: weight must be 0..1");
        lua_pushboolean(L, in() && m_p2->reach(at, hand, std::isfinite(holdFor) ? holdFor : 0.6f, weight));
        return 1;
    });
    // p2.strike({clips...} [, {rate, mirror, hitAt, mask, face}]) -> true when a clip played
    vm.registerFunction("p2", "strike", [this](lua_State* L) {
        std::vector<std::string> clips;
        if (lua_istable(L, 1)) {
            for (lua_Integer i = 1; i <= 16; ++i) {
                lua_rawgeti(L, 1, i);
                if (lua_type(L, -1) == LUA_TSTRING) clips.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        } else if (lua_type(L, 1) == LUA_TSTRING) {
            clips.emplace_back(lua_tostring(L, 1));
        }
        const float rate = lua_istable(L, 2) ? khy::ScriptVM::fieldNumber(L, 2, "rate", 1.0f) : 1.0f;
        const float hitAt = lua_istable(L, 2) ? std::max(0.0f, khy::ScriptVM::fieldNumber(L, 2, "hitAt", 0.0f)) : 0.0f;
        const bool mirror = lua_istable(L, 2) && khy::ScriptVM::fieldBool(L, 2, "mirror", false);
        std::vector<std::string> mask;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "mask");
            if (lua_istable(L, -1))
                for (lua_Integer i = 1; i <= 16; ++i) {
                    lua_rawgeti(L, -1, i);
                    if (lua_type(L, -1) == LUA_TSTRING) mask.emplace_back(lua_tostring(L, -1));
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
        }
        if (in() && lua_istable(L, 2)) { // face = a direction: the body turns to it (a strike at the crosshair)
            lua_getfield(L, 2, "face");
            const bool hasFace = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (hasFace) m_p2->faceFor(khy::ScriptVM::fieldVec3(L, 2, "face", glm::vec3(0.0f)), 0.35f);
        }
        lua_pushboolean(L, in() && m_p2->strike(clips, rate, mirror, hitAt, mask));
        return 1;
    });
    // p2.windup({clips...}, windBack [, {twist, mirror, mask}]) -> true: player 2's charged wind-up (as player.windup)
    vm.registerFunction("p2", "windup", [this](lua_State* L) {
        std::vector<std::string> clips;
        if (lua_istable(L, 1)) {
            for (lua_Integer i = 1; i <= 16; ++i) {
                lua_rawgeti(L, 1, i);
                if (lua_type(L, -1) == LUA_TSTRING) clips.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        } else if (lua_type(L, 1) == LUA_TSTRING) {
            clips.emplace_back(lua_tostring(L, 1));
        }
        const float w = static_cast<float>(luaL_checknumber(L, 2));
        const float twist = lua_istable(L, 3) ? khy::ScriptVM::fieldNumber(L, 3, "twist", 0.0f) : 0.0f;
        const bool mirror = lua_istable(L, 3) && khy::ScriptVM::fieldBool(L, 3, "mirror", false);
        std::vector<std::string> mask;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "mask");
            if (lua_istable(L, -1))
                for (lua_Integer i = 1; i <= 16; ++i) {
                    lua_rawgeti(L, -1, i);
                    if (lua_type(L, -1) == LUA_TSTRING) mask.emplace_back(lua_tostring(L, -1));
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
        }
        if (!std::isfinite(w) || !std::isfinite(twist)) return luaL_error(L, "p2.windup: windBack 0..1 and twist in degrees");
        lua_pushboolean(L, in() && m_p2->windup(clips, w, twist, mirror, mask));
        return 1;
    });
    // p2.aim(on): player 2 aims over the shoulder (as player.aim)
    vm.registerFunction("p2", "aim", [this](lua_State* L) {
        if (in()) m_p2->setAim(lua_toboolean(L, 1) != 0);
        return 0;
    });
    // p2.camera() -> position, forward
    vm.registerFunction("p2", "camera", [this](lua_State* L) {
        if (!in()) return 0;
        const khy::Camera& c = m_p2->camera();
        khy::ScriptVM::pushVec3(L, c.position);
        const glm::vec3 d = c.target - c.position;
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        khy::ScriptVM::pushVec3(L, len > 1e-5f ? d / len : glm::vec3(0.0f, 0.0f, -1.0f));
        return 2;
    });
}

void VersusModule::shutdown() {
    if (m_app) m_app->views().clear();
}

} // namespace chaos
