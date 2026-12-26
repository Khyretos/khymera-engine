# khy/net/Visibility.h

Server fog of war (docs/ANTI_CHEAT.md "Fog of war"): which players each player may know about. The server knows everything; a client is only sent what its player could see or hear, so a wallhack has nothing to draw. The same idea as Valorant's and CS2's server-side fog of war.

- `struct VisibilitySettings`: Pure logic over a line-of-sight callback, so it runs on any world; makeRayClear() (NetModule / khy_server) uses the host's static level.
- `class Visibility`: Server fog of war: which players may know where which others are.
- `struct Player`: A player: its id and where it stands.
- `void update(double now, const std::vector<Player>& players)`: Brings every pair up to date for `now`. Players not in the list are forgotten.
- `bool visible(uint8_t viewer, uint8_t subject) const`: May `viewer` be told about `subject`? Unknown pairs: false.
- `void forget(uint8_t id)`: Drops every pair with this player in it (it left).
