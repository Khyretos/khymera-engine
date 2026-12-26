# khy/modules/TeamsModule.h

A game's teams and team colours (khy/Teams.h) from its data/teams.json, for C++ and Lua (teams.*; 19 Dec 2026, moved out of Chaos Buddies). A lobby or the game hands it the players' picks (setPicker); everything that paints a team (the bodies, the bases, the HUD) asks it. A change to data/teams.json on disk is read again within a second.

- `class TeamsModule : public Module`: The module: the teams as read, the picks on top, teams.* for Lua.
- `const Teams& teams() const`: / The palette and teams as read.
- `std::vector<Teams::Pick> current() const`: Each team's colours now (palette indices): the shared ones (setShared) if set, else the picker's or Lua's picks resolved (Teams::resolve), else the defaults.
- `bool coloursOf(const std::string& id, glm::vec3& main, glm::vec3& trim) const`: Team `id`'s main and trim colours now; false (both grey) when there is no such team.
- `bool coloursOf(int team, glm::vec3& main, glm::vec3& trim) const`: / The same by the team's index.
- `void setPicker(std::function<std::vector<std::optional<Teams::Pick>>()> picker)`: Where the players' picks come from (a lobby): team i's pick, or nullopt for its default. Called whenever asked.
- `void setShared(std::optional<std::vector<Teams::Pick>> shared)`: Online, a joiner: the host's colours, team by team, used as they are; nullopt goes back to this machine's own.
- `void pick(int team, const Teams::Pick& p)`: A pick made from Lua (teams.pick): team i's main and trim, over the picker's.
