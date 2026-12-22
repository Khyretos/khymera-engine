#include "khy/modules/NetModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/net/EnetTransport.h"
#include "khy/BenchRecorder.h"
#include "khy/Profiler.h"
#include "khy/net/TransportRegistry.h"
#include "khy/Locomotion.h"
#include "khy/server/DirectoryNet.h"
#include "khy/server/DirectoryWeb.h"
#include "khy/server/ServerConfig.h"
#include "khy/net/Relay.h"
#include "khy/net/ServerBrowser.h"
#include "khy/net/SecureTransport.h"
#include "khy/net/ReplayTape.h"
#include "khy/net/TapeTransport.h"
#include "khy/net/WebSocketTransport.h"
#include "khy/net/LevelSight.h"
#include "khy/net/LocomotionReplay.h"
#include "khy/ShapeFit.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <unordered_map>
#include <tuple>
#include <utility>

namespace khy {

namespace tb = ui::icons::tb;

namespace {
float envFloat(const char* name, float fallback) {
    const char* v = std::getenv(name);
    return v && *v ? static_cast<float>(khy::toDouble(v)) : fallback;
}
// "addr", "addr:port" (the last ':' splits, so plain IPv4 and names work).
void splitAddress(const std::string& s, std::string& address, uint16_t& port) {
    const size_t colon = s.rfind(':');
    address = s;
    if (colon == std::string::npos) return;
    const int p = khy::toInt(s.c_str() + colon + 1);
    if (p > 0 && p < 65536) {
        address = s.substr(0, colon);
        port = static_cast<uint16_t>(p);
    }
}
// Remote players' stand-ins in the local world: a capsule the size of a
// character, centred at feet + 0.9 m.
constexpr float kCapsuleRadius = 0.3f, kCapsuleHalfHeight = 0.6f, kCapsuleCentre = 0.9f;
// A replicated body further than this from where the host says it is jumps
// there instead of sweeping (a sweep that far would bulldoze the level).
constexpr float kSnapDistance = 2.0f;
// Client bodies: how hard they're steered toward the host's (per second),
// and how close counts as "the same" for a body the host has asleep.
constexpr float kPositionGain = 6.0f, kSteerRate = 12.0f;
constexpr float kRestError = 0.005f, kRestAngle = 0.01f; // 5 mm, about half a degree
constexpr float kSettleSpeed = 0.3f; // m/s: slower than this counts as settled here too
constexpr float kNearPlayer = 2.0f;  // m: a body this close to our moving player may be ours to push
} // namespace

NetModule::NetModule(const net::NetConfig& config) : m_config(config) {}

std::unique_ptr<net::ITransport> NetModule::makePrimaryTransport() {
    std::unique_ptr<net::ITransport> t = net::makeTransport(m_transportName);
    if (!t && m_transportName != "enet") {
        log::get(name())->warn("no transport called '{}': using enet", m_transportName);
        t = net::makeTransport("enet");
    }
    return t;
}
NetModule::~NetModule() { leave(); }

std::vector<ModuleDependency> NetModule::dependencies() const {
    return { { typeid(RigidBodyModule), false, "replicated bodies and remote players' capsules live in its world" },
#if KHY_ENABLE_FEMFX
             { typeid(PhysicsModule), false, "FEMFX breakables break the same way for every player" },
#endif
    };
}

// The session's clock is the frames' time, not the wall clock: the same
// seconds in a replay of the session (docs/DETERMINISM.md "Online games").
double NetModule::now() const {
    if (m_app) return m_app->replayTime();
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count(); // no Application (tools)
}

double NetModule::sharedTime() const {
    if (m_server) return m_server->sessionTime();
    if (m_client) {
        const double t = m_client->serverTime(now());
        if (t >= 0.0) return t;
    }
    return m_app ? m_app->replayTime() : now();
}

double NetModule::remoteDrawTime() const { return sharedTime() - m_config.interpolationDelay; }

namespace {
constexpr const char* kNetStream = net::kReplayNetStream; // the replay's stream (Application::recordReplayData)
}

bool NetModule::playingTape() const { return m_app && m_app->replayHasData(kNetStream); }

void NetModule::recordNet(const std::string& line) {
    if (m_app && !playingTape()) m_app->recordReplayData(kNetStream, line);
}

std::unique_ptr<net::TapeTransport> NetModule::makeTape(net::ITransport* inner) {
    net::TapeIo io = m_app ? net::replayTapeIo(*m_app) : net::TapeIo{};
    if (inner) return std::make_unique<net::TapeTransport>(*inner, std::move(io));
    return std::make_unique<net::TapeTransport>(std::move(io));
}

void NetModule::init(Application& app) {
    m_app = &app;
    m_rigid = app.getModule<RigidBodyModule>();
#if KHY_ENABLE_FEMFX
    m_femfx = app.getModule<PhysicsModule>();
#endif
    if (const char* n = std::getenv("KHY_NET_NAME"); n && *n) playerName = n;
    if (const char* p = std::getenv("KHY_NET_PASSWORD"); p && *p) m_config.password = p; // to join, or to require when hosting
    if (const char* r = std::getenv("KHY_NET_RELAY"); r && *r) relay = r;
    if (relay.empty()) {
        // A shared build for friends (the CB demo, Kees 13 Dec): the relay in net_relay.txt beside the game's files
        // (its first line, "host[:port]"), written into the package on the PC that packs it, never into the sources.
        std::ifstream f("net_relay.txt");
        std::string line;
        if (f && std::getline(f, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
            const size_t start = line.find_first_not_of(" \t");
            if (start != std::string::npos && line[start] != '#') relay = line.substr(start);
        }
        if (!relay.empty()) log::get(name())->info("join codes through the relay in net_relay.txt");
    }
    if (const char* b = std::getenv("KHY_NET_BROWSERS"); b && *b) browserPlayers = *b != '0';
    std::snprintf(m_passwordInput, sizeof(m_passwordInput), "%s", m_config.password.c_str());
    simulated.latencyMs = envFloat("KHY_NET_LAG", 0.0f);
    simulated.jitterMs = envFloat("KHY_NET_JITTER", 0.0f);
    simulated.lossPercent = envFloat("KHY_NET_LOSS", 0.0f);
    if (const char* r = std::getenv("KHY_NET_REPLAY"); r && *r && *r != '0') inputReplay = true;
    // The Kontact lanes (G807): bodies as deltas, event batches at 30 or 60 a second, hits and dents from the host's contacts.
    if (const char* d = std::getenv("KHY_NET_DELTAS"); d && *d) m_config.bodyDeltas = *d != '0';
    if (const char* hz = std::getenv("KHY_NET_EVENT_HZ"); hz && *hz) m_config.eventHz = static_cast<uint16_t>(std::clamp(khy::toInt(hz), 1, 120));
    if (const char* h = std::getenv("KHY_NET_HITS"); h && *h) m_netHits = *h != '0';
    if (const char* e = std::getenv("KHY_NET_DENT_EVERY"); e && *e) m_dentEvery = std::max(0, khy::toInt(e));
    if (const char* l = std::getenv("KHY_NET_LANES"); l && *l) m_lanesLog = *l != '0';
    if (const char* s = std::getenv("KHY_NET_SAME_SHAPES"); s && *s) m_config.sameShapes = *s != '0'; // G813: turn away other shapes
    std::snprintf(m_nameInput, sizeof(m_nameInput), "%s", playerName.c_str());
    if (const char* d = std::getenv("KHY_DIRECTORIES"); d && *d) {
        directories.clear();
        std::string list = d;
        for (size_t start = 0; start <= list.size();) {
            const size_t comma = std::min(list.find(',', start), list.size());
            std::string item = list.substr(start, comma - start);
            item.erase(0, item.find_first_not_of(' '));
            item.erase(item.find_last_not_of(' ') + 1);
            if (!item.empty()) directories.push_back(item);
            start = comma + 1;
        }
    }
    if (!directories.empty()) {
        std::snprintf(m_directoryInput, sizeof(m_directoryInput), "%s", directories.front().c_str());
        browseDirectory(directories.front()); // the list is there when the panel opens
    }

    if (const char* mode = std::getenv("KHY_NET"); mode && *mode) m_envMode = mode;
}

void NetModule::frameStart(const UpdateContext&) {
    // Here, not in update(): the search runs under a paused game too (the
    // title menu freezes the game behind it).
#if KHY_NET_UDP
    if (m_search) {
        std::vector<net::NetEvent> ignored; // the search socket only gets answers (intercepted)
        m_search->poll(ignored);
        if (now() > m_searchUntil + 5.0) m_search.reset();
    }
#endif
    // The server list too (row 83): asked from the title's Play online page, its answer must come in while the game is frozen.
    pollServerList();
    // Playing an online replay: KHY_NET is the recording's (on the frame it
    // was acted on), never this run's.
    if (playingTape()) {
        m_envMode.clear();
        if (const std::string* line = m_app->replayData(kNetStream); line && line->rfind("env ", 0) == 0) {
            m_envMode = line->substr(4);
            m_app->takeReplayData(kNetStream);
        }
    } else if (!m_envMode.empty() && m_envMode != "list" && m_envMode.rfind("list:", 0) != 0) {
        recordNet("env " + m_envMode); // list is never recorded: the join it picks is (as join:ADDRESS:PORT), so a replay joins the same
    }
    if (m_envMode.empty()) return;
    const std::string m = std::move(m_envMode);
    m_envMode.clear();
    std::string error;
    if (m == "list" || m.rfind("list:", 0) == 0) {
        m_listJoinName = m.size() > 5 ? m.substr(5) : std::string();
        if (directories.empty()) {
            log::get(name())->error("KHY_NET={}: no server directory set (KHY_DIRECTORIES=host:port, or the game's directories)", m);
            return;
        }
        m_listJoinWanted = true;
        // init() asked already; ask again when that answer is gone or failed, so the list is fresh.
        if (m_browseStatus.rfind("asking", 0) != 0 && !browseDirectory(directories.front(), &error)) {
            m_listJoinWanted = false;
            log::get(name())->error("KHY_NET={}: {}", m, error);
            return;
        }
        log::get(name())->info("Server list: KHY_NET={}: joining {} once {} answers", m,
                               m_listJoinName.empty() ? std::string("the first server that can be joined") : "'" + m_listJoinName + "'",
                               directories.front());
        return;
    }
    if (m == "host" || m.rfind("host:", 0) == 0) {
        uint16_t port = 0;
        if (m.size() > 5) port = static_cast<uint16_t>(khy::toInt(m.c_str() + 5));
        if (!host(port, &error)) log::get(name())->error("KHY_NET={}: {}", m, error);
    } else if (m.rfind("join:", 0) == 0) {
        std::string address;
        uint16_t port = kDefaultPort;
        if (net::looksLikeJoinCode(m.substr(5))) address = m.substr(5); // CODE@relay:port: the port is the relay's
        else splitAddress(m.substr(5), address, port);
        if (!join(address, port, &error)) log::get(name())->error("KHY_NET={}: {}", m, error);
    } else {
        log::get(name())->error("KHY_NET='{}': expected host, host:PORT, join:ADDRESS[:PORT], join:CODE[@RELAY], list or list:NAME", m);
    }
}

void NetModule::shutdown() { leave(); }

std::string NetModule::discoveryInfo() const {
    const size_t players = 1 + m_localGuests.size() + (m_server ? m_server->clientCount() : 0);
    return playerName + "|" + std::to_string(players) + "/" + std::to_string(m_config.maxPlayers) + "|" + m_config.gameId;
}

bool NetModule::host(uint16_t port, std::string* error) {
    leave();
#if KHY_NET_UDP
    m_search.reset(); // its socket may hold the first port of the range
#else
    if (!playingTape()) { // (an online replay recorded on a PC plays here too)
        const std::string why = "a game in a browser can't host: host on a PC or a server, then join it from here";
        if (error) *error = why;
        m_status = "can't host: " + why;
        return false;
    }
#endif
    // Port 0: the first free one from kDefaultPort, so a second game on
    // this PC just takes the next port (the LAN search asks the range).
    const uint16_t first = port ? port : kDefaultPort;
    const uint16_t last = port ? port : static_cast<uint16_t>(kDefaultPort + kPortRange - 1);
    std::string lastError;
    [[maybe_unused]] const bool fromTape = playingTape(); // a replay: the recording answers, no socket (a browser only hosts those)
    for (uint32_t p = first; p <= last; ++p) {
        std::unique_ptr<net::ConditionedTransport> transport;
        std::unique_ptr<net::SecureTransport> secure;
        net::EnetTransport* raw = nullptr;
        net::MultiTransport* both = nullptr; // with browser players
#if KHY_NET_UDP
        if (!fromTape) {
            std::unique_ptr<net::ITransport> enet = makePrimaryTransport();
            raw = dynamic_cast<net::EnetTransport*>(enet.get());
            if (raw) raw->setDiscoveryPorts(kDefaultPort, static_cast<uint16_t>(kDefaultPort + kPortRange - 1)); // announce to VPN tunnels
            if (browserPlayers) {
                // ENet for PCs and phones, WebSocket on the same number (TCP) for browsers.
                std::vector<net::MultiTransport::Member> members;
                members.push_back({ std::move(enet), {} });
                members.push_back({ std::make_unique<net::WebSocketTransport>(), {} });
                auto multi = std::make_unique<net::MultiTransport>(std::move(members));
                both = multi.get();
                transport = std::make_unique<net::ConditionedTransport>(std::move(multi));
            } else {
                transport = std::make_unique<net::ConditionedTransport>(std::move(enet));
            }
            transport->conditions = simulated;
            secure = std::make_unique<net::SecureTransport>(*transport); // a fresh key each time we host
        }
#endif
        auto tape = makeTape(secure.get()); // what the server hears goes into the replay
        if (!m_config.shapes) m_config.shapes = shapefit::shippedShapesNumber(); // G813: read when the scripts started
        net::NetConfig config = m_config;
        config.inputReplay = inputReplay && m_rigid; // the players' movement runs in its world
        auto server = std::make_unique<net::NetServer>(*tape, config);
        if (!server->start(static_cast<uint16_t>(p), playerName, playerCharacter, &lastError)) continue;
        m_transport = std::move(transport);
        m_secure = std::move(secure);
        m_tape = std::move(tape);
        m_enet = raw;
        m_server = std::move(server);
        m_server->onEvent = [this](const net::GameEventMsg& e) { dispatchEvent(e); };
        m_server->onVoice = [this](const net::VoiceMsg& m) { for (const auto& l : m_voiceListeners) l(m); };
        m_server->voice = voiceRules;
        m_server->limits = movementLimits;
        if (m_rigid) {
            m_moveCheck = std::make_unique<net::WorldMoveCheck>(m_rigid->world(), [this](RigidWorld::BodyId b) {
                return std::any_of(m_capsules.begin(), m_capsules.end(), [b](const auto& kv) { return kv.second == b; });
            });
            m_server->checkMove = [this](uint8_t id, const net::NetPlayerState& from, const net::NetPlayerState& to, double dt) {
                if (!checkMoves || !m_moveCheck) return true;
                m_moveCheck->settings = moveCheckSettings;
                const net::WorldMoveCheck::Verdict v = m_moveCheck->check(id, from, to, dt);
                if (v == net::WorldMoveCheck::Verdict::Ok) return true;
                double& lastLogged = m_moveLogAt[id];
                if (now() - lastLogged > 5.0) { // one line per player per 5 s, however many states get refused
                    lastLogged = now();
                    log::get(name())->warn("Player {} {}: sent back to ({:.1f}, {:.1f}, {:.1f})", id,
                                           v == net::WorldMoveCheck::Verdict::ThroughWall ? "moved through a wall" : "is flying",
                                           from.position.x, from.position.y, from.position.z);
                }
                return false;
            };
            m_visibility = std::make_unique<net::Visibility>(net::levelSight(m_rigid->world()));
            m_server->sendPlayer = [this](uint8_t viewer, uint8_t subject) { return !fogOfWar || !m_visibility || m_visibility->visible(viewer, subject); };
        }
        // Whatever broke before hosting is news to the clients too.
        for (auto& [id, b] : m_breakables) b.sentBorders = 0;
        m_server->onPlayer = [this](uint8_t id, bool joined) {
            if (!joined && m_moveCheck) m_moveCheck->forget(id);
            if (!joined && m_visibility) m_visibility->forget(id);
            if (!joined) m_moveLogAt.erase(id);
            if (!joined) dropReplayed(id);
            log::get(name())->info("Player {} {} ({} connected)", id, joined ? "joined" : "left", m_server->clientCount());
            if (m_enet) m_enet->setDiscoveryInfo(discoveryInfo());
            if (onPlayer) onPlayer(id, joined);
            for (const auto& listener : m_playerListeners) listener(id, joined);
        };
        for (const auto& [slot, g] : m_localGuests)
            if (!m_server->addLocalGuest(static_cast<uint8_t>(slot), g.name, g.character))
                log::get(name())->warn("Local player {} ({}): no room in this game", slot + 1, g.name);
        if (m_enet) m_enet->setDiscoveryInfo(discoveryInfo());
        m_role = Role::Host;
        m_hostingReplay = config.inputReplay;
        m_status = "hosting on port " + std::to_string(p);
        m_browserPort = 0;
        if (both) {
            for (const std::string& w : both->warnings()) log::get(name())->warn("No browser players: {}", w);
            if (both->warnings().empty()) m_browserPort = static_cast<uint16_t>(p);
        }
        if (m_browserPort) m_status += " (browsers too)";
        if (!relay.empty() && m_enet) { // (not in a replay: nobody can join that)
            // A join code: friends type it, nobody forwards a port.
            m_relayHost = std::make_unique<net::RelayHost>(*m_enet);
            m_relayHost->log = [this](const std::string& line) { log::get(name())->info("{}", line); };
            const uint16_t hostedPort = static_cast<uint16_t>(p);
            m_relayHost->onCode = [this, hostedPort](const std::string&) {
                m_status = "hosting on port " + std::to_string(hostedPort) + ", join code " + m_relayHost->joinText();
            };
            m_enet->onRaw = [this](const std::string& h, uint16_t fromPort, const std::vector<uint8_t>& d) {
                if (m_relayHost) m_relayHost->onDatagram(h, fromPort, d);
            };
            m_enet->realAddress = [this](const std::string& h, uint16_t atPort) { return m_relayHost ? m_relayHost->realAddress(h, atPort) : std::string(); };
            std::string relayError;
            if (!m_relayHost->start({ relay }, m_config.gameId, m_secure->identity().publicKey, nullptr, &relayError)) {
                log::get(name())->warn("No join code: {}", relayError);
                m_relayHost.reset();
            }
        }
        applyFollowers();
        log::get(name())->info("Hosting '{}' on UDP port {}{} ({}{})", playerName, p, m_browserPort ? " and TCP (browsers)" : "",
                               m_transport ? m_transport->backendName() : m_tape->backendName(), config.inputReplay ? ", input replay" : "");
        return true;
    }
    if (error) *error = lastError;
    m_status = "can't host: " + lastError;
    return false;
}

bool NetModule::splitTypedAddress(const std::string& typed, std::string& address, uint16_t& port) {
    const size_t first = typed.find_first_not_of(" \t");
    const std::string t = first == std::string::npos ? std::string() : typed.substr(first, typed.find_last_not_of(" \t") - first + 1);
    address = t;
    if (net::looksLikeJoinCode(t)) return true; // CODE or CODE@relay[:port]: NetModule::join reads it
    if (net::ws::isUrl(t)) return true;         // ws://host:port/path: the URL says it all
    auto portOf = [&](const std::string& digits) {
        if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != std::string::npos) return false;
        const int p = std::stoi(digits);
        if (p < 1 || p > 65535) return false;
        port = static_cast<uint16_t>(p);
        return true;
    };
    if (!t.empty() && t.front() == '[') {
        // [IPv6] or [IPv6]:port
        const size_t close = t.find(']');
        if (close == std::string::npos) return false;
        address = t.substr(1, close - 1);
        if (close + 1 == t.size()) return true;
        return t[close + 1] == ':' && portOf(t.substr(close + 2));
    }
    const size_t colon = t.find(':');
    if (colon == std::string::npos || t.find(':', colon + 1) != std::string::npos) return true; // a name, IPv4, or a bare IPv6
    address = t.substr(0, colon);
    return portOf(t.substr(colon + 1));
}

bool NetModule::joinTyped(const std::string& typed, uint16_t port, std::string* error) {
    std::string address;
    if (!splitTypedAddress(typed, address, port) || address.empty()) {
        if (error) *error = typed.empty() ? "type an address or a join code first" : "'" + typed + "' isn't an address, address:port or join code";
        return false;
    }
    return join(address, port, error);
}

bool NetModule::join(const std::string& address, uint16_t port, std::string* error) {
    leave();
    // The search's port goes to the connection: a host behind a firewall
    // has been announcing itself to it, so its firewall lets us in.
#if KHY_NET_UDP
    m_search.reset();
#endif
    const bool fromTape = playingTape(); // a replay: the recording answers, no socket
    std::unique_ptr<net::ConditionedTransport> transport;
    std::unique_ptr<net::SecureTransport> secure;
    net::EnetTransport* raw = nullptr;
    if (!fromTape && (net::ws::isUrl(address) || !KHY_NET_UDP)) {
        // ws://host:port/ : a host's browser port, or a server behind a web proxy.
        transport = std::make_unique<net::ConditionedTransport>(std::make_unique<net::WebSocketTransport>());
        transport->conditions = simulated;
        secure = std::make_unique<net::SecureTransport>(*transport);
    }
#if KHY_NET_UDP
    else if (!fromTape) {
        std::unique_ptr<net::ITransport> enet = makePrimaryTransport();
        raw = dynamic_cast<net::EnetTransport*>(enet.get());
        if (raw) raw->setDiscoveryPorts(kDefaultPort, static_cast<uint16_t>(kDefaultPort + kPortRange - 1));
        if (raw && m_avoidPort) raw->avoidClientPort(m_avoidPort); // G862: not the port the failed try used
        transport = std::make_unique<net::ConditionedTransport>(std::move(enet));
        transport->conditions = simulated;
        secure = std::make_unique<net::SecureTransport>(*transport);
    }
#endif
    auto tape = makeTape(secure.get()); // what the client hears goes into the replay
    if (!m_config.shapes) m_config.shapes = shapefit::shippedShapesNumber(); // G813: the host is told, and tells back its own
    auto client = std::make_unique<net::NetClient>(*tape, m_config);
    std::string err;
    std::unique_ptr<net::RelayJoin> byCode;
    bool awaitConnect = false;
    if (fromTape && net::looksLikeJoinCode(address)) {
        awaitConnect = true; // the relay was asked live; the replay connects where and when the recording did
    } else if (net::looksLikeJoinCode(address)) {
        // A join code: ask the relay where it is first (updateRelayJoin connects).
#if KHY_NET_UDP
        const auto target = net::parseJoinTarget(address, relay, &err);
        if (target && raw && raw->open(&err)) {
            byCode = std::make_unique<net::RelayJoin>(*raw);
            if (!byCode->start(*target, m_config.gameId, now(), &err)) byCode.reset(); // `err` says why; no half-started join is kept
        }
#else
        // A browser can't punch or speak ENet: the relay joins for it and passes
        // the (still encrypted) messages on (NETWORKING.md "Browser players").
        if (const auto target = net::parseJoinTarget(address, relay, &err)) {
            const std::string url = net::ws::urlFor(target->relayHost, target->relayPort, net::WebSocketTransport::pageIsSecure()) + "join/" +
                                    target->code + "/" + m_config.gameId;
            if (!client->connect(url, target->relayPort, playerName, playerCharacter, &err)) {
                if (error) *error = err;
                m_status = "can't join: " + err;
                return false;
            }
            log::get(name())->info("Join code: through the relay at {}", target->relayHost);
        } else {
            if (error) *error = err;
            m_status = "can't join: " + err;
            return false;
        }
#endif
#if KHY_NET_UDP
        if (!byCode || byCode->state() == net::RelayJoin::State::Failed) {
            if (error) *error = err;
            m_status = "can't join: " + err;
            return false;
        }
#endif
    } else if (!client->connect(address, port, playerName, playerCharacter, &err)) {
        if (error) *error = err;
        m_status = "can't join: " + err;
        return false;
    }
    m_transport = std::move(transport);
    m_secure = std::move(secure);
    m_tape = std::move(tape);
    m_enet = raw;
    m_relayJoin = std::move(byCode);
    m_tapeAwaitConnect = awaitConnect;
    if (m_relayJoin) m_enet->onRaw = [this](const std::string& h, uint16_t p, const std::vector<uint8_t>& d) { if (m_relayJoin) m_relayJoin->onDatagram(h, p, d); };
    m_client = std::move(client);
    m_client->onEvent = [this](const net::GameEventMsg& e) {
        if (e.kind == net::kEventLevelBreaksReset) {
            // the host's level was built again: its earlier breaks belong to the old pieces (clearBreakables)
            m_levelBreaksHeard.clear();
            std::erase_if(m_pendingBreaks, [](const auto& kv) { return kv.first < kFirstSpawnId; });
            log::get(name())->info("the host built its level again: its earlier breaks are forgotten");
            return;
        }
        if (e.kind == net::kEventServerMessage) {
            m_serverMessage.assign(e.payload.begin(), e.payload.end());
            log::get(name())->info("Server: {}", m_serverMessage);
        }
        dispatchEvent(e);
    };
    m_client->onCorrection = [this](const glm::vec3& p) { if (onCorrection) onCorrection(p); };
    m_client->onPlayer = [this](uint8_t id, bool joined) {
        if (onPlayer) onPlayer(id, joined);
        for (const auto& listener : m_playerListeners) listener(id, joined);
    };
    m_client->onGuestCorrection = [this](uint8_t slot, const glm::vec3& p) { if (onLocalCorrection) onLocalCorrection(slot, p); };
    m_client->onGuest = [this](uint8_t slot, uint8_t id, const std::string& reason) {
        auto it = m_localGuests.find(slot);
        const std::string who = it != m_localGuests.end() ? it->second.name : std::string("?");
        if (id) log::get(name())->info("Local player {} ({}) joined as player {}", slot + 1, who, id);
        else log::get(name())->warn("Local player {} ({}) is not in the game: {}", slot + 1, who, reason);
    };
    for (const auto& [slot, g] : m_localGuests) m_client->addGuest(static_cast<uint8_t>(slot), g.name, g.character);
    m_client->onSpawn = [this](const net::SpawnMsg& m) { onSpawnMsg(m); };
    m_client->onDespawn = [this](uint16_t id) { onDespawnMsg(id); };
    m_client->onBreak = [this](const net::BreakMsg& m) { applyBreak(m); };
    m_client->onEventBatch = [this](const net::EventBatchMsg& m) { onEventBatch(m); };
    m_client->onVoice = [this](const net::VoiceMsg& m) { for (const auto& l : m_voiceListeners) l(m); };
    m_client->onInputAck = [this](uint32_t tick, const net::NetPlayerState& s) {
        if (m_prediction) m_prediction->acknowledge(tick, s);
    };
    m_role = Role::Client;
    applyFollowers();
    if (m_joinTry == 0 || m_joinAddress != address || m_joinPort != port) m_joinTry = 1; // a new join (a try again keeps its count)
    m_joinAddress = address;
    m_joinPort = port;
    m_joinedOnce = false;
    m_connectedFor = 0.0;
    m_stalledFor = 0.0;
    m_snapshotSeen = 0;
    m_snapshotSeenOnce = false;
    m_status = m_relayJoin || m_tapeAwaitConnect ? "asking the relay" : "joining " + address + ":" + std::to_string(port);
    if (m_relayJoin || m_tapeAwaitConnect) log::get(name())->info("Joining {} as '{}'", address, playerName);
    else log::get(name())->info("Joining {}:{} as '{}'", address, port, playerName);
    return true;
}

void NetModule::updateRelayJoin(double t) {
    // No connection yet: service the socket so the relay's answers and the
    // server's punches (intercepted) come in.
    std::vector<net::NetEvent> ignored;
    m_transport->poll(ignored);
    m_relayJoin->update(t);
    m_status = m_relayJoin->status();
    if (!m_relayJoin->done()) return;
    if (m_relayJoin->state() == net::RelayJoin::State::Failed) {
        const std::string why = "can't join: " + m_relayJoin->error();
        recordNet("relayfail " + why); // a replay leaves on the same frame
        log::get(name())->warn("{}", why);
        leave();
        m_status = why;
        return;
    }
    const bool direct = m_relayJoin->state() == net::RelayJoin::State::Direct;
    m_secure->expectServerKey(m_relayJoin->serverKey()); // the key the relay vouched for, or no connection
    std::string err;
    if (!m_client->connect(m_relayJoin->connectHost(), m_relayJoin->connectPort(), playerName, playerCharacter, &err)) {
        leave();
        m_status = "can't join: " + err;
        return;
    }
    log::get(name())->info("Join code found: connecting {} ({}:{})", direct ? "directly" : "through the relay", m_relayJoin->connectHost(),
                           m_relayJoin->connectPort());
    m_status = direct ? "connecting directly" : "connecting through the relay";
    m_relayJoin.reset();
    m_enet->onRaw = nullptr;
}

std::string NetModule::joinCode() const { return m_relayHost ? m_relayHost->joinText() : std::string();
}

void NetModule::leave() {
    m_joinAgainAt = -1.0; // (a try waiting is called off; the try-again path sets it after this)
    if (m_role == Role::Offline && !m_transport) return;
    // (the next session's counters start from 0: the [lanes] rates start over with it)
    m_lanesLogAt = -1.0;
    m_lanesBodyBytes = m_lanesEventBytes = m_lanesSnapBytes = m_lanesSnapBodyBytes = 0;
    m_lanesWireBytes = m_lanesWirePackets = 0;
    if (m_client) m_client->disconnect();
    if (m_relayHost) m_relayHost->stop(); // the code frees at once
    m_relayHost.reset();
    m_relayJoin.reset();
    if (m_enet) {
        m_enet->onRaw = nullptr;
        m_enet->realAddress = nullptr;
    }
    if (m_server) m_server->stop();
    // Flush the goodbye before the socket closes.
    if (m_transport) {
        std::vector<net::NetEvent> ignored;
        m_transport->poll(ignored);
        m_transport->close();
    }
    m_tapeAwaitConnect = false;
    stopPredicting();
    while (!m_replayed.empty()) dropReplayed(m_replayed.begin()->first);
    m_replayClock = 0.0;
    m_hostingReplay = false;
    m_client.reset();
    m_serverMessage.clear();
    m_server.reset();
    m_tape.reset();
    m_secure.reset();
    m_transport.reset();
    m_enet = nullptr;
    m_browserPort = 0;
    m_role = Role::Offline;
    m_status = "offline";
    m_remote.clear();
    m_moveCheck.reset();
    m_visibility.reset();
    m_moveLogAt.clear();
    dropSpawned();
    applyFollowers();
    if (m_rigid) {
        RigidWorld& w = m_rigid->world();
        for (auto& [id, body] : m_capsules) w.remove(body);
    }
    m_capsules.clear();
}

bool NetModule::connected() const {
    if (m_role == Role::Host) return true;
    return m_client && m_client->status() == net::NetClient::Status::Connected;
}

uint8_t NetModule::localPlayerId() const { return m_client ? m_client->playerId() : 0; }

// ---------------------------------------------------------------- input replay

void NetModule::setPlayer(Locomotion* locomotion, RigidWorld::CharacterId character) {
    if (locomotion != m_player || character != m_playerCharacter) stopPredicting();
    m_player = locomotion;
    m_playerCharacter = character;
}

void NetModule::stopPredicting() {
    if (m_prediction)
        log::get(name())->info("Input replay: {} ticks predicted, {} corrections ({} ticks replayed)", m_prediction->nextTick(),
                               m_prediction->corrections, m_prediction->replayedTicks);
    m_prediction.reset();
    m_predictedMover.reset(); // hands the character back to RigidWorld::step()
    m_tickClock = 0.0;
    m_pendingUp = false;
    m_loggedCorrections = 0;
}

bool NetModule::stepPlayer(const net::InputFrame& in, float frameDt) {
    const bool predicting = m_client && m_client->status() == net::NetClient::Status::Connected && m_client->inputReplay() && m_rigid && m_player;
    if (!predicting) {
        stopPredicting();
        return false;
    }
    if (!m_prediction) {
        m_predictedMover = std::make_unique<net::LocomotionReplay>(m_rigid->world(), m_playerCharacter, *m_player);
        m_prediction = std::make_unique<net::Prediction>(*m_predictedMover);
        log::get(name())->info("Input replay: the host moves our player, predicted here at {} Hz", m_client->tickHz());
    }
    // Fixed ticks at the host's rate, whatever the frame rate: both sides
    // must step the same dt. A press on a frame between ticks waits for the next.
    const float tickDt = 1.0f / static_cast<float>(std::max<uint16_t>(1, m_client->tickHz()));
    m_pendingUp = m_pendingUp || (in.buttons & net::kButtonUp) != 0;
    m_tickClock += static_cast<double>(frameDt);
    int ticks = 0;
    while (m_tickClock >= static_cast<double>(tickDt) && ticks < 15) {
        net::InputFrame f = in;
        f.buttons = static_cast<uint8_t>((in.buttons & ~net::kButtonUp) | (m_pendingUp ? net::kButtonUp : 0));
        m_pendingUp = false;
        m_prediction->tick(f, tickDt);
        m_tickClock -= static_cast<double>(tickDt);
        ++ticks;
    }
    if (ticks == 15) m_tickClock = 0.0; // a long stall: don't try to run it all
    if (ticks) m_client->sendInputs(m_prediction->unacknowledged(net::kMaxInputsPerMsg));
    if (m_prediction->corrections > m_loggedCorrections && now() - m_correctionLogAt > 5.0) {
        m_correctionLogAt = now();
        m_loggedCorrections = m_prediction->corrections;
        log::get(name())->info("Input replay: the host put our player right ({} times in {} ticks)", m_prediction->corrections, m_prediction->nextTick());
    }
    return true;
}

glm::vec3 NetModule::playerDrawOffset() const { return m_prediction ? m_prediction->visualOffset() : glm::vec3(0.0f); }

size_t NetModule::predictionCorrections() const { return m_prediction ? m_prediction->corrections : 0; }

void NetModule::dropReplayed(uint8_t id) {
    auto it = m_replayed.find(id);
    if (it == m_replayed.end()) return;
    it->second.mover.reset();
    it->second.locomotion.reset();
    if (m_rigid) m_rigid->world().removeCharacter(it->second.character);
    m_replayed.erase(it);
}

// Host: each client's inputs, one per tick, run on its own character.
void NetModule::runReplayedPlayers(double frameDt) {
    if (!m_server || !m_rigid || !m_hostingReplay) return;
    RigidWorld& w = m_rigid->world();
    const double tickDt = 1.0 / 60.0; // NetConfig::tickHz, told to clients at Welcome
    m_replayClock = std::min(m_replayClock + frameDt, 15 * tickDt); // a slow frame: catch up, but not forever
    while (m_replayClock >= tickDt) {
        m_replayClock -= tickDt;
        m_server->inputTick();
        for (const net::RemotePlayer& p : m_server->players(now())) {
            net::InputFrame in;
            bool moved = false;
            while (m_server->nextInput(p.id, in)) {
                auto it = m_replayed.find(p.id);
                if (it == m_replayed.end()) {
                    ReplayedPlayer r;
                    RigidWorld::CharacterDesc cd;
                    cd.position = replaySpawn ? replaySpawn(p.id) : (m_hasLocal ? m_local.position : glm::vec3(0.0f)) + glm::vec3(1.5f * static_cast<float>(p.id), 0.0f, 0.0f);
                    r.character = w.addCharacter(cd);
                    r.locomotion = std::make_unique<Locomotion>(w, r.character);
                    r.mover = std::make_unique<net::LocomotionReplay>(w, r.character, *r.locomotion);
                    it = m_replayed.emplace(p.id, std::move(r)).first;
                    log::get(name())->info("Player {} moves by input replay", p.id);
                }
                it->second.mover->step(in, static_cast<float>(tickDt));
                moved = true;
            }
            if (moved) m_server->setPlayerState(p.id, m_replayed.at(p.id).mover->state());
        }
    }
}

void NetModule::setLocalPlayer(const net::NetPlayerState& state) {
    m_local = state;
    m_hasLocal = true;
}

void NetModule::addLocalPlayer(int slot, const std::string& who, const std::string& character) {
    if (slot <= 0 || slot >= kMaxLocalPlayers) {
        log::get(name())->error("addLocalPlayer: slot {} (1 .. {})", slot, kMaxLocalPlayers - 1);
        return;
    }
    if (auto it = m_localGuests.find(slot); it != m_localGuests.end()) {
        if (it->second.name == who && it->second.character == character) return; // already in
        // A new name or look (picked in the lobby): the same player, so
        // they keep their id and everyone is told.
        it->second.name = who;
        it->second.character = character;
        if (m_server) m_server->setLocalProfile(static_cast<uint8_t>(slot), who, character);
        else if (m_client) m_client->addGuest(static_cast<uint8_t>(slot), who, character);
        return;
    }
    LocalGuest& g = m_localGuests[slot];
    g.name = who;
    g.character = character;
    g.hasState = false;
    if (m_server) {
        if (m_server->addLocalGuest(static_cast<uint8_t>(slot), g.name, g.character)) log::get(name())->info("Local player {} ({}) joined", slot + 1, g.name);
        else log::get(name())->warn("Local player {} ({}): no room in this game", slot + 1, g.name);
        if (m_enet) m_enet->setDiscoveryInfo(discoveryInfo());
    } else if (m_client) {
        m_client->addGuest(static_cast<uint8_t>(slot), g.name, g.character);
    }
}

void NetModule::removeLocalPlayer(int slot) {
    if (m_localGuests.erase(slot) == 0) return;
    if (m_server) {
        m_server->removeLocalGuest(static_cast<uint8_t>(slot));
        if (m_enet) m_enet->setDiscoveryInfo(discoveryInfo());
    }
    if (m_client) m_client->removeGuest(static_cast<uint8_t>(slot));
}

void NetModule::setLocalPlayer(int slot, const net::NetPlayerState& state) {
    if (slot == 0) return setLocalPlayer(state);
    auto it = m_localGuests.find(slot);
    if (it == m_localGuests.end()) return;
    it->second.state = state;
    it->second.hasState = true;
}

uint8_t NetModule::localPlayerId(int slot) const {
    if (slot == 0) return localPlayerId();
    if (slot < 0 || slot >= kMaxLocalPlayers) return 0;
    if (m_server) return m_server->localGuestId(static_cast<uint8_t>(slot));
    return m_client ? m_client->guestId(static_cast<uint8_t>(slot)) : 0;
}

bool NetModule::isLocalPlayer(uint8_t playerId) const {
    if (m_client) return m_client->isOurs(playerId);
    if (!m_server) return false;
    if (playerId == 0) return true;
    for (const auto& [slot, g] : m_localGuests)
        if (m_server->localGuestId(static_cast<uint8_t>(slot)) == playerId) return true;
    return false;
}

bool NetModule::dentBody(uint16_t netId, const glm::vec3& centre, float radius) {
    if (!m_server || !m_rigid) return false;
    const auto it = m_bodies.find(netId);
    if (it == m_bodies.end()) return false;
    RigidWorld& w = m_rigid->world();
    const glm::vec3 local = glm::inverse(w.rotation(it->second)) * (centre - w.position(it->second));
    if (!w.dent(it->second, centre, radius)) return false;
    m_server->batchDent({ netId, local, radius });
    ++m_dentsSent;
    return true;
}

void NetModule::batchHits() {
    RigidWorld& w = m_rigid->world();
    std::unordered_map<RigidWorld::BodyId, uint16_t> netOf;
    netOf.reserve(m_bodies.size());
    for (const auto& [id, b] : m_bodies) netOf[b] = id;
    for (const RigidWorld::Contact& c : m_rigid->frameContacts()) {
        if (c.speed < 1.0f) continue; // a touch, not a hit
        for (const auto& [body, material] : { std::pair{ c.a, c.materialA }, std::pair{ c.b, c.materialB } }) {
            const auto it = netOf.find(body);
            if (it == netOf.end()) continue;
            net::NetHit h;
            h.body = it->second;
            h.at = glm::inverse(w.rotation(body)) * (c.point - w.position(body));
            h.impulse = c.speed * std::max(1.0f, w.mass(body));
            h.material = static_cast<uint8_t>(std::min<uint32_t>(material, 255u));
            m_server->batchHit(h);
            ++m_hitsSent;
            if (m_dentEvery > 0 && m_hitsSent % size_t(m_dentEvery) == 0) dentBody(it->second, c.point, 0.05f);
        }
    }
}

void NetModule::onEventBatch(const net::EventBatchMsg& m) {
    m_hitsGot += m.hits.size();
    m_dentsGot += m.dents.size();
    if (!m_rigid) return;
    RigidWorld& w = m_rigid->world();
    for (const net::NetDent& d : m.dents) {
        const auto it = m_bodies.find(d.body);
        if (it == m_bodies.end()) continue;
        // In the body's own space: the same place on our copy whatever its pose here.
        const glm::vec3 centre = w.position(it->second) + w.rotation(it->second) * d.centre;
        if (w.dent(it->second, centre, d.radius)) ++m_dentsApplied;
    }
    for (const net::BreakMsg& b : m.breaks) applyBreak(b);
}

std::pair<uint64_t, uint64_t> NetModule::lanesWire() const {
    uint64_t bytes = 0, packets = 0;
    if (m_client) {
        const auto s = m_client->stats();
        bytes = s.bytesReceived;
        packets = s.packetsReceived;
    }
    if (m_server)
        for (const auto& p : m_remote) {
            const auto s = m_server->stats(p.id);
            bytes += s.bytesSent;
            packets += s.packetsSent;
        }
    return { bytes, packets };
}

void NetModule::logLanes(double t) {
    if (!m_server && !m_client) return;
    if (!m_lanesLog && !m_config.bodyDeltas && !m_netHits && m_hitsGot == 0) return;
    if (m_lanesLogAt < 0.0) {
        m_lanesLogAt = t;
        std::tie(m_lanesWireBytes, m_lanesWirePackets) = lanesWire();
        return;
    }
    if (t - m_lanesLogAt < 5.0) return;
    const double span = t - m_lanesLogAt;
    const size_t bodyBytes = m_server ? m_server->bodyDeltaBytes() : m_client->bodyDeltaBytes();
    const size_t eventBytes = m_server ? m_server->eventBatchBytes() : m_client->eventBatchBytes();
    // G807 before/after: the bodies' bytes on whichever path carries them (the delta lane, or inside the snapshots with deltas
    // off), and the snapshots whole, so one run per mode compares ("bodies all" = deltas + bodies in snapshots).
    const size_t snapBytes = m_server ? m_server->snapshotBytes() : m_client->snapshotBytes();
    const size_t snapBodyBytes = m_server ? m_server->snapshotBodyBytes() : m_client->snapshotBodyBytes();
    const double deltaRate = double(bodyBytes - m_lanesBodyBytes) / span;
    const double snapRate = double(snapBytes - m_lanesSnapBytes) / span;
    const double snapBodyRate = double(snapBodyBytes - m_lanesSnapBodyBytes) / span;
    if (m_server)
        log::get(name())->info("[lanes] host: bodies {:.0f} B/s ({} bodies, deltas {}), bodies all {:.0f} B/s, snapshots {:.0f} B/s (bodies in them {:.0f}), "
                               "events {:.0f} B/s at {} Hz, hits sent {}, dents sent {}, all up {:.1f} kbit/s",
                               deltaRate, m_bodies.size(), m_config.bodyDeltas ? "on" : "off", deltaRate + snapBodyRate, snapRate, snapBodyRate,
                               double(eventBytes - m_lanesEventBytes) / span, m_config.eventHz, m_hitsSent, m_dentsSent, double(m_upKbps));
    else
        log::get(name())->info("[lanes] client: bodies {:.0f} B/s ({} bodies), bodies all {:.0f} B/s, snapshots {:.0f} B/s (bodies in them {:.0f}), "
                               "events {:.0f} B/s, hits got {}, dents got {}, dents pressed {}, all down {:.1f} kbit/s",
                               deltaRate, m_bodies.size(), deltaRate + snapBodyRate, snapRate, snapBodyRate, double(eventBytes - m_lanesEventBytes) / span,
                               m_hitsGot, m_dentsGot, m_dentsApplied, double(m_downKbps));
    // G854: "all" over the same 5 s, taken apart. The transport counts what it carries: every message plus, when
    // encrypted, SecureTransport::kOverhead (25 B) on each packet. "other" = the messages the lanes above leave out
    // (inputs, input acks, body acks, player states, game events, voice, spawns). A player leaving drops its counts:
    // that window shows "-".
    const auto [wireBytes, wirePackets] = lanesWire();
    if (wireBytes >= m_lanesWireBytes && wirePackets >= m_lanesWirePackets) {
        const double wireRate = double(wireBytes - m_lanesWireBytes) / span;
        const double packetRate = double(wirePackets - m_lanesWirePackets) / span;
        const double sealRate = m_secure ? packetRate * double(net::SecureTransport::kOverhead) : 0.0;
        const double lanesRate = deltaRate + snapRate + double(eventBytes - m_lanesEventBytes) / span;
        log::get(name())->info("[lanes] {}: wire {:.0f} B/s = {:.1f} packets/s x {} B encryption ({:.0f} B/s) + messages {:.0f} B/s "
                               "(lanes above {:.0f} B/s, other {:.0f} B/s)",
                               m_server ? "host" : "client", wireRate, packetRate, m_secure ? net::SecureTransport::kOverhead : size_t(0),
                               sealRate, wireRate - sealRate, lanesRate, wireRate - sealRate - lanesRate);
    } else {
        log::get(name())->info("[lanes] {}: wire - (a player left in this window)", m_server ? "host" : "client");
    }
    std::tie(m_lanesWireBytes, m_lanesWirePackets) = lanesWire();
    m_lanesBodyBytes = bodyBytes;
    m_lanesEventBytes = eventBytes;
    m_lanesSnapBytes = snapBytes;
    m_lanesSnapBodyBytes = snapBodyBytes;
    m_lanesLogAt = t;
}

uint16_t NetModule::replicateBody(RigidWorld::BodyId body) {
    if (m_nextLevelBody >= kFirstSpawnId) {
        log::get(name())->error("replicateBody: more than {} level bodies; body {} is not replicated", kFirstSpawnId, body);
        return kFirstSpawnId - 1;
    }
    const uint16_t id = m_nextLevelBody++;
    m_bodies[id] = body;
    return id;
}

void NetModule::clearBodies() {
    std::erase_if(m_bodies, [](const auto& kv) { return kv.first < kFirstSpawnId; });
    m_nextLevelBody = 0;
    if (m_server) {
        m_server->setBodies({});
        m_server->sendEvent(net::kEventBodiesReset, {});
    }
}

// ------------------------------------------------------------------ breakables

uint16_t NetModule::replicateBreakable(uint32_t handle) {
    if (!m_femfx) { // no FEMFX here: keep the id in step with the host's order anyway
        if (m_nextLevelBreakable >= kFirstSpawnId) return kFirstSpawnId - 1;
        const uint16_t id = m_nextLevelBreakable++;
        m_breakables[id] = NetBreakable{ handle, nullptr, 0, false };
        return id;
    }
    return replicateBreakable(handle, *m_femfx);
}

uint16_t NetModule::replicateBreakable(uint32_t handle, net::BreakableLink& link) {
    if (m_nextLevelBreakable >= kFirstSpawnId) {
        log::get(name())->error("replicateBreakable: more than {} level breakables; breakable {} is not replicated", kFirstSpawnId, handle);
        return kFirstSpawnId - 1;
    }
    const uint16_t id = m_nextLevelBreakable++;
    bindSpawnedBreakable(id, handle, link);
    return id;
}

void NetModule::clearBreakables() {
    for (auto it = m_breakables.begin(); it != m_breakables.end();) {
        if (it->first >= kFirstSpawnId) { ++it; continue; }
        if (m_server) m_server->forgetBreaks(it->first);
        it = m_breakables.erase(it);
    }
    std::erase_if(m_pendingBreaks, [](const auto& kv) { return kv.first < kFirstSpawnId; });
    m_nextLevelBreakable = 0;
    // Host: a new level (a new match) breaks from whole again; the joiners forget the old one's breaks, else their
    // rebuild replays them onto the new pieces (same slots, same fracture seed: CB 2-PC run on 07d288a7a, the second
    // match's bases stood at match 1's ruins on the joiner)
    if (m_server) m_server->sendEvent(net::kEventLevelBreaksReset, {});
    // Client: the level is built again; the host's breaks heard so far wait for its breakables
    // (bindSpawnedBreakable), matched by fracture seed as ever.
    if (m_role == Role::Client)
        for (const auto& [id, msgs] : m_levelBreaksHeard) m_pendingBreaks[id] = msgs;
}

void NetModule::forgetBreakables(const net::BreakableLink& link) {
    std::erase_if(m_breakables, [&link](const auto& kv) { return kv.second.link == &link; });
}

void NetModule::bindSpawnedBreakable(uint16_t id, uint32_t handle) {
    if (m_femfx) bindSpawnedBreakable(id, handle, *m_femfx);
}

void NetModule::bindSpawnedBreakable(uint16_t id, uint32_t handle, net::BreakableLink& link) {
    NetBreakable& b = m_breakables[id];
    b = NetBreakable{ handle, &link, 0, false };
    applyFollowers();
    // Breaks that came before we had it (a late joiner's level loading
    // after the host's messages): apply them now.
    auto pending = m_pendingBreaks.find(id);
    if (pending != m_pendingBreaks.end()) {
        const std::vector<net::BreakMsg> msgs = std::move(pending->second);
        m_pendingBreaks.erase(pending);
        m_replayingBreaks = true;
        for (const net::BreakMsg& m : msgs) applyBreak(m);
        m_replayingBreaks = false;
    }
}

void NetModule::applyFollowers() {
    for (const auto& [id, b] : m_breakables)
        if (b.link) b.link->setBreakableFollower(b.handle, m_role == Role::Client);
}

// Host, each frame: a breakable with more broken borders than last time
// sends its borders (the server skips the ones it already sent).
void NetModule::pollBreaks() {
    if (!m_server) return;
    for (auto& [id, b] : m_breakables) {
        if (!b.link) continue;
        const size_t count = b.link->brokenBorderCount(b.handle);
        if (count == b.sentBorders) continue;
        b.sentBorders = count;
        std::vector<std::pair<uint16_t, uint16_t>> borders;
        for (const auto& [p, q] : b.link->brokenBorders(b.handle)) {
            if (p > net::kMaxChunkId || q > net::kMaxChunkId) {
                log::get(name())->error("breakable {}: piece id {} doesn't fit the network message; that border isn't sent", b.handle, std::max(p, q));
                continue;
            }
            borders.push_back({ static_cast<uint16_t>(p), static_cast<uint16_t>(q) });
        }
        m_server->breakBorders(id, b.link->breakableSeed(b.handle), borders);
    }
}

void NetModule::applyBreak(const net::BreakMsg& m) {
    if (m_role == Role::Client && m.id < kFirstSpawnId && !m_replayingBreaks) {
        std::vector<net::BreakMsg>& heard = m_levelBreaksHeard[m.id];
        if (heard.size() < 256) heard.push_back(m); // a crate breaks in a handful of messages
    }
    auto it = m_breakables.find(m.id);
    if (it == m_breakables.end()) {
        // Not ours yet (its spawn or our level comes later): keep it, within reason.
        if (m_pendingBreaks.size() >= 1024 && !m_pendingBreaks.count(m.id)) {
            log::get(name())->error("breaks for breakable {}: 1024 unknown breakables already waiting; dropped", m.id);
            return;
        }
        m_pendingBreaks[m.id].push_back(m);
        return;
    }
    NetBreakable& b = it->second;
    if (!b.link) return;
    const uint32_t seed = b.link->breakableSeed(b.handle);
    if (seed != m.seed) {
        // Baked with other pieces (another fracture seed, or another
        // object in that slot): its borders mean nothing here.
        if (m_role == Role::Client && m.id < kFirstSpawnId && !m_replayingBreaks) {
            // Heard while this screen's own level still stands (a joiner that is about to build
            // the host's): kept, and tried again when the level is built again (clearBreakables).
            if (!b.seedWarned)
                log::get(name())->info("breakable {} (network {}): the host's breaks don't fit this screen's level yet (fracture seed {} here, {} there); kept for when the host's level is built here",
                                       b.handle, m.id, seed, m.seed);
            b.seedWarned = true;
            return;
        }
        if (!b.seedWarned)
            log::get(name())->error("breakable {} (network {}) was built with fracture seed {}, the host's with {}: it won't follow the host's breaks",
                                    b.handle, m.id, seed, m.seed);
        b.seedWarned = true;
        return;
    }
    std::vector<std::pair<uint32_t, uint32_t>> borders(m.borders.begin(), m.borders.end());
    b.link->applyBrokenBorders(b.handle, borders);
}

// ------------------------------------------------------------------ spawned objects

uint16_t NetModule::spawn(uint16_t kind, const std::vector<uint8_t>& desc, bool persistent) {
    if (!m_server) return 0;
    if (desc.size() > net::kMaxSpawnBytes) {
        log::get(name())->error("spawn: a {}-byte description (kind {}) is over the {}-byte limit; not sent", desc.size(), kind, net::kMaxSpawnBytes);
        return 0;
    }
    if (m_spawned.size() >= 65536u - kFirstSpawnId) {
        log::get(name())->error("spawn: all {} spawn ids are in use; kind {} not sent", 65536u - kFirstSpawnId, kind);
        return 0;
    }
    while (m_spawned.count(m_nextSpawn)) m_nextSpawn = m_nextSpawn == 0xFFFF ? kFirstSpawnId : static_cast<uint16_t>(m_nextSpawn + 1);
    const uint16_t id = m_nextSpawn;
    m_nextSpawn = m_nextSpawn == 0xFFFF ? kFirstSpawnId : static_cast<uint16_t>(m_nextSpawn + 1);
    m_spawned.insert(id);
    m_server->spawn(net::SpawnMsg{ id, kind, desc }, persistent);
    return id;
}

void NetModule::respawn(uint16_t id, uint16_t kind, const std::vector<uint8_t>& desc) {
    if (!m_server || !m_spawned.count(id) || desc.size() > net::kMaxSpawnBytes) return;
    m_server->spawn(net::SpawnMsg{ id, kind, desc }, true);
}

void NetModule::despawn(uint16_t id) {
    if (m_server && m_spawned.erase(id)) m_server->despawn(id);
    m_bodies.erase(id);
    m_breakables.erase(id);
}

void NetModule::bindSpawnedBody(uint16_t id, RigidWorld::BodyId body) { m_bodies[id] = body; }

void NetModule::onSpawnMsg(const net::SpawnMsg& m) {
    if (m.id < kFirstSpawnId) {
        log::get(name())->error("the host spawned object {} in the level's id range; ignored", m.id);
        return;
    }
    if (m_bodies.count(m.id) || m_breakables.count(m.id)) onDespawnMsg(m.id); // the id was reused: the old one is gone
    for (const auto& listener : m_spawnListeners) listener(m);
}

void NetModule::onDespawnMsg(uint16_t id) {
    m_bodies.erase(id);
    m_breakables.erase(id);
    m_pendingBreaks.erase(id);
    for (const auto& listener : m_despawnListeners) listener(id);
}

void NetModule::dropSpawned() {
    std::erase_if(m_bodies, [](const auto& kv) { return kv.first >= kFirstSpawnId; });
    std::erase_if(m_breakables, [](const auto& kv) { return kv.first >= kFirstSpawnId; });
    m_pendingBreaks.clear();
    m_levelBreaksHeard.clear();
    m_spawned.clear();
    m_nextSpawn = kFirstSpawnId;
}

void NetModule::sendEvent(uint16_t kind, const std::vector<uint8_t>& payload) {
    if (m_server) m_server->sendEvent(kind, payload);
    else if (m_client && connected()) m_client->sendEvent(kind, payload);
}

void NetModule::dispatchEvent(const net::GameEventMsg& e) {
    if (onEvent) onEvent(e);
    for (const auto& listener : m_listeners) listener(e);
}

void NetModule::relayEvent(const net::GameEventMsg& e) {
    if (m_server) m_server->relayEvent(e);
}

void NetModule::sendEventTo(uint8_t playerId, uint16_t kind, const std::vector<uint8_t>& payload) {
    if (m_server) m_server->sendEventTo(playerId, kind, payload);
}

void NetModule::setPlayerGroup(uint8_t playerId, uint16_t group) {
    if (m_server) m_server->setGroup(playerId, group);
}

uint16_t NetModule::playerGroup(uint8_t playerId) const { return m_server ? m_server->group(playerId) : 0; }

void NetModule::showGroups(uint8_t playerId, std::vector<uint16_t> groups) {
    if (m_server) m_server->showGroups(playerId, std::move(groups));
}

void NetModule::setBodyGroup(uint16_t netId, uint16_t group) {
    if (m_server) m_server->setBodyGroup(netId, group);
}

void NetModule::setSolid(uint8_t playerId, bool solid) {
    if (m_server) m_server->setSolid(playerId, solid);
}

void NetModule::fixedUpdate(const FixedUpdateContext& ctx) {
    if (m_role == Role::Client) driveClientBodies(ctx.fixedDt);
    syncRemoteCapsules(ctx.fixedDt);
}

// A client simulates its copies of the host's bodies too (so walking into
// a crate pushes it right away, no round trip), and steers each one toward
// where the host has it: the host's state, ~100 ms old, carried forward by
// its velocity to about now. The steering is a velocity blend, not a
// teleport, so local contacts stay stable; far off (a reset, a missed
// tumble) it jumps. A body the host has asleep and we have in the same
// place is left alone, so settled piles sleep on the client as well.
void NetModule::driveClientBodies(float dt) {
    if (!m_rigid || !m_client) return;
    RigidWorld& w = m_rigid->world();
    const double t = now();
    const float lead = static_cast<float>(m_config.interpolationDelay);
    const float blend = 1.0f - std::exp(-kSteerRate * dt);
    net::NetBodyState s;
    for (const auto& [id, b] : m_bodies) {
        if (!m_client->body(id, t, s)) continue;
        const glm::vec3 target = s.sleeping ? s.position : s.position + s.velocity * lead;
        const glm::vec3 err = target - w.position(b);
        const glm::quat q = w.rotation(b);
        glm::quat dq = s.rotation * glm::inverse(q);
        if (dq.w < 0.0f) dq = -dq; // the short way round
        const float angle = 2.0f * std::acos(std::min(1.0f, dq.w));
        if (glm::length(err) > kSnapDistance) {
            w.setTransform(b, target, s.rotation);
            w.setVelocity(b, s.velocity);
            w.setAngularVelocity(b, glm::vec3(0.0f));
            continue;
        }
        if (s.sleeping && glm::length(err) < kRestError && angle < kRestAngle) continue;
        const bool pushing = m_hasLocal && glm::length(w.position(b) - m_local.position) < kNearPlayer &&
                             glm::length(glm::vec2(m_local.velocity.x, m_local.velocity.z)) > kSettleSpeed;
        if (s.sleeping && !pushing && glm::length(w.velocity(b)) < kSettleSpeed) {
            // Settled on the host, (nearly) still here: slide it the last
            // bit into place. Velocity steering alone stalls here, eaten
            // by ground friction a few centimetres short. Not while we're
            // walking into it: that's us starting to push it.
            w.setTransform(b, glm::mix(w.position(b), target, blend), glm::slerp(q, s.rotation, blend));
            w.setVelocity(b, glm::vec3(0.0f));
            w.setAngularVelocity(b, glm::vec3(0.0f));
            continue;
        }
        const glm::vec3 wantV = s.velocity + err * kPositionGain;
        w.setVelocity(b, glm::mix(w.velocity(b), wantV, blend));
        const float sinHalf = std::sqrt(std::max(0.0f, 1.0f - dq.w * dq.w));
        const glm::vec3 axis = sinHalf > 1e-4f ? glm::vec3(dq.x, dq.y, dq.z) / sinHalf : glm::vec3(0.0f);
        w.setAngularVelocity(b, glm::mix(w.angularVelocity(b), axis * (angle * kPositionGain), blend));
    }
}

// Other players push crates and block us through a kinematic capsule each.
void NetModule::syncRemoteCapsules(float dt) {
    if (!m_rigid) return;
    RigidWorld& w = m_rigid->world();
    // Input replay: players don't block each other (the host's characters
    // don't collide with one another), so a client's prediction may not
    // bump into stand-ins the host doesn't have either.
    const bool replay = m_hostingReplay || (m_client && m_client->inputReplay()) || !standIns;
    // A spectator (NetServer::setSolid false) mustn't touch the ball.
    auto ghost = [this](uint8_t id) { return m_server && !m_server->solid(id); };
    for (auto it = m_capsules.begin(); it != m_capsules.end();) {
        const bool present = !replay && !m_replayed.count(it->first) && !ghost(it->first) &&
                             std::any_of(m_remote.begin(), m_remote.end(), [&](const net::RemotePlayer& p) { return p.id == it->first && p.hasState; });
        if (present) { ++it; continue; }
        w.remove(it->second);
        it = m_capsules.erase(it);
    }
    for (const net::RemotePlayer& p : m_remote) {
        if (replay || !p.hasState || ghost(p.id)) continue;
        const glm::vec3 centre = p.state.position + glm::vec3(0.0f, kCapsuleCentre, 0.0f);
        auto it = m_capsules.find(p.id);
        if (it == m_capsules.end()) {
            RigidWorld::BodyDesc d;
            d.shape = RigidWorld::Shape::Capsule;
            d.radius = kCapsuleRadius;
            d.halfHeight = kCapsuleHalfHeight;
            d.motion = RigidWorld::Motion::Kinematic;
            d.position = centre;
            const RigidWorld::BodyId b = w.add(d);
            if (b != RigidWorld::kNoBody) m_capsules[p.id] = b;
            continue;
        }
        const glm::quat upright(1.0f, 0.0f, 0.0f, 0.0f);
        if (glm::length(w.position(it->second) - centre) > kSnapDistance) w.setTransform(it->second, centre, upright);
        else w.moveKinematic(it->second, centre, upright, dt);
    }
}

void NetModule::sendVoice(net::VoiceChannel channel, uint16_t seq, const std::vector<uint8_t>& opusFrame) {
    if (m_server) m_server->sendVoice(net::VoiceMsg{ 0, channel, seq, opusFrame });
    else if (m_client) m_client->sendVoice(channel, seq, opusFrame);
}

void NetModule::update(const UpdateContext& ctx) {
    if (m_enet) {
        // G823: "packet waited for the frame", per frame in the benchmark report and as a capture counter (an upper bound, see
        // net::EnetTransport::takePacketWait). Nothing while no packet came in.
        const net::EnetTransport::PacketWait w = m_enet->takePacketWait();
        if (w.packets > 0) {
            static const uint32_t waitedId = Profiler::get().intern("packet waited for the frame (ms, upper bound)");
            Profiler::get().counter(waitedId, w.maxMs);
            if (BenchRecorder* bench = m_app ? m_app->benchmark() : nullptr) {
                bench->addPart("Net: packet waited for the frame (avg, upper bound)", w.averageMs);
                bench->setCount("Net: packet wait longest (ms)", w.maxMs);
                bench->setCount("Net: packets this frame", static_cast<double>(w.packets));
            }
        }
    }
    if (m_joinAgainAt >= 0.0 && now() >= m_joinAgainAt && m_role == Role::Offline) {
        m_joinAgainAt = -1.0;
        const std::string address = m_joinAddress;
        std::string error;
        if (!join(address, m_joinPort, &error)) log::get(name())->warn("Can't join again: {}", error);
    }
    if (m_server) m_server->voice = voiceRules; // the host may change them while playing
    const double t = now();
    if (m_transport) m_transport->conditions = simulated;
    if (m_relayHost) m_relayHost->update(t);
    if (m_relayJoin) {
        updateRelayJoin(t);
        if (m_relayJoin) return; // still finding the server
    }
    if (m_tapeAwaitConnect) { // a replay of a join by code: the recording found the server (or didn't) here
        const std::string* line = m_app->replayData(kNetStream);
        if (line && line->rfind("relayfail ", 0) == 0) {
            const std::string why = line->substr(10);
            m_app->takeReplayData(kNetStream);
            leave();
            m_status = why;
            return;
        }
        if (!line || line->rfind("c ", 0) != 0) return; // still finding the server
        m_tapeAwaitConnect = false;
        std::string err;
        if (!m_client->connect("", 0, playerName, playerCharacter, &err)) {
            leave();
            m_status = "can't join: " + err;
            return;
        }
        m_status = "connecting";
    }
    if (m_server) {
        m_server->setLocalProfile(0, playerName, playerCharacter); // a look picked after hosting reaches everyone
        if (m_hasLocal) m_server->setLocalState(m_local);
        for (const auto& [slot, g] : m_localGuests)
            if (g.hasState) m_server->setLocalGuestState(static_cast<uint8_t>(slot), g.state);
        if (m_rigid) {
            RigidWorld& w = m_rigid->world();
            std::vector<net::NetBodyState> bodies;
            bodies.reserve(m_bodies.size());
            for (const auto& [id, body] : m_bodies) {
                net::NetBodyState s;
                s.id = id;
                s.position = w.position(body);
                s.rotation = w.rotation(body);
                s.velocity = w.velocity(body);
                s.sleeping = !w.isActive(body);
                bodies.push_back(s);
            }
            m_server->setBodies(bodies);
            if (m_netHits) batchHits();
        }
        pollBreaks();
        if (fogOfWar && m_visibility) {
            m_visibility->settings = visibilitySettings;
            std::vector<net::Visibility::Player> players;
            if (m_hasLocal) players.push_back({ 0, m_local.position, m_local.velocity });
            for (const auto& [slot, g] : m_localGuests)
                if (const uint8_t id = m_server->localGuestId(static_cast<uint8_t>(slot)); id && g.hasState)
                    players.push_back({ id, g.state.position, g.state.velocity });
            for (const net::RemotePlayer& p : m_server->players(t))
                if (p.hasState) players.push_back({ p.id, p.state.position, p.state.velocity });
            m_visibility->update(t, players);
        }
        m_server->update(t);
        runReplayedPlayers(static_cast<double>(ctx.dt));
        m_remote = m_server->players(t);
    } else if (m_client) {
        m_client->setProfile(playerName, playerCharacter); // ... and after joining
        if (m_hasLocal) m_client->setLocalState(m_local);
        for (const auto& [slot, g] : m_localGuests)
            if (g.hasState) m_client->setGuestState(static_cast<uint8_t>(slot), g.state);
        const auto before = m_client->status();
        m_client->update(t);
        m_remote = m_client->players(t);
        const auto status = m_client->status();
        bool stalled = false;
        if (status == net::NetClient::Status::Connected) {
            if (before != status) log::get(name())->info("Connected as player {}", m_client->playerId());
            // G862: in only once the game has been arriving for kSettleSeconds; frozen (no new snapshot) for kStallSeconds is
            // a leave. Time counts per update, a long frame as 0.25 s at most, so a loading hitch is neither.
            const double step = std::min(static_cast<double>(ctx.dt), 0.25);
            m_connectedFor += step;
            if (m_client->hasSnapshot() && (!m_snapshotSeenOnce || m_client->newestSnapshotMs() != m_snapshotSeen)) {
                m_snapshotSeen = m_client->newestSnapshotMs();
                m_snapshotSeenOnce = true;
                m_stalledFor = 0.0;
            } else {
                m_stalledFor += step;
            }
            if (!m_joinedOnce && m_snapshotSeenOnce && m_connectedFor >= kSettleSeconds) {
                m_joinedOnce = true;
                m_avoidPort = 0;
            }
            stalled = m_stalledFor >= kStallSeconds && !playingTape(); // a replay plays what was recorded, gaps too
            m_status = "connected as player " + std::to_string(m_client->playerId());
        }
        if (stalled || status == net::NetClient::Status::Rejected || status == net::NetClient::Status::Disconnected) {
            std::string why = m_client->statusText();
            if (m_secure && !m_secure->failure().empty()) why = m_secure->failure(); // the encryption said why
            if (stalled) {
                why = "the game stopped arriving from the host: connected, but nothing new for " + std::to_string(int(kStallSeconds)) + " s";
                if (m_secure && m_secure->dataBeforeHello() > 0)
                    why += " (the host was still sending to an earlier run of this game on this computer)";
            }
            if (before != status || stalled) {
                if (!stalled && m_client->endedByServer()) log::get(name())->info("Left the game: {}", why); // the host ended it or kicked us: not a fault
                else log::get(name())->warn("Left the game: {}", why);
            }
            const bool again = !m_joinedOnce && (stalled || status == net::NetClient::Status::Disconnected) && !m_client->endedByServer() &&
                               !playingTape() && m_joinTry > 0 && m_joinTry < kJoinTries && !m_joinAddress.empty();
            if (again && m_enet) m_avoidPort = m_enet->port(); // the next try from another port (G862)
            leave();
            m_status = why.empty() ? "disconnected" : why;
            if (again) {
                const double wait = std::min(8.0, double(1 << std::min(m_joinTry - 1, 3)));
                ++m_joinTry;
                m_joinAgainAt = now() + wait;
                m_status = "joining again in " + std::to_string(int(wait)) + " s";
                log::get(name())->info("Joining again in {:.0f} s (try {} of {})", wait, m_joinTry, kJoinTries);
            } else {
                m_joinTry = 0;
            }
        }
    }
    logLanes(t);
    // Panel bandwidth, once a second.
    if (t - m_statTime >= 1.0) {
        uint64_t sent = 0, received = 0;
        if (m_client) { const auto s = m_client->stats(); sent = s.bytesSent; received = s.bytesReceived; }
        if (m_server) for (const auto& p : m_remote) { const auto s = m_server->stats(p.id); sent += s.bytesSent; received += s.bytesReceived; }
        const double span = m_statTime > 0.0 ? t - m_statTime : 1.0;
        m_upKbps = sent >= m_lastSent ? static_cast<float>(static_cast<double>(sent - m_lastSent) * 8.0 / 1000.0 / span) : 0.0f;
        m_downKbps = received >= m_lastReceived ? static_cast<float>(static_cast<double>(received - m_lastReceived) * 8.0 / 1000.0 / span) : 0.0f;
        m_lastSent = sent;
        m_lastReceived = received;
        m_statTime = t;
    }
}

void NetModule::searchLan() {
    if (m_role != Role::Offline) return;
    // One socket for the whole search: hosts on a VPN announce themselves
    // to it between searches, and what it found stays listed.
#if KHY_NET_UDP
    if (!m_search) {
        m_search = std::make_unique<net::EnetTransport>();
        m_search->setDiscoveryPorts(kDefaultPort, static_cast<uint16_t>(kDefaultPort + kPortRange - 1));
    }
    m_search->discover(kDefaultPort, static_cast<uint16_t>(kDefaultPort + kPortRange - 1));
    m_searchUntil = now() + 1.0;
#endif
}

bool NetModule::searchingLan() const {
#if KHY_NET_UDP
    return m_search && now() < m_searchUntil;
#else
    return false; // a browser can't search the LAN
#endif
}

std::vector<NetModule::LanGame> NetModule::lanGames() const {
    std::vector<LanGame> out;
#if KHY_NET_UDP
    if (!m_search) return out;
    for (const auto& g : m_search->lanGames()) {
        // info = "name|players/max|gameId"
        LanGame l;
        l.address = g.address;
        l.port = g.port;
        l.hostName = g.info;
        std::string game;
        if (size_t a = g.info.find('|'); a != std::string::npos) {
            l.hostName = g.info.substr(0, a);
            const size_t b = g.info.find('|', a + 1);
            l.players = g.info.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
            if (b != std::string::npos) game = g.info.substr(b + 1);
        }
        l.ours = game == m_config.gameId;
        out.push_back(std::move(l));
    }
#endif
    std::stable_partition(out.begin(), out.end(), [](const LanGame& g) { return g.ours; });
    return out;
}

void NetModule::lanSearchUi() {
#if KHY_NET_UDP
    if (ui::button(tb::Search, "Search LAN", "Look for games hosted on this network.")) searchLan();
    if (!m_search) return;
#else
    gui::textDisabled("No LAN search in a browser: type the host's address");
    return;
#endif
    gui::sameLine();
    const std::vector<LanGame> games = lanGames();
    gui::textDisabled(searchingLan() ? "searching..." : "%zu found", games.size());
    for (const LanGame& g : games) {
        const std::string& hostName = g.hostName;
        const std::string& players = g.players;
        gui::pushId(static_cast<int>(g.port) ^ static_cast<int>(std::hash<std::string>{}(g.address)));
        const bool ours = g.ours;
        gui::beginDisabled(!ours);
        if (ui::button(tb::Login, "Join", "Join this game.")) {
            const std::string address = g.address;
            const uint16_t port = g.port;
            join(address, port);
            gui::endDisabled();
            gui::popId();
            return; // m_search is gone
        }
        gui::endDisabled();
        gui::sameLine();
        gui::text("%s  %s  %s:%u%s", hostName.c_str(), players.c_str(), g.address.c_str(), g.port, ours ? "" : "  (another game)");
        gui::popId();
    }
}

const std::vector<server::DirectoryEntry>& NetModule::directoryServers() const {
    static const std::vector<server::DirectoryEntry> none;
    if (m_browseWeb) return m_webBrowser ? m_webBrowser->servers() : none;
#if KHY_NET_UDP
    return m_browser ? m_browser->servers() : none;
#else
    return none;
#endif
}

bool NetModule::browseDirectory(const std::string& directory, std::string* error) {
    std::string host;
    uint16_t port = 0;
    const bool url = directory.rfind("ws://", 0) == 0 || directory.rfind("wss://", 0) == 0;
    if (url) host = directory; // used as it is
    else if (!server::splitHostPort(directory, host, port)) {
        m_browseStatus = "'" + directory + "' isn't host:port";
        if (error) *error = m_browseStatus;
        return false;
    }
#if KHY_NET_UDP
    m_browseWeb = url; // the desktop asks over UDP unless given a ws:// URL
#else
    m_browseWeb = true; // a browser has no UDP: it asks over WebSocket
#endif
    if (m_browseWeb) {
        if (!m_webBrowser) m_webBrowser = std::make_unique<server::DirectoryWebBrowser>();
        std::string e;
        if (!m_webBrowser->query(host, port, m_config.gameId, &e)) {
            m_browseStatus = e;
            if (error) *error = e;
            return false;
        }
        m_browseStatus = "asking " + directory + "...";
        m_browseUntil = now() + 5.0;
        return true;
    }
#if KHY_NET_UDP
    if (!m_browser) m_browser = std::make_unique<server::DirectoryBrowser>();
    std::string e;
    if (!m_browser->query(host, port, m_config.gameId, &e)) {
        m_browseStatus = e;
        if (error) *error = e;
        return false;
    }
    m_browseStatus = "asking " + directory + "...";
    m_browseUntil = now() + 3.0;
    return true;
#else
    return false; // not reached: a browser always asks over WebSocket
#endif
}

void NetModule::pollServerList() {
    bool answered = false, failed = false;
    if (m_webBrowser && !m_webBrowser->done()) {
        m_webBrowser->update();
        if (m_webBrowser->done()) {
            const size_t n = m_webBrowser->servers().size();
            m_browseStatus = !m_webBrowser->error().empty() ? m_webBrowser->error() : std::to_string(n) + (n == 1 ? " server" : " servers");
            log::get(name())->info("Server list: {}", m_browseStatus);
            answered = m_webBrowser->error().empty();
            failed = !answered;
        } else if (now() > m_browseUntil && m_browseStatus.rfind("asking", 0) == 0) {
            m_browseStatus = "no answer (is the address right, and the directory running?)";
            log::get(name())->info("Server list: {}", m_browseStatus);
            failed = true;
        }
    }
#if KHY_NET_UDP
    if (m_browser && !m_browser->done()) {
        m_browser->update();
        if (m_browser->done()) {
            m_browseStatus = std::to_string(m_browser->servers().size()) + (m_browser->servers().size() == 1 ? " server" : " servers");
            log::get(name())->info("Server list: {}", m_browseStatus);
            answered = true;
        } else if (now() > m_browseUntil && m_browseStatus.rfind("asking", 0) == 0) {
            m_browseStatus = "no answer (is the address right, and the directory running?)";
            log::get(name())->info("Server list: {}", m_browseStatus);
            failed = true;
        }
    }
#endif
    if (!m_listJoinWanted || (!answered && !failed)) return;
    m_listJoinWanted = false;
    if (failed) {
        log::get(name())->error("KHY_NET=list: no server to join: {}", m_browseStatus);
        return;
    }
    std::string why;
    const std::vector<server::DirectoryEntry>& listed = directoryServers();
    const int pick = net::pickListedServer(listed, m_listJoinName, net::kProtocolVersion, hasJoinPassword(), listJoinsOverUdp(), &why);
    if (pick < 0) {
        log::get(name())->error("KHY_NET=list: no server to join: {}", why);
        return;
    }
    const server::DirectoryEntry& e = listed[static_cast<size_t>(pick)];
    log::get(name())->info("Server list: joining '{}' at {}", e.name, net::joinAddressText(e.address, e.port));
    // As a join: from here on (this frame, below) it is recorded and played back like KHY_NET=join:ADDRESS:PORT.
    m_envMode = "join:" + e.address + ":" + std::to_string(e.port);
}

bool NetModule::listJoinsOverUdp() {
#if KHY_NET_UDP
    return true;
#else
    return false;
#endif
}

bool NetModule::joinListed(const server::DirectoryEntry& entry, std::string* error) {
    if (entry.password && !hasJoinPassword()) {
        const std::string why = "'" + entry.name + "' needs a password: set it first, then Join";
        m_browseStatus = why;
        if (error) *error = why;
        return false;
    }
    return join(entry.address, entry.port, error);
}

void NetModule::directoryUi() {
    gui::textUnformatted("Internet servers");
    gui::inputTextWithHint("##directory", "directory host:port", m_directoryInput, sizeof(m_directoryInput));
    ui::tip("A game directory server (host:port) to list public games from.");
    gui::sameLine();
    gui::beginDisabled(m_directoryInput[0] == 0);
    if (ui::button(tb::Refresh, "Refresh", "Ask the directory for its list of games again.")) browseDirectory(m_directoryInput);
    gui::endDisabled();
    if (!m_browseStatus.empty()) gui::textDisabled("%s", m_browseStatus.c_str());
    else if (m_directoryInput[0] == 0) gui::textDisabled("No server list set: type a directory's address (docs/SERVER_HOSTING.md)");
    for (const server::DirectoryEntry& e : directoryServers()) {
        gui::pushId(static_cast<int>(e.port) ^ static_cast<int>(std::hash<std::string>{}(e.address)));
        const bool sameVersion = e.protocol == net::kProtocolVersion;
        const bool full = e.maxPlayers > 0 && e.players >= e.maxPlayers;
#if KHY_NET_UDP
        const bool noBrowsers = false;
#else
        const bool noBrowsers = !e.browsers; // this game can only join over WebSocket
#endif
        gui::beginDisabled(!sameVersion || full || noBrowsers);
        const bool clicked = ui::button(tb::Login, "Join", "Join this game.");
        gui::endDisabled();
        gui::sameLine();
        gui::text("%s  %u/%u%s  %s:%u", e.name.c_str(), e.players, e.maxPlayers, e.password ? "  (password)" : "", e.address.c_str(), e.port);
        if (!sameVersion) {
            gui::sameLine();
            gui::textDisabled(e.protocol > net::kProtocolVersion ? "(newer version)" : "(older version)");
        } else if (full) {
            gui::sameLine();
            gui::textDisabled("(full)");
        } else if (noBrowsers) {
            gui::sameLine();
            gui::textDisabled("(no browser players)");
        }
        gui::popId();
        if (clicked) {
            server::DirectoryEntry chosen;
            chosen = e; // joining may ask the directory again and replace the list
            joinListed(chosen);
            break;
        }
    }
}

void NetModule::renderUi() {
    const float s = gui::fontSize() / 13.0f;
    gui::setNextWindowSize(glm::vec2(320 * s, 0), gui::Cond::FirstUseEver);
    if (!gui::begin(ui::title(tb::Network, "Network").c_str())) { gui::end(); return; }
    gui::textWrapped("%s", m_status.c_str());
    if (const std::string code = joinCode(); !code.empty()) {
        gui::text("Join code: %s", code.c_str());
        gui::sameLine();
        if (ui::button(tb::Copy, "Copy", "Copy the join code to the clipboard.")) gui::setClipboardText(code.c_str());
    }
    if (m_role == Role::Client && !m_serverMessage.empty()) gui::textWrapped("Server: %s", m_serverMessage.c_str());
    if (m_role == Role::Offline) {
        if (gui::inputText("Name", m_nameInput, sizeof(m_nameInput))) playerName = m_nameInput;
        ui::tip("Your name as other players see it.");
        if (gui::inputText("Password", m_passwordInput, sizeof(m_passwordInput), gui::InputTextFlags::Password)) m_config.password = m_passwordInput;
        ui::tip("A password players need to join your game. Empty: anyone can join.");
        if (ui::button(tb::Server, "Host", "Host a game others can join.")) host(0);
        gui::sameLine();
        gui::checkbox("Input replay (competitive)", &inputReplay);
        ui::tip("Competitive mode: the host replays every player's input instead of trusting their results.");
        gui::separator();
        gui::inputText("Address or code", m_addressInput, sizeof(m_addressInput));
        ui::tip("The host's address (host or host:port) or a join code.");
        gui::inputInt("Port", &m_portInput);
        ui::tip("The host's port, when the address has none.");
        m_portInput = std::clamp(m_portInput, 1, 65535);
        if (ui::button(tb::Login, "Join", "Join the game at that address.")) join(m_addressInput, static_cast<uint16_t>(m_portInput));
        gui::separator();
        lanSearchUi();
        gui::separator();
        directoryUi();
    } else {
        if (ui::button(tb::Logout, m_role == Role::Host ? "Stop hosting" : "Leave", m_role == Role::Host ? "Stop the game for everyone." : "Leave the game.")) leave();
        gui::text("Up %.1f kbit/s, down %.1f kbit/s", static_cast<double>(m_upKbps), static_cast<double>(m_downKbps));
        gui::sameLine();
        ui::info("Network traffic: kilobits per second sent (up) and received (down). A home connection carries thousands; a game under 100 is light.");
        for (const auto& [slot, g] : m_localGuests) {
            const uint8_t id = localPlayerId(slot);
            if (id) gui::text("On this screen: %u %s", id, g.name.c_str());
            else gui::textDisabled("On this screen: %s (not in the game)", g.name.c_str());
        }
        if (m_client) {
            const auto st = m_client->stats();
            gui::text("Host: RTT %.0f ms, loss %.1f%%", static_cast<double>(st.rttMs), static_cast<double>(st.lossPercent));
            gui::sameLine();
            ui::info("RTT (round-trip time): how long a message takes to the host and back, in milliseconds. Loss: the share of messages that never arrived.", "Under 100 ms and under 1% play well. A wired connection or a nearer host lowers both.");
            if (m_client->inputReplay()) gui::text("Input replay: %zu corrections", predictionCorrections());
        }
        if (gui::beginTable("peers", 3, gui::TableFlags::SizingStretchProp)) {
            gui::tableSetupColumn("Player");
            gui::tableSetupColumn("RTT");
            gui::tableSetupColumn("Loss");
            gui::tableHeadersRow();
            for (const auto& p : m_remote) {
                gui::tableNextRow();
                gui::tableNextColumn();
                gui::text("%u %s", p.id, p.name.c_str());
                if (m_server) {
                    const auto st = m_server->stats(p.id);
                    gui::tableNextColumn();
                    gui::text("%.0f ms", static_cast<double>(st.rttMs));
                    gui::tableNextColumn();
                    gui::text("%.1f%%", static_cast<double>(st.lossPercent));
                } else {
                    gui::tableNextColumn();
                    gui::textDisabled("-");
                    gui::tableNextColumn();
                    gui::textDisabled("-");
                }
            }
            gui::endTable();
        }
        if (m_server) {
            gui::text("Corrections sent: %zu, bad packets: %zu", m_server->corrections(), m_server->badPackets());
            gui::sameLine();
            ui::info("Corrections: times the host told a player where they really are (their own guess was off). Bad packets: messages that could not be read and were thrown away.");
            if (m_hostingReplay) gui::text("Input replay: %zu players moved here", m_replayed.size());
            gui::checkbox("Check moves (walls, flying)", &checkMoves);
            ui::tip("The host turns down moves through walls and flying (against cheating).");
            if (m_moveCheck) {
                gui::text("Refused: %zu through walls, %zu flying", m_moveCheck->throughWalls, m_moveCheck->flying);
                gui::sameLine();
                ui::info("Moves the host refused because a player would have gone through a wall or flown: a cheat, or a bad connection.");
            }
            gui::text("Spawned objects: %zu, breakables: %zu", m_spawned.size(), m_breakables.size());
            gui::sameLine();
            ui::info("Things the host made during play that every player sees, and the breakable ones among them.");
        }
    }
    const bool badOpen = gui::collapsingHeader("Simulate a bad connection");
    ui::tip("Add lag, jitter and loss to feel how the game plays on a poor network.");
    if (badOpen) {
        gui::sliderFloat("Lag (ms, one way)", &simulated.latencyMs, 0.0f, 500.0f, "%.0f");
        ui::tip("Delay added to every packet, one way.");
        gui::sliderFloat("Jitter (ms)", &simulated.jitterMs, 0.0f, 100.0f, "%.0f");
        ui::tip("Random variation of that delay.");
        gui::sliderFloat("Loss (%)", &simulated.lossPercent, 0.0f, 50.0f, "%.0f");
        ui::tip("Share of packets dropped.");
    }
    gui::end();
}

} // namespace khy
