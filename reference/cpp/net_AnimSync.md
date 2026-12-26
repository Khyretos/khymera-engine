# khy/net/AnimSync.h

Row 82: one animation sync for multiplayer. What a player's animator shows, sent as which state each layer plays, where it is on the session's shared clock, how fast, and how much it counts, plus the parameters that drive its mixers. Never bones: every machine poses its own copy of the character from the same clips, which is also the cheapest on the wire (about 10 to 20 bytes a player).

- `struct AnimSyncLayer`: One layer as it plays.
- `struct AnimSyncParameter`: One mixer parameter.
- `struct AnimSyncState`: What one player's animator shows, at one moment of the shared clock.
- `class AnimSync`: Turns what a player's animator shows into a small packet and back, over a fixed list of names both sides have.
- `const std::vector<std::string>& states() const`: The state keys that may be sent, in the order their indices count.
- `const std::vector<std::string>& parameterNames() const`: The mixer parameters that may be sent, in the order their indices count.
- `int stateIndex(const std::string& key) const`: -1 when not in the names
- `AnimSyncState capture(AnimPlayer& player, double clock) const`: What `player` shows now, `clock` = the shared clock's seconds now. A loop's start is moved by whole times round to its last one, and a clip that has ended is sent frozen at its end, so `start` is always within a loop's length (or the clip's) of now.
- `void apply(AnimPlayer& player, const AnimSyncState& state, double clock, float dt = 0.0f, float fade = 0.2f, float snap = 0.1f) const`: Makes `player` show `state` at `clock` (the shared clock's seconds at which the remote player is drawn this frame): the same state per layer (a new one fades in over `fade` seconds), at the same place, at the same speed, the same layer weights and parameters. Call it just before player.update(dt), with that dt: it sets each state where it was at clock - dt, so the update lands it on `clock`. snap: seconds of difference past which it jumps; under it the state's speed is nudged so it catches up over a tenth of a second (a speed change seen a packet late never shows as a jump).
- `static float placeAt(const AnimSyncLayer& layer, double clock)`: Where a layer is at `clock`: its normalized time (modulo 1 for a loop; clamped at 0 for a clip not yet there).
- `std::vector<uint8_t> write(const AnimSyncState& state) const`: The wire: the bytes for NetPlayerState::anim (at most kMaxAnimBytes) and back. A start travels as the shared clock's milliseconds modulo 65.536 s, so read() takes the reader's clock now (any time within 30 s of when it was sent) to put it back. False when the bytes are not an AnimSyncState (too short, or an index past this AnimSync's names).
- `bool read(const std::vector<uint8_t>& bytes, double clock, AnimSyncState& out) const`: 
