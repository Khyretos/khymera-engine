// The start menu (khy::LobbyModule): players join with A and pick a name
// and a colour; player 1 sets the CPU players, the match length, the
// teams and the helping hand. Start plays on court 1 of the sport center.

#include "TennisModule.h"

#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace tennis {

namespace {

struct Colour {
    const char* name;
    glm::vec3 rgb;
};
const Colour kColours[] = { { "Sky", { 0.35f, 0.65f, 1.0f } },  { "Clay", { 1.0f, 0.45f, 0.2f } }, { "Grass", { 0.45f, 0.85f, 0.35f } },
                            { "Plum", { 0.72f, 0.45f, 1.0f } }, { "Ball", { 0.85f, 0.95f, 0.25f } }, { "Coral", { 1.0f, 0.5f, 0.6f } },
                            { "Ice", { 0.75f, 0.95f, 1.0f } },  { "Stone", { 0.62f, 0.62f, 0.66f } } };
constexpr std::array<int, 4> kCrowds = { 0, 20, 40, 100 };
const char* const kNames[] = { "Ace", "Juno", "Rafa", "Venus", "Nova", "Serena", "Bjorn", "Steffi", "Arthur", "Billie" };

} // namespace

void TennisModule::setupLobby() {
    if (!m_lobby) return;
    khy::Lobby& l = m_lobby->lobby();
    khy::Lobby::LookField names{ "name", "Name", {}, {} };
    for (const char* n : kNames) names.choices.push_back(n);
    l.addLookField(std::move(names));
    khy::Lobby::LookField colours{ "colour", "Colour", {}, {} };
    for (const Colour& c : kColours) {
        colours.choices.push_back(c.name);
        colours.swatches.push_back(c.rgb);
    }
    l.addLookField(std::move(colours));
    // The clothes (docs/OUTFITS.md): the colour above is the top.
    khy::Lobby::LookField skin{ "skin", "Skin", {}, {} }, legs{ "trousers", "Trousers", {}, {} }, shoes{ "shoes", "Shoes", {}, {} };
    for (const khy::NamedColour& c : khy::skinTones()) {
        skin.choices.push_back(c.name);
        skin.swatches.push_back(c.rgb);
    }
    for (const khy::NamedColour& c : khy::clothColours()) {
        legs.choices.push_back(c.name);
        legs.swatches.push_back(c.rgb);
        shoes.choices.push_back(c.name);
        shoes.swatches.push_back(c.rgb);
    }
    l.addLookField(std::move(skin));
    l.addLookField(std::move(legs));
    l.addLookField(std::move(shoes));
    // A Synty person instead of the mannequin, when the pack is here.
    if (m_rig && m_rig->people().any()) {
        khy::Lobby::LookField body{ "body", "Body", { "Mannequin" }, {} };
        for (const std::string& n : khy::PeopleLibrary::names()) body.choices.push_back(n);
        l.addLookField(std::move(body));
    }
    // Before last time's looks load: every seat starts as someone else.
    for (int seat = 0; seat < khy::Lobby::kMaxSeats; ++seat) {
        l.setLook(seat, 2, 2 + seat * 2);
        l.setLook(seat, 3, 11 - seat);
        l.setLook(seat, 4, 0);
    }
    l.setMaxCpus(3);
    l.setCpuCount(1);
    l.addOption({ "where", "Play", { "One match", "Sport center" }, 0, true, {}, [this](int v) { m_where = v; } });
    l.addOption({ "crowd", "Crowd", { "None", "20 people", "40 people", "100 people" }, 2, true, {},
                  [this](int v) { m_crowd = kCrowds[static_cast<size_t>(std::clamp(v, 0, 3))]; } });
    l.addOption({ "cpucourts", "Free courts", { "CPU players", "Empty" }, 0, true, {}, [this](int v) { m_cpuMatches = v == 0; } });
    l.addOption({ "length", "Match", { "Short set (to 4)", "Set (to 6)", "Best of three short sets", "Quick (to 2)" }, 0, true, {},
                  [this](int v) { m_length = v; } });
    l.addOption({ "teams", "Teams", { "Across the net", "Players together" }, 0, true, {}, [this](int v) { m_teams = v; } });
    l.addOption({ "assist", "Helping hand", { "On", "Off" }, 0, true, {}, [this](int v) { m_assist = v == 0; } });
    l.addOption({ "timing", "Swing timing", { "Relaxed", "Normal", "Pro", "Automatic" }, 1, true, {}, [this](int v) { setTiming(v); } });
    l.addOption({ "replays", "Replays", { "On", "Off" }, 0, true, {}, [this](int v) { m_replays = v == 0; } });
    m_lobby->load();
    if (const khy::Lobby::Option* o = l.option("length")) m_length = o->value;
    if (const khy::Lobby::Option* o = l.option("teams")) m_teams = o->value;
    if (const khy::Lobby::Option* o = l.option("assist")) m_assist = o->value == 0;
    if (const khy::Lobby::Option* o = l.option("timing")) setTiming(o->value);
    if (const khy::Lobby::Option* o = l.option("replays"); o && !khy::dev::env("KHY_TENNIS_REPLAYS")) m_replays = o->value == 0;
    if (const khy::Lobby::Option* o = l.option("where"); o && !khy::dev::env("KHY_TENNIS_CENTER")) m_where = o->value;
    if (const khy::Lobby::Option* o = l.option("crowd"); o && !khy::dev::env("KHY_TENNIS_CROWD"))
        m_crowd = kCrowds[static_cast<size_t>(std::clamp(o->value, 0, 3))];
    if (const khy::Lobby::Option* o = l.option("cpucourts")) m_cpuMatches = o->value == 0;
    if (khy::dev::flag("KHY_TENNIS_EMPTY")) m_cpuMatches = false;
    m_lobby->setTitle("TENNIS", "Two to four players, or you against the CPU. Another controller? Press {a} on it to join.");
    // Straight into a match: demos, tests.
    const char* lobbyVar = khy::dev::env("KHY_TENNIS_LOBBY");
    const bool centerOn = khy::dev::env("KHY_TENNIS_CENTER") && std::strcmp(khy::dev::env("KHY_TENNIS_CENTER"), "0") != 0; // the sport center needs no menu
    if (m_allBots || centerOn || (lobbyVar && std::strcmp(lobbyVar, "0") == 0)) {
        m_lobby->close();
        m_inMenu = false;
        return;
    }
    m_inMenu = true;
    m_lobby->open();
}

void TennisModule::updateLobby(float) {
    if (!m_lobby) {
        m_inMenu = false;
        startLocalMatch();
        return;
    }
    khy::Lobby& l = m_lobby->lobby();
    if (!l.takeStart()) return;
    if (netClient()) {
        l.toast("Online: the host starts the match", 3.0f);
        return;
    }
    startFromMenu();
}

void TennisModule::startFromMenu() {
    if (m_lobby) {
        if (m_lobby->isOpen()) {
            m_lobby->close();
            m_lobby->save();
        }
        m_lobby->applyInput();
    }
    m_inMenu = false;
    startLocalMatch();
}

} // namespace tennis
