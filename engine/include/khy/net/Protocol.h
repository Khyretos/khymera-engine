#pragma once

#include "khy/net/BitStream.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace khy::net {

// The engine's wire protocol, version kProtocolVersion (docs/NETWORKING.md
// "Messages"). Every message starts with its MessageType (5 bits) and has
// one serialize() for both directions (BitStream.h). A peer with another
// version is turned away at the Hello, never mis-decoded.
//
// Units and ranges (quantized; what the game sees after a round trip):
//   position  x, z in +-4096 m, y in -512..1536 m, 1/1024 m steps (~1 mm)
//   velocity  +-64 m/s per axis, 1/128 m/s steps
//   rotation  smallest-three quaternion, ~0.001 per component
//   yaw       0..360 degrees, 1024 steps (0.35 degrees)
constexpr uint16_t kProtocolVersion = 14; // 2: Spawn, Despawn, Break (#28); 3: join password (#42); 4: Voice; 5: Input, InputAck (#28);
                                          // 6: several players per connection (Guest, GuestAck), NetPlayerState::extra;
                                          // 7: extra up to 32 bytes; 8: up to 254 players, snapshots say who is
                                          // there but not in this one (Snapshot::present); 9: script bodies can be
                                          // glass or invisible (script_net::BodySpawn::look); 10: a player's name and
                                          // look change while in the game (Profile); 11: BodyDeltas, BodyAck, EventBatch (Kontact lanes, G807);
                                          // 12: NetPlayerState::anim (khy/net/AnimSync.h, row 82);
                                          // 13: Snapshot::playerDeltas, PlayerAck (khy/net/PlayerDeltas.h, row 81);
                                          // 14: HelloMsg::shapes, WelcomeMsg::shapes (G813, same shapes everywhere)
constexpr size_t kMaxPlayers = 254;       // ids 1..254 (a sport center's lobby: ~100 people)
constexpr size_t kMaxNameLength = 24;
constexpr size_t kMaxGameIdLength = 32;
constexpr size_t kMaxCharacterLength = 64;
constexpr size_t kMaxReasonLength = 128;
constexpr size_t kMaxPasswordLength = 64;
constexpr size_t kMaxEventBytes = 512;
constexpr size_t kMaxBodiesPerSnapshot = 255;
constexpr uint32_t kMaxBodyId = 65535;
constexpr size_t kMaxSpawnBytes = 256;    // a spawned object's description (game-defined)
constexpr size_t kMaxBordersPerBreak = 1024; // more go in several Break messages
constexpr uint32_t kMaxChunkId = 65535;
constexpr size_t kMaxVoiceBytes = 256;     // one Opus frame (20 ms at up to ~100 kbit/s)
constexpr size_t kMaxInputsPerMsg = 16;    // the newest unacknowledged inputs, resent until acknowledged
constexpr size_t kMaxLocalPlayers = 8;     // players on one connection (split screen online, a host's bots): slot 0 + 7 guests
constexpr size_t kMaxPlayerExtraBytes = 32; // NetPlayerState::extra (game-defined, e.g. where the hands are)
constexpr size_t kMaxPlayerAnimBytes = 48;  // NetPlayerState::anim (khy::net::AnimSync's bytes; kMaxAnimBytes)

constexpr float kWorldXZ = 4096.0f;
constexpr float kWorldYMin = -512.0f, kWorldYMax = 1536.0f;
constexpr float kPositionStep = 1.0f / 1024.0f;
constexpr float kMaxVelocity = 64.0f;
constexpr float kVelocityStep = 1.0f / 128.0f;

