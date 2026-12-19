#include "TennisModule.h"
#include "khy/Parse.h"

#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/SphereImpostors.h"
#include "khy/TaskPool.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/modules/RigidBodyModule.h"


#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <numeric>
#include <system_error>
#include <typeindex>

namespace tennis {

namespace {

float envFloat(const char* name, float fallback) {
    const char* v = khy::dev::env(name);
    return v && *v ? static_cast<float>(khy::toDouble(v)) : fallback;
}
bool envOn(const char* name) { return khy::dev::flag(name); }

} // namespace

TennisModule::TennisModule() = default;
TennisModule::~TennisModule() = default;

std::vector<khy::ModuleDependency> TennisModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the people, the fences and the stands (Jolt)" },
             { std::type_index(typeid(khy::PhysicsModule)), true, "the FEMFX rubber balls" },
             { std::type_index(typeid(khy::InputModule)), true, "the controls, rebindable" },
             { std::type_index(typeid(khy::ModelModule)), false, "the players' animated bodies" },
             { std::type_index(typeid(khy::LobbyModule)), false, "the start menu: players join, CPU players" },
             { std::type_index(typeid(khy::NetModule)), false, "the sport center online" } };
}

void TennisModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_physics = app.getModule<khy::PhysicsModule>();
    m_input = app.getModule<khy::InputModule>();
    m_models = app.getModule<khy::ModelModule>();
    m_lobby = app.getModule<khy::LobbyModule>();
    m_net = app.getModule<khy::NetModule>();
    m_interact = app.getModule<khy::InteractionModule>();
    if (m_interact)
        m_interact->setPlayerSource([this](khy::Interactables::Player& p) {
            // The first person walking the sport center here (task 208's prompt and outline at the gates).
            for (const Walker& w : m_walkers)
                if (!w.cpu && !w.remote && !w.gone && w.playing < 0 && w.body && w.input == 0) {
                    p.feet = m_rigid->world().characterPosition(w.body);
                    p.facing = w.facing;
                    return true;
                }
            return false;
        });

    m_allBots = envOn("KHY_TENNIS_BOTS");
    m_doubles = envOn("KHY_TENNIS_DOUBLES");
    m_ballTest = envOn("KHY_TENNIS_BALLTEST");
    m_level = static_cast<int>(envFloat("KHY_TENNIS_LEVEL", 1.0f));
    m_seed = static_cast<uint32_t>(envFloat("KHY_TENNIS_SEED", 1.0f));
    m_quitAfter = envFloat("KHY_TENNIS_QUIT", -1.0f);
    m_swingLog = khy::dev::flag("KHY_TENNIS_SWINGLOG");
    if (const char* lie = khy::dev::env("KHY_TENNIS_LIE")) m_lieSearch = !(lie[0] == '0' && lie[1] == '\0'); // task 199b, for before/after films
    m_timing.on = khy::dev::flag("KHY_TENNIS_TIMING");
    m_timing.hash = khy::dev::flag("KHY_TENNIS_HASH");
    {
        int threads = app.resourceBudget().workerThreads;
        if (const char* t = khy::dev::env("KHY_TENNIS_THREADS"); t && *t) threads = khy::toInt(t);
        m_bodyPool = std::make_unique<khy::TaskPool>(std::max(1, threads));
    }
    if (const char* d = khy::dev::env("KHY_TENNIS_POSEDUMP"); d && std::strchr(d, ',')) {
        m_timing.dumpAt = khy::toInt(d);
        m_timing.dumpFile = std::strchr(d, ',') + 1;
    }
    if (const char* r = khy::dev::env("KHY_TENNIS_REPLAYS")) m_replays = std::string(r) != "0";
    m_closeUp = static_cast<int>(envFloat("KHY_TENNIS_CLOSEUP", -1.0f));
    m_closeUpDistance = envFloat("KHY_TENNIS_CLOSEUP_DISTANCE", 3.8f);
    if (const char* pose = khy::dev::env("KHY_TENNIS_POSE")) m_poseTest = pose;
    m_stringTest = khy::dev::env("KHY_TENNIS_STRINGTEST") != nullptr;
    m_autoplay = envOn("KHY_TENNIS_AUTOPLAY");
    if (const char* shot = khy::dev::env("KHY_TENNIS_SHOT")) m_shot = shot;
    if (envOn("KHY_TENNIS_CENTER")) m_where = 1;
    m_crowd = static_cast<int>(envFloat("KHY_TENNIS_CROWD", static_cast<float>(m_crowd)));

    const char* base = khy::runtimeBasePath();
    const std::filesystem::path tex = std::filesystem::path(base ? base : "") / "textures" / "tennis_ball.png";
    std::error_code ec;
    if (std::filesystem::exists(tex, ec)) m_ballTexture = tex.string();

    app.camera().farPlane = 400.0f;
    app.camera().fovDegrees = kViewFovDegrees;
    defineControls();
    m_rig = std::make_unique<Rig>(app);
    if (m_models) {
        m_rig->load(*m_models);
        m_rig->loadRacket(*m_models);
        m_rig->setPhysics(m_physics);
    }
    buildWorld();
    // The panel (F3 / the pad's View button): the net and the swings (task 199).
    if (auto* panel = app.getModule<khy::DemoPanelModule>()) {
        auto& s = panel->section("Court and swings");
        NetLook& net = netLook();
        s.slider("Net give", &net.stiffness, 30.0f, 90.0f, "%.0f (lower: deeper pocket)");
        s.slider("Net mesh", &net.mesh, 0.045f, 0.15f, "%.3f m", [this] { rebuildNets(); });
        s.slider("Net wobble", &net.wobble, 10.0f, 50.0f, "%.0f");
        s.toggle("Eyes on the ball", &m_eyesOnBall);
        s.text([this] { return m_lastContact; });
        panel->setState(khy::DemoPanelModule::State::Collapsed); // a game first: the title shows how to open it
    }
    buildHud();
    setupLobby();
    setupBench();
    setupNet();
    if (m_ballTest) {
        khy::log::get(name())->info("ball test: test shots at the net, the court and the fence (KHY_TENNIS_BALLTEST)");
        if (m_lobby) m_lobby->close();
        m_inMenu = false;
    } else if (!m_inMenu && !waitsOnline()) {
        startLocalMatch();
    }
}

