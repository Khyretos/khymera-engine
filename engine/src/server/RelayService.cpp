#include "khy/server/RelayService.h"

#include "khy/PackSeal.h"
#include "khy/server/DirectoryNet.h"
#include "khy/net/EnetTransport.h"
#include "khy/net/WebSocketTransport.h"

#include <monocypher.h>

#include <algorithm>

namespace khy::server {

using namespace net;

namespace {
constexpr double kUnansweredSession = 15.0; // a Lookup nobody followed up
constexpr size_t kMaxRelayedDatagram = 1500;
} // namespace

size_t RelayCore::sessions() const {
    return static_cast<size_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const Session& s) { return s.used; }));
}

void RelayCore::refuse(const std::string& host, uint16_t port, const std::string& why) {
    if (send) send(0, host, port, relay::encode(relay::Refused{ why }));
}

std::string RelayCore::freshCode() const {
    for (int tries = 0; tries < 16; ++tries) {
        const std::string c = newJoinCode();
        if (!c.empty() && !m_servers.count(c)) return c;
    }
    return {};
}

void RelayCore::endSession(Session& s) {
    m_byClient.erase({ s.clientHost, s.clientPort });
    crypto_wipe(s.token.data(), s.token.size());
    s = Session{};
}

bool RelayCore::spend(Session& s, bool toServer, size_t bytes, double now) {
    // A token bucket per direction: a second's worth at most.
    const double rate = m_limits.bytesPerSecond;
    const double dt = std::max(0.0, now - s.budgetAt);
    s.budgetAt = now;
    s.toServerBudget = std::min(rate, s.toServerBudget + dt * rate);
    s.toClientBudget = std::min(rate, s.toClientBudget + dt * rate);
    double& b = toServer ? s.toServerBudget : s.toClientBudget;
    if (b < static_cast<double>(bytes)) return false;
    b -= static_cast<double>(bytes);
    return true;
}

void RelayCore::receive(size_t socket, const std::string& host, uint16_t port, const uint8_t* data, size_t size, double now) {
    if (size == 0 || size > kMaxRelayedDatagram) {
        ++m_refused;
        return;
    }
    if (socket == 0) onMain(host, port, data, size, now);
    else if (socket <= m_slots.size()) onSlot(socket - 1, host, port, data, size, now);
}

RelayCore::RelayCore(Limits limits) : m_limits(limits), m_slots(limits.slots) {
    m_match.send = [this](const std::string& host, uint16_t port, const std::vector<uint8_t>& data) {
        if (send) send(0, host, port, data);
    };
    m_match.log = [this](const std::string& line) {
        if (log) log(line);
    };
}