// The kinds of message the engine sends over the network.
enum class MessageType : uint8_t {
    Hello = 1,       // client -> server (reliable): who I am
    Welcome,         // server -> client (reliable): you're in, your id
    Reject,          // server -> client (reliable): not in, and why
    PlayerInfo,      // server -> clients (reliable): someone joined / left
    Correction,      // server -> one client (reliable): you're here, not there
    GameEvent,       // either way (reliable): game-defined, relayed by the server
    PlayerState,     // client -> server (unreliable): my player now
    Snapshot,        // server -> client (unreliable): everyone and the bodies now
    Spawn,           // server -> clients (reliable): an object the host made (a script's body)
    Despawn,         // server -> clients (reliable): it's gone
    Break,           // server -> clients (reliable): these borders of a breakable broke
    Voice,           // either way (unreliable): 20 ms of someone's voice, Opus-coded
    Input,           // client -> server (unreliable): my newest inputs (input replay, khy/net/InputReplay.h)
    InputAck,        // server -> one client (unreliable): your player after your input N
    Guest,           // client -> server (reliable): another player on this screen joins / leaves
    GuestAck,        // server -> one client (reliable): that player's id, or why not
    Profile,         // client -> server (reliable): one of my players has a new name or look
    BodyDeltas,      // server -> client (unreliable): the bodies changed since its BodyAck (NetConfig::bodyDeltas, khy/net/BodyDeltas.h)
    BodyAck,         // client -> server (unreliable): the newest BodyDeltas tick I hold
    EventBatch,      // server -> clients (reliable): one net tick's hits, dents and breaks (khy/net/EventBatch.h)
    PlayerAck,       // client -> server (unreliable): the newest Snapshot::playerDeltas tick I hold (NetConfig::playerDeltas)
    Count
};

// A player as the game describes it: where, how fast, which way, and what
// it's doing (the game's own state machine, e.g. khy::Locomotion::State),
// enough for a remote copy to animate the same.
struct NetPlayerState {
    glm::vec3 position{0.0f};  // feet
    glm::vec3 velocity{0.0f};
    float yaw = 0.0f;          // degrees
    uint8_t state = 0;         // 0..15, game-defined
    uint8_t flags = 0;         // 8 game-defined bits (crouch, jumped, ...)
    float speed = 0.0f;        // 0..20 m/s, for the animation blend
    float progress = 0.0f;     // 0..1, e.g. how far into a vault
    float aux = 0.0f;          // 0..32, game-defined (fall height, ...)
    // Up to kMaxPlayerExtraBytes of the game's own, sent with every state
    // (a climber's hands and feet, an aim direction). Not interpolated:
    // the nearer of the two samples, like `state` and `flags`.
    std::vector<uint8_t> extra{};
    // Row 82: what its animator shows (khy/net/AnimSync.h: each layer's state, its place on the shared clock,
    // speed and weight, and the mixers' parameters; never bones). Empty when the game doesn't sync animation.
    // The nearer of two samples, like extra: a state's place follows from the clock, so it needs no blending.
    std::vector<uint8_t> anim{};
};
// Flag bits the engine itself understands (the rest are the game's).
constexpr uint8_t kPlayerTeleported = 1u << 7; // a legitimate jump in position (spawn, scene change)

// One tick of what a player asked for (input replay, khy/net/InputReplay.h).
struct InputFrame {
    uint32_t tick = 0;        // the client's tick number, +1 each tick from 0
    glm::vec2 move{0.0f};     // world-space wish direction on X/Z, length 0..1
    float yaw = 0.0f;         // degrees 0..360, where the player looks
    uint8_t buttons = 0;      // kButton* (InputReplay.h) and the game's own bits
};

// A rigid body in a snapshot (server-authoritative physics).
struct NetBodyState {
    uint16_t id = 0;
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 velocity{0.0f};
    bool sleeping = false;
};

