// The rollback fighting game: two players over khy::net::RollbackLink (or a bot), replays, the HUD
#include "RollbackFightModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"
#include "khy/net/RollbackLink.h"
#include "khy/net/ReplayTape.h"
#include "khy/net/RollbackOnline.h"
#include "khy/net/Transport.h"


#include <algorithm>
#include <cstdlib>
#include <string>

namespace rbf {

namespace {

using IM = khy::InputModule;
constexpr const char* kGameId = "khy.rollback_fight";
constexpr uint16_t kLoopPort = 1;

std::string envText(const char* name) {
    const char* v = khy::dev::env(name);
    return v ? std::string(v) : std::string();
}

int envInt(const char* name, int fallback) {
    const std::string v = envText(name);
    if (v.empty()) return fallback;
    return khy::toInt(v.c_str());
}

void remember(std::map<int32_t, uint64_t>& at, const State& s) {
    at[s.frame] = khy::fnv1a(save(s));
    while (at.size() > 900) at.erase(at.begin());
}

} // namespace

RollbackFightModule::RollbackFightModule() = default;
RollbackFightModule::~RollbackFightModule() = default;

std::vector<khy::ModuleDependency> RollbackFightModule::dependencies() const {
    return {
        { std::type_index(typeid(khy::InputModule)), true, "the fighters' controls" },
        { std::type_index(typeid(khy::ModelModule)), true, "draws the fighters and the stage" },
        { std::type_index(typeid(khy::UiModule)), false, "the health bars and the join box" },
    };
}

void RollbackFightModule::init(khy::Application& app) {
    m_app = &app;
    m_input = app.getModule<khy::InputModule>();
    m_models = app.getModule<khy::ModelModule>();
    m_relay = envText("KHY_RBF_RELAY");
    if (m_relay.empty()) m_relay = envText("KHY_NET_RELAY");
    m_name = envText("KHY_NET_NAME");
    if (m_name.empty()) m_name = "Player";
    m_botOnline = khy::dev::flag("KHY_RBF_BOT");
    m_botSalt = static_cast<uint32_t>(envInt("KHY_RBF_BOT_SALT", 1));
    m_quitAt = envInt("KHY_RBF_QUIT", -1);
    m_lagMs = static_cast<float>(envInt("KHY_RBF_LAG", 100));

    defineControls();
    app.camera().fovDegrees = 40.0f;
    app.camera().farPlane = 80.0f;
    buildStage();
    buildFighters();
    buildHud();
    reset(m_state);

    if (auto* shell = app.getModule<khy::GameShellModule>()) {
        shell->addMode({ "bot", "Against the bot", "You on the left, the sparring bot on the right" });
        shell->addMode({ "local", "Two players", "Both on this machine: keyboard halves or two controllers" });
        shell->addMode({ "lag", "Rollback test", "Against the bot through a simulated 100 ms connection: feel what rollback hides" });
#if KHY_NET_UDP // a browser has no UDP: it offers the matches played on one machine
        shell->addMode({ "host", "Host online", "Wait for a friend: your address, or a join code when a relay is set" });
        shell->addMode({ "match", "Find a match", "The relay's matchmaker finds someone of your level" });
        shell->addMode({ "join", "Join online", "Type an address or a join code, to play or to watch" });
#endif
        shell->onPlay = [this](const std::string& mode) {
            if (mode == "local") start(Mode::Local);
            else if (mode == "lag") start(Mode::Lag);
            else if (mode == "host") start(Mode::Host);
            else if (mode == "match") start(Mode::Match);
            else if (mode == "join") {
                m_hud.joining = true;
                if (m_page) m_page->set("joining", true);
            } else start(Mode::Bot);
        };
        shell->onMainMenu = [this] { stop(); };
        shell->online = [this] { return m_mode == Mode::Host || m_mode == Mode::Match || m_mode == Mode::Join || m_mode == Mode::Watch; };
    }

    // KHY_RBF=bot|local|lag|host|match|joinbox|join:ADDRESS|watch:ADDRESS starts straight away (with KHY_MAIN_MENU=0)
    const std::string startMode = envText("KHY_RBF");
    if (!startMode.empty()) {
        if (startMode == "local") start(Mode::Local);
        else if (startMode == "lag") start(Mode::Lag);
        else if (startMode == "host") start(Mode::Host);
        else if (startMode == "match") start(Mode::Match);
        else if (startMode == "joinbox") {
            // The join box open with nothing started (KHY_RBF_ADDRESS fills it): the screenshot of it.
            m_hud.joining = true;
            if (m_page) m_page->set("joining", true);
        } else if (startMode.rfind("join:", 0) == 0) start(Mode::Join, startMode.substr(5));
        else if (startMode.rfind("watch:", 0) == 0) start(Mode::Watch, startMode.substr(6));
        else start(Mode::Bot);
    } else if (envText("KHY_MAIN_MENU") == "0") {
        start(Mode::Bot);
    }
}

void RollbackFightModule::defineControls() {
    m_input->setPlayers(2);
    for (int p = 0; p < 2; ++p) {
        khy::InputMap& in = m_input->map(p);
        in.defineAction({ "rbf.left", "Left", "Fight", "game" });
        in.defineAction({ "rbf.right", "Right", "Fight", "game" });
        in.defineAction({ "rbf.up", "Jump", "Fight", "game" });
        in.defineAction({ "rbf.down", "Crouch", "Fight", "game" });
        in.defineAction({ "rbf.punch", "Punch (high: ducks under it)", "Fight", "game" });
        in.defineAction({ "rbf.kick", "Kick (crouching: sweep; jumping: flying kick)", "Fight", "game" });
        in.defineAction({ "rbf.block", "Block (crouch to block a sweep)", "Fight", "game" });
        auto key = [&](const char* action, khy::Key sc) { in.addBinding(IM::bind(action, IM::key(sc), khy::Trigger::Continuous)); };
        auto pad = [&](const char* action, khy::PadButton b) { in.addBinding(IM::bind(action, IM::pad(b), khy::Trigger::Continuous)); };
        auto stick = [&](const char* action, khy::PadAxis a, int8_t half) {
            khy::Binding b = IM::bind(action, IM::padAxis(a, half), khy::Trigger::Continuous);
            b.threshold = 0.5f;
            in.addBinding(b);
        };
        if (p == 0) {
            key("rbf.left", khy::Key::A);
            key("rbf.right", khy::Key::D);
            key("rbf.up", khy::Key::W);
            key("rbf.down", khy::Key::S);
            key("rbf.punch", khy::Key::J);
            key("rbf.kick", khy::Key::K);
            key("rbf.block", khy::Key::L);
        } else {
            key("rbf.left", khy::Key::Left);
            key("rbf.right", khy::Key::Right);
            key("rbf.up", khy::Key::Up);
            key("rbf.down", khy::Key::Down);
            key("rbf.punch", khy::Key::Keypad1);
            key("rbf.kick", khy::Key::Keypad2);
            key("rbf.block", khy::Key::Keypad3);
        }
        pad("rbf.left", khy::PadButton::DpadLeft);
        pad("rbf.right", khy::PadButton::DpadRight);
        pad("rbf.up", khy::PadButton::DpadUp);
        pad("rbf.down", khy::PadButton::DpadDown);
        stick("rbf.left", khy::PadAxis::LeftX, -1);
        stick("rbf.right", khy::PadAxis::LeftX, 1);
        stick("rbf.up", khy::PadAxis::LeftY, -1);
        stick("rbf.down", khy::PadAxis::LeftY, 1);
        pad("rbf.up", khy::PadButton::North);
        pad("rbf.punch", khy::PadButton::West);
        pad("rbf.kick", khy::PadButton::South);
        pad("rbf.block", khy::PadButton::RightShoulder);
    }
    m_input->commitDefaults();
}

uint8_t RollbackFightModule::readInput(int player) const {
    const khy::InputMap& in = m_input->map(player);
    uint8_t b = 0;
    if (in.held("rbf.left")) b |= kLeft;
    if (in.held("rbf.right")) b |= kRight;
    if (in.held("rbf.up")) b |= kUp;
    if (in.held("rbf.down")) b |= kDown;
    if (in.held("rbf.punch")) b |= kPunch;
    if (in.held("rbf.kick")) b |= kKick;
    if (in.held("rbf.block")) b |= kBlock;
    return b;
}

khy::RollbackGame RollbackFightModule::game(State& s) {
    khy::RollbackGame g;
    g.save = [&s] { return rbf::save(s); };
    g.load = [&s](const khy::Bytes& b) { rbf::load(s, b); };
    std::map<int32_t, uint64_t>* at = &s == &m_state ? &m_hashAt : nullptr;
    g.advance = [&s, at](const std::vector<khy::Bytes>& inputs) {
        const uint8_t in[2] = { inputs[0].empty() ? uint8_t(0) : inputs[0][0], inputs[1].empty() ? uint8_t(0) : inputs[1][0] };
        step(s, in);
        if (at) remember(*at, s);
    };
    return g;
}

void RollbackFightModule::start(Mode mode, const std::string& address) {
    stop();
    reset(m_state);
    reset(m_other);
    m_hashAt.clear();
    m_mode = mode;
    m_botSeat[0] = m_botOnline;
    m_botSeat[1] = mode == Mode::Bot || mode == Mode::Lag;
    m_hud.joining = false;
    if (m_page) m_page->set("joining", false);
    auto log = khy::log::get(name());
    if (mode == Mode::Lag) {
        m_loop = std::make_unique<khy::net::LoopbackNetwork>(7);
        m_loop->conditions.latencyMs = m_lagMs;
        m_loop->conditions.jitterMs = m_lagMs * 0.1f;
        m_loop->conditions.lossPercent = 2.0f;
        m_loopA = std::make_unique<khy::net::LoopbackTransport>(*m_loop);
        m_loopB = std::make_unique<khy::net::LoopbackTransport>(*m_loop);
        khy::net::RollbackLinkConfig c;
        c.rollback.players = 2;
        c.rollback.inputSize = 1;
        c.game = kGameId;
        c.seed = 1;
        m_linkA = std::make_unique<khy::net::RollbackLink>(*m_loopA, game(m_state), c);
        m_linkB = std::make_unique<khy::net::RollbackLink>(*m_loopB, game(m_other), c);
        m_linkA->host(kLoopPort, m_name);
        m_linkB->join("localhost", kLoopPort, "Bot");
        log->info("Rollback test: you against the bot through {:.0f} ms each way, 2% loss", m_lagMs);
        return;
    }
    if (mode == Mode::Bot || mode == Mode::Local) {
        log->info("{}", mode == Mode::Bot ? "Against the bot" : "Two players on this machine");
        return;
    }
    khy::net::RollbackOnlineConfig c;
    c.link.rollback.players = 2;
    c.link.rollback.inputSize = 1;
    c.link.rollback.inputDelay = std::clamp(envInt("KHY_RBF_DELAY", 2), 0, 8);
    c.link.game = kGameId;
    c.link.gameVersion = 1;
    c.relay = m_relay;
    c.simulated.latencyMs = static_cast<float>(envInt("KHY_NET_LAG", 0));
    c.simulated.jitterMs = static_cast<float>(envInt("KHY_NET_JITTER", 0));
    c.simulated.lossPercent = static_cast<float>(envInt("KHY_NET_LOSS", 0));
    // The match goes into the session's replay; playing one, it comes from there (no network).
    if (m_app) c.tape = khy::net::replayTapeIo(*m_app);
    m_online = std::make_unique<khy::net::RollbackOnline>(game(m_state), c);
    std::string error;
    bool ok = false;
    if (mode == Mode::Host) ok = m_online->host(m_name, &error);
    else if (mode == Mode::Match) ok = m_online->findMatch(m_name, envInt("KHY_RBF_RATING", 1000), &error);
    else ok = m_online->join(address, m_name, mode == Mode::Watch, &error);
    if (!ok) log->warn("Online: {}", error);
    else log->info("Online: {}", m_online->status());
}

void RollbackFightModule::stop() {
    if (m_online) m_online->leave();
    m_online.reset();
    if (m_linkA) m_linkA->leave();
    if (m_linkB) m_linkB->leave();
    m_linkA.reset();
    m_linkB.reset();
    m_loopA.reset();
    m_loopB.reset();
    m_loop.reset();
    m_mode = Mode::None;
}

void RollbackFightModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    (void)ctx;
    switch (m_mode) {
    case Mode::None: return;
    case Mode::Bot:
    case Mode::Local: {
        const uint8_t in[2] = { m_botSeat[0] ? botInput(m_state, 0, m_botSalt) : readInput(0),
                                m_botSeat[1] ? botInput(m_state, 1, m_botSalt + 1) : readInput(1) };
        step(m_state, in);
        remember(m_hashAt, m_state);
        return;
    }
    case Mode::Lag: tickLag(); return;
    default: tickOnline(); return;
    }
}

