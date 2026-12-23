// Credit: see khy/net/EnetTransport.h.
#include "khy/net/EnetTransport.h"

#include <enet/enet.h>

#if defined(_WIN32)
#include <mstcpip.h>
#ifndef SIO_UDP_CONNRESET // MinGW's headers lack it (Windows SDK: mstcpip.h)
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#endif

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <utility>

namespace khy::net {

namespace {

// enet_initialize/deinitialize are process-wide (WSAStartup on Windows):
// counted, so any number of transports can exist.
std::mutex g_initMutex;
int g_initCount = 0;
uint32_t g_bindHost = ENET_HOST_ANY; // setBindAddress
std::map<ENetHost*, EnetTransport*> g_hosts; // for the intercept callback (ENetHost has no user pointer)

bool retain() {
    std::lock_guard<std::mutex> lock(g_initMutex);
    if (g_initCount == 0 && enet_initialize() != 0) return false;
    ++g_initCount;
    return true;
}

void release() {
    std::lock_guard<std::mutex> lock(g_initMutex);
    if (--g_initCount == 0) enet_deinitialize();
}

int ENET_CALLBACK interceptThunk(ENetHost* host, ENetEvent*) {
    EnetTransport* t = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_initMutex);
        auto it = g_hosts.find(host);
        if (it != g_hosts.end()) t = it->second;
    }
    return t ? t->intercept() : 0;
}

void registerHost(ENetHost* host, EnetTransport* t) {
    std::lock_guard<std::mutex> lock(g_initMutex);
    g_hosts[host] = t;
    host->intercept = interceptThunk;
}

void unregisterHost(ENetHost* host) {
    std::lock_guard<std::mutex> lock(g_initMutex);
    g_hosts.erase(host);
}

// Discovery datagrams. 8-byte magics; see the class comment for why an
// ENet host can't mistake them for its own packets.
constexpr char kQuery[8] = { 'K', 'H', 'Y', '?', 'l', 'a', 'n', '1' };
constexpr char kAnswer[8] = { 'K', 'H', 'Y', '!', 'l', 'a', 'n', '1' };
constexpr size_t kMaxInfo = 200;

// A peer that answers nothing for this long is gone. Not less: a game that loads holds its loop, and with it its network,
// for as long as that one frame takes (6 s and more on a slow PC; at 3 s such a player was thrown out while loading).
constexpr uint32_t kSilentMinMs = 10000, kSilentMaxMs = 15000;

PeerId peerId(const ENetPeer* p) { return static_cast<PeerId>(reinterpret_cast<uintptr_t>(p->data)); }

double steadySeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// Datagrams of a sweep sent per poll(): a /24 tunnel's few thousand go
// out over a few frames, never filling the socket's send buffer.
constexpr size_t kSweepSlice = 256;

// A reliable packet left ENet's hands (confirmed, or its peer is gone): it no longer counts as waiting.
void ENET_CALLBACK reliableDone(ENetPacket* packet) { *static_cast<size_t*>(packet->userData) -= packet->dataLength; }

// What every socket of ours needs.
void setUp(ENetHost* host) {
    host->maximumPacketSize = EnetTransport::kMaxMessage;
    host->maximumWaitingData = EnetTransport::kMaxReceiveWaiting;
    enet_socket_set_option(host->socket, ENET_SOCKOPT_BROADCAST, 1);
#if defined(_WIN32)
    // A sweep asks addresses with no game: Windows would turn each "port
    // unreachable" that comes back into an error on the next receive,
    // and ENet would stop reading for that frame. Like any game server, ignore them.
    BOOL report = FALSE;
    DWORD bytes = 0;
    WSAIoctl(host->socket, SIO_UDP_CONNRESET, &report, sizeof report, nullptr, 0, &bytes, nullptr, nullptr);
#endif
}

} // namespace

bool enetRetain() { return retain(); }
void enetRelease() { release(); }

