// The HUD (kke::ui::Page, ui/tennis_hud.rml): the scoreboard top right (who
// serves, sets and games, the game's points), the umpire's call in the
// middle ("Out", "15-30", "Game Juno"), and the controls at the bottom.
// With on-screen touch controls the board and the bars move to the top
// left and the hint clear of the buttons (body.kke-touch in the RML).

#include "TennisModule.h"

#include "kke/Log.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/ui/Page.h"

#include <algorithm>
#include <cmath>

namespace tennis {

namespace {

kke::ui::Value teamValue(const TeamRow& r) {
    kke::ui::Value v = kke::ui::Value::object();
    v["name"] = r.name;
    v["sets"] = r.sets;
    v["points"] = r.points;
    v["serving"] = r.serving;
    return v;
}

kke::ui::Value metersValue(const std::vector<MeterRow>& rows) {
    kke::ui::Value list = kke::ui::Value::list();
    for (const MeterRow& r : rows) {
        kke::ui::Value v = kke::ui::Value::object();
        v["name"] = r.name;
        v["timing"] = r.timing;
        v["stamina"] = r.stamina;
        v["power"] = r.power;
        v["charging"] = r.charging;
        list.push(std::move(v));
    }
    return list;
}

} // namespace

void TennisModule::buildHud() {
    m_page = std::make_unique<kke::ui::Page>(*m_app, "tennis");
    m_page->declare("meters", kke::ui::Value::list());
    m_page->declare("t0", teamValue({}));
    m_page->declare("t1", teamValue({}));
    for (const char* var : { "call", "sub", "hint", "banner", "ranking" }) m_page->declare(var, std::string());
    if (!m_page->load("ui/tennis_hud.rml")) {
        m_page.reset();
        return;
    }
    m_page->show();
}

// The match the HUD shows: one someone at this screen plays; else, in the
// sport center, the one nearest to them (the one they're watching).
const TennisModule::Match* TennisModule::focusMatch() const {
    for (const auto& m : m_matches)
        for (int idx : m->players) {
            const Player& p = m_players[static_cast<size_t>(idx)];
            if (!p.cpu && !p.remote) return m.get();
        }
    if (!m_inCenter) return m_matches.empty() ? nullptr : m_matches.front().get();
    for (const Walker& w : m_walkers) {
        if (w.cpu || w.remote || !w.body) continue;
        const glm::vec3 feet = m_rigid->world().characterPosition(w.body);
        const Match* best = nullptr;
        float bestD = 4.0f; // beside a court, or at its gate
        for (const auto& m : m_matches) {
            if (!m_center.courts[static_cast<size_t>(m->court)].contains(feet, bestD)) continue;
            const glm::vec3 l = m_center.courts[static_cast<size_t>(m->court)].toLocal(feet);
            const float d = std::max(std::abs(l.x) - kFenceHalfX, std::abs(l.z) - kFenceHalfZ);
            if (d < bestD) {
                bestD = d;
                best = m.get();
            }
        }
        return best;
    }
    return nullptr;
}

void TennisModule::updateHud() {
    if (!m_page) return;
    auto set = [this](std::string& field, const std::string& value, const char* var) {
        if (field == value) return;
        field = value;
        m_page->set(var, value);
    };
    const Match* m = m_inMenu ? nullptr : focusMatch();
    for (int t = 0; t < 2; ++t) {
        TeamRow next;
        if (m) {
            for (int idx : m->players)
                if (m_players[static_cast<size_t>(idx)].team == t) next.name += (next.name.empty() ? "" : " & ") + m_players[static_cast<size_t>(idx)].name;
            next.sets = m->score.setsText(t);
            next.points = m->score.over() ? (m->score.winner() == t ? "WIN" : "") : m->score.pointText(t);
            next.serving = !m->score.over() && m->score.servingTeam() == t;
        }
        TeamRow& cur = m_hud.t[t];
        if (cur.name != next.name || cur.sets != next.sets || cur.points != next.points || cur.serving != next.serving) {
            cur = next;
            m_page->set(t == 0 ? "t0" : "t1", teamValue(cur));
        }
    }
    std::string call, sub, hint, banner;
    if (m) {
        switch (m->phase) {
        case Match::Phase::PointOver:
        case Match::Phase::MatchOver:
            call = m->call;
            sub = m->sub;
            break;
        case Match::Phase::Serve:
            sub = m->phaseTime < 1.2f ? m->sub : "";
            break;
        default: break;
        }
        // Controls for the players at this screen.
        bool human = false, humanServes = false;
        for (int idx : m->players) {
            const Player& p = m_players[static_cast<size_t>(idx)];
            if (p.cpu || p.remote) continue;
            human = true;
            if (m->phase == Match::Phase::Serve && idx == serverIndex(*m)) humanServes = true;
        }
        if (humanServes)
            hint = m_input->promptText("Hold {tennis.flat} flat, {tennis.slice} slice or {tennis.topspin} kick to toss, let go as the ball drops to serve  {move} aim");
        else if (human && m->phase != Match::Phase::MatchOver)
            hint = m_input->promptText("{move} run  {tennis.topspin} topspin  {tennis.flat} flat  {tennis.slice} slice  {tennis.lob} lob  "
                                       "(hold to take the racket back, longer hits harder; let go as the ball comes)  {shell.pause} menu");
        if (m->phase == Match::Phase::MatchOver && human) hint = m_input->promptText(m_inCenter ? "" : "{shell.pause} pause menu: Main menu");
        if (human && m_inCenter && m->phase != Match::Phase::MatchOver && m->phase != Match::Phase::Serve)
            hint = m_input->promptText("{move} run  {tennis.topspin} topspin  {tennis.flat} flat  {tennis.slice} slice  {tennis.lob} lob  "
                                       "{shell.pause} pause menu: leave the court (a walkover)");
        if (m->score.inTiebreak()) banner = "Tiebreak";
        else if (m->rally.secondServeNow() && m->phase == Match::Phase::Serve) banner = "Second serve";
    }
    // The people at this screen: stamina, the power being built, how the
    // last swing was timed. (Rounded, so the model changes only when the bars do.)
    std::vector<MeterRow> meters;
    if (m && m->phase != Match::Phase::MatchOver)
        for (int idx : m->players) {
            const Player& p = m_players[static_cast<size_t>(idx)];
            if (p.remote || p.input < 0 || (p.cpu && !m_autoplay)) continue;
            MeterRow r;
            r.name = p.name;
            r.stamina = std::round(p.stamina.level * 50.0f) / 50.0f;
            r.charging = p.swingT > kSwingIdle + 0.5f && p.contactAt < 0.0f;
            r.power = r.charging ? std::round(p.charge * 50.0f) / 50.0f : 0.0f;
            r.timing = p.timingShown > 0.0f ? p.timingText : "";
            meters.push_back(std::move(r));
        }
    if (meters != m_hud.meters) {
        m_hud.meters = std::move(meters);
        m_page->set("meters", metersValue(m_hud.meters));
    }
    // The sport center: where to go, and who has won most here.
    std::string ranking;
    if (m_inCenter && !m_inMenu) {
        bool playing = false;
        for (const Walker& w : m_walkers) playing = playing || (!w.cpu && !w.remote && w.playing >= 0);
        if (!playing && hint.empty()) hint = m_input->promptText(centerHint());
        if (!playing && m && m->phase == Match::Phase::Serve) sub.clear();
        for (size_t i = 0; i < m_wins.size() && i < 5; ++i)
            ranking += (ranking.empty() ? "" : "\n") + std::to_string(i + 1) + ". " + m_wins[i].first + "  " + std::to_string(m_wins[i].second);
        if (ranking.empty()) ranking = "Nobody yet";
    }
    set(m_hud.ranking, ranking, "ranking");
    set(m_hud.call, call, "call");
    set(m_hud.sub, sub, "sub");
    set(m_hud.hint, hint, "hint");
    set(m_hud.banner, banner, "banner");
}

void TennisModule::Timing::frame(const char* log) {
    if ((!on && !hash) || ++frames < 300) return;
    if (hash) {
        ++hashes;
        kke::log::get(log)->info("pose hash at frame {}: players {:016x}, crowd {:016x}", hashes * 300, players, crowd);
    }
    if (!on) {
        frames = 0;
        return;
    }
    const double n = frames;
    kke::log::get(log)->info("timing (ms a frame, {} frames): bodies {:.3f} (posing {:.3f} over the threads, handing over {:.3f}), cameras {:.3f}, "
                             "marks {:.3f}, hud {:.3f}, net {:.3f}; fixed steps: matches {:.3f}, sport center {:.3f}",
                             frames, (ms[Pose] + ms[Apply]) / n, ms[Pose] / n, ms[Apply] / n, ms[Cameras] / n, ms[Marks] / n, ms[Hud] / n, ms[Net] / n, ms[Matches] / n,
                             ms[Center] / n);
    ms.fill(0.0);
    frames = 0;
}

} // namespace tennis