void RollbackFightModule::tickLag() {
    m_loop->advance(1.0 / 60.0);
    m_linkA->update();
    m_linkB->update();
    if (m_linkA->phase() == khy::net::RollbackLink::Phase::Playing)
        m_linkA->tick({ m_botSeat[0] ? botInput(m_state, 0, m_botSalt) : readInput(0) });
    if (m_linkB->phase() == khy::net::RollbackLink::Phase::Playing) m_linkB->tick({ botInput(m_other, 1, m_botSalt + 1) });
    for (const auto& e : m_linkA->takeEvents())
        if (e.kind == khy::net::RollbackLinkEvent::Kind::Desync) khy::log::get(name())->error("Desync at frame {}", e.frame);
    m_linkB->takeEvents();
}

void RollbackFightModule::tickOnline() {
    m_online->update(m_now);
    khy::net::RollbackLink* link = m_online->link();
    if (!link) return;
    using Phase = khy::net::RollbackLink::Phase;
    if (link->phase() == Phase::Playing) {
        const int seat = link->seat();
        link->tick({ m_botSeat[0] ? botInput(m_state, seat, m_botSalt + static_cast<uint32_t>(seat)) : readInput(0) });
    } else if (link->phase() == Phase::Spectating || link->phase() == Phase::Ended) {
        if (link->phase() == Phase::Spectating || link->spectatorBacklog() > 0) {
            link->tick({}); // the frames watched are remembered by game().advance
        }
    }
    auto log = khy::log::get(name());
    for (const auto& e : link->takeEvents()) {
        using K = khy::net::RollbackLinkEvent::Kind;
        switch (e.kind) {
        case K::Joined: log->info("{} {}", e.name, e.seat >= 0 ? "joined" : "is watching"); break;
        case K::Started: log->info("The match starts: {} vs {}", link->names()[0], link->names()[1]); break;
        case K::Left: log->info("{} left at frame {}", e.name.empty() ? "A spectator" : e.name, e.frame); break;
        case K::Desync: log->error("Desync with seat {} at frame {}: the fight is not deterministic", e.seat, e.frame); break;
        case K::HostLost: log->warn("The host is gone"); break;
        case K::Refused: log->warn("Not let in: {}", e.name); break;
        }
    }
}