void TennisModule::defineControls() {
    using IM = khy::InputModule;
    m_input->setPlayers(4);
    for (int p = 0; p < 4; ++p) {
        khy::InputMap& in = m_input->map(p);
        khy::InputModule::defineCharacterActions(in);
        // Tennis needs the move stick, the camera stick, the shot buttons and
        // push to talk, nothing else.
        for (const char* a : { "jump", "sprint", "walk", "crouch", "fire", "aim", "interact", "camera.toggle", "camera.zoom", "look", "voice.talk" })
            in.clearBindings(a);
        in.addBinding(IM::bind("voice.talk", IM::key(khy::Key::V))); // B is a shot on the pad; keep one talk key everywhere
        in.addBinding(IM::bind("voice.talk", IM::pad(khy::PadButton::LeftShoulder)));
        in.defineAction({ "tennis.topspin", "Topspin (the all-round shot)", "Shots", "game" });
        in.defineAction({ "tennis.flat", "Flat (hard and fast)", "Shots", "game" });
        in.defineAction({ "tennis.slice", "Slice (low and slow)", "Shots", "game" });
        in.defineAction({ "tennis.lob", "Lob (over their head)", "Shots", "game" });
        in.defineAction({ "tennis.menu", "Back to the menu", "Game", "game" });
        in.defineAction({ "panels", "Developer panels", "Game", "game" });
        in.addBinding(IM::bind("tennis.topspin", IM::key(khy::Key::Space)));
        in.addBinding(IM::bind("tennis.topspin", IM::mouse(khy::MouseButton::Left)));
        in.addBinding(IM::bind("tennis.flat", IM::key(khy::Key::J)));
        in.addBinding(IM::bind("tennis.slice", IM::key(khy::Key::K)));
        in.addBinding(IM::bind("tennis.slice", IM::mouse(khy::MouseButton::Right)));
        in.addBinding(IM::bind("tennis.lob", IM::key(khy::Key::L)));
        // Esc and Select are the pause menu (khy::GameShellModule), whose Main
        // menu does the same; M stays a keyboard shortcut.
        in.addBinding(IM::bind("tennis.menu", IM::key(khy::Key::M)));
        in.addBinding(IM::bind("panels", IM::key(khy::Key::F1)));
        in.addBinding(IM::bind("tennis.topspin", IM::pad(khy::PadButton::South)));
        in.addBinding(IM::bind("tennis.flat", IM::pad(khy::PadButton::West)));
        in.addBinding(IM::bind("tennis.slice", IM::pad(khy::PadButton::East)));
        in.addBinding(IM::bind("tennis.lob", IM::pad(khy::PadButton::North)));
    }
    m_input->commitDefaults();
    if (auto* shell = m_app->getModule<khy::GameShellModule>()) {
        shell->onMainMenu = [this] { leaveToMenu(); };
        shell->addPauseItem("Leave the court (a walkover)", [this] { leaveCenterMatch(0); },
                            [this] { return m_inCenter && !netClient() && inCenterMatch(0); });
        shell->addPauseItem("Watch the last shot slowly", [this, shell] {
                                shell->closeMenu();
                                replayLastShot();
                            },
                            [this] { return lastShotMatch() != nullptr; });
    }
}

