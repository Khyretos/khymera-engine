#include "khy/net/NetSession.h"
#include "khy/Log.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace khy::net {

// ---------------------------------------------------------------- clock + interpolation

void ClockOffset::observe(double senderTime, double localTime) {
    const double o = localTime - senderTime;
    if (!m_valid) {
        m_offset = o;
        m_valid = true;
    } else if (o < m_offset) {
        m_offset = o; // a faster packet: the path is at least this quick
    } else {
        // Slower packets pull the estimate up slowly (latency rose, or the
        // sender's clock runs a little slow); jitter alone barely moves it.
        m_offset += (o - m_offset) * 0.01;
    }
}

namespace {

// G807: how many bits a snapshot's bodies take (each as serialize writes it), to count the bodies' share of snapshot bytes.
size_t snapshotBodyBits(const SnapshotMsg& m) {
    if (m.bodies.empty()) return 0;
    std::vector<uint8_t> scratch;
    WriteStream w(scratch);
    for (NetBodyState b : m.bodies) serialize(w, b);
    return w.bitsWritten();
}

float lerpYaw(float a, float b, float t) {
    float d = std::fmod(b - a + 540.0f, 360.0f) - 180.0f; // shortest way round
    float y = a + d * t;
    y = std::fmod(y, 360.0f);
    return y < 0.0f ? y + 360.0f : y;
}

bool isTeleport(const NetPlayerState& a, const NetPlayerState& b) {
    return (b.flags & kPlayerTeleported) != 0 || glm::length(b.position - a.position) > 8.0f;
}

// A body that moved between two snapshots more than 8 m (as a player's teleport) and more than twice what its speed
// explains: put there (physics.setPosition), not flown there. A rocket at 200 m/s still slides.
bool isTeleport(const NetBodyState& a, const NetBodyState& b, double dt) {
    const float jump = glm::length(b.position - a.position);
    const float flown = 0.5f * (glm::length(a.velocity) + glm::length(b.velocity)) * static_cast<float>(std::max(dt, 0.0));
    return jump > 8.0f && jump > 2.0f * flown + 1.0f;
}

} // namespace

NetPlayerState interpolate(const Timeline<NetPlayerState>& line, double time, double maxExtrapolation) {
    const NetPlayerState *a = nullptr, *b = nullptr;
    double t = 0.0, dt = 0.0;
    if (!line.bracket(time, a, b, t, dt)) return {};
    if (dt < 0.0) {
        // Past the newest: carry on at its velocity for a moment, then hold.
        NetPlayerState s = *a;
        s.position += s.velocity * static_cast<float>(std::min(t, maxExtrapolation));
        return s;
    }
    if (a == b || isTeleport(*a, *b)) return t < 1.0 && a != b ? *a : *b;
    const float k = static_cast<float>(std::clamp(t, 0.0, 1.0));
    NetPlayerState s = k < 0.5f ? *a : *b; // discrete fields: the nearer sample
    s.position = glm::mix(a->position, b->position, k);
    s.velocity = glm::mix(a->velocity, b->velocity, k);
    s.yaw = lerpYaw(a->yaw, b->yaw, k);
    s.speed = a->speed + (b->speed - a->speed) * k;
    s.progress = a->state == b->state ? a->progress + (b->progress - a->progress) * k : s.progress;
    return s;
}

NetBodyState interpolate(const Timeline<NetBodyState>& line, double time, double maxExtrapolation) {
    const NetBodyState *a = nullptr, *b = nullptr;
    double t = 0.0, dt = 0.0;
    if (!line.bracket(time, a, b, t, dt)) return {};
    if (dt < 0.0) {
        NetBodyState s = *a;
        if (!s.sleeping) s.position += s.velocity * static_cast<float>(std::min(t, maxExtrapolation));
        return s;
    }
    if (a == b) return *a;
    if (isTeleport(*a, *b, dt)) return t < 1.0 ? *a : *b; // physics.setPosition: there at once, not slid across
    const float k = static_cast<float>(std::clamp(t, 0.0, 1.0));
    NetBodyState s = *b;
    s.position = glm::mix(a->position, b->position, k);
    s.rotation = glm::slerp(a->rotation, b->rotation, k);
    s.velocity = glm::mix(a->velocity, b->velocity, k);
    s.sleeping = a->sleeping && b->sleeping;
    return s;
}

namespace {

bool finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// A shapes number as eight hex digits, for log lines and refusal reasons (G813).
std::string hex8(uint32_t v) {
    static const char kDigits[] = "0123456789abcdef";
    std::string out(8, '0');
    for (int i = 7; i >= 0; --i, v >>= 4) out[static_cast<size_t>(i)] = kDigits[v & 15u];
    return out;
}

// Compares every byte whatever the first difference (no timing hint of
// how much of a password was right).
bool sameSecret(const std::string& a, const std::string& b) {
    unsigned diff = static_cast<unsigned>(a.size() ^ b.size());
    const size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const unsigned char x = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
        const unsigned char y = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
        diff |= static_cast<unsigned>(x ^ y);
    }
    return diff == 0;
}

template <typename Msg>
void sendMsg(ITransport& t, PeerId peer, Channel ch, MessageType type, Msg msg) {
    t.send(peer, ch, encode(type, msg));
}

} // namespace

// ---------------------------------------------------------------- server

NetServer::NetServer(ITransport& transport, const NetConfig& config) : m_transport(transport), m_config(config) {
    m_config.maxPlayers = std::clamp<size_t>(m_config.maxPlayers, 1, kMaxPlayers);
    m_batch.setRate(m_config.eventHz);
}

NetServer::~NetServer() { stop(); }

bool NetServer::start(uint16_t port, const std::string& hostName, const std::string& hostCharacter, std::string* error) {
    stop();
    // A connection counts as a player once its hello is accepted; until then it holds a place in the waiting room (G1009),
    // which also leaves room to tell the next one "full" instead of leaving it to time out.
    if (m_config.waitingRoom == 0) m_config.waitingRoom = m_config.maxPlayers + 32;
    if (!m_transport.host(port, m_config.maxPlayers + m_config.waitingRoom, error)) return false;
    m_hostName = hostName.substr(0, kMaxNameLength);
    m_hostCharacter = hostCharacter.substr(0, kMaxCharacterLength);
    m_running = true;
    m_started = false; // the clock starts at the first update()
    return true;
}

void NetServer::stop() {
    if (!m_running) return;
    // Say goodbye, so a player can tell the game ended from a lost connection.
    for (const Client& c : m_clients)
        if (c.slot == 0 && c.id) sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Reject, RejectMsg{ "the host ended the game" });
    m_transport.close();
    m_clients.clear();
    m_running = false;
}

NetServer::Client* NetServer::byPeer(PeerId peer) {
    if (peer == kNoPeer) return nullptr;
    for (Client& c : m_clients) if (c.peer == peer && c.slot == 0) return &c;
    return nullptr;
}

NetServer::Client* NetServer::guestOf(PeerId peer, uint8_t slot) {
    if (peer == kNoPeer || slot == 0) return nullptr;
    for (Client& c : m_clients) if (c.peer == peer && c.slot == slot && c.id) return &c;
    return nullptr;
}

uint8_t NetServer::freeId() const {
    for (int id = 1; id <= static_cast<int>(kMaxPlayers); ++id) {
        const auto used = [id](const auto& p) { return p.id == id; };
        if (std::none_of(m_clients.begin(), m_clients.end(), used) &&
            std::none_of(m_localGuests.begin(), m_localGuests.end(), [id](const auto& kv) { return kv.second.id == id; }))
            return static_cast<uint8_t>(id);
    }
    return 0;
}

// Player slots left: the host's own player and its guests take theirs.
size_t NetServer::freeSlots() const {
    const size_t taken = clientCount() + m_localGuests.size() + (m_config.dedicated ? 0 : 1);
    return taken >= m_config.maxPlayers ? 0 : m_config.maxPlayers - taken;
}

NetServer::Client* NetServer::byId(uint8_t id) {
    for (Client& c : m_clients) if (c.id == id && id != 0) return &c;
    return nullptr;
}

size_t NetServer::clientCount() const {
    return static_cast<size_t>(std::count_if(m_clients.begin(), m_clients.end(), [](const Client& c) { return c.id != 0; }));
}

PeerStats NetServer::stats(uint8_t playerId) const {
    for (const Client& c : m_clients) if (c.id == playerId && playerId) return m_transport.stats(c.peer);
    return {};
}

