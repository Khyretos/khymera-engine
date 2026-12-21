#pragma once

// Row 82: one animation sync for multiplayer. What a player's animator shows, sent as which state each
// layer plays, where it is on the session's shared clock, how fast, and how much it counts, plus the
// parameters that drive its mixers. Never bones: every machine poses its own copy of the character from
// the same clips, which is also the cheapest on the wire (about 10 to 20 bytes a player).
//
// The sender captures (AnimSync::capture) its AnimPlayer with the shared clock (NetClient::serverTime, the
// server's own timeMs on the server) and puts the bytes in NetPlayerState::anim. Every other machine applies
// (AnimSync::apply) the remote player's state with the clock it draws remote players at (serverTime minus
// NetConfig::interpolationDelay): each layer then plays the same state at the same place, within a frame,
// whatever the lag, and a lost packet changes nothing (the next one says the same, a state's place follows
// from its start on the clock, not from counting frames). A new state fades in over `fade` seconds.
//
// Both ends make the same AnimSync with the same names (state keys or clip names, then the parameter names),
// so an index is all that is sent. A state or parameter not in the names is left out.

#include "khy/AnimPlayer.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy::net {

constexpr size_t kMaxAnimLayers = 4;      // layers sent (0 the base, then the upper body, ...)
constexpr size_t kMaxAnimParameters = 8;  // mixer parameters sent (speed, direction, ...)
constexpr size_t kMaxAnimNames = 64;      // states per AnimSync
constexpr size_t kMaxAnimBytes = 48;      // NetPlayerState::anim

// One layer as it plays.
struct AnimSyncLayer {
    uint8_t layer = 0;      // AnimPlayer layer index
    uint8_t state = 0;      // index into AnimSync::states()
    bool frozen = false;    // not moving (speed 0, paused): `start` is its normalized time instead
    bool loop = true;       // loops: its place is taken modulo 1
    double start = 0.0;     // shared-clock seconds at which it was (or would have been) at normalized time 0
    float rate = 0.0f;      // normalized times per second (speed / length; negative backwards)
    float weight = 1.0f;    // the layer's weight (layer 0: always 1)
};

// One mixer parameter.
struct AnimSyncParameter {
    uint8_t index = 0;      // into AnimSync::parameterNames()
    float value = 0.0f;     // -16..16, in steps of 1/64
};

// What one player's animator shows, at one moment of the shared clock.
struct AnimSyncState {
    std::vector<AnimSyncLayer> layers;
    std::vector<AnimSyncParameter> parameters;
};

// Turns what a player's animator shows into a small packet and back, over a fixed list of names both sides have.
class AnimSync {
public:
    // states: the keys of the states that may be sent (AnimPlayer::find; a clip's state is keyed by the clip's
    // name). parameters: the mixer parameters that may be sent (AnimPlayer::setParameter names). Past
    // kMaxAnimNames states or kMaxAnimParameters parameters the rest are left out.
    AnimSync(std::vector<std::string> states, std::vector<std::string> parameters = {});

    // The state keys that may be sent, in the order their indices count.
    const std::vector<std::string>& states() const { return m_states; }
    // The mixer parameters that may be sent, in the order their indices count.
    const std::vector<std::string>& parameterNames() const { return m_parameters; }
    int stateIndex(const std::string& key) const; // -1 when not in the names

    // What `player` shows now, `clock` = the shared clock's seconds now. A loop's start is moved by whole times
    // round to its last one, and a clip that has ended is sent frozen at its end, so `start` is always within
    // a loop's length (or the clip's) of now.
    AnimSyncState capture(AnimPlayer& player, double clock) const;
    // Makes `player` show `state` at `clock` (the shared clock's seconds at which the remote player is drawn this
    // frame): the same state per layer (a new one fades in over `fade` seconds), at the same place, at the same
    // speed, the same layer weights and parameters. Call it just before player.update(dt), with that dt: it sets
    // each state where it was at clock - dt, so the update lands it on `clock`. snap: seconds of difference past
    // which it jumps; under it the state's speed is nudged so it catches up over a tenth of a second (a speed
    // change seen a packet late never shows as a jump).
    void apply(AnimPlayer& player, const AnimSyncState& state, double clock, float dt = 0.0f, float fade = 0.2f,
               float snap = 0.1f) const;

    // Where a layer is at `clock`: its normalized time (modulo 1 for a loop; clamped at 0 for a clip not yet there).
    static float placeAt(const AnimSyncLayer& layer, double clock);

    // The wire: the bytes for NetPlayerState::anim (at most kMaxAnimBytes) and back. A start travels as the shared
    // clock's milliseconds modulo 65.536 s, so read() takes the reader's clock now (any time within 30 s of when
    // it was sent) to put it back. False when the bytes are not an AnimSyncState (too short, or an index past this
    // AnimSync's names).
    std::vector<uint8_t> write(const AnimSyncState& state) const;
    bool read(const std::vector<uint8_t>& bytes, double clock, AnimSyncState& out) const;

private:
    AnimState* resolve(AnimPlayer& player, uint8_t index) const;
    std::vector<std::string> m_states, m_parameters;
};

} // namespace khy::net
