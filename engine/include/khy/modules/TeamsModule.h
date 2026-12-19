#pragma once

// A game's teams and team colours (khy/Teams.h) from its data/teams.json, for C++ and Lua (teams.*; 19 Dec 2026, moved
// out of Chaos Buddies). A lobby or the game hands it the players' picks (setPicker); everything that paints a team (the
// bodies, the bases, the HUD) asks it. A change to data/teams.json on disk is read again within a second.
//
//   auto& teams = app.addModule<khy::TeamsModule>();
//   // in a lobby: what player 1 and 2 picked, team by team
//   teams.setPicker([&] { return std::vector<std::optional<khy::Teams::Pick>>{ p1Pick, p2Pick }; });
//   glm::vec3 main = teams.mainOf("red");

#include "khy/Module.h"
#include "khy/Teams.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// The module: the teams as read, the picks on top, teams.* for Lua.
class TeamsModule : public Module {
public:
    // "Teams".
    const char* name() const override { return "Teams"; }
    // Data only: runs on the GL tier too.
    bool drawsOnGlTier() const override { return true; }
    // ScriptModule (optional): the game's folder and the teams.* Lua table.
    std::vector<ModuleDependency> dependencies() const override;
    // Reads data/teams.json (else the defaults) and binds teams.*.
    void init(Application& app) override;
    // Reads data/teams.json again when it changed on disk (checked once a second).
    void update(const UpdateContext& ctx) override;

    /// The palette and teams as read.
    const Teams& teams() const { return m_teams; }
    // Each team's colours now (palette indices): the shared ones (setShared) if set, else the picker's or Lua's picks
    // resolved (Teams::resolve), else the defaults.
    std::vector<Teams::Pick> current() const;
    // Team `id`'s main and trim colours now; false (both grey) when there is no such team.
    bool coloursOf(const std::string& id, glm::vec3& main, glm::vec3& trim) const;
    /// The same by the team's index.
    bool coloursOf(int team, glm::vec3& main, glm::vec3& trim) const;

    // Where the players' picks come from (a lobby): team i's pick, or nullopt for its default. Called whenever asked.
    void setPicker(std::function<std::vector<std::optional<Teams::Pick>>()> picker) { m_picker = std::move(picker); }
    // Online, a joiner: the host's colours, team by team, used as they are; nullopt goes back to this machine's own.
    void setShared(std::optional<std::vector<Teams::Pick>> shared) { m_shared = std::move(shared); }
    // A pick made from Lua (teams.pick): team i's main and trim, over the picker's.
    void pick(int team, const Teams::Pick& p);

private:
    void read(); // data/teams.json
    void bindLua(); // teams.*

    Application* m_app = nullptr;
    Teams m_teams;
    std::filesystem::path m_file;                 // data/teams.json (or .yml), "" when there is none
    std::filesystem::file_time_type m_fileTime{}; // when it was read
    float m_checkIn = 1.0f;                       // s to the next look at the file
    std::function<std::vector<std::optional<Teams::Pick>>()> m_picker;
    std::vector<std::optional<Teams::Pick>> m_luaPicks;
    std::optional<std::vector<Teams::Pick>> m_shared;
};

} // namespace khy