void RelayCore::onMain(const std::string& host, uint16_t port, const uint8_t* data, size_t size, double now) {
    if (!relay::isRelayDatagram(data, size)) {
        // A relayed player's game packet: on to their server, from their slot.
        auto it = m_byClient.find({ host, port });
        if (it == m_byClient.end()) {
            ++m_refused; // a stranger: never forwarded anywhere
            return;
        }
        Session& s = m_slots[it->second];
        if (s.serverHost.empty() || !spend(s, true, size, now)) return; // the server hasn't opened its side yet, or over the cap
        s.lastActivity = now;
        s.active = true;
        m_bytes += size;
        if (send) send(it->second + 1, s.serverHost, s.serverPort, std::vector<uint8_t>(data, data + size));
        return;
    }
    const std::vector<uint8_t> d(data, data + size);
    const auto type = relay::typeOf(d);
    if (!type) {
        ++m_refused;
        return;
    }
    switch (*type) {
    case relay::Type::Register: {
        if (!m_registers.allow(host, now)) {
            ++m_refused;
            return;
        }
        const auto m = relay::decodeRegister(d);
        if (!m) {
            ++m_refused;
            return;
        }
        // Its code again (a heartbeat, a restart, a new home address), if the secret matches.
        std::string code;
        if (!m->code.empty()) {
            auto it = m_servers.find(m->code);
            // Free (it may have it back), or still its own if the secret matches.
            if (it == m_servers.end() || crypto_verify16(it->second.secret.data(), m->secret.data()) == 0) code = m->code;
        }
        if (code.empty()) {
            // A server re-registering without its code (it lost it): find it by secret and address.
            for (const auto& [c, s] : m_servers)
                if (s.host == host && s.port == port && crypto_verify16(s.secret.data(), m->secret.data()) == 0) code = c;
        }
        const bool fresh = code.empty() || !m_servers.count(code);
        if (fresh) {
            const size_t here = static_cast<size_t>(std::count_if(m_servers.begin(), m_servers.end(), [&](const auto& kv) { return kv.second.host == host; }));
            if (here >= m_limits.serversPerAddress || m_servers.size() >= m_limits.maxServers) {
                ++m_refused;
                refuse(host, port, "this relay is full (too many servers" + std::string(here >= m_limits.serversPerAddress ? " from your address)" : ")"));
                return;
            }
            if (code.empty()) code = freshCode();
            if (code.empty()) return;
        }
        Server& s = m_servers[code];
        s.code = code;
        s.game = m->game;
        s.host = host;
        s.port = port;
        s.secret = m->secret;
        s.key = m->serverKey;
        s.lastSeen = now;
        if (fresh && log) log("relay: server registered as " + formatJoinCode(code) + " (" + m->game + ", " + host + ")");
        if (send) send(0, host, port, relay::encode(relay::Registered{ code, host, port }));
        return;
    }
    case relay::Type::Queue: {
        const auto m = relay::decodeQueue(d);
        if (!m) {
            ++m_refused;
            return;
        }
        m_match.onQueue(host, port, *m, now);
        return;
    }
    case relay::Type::Leave: {
        if (const auto m = relay::decodeLeave(d)) m_match.onLeave(host, port, *m, now);
        return;
    }
    case relay::Type::Bye: {
        const auto m = relay::decodeBye(d);
        if (!m) return;
        for (auto it = m_servers.begin(); it != m_servers.end(); ++it) {
            if (it->second.host != host || it->second.port != port || crypto_verify16(it->second.secret.data(), m->secret.data()) != 0) continue;
            for (Session& s : m_slots)
                if (s.used && s.code == it->first) endSession(s);
            if (log) log("relay: " + formatJoinCode(it->first) + " closed");
            m_servers.erase(it);
            return;
        }
        return;
    }
    case relay::Type::Lookup: {
        const auto alias = m_aliases.find({ host, port });
        const std::string who = alias == m_aliases.end() ? host : alias->second;
        if (!m_lookups.allow(who, now)) {
            ++m_refused; // silently: an answer is what a guesser wants
            return;
        }
        const auto m = relay::decodeLookup(d);
        if (!m) {
            ++m_refused;
            return;
        }
        auto it = m_servers.find(m->code);
        if (it == m_servers.end() || it->second.game != m->game) {
            refuse(host, port, "no game with that code here (it may have closed; codes change when a server moves relay)");
            return;
        }
        const Server& srv = it->second;
        // One slot per player address: a repeated Lookup (its answer got lost) reuses it.
        size_t slot = m_slots.size();
        if (auto c = m_byClient.find({ host, port }); c != m_byClient.end()) {
            slot = c->second;
            endSession(m_slots[slot]);
        }
        const size_t fromHere = static_cast<size_t>(std::count_if(m_slots.begin(), m_slots.end(), [&](const Session& s) { return s.used && s.clientWho == who; }));
        const size_t forServer = static_cast<size_t>(std::count_if(m_slots.begin(), m_slots.end(), [&](const Session& s) { return s.used && s.code == srv.code; }));
        if (fromHere >= m_limits.sessionsPerClient || forServer >= m_limits.sessionsPerServer) {
            refuse(host, port, "too many joins at once; try again in a minute");
            return;
        }
        if (slot == m_slots.size())
            for (size_t i = 0; i < m_slots.size(); ++i)
                if (!m_slots[i].used) {
                    slot = i;
                    break;
                }
        if (slot == m_slots.size()) {
            refuse(host, port, "this relay is full right now; try again soon");
            return;
        }
        Session& s = m_slots[slot];
        s.used = true;
        if (!seal::randomBytes(s.token.data(), s.token.size())) {
            s = Session{};
            return;
        }
        s.code = srv.code;
        s.clientHost = host;
        s.clientPort = port;
        s.clientWho = who;
        s.started = s.lastActivity = s.budgetAt = now;
        s.toServerBudget = s.toClientBudget = m_limits.bytesPerSecond;
        m_byClient[{ host, port }] = slot;
        const uint16_t relayPort = slotPort ? slotPort(slot + 1) : 0;
        if (send) {
            send(0, host, port, relay::encode(relay::Found{ s.token, srv.host, srv.port, srv.key }));
            // A bridged browser: the server logs (and bans) its address; its punches there go nowhere.
            send(0, srv.host, srv.port, relay::encode(relay::Introduce{ s.token, who, port, relayPort }));
        }
        return;
    }
    default:
        ++m_refused; // Found, Introduce, ... are the relay's own: nobody sends them to it
        return;
    }
}

