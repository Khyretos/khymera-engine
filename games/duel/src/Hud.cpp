// The fight HUD (RmlUi, ui/duel_hud.rml): both corners' health and stamina
// bars and round wins at the top, the round banner in the middle, the
// controls at the bottom.

#include "DuelModule.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/InputModule.h"
#include "khy/ui/Page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace duel {

namespace ui = khy::ui;

namespace {

std::string percent(float fraction) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::round(std::clamp(fraction, 0.0f, 1.0f) * 100.0f)));
    return buf;
}

ui::Value cornerValue(const Corner& c) {
    ui::Value v = ui::Value::object();
    v["name"] = c.name; v["health"] = c.health; v["stamina"] = c.stamina; v["wins"] = c.wins; v["note"] = c.note; v["low"] = c.low;
    return v;
}

} // namespace

void DuelModule::buildHud() {
    m_hudPage = std::make_unique<ui::Page>(*m_app, "duel");
    m_hudPage->declare("blue", cornerValue(m_hud.c[0]));
    m_hudPage->declare("red", cornerValue(m_hud.c[1]));
    for (const char* name : { "banner", "sub", "hint", "round" }) m_hudPage->declare(name, std::string());
    if (!m_hudPage->load("ui/duel_hud.rml")) return;
    m_hudPage->show();
}

void DuelModule::updateHud() {
    if (!m_hudPage || !m_hudPage->loaded()) return;
    auto set = [this](std::string& field, const std::string& value, const char* var) {
        if (field == value) return;
        field = value;
        m_hudPage->set(var, field);
    };
    for (int i = 0; i < 2; ++i) {
        const Fighter& f = m_fighters[i];
        const khy::Combatant& c = m_combat.get(f.id);
        Corner next;
        next.name = f.name;
        next.health = percent(c.healthFraction());
        next.stamina = percent(c.staminaFraction());
        next.wins = f.wins > 0 ? (f.wins == 1 ? "1 round" : "2 rounds") : "";
        next.low = c.healthFraction() < 0.25f;
        using S = khy::Combatant::State;
        next.note = c.state() == S::Knockdown ? "down!"
                  : c.state() == S::Stunned ? (c.stateLength() > 0.9f ? "guard broken" : "stunned")
                  : c.blocking() ? "blocking"
                  : c.staminaFraction() < 0.2f ? "winded"
                  : "";
        Corner& h = m_hud.c[i];
        if (next.name != h.name || next.health != h.health || next.stamina != h.stamina || next.wins != h.wins || next.low != h.low ||
            next.note != h.note) {
            h = next;
            m_hudPage->set(i == 0 ? "blue" : "red", cornerValue(h));
        }
    }
    std::string banner, sub;
    switch (m_phase) {
    case Phase::Intro:
        banner = m_phaseTime < 1.2f ? "Round " + std::to_string(m_round) : "Fight!";
        break;
    case Phase::Fight: break;
    case Phase::RoundOver:
        banner = m_roundOnTime ? "Time" : "K.O.";
        sub = m_roundWinner + " takes round " + std::to_string(m_round);
        break;
    case Phase::MatchOver:
        banner = m_roundWinner + " wins";
        sub = "{duel.again} for a rematch";
        break;
    }
    set(m_hud.banner, banner, "banner");
    // Button prompts: pictures of the buttons on the device each player uses.
    const khy::InputModule* in = m_app->getModule<khy::InputModule>();
    auto prompt = [in](const std::string& text, int player = 0) { return in ? in->promptText(text, player) : text; };
    set(m_hud.sub, prompt(sub), "sub");
    set(m_hud.round, "Round " + std::to_string(m_round), "round");
    const std::string moves = "{move} move  {duel.light} punch  {duel.heavy} uppercut  {duel.kick} knee / kick  {duel.block} block";
    // Two players is F2 on the keyboard; on a controller it's in the pause
    // menu (Select is the pause button), so the hint leaves it out there.
    const bool twoKey = !prompt("{duel.two}").empty();
    const std::string hint = m_twoPlayers
                                 ? "P1 " + prompt(moves + "  {duel.dodge} dodge", 0) + "  ·  P2 " + prompt(moves + "  {duel.dodge} dodge", 1) +
                                       (twoKey ? prompt("  ·  {duel.two} back to the bot") : std::string())
                                 : prompt("{move} move  ·  {duel.light} punch (again: combo)  ·  {duel.heavy} uppercut  ·  {duel.kick} knee / kick  ·  "
                                          "{duel.block} block (just in time: parry)  ·  {duel.dodge} dodge") +
                                       (twoKey ? prompt("  ·  {duel.two} two players") : std::string());
    set(m_hud.hint, hint, "hint");
}

} // namespace duel
