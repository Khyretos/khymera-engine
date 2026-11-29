#include "khy/net/RollbackLink.h"

#include "khy/Index.h"

#include <algorithm>
#include <utility>

namespace khy::net {

namespace {

// The first byte of every message. Rollback packets themselves start with
// khy::RollbackSession's own magic ('R') and go unreliable, as they are.
enum Msg : uint8_t {
    kHello = 1,   // guest -> host: protocol, game, version, spectate?, name
    kWelcome,     // host -> guest: seat (255 = spectator) and the match's rollback settings
    kRefuse,      // host -> guest: why not (then the host disconnects it)
    kLobby,       // host -> everyone: the names in the seats so far
    kStart,       // host -> everyone: seed and names; the match runs from frame 0
    kInputs,      // host -> spectators: confirmed inputs, every seat, frame after frame
    kLeft,        // host -> everyone: a seat left at a frame
};
constexpr uint8_t kRollbackMagic = 'R';
constexpr uint8_t kSpectatorSeat = 255;
constexpr size_t kMaxName = 32, kMaxGame = 64;
constexpr int kInputsPerMessage = 64;

struct Writer {
    Bytes b;
    void u8(uint8_t v) { b.push_back(v); }
    void u16(uint16_t v) {
        u8(static_cast<uint8_t>(v));
        u8(static_cast<uint8_t>(v >> 8));
    }
    void u32(uint32_t v) {
        for (int i = 0; i < 4; ++i) u8(static_cast<uint8_t>(v >> (8 * i)));
    }
    void u64(uint64_t v) {
        for (int i = 0; i < 8; ++i) u8(static_cast<uint8_t>(v >> (8 * i)));
    }
    void str(const std::string& s, size_t max) {
        const size_t n = std::min(s.size(), max);
        u8(static_cast<uint8_t>(n));
        b.insert(b.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
    }
    void bytes(const Bytes& v) { b.insert(b.end(), v.begin(), v.end()); }
};

struct Reader {
    const std::vector<uint8_t>& d;
    size_t pos = 1; // past the message kind
    bool bad = false;
    bool has(size_t n) const { return !bad && d.size() - pos >= n; }
    uint8_t u8() {
        if (!has(1)) {
            bad = true;
            return 0;
        }
        return d[pos++];
    }
    uint16_t u16() {
        const uint16_t lo = u8();
        return static_cast<uint16_t>(lo | (u8() << 8));
    }
    uint32_t u32() {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(u8()) << (8 * i);
        return v;
    }
    uint64_t u64() {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(u8()) << (8 * i);
        return v;
    }
    std::string str(size_t max) {
        const size_t n = u8();
        if (n > max || !has(n)) {
            bad = true;
            return {};
        }
        std::string s(d.begin() + static_cast<std::ptrdiff_t>(pos), d.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
        return s;
    }
    bool done() const { return !bad && pos == d.size(); }
};

} // namespace

RollbackLink::RollbackLink(ITransport& transport, RollbackGame game, const RollbackLinkConfig& config)
    : m_transport(transport), m_game(std::move(game)), m_config(config) {
    // the same limits RollbackSession applies, so the host's Welcome says what every session will use
    RollbackSession probe(m_config.rollback);
    m_config.rollback = probe.config();
    m_config.maxSpectators = std::clamp(m_config.maxSpectators, 0, 64);
    m_config.skipCooldown = std::max(1, m_config.skipCooldown);
    m_config.spectatorCatchUp = std::clamp(m_config.spectatorCatchUp, 1, 64);
    m_config.spectatorDelay = std::clamp(m_config.spectatorDelay, 0, 120);
}

RollbackLink::~RollbackLink() { leave(); }

void RollbackLink::pushEvent(RollbackLinkEvent::Kind kind, int seat, int frame, const std::string& name) {
    RollbackLinkEvent e;
    e.kind = kind;
    e.seat = seat;
    e.frame = frame;
    e.name = name;
    m_events.push_back(std::move(e));
}

std::vector<RollbackLinkEvent> RollbackLink::takeEvents() {
    std::vector<RollbackLinkEvent> out;
    out.swap(m_events);
    return out;
}

bool RollbackLink::host(uint16_t port, const std::string& name, std::string* error) {
    leave();
    const size_t peers = toIndex(m_config.rollback.players - 1 + m_config.maxSpectators);
    if (!m_transport.host(port, std::max<size_t>(peers, 1), error)) return false;
    return listen(name);
}

bool RollbackLink::listen(const std::string& name) {
    if (m_phase != Phase::Idle) return false;
    m_isHost = true;
    m_name = name.substr(0, kMaxName);
    m_seed = m_config.seed;
    m_names.assign(static_cast<size_t>(m_config.rollback.players), std::string());
    m_names[0] = m_name;
    m_phase = Phase::Lobby;
    if (m_config.rollback.players == 1) startMatch();
    return true;
}

bool RollbackLink::join(const std::string& address, uint16_t port, const std::string& name, bool spectate, std::string* error) {
    leave();
    m_hostPeer = m_transport.connect(address, port, error);
    if (m_hostPeer == kNoPeer) return false;
    m_isHost = false;
    m_name = name.substr(0, kMaxName);
    m_wantSpectate = spectate;
    m_phase = Phase::Connecting;
    return true;
}

void RollbackLink::leave() {
    if (m_phase == Phase::Idle) return;
    if (m_isHost) {
        for (const auto& [id, p] : m_peers) m_transport.disconnect(id);
    } else if (m_hostPeer != kNoPeer) {
        m_transport.disconnect(m_hostPeer);
    }
    m_scratch.clear();
    m_transport.poll(m_scratch); // the goodbyes go out
    if (closesTransport) m_transport.close();
    m_peers.clear();
    m_hostPeer = kNoPeer;
    m_driver.reset();
    m_session.reset();
    m_phase = Phase::Idle;
    m_isHost = false;
    m_seat = -1;
    m_names.clear();
    m_log.clear();
    m_logCount.clear();
    m_leftAt.clear();
    m_logComplete = 0;
    m_spectatorQueue.clear();
    m_spectatorFrame = 0;
    m_sinceSkip = 0;
    m_skipped = 0;
}

int RollbackLink::spectators() const {
    int n = 0;
    for (const auto& [id, p] : m_peers) n += p.spectator ? 1 : 0;
    return n;
}

int RollbackLink::frame() const {
    if (m_session) return m_session->frame();
    return m_spectatorFrame;
}

float RollbackLink::rttMs() const {
    if (!m_isHost) return m_hostPeer != kNoPeer ? m_transport.stats(m_hostPeer).rttMs : 0.0f;
    float worst = 0.0f;
    for (const auto& [id, p] : m_peers)
        if (p.seat >= 0) worst = std::max(worst, m_transport.stats(id).rttMs);
    return worst;
}

// ---- the match's record ------------------------------------------------------------------

void RollbackLink::logInput(int player, int frame, const Bytes& input) {
    if (frame < 0 || player < 0 || player >= players()) return;
    const size_t f = static_cast<size_t>(frame);
    const size_t seats = static_cast<size_t>(players());
    while (m_log.size() <= f) {
        const int at = static_cast<int>(m_log.size());
        m_log.emplace_back(seats);
        m_logCount.push_back(0);
        for (size_t s = 0; s < seats; ++s)
            if (m_leftAt[s] >= 0 && at >= m_leftAt[s]) { // they are gone: zeros, as every session has it
                m_log.back()[s] = Bytes(static_cast<size_t>(m_config.rollback.inputSize), 0);
                ++m_logCount.back();
            }
    }
    Bytes& slot = m_log[f][static_cast<size_t>(player)];
    if (!slot.empty()) return;
    slot = input;
    ++m_logCount[f];
    while (m_logComplete < static_cast<int>(m_log.size()) && m_logCount[static_cast<size_t>(m_logComplete)] == players()) ++m_logComplete;
}

void RollbackLink::dropPlayer(int seat, int frame) {
    if (seat < 0 || static_cast<size_t>(seat) >= m_leftAt.size() || m_leftAt[static_cast<size_t>(seat)] >= 0) return;
    if (m_session) {
        if (frame < 0) frame = m_session->contiguousFrame(seat) + 1;
        m_session->disconnectPlayer(seat, frame);
    }
    frame = std::max(frame, 0);
    m_leftAt[static_cast<size_t>(seat)] = frame;
    const Bytes zeros(static_cast<size_t>(m_config.rollback.inputSize), 0);
    for (size_t f = static_cast<size_t>(frame); f < m_log.size(); ++f) {
        Bytes& slot = m_log[f][static_cast<size_t>(seat)];
        if (slot.empty()) ++m_logCount[f];
        slot = zeros;
    }
    while (m_logComplete < static_cast<int>(m_log.size()) && m_logCount[static_cast<size_t>(m_logComplete)] == players()) ++m_logComplete;
    pushEvent(RollbackLinkEvent::Kind::Left, seat, frame, m_names.size() > static_cast<size_t>(seat) ? m_names[static_cast<size_t>(seat)] : "");
    if (m_isHost) {
        Writer w;
        w.u8(kLeft);
        w.u8(static_cast<uint8_t>(seat));
        w.u32(static_cast<uint32_t>(frame));
        for (const auto& [id, p] : m_peers)
            if (p.seat != -2) m_transport.send(id, Channel::Reliable, w.b);
    }
}

// ---- starting -------------------------------------------------------------------------------

Bytes RollbackLink::startMessage() const {
    Writer w;
    w.u8(kStart);
    w.u64(m_seed);
    w.u8(static_cast<uint8_t>(players()));
    for (const std::string& n : m_names) w.str(n, kMaxName);
    return std::move(w.b);
}

void RollbackLink::begin(int seat) {
    m_leftAt.assign(static_cast<size_t>(players()), -1);
    m_log.clear();
    m_logCount.clear();
    m_logComplete = 0;
    if (seat < 0) {
        m_seat = -1;
        m_phase = Phase::Spectating;
        m_spectatorFrame = 0;
        pushEvent(RollbackLinkEvent::Kind::Started, -1);
        return;
    }
    m_seat = seat;
    m_session = std::make_unique<RollbackSession>(m_config.rollback);
    m_session->onConfirmed = [this](int player, int frame, const Bytes& input) { logInput(player, frame, input); };
    m_session->setLocalPlayer(seat);
    m_driver = std::make_unique<RollbackDriver>(*m_session, m_game);
    m_phase = Phase::Playing;
    m_sinceSkip = m_config.skipCooldown;
    pushEvent(RollbackLinkEvent::Kind::Started, seat);
}

void RollbackLink::startMatch() {
    const Bytes start = startMessage();
    for (auto& [id, p] : m_peers)
        if (p.seat != -2) {
            m_transport.send(id, Channel::Reliable, start);
            p.sentInputs = 0;
        }
    begin(0);
}

void RollbackLink::sendLobby() {
    Writer w;
    w.u8(kLobby);
    w.u8(static_cast<uint8_t>(players()));
    for (const std::string& n : m_names) w.str(n, kMaxName);
    for (const auto& [id, p] : m_peers)
        if (p.seat != -2) m_transport.send(id, Channel::Reliable, w.b);
}

void RollbackLink::sendToSpectators() {
    const size_t inputSize = static_cast<size_t>(m_config.rollback.inputSize);
    for (auto& [id, p] : m_peers) {
        if (!p.spectator) continue;
        while (p.sentInputs < m_logComplete) {
            const int count = std::min(kInputsPerMessage, m_logComplete - p.sentInputs);
            Writer w;
            w.b.reserve(8 + static_cast<size_t>(count * players()) * inputSize);
            w.u8(kInputs);
            w.u32(static_cast<uint32_t>(p.sentInputs));
            w.u16(static_cast<uint16_t>(count));
            for (int f = p.sentInputs; f < p.sentInputs + count; ++f)
                for (const Bytes& in : m_log[static_cast<size_t>(f)]) w.bytes(in);
            m_transport.send(id, Channel::Reliable, w.b);
            p.sentInputs += count;
        }
    }
}

// ---- the network ------------------------------------------------------------------------------

void RollbackLink::update() {
    if (m_phase == Phase::Idle) return;
    m_scratch.clear();
    m_transport.poll(m_scratch);
    for (const NetEvent& e : m_scratch) handle(e);
    if (m_session)
        for (const RollbackEvent& e : m_session->takeEvents())
            if (e.kind == RollbackEvent::Kind::Desync) pushEvent(RollbackLinkEvent::Kind::Desync, e.player, e.frame);
    if (m_isHost && m_phase == Phase::Playing) sendToSpectators();
}

void RollbackLink::handle(const NetEvent& e) {
    if (m_isHost) handleHost(e);
    else handleGuest(e);
}

void RollbackLink::handleHost(const NetEvent& e) {
    if (e.type == NetEvent::Type::Connected) {
        m_peers[e.peer] = Peer{ -2, {}, false, 0 };
        return;
    }
    auto it = m_peers.find(e.peer);
    if (it == m_peers.end()) return;
    Peer& peer = it->second;
    if (e.type == NetEvent::Type::Disconnected) {
        const int seat = peer.seat;
        const bool spectator = peer.spectator;
        const std::string name = peer.name;
        m_peers.erase(it);
        if (seat < 0) {
            if (spectator) pushEvent(RollbackLinkEvent::Kind::Left, -1, 0, name);
            return;
        }
        if (m_phase == Phase::Lobby) { // the seat is free again
            m_names[static_cast<size_t>(seat)].clear();
            pushEvent(RollbackLinkEvent::Kind::Left, seat, 0, name);
            sendLobby();
        } else if (m_phase == Phase::Playing) {
            dropPlayer(seat, -1);
        }
        return;
    }
    if (e.data.empty()) return;
    if (e.channel == Channel::Unreliable) {
        // a player's rollback packet: ours to use and to pass on to the other players
        if (peer.seat < 0 || !m_session || e.data.size() < 3 || e.data[0] != kRollbackMagic || e.data[2] != peer.seat) return;
        if (!m_session->receive(e.data)) return;
        for (const auto& [id, other] : m_peers)
            if (id != e.peer && other.seat >= 0) m_transport.send(id, Channel::Unreliable, e.data);
        return;
    }
    if (e.data[0] != kHello || peer.seat != -2) return; // a guest says nothing else on the reliable channel
    Reader r{ e.data };
    const uint8_t protocol = r.u8();
    const std::string game = r.str(kMaxGame);
    const uint32_t version = r.u32();
    const bool spectate = r.u8() != 0;
    const std::string name = r.str(kMaxName);
    auto refuse = [&](const std::string& why) {
        Writer w;
        w.u8(kRefuse);
        w.str(why, 200);
        m_transport.send(e.peer, Channel::Reliable, w.b);
        m_transport.disconnect(e.peer);
        m_peers.erase(e.peer);
    };
    if (!r.done()) return refuse("damaged hello");
    if (protocol != kProtocol) return refuse("another version of the rollback protocol");
    if (game != m_config.game || version != m_config.gameVersion) return refuse("another game or another version of it");
    peer.name = name;
    int seat = -1;
    if (!spectate && m_phase == Phase::Lobby)
        for (int s = 1; s < players(); ++s)
            if (m_names[static_cast<size_t>(s)].empty() && std::none_of(m_peers.begin(), m_peers.end(), [s](const auto& kv) { return kv.second.seat == s; })) {
                seat = s;
                break;
            }
    if (seat < 0 && spectators() >= m_config.maxSpectators) return refuse(spectate ? "no room to watch" : "the match is full");
    peer.seat = seat;
    peer.spectator = seat < 0;
    if (seat >= 0) m_names[static_cast<size_t>(seat)] = name.empty() ? "Player " + std::to_string(seat + 1) : name;

    Writer w;
    w.u8(kWelcome);
    w.u8(seat >= 0 ? static_cast<uint8_t>(seat) : kSpectatorSeat);
    const RollbackConfig& c = m_config.rollback;
    w.u8(static_cast<uint8_t>(c.players));
    w.u8(static_cast<uint8_t>(c.inputSize));
    w.u8(static_cast<uint8_t>(c.inputDelay));
    w.u8(static_cast<uint8_t>(c.maxPrediction));
    w.u16(static_cast<uint16_t>(std::min(c.checksumInterval, 65535)));
    m_transport.send(e.peer, Channel::Reliable, w.b);
    pushEvent(RollbackLinkEvent::Kind::Joined, seat, 0, name);

    if (m_phase == Phase::Playing) { // a spectator comes in late: the start, then every input so far
        m_transport.send(e.peer, Channel::Reliable, startMessage());
        for (size_t s = 0; s < m_leftAt.size(); ++s)
            if (m_leftAt[s] >= 0) {
                Writer left;
                left.u8(kLeft);
                left.u8(static_cast<uint8_t>(s));
                left.u32(static_cast<uint32_t>(m_leftAt[s]));
                m_transport.send(e.peer, Channel::Reliable, left.b);
            }
        sendToSpectators();
        return;
    }
    sendLobby();
    const bool full = std::none_of(m_names.begin(), m_names.end(), [](const std::string& n) { return n.empty(); });
    if (full) startMatch();
}

void RollbackLink::handleGuest(const NetEvent& e) {
    if (e.peer != m_hostPeer) return;
    if (e.type == NetEvent::Type::Connected) {
        Writer w;
        w.u8(kHello);
        w.u8(kProtocol);
        w.str(m_config.game, kMaxGame);
        w.u32(m_config.gameVersion);
        w.u8(m_wantSpectate ? 1 : 0);
        w.str(m_name, kMaxName);
        m_transport.send(m_hostPeer, Channel::Reliable, w.b);
        return;
    }
    if (e.type == NetEvent::Type::Disconnected) {
        m_hostPeer = kNoPeer;
        if (m_phase != Phase::Ended) pushEvent(m_phase == Phase::Connecting ? RollbackLinkEvent::Kind::Refused : RollbackLinkEvent::Kind::HostLost, 0, frame(),
                                               m_phase == Phase::Connecting ? "no answer from the host" : "");
        m_phase = Phase::Ended;
        return;
    }
    if (e.data.empty()) return;
    if (e.channel == Channel::Unreliable) {
        if (m_session && e.data[0] == kRollbackMagic) m_session->receive(e.data);
        return;
    }
    Reader r{ e.data };
    switch (e.data[0]) {
    case kWelcome: {
        if (m_phase != Phase::Connecting) return;
        const uint8_t seat = r.u8();
        RollbackConfig c;
        c.players = r.u8();
        c.inputSize = r.u8();
        c.inputDelay = r.u8();
        c.maxPrediction = r.u8();
        c.checksumInterval = r.u16();
        if (!r.done() || c.players < 1 || c.players > 8 || (seat != kSpectatorSeat && seat >= c.players)) return;
        m_config.rollback = RollbackSession(c).config();
        m_seat = seat == kSpectatorSeat ? -1 : seat;
        m_names.assign(static_cast<size_t>(c.players), std::string());
        m_phase = Phase::Lobby;
        return;
    }
    case kRefuse: {
        const std::string why = r.str(200);
        pushEvent(RollbackLinkEvent::Kind::Refused, -1, 0, why);
        m_phase = Phase::Ended;
        return;
    }
    case kLobby: {
        const int n = r.u8();
        if (n != players()) return;
        std::vector<std::string> names;
        names.reserve(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) names.push_back(r.str(kMaxName));
        if (!r.done()) return;
        m_names = std::move(names);
        return;
    }
    case kStart: {
        if (m_phase != Phase::Lobby) return;
        const uint64_t seed = r.u64();
        const int n = r.u8();
        if (n != players()) return;
        std::vector<std::string> names;
        names.reserve(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) names.push_back(r.str(kMaxName));
        if (!r.done()) return;
        m_seed = seed;
        m_names = std::move(names);
        begin(m_seat);
        return;
    }
    case kInputs: {
        if (m_phase != Phase::Spectating) return;
        const int first = static_cast<int>(r.u32());
        const int count = r.u16();
        const size_t inputSize = static_cast<size_t>(m_config.rollback.inputSize);
        if (r.bad || first != m_logComplete || count < 0 || count > kInputsPerMessage) return;
        const size_t need = static_cast<size_t>(count * players()) * inputSize;
        if (e.data.size() - r.pos != need) return;
        for (int f = 0; f < count; ++f) {
            std::vector<Bytes> inputs;
            for (int s = 0; s < players(); ++s) {
                Bytes in(e.data.begin() + static_cast<std::ptrdiff_t>(r.pos), e.data.begin() + static_cast<std::ptrdiff_t>(r.pos + inputSize));
                r.pos += inputSize;
                logInput(s, first + f, in);
                inputs.push_back(std::move(in));
            }
            m_spectatorQueue.push_back(std::move(inputs));
        }
        return;
    }
    case kLeft: {
        const int seat = r.u8();
        const int frame = static_cast<int>(r.u32());
        if (!r.done() || seat >= players() || frame < 0) return;
        if (m_phase == Phase::Playing || m_phase == Phase::Spectating) dropPlayer(seat, frame);
        return;
    }
    default: return;
    }
}

// ---- ticking ------------------------------------------------------------------------------------

RollbackLink::Tick RollbackLink::tick(const Bytes& localInput) {
    m_watchedThisTick = 0;
    if (m_phase == Phase::Spectating || (m_phase == Phase::Ended && !m_spectatorQueue.empty() && !m_session)) {
        // keep spectatorDelay frames in hand; far behind (a late join): run through them faster
        const int have = static_cast<int>(m_spectatorQueue.size());
        const bool draining = m_phase == Phase::Ended;
        int run = 0;
        if (draining) run = std::min(have, 1);
        else if (have > m_config.spectatorDelay) run = have > 2 * m_config.spectatorDelay + 1 ? std::min(m_config.spectatorCatchUp, have - m_config.spectatorDelay) : 1;
        for (int i = 0; i < run; ++i) {
            m_game.advance(m_spectatorQueue.front());
            m_spectatorQueue.pop_front();
            ++m_spectatorFrame;
        }
        m_watchedThisTick = run;
        return Tick::Watched;
    }
    if (m_phase != Phase::Playing || !m_driver) return Tick::NotRunning;
    Tick result = Tick::Advanced;
    ++m_sinceSkip;
    if (m_session->recommendedWait() > 0 && m_sinceSkip > m_config.skipCooldown) {
        m_sinceSkip = 0;
        ++m_skipped;
        m_driver->settle(); // a correction that arrived is still made
        result = Tick::Skipped;
    } else if (m_driver->tick(localInput) == RollbackSession::Status::PredictionLimit) {
        result = Tick::Waited;
    }
    sendPackets();
    return result;
}

void RollbackLink::hold() {
    if (m_phase != Phase::Playing || !m_driver) return;
    m_driver->settle();
    sendPackets();
}

void RollbackLink::sendPackets() {
    const Bytes packet = m_session->makePacket();
    if (m_isHost) {
        for (const auto& [id, p] : m_peers)
            if (p.seat >= 0) m_transport.send(id, Channel::Unreliable, packet);
        sendToSpectators();
    } else if (m_hostPeer != kNoPeer) {
        m_transport.send(m_hostPeer, Channel::Unreliable, packet);
    }
}

} // namespace khy::net