// The menu button (M, or the pause menu's Main menu): back to the start
// menu; a client's leaves the online game.
void TennisModule::leaveToMenu() {
    if (netClient()) {
        m_wasOnline = false; // on purpose: no "left" toast
        m_net->leave();
    }
    if (!m_inMenu) backToMenu();
}

// In the sport center: the player on input map `input` walks off their
// court (the other side wins the match). False when they aren't playing.
bool TennisModule::leaveCenterMatch(int input) {
    for (size_t mi = 0; mi < m_matches.size(); ++mi)
        for (int idx : m_matches[mi]->players)
            if (player(idx).walker >= 0 && player(idx).input == input) {
                endCenterMatch(mi, player(idx).team);
                return true;
            }
    return false;
}

bool TennisModule::inCenterMatch(int input) const {
    for (const auto& m : m_matches)
        for (int idx : m->players)
            if (m_players[static_cast<size_t>(idx)].walker >= 0 && m_players[static_cast<size_t>(idx)].input == input) return true;
    return false;
}

void TennisModule::clearPlayers() {
    khy::RigidWorld& w = m_rigid->world();
    for (Player& p : m_players)
        if (p.body) w.removeCharacter(p.body);
    m_players.clear();
    m_matches.clear();
    m_app->setTimeScale(1.0f); // left in the middle of a replay
    for (Walker& wk : m_walkers)
        if (wk.body) w.removeCharacter(wk.body);
    m_walkers.clear();
    for (Gate& g : m_gates) g = Gate{};
    for (auto& seats : m_seatTaken) seats.clear();
    m_inCenter = false;
}

void TennisModule::freePlayer(int index) {
    Player& p = player(index);
    if (p.body) m_rigid->world().removeCharacter(p.body);
    p = Player{};
}

MatchRules TennisModule::menuRules(int teamSize) const {
    MatchRules rules;
    rules.teamSize = teamSize;
    switch (m_length) {
    case 1: rules.gamesPerSet = 6; break;
    case 2: rules.gamesPerSet = 4; rules.setsToWin = 2; break;
    case 3: rules.gamesPerSet = 2; break; // quick: to 2 games
    default: rules.gamesPerSet = 4; break;
    }
    if (const char* g = khy::dev::env("KHY_TENNIS_GAMES")) rules.gamesPerSet = std::max(1, khy::toInt(g));
    return rules;
}

int TennisModule::spawnPlayer(const Entry& e, int team) {
    Player p;
    p.alive = true;
    p.walker = e.walker;
    p.name = e.name;
    p.tint = e.tint;
    p.team = team;
    p.remote = e.remote;
    p.netId = e.netId;
    p.netCpu = e.netCpu;
    // KHY_TENNIS_AUTOPLAY: this screen's people play themselves (tests).
    p.cpu = !e.remote && (e.cpu || m_autoplay);
    p.input = e.remote ? -1 : e.input;
    p.level = e.cpu ? e.level : std::max(e.level, 2);
    khy::RigidWorld::CharacterDesc cd;
    cd.radius = 0.3f;
    cd.height = 1.8f;
    cd.pushStrength = 0.0f;
    khy::RigidWorld& w = m_rigid->world();
    p.body = w.addCharacter(cd);
    // Another machine's player goes where that machine says (Net.cpp).
    if (p.remote) w.setCharacterKinematic(p.body, true);
    if (p.cpu) p.bot = std::make_unique<Bot>(m_seed * 7919u + static_cast<uint32_t>(m_players.size()) * 104729u, p.level);
    p.look = std::make_unique<Body>(*m_rig, *m_models, e.tint, true);
    // Clothes: a CPU player's from its name, another screen's person as
    // they picked there, ours as picked here.
    if (e.cpu || e.netCpu) {
        p.look->setOutfit(cpuOutfit(e.name, e.tint));
    } else if (e.remote && m_net) {
        khy::Outfit o = e.dressed ? e.outfit : outfitOf({}, e.tint);
        int person = e.person;
        for (const khy::net::RemotePlayer& rp : m_net->remotePlayers())
            if (rp.id == e.netId) {
                o = outfitOfCharacter(rp.character, e.tint);
                person = personOfCharacter(rp.character);
            }
        p.look->setOutfit(o);
        p.look->setPerson(person);
    } else if (e.dressed) {
        p.look->setOutfit(e.outfit);
        p.look->setPerson(e.person);
    }
    // A free slot (a match that ended) or a new one.
    for (size_t i = 0; i < m_players.size(); ++i)
        if (!m_players[i].alive) {
            m_players[i] = std::move(p);
            return static_cast<int>(i);
        }
    m_players.push_back(std::move(p));
    return static_cast<int>(m_players.size()) - 1;
}