void RollbackFightModule::update(const khy::UpdateContext& ctx) {
    m_now += static_cast<double>(ctx.dt);
    if (m_online && m_mode != Mode::None) m_online->update(m_now); // between ticks too: packets in sooner
    draw(ctx.dt);
    placeCamera(ctx.dt);
    updateHud();
    checkQuit();
}

uint64_t RollbackFightModule::stateHash() const { return khy::fnv1a(save(m_state)); }

// KHY_RBF_QUIT=<frames>: once frame N is final, log its checksum and quit two seconds later. Two
// machines that played the same match print the same line (the soucouyant check).
void RollbackFightModule::checkQuit() {
    if (m_quitHold > 0) {
        --m_quitHold;
        if (m_quitHold == 0) {
            m_app->window().requestClose();
        }
    }
    if (m_quitAt <= 0 || m_quitHold >= 0 || m_mode == Mode::None) return;
    const khy::net::RollbackLink* link = m_mode == Mode::Lag ? m_linkA.get() : (m_online ? m_online->link() : nullptr);
    bool final = m_state.frame >= m_quitAt;
    if (link && link->session()) final = link->session()->confirmedFrame() >= m_quitAt + 2 && m_state.frame >= m_quitAt + 3;
    if (!final) return;
    const auto it = m_hashAt.find(m_quitAt);
    const uint64_t h = it != m_hashAt.end() ? it->second : 0;
    auto log = khy::log::get(name());
    if (link && link->stats()) {
        const khy::RollbackStats& st = *link->stats();
        log->info("rollback_fight: frame {} checksum {:016x} seat {} rollbacks {} resimulated {} deepest {} stalls {} skipped {} rtt {:.0f} ms", m_quitAt, h,
                  link->seat(), st.rollbacks, st.framesResimulated, st.maxRollbackDepth, st.stalls, link->skippedTicks(), link->rttMs());
    } else {
        log->info("rollback_fight: frame {} checksum {:016x} {}", m_quitAt, h, link ? "spectator" : "offline");
    }
    m_quitHold = 120;
}

void RollbackFightModule::onJoinClick(bool spectate) {
    const std::string address = m_page ? m_page->get("address").asText() : std::string();
    if (address.empty()) return;
    const std::string relay = m_page->get("relay").asText();
    if (!relay.empty()) m_relay = relay;
    start(spectate ? Mode::Watch : Mode::Join, address);
}

void RollbackFightModule::shutdown() {
    stop();
    m_page.reset();
}

} // namespace rbf