void NetServer::bad(Client& c, const char* what) {
    ++m_badPackets;
    if (++c.badPackets >= m_config.maxBadPackets) drop(c, std::string("too many bad packets (last: ") + what + ")");
}

// Tells the client why, closes its connection, and marks it for removal
// (erased at the end of update(), so pointers stay valid meanwhile).
void NetServer::makeWaitingRoom() {
    size_t waiting = 0;
    Client* longest = nullptr; // (m_clients is in order of connecting)
    for (Client& c : m_clients) {
        if (c.id != 0 || c.slot != 0 || c.peer == kNoPeer) continue;
        ++waiting;
        if (!longest) longest = &c;
    }
    // One place stays free: a full transport would refuse the next connection before we see it.
    if (longest && waiting + 2 > m_config.waitingRoom) drop(*longest, "no hello, and others are waiting");
}

void NetServer::drop(Client& c, const std::string& reason) {
    if (c.peer == kNoPeer) return;
    log::get("Network")->info("Dropped peer {} (player {}): {}", c.peer, c.id, reason);
    if (c.slot != 0) return dropGuest(c, reason, true); // the connection stays
    // Its guests go with it (they share the connection).
    for (Client& g : m_clients)
        if (g.peer == c.peer && g.slot != 0) dropGuest(g, reason, false);
    sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Reject, RejectMsg{ reason });
    m_transport.disconnect(c.peer);
    c.peer = kNoPeer;
    if (c.id) {
        authority.forget(c.id);
        forgetPlayer(c.id);
        PlayerInfoMsg left{ c.id, false, c.name, c.character };
        broadcastReliable(encode(MessageType::PlayerInfo, left), c.id);
        if (onPlayer) onPlayer(c.id, false);
    }
}

// One guest leaves (it asked, the server kicked it, or its connection
// went): everyone else hears it left; its owner, when asked, why.
void NetServer::dropGuest(Client& g, const std::string& reason, bool tellOwner) {
    if (g.peer == kNoPeer || g.slot == 0) return;
    const PeerId owner = g.peer;
    g.peer = kNoPeer; // erased at the end of update()
    if (!g.id) return;
    if (tellOwner) sendMsg(m_transport, owner, Channel::Reliable, MessageType::GuestAck, GuestAckMsg{ g.slot, 0, reason });
    authority.forget(g.id);
    forgetPlayer(g.id);
    PlayerInfoMsg left{ g.id, false, g.name, g.character };
    const Client* main = byPeer(owner);
    broadcastReliable(encode(MessageType::PlayerInfo, left), main ? main->id : -1);
    if (onPlayer) onPlayer(g.id, false);
}

void NetServer::handleGuest(Client& c, const GuestMsg& m) {
    Client* existing = guestOf(c.peer, m.slot);
    if (!m.present) {
        if (existing) dropGuest(*existing, "left", false);
        return;
    }
    if (existing) return; // asked twice (it already has its id)
    std::string reason;
    if (m_config.inputReplay)
        reason = "input replay: one player per connection";
    else if (freeSlots() == 0)
        reason = "server is full (" + std::to_string(m_config.maxPlayers) + " players)";
    else if (admit)
        reason = admit(m.name, m_transport.address(c.peer));
    const uint8_t id = reason.empty() ? freeId() : 0;
    if (reason.empty() && !id) reason = "no player id left";
    if (!reason.empty()) {
        sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::GuestAck, GuestAckMsg{ m.slot, 0, reason });
        return;
    }
    Client g;
    g.peer = c.peer;
    g.slot = m.slot;
    g.id = id;
    g.name = m.name.empty() ? "Player " + std::to_string(id) : m.name;
    g.character = m.character;
    g.connectedAt = m_now;
    sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::GuestAck, GuestAckMsg{ m.slot, id, {} });
    PlayerInfoMsg joined{ id, true, g.name, g.character };
    broadcastReliable(encode(MessageType::PlayerInfo, joined), c.id);
    m_clients.push_back(std::move(g)); // `c` may move: not used after this
    if (onPlayer) onPlayer(id, true);
}

uint8_t NetServer::addLocalGuest(uint8_t slot, const std::string& name, const std::string& character) {
    if (m_config.dedicated || slot == 0 || slot >= kMaxLocalPlayers) return 0;
    if (auto it = m_localGuests.find(slot); it != m_localGuests.end()) return it->second.id;
    if (freeSlots() == 0) return 0;
    const uint8_t id = freeId();
    if (!id) return 0;
    LocalGuest g;
    g.id = id;
    g.name = name.empty() ? "Player " + std::to_string(id) : name.substr(0, kMaxNameLength);
    g.character = character.substr(0, kMaxCharacterLength);
    m_localGuests[slot] = g;
    PlayerInfoMsg joined{ id, true, g.name, g.character };
    broadcastReliable(encode(MessageType::PlayerInfo, joined), -1);
    return id;
}

void NetServer::setLocalProfile(uint8_t slot, const std::string& name, const std::string& character) {
    std::string* n = nullptr;
    std::string* ch = nullptr;
    uint8_t id = 0;
    if (slot == 0) {
        if (m_config.dedicated) return; // no player of its own
        n = &m_hostName;
        ch = &m_hostCharacter;
    } else if (auto it = m_localGuests.find(slot); it != m_localGuests.end()) {
        n = &it->second.name;
        ch = &it->second.character;
        id = it->second.id;
    } else {
        return;
    }
    const std::string newName = name.substr(0, kMaxNameLength), newCharacter = character.substr(0, kMaxCharacterLength);
    if (*n == newName && *ch == newCharacter) return;
    *n = newName.empty() ? *n : newName;
    *ch = newCharacter;
    if (!m_running) return;
    PlayerInfoMsg info{ id, true, *n, *ch };
    broadcastReliable(encode(MessageType::PlayerInfo, info), -1);
}

void NetServer::handleProfile(Client& c, const ProfileMsg& m) {
    Client* p = m.slot == 0 ? &c : guestOf(c.peer, m.slot);
    if (!p) return; // a guest the server refused or dropped
    const std::string name = m.name.empty() ? p->name : m.name;
    if (name == p->name && m.character == p->character) return;
    // A new name passes the same door a joining one does.
    if (name != p->name && admit && !admit(name, m_transport.address(c.peer)).empty()) return;
    p->name = name;
    p->character = m.character;
    PlayerInfoMsg info{ p->id, true, p->name, p->character };
    broadcastReliable(encode(MessageType::PlayerInfo, info), -1);
    if (onProfile) onProfile(p->id);
}

void NetServer::removeLocalGuest(uint8_t slot) {
    auto it = m_localGuests.find(slot);
    if (it == m_localGuests.end()) return;
    PlayerInfoMsg left{ it->second.id, false, it->second.name, it->second.character };
    broadcastReliable(encode(MessageType::PlayerInfo, left), -1);
    m_localGuests.erase(it);
}

void NetServer::setLocalGuestState(uint8_t slot, const NetPlayerState& state) {
    auto it = m_localGuests.find(slot);
    if (it == m_localGuests.end()) return;
    it->second.state = state;
    it->second.hasState = true;
}

uint8_t NetServer::localGuestId(uint8_t slot) const {
    auto it = m_localGuests.find(slot);
    return it == m_localGuests.end() ? 0 : it->second.id;
}

void NetServer::kick(uint8_t playerId, const std::string& reason) {
    if (Client* c = byId(playerId)) drop(*c, reason);
}

// To every connection once (guests share their owner's); `exceptPlayer`
// is a connection's own player id.
void NetServer::broadcastReliable(const std::vector<uint8_t>& data, int exceptPlayer) {
    for (const Client& c : m_clients)
        if (c.id != 0 && c.slot == 0 && c.peer != kNoPeer && static_cast<int>(c.id) != exceptPlayer) m_transport.send(c.peer, Channel::Reliable, data);
}

void NetServer::sendEvent(uint16_t kind, const std::vector<uint8_t>& payload, int exceptPlayer) {
    GameEventMsg e{ 0, kind, payload };
    if (e.payload.size() > kMaxEventBytes) e.payload.resize(kMaxEventBytes);
    broadcastReliable(encode(MessageType::GameEvent, e), exceptPlayer);
}

void NetServer::sendEventTo(uint8_t playerId, uint16_t kind, const std::vector<uint8_t>& payload) {
    Client* c = byId(playerId);
    if (!c || c->peer == kNoPeer) return;
    GameEventMsg e{ 0, kind, payload };
    if (e.payload.size() > kMaxEventBytes) e.payload.resize(kMaxEventBytes);
    sendMsg(m_transport, c->peer, Channel::Reliable, MessageType::GameEvent, e);
}