void RelayCore::onSlot(size_t slot, const std::string& host, uint16_t port, const uint8_t* data, size_t size, double now) {
    Session& s = m_slots[slot];
    if (!s.used) {
        ++m_refused;
        return;
    }
    if (relay::isRelayDatagram(data, size)) {
        // The server opening its side: it knows this join's token.
        const auto m = relay::decodeOpen(std::vector<uint8_t>(data, data + size));
        const auto srv = m_servers.find(s.code);
        if (!m || srv == m_servers.end() || srv->second.host != host || crypto_verify16(m->token.data(), s.token.data()) != 0) {
            ++m_refused;
            return;
        }
        s.serverHost = host;
        s.serverPort = port; // its router may have picked another port toward this one
        return;
    }
    if (host != s.serverHost || port != s.serverPort) {
        ++m_refused;
        return;
    }
    if (!spend(s, false, size, now)) return;
    s.lastActivity = now;
    m_bytes += size;
    if (send) send(0, s.clientHost, s.clientPort, std::vector<uint8_t>(data, data + size));
}

void RelayCore::update(double now) {
    m_match.update(now);
    for (auto it = m_servers.begin(); it != m_servers.end();) {
        if (now - it->second.lastSeen <= m_limits.serverTimeout) {
            ++it;
            continue;
        }
        for (Session& s : m_slots)
            if (s.used && s.code == it->first) endSession(s);
        if (log) log("relay: " + formatJoinCode(it->first) + " went quiet; forgotten");
        it = m_servers.erase(it);
    }
    for (Session& s : m_slots) {
        if (!s.used) continue;
        const double idle = now - s.lastActivity;
        if (idle > m_limits.sessionTimeout || (!s.active && idle > kUnansweredSession)) endSession(s);
    }
}

// ------------------------------------------------------------------ browsers

// A browser can't send UDP, so it can't punch or speak ENet. It opens
// ws://relay/join/<code>/<game>; the relay looks the code up for it from a
// socket of its own (forced through a slot, as a player whose router blocks
// punches) and connects to the server over ENet, then passes each message
// on, channel for channel. The game's encryption runs end to end between
// the browser and the server (SecureTransport over both), so the relay
// still only passes bytes it can't read.
class RelayBridge {
public:
    RelayBridge(RelayCore& core, uint16_t relayPort) : m_core(core), m_relayPort(relayPort) {}
    ~RelayBridge() {
        for (auto& [peer, l] : m_links) drop(l);
        m_ws.close();
    }

    bool start(uint16_t port, size_t maxLinks, std::string* error) {
        m_max = maxLinks;
        return m_ws.host(port, maxLinks, error);
    }
    size_t links() const { return m_links.size(); }
    std::function<void(const std::string&)> log;