// The client's hello: version, game, name, character and password.
struct HelloMsg {
    uint16_t version = kProtocolVersion;
    std::string gameId, name, character;
    std::string password{};    // "" when the server has none (docs/SERVER_HOSTING.md)
    uint32_t shapes = 0;       // G813: the joiner's shipped collision shapes (khy::shapefit::shippedShapesNumber; 0 = none)
};
// The server's welcome: your id, the limits and the rates.
struct WelcomeMsg {
    uint8_t playerId = 0;
    uint8_t maxPlayers = 0;
    uint16_t snapshotHz = 0;
    uint32_t serverTimeMs = 0;
    bool inputReplay = false;  // send Input, not PlayerState: the server moves your player (InputReplay.h)
    uint16_t tickHz = 60;      // input ticks per second, with inputReplay
    uint32_t shapes = 0;       // G813: the host's shipped collision shapes (0 = none): a joiner with others is told
};
// The server's refusal and its reason.
struct RejectMsg { std::string reason; };
// Someone joined or left.
struct PlayerInfoMsg {
    uint8_t playerId = 0;
    bool present = true;       // false: left
    std::string name, character;
};
// The server puts a player back at a position.
struct CorrectionMsg {
    glm::vec3 position{0.0f};
    uint8_t slot = 0;          // which of the connection's players (0 = its first)
};
// Several players on one connection (split screen online, docs/NETWORKING.md
// "Several players on one screen"). Slot 0 is the connection's own player
// (its Hello); slots 1.. are guests the client adds and removes while
// connected. Each gets a player id of its own: everyone else sees them as
// ordinary players.
struct GuestMsg {
    uint8_t slot = 1;          // 1 .. kMaxLocalPlayers - 1
    bool present = true;       // false: that player left (the connection stays)
    std::string name, character;
};
// A player picked another look (or name) while in the game: a lobby's
// colour, car, outfit. The server keeps it and tells everyone with a
// PlayerInfo for a player they already know.
struct ProfileMsg {
    uint8_t slot = 0;          // 0 = the connection's own player, 1.. its guests
    std::string name, character;
};
// The answer to a request for a second local player.
struct GuestAckMsg {
    uint8_t slot = 1;
    uint8_t playerId = 0;      // 0: refused (or removed by the server), see reason
    std::string reason;
};
// A game's own event sent to others.
struct GameEventMsg {
    uint8_t fromPlayer = 0;    // filled in by the server, never trusted from a client
    uint16_t kind = 0;
    std::vector<uint8_t> payload;
};
// An object the host created at run time (a server script's body or
// breakable): `id` is its network id (a body's id in snapshots, or a
// breakable's in Break), `kind` says who builds it on a client, `desc` is
// that builder's own serialized description. Persistent spawns are
// repeated to late joiners; transient ones (a thrown ball) are not.
struct SpawnMsg {
    uint16_t id = 0;
    uint16_t kind = 0;
    std::vector<uint8_t> desc;
};
// Says an object is gone.
struct DespawnMsg { uint16_t id = 0; };
// Pieces of a breakable (khy::BreakGraph) that came apart on the host:
// each border is the pair of piece (chunk) ids either side of it. The same
// baked pieces and the same broken borders give the same pieces on every
// machine; `seed` is the breakable's fracture seed, so a client whose copy
// was baked differently notices instead of breaking it wrongly.
struct BreakMsg {
    uint16_t id = 0;
    uint32_t seed = 0;
    std::vector<std::pair<uint16_t, uint16_t>> borders;
};
// Voice chat (docs/NETWORKING.md "Voice"): one Opus frame. A client sends
// its own; the server passes it to whoever should hear it (VoiceRules),
// with `speaker` set to who really said it.
enum class VoiceChannel : uint8_t { Proximity = 0, Team = 1, All = 2 };
// One voice frame and who said it on which channel.
struct VoiceMsg {
    uint8_t speaker = 0;       // filled in by the server, never trusted from a client
    VoiceChannel channel = VoiceChannel::Proximity;
    uint16_t seq = 0;          // per speaker, +1 per frame (gaps: lost, conceal them)
    std::vector<uint8_t> data;
};
// Consecutive ticks, oldest first.
struct InputMsg { std::vector<InputFrame> frames; };
// The server's answer to inputs: how far it got and the player then.
struct InputAckMsg {
    uint32_t tick = 0;         // the last of your inputs the server played
    NetPlayerState state;      // your player after it
};
// A player's state, sent by that player.
struct PlayerStateMsg {
    uint32_t timeMs = 0;       // sender's clock
    NetPlayerState state;
    uint8_t slot = 0;          // which of the connection's players (GuestMsg)
};
// The server's picture of all players at a time.
struct SnapshotMsg {
    uint32_t serverTimeMs = 0;
    // One player in a snapshot.
    struct Player { uint8_t id; NetPlayerState state; };
    std::vector<Player> players;
    std::vector<NetBodyState> bodies;
    // Players still there for this client but not in this snapshot (a big
    // game sends far ones less often). Anyone in neither list is hidden
    // from it (fog of war, another group).
    std::vector<uint8_t> present;
    // NetConfig::playerDeltas (khy/net/PlayerDeltas.h, row 81): the players as one PlayerDeltaWriter packet instead of
    // `players` and `present` (both empty then); the client reads it into them.
    std::vector<uint8_t> playerDeltas{};
};
constexpr size_t kMaxPlayerDeltaBytes = 8192; // Snapshot::playerDeltas at most (every player whole is ~5 KB)
// The client holds player deltas tick `tick` (deltas from now on are taken against it).
struct PlayerAckMsg { uint32_t tick = 0; };