std::string NetServer::address(uint8_t playerId) const {
    for (const Client& c : m_clients)
        if (c.id == playerId && playerId) return m_transport.address(c.peer);
    return {};
}

void NetServer::relayEvent(const GameEventMsg& e) {
    GameEventMsg copy = e;
    broadcastReliable(encode(MessageType::GameEvent, copy), e.fromPlayer);
}

void NetServer::spawn(const SpawnMsg& m, bool persistent) {
    SpawnMsg copy = m;
    if (copy.desc.size() > kMaxSpawnBytes) copy.desc.resize(kMaxSpawnBytes);
    broadcastReliable(encode(MessageType::Spawn, copy), -1);
    if (persistent) m_spawns[copy.id] = std::move(copy);
    else m_spawns.erase(copy.id);
}

void NetServer::despawn(uint16_t id) {
    m_spawns.erase(id);
    m_breaks.erase(id);
    m_bodyGroups.erase(id);
    DespawnMsg m{ id };
    broadcastReliable(encode(MessageType::Despawn, m), -1);
}

// One Break message per kMaxBordersPerBreak borders; to one peer, or
// (kNoPeer) to every client.
void NetServer::sendBreaks(PeerId peer, uint16_t id, uint32_t seed, const std::vector<std::pair<uint16_t, uint16_t>>& borders, int exceptPlayer) {
    for (size_t first = 0; first < borders.size(); first += kMaxBordersPerBreak) {
        BreakMsg m{ id, seed, {} };
        const size_t last = std::min(borders.size(), first + kMaxBordersPerBreak);
        m.borders.assign(borders.begin() + static_cast<std::ptrdiff_t>(first), borders.begin() + static_cast<std::ptrdiff_t>(last));
        const std::vector<uint8_t> data = encode(MessageType::Break, m);
        if (peer != kNoPeer) m_transport.send(peer, Channel::Reliable, data);
        else broadcastReliable(data, exceptPlayer);
    }
}

void NetServer::breakBorders(uint16_t id, uint32_t seed, const std::vector<std::pair<uint16_t, uint16_t>>& borders) {
    BreakSet& set = m_breaks[id];
    if (set.seed != seed) set = BreakSet{ seed, {} };
    std::vector<std::pair<uint16_t, uint16_t>> fresh;
    for (auto [a, b] : borders) {
        if (a == b) continue; // not a border
        if (a > b) std::swap(a, b);
        if (set.borders.insert({ a, b }).second) fresh.push_back({ a, b });
    }
    if (!fresh.empty()) sendBreaks(kNoPeer, id, seed, fresh, -1);
}

void NetServer::forgetBreaks(uint16_t id) { m_breaks.erase(id); }

void NetServer::handleHello(Client& c, const HelloMsg& m) {
    std::string reason;
    if (c.id != 0) return; // a second Hello: ignore
    if (m.version != kProtocolVersion)
        reason = "version mismatch: server speaks protocol " + std::to_string(kProtocolVersion) + ", you " + std::to_string(m.version);
    else if (m.gameId != m_config.gameId)
        reason = "this server runs '" + m_config.gameId + "', not '" + m.gameId + "'";
    else if (!sameSecret(m.password, m_config.password))
        reason = m.password.empty() ? "this server needs a password" : "wrong password";
    else if (m_config.sameShapes && m.shapes && m_config.shapes && m.shapes != m_config.shapes)
        reason = "your game's collision shapes (" + hex8(m.shapes) + ") differ from this server's (" + hex8(m_config.shapes) +
                 "): the same build of the game is needed";
    else if (freeSlots() == 0)
        reason = "server is full (" + std::to_string(m_config.maxPlayers) + " players)";
    else if (admit)
        reason = admit(m.name, m_transport.address(c.peer));
    if (m.shapes && m_config.shapes && m.shapes != m_config.shapes) ++m_shapesDiffered;
    if (!reason.empty()) return drop(c, reason);
    if (m.shapes && m_config.shapes && m.shapes != m_config.shapes)
        log::get("Network")->warn("{} joins with other collision shapes (shapes {} there, {} here): they may stand on slightly different shapes "
                                  "(NetConfig::sameShapes turns such joiners away)", m.name, hex8(m.shapes), hex8(m_config.shapes));
    const uint8_t id = freeId();
    if (!id) return drop(c, "no player id left");
    c.id = id;
    c.name = m.name.empty() ? "Player " + std::to_string(id) : m.name;
    c.character = m.character;
    WelcomeMsg w{ id, static_cast<uint8_t>(m_config.maxPlayers), m_config.snapshotHz, timeMs(), m_config.inputReplay, m_config.tickHz, m_config.shapes };
    sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Welcome, w);
    // Who's here already (the host, then the other clients), then tell
    // them about the new one. A dedicated server has no player of its own.
    if (!m_config.dedicated) sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::PlayerInfo, PlayerInfoMsg{ 0, true, m_hostName, m_hostCharacter });
    for (const auto& [slot, g] : m_localGuests)
        sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::PlayerInfo, PlayerInfoMsg{ g.id, true, g.name, g.character });
    for (const Client& o : m_clients)
        if (o.id && o.id != id) sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::PlayerInfo, PlayerInfoMsg{ o.id, true, o.name, o.character });
    PlayerInfoMsg joined{ id, true, c.name, c.character };
    broadcastReliable(encode(MessageType::PlayerInfo, joined), id);
    // What was made and broken before they came (reliable and ordered:
    // a spawn arrives before the breaks of the breakable it makes).
    for (auto& [sid, spawnMsg] : m_spawns) sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Spawn, spawnMsg);
    for (const auto& [bid, set] : m_breaks)
        sendBreaks(c.peer, bid, set.seed, std::vector<std::pair<uint16_t, uint16_t>>(set.borders.begin(), set.borders.end()), -1);
    // A newcomer gets every body soon: high starting priority.
    for (const NetBodyState& b : m_bodies) c.priority[b.id] = 10.0f;
    if (onPlayer) onPlayer(id, true);
}

void NetServer::handleState(Client& owner, const PlayerStateMsg& m) {
    Client* player = m.slot == 0 ? &owner : guestOf(owner.peer, m.slot);
    if (!player) return; // a guest not (yet, or no longer) in: its states are late or early, not bad
    Client& c = *player;
    const NetPlayerState& s = m.state;
    if (m_config.inputReplay) return bad(c, "a player state under input replay"); // the server moves this player
    if (!finite(s.position) || !finite(s.velocity)) return bad(c, "non-finite state");
    const Authority moveAuthority = authority.authority(c.id, Action::Move);
    if (moveAuthority == Authority::Server) return; // the server moves this player, not its client
    if (c.hasState) {
        const int32_t delta = static_cast<int32_t>(m.timeMs - c.acceptedTimeMs);
        if (delta <= 0) return; // old or duplicate (reordered): the newer one is already in
    }
    bool placedNow = false;
    if (c.placing) {
        // placePlayer(): only a state where we put it counts (the ones on
        // their way from before the Correction arrived are dropped).
        constexpr float kPlacedWithin = 2.0f;
        if (glm::length(s.position - c.placeAt) <= kPlacedWithin) {
            c.placing = false;
            placedNow = true;
        } else if (m_now < c.placeUntil) {
            if (m_now - c.lastCorrection > 0.5) {
                sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Correction, CorrectionMsg{ c.placeAt, c.slot });
                c.lastCorrection = m_now;
            }
            return;
        } else {
            c.placing = false; // its game doesn't take corrections: it starts where it is
        }
    }
    // What the player may travel now: real time since the last accepted state plus what was saved up. The client chooses how many
    // states it sends and what time each one claims, so neither can add to it.
    double budget = c.budget + (c.hasState ? std::max(0.0, m_now - c.acceptedAt) : 0.0);
    if (c.hasState && moveAuthority == Authority::Checked && !placedNow) {
        const int32_t delta = static_cast<int32_t>(m.timeMs - c.acceptedTimeMs);
        // One state: the client's clock may not run faster than ours (+ slack).
        const double dt = std::min(delta / 1000.0, (m_now - c.acceptedAt) + 0.25);
        const glm::vec3 d = s.position - c.accepted.position;
        const float horizontal = glm::length(glm::vec2(d.x, d.z));
        // All states together: the time this distance takes at the limits, out of the budget.
        auto seconds = [](float metres, float speed) { return metres > 0.0f && speed > 0.0f ? static_cast<double>(metres) / static_cast<double>(speed) : 0.0; };
        const double spent = std::max({ seconds(horizontal, limits.horizontalSpeed), seconds(d.y, limits.riseSpeed), seconds(-d.y, limits.fallSpeed) });
        const bool teleport = (s.flags & kPlayerTeleported) != 0 && m_now - c.lastTeleport >= limits.teleportCooldown;
        const bool ok = teleport || (spent <= budget && static_cast<double>(horizontal) <= static_cast<double>(limits.horizontalSpeed) * dt + static_cast<double>(limits.slack) &&
                                     static_cast<double>(d.y) <= static_cast<double>(limits.riseSpeed) * dt + static_cast<double>(limits.slack) && static_cast<double>(-d.y) <= static_cast<double>(limits.fallSpeed) * dt + static_cast<double>(limits.slack));
        if (!ok) return correct(c);
        if (!teleport && checkMove && !checkMove(c.id, c.accepted, s, dt)) {
            ++m_refusedMoves;
            return correct(c);
        }
        if (teleport) c.lastTeleport = m_now;
        else budget -= spent;
    }
    c.budget = std::min(budget, limits.budgetSeconds);
    const double sentAt = c.stateTime.seconds(m.timeMs);
    c.clock.observe(sentAt, m_now);
    c.states.push(sentAt, s);
    c.accepted = s;
    c.acceptedTimeMs = m.timeMs;
    c.acceptedAt = m_now;
    c.hasState = true;
}