namespace {
const glm::vec3 kTints[] = { { 0.35f, 0.6f, 1.25f }, { 1.25f, 0.45f, 0.32f }, { 0.45f, 1.1f, 0.45f }, { 1.2f, 1.0f, 0.35f } };
const char* const kCpuNames[] = { "Ace", "Deuce", "Volley", "Lobster" };
} // namespace

khy::Outfit TennisModule::outfitOf(const std::vector<int>& look, const glm::vec3& tint) const {
    auto pick = [&look](size_t field, const std::vector<khy::NamedColour>& from, int fallback) {
        const int c = field < look.size() ? look[field] : fallback;
        return from[static_cast<size_t>(std::clamp(c, 0, static_cast<int>(from.size()) - 1))].rgb;
    };
    khy::Outfit o;
    o.top = glm::clamp(tint / 1.25f, 0.0f, 1.0f); // the players' tints are a brightened swatch
    o.skin = pick(2, khy::skinTones(), 4);
    o.bottom = pick(3, khy::clothColours(), 11);
    o.shoes = pick(4, khy::clothColours(), 0);
    return o;
}

khy::Outfit TennisModule::outfitOfCharacter(const std::string& character, const glm::vec3& tint) const {
    return outfitOf(m_lobby ? m_lobby->lobby().lookFromText(character) : std::vector<int>{}, tint);
}

int TennisModule::personOf(const std::vector<int>& look) const {
    if (!m_lobby) return 0;
    const auto& fields = m_lobby->lobby().lookFields();
    for (size_t f = 0; f < fields.size() && f < look.size(); ++f)
        if (fields[f].id == "body") return std::max(0, look[f]);
    return 0;
}

int TennisModule::personOfCharacter(const std::string& character) const {
    return m_lobby ? personOf(m_lobby->lobby().lookFromText(character)) : 0;
}

khy::Outfit TennisModule::cpuOutfit(const std::string& name, const glm::vec3& tint) {
    uint32_t h = 2166136261u; // FNV-1a: the same name, the same clothes, on every screen
    for (const char c : name) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    const auto& skins = khy::skinTones();
    const auto& cloth = khy::clothColours();
    khy::Outfit o;
    o.top = glm::clamp(tint / 1.25f, 0.0f, 1.0f);
    o.skin = skins[h % skins.size()].rgb;
    o.bottom = cloth[(h >> 8) % cloth.size()].rgb;
    o.shoes = cloth[(h >> 16) % cloth.size()].rgb;
    return o;
}

// This screen's players: the menu's seats, then its CPU players (the
// switches without the menu). Online, the same order is their network
// slots (syncNetPlayers).
std::vector<TennisModule::Entry> TennisModule::seatEntries() const {
    std::vector<Entry> entries;
    if (m_lobby && !m_allBots && !m_lobby->lobby().joinedSeats().empty()) {
        khy::Lobby& l = m_lobby->lobby();
        for (int seat : l.joinedSeats()) {
            Entry e;
            e.name = l.seatName(seat);
            e.tint = kTints[entries.size() % 4];
            const auto& fields = l.lookFields();
            for (size_t f = 0; f < fields.size(); ++f)
                if (fields[f].id == "colour" && !fields[f].swatches.empty())
                    e.tint = fields[f].swatches[static_cast<size_t>(l.seat(seat).look[f]) % fields[f].swatches.size()] * 1.25f;
            e.outfit = outfitOf(l.seat(seat).look, e.tint);
            e.person = personOf(l.seat(seat).look);
            e.dressed = true;
            e.input = m_lobby->playerOf(seat);
            // The menu was skipped (KHY_TENNIS_LOBBY=0): seats in order, the first on player 0's devices.
            if (e.input < 0) e.input = static_cast<int>(entries.size());
            entries.push_back(std::move(e));
        }
        for (int i = 0; i < l.cpuCount(); ++i) {
            Entry e;
            e.tint = kTints[entries.size() % 4];
            e.cpu = true;
            e.level = l.cpuDifficulty(i);
            entries.push_back(std::move(e));
        }
    } else if (!m_allBots) {
        // No one joined at the menu: you, on the keyboard or the first controller.
        Entry e;
        e.name = "You";
        e.tint = kTints[0];
        e.outfit = outfitOf({}, e.tint);
        e.dressed = true;
        e.input = 0;
        entries.push_back(std::move(e));
    }
    int cpuNumber = 0;
    for (Entry& e : entries)
        if (e.cpu && e.name.empty()) e.name = std::string(kCpuNames[cpuNumber++ % 4]) + " (CPU)";
    // KHY_NET_NAME: player 1's name (online tests, two windows on one PC).
    if (const char* who = khy::dev::env("KHY_NET_NAME"); who && *who && !entries.empty() && !entries.front().cpu) entries.front().name = who;
    return entries;
}

