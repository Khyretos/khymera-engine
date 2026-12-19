#pragma once

// Teams (19 Dec 2026, from Chaos Buddies; docs/api/lua/teams.yaml): a game's teams and the colours a player can pick for
// them, as data, not code. A game's data/teams.json says them:
//
//   { "palette": [ {"name": "Red", "rgb": [0.86, 0.13, 0.11]}, {"name": "Grey", "rgb": [0.22, 0.22, 0.24]}, ... ],
//     "teams":   [ {"id": "red", "main": "Red", "trim": "Grey"}, {"id": "blue", "main": "Blue", "trim": "Grey"}, ... ] }
//
// A team's main colour goes on its people's bodies and its base, the trim on the details (a body's joints, a sign's
// edge). Players pick from the palette in a lobby; resolve() keeps two teams from wearing the same main colour (the first
// team's pick stands, a later team moves on to the next free one). Without a file the defaults are Chaos Buddies' eight
// teams and eleven colours. Pure data and logic: TeamsModule holds a game's, and teams.* gives them to Lua.

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

// One colour a player can pick.
struct TeamColour {
    std::string name; // "Red": what the lobby and the feed say
    glm::vec3 rgb{ 0.5f }; // sRGB 0..1
};

// One team: its id (the level's word for it, "red") and its default colours, as palette indices.
struct TeamDef {
    std::string id;
    int main = 0, trim = 0;
};

// A game's palette and teams.
class Teams {
public:
    // A team's colours as palette indices: main, then trim.
    using Pick = std::array<int, 2>;

    // The defaults: Chaos Buddies' eight teams (red, blue, green, yellow, orange, purple, pink, teal, trimmed grey) and
    // eleven colours (those eight, white, grey, black).
    Teams();
    // Reads {"palette": [...], "teams": [...]} as in the header's note. False and why when it is not that shape, a
    // colour is not three numbers, or a team names a colour the palette lacks; the teams then stay as they were.
    bool load(const nlohmann::json& j, std::string* why = nullptr);

    /// The colours a player can pick, in order.
    const std::vector<TeamColour>& palette() const { return m_palette; }
    /// The teams, in order, with their default colours.
    const std::vector<TeamDef>& teams() const { return m_teams; }
    // A colour's index by name, case not counted; -1 when there is none.
    int colourIndex(std::string_view name) const;
    // A team's index by id; -1 when there is none.
    int teamIndex(std::string_view id) const;
    // Palette colour i (clamped into the palette).
    glm::vec3 colour(int i) const;
    // Palette colour i's name (clamped).
    const std::string& colourName(int i) const;

    // Each team's colours now: picks[i] for team i where given (out of range indices clamped), else its default; then
    // no two teams share a main colour (team 0's stands; a later one steps on to the next free colour).
    std::vector<Pick> resolve(const std::vector<std::optional<Pick>>& picks = {}) const;
    // "#33b84c" for a colour, times `scale`, clamped.
    static std::string hex(const glm::vec3& rgb, float scale = 1.0f);

private:
    std::vector<TeamColour> m_palette;
    std::vector<TeamDef> m_teams;
};

} // namespace khy
