# khy/net/Authority.h

Who decides what, per player role (docs/ANTI_CHEAT.md "Server authority").

- `enum class Authority : uint8_t`: The server applies it in NetServer (authority member). The defaults are today's behaviour: players' moves Checked, their events Checked (which passes when the game sets no checkEvent).
- `enum class Action : uint8_t`: What a player does: move or send an event.
- `struct RolePolicy`: How one role is trusted: for moves and for events.
- `Authority of(Action a) const`: How much a role is trusted for an action.
- `class AuthorityPolicy`: Who decides what, per player role.
- `static AuthorityPolicy coop()`: A policy for co-op: moves checked, events trusted.
- `static AuthorityPolicy competitive()`: Players' moves and events all checked by the server; spectators server-only. For anything with a leaderboard or a prize.
- `bool setRole(const std::string& role, const RolePolicy& policy)`: Defines (or replaces) a role. Names are the game's own, 1..32 printable characters; false (and nothing changes) for others.
- `bool hasRole(const std::string& role) const`: Was this role set (setRole)?
- `const RolePolicy& role(const std::string& role) const`: The role's policy; an unknown role gets the default role's.
- `bool assign(uint8_t player, const std::string& role)`: Puts a player (NetServer id) in a role; false for an unknown role (the player keeps its current one). Unassigned players have kDefaultRole.
- `const std::string& roleOf(uint8_t player) const`: The player's role; kDefaultRole when none was assigned.
- `void forget(uint8_t player)`: Drops the player's role (it left).
- `Authority authority(uint8_t player, Action action) const`: How much a player is trusted for an action.
- `size_t roleCount() const`: How many roles there are.
- `const char* toString(Authority a)`: The authority's name.