void TennisModule::startLocalMatch() {
    if (m_where == 1 && !netClient()) {
        enterCenter();
        return;
    }
    std::vector<Entry> entries = seatEntries();
    if (online()) {
        // People first (ours, then everyone online), then the menu's CPU
        // players, then more if a side is short.
        std::vector<Entry> cpus;
        for (const Entry& e : seatEntries())
            if (e.cpu) cpus.push_back(e);
        entries = netEntries();
        for (const khy::net::RemotePlayer& rp : m_net->remotePlayers()) {
            Entry e;
            e.name = rp.name;
            e.tint = net::tintFromText(rp.character, glm::vec3(0.8f));
            e.outfit = outfitOfCharacter(rp.character, e.tint);
            e.person = personOfCharacter(rp.character);
            e.dressed = true;
            e.netId = rp.id;
            e.remote = true;
            entries.push_back(std::move(e));
        }
        if (entries.size() > 4)
            khy::log::get(name())->info("online: {} people for one court, the first 4 play (the sport center's other courts come later)", entries.size());
        for (Entry& c : cpus) entries.push_back(std::move(c));
    }
    // At least an opponent; doubles when there are more than two.
    const size_t want = (m_doubles || entries.size() > 2) ? 4 : 2;
    int cpuNumber = static_cast<int>(std::count_if(entries.begin(), entries.end(), [](const Entry& e) { return e.cpu; }));
    while (entries.size() < want) {
        Entry e;
        e.tint = kTints[entries.size() % 4];
        e.cpu = true;
        e.level = m_level;
        e.name = std::string(kCpuNames[cpuNumber++ % 4]) + " (CPU)";
        entries.push_back(std::move(e));
    }
    entries.resize(want);
    clearPlayers();
    Match* m = buildMatch(std::move(entries), menuRules(static_cast<int>(want) / 2), 0);
    if (netHost()) sendSetup(*m);
}

TennisModule::Match* TennisModule::buildMatch(std::vector<Entry> entries, const MatchRules& rules, int court) {
    auto m = std::make_unique<Match>();
    m->court = court;
    const size_t want = entries.size();
    // Teams: as given (the host's Setup); else seats alternate across the
    // net, unless the menu put the people at this screen on one side
    // against the CPU players.
    const int size = rules.teamSize;
    std::vector<int> team(want, 0);
    if (!entries.empty() && entries.front().team >= 0) {
        for (size_t i = 0; i < want; ++i) team[i] = entries[i].team;
    } else if (m_teams == 1) {
        for (size_t i = 0; i < want; ++i) team[i] = entries[i].cpu ? 1 : 0;
        int n0 = static_cast<int>(std::count(team.begin(), team.end(), 0));
        for (size_t i = want; i-- > 0 && n0 > size;)
            if (team[i] == 0) { team[i] = 1; --n0; }
        for (size_t i = 0; i < want && n0 < size; ++i)
            if (team[i] == 1) { team[i] = 0; ++n0; }
    } else {
        for (size_t i = 0; i < want; ++i) team[i] = static_cast<int>(i % 2);
    }
    for (size_t i = 0; i < want; ++i) m->players.push_back(spawnPlayer(entries[i], team[i]));
    // Slots within each team.
    int slots[2] = { 0, 0 };
    for (size_t i = 0; i < want; ++i) {
        Player& p = player(m->players[i]);
        p.slot = entries[i].slot >= 0 ? entries[i].slot : slots[p.team]++;
    }

    m->rules = rules;
    m->score = Score(m->rules);
    m->ball = std::make_unique<Ball>(*m_physics, m_center.courts[static_cast<size_t>(m->court)], m_ballTexture);
    m->phase = Match::Phase::Warmup;
    m->phaseTime = 0.0f;
    // On the court from the first frame: each player was made with no place (addCharacter), so until the first
    // point (1.5 s of warm-up) both stood off this court and then jumped onto it with "Love all".
    placeForPoint(*m);
    m_matches.push_back(std::move(m));
    std::string who;
    for (int idx : m_matches.back()->players)
        who += (who.empty() ? "" : ", ") + player(idx).name + (player(idx).remote ? " (online)" : "") + " (team " + std::to_string(player(idx).team + 1) + ")";
    khy::log::get(name())->info("{} match on court {}: {}; first to {} games{}", size == 2 ? "doubles" : "singles", court + 1, who,
                                m_matches.back()->rules.gamesPerSet, m_matches.back()->rules.setsToWin > 1 ? ", best of three" : "");
    return m_matches.back().get();
}