bool NetServer::placePlayer(uint8_t id, const glm::vec3& position, double seconds) {
    for (Client& c : m_clients) {
        if (c.id != id) continue;
        c.placing = true;
        c.placeAt = position;
        c.placeUntil = m_now + seconds;
        c.accepted.position = position;
        sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Correction, CorrectionMsg{ position, c.slot });
        c.lastCorrection = m_now;
        return true;
    }
    return false;
}

// Back to the last move that passed (at most twice a second: the states
// already on their way from before it arrives are refused too).
void NetServer::correct(Client& c) {
    if (m_now - c.lastCorrection <= 0.5) return;
    sendMsg(m_transport, c.peer, Channel::Reliable, MessageType::Correction, CorrectionMsg{ c.accepted.position, c.slot });
    c.lastCorrection = m_now;
    ++m_corrections;
}

void NetServer::receive(Client& c, const NetEvent& e) {
    const std::optional<MessageType> type = peekType(e.data.data(), e.data.size());
    if (!type) return bad(c, "unknown message");
    if (c.id == 0 && *type != MessageType::Hello) return bad(c, "message before hello");
    switch (*type) {
    case MessageType::Hello:
        if (auto m = decode<HelloMsg>(*type, e.data.data(), e.data.size()); m && e.channel == Channel::Reliable) handleHello(c, *m);
        else bad(c, "hello");
        break;
    case MessageType::PlayerState:
        if (auto m = decode<PlayerStateMsg>(*type, e.data.data(), e.data.size())) handleState(c, *m);
        else bad(c, "player state");
        break;
    case MessageType::GameEvent:
        if (auto m = decode<GameEventMsg>(*type, e.data.data(), e.data.size())) {
            if (m_now - c.eventWindow >= 1.0) { c.eventWindow = m_now; c.eventsInWindow = 0; }
            if (++c.eventsInWindow > m_config.maxEventsPerSecond) return; // flooding: dropped
            if (m->kind >= kEventBodiesReset) return bad(c, "reserved event");
            m->fromPlayer = c.id; // whatever it claimed
            const Authority eventAuthority = authority.authority(c.id, Action::Event);
            if (eventAuthority == Authority::Server || (eventAuthority == Authority::Checked && checkEvent && !checkEvent(c.id, *m))) {
                ++m_refusedEvents;
                return;
            }
            if (onEvent) onEvent(*m);
        } else {
            bad(c, "event");
        }
        break;
    case MessageType::Guest:
        if (auto m = decode<GuestMsg>(*type, e.data.data(), e.data.size()); m && e.channel == Channel::Reliable) handleGuest(c, *m);
        else bad(c, "guest");
        break;
    case MessageType::Profile:
        if (auto m = decode<ProfileMsg>(*type, e.data.data(), e.data.size()); m && e.channel == Channel::Reliable) {
            // Flipping through colours is a few a second; more is flooding.
            if (m_now - c.eventWindow >= 1.0) { c.eventWindow = m_now; c.eventsInWindow = 0; }
            if (++c.eventsInWindow > m_config.maxEventsPerSecond) return;
            handleProfile(c, *m);
        } else {
            bad(c, "profile");
        }
        break;
    case MessageType::Input:
        if (!m_config.inputReplay) return bad(c, "inputs without input replay");
        if (auto m = decode<InputMsg>(*type, e.data.data(), e.data.size())) {
            // Resent until acknowledged: most are duplicates, dropped by the queue.
            for (const InputFrame& f : m->frames) c.inputs.push(f);
        } else {
            bad(c, "input");
        }
        break;
    case MessageType::BodyAck:
        if (auto m = decode<BodyAckMsg>(*type, e.data.data(), e.data.size())) c.bodyDeltas.ack(m->tick); // an unknown tick changes nothing
        else bad(c, "body ack");
        break;
    case MessageType::PlayerAck:
        if (auto m = decode<PlayerAckMsg>(*type, e.data.data(), e.data.size())) c.playerDeltas.ack(m->tick); // an unknown tick changes nothing
        else bad(c, "player ack");
        break;
    case MessageType::Voice:
        if (auto m = decode<VoiceMsg>(*type, e.data.data(), e.data.size())) {
            if (m_now - c.voiceWindow >= 1.0) { c.voiceWindow = m_now; c.voiceInWindow = 0; }
            if (++c.voiceInWindow > voice.maxPacketsPerSecond) return; // flooding: dropped
            m->speaker = c.id; // whatever it claimed
            routeVoice(*m, c.hasState ? &c.accepted.position : nullptr);
        } else {
            bad(c, "voice");
        }
        break;
    default:
        bad(c, "server-only message from a client");
        break;
    }
}

bool VoiceRules::reaches(VoiceChannel channel, uint8_t speaker, const glm::vec3* speakerPos, uint8_t listener, const glm::vec3* listenerPos) const {
    if (!enabled || speaker == listener || muted.count(speaker)) return false;
    switch (channel) {
    case VoiceChannel::Proximity:
        return speakerPos && listenerPos && glm::length(*speakerPos - *listenerPos) <= proximityRange;
    case VoiceChannel::Team:
        return allowTeam && (!team || team(speaker) == team(listener));
    case VoiceChannel::All:
        return allowAll;
    }
    return false;
}

void NetServer::sendVoice(const VoiceMsg& m) {
    if (m_config.dedicated) return; // no player of its own
    VoiceMsg copy = m;
    copy.speaker = 0;
    if (copy.data.size() > kMaxVoiceBytes) copy.data.resize(kMaxVoiceBytes);
    routeVoice(copy, m_hasLocal ? &m_local.position : nullptr);
}

void NetServer::routeVoice(const VoiceMsg& m, const glm::vec3* speakerPos) {
    std::vector<uint8_t> bytes;
    for (const Client& o : m_clients) {
        if (!o.id || o.slot != 0 || o.peer == kNoPeer || !voice.reaches(m.channel, m.speaker, speakerPos, o.id, o.hasState ? &o.accepted.position : nullptr)) continue;
        if (bytes.empty()) {
            VoiceMsg copy = m;
            bytes = encode(MessageType::Voice, copy);
        }
        m_transport.send(o.peer, Channel::Unreliable, bytes);
        ++m_voiceRelayed;
    }
    // The host's own ears (not on a dedicated server).
    if (!m_config.dedicated && onVoice && voice.reaches(m.channel, m.speaker, speakerPos, 0, m_hasLocal ? &m_local.position : nullptr)) onVoice(m);
}