constexpr size_t kMaxBodyDeltaBytes = 1400; // one BodyDeltas packet's body bytes at most
// The bodies lane as deltas (khy/net/BodyDeltas.h): the server's time and one BodyDeltaWriter packet.
struct BodyDeltasMsg {
    uint32_t serverTimeMs = 0;
    std::vector<uint8_t> data;
};
// The client holds BodyDeltas tick `tick` (deltas from now on are taken against it).
struct BodyAckMsg { uint32_t tick = 0; };

// Reads or writes a position in the stream.
template <typename Stream>
void serializePosition(Stream& s, glm::vec3& p) {
    s.vec3(p, glm::vec3(-kWorldXZ, kWorldYMin, -kWorldXZ), glm::vec3(kWorldXZ, kWorldYMax, kWorldXZ), kPositionStep);
}

// Reads or writes a NetPlayerState: the same code for both directions.
template <typename Stream>
void serialize(Stream& s, NetPlayerState& p) {
    serializePosition(s, p.position);
    s.vec3(p.velocity, kMaxVelocity, kVelocityStep);
    s.real(p.yaw, 0.0f, 360.0f, 360.0f / 1023.0f);
    s.integer(p.state, 0, 15);
    s.integer(p.flags, 0, 255);
    s.real(p.speed, 0.0f, 20.0f, 20.0f / 255.0f);
    s.real(p.progress, 0.0f, 1.0f, 1.0f / 63.0f);
    s.real(p.aux, 0.0f, 32.0f, 32.0f / 255.0f);
    s.bytes(p.extra, kMaxPlayerExtraBytes);
    s.bytes(p.anim, kMaxPlayerAnimBytes);
}

// Reads or writes a NetBodyState: the same code for both directions.
template <typename Stream>
void serialize(Stream& s, NetBodyState& b) {
    s.integer(b.id, 0, kMaxBodyId);
    s.boolean(b.sleeping);
    serializePosition(s, b.position);
    s.quat(b.rotation);
    if (!b.sleeping) s.vec3(b.velocity, kMaxVelocity, kVelocityStep);
    else if constexpr (Stream::kReading) b.velocity = glm::vec3(0.0f);
}

