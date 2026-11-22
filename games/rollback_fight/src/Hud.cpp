// The HUD (RmlUi, ui/rbf_hud.rml): health, rounds won, the clock, the
// round banner, the connection line (ping, rollbacks, join code) and the
// join box.

#include "RollbackFightModule.h"
#include "kke/RuntimeFolder.h"

#include "kke/DevTools.h"
#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/net/RollbackLink.h"
#include "kke/net/RollbackOnline.h"

#include "kke/ui/Page.h"

#include <cstdio>

namespace rbf {

void RollbackFightModule::buildHud() {
    m_page = std::make_unique<kke::ui::Page>(*m_app, "rbf");
    for (const char* var : { "name1", "name2", "wins1", "wins2", "clock", "banner", "sub", "net", "hint" }) m_page->declare(var, std::string());
    m_page->declare("address", std::string(kke::dev::env("KKE_RBF_ADDRESS") ? kke::dev::env("KKE_RBF_ADDRESS") : "")); // KKE_RBF_ADDRESS fills the join box (screenshots)
    m_page->declare("relay", m_relay); // the join box starts with the relay this game has set
    m_page->declare("health1", std::string("0%"));
    m_page->declare("health2", std::string("0%"));
    m_page->declare("low1", false);
    m_page->declare("low2", false);
    m_page->declare("joining", false);
    m_page->on("join", [this](const kke::ui::Args&) { onJoinClick(false); });
    m_page->on("watch", [this](const kke::ui::Args&) { onJoinClick(true); });
    m_page->on("back", [this](const kke::ui::Args&) {
        m_hud.joining = false;
        m_page->set("joining", false);
    });
    if (!m_page->load("ui/rbf_hud.rml")) {
        m_page.reset();
        return;
    }
    m_page->show();
}

void RollbackFightModule::updateHud() {
    if (!m_page) return;
    auto set = [this](std::string& field, const std::string& value, const char* var) {
        if (field == value) return;
        field = value;
        m_page->set(var, value);
    };
    const State& s = m_state;
    const bool on = m_mode != Mode::None;
    const kke::net::RollbackLink* link = m_mode == Mode::Lag ? m_linkA.get() : (m_online ? m_online->link() : nullptr);
    for (int i = 0; i < 2; ++i) {
        std::string who = i == 0 ? "Blue" : "Red";
        if (m_mode == Mode::Bot || m_mode == Mode::Lag) who = i == 0 ? m_name : "Bot";
        if (link && link->names().size() == 2 && !link->names()[static_cast<size_t>(i)].empty()) who = link->names()[static_cast<size_t>(i)];
        char hp[16];
        std::snprintf(hp, sizeof hp, "%d%%", on ? s.f[i].health * 100 / kHealth : 0);
        set(m_hud.name[i], on ? who : std::string(), i == 0 ? "name1" : "name2");
        set(m_hud.health[i], hp, i == 0 ? "health1" : "health2");
        set(m_hud.wins[i], std::string(s.f[i].wins, '*'), i == 0 ? "wins1" : "wins2");
        const bool low = s.f[i].health < kHealth / 4;
        if (low != m_hud.low[i]) {
            m_hud.low[i] = low;
            m_page->set(i == 0 ? "low1" : "low2", low);
        }
    }
    set(m_hud.clock, on ? std::to_string((s.clock + 59) / 60) : std::string(), "clock");

    std::string banner, sub;
    if (on) {
        auto winner = [&]() -> std::string { return s.lastWinner == 2 ? "Draw" : m_hud.name[s.lastWinner]; };
        switch (s.phase) {
        case Phase::Intro: banner = s.phaseFrame < 55 ? "Round " + std::to_string(s.round) : "Fight!"; break;
        case Phase::Fight: break;
        case Phase::RoundOver:
            banner = s.clock == 0 ? "Time" : "K.O.";
            sub = s.lastWinner == 2 ? "a draw" : winner() + " takes the round";
            break;
        case Phase::MatchOver:
            banner = winner() + (s.lastWinner == 2 ? "" : " wins");
            sub = "a new match starts by itself";
            break;
        }
    }
    // online, before the match: what we are waiting for
    std::string net;
    if (m_online) {
        net = m_online->status();
        if (link && link->phase() == kke::net::RollbackLink::Phase::Lobby) {
            banner = "Waiting";
            sub = m_online->joinCode().empty() ? net : "join code " + m_online->joinCode();
        } else if (!link || link->phase() == kke::net::RollbackLink::Phase::Connecting) {
            banner = m_online->searching() ? "Searching" : "Connecting";
            sub = net;
        } else if (link->phase() == kke::net::RollbackLink::Phase::Ended && link->spectatorBacklog() == 0) {
            banner = "Disconnected";
            sub = "the other machine is gone";
        }
    }
    if (link && link->stats() && link->phase() == kke::net::RollbackLink::Phase::Playing) {
        const kke::RollbackStats& st = *link->stats();
        char line[200];
        std::snprintf(line, sizeof line, "%.0f ms  ·  rollbacks %llu (deepest %d frames)  ·  waited %llu  ·  watching %d", static_cast<double>(link->rttMs()),
                      static_cast<unsigned long long>(st.rollbacks), st.maxRollbackDepth, static_cast<unsigned long long>(st.stalls) + link->skippedTicks(),
                      link->spectators());
        net = line;
        if (m_online && !m_online->joinCode().empty()) net += "  ·  code " + m_online->joinCode();
        if (m_mode == Mode::Lag) net = "simulated " + std::to_string(static_cast<int>(m_lagMs)) + " ms each way  ·  " + net;
    } else if (link && link->phase() == kke::net::RollbackLink::Phase::Spectating) {
        net = "watching  ·  frame " + std::to_string(link->frame()) + (link->spectatorBacklog() > 12 ? "  ·  catching up" : "");
    }
    set(m_hud.banner, banner, "banner");
    set(m_hud.sub, sub, "sub");
    set(m_hud.net, net, "net");

    const kke::InputModule* in = m_input;
    auto prompt = [in](const std::string& text, int player) { return in ? in->promptText(text, player) : text; };
    const std::string moves = "{rbf.left}{rbf.right} move  {rbf.up} jump  {rbf.down} crouch  {rbf.punch} punch  {rbf.kick} kick  {rbf.block} block";
    std::string hint;
    if (m_mode == Mode::Local) hint = "Blue " + prompt(moves, 0) + "  ·  Red " + prompt(moves, 1);
    else if (on && m_mode != Mode::Watch) hint = prompt(moves + "  ·  crouch + kick: sweep  ·  jump + kick: flying kick", 0);
    set(m_hud.hint, hint, "hint");
}

} // namespace rbf