void NetServer::update(double now) {
    m_now = now;
    if (!m_running) return;
    if (!m_started) {
        m_start = now;
        m_nextSnapshot = now;
        m_started = true;
    }
    std::vector<NetEvent> events;
    m_transport.poll(events);
    for (NetEvent& e : events) {
        switch (e.type) {
        case NetEvent::Type::Connected: {
            makeWaitingRoom();
            Client c;
            c.peer = e.peer;
            c.connectedAt = now;
            m_clients.push_back(std::move(c));
            break;
        }
        case NetEvent::Type::Disconnected:
            for (Client& g : m_clients)
                if (g.peer == e.peer && g.slot != 0) dropGuest(g, "left", false);
            if (Client* c = byPeer(e.peer)) {
                c->peer = kNoPeer; // gone: nothing more is sent to it
                const uint8_t id = c->id;
                PlayerInfoMsg left{ id, false, c->name, c->character };
                c->id = 0; // erased with the others below
                if (id) {
                    authority.forget(id);
                    forgetPlayer(id);
                    broadcastReliable(encode(MessageType::PlayerInfo, left), -1);
                    if (onPlayer) onPlayer(id, false);
                }
            }
            break;
        case NetEvent::Type::Received:
            if (Client* c = byPeer(e.peer)) {
                // Row 81: over its allowance, a packet is dropped unread, and a connection that keeps it up is dropped.
                if (!c->flood.admit(now, e.data.size(), m_config.flood)) {
                    ++m_floodDropped;
                    if (c->flood.persistent(m_config.flood)) drop(*c, "flooding");
                    break;
                }
                receive(*c, e);
            }
            break;
        }
    }
    // Rejected or kicked in the loop above.
    std::erase_if(m_clients, [](const Client& c) { return c.peer == kNoPeer; });
    // Connected but never said hello: drop.
    for (Client& c : m_clients)
        if (c.id == 0 && c.peer != kNoPeer && now - c.connectedAt > m_config.helloTimeout) drop(c, "no hello");
    std::erase_if(m_clients, [](const Client& c) { return c.peer == kNoPeer; });

    if (now >= m_nextSnapshot) {
        const double interval = 1.0 / std::max<uint16_t>(1, m_config.snapshotHz);
        m_nextSnapshot = std::max(m_nextSnapshot + interval, now);
        ++m_bodyTick;
        m_roundQuantized.reset(); // states may have moved since the last round
        // Row 81: where everyone is, once a round, so each client's neighbours cost about the neighbours.
        if (m_config.interestRadius > 0.0f) {
            if (m_playerGrid.cellSize() != std::max(1.0f, m_config.interestRadius)) {
                m_playerGrid = InterestGrid(m_config.interestRadius);
                m_bodyGrid = InterestGrid(m_config.interestRadius);
            }
            m_playerGrid.clear();
            if (m_hasLocal) m_playerGrid.add(0, m_local.position);
            for (const auto& [slot, g] : m_localGuests)
                if (g.id && g.hasState) m_playerGrid.add(g.id, g.state.position);
            for (const Client& o : m_clients)
                if (o.id && o.peer != kNoPeer && o.hasState) m_playerGrid.add(o.id, o.accepted.position);
            m_bodyGrid.clear();
            for (const NetBodyState& b : m_bodies) m_bodyGrid.add(b.id, b.position);
        }
        for (Client& c : m_clients)
            if (c.id && c.slot == 0 && c.peer != kNoPeer) sendSnapshot(c);
    }
    // One net tick's hits, dents and breaks in one reliable message to everyone (Kontact lanes, G807).
    if (m_batch.due(now)) {
        EventBatchMsg batch;
        if (m_batch.takeMsg(++m_batchTick, now, batch)) {
            const std::vector<uint8_t> data = encode(MessageType::EventBatch, batch);
            m_eventBatchBytes += data.size();
            ++m_eventBatches;
            broadcastReliable(data, -1);
        }
    }
}

void NetServer::inputTick() {
    for (Client& c : m_clients)
        if (c.id) c.inputs.beginTick();
}

bool NetServer::nextInput(uint8_t id, InputFrame& out) {
    Client* c = byId(id);
    return c && m_config.inputReplay && c->inputs.next(out);
}

void NetServer::setPlayerState(uint8_t id, const NetPlayerState& state) {
    Client* c = byId(id);
    if (!c || !m_config.inputReplay || !c->inputs.started()) return;
    c->accepted = state;
    c->acceptedAt = m_now;
    c->hasState = true;
    c->ackTick = c->inputs.lastPlayed();
    c->ackPending = true;
}

const InputQueue* NetServer::inputs(uint8_t id) const {
    for (const Client& c : m_clients)
        if (c.id == id && c.id) return &c.inputs;
    return nullptr;
}