    void update(double now) {
        std::vector<net::NetEvent> events;
        m_ws.poll(events);
        for (net::NetEvent& ev : events) {
            if (ev.type == net::NetEvent::Type::Connected) open(ev.peer, now);
            else if (ev.type == net::NetEvent::Type::Disconnected) close(ev.peer);
            else if (auto it = m_links.find(ev.peer); it != m_links.end()) toServer(ev.peer, it->second, ev);
        }
        for (auto it = m_links.begin(); it != m_links.end();) {
            if (pump(it->first, it->second, now)) ++it;
            else {
                drop(it->second);
                m_ws.disconnect(it->first);
                it = m_links.erase(it);
            }
        }
    }

private:
    struct Link {
        std::unique_ptr<net::EnetTransport> enet;
        std::unique_ptr<net::RelayJoin> join;
        net::PeerId server = net::kNoPeer;
        bool up = false;
        std::vector<std::pair<net::Channel, std::vector<uint8_t>>> waiting; // from the browser, before the server answered
        size_t waitingBytes = 0;
        std::string who, local;
        uint16_t localPort = 0;
        double started = 0;
    };
    static constexpr size_t kMaxWaiting = size_t{256} * 1024;
    static constexpr double kJoinTimeout = 15.0;

    void say(const std::string& line) { if (log) log(line); }

    void open(net::PeerId peer, double now) {
        // "/join/K7MQ2P/khy": the code, then the game it's for.
        const std::string path = m_ws.requestPath(peer);
        const std::string who = m_ws.address(peer);
        std::optional<std::string> code;
        std::string game;
        if (path.rfind("/join/", 0) == 0) {
            const std::string rest = path.substr(6);
            const size_t slash = rest.find('/');
            if (slash != std::string::npos) {
                code = net::normalizeJoinCode(rest.substr(0, slash));
                game = rest.substr(slash + 1);
            }
        }
        if (!code || game.empty() || game.size() > 64 || m_links.size() >= m_max) {
            m_ws.disconnect(peer);
            return;
        }
        // As many as one address may play at once (RelayCore refuses the rest only after asking, up to 15 s later).
        const auto fromHere = std::count_if(m_links.begin(), m_links.end(), [&](const auto& kv) { return kv.second.who == who; });
        if (static_cast<size_t>(fromHere) >= m_core.limits().sessionsPerClient) {
            m_ws.disconnect(peer);
            return;
        }
        Link l;
        l.who = who;
        l.started = now;
        l.enet = std::make_unique<net::EnetTransport>();
        std::string error;
        if (!l.enet->open(&error)) {
            say("relay: can't open a socket for a browser player: " + error);
            m_ws.disconnect(peer);
            return;
        }
        l.local = "127.0.0.1";
        l.localPort = l.enet->port();
        l.join = std::make_unique<net::RelayJoin>(*l.enet);
        l.join->forceRelay = true; // a browser can't take a direct route
        net::RelayJoin* join = l.join.get();
        l.enet->onRaw = [join](const std::string& h, uint16_t p, const std::vector<uint8_t>& d) { join->onDatagram(h, p, d); };
        m_core.setAlias(l.local, l.localPort, who);
        net::JoinTarget target;
        target.code = *code;
        target.relayHost = l.local;
        target.relayPort = m_relayPort;
        if (!l.join->start(target, game, now, &error)) {
            m_core.clearAlias(l.local, l.localPort);
            m_ws.disconnect(peer);
            return;
        }
        say("relay: a browser at " + who + " is joining " + net::formatJoinCode(*code));
        m_links.emplace(peer, std::move(l));
    }

    void close(net::PeerId peer) {
        auto it = m_links.find(peer);
        if (it == m_links.end()) return;
        drop(it->second);
        m_links.erase(it);
    }

    void drop(Link& l) {
        if (l.enet) {
            if (l.server != net::kNoPeer) l.enet->disconnect(l.server);
            std::vector<net::NetEvent> ignored;
            l.enet->poll(ignored); // the goodbye goes out
            l.enet->onRaw = nullptr;
            l.enet->close();
        }
        m_core.clearAlias(l.local, l.localPort);
    }

    void toServer(net::PeerId, Link& l, net::NetEvent& ev) {
        if (l.up) {
            l.enet->send(l.server, ev.channel, ev.data.data(), ev.data.size());
            return;
        }
        if (l.waitingBytes + ev.data.size() > kMaxWaiting) return; // dropped: the server isn't there yet
        l.waitingBytes += ev.data.size();
        l.waiting.emplace_back(ev.channel, std::move(ev.data));
    }