void setBindAddress(const std::string& ip) {
    ENetAddress a{};
    if (enet_address_set_host_ip(&a, ip.c_str()) == 0) g_bindHost = a.host;
    else g_bindHost = ENET_HOST_ANY;
}

uint32_t bindHost() { return g_bindHost; }

struct EnetTransport::Enet {
    // G854: what has gone to and come from one peer since it connected: payload bytes and packets.
    struct PeerTotals {
        uint64_t bytesSent = 0, bytesReceived = 0, packetsSent = 0, packetsReceived = 0;
    };
    ENetHost* host = nullptr;
    std::map<PeerId, ENetPeer*> peers;
    // G854: payload bytes sent to and received from each peer since it connected. ENet's own outgoingDataTotal and
    // incomingDataTotal are its bandwidth throttle's counts, zeroed every throttle interval (host.c), so a meter reading
    // them saw them go down and showed ~0 kbit/s ("all up" / "all down" in the [lanes] lines, G807 run on 64bfb2a0a).
    std::map<PeerId, PeerTotals> totals;
    // Hosting (G1009): the places held by nobody the game knows (freeHeldPlaces), and since when.
    struct Held {
        uint32_t connectId = 0;
        double since = 0.0;
    };
    std::map<ENetPeer*, Held> held;
    // Reliable bytes not yet confirmed, per place of the host (index in host->peers): a place's packets are all freed
    // before it is given out again, so it starts at 0 for the next peer.
    std::vector<size_t> unconfirmed;
    std::vector<PeerId> hungUp; // hung up on in send(): the next poll() says so
};

EnetTransport::EnetTransport() : m_enet(std::make_unique<Enet>()) {
    if (!retain()) m_port = 0; // every call then fails with a reason
    else m_initialized = true;
}

EnetTransport::~EnetTransport() {
    close();
    if (m_initialized) release();
}

std::string EnetTransport::boundAddress() const {
    ENetAddress a{};
    char ip[64] = {};
    if (!m_enet->host || enet_socket_get_address(m_enet->host->socket, &a) != 0 || enet_address_get_host_ip(&a, ip, sizeof ip) != 0) return {};
    return ip;
}

bool EnetTransport::host(uint16_t port, size_t maxPeers, std::string* error) {
    if (!m_initialized) {
        if (error) *error = "ENet failed to initialize (no sockets on this system?)";
        return false;
    }
    if (m_enet->host) {
        if (error) *error = "already open";
        return false;
    }
    ENetAddress address{};
    address.host = bindHost();
    address.port = port;
    m_enet->host = enet_host_create(&address, maxPeers, 2, 0, 0);
    if (!m_enet->host) {
        if (error) *error = "can't open UDP port " + std::to_string(port) + " (in use by another program or instance?)";
        return false;
    }
    m_port = m_enet->host->address.port;
    setUp(m_enet->host);
    m_enet->unconfirmed.assign(m_enet->host->peerCount, 0);
    registerHost(m_enet->host, this);
    m_announceAt = 0.0; // tell the tunnels right away
    m_hosting = true;
    return true;
}

uint16_t clientDiscoveryPort(uint16_t first, uint16_t last, uint32_t start, uint32_t i) {
    const uint32_t span = last >= first ? uint32_t(last - first) + 1u : 1u;
    return static_cast<uint16_t>(first + (start % span + i % span) % span);
}