// Players, then bodies by accumulated priority until the packet's budget
// is used. Awake bodies gain 1 per snapshot, sleeping ones 0.1, a body that
// just fell asleep gets a boost so its resting pose arrives. When the
// players don't all fit (a lobby of 100), they get at most 60% of the
// packet, most important first by their own accumulated priority; the
// others are listed as present and come in a later snapshot.
void NetServer::sendSnapshot(Client& c) {
    SnapshotMsg s;
    s.serverTimeMs = timeMs();
    // Row 81 (NetConfig::interestRadius): only the players and bodies near one of this screen's players. One sent already stays
    // until it is interestKeep times as far; a screen with no position yet is sent everyone.
    const float radius = m_config.interestRadius;
    const float keep = radius * std::max(1.0f, m_config.interestKeep);
    std::vector<glm::vec3> eyes;
    if (radius > 0.0f)
        for (const Client& v : m_clients)
            if (v.peer == c.peer && v.id && v.hasState) eyes.push_back(v.accepted.position);
    const bool interest = !eyes.empty();
    std::vector<uint16_t> nearBodies;
    if (interest) {
        std::vector<InterestGrid::Hit> hits;
        for (const glm::vec3& eye : eyes) m_playerGrid.within(eye, keep, hits);
        const std::bitset<256> was = c.interest;
        c.interest.reset();
        for (const InterestGrid::Hit& h : hits)
            if (h.id < 256 && (h.distance <= radius || was.test(h.id))) c.interest.set(h.id);
        hits.clear();
        for (const glm::vec3& eye : eyes) m_bodyGrid.within(eye, keep, hits);
        nearBodies.reserve(hits.size());
        for (const InterestGrid::Hit& h : hits) nearBodies.push_back(h.id);
        std::sort(nearBodies.begin(), nearBodies.end());
        nearBodies.erase(std::unique(nearBodies.begin(), nearBodies.end()), nearBodies.end());
    } else {
        c.interest.reset();
    }
    auto nearby = [&](uint8_t id) { return !interest || c.interest.test(id); };
    auto bodyNearby = [&](uint16_t id) { return !interest || std::binary_search(nearBodies.begin(), nearBodies.end(), id); };
    if (m_hasLocal && nearby(0) && mayShow(c, 0)) s.players.push_back({ 0, m_local });
    for (const auto& [slot, g] : m_localGuests)
        if (g.hasState && nearby(g.id) && mayShow(c, g.id)) s.players.push_back({ g.id, g.state });
    // Not the players on the client's own screen: it has them already.
    for (const Client& o : m_clients)
        if (o.id && o.peer != c.peer && o.hasState && nearby(o.id) && mayShow(c, o.id)) s.players.push_back({ o.id, o.accepted });
    // Bits: header 5+32+8+8+1, player ~133 + its extra and anim bytes, body ~130 asleep / ~175 awake.
    int64_t budget = static_cast<int64_t>(m_config.snapshotBytes) * 8 - 54;
    // With NetConfig::playerDeltas a player costs what its delta takes (a still one: its id and 2 bits). Each player is
    // quantized once a round for all clients, and its cost counted once per client (row 81 round 2: the savers' tick cost).
    auto quantized = [&](const SnapshotMsg::Player& p) -> const QuantPlayer& {
        if (!m_roundQuantized.test(p.id)) {
            m_roundPlayers[p.id] = quantizePlayer(p.id, p.state);
            m_roundQuantized.set(p.id);
        }
        return m_roundPlayers[p.id];
    };
    std::vector<int64_t> cost(s.players.size());
    int64_t allPlayers = 0;
    for (size_t i = 0; i < s.players.size(); ++i) {
        const SnapshotMsg::Player& p = s.players[i];
        cost[i] = m_config.playerDeltas ? c.playerDeltas.bits(quantized(p))
                                        : 133 + 8 * static_cast<int64_t>(p.state.extra.size() + p.state.anim.size());
        allPlayers += cost[i];
    }
    if (allPlayers > budget * 6 / 10) {
        const NetPlayerState* here = stateOf(c.id);
        std::vector<std::pair<float, size_t>> order;
        for (size_t i = 0; i < s.players.size(); ++i) {
            const uint8_t id = s.players[i].id;
            float w = 0.5f;
            if (playerPriority) w = playerPriority(c.id, id);
            else if (group(id) == group(c.id)) w = 2.0f;
            else if (here) w = 1.0f / (1.0f + glm::length(s.players[i].state.position - here->position) / 20.0f);
            float& p = c.playerPriority[id];
            p += w;
            order.push_back({ p, i });
        }
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        // The present list costs about a bit per id up to the highest.
        int64_t left = budget * 6 / 10 - 9 - static_cast<int64_t>(kMaxPlayers);
        std::vector<SnapshotMsg::Player> sent;
        for (const auto& [p, i] : order) {
            const SnapshotMsg::Player& pl = s.players[i];
            if (cost[i] <= left) {
                left -= cost[i];
                sent.push_back(pl);
                c.playerPriority[pl.id] = 0.0f;
            } else {
                s.present.push_back(pl.id);
            }
        }
        s.players = std::move(sent);
        budget -= budget * 6 / 10 - left;
    } else {
        budget -= allPlayers;
    }
    if (m_config.playerDeltas) {
        // Row 81: the same players and present list, as deltas against what this client acked (PlayerAck).
        std::vector<QuantPlayer> going;
        going.reserve(s.players.size());
        for (const SnapshotMsg::Player& p : s.players) going.push_back(quantized(p)); // quantized above, when costed
        s.playerDeltas = c.playerDeltas.writeQuantized(m_bodyTick, std::move(going), s.present);
        s.players.clear();
        s.present.clear();
    }
    if (m_config.bodyDeltas) {
        // The bodies lane on its own (G807): every body this client may see, only what changed since its ack.
        std::vector<NetBodyState> seen;
        seen.reserve(m_bodies.size());
        for (const NetBodyState& b : m_bodies) {
            if (!bodyNearby(b.id)) continue;
            if (!m_bodyGroups.empty()) {
                const auto g = m_bodyGroups.find(b.id);
                if (!sees(c, g == m_bodyGroups.end() ? 0 : g->second)) continue;
            }
            seen.push_back(b);
        }
        BodyDeltasMsg d{ s.serverTimeMs, c.bodyDeltas.write(m_bodyTick, seen) };
        const std::vector<uint8_t> snap = encode(MessageType::Snapshot, s);
        m_snapshotBytes += snap.size();
        m_transport.send(c.peer, Channel::Unreliable, snap);
        const std::vector<uint8_t> data = encode(MessageType::BodyDeltas, d);
        m_bodyDeltaBytes += data.size();
        m_transport.send(c.peer, Channel::Unreliable, data);
        if (c.ackPending) {
            sendMsg(m_transport, c.peer, Channel::Unreliable, MessageType::InputAck, InputAckMsg{ c.ackTick, c.accepted });
            c.ackPending = false;
        }
        return;
    }
    std::vector<std::pair<float, const NetBodyState*>> order;
    order.reserve(m_bodies.size());
    for (const NetBodyState& b : m_bodies) {
        if (!bodyNearby(b.id)) continue;
        if (!m_bodyGroups.empty()) {
            const auto g = m_bodyGroups.find(b.id);
            if (!sees(c, g == m_bodyGroups.end() ? 0 : g->second)) continue;
        }
        float& p = c.priority[b.id];
        p += b.sleeping ? 0.1f : 1.0f;
        auto sent = c.sentSleeping.find(b.id);
        if (b.sleeping && (sent == c.sentSleeping.end() || !sent->second)) p += 5.0f;
        order.push_back({ p, &b });
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [p, b] : order) {
        const int64_t costHere = b->sleeping ? 130 : 175;
        if (budget < costHere || s.bodies.size() >= kMaxBodiesPerSnapshot) break;
        s.bodies.push_back(*b);
        budget -= costHere;
        c.priority[b->id] = 0.0f;
        c.sentSleeping[b->id] = b->sleeping;
    }
    const std::vector<uint8_t> snap = encode(MessageType::Snapshot, s);
    m_snapshotBytes += snap.size();
    m_snapshotBodyBytes += snapshotBodyBits(s) / 8;
    m_transport.send(c.peer, Channel::Unreliable, snap);
    if (c.ackPending) {
        sendMsg(m_transport, c.peer, Channel::Unreliable, MessageType::InputAck, InputAckMsg{ c.ackTick, c.accepted });
        c.ackPending = false;
    }
}

bool NetServer::sees(const Client& viewer, uint16_t g) const {
    for (const Client& v : m_clients) {
        if (v.peer != viewer.peer || !v.id) continue;
        if (group(v.id) == g) return true;
        const auto it = m_showing.find(v.id);
        if (it != m_showing.end() && std::find(it->second.begin(), it->second.end(), g) != it->second.end()) return true;
    }
    return false;
}

bool NetServer::mayShow(const Client& viewer, uint8_t subject) const {
    if ((!m_groups.empty() || !m_showing.empty()) && !sees(viewer, group(subject))) return false;
    if (!sendPlayer) return true;
    for (const Client& v : m_clients)
        if (v.peer == viewer.peer && v.id && sendPlayer(v.id, subject)) return true;
    return false;
}

void NetServer::setGroup(uint8_t player, uint16_t g) {
    if (g == 0) m_groups.erase(player);
    else m_groups[player] = g;
}

uint16_t NetServer::group(uint8_t player) const {
    const auto it = m_groups.find(player);
    return it == m_groups.end() ? 0 : it->second;
}

void NetServer::showGroups(uint8_t player, std::vector<uint16_t> groups) {
    if (groups.empty()) m_showing.erase(player);
    else m_showing[player] = std::move(groups);
}

void NetServer::setBodyGroup(uint16_t body, uint16_t g) {
    if (g == 0) m_bodyGroups.erase(body);
    else m_bodyGroups[body] = g;
}

void NetServer::setSolid(uint8_t player, bool isSolid) {
    if (isSolid) m_ghosts.erase(player);
    else m_ghosts.insert(player);
}

void NetServer::forgetPlayer(uint8_t id) {
    m_groups.erase(id);
    m_showing.erase(id);
    m_ghosts.erase(id);
    for (Client& c : m_clients) c.playerPriority.erase(id);
}

const NetPlayerState* NetServer::stateOf(uint8_t id) const {
    if (id == 0) return m_hasLocal ? &m_local : nullptr;
    for (const auto& [slot, g] : m_localGuests)
        if (g.id == id) return g.hasState ? &g.state : nullptr;
    for (const Client& c : m_clients)
        if (c.id == id) return c.hasState ? &c.accepted : nullptr;
    return nullptr;
}

std::vector<RemotePlayer> NetServer::players(double now) const {
    std::vector<RemotePlayer> out;
    for (const Client& c : m_clients) {
        if (!c.id) continue;
        RemotePlayer r;
        r.id = c.id;
        r.name = c.name;
        r.character = c.character;
        if (c.hasState && m_config.inputReplay) {
            r.state = c.accepted; // this server's own movement: now, not 100 ms ago
            r.hasState = true;
        } else if (c.hasState && c.clock.valid()) {
            r.state = interpolate(c.states, c.clock.senderNow(now) - m_config.interpolationDelay, m_config.maxExtrapolation);
            r.hasState = true;
        }
        out.push_back(std::move(r));
    }
    return out;
}

// ---------------------------------------------------------------- client

NetClient::NetClient(ITransport& transport, const NetConfig& config) : m_transport(transport), m_config(config) {}

NetClient::~NetClient() { disconnect(); }

bool NetClient::connect(const std::string& address, uint16_t port, const std::string& name, const std::string& character, std::string* error) {
    disconnect();
    m_server = m_transport.connect(address, port, error);
    if (m_server == kNoPeer) {
        m_status = Status::Disconnected;
        m_statusText = error ? *error : "can't connect";
        return false;
    }
    m_name = name.substr(0, kMaxNameLength);
    m_character = character.substr(0, kMaxCharacterLength);
    m_status = Status::Connecting;
    m_endedByServer = false;
    m_statusText = "connecting to " + address + ":" + std::to_string(port);
    m_started = false; // timers start at the next update()
    return true;
}