void TennisModule::backToMenu() {
    if (netHost() && (!m_matches.empty() || m_inCenter)) m_net->sendEvent(net::kEventEnd, net::encode(net::End{ 0, "The host went back to the menu" }));
    clearPlayers();
    if (!m_lobby) return;
    m_inMenu = true;
    m_lobby->open();
}

void TennisModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    if (m_ballTest) {
        ballTest(ctx.fixedDt);
        return;
    }
    {
        KHY_PROFILE_SCOPE("Tennis.matches");
        Timing::Part t(m_timing, Timing::Matches);
        for (auto& m : m_matches) {
            if (m->replay && m->replay->playing) {
                stepReplay(*m, ctx.fixedDt);
                continue;
            }
            stepMatch(*m, ctx.fixedDt);
            recordReplay(*m);
        }
    }
    if (m_inCenter) {
        KHY_PROFILE_SCOPE("Tennis.center");
        Timing::Part t(m_timing, Timing::Center);
        stepCenter(ctx.fixedDt);
    }
    // KHY_TENNIS_QUIT: a report every 10 s of game time, then quit.
    m_clock += ctx.fixedDt;
    if (m_quitAfter > 0.0f) {
        if (m_clock >= m_reportAt) {
            m_reportAt += 10.0f;
            if (m_inCenter) {
                int watching = 0, going = 0, strolling = 0;
                for (const Walker& w : m_walkers) {
                    if (w.remote && !w.gone && w.body) {
                        const glm::vec3 at = m_rigid->world().characterPosition(w.body);
                        khy::log::get(name())->info("t {:.0f} s: {} (another screen) at ({:.1f}, {:.1f}), {}", m_clock, w.name, at.x, at.z,
                                                    w.playing >= 0 ? "playing" : w.look && w.look->visible() ? "walking, drawn" : "walking, NOT drawn");
                    }
                    if (!w.cpu) continue;
                    (w.doing == Walker::Doing::Watch ? watching : w.doing == Walker::Doing::ToSeat ? going : strolling)++;
                }
                khy::log::get(name())->info("t {:.0f} s: {} matches on, {} points played, longest rally {} shots; crowd: {} watching, {} going to a "
                                            "seat, {} strolling; {} matches won so far",
                                            m_clock, m_matches.size(), m_pointsPlayed, m_longestRally, watching, going, strolling,
                                            std::accumulate(m_wins.begin(), m_wins.end(), 0, [](int n, const auto& w) { return n + w.second; }));
            } else
            for (const auto& m : m_matches)
                khy::log::get(name())->info("t {:.0f} s: sets {}-{}, games {} / {}, points {}-{} ({}), {} points played, longest rally {} shots",
                                            m_clock, m->score.sets(0), m->score.sets(1), m->score.setsText(0), m->score.setsText(1),
                                            m->score.pointText(0), m->score.pointText(1), m->score.callText(), m_pointsPlayed, m_longestRally);
        }
        if (m_clock >= m_quitAfter) {
            m_app->window().requestClose();
            m_quitAfter = -1.0f;
        }
    }
}