bool EnetTransport::ensureClientHost(std::string* error) {
    if (m_enet->host) return true;
    if (!m_initialized) {
        if (error) *error = "ENet failed to initialize (no sockets on this system?)";
        return false;
    }
    // In the discovery range when there is one, where hosts announce
    // themselves (see the class comment); any free port otherwise.
    // G862: from a random port of the range, not its first one. A game killed and started again at once on the same PC took
    // the same port as before, and the host, still holding the old session for 3-10 s, kept sending it there: ENet tells
    // sessions apart by 2 bits only, so those packets often got into the new join (Windows client, 6bf8a6347: in 2 of 3
    // re-joins, the encryption check failed 0.6 s in, or the reliable order broke and the game stopped coming).
    // The start stays among the first kSweepPorts, the ones a host's tunnel announcements reach; a port to avoid (the one a
    // failed try of this join used) is taken only on a second pass, when nothing else is free.
    if (m_discoveryFirst) {
        const uint32_t span = uint32_t(m_discoveryLast - m_discoveryFirst) + 1u;
        const uint32_t heard = std::min<uint32_t>(span, kSweepPorts);
        const uint32_t start = (std::random_device{}() ^ static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count())) % heard; // determinism: ok (which network port to try first, never game state)
        for (int pass = 0; pass < 2 && !m_enet->host; ++pass)
            for (uint32_t i = 0; i < span && !m_enet->host; ++i) {
                const uint16_t port = clientDiscoveryPort(m_discoveryFirst, m_discoveryLast, start, i);
                if (pass == 0 && port == m_avoidClientPort) continue;
                if (pass == 1 && port != m_avoidClientPort) continue; // the others were all tried on the first pass
                ENetAddress address{};
                address.host = bindHost();
                address.port = static_cast<enet_uint16>(port);
                m_enet->host = enet_host_create(&address, 1, 2, 0, 0);
            }
    }
    if (!m_enet->host) {
        ENetAddress address{};
        address.host = bindHost();
        address.port = 0; // any free port
        m_enet->host = enet_host_create(&address, 1, 2, 0, 0);
    }
    if (!m_enet->host) {
        if (error) *error = "can't open a UDP socket";
        return false;
    }
    setUp(m_enet->host);
    m_enet->unconfirmed.assign(m_enet->host->peerCount, 0);
    registerHost(m_enet->host, this);
    ENetAddress bound{};
    if (enet_socket_get_address(m_enet->host->socket, &bound) == 0) m_port = bound.port;
    return true;
}

PeerId EnetTransport::connect(const std::string& address, uint16_t port, std::string* error) {
    if (!ensureClientHost(error)) return kNoPeer;
    ENetAddress to{};
    if (enet_address_set_host(&to, address.c_str()) != 0) {
        if (error) *error = "unknown address '" + address + "'";
        return kNoPeer;
    }
    to.port = port;
    ENetPeer* peer = enet_host_connect(m_enet->host, &to, 2, 0);
    if (!peer) {
        if (error) *error = "no free connection slot";
        return kNoPeer;
    }
    const PeerId id = m_nextPeer++;
    peer->data = std::bit_cast<void*>(static_cast<uintptr_t>(id)); // the id in the pointer's bits
    enet_peer_timeout(peer, 32, kSilentMinMs, kSilentMaxMs);
    m_enet->peers[id] = peer;
    return id;
}

void EnetTransport::send(PeerId peer, Channel channel, const uint8_t* data, size_t size) {
    auto it = m_enet->peers.find(peer);
    if (it == m_enet->peers.end() || !m_enet->host) return;
    // Unreliable = sequenced (ENet drops one that arrives after a newer one).
    const enet_uint32 flags = channel == Channel::Reliable ? ENET_PACKET_FLAG_RELIABLE : 0;
    ENetPacket* packet = enet_packet_create(data, size, flags);
    if (!packet) return;
    size_t* waiting = nullptr;
    if (channel == Channel::Reliable) {
        waiting = &m_enet->unconfirmed[static_cast<size_t>(it->second - m_enet->host->peers)];
        *waiting += size;
        packet->userData = waiting;
        packet->freeCallback = reliableDone;
    }
    if (enet_peer_send(it->second, static_cast<enet_uint8>(channel), packet) != 0) enet_packet_destroy(packet);
    else if (waiting && *waiting > kMaxWaiting) { // it confirms nothing: not kept waiting in this program's memory
        enet_peer_disconnect(it->second, 0);      // empties its queue
        it->second->data = nullptr;
        m_enet->peers.erase(it);
        m_enet->totals.erase(peer);
        m_enet->hungUp.push_back(peer);
    } else {
        Enet::PeerTotals& t = m_enet->totals[peer];
        t.bytesSent += size;
        ++t.packetsSent;
    }
}

