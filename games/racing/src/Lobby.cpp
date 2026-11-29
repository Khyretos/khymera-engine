// The start menu (khy::LobbyModule): each player picks a name, a car, its
// body kit and its paint; player 1 picks the track, how many cars, laps,
// the CPU drivers' skill and the damage (and Online, Net.cpp). Behind the
// menu the grid waits on the chosen track, every car as it'll race.

#include "RacingModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/NetModule.h"


#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace racing {

namespace {

const char* const kNames[] = { "Blaze", "Nitro", "Drift", "Rocket", "Viper", "Comet", "Turbo", "Piston", "Nova", "Sparky" };
const char* const kCarCounts[] = { "2", "4", "6", "8", "10", "12", "16", "20", "24" };
const char* const kLapCounts[] = { "1", "2", "3", "5", "8", "10", "15", "20" };

} // namespace

void RacingModule::setupLobby() {
    if (!m_lobby) return;
    khy::Lobby& l = m_lobby->lobby();
    khy::Lobby::LookField names{ "name", "Name", {}, {} };
    for (const char* n : kNames) names.choices.push_back(n);
    l.addLookField(std::move(names));
    khy::Lobby::LookField cars{ "car", "Car", {}, {} };
    for (const CarType& t : carTypes()) cars.choices.push_back(t.name);
    l.addLookField(std::move(cars));
    khy::Lobby::LookField kits{ "kit", "Body kit", {}, {} };
    for (int k = 0; k < kKits; ++k) kits.choices.push_back("Kit " + std::to_string(k + 1));
    l.addLookField(std::move(kits));
    khy::Lobby::LookField paintJobs{ "paint", "Paint", {}, {} };
    for (const Paint& p : paints()) {
        paintJobs.choices.push_back(p.name);
        paintJobs.swatches.push_back(p.color);
    }
    l.addLookField(std::move(paintJobs));
    // The field is ours (up to 24 cars), not the lobby's CPU rows (5 at most).
    l.setMaxCpus(0);
    khy::Lobby::Option track{ "track", "Track", {}, 0, true, {}, {} };
    for (const TrackDesc& t : m_tracks) track.choices.push_back(t.name + " (" + eventName(t.event) + ")");
    track.onChange = [this](int) {
        // The track's own number of laps.
        const TrackDesc& t = m_tracks[static_cast<size_t>(chosenTrack())];
        if (khy::Lobby::Option* laps = m_lobby->lobby().option("laps")) {
            int best = 0;
            for (int i = 0; i < static_cast<int>(laps->choices.size()); ++i)
                if (khy::toInt(laps->choices[static_cast<size_t>(i)].c_str()) <= t.laps) best = i;
            laps->value = best;
            laps->visible = t.event != Event::Drag && t.event != Event::Derby && t.event != Event::Rally; // one run: no laps
        }
    };
    l.addOption(std::move(track));
    khy::Lobby::Option cars2{ "cars", "Cars", {}, 5, true, {}, {} };
    for (const char* n : kCarCounts) cars2.choices.push_back(n);
    for (size_t i = 0; i < cars2.choices.size(); ++i)
        if (khy::toInt(cars2.choices[i].c_str()) <= m_defaultCars) cars2.value = static_cast<int>(i);
    l.addOption(std::move(cars2));
    khy::Lobby::Option laps{ "laps", "Laps", {}, 3, true, {}, {} };
    for (const char* n : kLapCounts) laps.choices.push_back(n);
    l.addOption(std::move(laps));
    l.addOption({ "skill", "CPU drivers", { "Easy", "Normal", "Hard", "Expert" }, 2, true, {}, {} });
    l.addOption({ "damage", "Damage", { "Off", "Normal", "Brutal" }, 1, true, {}, {} });
    m_lobby->load();
    if (m_forceTrack >= 0)
        if (khy::Lobby::Option* o = l.option("track")) o->value = m_forceTrack;
    if (khy::Lobby::Option* o = l.option("track")) {
        o->value = std::clamp(o->value, 0, static_cast<int>(o->choices.size()) - 1);
        if (khy::Lobby::Option* lp = l.option("laps")) {
            const Event e = m_tracks[static_cast<size_t>(o->value)].event;
            lp->visible = e != Event::Drag && e != Event::Derby && e != Event::Rally; // one run: no laps
        }
    }
    if (const char* carsEnv = khy::dev::env("KHY_RACE_CARS")) {
        khy::Lobby::Option* o = l.option("cars");
        for (size_t i = 0; o && i < o->choices.size(); ++i)
            if (khy::toInt(o->choices[i].c_str()) <= khy::toInt(carsEnv)) o->value = static_cast<int>(i);
    }
    m_lobby->setTitle("RACING", "Pick your car. Another controller? Press {a} on it to join.");
    l.onJoin = [this](int seat) {
        if (m_phase == Phase::Lobby) return;
        m_rosterChanged = true;
        m_lobby->lobby().toast(m_lobby->lobby().seatName(seat) + " joins the next race: " + m_input->promptText("{race.again}") + " to race again now", 6.0f);
    };
    // KHY_RACE_PLAYERS=<n>: n players on one screen without n controllers (the split-screen HUD for screenshots).
    if (const char* n = khy::dev::env("KHY_RACE_PLAYERS"))
        for (int i = l.joinedCount(); i < std::clamp(khy::toInt(n), 1, 4); ++i) l.join(khy::Lobby::Device::Any);
    // Straight into a race: demos, tests.
    const char* lobbyVar = khy::dev::env("KHY_RACE_LOBBY");
    const bool shot = khy::dev::env("KHY_RACE_SHOT") != nullptr; // a screenshot run needs a race, not the menu
    if (m_autopilot || shot || (lobbyVar && std::strcmp(lobbyVar, "0") == 0)) m_lobby->close();
}

