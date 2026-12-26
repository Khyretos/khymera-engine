# khy/Teams.h

Teams (19 Dec 2026, from Chaos Buddies; docs/api/lua/teams.yaml): a game's teams and the colours a player can pick for them, as data, not code. A game's data/teams.json says them:

- `struct TeamColour`: One colour a player can pick.
- `struct TeamDef`: One team: its id (the level's word for it, "red") and its default colours, as palette indices.
- `class Teams`: A game's palette and teams.
- `bool load(const nlohmann::json& j, std::string* why = nullptr)`: Reads {"palette": [...], "teams": [...]} as in the header's note. False and why when it is not that shape, a colour is not three numbers, or a team names a colour the palette lacks; the teams then stay as they were.
- `const std::vector<TeamColour>& palette() const`: / The colours a player can pick, in order.
- `const std::vector<TeamDef>& teams() const`: / The teams, in order, with their default colours.
- `int colourIndex(std::string_view name) const`: A colour's index by name, case not counted; -1 when there is none.
- `int teamIndex(std::string_view id) const`: A team's index by id; -1 when there is none.
- `glm::vec3 colour(int i) const`: Palette colour i (clamped into the palette).
- `const std::string& colourName(int i) const`: Palette colour i's name (clamped).
- `std::vector<Pick> resolve(const std::vector<std::optional<Pick>>& picks = {}) const`: Each team's colours now: picks[i] for team i where given (out of range indices clamped), else its default; then no two teams share a main colour (team 0's stands; a later one steps on to the next free colour).
- `static std::string hex(const glm::vec3& rgb, float scale = 1.0f)`: "#33b84c" for a colour, times `scale`, clamped.