// Reads or writes a HelloMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, HelloMsg& m) {
    s.integer(m.version, 0, 65535);
    s.string(m.gameId, kMaxGameIdLength);
    s.string(m.name, kMaxNameLength);
    s.string(m.character, kMaxCharacterLength);
    s.string(m.password, kMaxPasswordLength);
    s.bits(m.shapes, 32);
}
// Reads or writes a WelcomeMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, WelcomeMsg& m) {
    s.integer(m.playerId, 0, kMaxPlayers);
    s.integer(m.maxPlayers, 1, kMaxPlayers);
    s.integer(m.snapshotHz, 1, 120);
    s.bits(m.serverTimeMs, 32);
    s.boolean(m.inputReplay);
    s.integer(m.tickHz, 1, 240);
    s.bits(m.shapes, 32);
}
// Reads or writes a RejectMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, RejectMsg& m) { s.string(m.reason, kMaxReasonLength); }
// Reads or writes a PlayerInfoMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, PlayerInfoMsg& m) {
    s.integer(m.playerId, 0, kMaxPlayers);
    s.boolean(m.present);
    s.string(m.name, kMaxNameLength);
    s.string(m.character, kMaxCharacterLength);
}
// Reads or writes a CorrectionMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, CorrectionMsg& m) {
    serializePosition(s, m.position);
    s.integer(m.slot, 0, kMaxLocalPlayers - 1);
}
// Reads or writes a GuestMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, GuestMsg& m) {
    s.integer(m.slot, 1, kMaxLocalPlayers - 1);
    s.boolean(m.present);
    s.string(m.name, kMaxNameLength);
    s.string(m.character, kMaxCharacterLength);
}
// Reads or writes a ProfileMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, ProfileMsg& m) {
    s.integer(m.slot, 0, kMaxLocalPlayers - 1);
    s.string(m.name, kMaxNameLength);
    s.string(m.character, kMaxCharacterLength);
}
// Reads or writes a GuestAckMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, GuestAckMsg& m) {
    s.integer(m.slot, 1, kMaxLocalPlayers - 1);
    s.integer(m.playerId, 0, kMaxPlayers);
    s.string(m.reason, kMaxReasonLength);
}
// Reads or writes a GameEventMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, GameEventMsg& m) {
    s.integer(m.fromPlayer, 0, kMaxPlayers);
    s.integer(m.kind, 0, 65535);
    s.bytes(m.payload, kMaxEventBytes);
}
// Reads or writes a SpawnMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, SpawnMsg& m) {
    s.integer(m.id, 0, kMaxBodyId);
    s.integer(m.kind, 0, 65535);
    s.bytes(m.desc, kMaxSpawnBytes);
}
// Reads or writes a DespawnMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, DespawnMsg& m) { s.integer(m.id, 0, kMaxBodyId); }
// Reads or writes a BreakMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, BreakMsg& m) {
    s.integer(m.id, 0, kMaxBodyId);
    s.bits(m.seed, 32);
    uint32_t count = static_cast<uint32_t>(m.borders.size());
    s.integer(count, 0, kMaxBordersPerBreak);
    // 32 bits per border: a count the packet can't hold is refused first.
    if constexpr (Stream::kReading) {
        if (static_cast<size_t>(count) * 32 > s.bitsLeft()) s.fail();
        m.borders.resize(s.ok() ? count : 0);
    }
    for (auto& [a, b] : m.borders) {
        s.integer(a, 0, kMaxChunkId);
        s.integer(b, 0, kMaxChunkId);
    }
}
// Reads or writes a VoiceMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, VoiceMsg& m) {
    s.integer(m.speaker, 0, kMaxPlayers);
    uint8_t channel = static_cast<uint8_t>(m.channel);
    s.integer(channel, 0, 2);
    m.channel = static_cast<VoiceChannel>(channel);
    s.integer(m.seq, 0, 65535);
    s.bytes(m.data, kMaxVoiceBytes);
}
// Reads or writes a InputMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, InputMsg& m) {
    // The newest tick, then each input: the others are the ticks before it.
    uint32_t newest = m.frames.empty() ? 0 : m.frames.back().tick;
    s.bits(newest, 32);
    uint32_t count = static_cast<uint32_t>(m.frames.size());
    s.integer(count, 1, kMaxInputsPerMsg);
    if constexpr (Stream::kReading) m.frames.resize(s.ok() ? count : 0);
    for (size_t i = 0; i < m.frames.size(); ++i) {
        InputFrame& f = m.frames[i];
        if constexpr (Stream::kReading) f.tick = newest - static_cast<uint32_t>(m.frames.size() - 1 - i);
        int x = static_cast<int>(std::lround(glm::clamp(f.move.x, -1.0f, 1.0f) * 127.0f));
        int z = static_cast<int>(std::lround(glm::clamp(f.move.y, -1.0f, 1.0f) * 127.0f));
        s.integer(x, -127, 127);
        s.integer(z, -127, 127);
        if constexpr (Stream::kReading) f.move = glm::vec2(float(x), float(z)) / 127.0f;
        s.real(f.yaw, 0.0f, 360.0f, 360.0f / 1023.0f);
        s.integer(f.buttons, 0, 255);
    }
}
// Reads or writes a InputAckMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, InputAckMsg& m) {
    s.bits(m.tick, 32);
    serialize(s, m.state);
}
// Reads or writes a PlayerStateMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, PlayerStateMsg& m) {
    s.bits(m.timeMs, 32);
    serialize(s, m.state);
    s.integer(m.slot, 0, kMaxLocalPlayers - 1);
}
// Reads or writes a SnapshotMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, SnapshotMsg& m) {
    s.bits(m.serverTimeMs, 32);
    uint32_t players = static_cast<uint32_t>(m.players.size());
    s.integer(players, 0, kMaxPlayers);
    if constexpr (Stream::kReading) m.players.resize(s.ok() ? players : 0);
    for (SnapshotMsg::Player& p : m.players) {
        s.integer(p.id, 0, kMaxPlayers);
        serialize(s, p.state);
    }
    uint32_t bodies = static_cast<uint32_t>(m.bodies.size());
    s.integer(bodies, 0, kMaxBodiesPerSnapshot);
    // Each body is at least ~60 bits: a count the packet can't hold is a
    // lie, refused before allocating anything.
    if constexpr (Stream::kReading) {
        if (static_cast<size_t>(bodies) * 60 > s.bitsLeft()) s.fail();
        m.bodies.resize(s.ok() ? bodies : 0);
    }
    for (NetBodyState& b : m.bodies) serialize(s, b);
    bool deltas = !m.playerDeltas.empty();
    s.boolean(deltas);
    if (deltas) s.bytes(m.playerDeltas, kMaxPlayerDeltaBytes);
    // present: a bit per id up to the highest (none: one bit).
    bool any = !m.present.empty();
    s.boolean(any);
    if (!any) return;
    std::bitset<kMaxPlayers + 1> in;
    uint32_t top = 1;
    for (uint8_t id : m.present)
        if (id >= 1 && id <= kMaxPlayers) {
            in.set(id);
            top = std::max<uint32_t>(top, id);
        }
    s.integer(top, 1, kMaxPlayers);
    if constexpr (Stream::kReading) m.present.clear();
    for (uint32_t id = 1; id <= top && s.ok(); ++id) {
        bool bit = in.test(id);
        s.boolean(bit);
        if constexpr (Stream::kReading)
            if (bit) m.present.push_back(static_cast<uint8_t>(id));
    }
}