void EnetTransport::disconnect(PeerId peer) {
    std::erase(m_enet->hungUp, peer);
    auto it = m_enet->peers.find(peer);
    if (it == m_enet->peers.end()) return;
    enet_peer_disconnect_later(it->second, 0); // after what's queued for it
    it->second->data = nullptr;
    m_enet->peers.erase(it);
    m_enet->totals.erase(peer);
}

void EnetTransport::freeHeldPlaces(double t) {
    // A place is held by nobody the game knows when its connection never answered our greeting (a faked sender address
    // can't), or when we hung up on it and it doesn't confirm. ENet keeps both for up to 30 s. While an eighth of the
    // places is free that is fine; below it the longest held go first, so new players still get in.
    ENetHost* h = m_enet->host;
    size_t free = 0;
    std::vector<std::pair<double, ENetPeer*>> held;
    std::map<ENetPeer*, Enet::Held> now;
    for (size_t i = 0; i < h->peerCount; ++i) {
        ENetPeer* p = &h->peers[i];
        if (p->state == ENET_PEER_STATE_DISCONNECTED) {
            ++free;
            continue;
        }
        const bool silent = p->state == ENET_PEER_STATE_ACKNOWLEDGING_CONNECT;
        const bool hungUp = p->state == ENET_PEER_STATE_DISCONNECT_LATER || p->state == ENET_PEER_STATE_DISCONNECTING;
        if (!silent && !hungUp) continue;
        const auto was = m_enet->held.find(p);
        const double since = was != m_enet->held.end() && was->second.connectId == p->connectID ? was->second.since : t;
        now[p] = { p->connectID, since };
        held.push_back({ since, p });
    }
    const size_t want = std::max<size_t>(1, h->peerCount / 8);
    if (free < want) {
        std::sort(held.begin(), held.end());
        for (size_t i = 0; i < held.size() && free < want; ++i, ++free) {
            if (t - held[i].first < kHeldAtLeast) break; // a real player on a slow line is still answering
            enet_peer_reset(held[i].second);
            now.erase(held[i].second);
        }
    }
    m_enet->held = std::move(now);
}