// The grid in the menu: online, the other screens' players' cars too (as
// they picked them), so the host sees who joined and a joiner sees who's in.
std::vector<RacingModule::Entry> RacingModule::lobbyRoster() const {
    if (!m_net || m_net->role() == khy::NetModule::Role::Offline) return wantedRoster();
    std::vector<Entry> out = onlineRoster();
    if (netClient()) std::erase_if(out, [](const Entry& e) { return e.cpu; }); // the host's CPU cars come with the race
    return out;
}

void RacingModule::updateLobby(float) {
    // Another track, or the line-up changed: the grid again.
    const TrackDesc& want = m_tracks[static_cast<size_t>(chosenTrack())];
    const std::vector<Entry> roster = lobbyRoster();
    bool same = want.id == m_builtTrack && roster.size() == m_cars.size();
    for (size_t i = 0; same && i < roster.size(); ++i)
        same = roster[i].seat == m_cars[i].seat && roster[i].type == m_cars[i].type && roster[i].kit == m_cars[i].kit &&
               roster[i].paint == m_cars[i].paint && roster[i].remote == m_cars[i].remote && roster[i].netId == m_cars[i].netId;
    if (!same) {
        if (want.id != m_builtTrack) buildTrack(want);
        buildRace(roster);
        resetRace();
        m_phase = Phase::Lobby;
    }
    for (size_t i = 0; i < roster.size() && i < m_cars.size(); ++i) m_cars[i].name = roster[i].name;

    // The camera: in front of the grid, a little to the side, looking back
    // down the rows at the players' cars.
    m_app->views().clear();
    if (!m_cars.empty()) {
        const Car& pole = m_cars[0];
        // Along the way the pole car faces (in an arena that's into the pen).
        glm::vec3 ahead = carForward(pole);
        ahead = glm::normalize(glm::vec3(ahead.x, 0.0f, ahead.z) + glm::vec3(0.0f, 0.0f, 1e-4f));
        const glm::vec3 leftFlat(ahead.z, 0.0f, -ahead.x);
        const glm::vec3 at = carPosition(pole);
        khy::Camera& cam = m_app->camera();
        cam.position = at + ahead * 9.0f - leftFlat * 4.0f + glm::vec3(0.0f, 2.2f, 0.0f);
        cam.target = at - ahead * 6.0f + glm::vec3(0.0f, 0.6f, 0.0f);
        cam.fovDegrees = 60.0f;
    }
    if (m_lobby->lobby().takeStart()) startFromLobby();
}

void RacingModule::startFromLobby() {
    if (netClient()) {
        // In someone else's game: they start it (applySetup).
        if (m_lobby) m_lobby->lobby().toast("The host starts the race", 3.0f);
        return;
    }
    if (m_lobby && m_lobby->isOpen()) m_lobby->save();
    if (m_lobby) m_lobby->close();
    if (netHost()) syncNetPlayers();
    const std::vector<Entry> roster = netHost() ? onlineRoster() : wantedRoster();
    const TrackDesc& want = m_tracks[static_cast<size_t>(chosenTrack())];
    if (want.id != m_builtTrack) buildTrack(want);
    buildRace(roster);
    if (m_lobby) {
        m_lobby->applyInput();
        for (Car& c : m_cars)
            if (c.seat >= 0) c.player = std::max(0, m_lobby->playerOf(c.seat));
    } else {
        m_input->setPlayers(1);
    }
    resetRace();
    if (m_howtoFirst) showHowTo(true);
    m_howtoFirst = false;
}

void RacingModule::backToLobby() {
    showHowTo(false);
    m_phase = Phase::Lobby;
    m_rosterChanged = false;
    m_app->views().clear();
    resetRace();
    m_phase = Phase::Lobby;
    m_lobby->open();
}

} // namespace racing