// Reads or writes a BodyDeltasMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, BodyDeltasMsg& m) {
    s.bits(m.serverTimeMs, 32);
    s.bytes(m.data, kMaxBodyDeltaBytes);
}
// Reads or writes a BodyAckMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, BodyAckMsg& m) { s.bits(m.tick, 32); }
// Reads or writes a PlayerAckMsg: the same code for both directions.
template <typename Stream> void serialize(Stream& s, PlayerAckMsg& m) { s.bits(m.tick, 32); }

// Whole messages: the type, then the body. decode() returns nullopt for
// anything malformed (wrong type, truncated, out of range, trailing junk
// longer than the final byte's padding).
template <typename Msg>
std::vector<uint8_t> encode(MessageType type, Msg& msg) {
    std::vector<uint8_t> out;
    {
        WriteStream w(out); // flushes when the block ends
        w.bits(static_cast<uint32_t>(type), 5);
        serialize(w, msg);
    }
    return out;
}

// The type of a packet, or nullopt if it has none we know.
[[nodiscard]] std::optional<MessageType> peekType(const uint8_t* data, size_t size);

// Reads a Msg from bytes; empty when they are not one.
template <typename Msg>
[[nodiscard]] std::optional<Msg> decode(MessageType expected, const uint8_t* data, size_t size) {
    ReadStream r(data, size); // the packet, type bits first
    uint32_t type = r.readBits(5);
    if (!r.ok() || type != static_cast<uint32_t>(expected)) return std::nullopt;
    Msg msg{};
    serialize(r, msg);
    if (!r.ok() || r.bitsLeft() >= 8) return std::nullopt;
    return msg;
}

} // namespace khy::net