void TennisModule::update(const khy::UpdateContext& ctx) {
    const float dt = ctx.dt;
    if (m_stringTest) stringTest(dt);
    // A shot button skips a replay.
    for (auto& m : m_matches) {
        if (!m->replay || !m->replay->playing) continue;
        for (int i = 0; i < m_input->players(); ++i)
            for (const char* id : { "tennis.topspin", "tennis.flat", "tennis.slice", "tennis.lob" })
                if (m_input->map(i).pressed(id)) endReplay(*m);
    }
    if (m_shot == "out") {
        for (auto& m : m_matches)
            if (m->phase == Match::Phase::Serve && m->phaseTime > 2.0f) {
                resolve(*m, m->rally.pointTo(1 - m->rally.servingTeam(), "Out"));
                m_shot.clear();
                break;
            }
    }
    khy::InputMap& p1 = m_input->map(0);
    if (p1.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());
    if (m_inMenu) {
        updateLobby(dt);
    } else if (m_inCenter) {
        // The sport center: the menu button leaves a match (the other side
        // wins it) or, walking, goes back to the menu. Online, a client's
        // leaves the game (the host calls its match off).
        for (int i = 0; i < m_input->players(); ++i) {
            if (!m_input->map(i).pressed("tennis.menu")) continue;
            if (netClient()) {
                leaveToMenu();
                break;
            }
            if (!leaveCenterMatch(i)) backToMenu();
            break;
        }
        for (Walker& w : m_walkers)
            if (!w.cpu && !w.remote && !w.gone && w.playing < 0) readWalker(w);
        offerGates();
    } else if (m_lobby && !m_ballTest) {
        for (int i = 0; i < m_input->players(); ++i)
            if (m_input->map(i).pressed("tennis.menu")) {
                leaveToMenu();
                break;
            }
    }
    {
        KHY_PROFILE_SCOPE("Tennis.net");
        Timing::Part t(m_timing, Timing::Net);
        updateNet(dt);
    }
    for (auto& m : m_matches)
        for (int idx : m->players)
            if (!player(idx).cpu && !player(idx).remote) readHuman(*m, player(idx));
    updateNets(dt);
    updateBodies();
    updateWalkerBodies();
    poseBodies(dt);
    if (m_timing.dumpAt > 0 && ++m_timing.dumpFrame == m_timing.dumpAt) {
        // KHY_TENNIS_POSEDUMP=<frame>,<file>: every body's pose that frame, raw floats.
        std::vector<float> all;
        for (const Player& p : m_players)
            if (p.look) p.look->dumpPose(all);
        for (const Walker& w : m_walkers)
            if (w.look) w.look->dumpPose(all);
        if (FILE* f = std::fopen(m_timing.dumpFile.c_str(), "wb")) { // R7 allowed: the dump file KHY_TENNIS_POSEDUMP names
            std::fwrite(all.data(), sizeof(float), all.size(), f);
            std::fclose(f);
        }
    }
    if (m_timing.hash) {
        for (const Player& p : m_players)
            if (p.look) p.look->hashPose(m_timing.players);
        for (const Walker& w : m_walkers)
            if (w.look) w.look->hashPose(m_timing.crowd);
    }
    {
        KHY_PROFILE_SCOPE("Tennis.cameras");
        Timing::Part t(m_timing, Timing::Cameras);
        updateCameras(dt);
    }
    {
        KHY_PROFILE_SCOPE("Tennis.marks");
        Timing::Part t(m_timing, Timing::Marks);
        updateMarks();
    }
    {
        KHY_PROFILE_SCOPE("Tennis.hud");
        Timing::Part t(m_timing, Timing::Hud);
        updateHud();
    }
    {
        KHY_PROFILE_SCOPE("Tennis.net");
        Timing::Part t(m_timing, Timing::Net);
        sendNet();
    }
    m_timing.frame(name());

}

void TennisModule::render(const khy::RenderContext& ctx) {
    renderCourts(ctx);
    for (Player& p : m_players)
        if (p.look) p.look->render(ctx);
}

void TennisModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    if (m_standMesh) m_standMesh->drawShadow(ctx);
    if (m_fenceMesh) m_fenceMesh->drawShadow(ctx);
    for (Player& p : m_players)
        if (p.look) p.look->renderShadow(ctx);
}

void TennisModule::shutdown() {
    if (m_swingLog)
        for (const auto& [stroke, r] : m_contacts.rows)
            khy::log::get(name())->info("contacts {}: {} hits, ball off the face's middle {:.1f} cm average, {:.1f} cm worst; face off the shot {:.0f} deg average, {:.0f} worst; arms in body {:.1f} cm worst",
                                        stroke, r.n, 100.0f * r.gapSum / static_cast<float>(r.n), 100.0f * r.gapMax, r.faceSum / static_cast<float>(r.n), r.faceMax, 100.0f * r.penMax);
    clearPlayers();
    m_testBall.reset();
    m_testBed.reset();
    if (m_rigid) {
        khy::RigidWorld& w = m_rigid->world();
        for (khy::RigidWorld::BodyId b : m_statics) w.remove(b);
    }
    m_statics.clear();
    m_courtMesh.reset();
    m_standMesh.reset();
    m_fenceMesh.reset();
    m_wireMesh.reset();
    m_nets.clear();
    m_rig.reset();
    m_bodyPool.reset();
}

