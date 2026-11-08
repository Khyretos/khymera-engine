#include "RollbackFightModule.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/Log.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/UiModule.h"
#include "kke/net/RollbackLink.h"
#include "kke/net/ReplayTape.h"
#include "kke/net/RollbackOnline.h"
#include "kke/net/Transport.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <string>

namespace rbf {

namespace {

using IM = kke::InputModule;
constexpr const char* kGameId = "kke.rollback_fight";
constexpr uint16_t kLoopPort = 1;

std::string envText(const char* name) {
    const char* v = kke::dev::env(name);
    return v ? std::string(v) : std::string();
}

int envInt(const char* name, int fallback) {
    const std::string v = envText(name);
    if (v.empty()) return fallback;
    return std::atoi(v.c_str());
}

void remember(std::map<int32_t, uint64_t>& at, const State& s) {
    at[s.frame] = kke::fnv1a(save(s));
    while (at.size() > 900) at.erase(at.begin());
}

} // namespace

RollbackFightModule::RollbackFightModule() = default;
RollbackFightModule::~RollbackFightModule() = default;

std::vector<kke::ModuleDependency> RollbackFightModule::dependencies() const {
    return {
        { std::type_index(typeid(kke::InputModule)), true, "the fighters' controls" },
        { std::type_index(typeid(kke::ModelModule)), true, "draws the fighters and the stage" },
        { std::type_index(typeid(kke::UiModule)), false, "the health bars and the join box" },
    };
}

void RollbackFightModule::init(kke::Application& app) {
    m_app = &app;
    m_input = app.getModule<kke::InputModule>();
    m_models = app.getModule<kke::ModelModule>();
    m_relay = envText("KKE_RBF_RELAY");
    if (m_relay.empty()) m_relay = envText("KKE_NET_RELAY");
    m_name = envText("KKE_NET_NAME");
    if (m_name.empty()) m_name = "Player";
    m_botOnline = kke::dev::flag("KKE_RBF_BOT");
    m_botSalt = static_cast<uint32_t>(envInt("KKE_RBF_BOT_SALT", 1));
    m_quitAt = envInt("KKE_RBF_QUIT", -1);
    m_lagMs = static_cast<float>(envInt("KKE_RBF_LAG", 100));
    m_hud.relay = m_relay;

    defineControls();
    app.camera().fovDegrees = 40.0f;
    app.camera().farPlane = 80.0f;
    buildStage();
    buildFighters();
    buildHud();
    reset(m_state);

    if (auto* shell = app.getModule<kke::GameShellModule>()) {
        shell->addMode({ "bot", "Against the bot", "You on the left, the sparring bot on the right" });
        shell->addMode({ "local", "Two players", "Both on this machine: keyboard halves or two controllers" });
        shell->addMode({ "lag", "Rollback test", "Against the bot through a simulated 100 ms connection: feel what rollback hides" });
        shell->addMode({ "host", "Host online", "Wait for a friend: your address, or a join code when a relay is set" });
        shell->addMode({ "match", "Find a match", "The relay's matchmaker finds someone of your level" });
        shell->addMode({ "join", "Join online", "Type an address or a join code, to play or to watch" });
        shell->onPlay = [this](const std::string& mode) {
            if (mode == "local") start(Mode::Local);
            else if (mode == "lag") start(Mode::Lag);
            else if (mode == "host") start(Mode::Host);
            else if (mode == "match") start(Mode::Match);
            else if (mode == "join") {
                m_hud.joining = true;
                if (m_hudModel) m_hudModel.DirtyVariable("joining");
            } else start(Mode::Bot);
        };
        shell->onMainMenu = [this] { stop(); };
        shell->online = [this] { return m_mode == Mode::Host || m_mode == Mode::Match || m_mode == Mode::Join || m_mode == Mode::Watch; };
    }

    // KKE_RBF=bot|local|lag|host|match|join:ADDRESS|watch:ADDRESS starts straight away (with KKE_MAIN_MENU=0)
    const std::string startMode = envText("KKE_RBF");
    if (!startMode.empty()) {
        if (startMode == "local") start(Mode::Local);
        else if (startMode == "lag") start(Mode::Lag);
        else if (startMode == "host") start(Mode::Host);
        else if (startMode == "match") start(Mode::Match);
        else if (startMode.rfind("join:", 0) == 0) start(Mode::Join, startMode.substr(5));
        else if (startMode.rfind("watch:", 0) == 0) start(Mode::Watch, startMode.substr(6));
        else start(Mode::Bot);
    } else if (envText("KKE_MAIN_MENU") == "0") {
        start(Mode::Bot);
    }
}

void RollbackFightModule::defineControls() {
    m_input->setPlayers(2);
    for (int p = 0; p < 2; ++p) {
        kke::InputMap& in = m_input->map(p);
        in.defineAction({ "rbf.left", "Left", "Fight", "game" });
        in.defineAction({ "rbf.right", "Right", "Fight", "game" });
        in.defineAction({ "rbf.up", "Jump", "Fight", "game" });
        in.defineAction({ "rbf.down", "Crouch", "Fight", "game" });
        in.defineAction({ "rbf.punch", "Punch (high: ducks under it)", "Fight", "game" });
        in.defineAction({ "rbf.kick", "Kick (crouching: sweep; jumping: flying kick)", "Fight", "game" });
        in.defineAction({ "rbf.block", "Block (crouch to block a sweep)", "Fight", "game" });
        auto key = [&](const char* action, SDL_Scancode sc) { in.addBinding(IM::bind(action, IM::key(sc), kke::Trigger::Continuous)); };
        auto pad = [&](const char* action, SDL_GamepadButton b) { in.addBinding(IM::bind(action, IM::pad(b), kke::Trigger::Continuous)); };
        auto stick = [&](const char* action, SDL_GamepadAxis a, int8_t half) {
            kke::Binding b = IM::bind(action, IM::padAxis(a, half), kke::Trigger::Continuous);
            b.threshold = 0.5f;
            in.addBinding(b);
        };
        if (p == 0) {
            key("rbf.left", SDL_SCANCODE_A);
            key("rbf.right", SDL_SCANCODE_D);
            key("rbf.up", SDL_SCANCODE_W);
            key("rbf.down", SDL_SCANCODE_S);
            key("rbf.punch", SDL_SCANCODE_J);
            key("rbf.kick", SDL_SCANCODE_K);
            key("rbf.block", SDL_SCANCODE_L);
        } else {
            key("rbf.left", SDL_SCANCODE_LEFT);
            key("rbf.right", SDL_SCANCODE_RIGHT);
            key("rbf.up", SDL_SCANCODE_UP);
            key("rbf.down", SDL_SCANCODE_DOWN);
            key("rbf.punch", SDL_SCANCODE_KP_1);
            key("rbf.kick", SDL_SCANCODE_KP_2);
            key("rbf.block", SDL_SCANCODE_KP_3);
        }
        pad("rbf.left", SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        pad("rbf.right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        pad("rbf.up", SDL_GAMEPAD_BUTTON_DPAD_UP);
        pad("rbf.down", SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        stick("rbf.left", SDL_GAMEPAD_AXIS_LEFTX, -1);
        stick("rbf.right", SDL_GAMEPAD_AXIS_LEFTX, 1);
        stick("rbf.up", SDL_GAMEPAD_AXIS_LEFTY, -1);
        stick("rbf.down", SDL_GAMEPAD_AXIS_LEFTY, 1);
        pad("rbf.up", SDL_GAMEPAD_BUTTON_NORTH);
        pad("rbf.punch", SDL_GAMEPAD_BUTTON_WEST);
        pad("rbf.kick", SDL_GAMEPAD_BUTTON_SOUTH);
        pad("rbf.block", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    }
    m_input->commitDefaults();
}

uint8_t RollbackFightModule::readInput(int player) const {
    const kke::InputMap& in = m_input->map(player);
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

kke::RollbackGame RollbackFightModule::game(State& s) {
    kke::RollbackGame g;
    g.save = [&s] { return rbf::save(s); };
    g.load = [&s](const kke::Bytes& b) { rbf::load(s, b); };
    std::map<int32_t, uint64_t>* at = &s == &m_state ? &m_hashAt : nullptr;
    g.advance = [&s, at](const std::vector<kke::Bytes>& inputs) {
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
    if (m_hudModel) m_hudModel.DirtyVariable("joining");
    auto log = kke::log::get(name());
    if (mode == Mode::Lag) {
        m_loop = std::make_unique<kke::net::LoopbackNetwork>(7);
        m_loop->conditions.latencyMs = m_lagMs;
        m_loop->conditions.jitterMs = m_lagMs * 0.1f;
        m_loop->conditions.lossPercent = 2.0f;
        m_loopA = std::make_unique<kke::net::LoopbackTransport>(*m_loop);
        m_loopB = std::make_unique<kke::net::LoopbackTransport>(*m_loop);
        kke::net::RollbackLinkConfig c;
        c.rollback.players = 2;
        c.rollback.inputSize = 1;
        c.game = kGameId;
        c.seed = 1;
        m_linkA = std::make_unique<kke::net::RollbackLink>(*m_loopA, game(m_state), c);
        m_linkB = std::make_unique<kke::net::RollbackLink>(*m_loopB, game(m_other), c);
        m_linkA->host(kLoopPort, m_name);
        m_linkB->join("localhost", kLoopPort, "Bot");
        log->info("Rollback test: you against the bot through {:.0f} ms each way, 2% loss", m_lagMs);
        return;
    }
    if (mode == Mode::Bot || mode == Mode::Local) {
        log->info("{}", mode == Mode::Bot ? "Against the bot" : "Two players on this machine");
        return;
    }
    kke::net::RollbackOnlineConfig c;
    c.link.rollback.players = 2;
    c.link.rollback.inputSize = 1;
    c.link.rollback.inputDelay = std::clamp(envInt("KKE_RBF_DELAY", 2), 0, 8);
    c.link.game = kGameId;
    c.link.gameVersion = 1;
    c.relay = m_relay;
    c.simulated.latencyMs = static_cast<float>(envInt("KKE_NET_LAG", 0));
    c.simulated.jitterMs = static_cast<float>(envInt("KKE_NET_JITTER", 0));
    c.simulated.lossPercent = static_cast<float>(envInt("KKE_NET_LOSS", 0));
    // The match goes into the session's replay; playing one, it comes from there (no network).
    if (m_app) c.tape = kke::net::replayTapeIo(*m_app);
    m_online = std::make_unique<kke::net::RollbackOnline>(game(m_state), c);
    std::string error;
    bool ok = false;
    if (mode == Mode::Host) ok = m_online->host(m_name, &error);
    else if (mode == Mode::Match) ok = m_online->findMatch(m_name, envInt("KKE_RBF_RATING", 1000), &error);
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

void RollbackFightModule::fixedUpdate(const kke::FixedUpdateContext& ctx) {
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
    if (m_linkA->phase() == kke::net::RollbackLink::Phase::Playing)
        m_linkA->tick({ m_botSeat[0] ? botInput(m_state, 0, m_botSalt) : readInput(0) });
    if (m_linkB->phase() == kke::net::RollbackLink::Phase::Playing) m_linkB->tick({ botInput(m_other, 1, m_botSalt + 1) });
    for (const auto& e : m_linkA->takeEvents())
        if (e.kind == kke::net::RollbackLinkEvent::Kind::Desync) kke::log::get(name())->error("Desync at frame {}", e.frame);
    m_linkB->takeEvents();
}

void RollbackFightModule::tickOnline() {
    m_online->update(m_now);
    kke::net::RollbackLink* link = m_online->link();
    if (!link) return;
    using Phase = kke::net::RollbackLink::Phase;
    if (link->phase() == Phase::Playing) {
        const int seat = link->seat();
        link->tick({ m_botSeat[0] ? botInput(m_state, seat, m_botSalt + static_cast<uint32_t>(seat)) : readInput(0) });
    } else if (link->phase() == Phase::Spectating || link->phase() == Phase::Ended) {
        if (link->phase() == Phase::Spectating || link->spectatorBacklog() > 0) {
            link->tick({}); // the frames watched are remembered by game().advance
        }
    }
    auto log = kke::log::get(name());
    for (const auto& e : link->takeEvents()) {
        using K = kke::net::RollbackLinkEvent::Kind;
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

void RollbackFightModule::update(const kke::UpdateContext& ctx) {
    m_now += static_cast<double>(ctx.dt);
    if (m_online && m_mode != Mode::None) m_online->update(m_now); // between ticks too: packets in sooner
    draw(ctx.dt);
    placeCamera(ctx.dt);
    updateHud();
    checkQuit();
}

uint64_t RollbackFightModule::stateHash() const { return kke::fnv1a(save(m_state)); }

// KKE_RBF_QUIT=<frames>: once frame N is final, log its checksum and quit two seconds later. Two
// machines that played the same match print the same line (the soucouyant check).
void RollbackFightModule::checkQuit() {
    if (m_quitHold > 0) {
        --m_quitHold;
        if (m_quitHold == 0) {
            SDL_Event quit;
            SDL_zero(quit);
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
        }
    }
    if (m_quitAt <= 0 || m_quitHold >= 0 || m_mode == Mode::None) return;
    const kke::net::RollbackLink* link = m_mode == Mode::Lag ? m_linkA.get() : (m_online ? m_online->link() : nullptr);
    bool final = m_state.frame >= m_quitAt;
    if (link && link->session()) final = link->session()->confirmedFrame() >= m_quitAt + 2 && m_state.frame >= m_quitAt + 3;
    if (!final) return;
    const auto it = m_hashAt.find(m_quitAt);
    const uint64_t h = it != m_hashAt.end() ? it->second : 0;
    auto log = kke::log::get(name());
    if (link && link->stats()) {
        const kke::RollbackStats& st = *link->stats();
        log->info("rollback_fight: frame {} checksum {:016x} seat {} rollbacks {} resimulated {} deepest {} stalls {} skipped {} rtt {:.0f} ms", m_quitAt, h,
                  link->seat(), st.rollbacks, st.framesResimulated, st.maxRollbackDepth, st.stalls, link->skippedTicks(), link->rttMs());
    } else {
        log->info("rollback_fight: frame {} checksum {:016x} {}", m_quitAt, h, link ? "spectator" : "offline");
    }
    m_quitHold = 120;
}

void RollbackFightModule::onJoinClick(bool spectate) {
    const std::string address = m_hud.address;
    if (address.empty()) return;
    if (!m_hud.relay.empty()) m_relay = m_hud.relay;
    start(spectate ? Mode::Watch : Mode::Join, address);
}

void RollbackFightModule::shutdown() {
    stop();
    m_hudModel = {};
    if (m_hudDoc) m_hudDoc->Close();
    m_hudDoc = nullptr;
}

} // namespace rbf