void NetClient::disconnect() {
    if (m_server != kNoPeer) {
        m_transport.disconnect(m_server);
        std::vector<NetEvent> flush;
        m_transport.poll(flush); // sends the goodbye
        m_transport.close();
    }
    m_server = kNoPeer;
    if (m_status == Status::Connecting || m_status == Status::Connected) {
        m_status = Status::Disconnected;
        m_statusText = "left";
    }
    m_players.clear();
    m_bodies.clear();
    m_clock.reset();
    m_serverMs.reset();
    m_haveSnapshot = false;
    // A new connection's deltas start again from tick 1: what the last one held must not count as their baselines.
    m_playerReader.reset();
    m_bodyReader = BodyDeltaReader();
    // Guests stay registered: a later connect() brings them in again.
    for (auto& [slot, g] : m_guests) {
        g.id = 0;
        g.asked = false;
    }
}

void NetClient::askGuest(uint8_t slot, Guest& g) {
    if (m_status != Status::Connected || g.asked) return;
    sendMsg(m_transport, m_server, Channel::Reliable, MessageType::Guest, GuestMsg{ slot, true, g.name, g.character });
    g.asked = true;
}

void NetClient::setProfile(const std::string& name, const std::string& character) {
    const std::string n = name.substr(0, kMaxNameLength), ch = character.substr(0, kMaxCharacterLength);
    if (n == m_name && ch == m_character) return;
    m_name = n;
    m_character = ch;
    if (m_status == Status::Connected) sendMsg(m_transport, m_server, Channel::Reliable, MessageType::Profile, ProfileMsg{ 0, m_name, m_character });
}

void NetClient::addGuest(uint8_t slot, const std::string& name, const std::string& character) {
    if (slot == 0 || slot >= kMaxLocalPlayers) return;
    Guest& g = m_guests[slot];
    const std::string n = name.substr(0, kMaxNameLength), ch = character.substr(0, kMaxCharacterLength);
    if (g.name == n && g.character == ch && (g.asked || m_status != Status::Connected)) return;
    if (g.asked) {
        // The same player picked another look: they keep their id.
        g.name = n;
        g.character = ch;
        sendMsg(m_transport, m_server, Channel::Reliable, MessageType::Profile, ProfileMsg{ slot, g.name, g.character });
        return;
    }
    g.name = n;
    g.character = ch;
    askGuest(slot, g);
}

void NetClient::removeGuest(uint8_t slot) {
    auto it = m_guests.find(slot);
    if (it == m_guests.end()) return;
    if (it->second.asked && m_status == Status::Connected)
        sendMsg(m_transport, m_server, Channel::Reliable, MessageType::Guest, GuestMsg{ slot, false, {}, {} });
    m_guests.erase(it);
}

void NetClient::setGuestState(uint8_t slot, const NetPlayerState& state) {
    auto it = m_guests.find(slot);
    if (it == m_guests.end()) return;
    it->second.state = state;
    it->second.hasState = true;
}

uint8_t NetClient::guestId(uint8_t slot) const {
    auto it = m_guests.find(slot);
    return it == m_guests.end() ? 0 : it->second.id;
}

bool NetClient::isOurs(uint8_t playerId) const {
    if (m_status != Status::Connected) return false;
    if (playerId == m_playerId) return true;
    return std::any_of(m_guests.begin(), m_guests.end(), [playerId](const auto& kv) { return kv.second.id && kv.second.id == playerId; });
}

void NetClient::sendEvent(uint16_t kind, const std::vector<uint8_t>& payload) {
    if (m_status != Status::Connected) return;
    GameEventMsg e{ 0, kind, payload };
    if (e.payload.size() > kMaxEventBytes) e.payload.resize(kMaxEventBytes);
    m_transport.send(m_server, Channel::Reliable, encode(MessageType::GameEvent, e));
}

void NetClient::sendInputs(const std::vector<InputFrame>& frames) {
    if (m_status != Status::Connected || !m_inputReplay || frames.empty()) return;
    // The wire carries only the newest tick: the others go only while
    // they're the ticks right before it.
    size_t first = frames.size() - 1;
    while (first > 0 && frames.size() - first < kMaxInputsPerMsg && frames[first - 1].tick + 1 == frames[first].tick) --first;
    InputMsg m;
    m.frames.assign(frames.begin() + static_cast<std::ptrdiff_t>(first), frames.end());
    sendMsg(m_transport, m_server, Channel::Unreliable, MessageType::Input, m);
}

void NetClient::sendVoice(VoiceChannel channel, uint16_t seq, const std::vector<uint8_t>& opusFrame) {
    if (m_status != Status::Connected || opusFrame.empty() || opusFrame.size() > kMaxVoiceBytes) return;
    VoiceMsg m{ 0, channel, seq, opusFrame };
    m_transport.send(m_server, Channel::Unreliable, encode(MessageType::Voice, m));
}