// ------------------------------------------------------------ string test

// One string bed on its own, hit in the middle by a 30 m/s ball every 2 s:
// logs how deep the pocket goes and how long it takes to ring out.
void TennisModule::stringTest(float dt) {
    if (!m_testBed) {
        m_testBed = m_rig->makeStringBed();
        m_testBedTime = 0.0f;
        if (!m_testBed) {
            m_stringTest = false;
            khy::log::get(name())->warn("string test: no string bed (no physics?)");
        }
        return;
    }
    const float was = m_testBedTime;
    m_testBedTime += dt;
    if (std::fmod(was, 2.0f) > std::fmod(m_testBedTime, 2.0f)) {
        const glm::vec2 c = m_rig->strings().centre;
        m_testBed->strike(glm::vec3(c, 0.0f), glm::vec3(0.0f, 0.0f, -30.0f));
        khy::log::get(name())->info("string test: hit at {:.1f} s", m_testBedTime);
    }
    std::vector<glm::vec3> bent;
    if (m_testBed->update(dt, bent)) khy::log::get(name())->info("string test: {:.2f} s pocket {:.1f} mm", m_testBedTime, m_testBed->depth() * 1000.0f);
}

// ------------------------------------------------------------ ball test

// Fires the same shots at the same spots and logs what the FEMFX ball
// does: how high it comes off the court (restitution), how much speed it
// keeps along the court, whether the net and the fence stop it, and
// whether the contact detection sees each touch.
void TennisModule::ballTest(float dt) {
    if (!m_testBall) {
        m_testBall = std::make_unique<Ball>(*m_physics, m_center.courts[0], m_ballTexture);
        m_testTime = 10.0f;
    }
    Ball& b = *m_testBall;
    b.step(dt);
    for (const Ball::Event& e : b.takeEvents()) {
        const char* kind = e.kind == Ball::Event::Kind::Bounce ? "bounce" : e.kind == Ball::Event::Kind::Net ? "net" : "out";
        const float gap = glm::length(b.bodyPosition() - b.position());
        khy::log::get(name())->info("ball test {}: {} at ({:.2f}, {:.2f}, {:.2f}), velocity now ({:.2f}, {:.2f}, {:.2f}), FEMFX body {:.3f} m off", m_testShot,
                                    kind, e.at.x, e.at.y, e.at.z, b.velocity().x, b.velocity().y, b.velocity().z, gap);
    }
    m_testTime += dt;
    if (m_testTime < 3.0f) return;
    m_testTime = 0.0f;
    ++m_testShot;
    struct Test { const char* what; glm::vec3 from, vel; };
    const Test tests[] = {
        { "drop from 2 m", { 0.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f } },
        { "groundstroke 25 m/s", { 0.0f, 1.0f, 11.0f }, planShot({ 0.0f, 1.0f, 11.0f }, { 1.0f, 0.0f, -9.0f }, 25.0f, ShotKind::Flat).velocity },
        { "into the net at 30 m/s", { 0.0f, 0.5f, 6.0f }, { 0.0f, 0.0f, -30.0f } },
        { "serve 45 m/s", { 0.5f, 2.6f, 12.2f }, planShot({ 0.5f, 2.6f, 12.2f }, { -2.0f, 0.0f, -5.5f }, 45.0f, ShotKind::Flat).velocity },
        { "at the side fence 35 m/s", { 0.0f, 1.0f, 0.0f + 5.0f }, { 35.0f, 0.5f, 0.0f } },
        { "at the back fence 40 m/s", { 0.0f, 1.0f, -5.0f }, { 0.0f, 1.0f, -40.0f } },
        { "lob at the roof", { 0.0f, 1.0f, 10.0f }, { 0.0f, 22.0f, -2.0f } },
    };
    constexpr int kTests = static_cast<int>(sizeof(tests) / sizeof(tests[0]));
    if (m_testShot >= kTests) {
        khy::log::get(name())->info("ball test done");
        m_app->window().requestClose();
        m_ballTest = false;
        return;
    }
    const Test& t = tests[m_testShot];
    b.place(t.from, glm::vec3(0.0f));
    b.strike(t.vel, glm::vec3(0.0f), 0.0f, 0.0f);
    khy::log::get(name())->info("ball test {}: {} from ({:.1f}, {:.1f}, {:.1f}) at ({:.1f}, {:.1f}, {:.1f}) m/s", m_testShot, t.what, t.from.x, t.from.y,
                                t.from.z, t.vel.x, t.vel.y, t.vel.z);
}

} // namespace tennis