void EnetTransport::poll(std::vector<NetEvent>& out) {
    if (!m_enet->host) return;
    if (!m_discoveryInfo.empty() && m_discoveryFirst) {
        const double t = steadySeconds();
        if (t >= m_announceAt) announceNow(t);
    }
    sendQueued();
    for (PeerId id : std::exchange(m_enet->hungUp, {})) out.push_back({ NetEvent::Type::Disconnected, id, Channel::Reliable, {} });
    // G823: a packet that comes in now has been waiting since, at most, the last poll.
    const double pollAt = steadySeconds();
    const double sincePollMs = m_lastPollAt > 0.0 ? (pollAt - m_lastPollAt) * 1000.0 : 0.0;
    m_lastPollAt = pollAt;
    if (m_hosting && pollAt - m_heldAt > 0.1) {
        m_heldAt = pollAt;
        freeHeldPlaces(pollAt);
    }
    ENetEvent e;
    // Service until nothing is left (0 ms: never blocks the frame).
    while (enet_host_service(m_enet->host, &e, 0) > 0) {
        switch (e.type) {
        case ENET_EVENT_TYPE_CONNECT: {
            PeerId id = peerId(e.peer);
            if (id == kNoPeer) { // someone connected to us
                id = m_nextPeer++;
                e.peer->data = std::bit_cast<void*>(static_cast<uintptr_t>(id)); // the id in the pointer's bits
                enet_peer_timeout(e.peer, 32, kSilentMinMs, kSilentMaxMs);
                m_enet->peers[id] = e.peer;
            }
            out.push_back({ NetEvent::Type::Connected, id, Channel::Reliable, {} });
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT: {
            const PeerId id = peerId(e.peer);
            if (id != kNoPeer) {
                m_enet->peers.erase(id);
                m_enet->totals.erase(id);
                e.peer->data = nullptr;
                out.push_back({ NetEvent::Type::Disconnected, id, Channel::Reliable, {} });
            }
            break;
        }
        case ENET_EVENT_TYPE_RECEIVE: {
            const PeerId id = peerId(e.peer);
            ++m_waitPackets;
            m_waitSumMs += sincePollMs;
            m_waitMaxMs = std::max(m_waitMaxMs, sincePollMs);
            if (id != kNoPeer) {
                Enet::PeerTotals& t = m_enet->totals[id];
                t.bytesReceived += e.packet->dataLength;
                ++t.packetsReceived;
            }
            if (id != kNoPeer && e.channelID < 2)
                out.push_back({ NetEvent::Type::Received, id, static_cast<Channel>(e.channelID),
                                std::vector<uint8_t>(e.packet->data, e.packet->data + e.packet->dataLength) });
            enet_packet_destroy(e.packet);
            break;
        }
        case ENET_EVENT_TYPE_NONE:
            break;
        }
    }
    enet_host_flush(m_enet->host);
}

EnetTransport::PacketWait EnetTransport::takePacketWait() {
    PacketWait w;
    w.packets = m_waitPackets;
    w.averageMs = m_waitPackets ? m_waitSumMs / static_cast<double>(m_waitPackets) : 0.0;
    w.maxMs = m_waitMaxMs;
    m_waitPackets = 0;
    m_waitSumMs = m_waitMaxMs = 0.0;
    return w;
}

std::string EnetTransport::address(PeerId peer) const {
    auto it = m_enet->peers.find(peer);
    if (it == m_enet->peers.end()) return {};
    char ip[64] = {};
    if (enet_address_get_host_ip(&it->second->address, ip, sizeof ip) != 0) return {};
    if (realAddress)
        if (std::string real = realAddress(ip, it->second->address.port); !real.empty()) return real;
    return ip;
}

bool EnetTransport::sendRaw(const std::string& host, uint16_t port, const std::vector<uint8_t>& data) {
    if (!m_enet->host || data.empty()) return false;
    ENetAddress to{};
    to.port = port;
    if (enet_address_set_host_ip(&to, host.c_str()) != 0 && enet_address_set_host(&to, host.c_str()) != 0) return false;
    ENetBuffer buf;
    buf.data = const_cast<uint8_t*>(data.data());
    buf.dataLength = data.size();
    return enet_socket_send(m_enet->host->socket, &to, &buf, 1) == static_cast<int>(data.size());
}

std::string EnetTransport::resolve(const std::string& host) {
    ENetAddress a{};
    if (enet_address_set_host(&a, host.c_str()) != 0) return {};
    char ip[64] = {};
    if (enet_address_get_host_ip(&a, ip, sizeof ip) != 0) return {};
    return ip;
}

PeerStats EnetTransport::stats(PeerId peer) const {
    auto it = m_enet->peers.find(peer);
    if (it == m_enet->peers.end()) return {};
    const ENetPeer* p = it->second;
    PeerStats s;
    s.rttMs = static_cast<float>(p->roundTripTime);
    s.lossPercent = 100.0f * static_cast<float>(p->packetLoss) / static_cast<float>(ENET_PEER_PACKET_LOSS_SCALE);
    // (our own totals: ENet's outgoingDataTotal / incomingDataTotal start again every throttle interval)
    if (const auto t = m_enet->totals.find(peer); t != m_enet->totals.end()) {
        s.bytesSent = t->second.bytesSent;
        s.bytesReceived = t->second.bytesReceived;
        s.packetsSent = t->second.packetsSent;
        s.packetsReceived = t->second.packetsReceived;
    }
    return s;
}

void EnetTransport::close() {
    if (!m_enet->host) return;
    // Gracefully first: what's queued (a goodbye) arrives before the
    // disconnect (disconnect_now alone can make the other side drop it),
    // and each side hears the other's answer. A moment at most.
    for (auto& [id, peer] : m_enet->peers) enet_peer_disconnect_later(peer, 0);
    size_t left = m_enet->peers.size();
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(250); // determinism: ok (a quarter-second wait for goodbyes on shutdown, never game state)
    ENetEvent e;
    while (left > 0 && std::chrono::steady_clock::now() < until && enet_host_service(m_enet->host, &e, 10) >= 0) { // determinism: ok (the same shutdown wait)
        if (e.type == ENET_EVENT_TYPE_DISCONNECT) --left;
        else if (e.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(e.packet);
        e.type = ENET_EVENT_TYPE_NONE;
    }
    for (auto& [id, peer] : m_enet->peers) {
        peer->data = nullptr;
        if (peer->state != ENET_PEER_STATE_DISCONNECTED) enet_peer_disconnect_now(peer, 0); // no answer: tell it right away
    }
    m_enet->peers.clear();
    m_enet->held.clear();
    m_enet->hungUp.clear();
    m_outbox.clear();
    enet_host_flush(m_enet->host);
    unregisterHost(m_enet->host);
    enet_host_destroy(m_enet->host);
    m_enet->host = nullptr;
    m_port = 0;
    m_hosting = false;
}

void EnetTransport::setDiscoveryPorts(uint16_t first, uint16_t last) {
    m_discoveryFirst = first;
    m_discoveryLast = std::max(first, last);
}

bool EnetTransport::discover(uint16_t firstPort, uint16_t lastPort) {
    if (!ensureClientHost(nullptr)) return false;
    const double t = steadySeconds();
    m_searchedAt = t;
    std::erase_if(m_lanGames, [t](const LanGame& g) { return t - g.seenAt > kForgetAfter; });
    const std::vector<LocalNetwork> networks = listNetworks ? listNetworks() : std::vector<LocalNetwork>{};
    ENetBuffer buf;
    buf.data = const_cast<char*>(kQuery);
    buf.dataLength = sizeof(kQuery);
    auto sendTo = [&](uint32_t host, uint32_t port) { // host byte order
        ENetAddress to{};
        to.host = ENET_HOST_TO_NET_32(host);
        to.port = static_cast<enet_uint16>(port);
        enet_socket_send(m_enet->host->socket, &to, &buf, 1);
    };
    for (uint32_t port = firstPort; port <= lastPort; ++port) {
        sendTo(0xFFFFFFFFu, port);
        // Each LAN's own broadcast too: the one above leaves by one
        // network only on some systems (Windows), and a PC can be on two.
        for (const LocalNetwork& n : networks)
            if (const uint32_t b = n.broadcast ? directedBroadcast(n) : 0) sendTo(b, port);
        // Broadcasts don't reach this machine's own sockets everywhere
        // (and never on loopback-only setups): ask localhost too.
        if (port != m_port) sendTo(0x7F000001u, port);
    }
    // VPN tunnels carry no broadcast: ask every address on them.
    if (m_outbox.empty()) queueSweep(firstPort, lastPort, false);
    sendQueued();
    return true;
}

void EnetTransport::queueSweep(uint16_t firstPort, uint16_t lastPort, bool announce) {
    const uint32_t last = std::min<uint32_t>(lastPort, firstPort + kSweepPorts - 1u);
    if (!listNetworks) return;
    for (const LocalNetwork& n : listNetworks()) {
        if (n.broadcast) continue;
        for (uint32_t address : sweepAddresses(n))
            for (uint32_t port = firstPort; port <= last; ++port) m_outbox.push_back({ address, static_cast<uint16_t>(port), announce });
    }
    std::reverse(m_outbox.begin(), m_outbox.end()); // sent from the back
}

void EnetTransport::announceNow(double t) {
    m_announceAt = t + kAnnounceEvery;
    if (m_outbox.empty()) queueSweep(m_discoveryFirst, m_discoveryLast, true);
}

void EnetTransport::sendQueued() {
    if (!m_enet->host || m_outbox.empty()) return;
    std::vector<uint8_t> answer(kAnswer, kAnswer + 8);
    answer.insert(answer.end(), m_discoveryInfo.begin(), m_discoveryInfo.begin() + static_cast<std::ptrdiff_t>(std::min(m_discoveryInfo.size(), kMaxInfo)));
    for (size_t i = 0; i < kSweepSlice && !m_outbox.empty(); ++i) {
        const Datagram d = m_outbox.back();
        m_outbox.pop_back();
        if (d.announce && m_discoveryInfo.empty()) continue; // stopped hosting
        ENetBuffer buf;
        buf.data = d.announce ? static_cast<void*>(answer.data()) : const_cast<char*>(kQuery);
        buf.dataLength = d.announce ? answer.size() : sizeof(kQuery);
        ENetAddress to{};
        to.host = ENET_HOST_TO_NET_32(d.host);
        to.port = d.port;
        enet_socket_send(m_enet->host->socket, &to, &buf, 1);
    }
}

int EnetTransport::intercept() {
    const ENetHost* host = m_enet->host;
    const size_t n = host->receivedDataLength;
    const uint8_t* d = host->receivedData;
    if (relay::isRelayDatagram(d, n)) {
        if (onRaw) {
            char ip[64] = {};
            if (enet_address_get_host_ip(&host->receivedAddress, ip, sizeof ip) == 0) onRaw(ip, host->receivedAddress.port, std::vector<uint8_t>(d, d + n));
        }
        return 1; // never ENet's
    }
    if (n < 8) return 0;
    if (std::memcmp(d, kQuery, 8) == 0) {
        if (m_discoveryInfo.empty()) return 1; // not hosting: swallow, don't answer
        std::vector<uint8_t> reply(kAnswer, kAnswer + 8);
        reply.insert(reply.end(), m_discoveryInfo.begin(), m_discoveryInfo.begin() + static_cast<std::ptrdiff_t>(std::min(m_discoveryInfo.size(), kMaxInfo)));
        ENetBuffer buf;
        buf.data = reply.data();
        buf.dataLength = reply.size();
        enet_socket_send(host->socket, &host->receivedAddress, &buf, 1);
        return 1;
    }
    if (std::memcmp(d, kAnswer, 8) == 0) {
        // A host that isn't searching has no use for answers, and anyone can send them (G1044): only a client's socket
        // (it waits for announcements) or a search of the last kForgetAfter seconds keeps them.
        const double t = steadySeconds();
        if (m_hosting && t - m_searchedAt > kForgetAfter) return 1;
        LanGame g;
        char ip[64] = {};
        if (enet_address_get_host_ip(&host->receivedAddress, ip, sizeof(ip)) == 0) g.address = ip;
        g.port = host->receivedAddress.port;
        g.info.assign(reinterpret_cast<const char*>(d + 8), std::min(n - 8, kMaxInfo));
        g.seenAt = t;
        // The same host can answer twice (broadcast and localhost) and
        // keeps announcing itself: refresh what we have.
        for (LanGame& o : m_lanGames)
            if (o.port == g.port && (o.address == g.address || o.info == g.info)) {
                if (o.address == g.address) o.info = g.info; // the player count changed
                o.seenAt = g.seenAt;
                return 1;
            }
        if (m_lanGames.size() >= kMaxLanGames) std::erase_if(m_lanGames, [t](const LanGame& o) { return t - o.seenAt > kForgetAfter; });
        if (m_lanGames.size() < kMaxLanGames) m_lanGames.push_back(std::move(g));
        return 1;
    }
    return 0;
}

} // namespace khy::net