void NetClient::receive(const NetEvent& e) {
    const std::optional<MessageType> type = peekType(e.data.data(), e.data.size());
    if (!type) { ++m_badPackets; return; }
    const uint8_t* d = e.data.data();
    const size_t n = e.data.size();
    switch (*type) {
    case MessageType::Welcome:
        if (auto m = decode<WelcomeMsg>(*type, d, n)) {
            m_playerId = m->playerId;
            m_status = Status::Connected;
            m_statusText = "connected as player " + std::to_string(m->playerId);
            m_clock.observe(m_serverMs.seconds(m->serverTimeMs), m_now);
            m_inputReplay = m->inputReplay;
            m_tickHz = m->tickHz;
            m_hostShapes = m->shapes;
            if (shapesDiffer())
                log::get("Network")->warn("the host's collision shapes differ from this game's (shapes {} there, {} here): another build, or shapes "
                                          "cooked apart; things may rest or collide a little differently here", hex8(m_hostShapes), hex8(m_config.shapes));
            for (auto& [slot, g] : m_guests) askGuest(slot, g); // the other players on this screen
        } else ++m_badPackets;
        break;
    case MessageType::GuestAck:
        if (auto m = decode<GuestAckMsg>(*type, d, n); m && e.channel == Channel::Reliable) {
            auto it = m_guests.find(m->slot);
            if (it == m_guests.end() || !it->second.asked) break; // removed meanwhile
            it->second.id = m->playerId;
            if (!m->playerId) it->second.asked = false; // refused or removed: addGuest may ask again
            else m_players.erase(m->playerId);          // never drawn as someone else
            if (onGuest) onGuest(m->slot, m->playerId, m->reason);
        } else ++m_badPackets;
        break;
    case MessageType::InputAck:
        if (auto m = decode<InputAckMsg>(*type, d, n); m && m_inputReplay) {
            if (onInputAck) onInputAck(m->tick, m->state);
        } else ++m_badPackets;
        break;
    case MessageType::Reject:
        if (auto m = decode<RejectMsg>(*type, d, n)) {
            m_endedByServer = m_status == Status::Connected;
            m_status = Status::Rejected;
            m_statusText = m->reason;
        } else ++m_badPackets;
        break;
    case MessageType::PlayerInfo:
        if (auto m = decode<PlayerInfoMsg>(*type, d, n)) {
            if (isOurs(m->playerId)) break; // ourselves
            const bool known = m_players.count(m->playerId) > 0;
            if (m->present) {
                Player& p = m_players[m->playerId];
                p.name = m->name;
                p.character = m->character;
            } else {
                m_players.erase(m->playerId);
            }
            if (m->present && known) {
                if (onPlayerChanged) onPlayerChanged(m->playerId); // a new look, not a new player
            } else if (onPlayer) {
                onPlayer(m->playerId, m->present);
            }
        } else ++m_badPackets;
        break;
    case MessageType::Correction:
        if (auto m = decode<CorrectionMsg>(*type, d, n)) {
            if (m->slot == 0 && onCorrection) onCorrection(m->position);
            else if (m->slot != 0 && onGuestCorrection) onGuestCorrection(m->slot, m->position);
        } else ++m_badPackets;
        break;
    case MessageType::GameEvent:
        if (auto m = decode<GameEventMsg>(*type, d, n)) {
            if (m->kind == kEventBodiesReset) m_bodies.clear();
            else if (onEvent) onEvent(*m);
        } else ++m_badPackets;
        break;
    case MessageType::Spawn:
        if (auto m = decode<SpawnMsg>(*type, d, n); m && e.channel == Channel::Reliable) {
            if (onSpawn) onSpawn(*m);
        } else ++m_badPackets;
        break;
    case MessageType::Despawn:
        if (auto m = decode<DespawnMsg>(*type, d, n); m && e.channel == Channel::Reliable) {
            m_bodies.erase(m->id);
            if (onDespawn) onDespawn(m->id);
        } else ++m_badPackets;
        break;
    case MessageType::Break:
        if (auto m = decode<BreakMsg>(*type, d, n); m && e.channel == Channel::Reliable) {
            if (onBreak) onBreak(*m);
        } else ++m_badPackets;
        break;
    case MessageType::Voice:
        if (auto m = decode<VoiceMsg>(*type, d, n)) {
            if (m->speaker != m_playerId && onVoice) onVoice(*m);
        } else ++m_badPackets;
        break;
    case MessageType::BodyDeltas:
        if (auto m = decode<BodyDeltasMsg>(*type, d, n)) {
            m_bodyDeltaBytes += n;
            const uint32_t before = m_bodyReader.newestTick();
            if (!m_bodyReader.read(m->data.data(), m->data.size())) break; // its baseline is gone: the next one will do
            const uint32_t tick = m_bodyReader.newestTick();
            // Ack every packet read, so the server's baseline moves on (an older one acks the newest held: the same tick again).
            sendMsg(m_transport, m_server, Channel::Unreliable, MessageType::BodyAck, BodyAckMsg{ tick });
            if (tick == before) break; // a late one: the bodies it carried are already past
            const double t = m_serverMs.seconds(m->serverTimeMs);
            m_clock.observe(t, m_now);
            for (NetBodyState b : m_bodyReader.bodies()) {
                Timeline<NetBodyState>& line = m_bodies[b.id];
                // No velocity on the wire: from the last state, when it is recent.
                if (!line.empty() && t > line.newestTime() && t - line.newestTime() < 0.5)
                    b.velocity = b.sleeping ? glm::vec3(0.0f) : (b.position - line.newest().position) / float(t - line.newestTime());
                line.push(t, b);
            }
        } else ++m_badPackets;
        break;
    case MessageType::EventBatch:
        if (auto m = decode<EventBatchMsg>(*type, d, n)) {
            m_eventBatchBytes += n;
            if (onEventBatch) onEventBatch(*m);
        } else ++m_badPackets;
        break;
    case MessageType::Snapshot:
        if (auto m = decode<SnapshotMsg>(*type, d, n)) {
            m_snapshotBytes += n;
            m_snapshotBodyBytes += snapshotBodyBits(*m) / 8;
            // Row 81: players as deltas (NetConfig::playerDeltas on the server) are read into players and present first.
            bool playersRead = true;
            if (!m->playerDeltas.empty()) {
                uint32_t tick = 0;
                playersRead = m_playerReader.read(m->playerDeltas.data(), m->playerDeltas.size(), m->players, m->present, tick);
                // Acked every time, so the server's baseline moves on (a copy or a late one acks the newest held again).
                if (m_playerReader.newestTick() != 0)
                    sendMsg(m_transport, m_server, Channel::Unreliable, MessageType::PlayerAck, PlayerAckMsg{ m_playerReader.newestTick() });
            }
            // Unreliable packets can arrive late: an older snapshot still
            // fills in its time slot (Timeline keeps order).
            const double t = m_serverMs.seconds(m->serverTimeMs);
            m_clock.observe(t, m_now);
            if (!playersRead) {
                // A copy, or its baseline is gone: its bodies still count, its players come with the next one.
                for (const NetBodyState& b : m->bodies) m_bodies[b.id].push(t, b);
                break;
            }
            const bool newest = !m_haveSnapshot || static_cast<int32_t>(m->serverTimeMs - m_lastSnapshotMs) > 0;
            const uint32_t previousNewest = m_lastSnapshotMs;
            const bool hadSnapshot = m_haveSnapshot;
            if (newest) m_lastSnapshotMs = m->serverTimeMs;
            m_haveSnapshot = true;
            for (const SnapshotMsg::Player& p : m->players) {
                if (isOurs(p.id)) continue;
                Player& pl = m_players[p.id];
                if (newest) {
                    // Back after the server hid it (fog of war): start
                    // fresh rather than glide from where it was last seen.
                    if (pl.everIn && hadSnapshot && pl.lastInMs != previousNewest) pl.states.clear();
                    pl.lastInMs = m->serverTimeMs;
                    pl.everIn = true;
                }
                pl.states.push(t, p.state);
            }
            // Still there, just not in this one: not hidden.
            if (newest)
                for (uint8_t id : m->present) {
                    const auto it = m_players.find(id);
                    if (it == m_players.end() || isOurs(id)) continue;
                    Player& pl = it->second;
                    if (pl.everIn && hadSnapshot && pl.lastInMs != previousNewest) pl.states.clear();
                    pl.lastInMs = m->serverTimeMs;
                    pl.everIn = true;
                }
            for (const NetBodyState& b : m->bodies) m_bodies[b.id].push(t, b);
        } else ++m_badPackets;
        break;
    default:
        ++m_badPackets;
        break;
    }
}

void NetClient::update(double now) {
    m_now = now;
    if (m_server == kNoPeer) return;
    if (!m_started) {
        m_start = now;
        m_connectStarted = now;
        m_nextSend = now;
        m_started = true;
    }
    std::vector<NetEvent> events;
    m_transport.poll(events);
    for (NetEvent& e : events) {
        if (e.peer != m_server) continue;
        switch (e.type) {
        case NetEvent::Type::Connected: {
            HelloMsg h{ kProtocolVersion, m_config.gameId, m_name, m_character, m_config.password, m_config.shapes };
            sendMsg(m_transport, m_server, Channel::Reliable, MessageType::Hello, h);
            m_statusText = "saying hello";
            break;
        }
        case NetEvent::Type::Disconnected:
            if (m_status != Status::Rejected) {
                m_statusText = m_status == Status::Connecting ? "no answer (is the address and port right, and the host running?)"
                                                              : "the server closed the connection";
                m_status = Status::Disconnected;
            }
            m_server = kNoPeer;
            m_players.clear();
            for (auto& [slot, g] : m_guests) {
                g.id = 0;
                g.asked = false;
            }
            return;
        case NetEvent::Type::Received:
            receive(e);
            break;
        }
    }
    if (m_status == Status::Rejected) {
        disconnect();
        m_status = Status::Rejected;
        return;
    }
    if (m_status == Status::Connecting && now - m_connectStarted > m_config.connectTimeout) {
        disconnect();
        m_status = Status::Disconnected;
        m_statusText = "no answer from the server";
        return;
    }
    if (m_status == Status::Connected && m_hasLocal && !m_inputReplay && now >= m_nextSend) {
        m_nextSend = std::max(m_nextSend + 1.0 / std::max<uint16_t>(1, m_config.stateHz), now);
        PlayerStateMsg m{ timeMs(), m_local, 0 };
        sendMsg(m_transport, m_server, Channel::Unreliable, MessageType::PlayerState, m);
        m_local.flags &= static_cast<uint8_t>(~kPlayerTeleported); // sent once
        for (auto& [slot, g] : m_guests) {
            if (!g.id || !g.hasState) continue;
            PlayerStateMsg gm{ timeMs(), g.state, slot };
            sendMsg(m_transport, m_server, Channel::Unreliable, MessageType::PlayerState, gm);
            g.state.flags &= static_cast<uint8_t>(~kPlayerTeleported);
        }
    }
}

double NetClient::renderTime(double now) const {
    return m_clock.senderNow(now) - m_config.interpolationDelay;
}

std::vector<RemotePlayer> NetClient::players(double now) const {
    std::vector<RemotePlayer> out;
    for (const auto& [id, p] : m_players) {
        RemotePlayer r;
        r.id = id;
        r.name = p.name;
        r.character = p.character;
        // Left out of the newest snapshot: the server is hiding it.
        const bool hidden = p.everIn && p.lastInMs != m_lastSnapshotMs;
        if (!hidden && !p.states.empty() && m_clock.valid()) {
            r.state = interpolate(p.states, renderTime(now), m_config.maxExtrapolation);
            r.hasState = true;
        }
        out.push_back(std::move(r));
    }
    return out;
}

bool NetClient::body(uint16_t id, double now, NetBodyState& out) const {
    auto it = m_bodies.find(id);
    if (it == m_bodies.end() || it->second.empty() || !m_clock.valid()) return false;
    out = interpolate(it->second, renderTime(now), m_config.maxExtrapolation);
    return true;
}

std::vector<uint16_t> NetClient::bodyIds() const {
    std::vector<uint16_t> ids;
    ids.reserve(m_bodies.size());
    for (const auto& kv : m_bodies) ids.push_back(kv.first);
    return ids;
}

} // namespace khy::net