    // False: this link is over.
    bool pump(net::PeerId peer, Link& l, double now) {
        std::vector<net::NetEvent> events;
        l.enet->poll(events);
        if (l.join) {
            l.join->update(now);
            if (!l.join->done()) {
                if (now - l.started < kJoinTimeout) return true;
                say("relay: a browser player's join timed out");
                return false;
            }
            if (l.join->state() == net::RelayJoin::State::Failed) {
                say("relay: a browser player's join failed: " + l.join->error());
                return false;
            }
            std::string error;
            l.server = l.enet->connect(l.join->connectHost(), l.join->connectPort(), &error);
            l.join.reset();
            l.enet->onRaw = nullptr;
            if (l.server == net::kNoPeer) {
                say("relay: can't connect a browser player on: " + error);
                return false;
            }
            return true;
        }
        for (const net::NetEvent& e : events) {
            if (e.peer != l.server) continue;
            if (e.type == net::NetEvent::Type::Connected) {
                say("relay: the browser at " + l.who + " is in");
                l.up = true;
                for (auto& [channel, data] : l.waiting) l.enet->send(l.server, channel, data.data(), data.size());
                l.waiting.clear();
                l.waitingBytes = 0;
            } else if (e.type == net::NetEvent::Type::Disconnected) {
                return false;
            } else {
                m_ws.send(peer, e.channel, e.data.data(), e.data.size());
            }
        }
        return l.up || now - l.started < kJoinTimeout;
    }

    RelayCore& m_core;
    uint16_t m_relayPort;
    size_t m_max = 0;
    net::WebSocketTransport m_ws;
    std::map<net::PeerId, Link> m_links;
};

// ------------------------------------------------------------------ service

RelayService::RelayService() = default;
RelayService::~RelayService() { stop(); }

bool RelayService::start(uint16_t port, size_t slots, std::string* error, bool browsers) {
    stop();
    if (static_cast<size_t>(port) + slots > 65535) {
        if (error) *error = "relay: port " + std::to_string(port) + " + " + std::to_string(slots) + " slots goes past 65535";
        return false;
    }
    for (size_t i = 0; i <= slots; ++i) {
        auto sock = std::make_unique<UdpSocket>();
        sock->maxDatagram = kMaxRelayedDatagram;
        if (!sock->open(static_cast<uint16_t>(port + i), error)) {
            if (error && i > 0) *error = "relay slot " + std::to_string(i) + ": " + *error + " (the relay needs UDP " + std::to_string(port) + "-" +
                                         std::to_string(port + slots) + ")";
            stop();
            return false;
        }
        m_sockets.push_back(std::move(sock));
    }
    m_port = port;
    RelayCore::Limits limits;
    limits.slots = slots;
    m_core = std::make_unique<RelayCore>(limits);
    m_core->send = [this](size_t socket, const std::string& host, uint16_t p, const std::vector<uint8_t>& data) {
        if (socket < m_sockets.size()) m_sockets[socket]->send(host, p, data);
    };
    m_core->slotPort = [this](size_t slot) { return static_cast<uint16_t>(m_port + slot); };
    m_core->log = [this](const std::string& line) { if (log) log(line); };
    m_browserError.clear();
    if (browsers) {
        m_bridge = std::make_unique<RelayBridge>(*m_core, port);
        m_bridge->log = [this](const std::string& line) { if (log) log(line); };
        if (!m_bridge->start(port, slots, &m_browserError)) m_bridge.reset();
    }
    return true;
}

void RelayService::stop() {
    m_bridge.reset();
    m_sockets.clear();
    m_core.reset();
}

bool RelayService::takesBrowsers() const { return m_bridge != nullptr; }
size_t RelayService::browsersBridged() const { return m_bridge ? m_bridge->links() : 0; }

bool RelayService::running() const { return !m_sockets.empty(); }

void RelayService::update(double now) {
    if (!m_core) return;
    for (size_t i = 0; i < m_sockets.size(); ++i)
        m_sockets[i]->receive([&](const std::string& host, uint16_t port, const uint8_t* data, size_t size) { m_core->receive(i, host, port, data, size, now); });
    if (m_bridge) m_bridge->update(now);
    m_core->update(now);
}

} // namespace khy::server
