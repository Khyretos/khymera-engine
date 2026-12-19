#pragma once

#include "khy/SurfBreakers.h"
#include "khy/SurfRider.h"
#include "khy/SurfWave.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class Application;
class OceanRenderer;
class ScriptVM;
struct RenderContext;

// surf.* for Lua (G369): a game's surf spot (khy/SurfWave.h), loaded from <game>/surf/<name>.surf.json and computed
// from the session's shared clock (net.time), so every player sees the same breakers without them being sent.
// The editor's Surf spot view edits the same spot live (surfSpotsInUse()).
class ScriptSurf {
public:
    // Without an app (tests) nothing is drawn.
    explicit ScriptSurf(Application* app = nullptr);
    ~ScriptSurf();
    ScriptSurf(const ScriptSurf&) = delete;
    ScriptSurf& operator=(const ScriptSurf&) = delete;
    // Where a game's files are: written ones (the editor saves there) first, then the game's own.
    std::function<std::string()> writeFolder, readFolder;
    // The shared clock, seconds (NetModule::sharedTime); without it the time Lua passes or 0.
    std::function<double()> clock;
    // Adds the surf.* functions to a script.
    void bind(ScriptVM& vm);

    // The spot in use (none: !loaded()).
    bool loaded() const { return m_loaded; }
    // The surf spot's waves.
    const SurfWaves& waves() const { return m_waves; }
    // Swaps the spot in use (the editor's live edits); `file` is where it came from (empty: made in Lua).
    void setSpot(const SurfSpot& spot, const std::string& file);
    const std::string& file() const { return m_file; } // where the spot came from (empty: made in Lua)
    // The game time the waves are at, in seconds.
    double now() const { return clock ? clock() : 0.0; }
    // <folder>/surf/<name>.surf.json for a bare name; a path ending in .json as it is.
    static std::string spotPath(const std::string& folder, const std::string& name);
    // Loads a spot by name or path: write folder first, then the game's.
    bool load(const std::string& name, std::string* why);

    // Draws the breaking waves (G370, khy/SurfBreakers.h) round the camera with the water shader. `sea` is the drawn
    // sea's waves and `seaTime` its clock, so the breakers ride the same small waves (none: the spot's own swell).
    void render(const RenderContext& ctx, const OceanWaves* sea, float seaTime);
    // How finely the breakers are built (the game's quality setting; the look is the spot's).
    SurfBreakerSettings breakerSettings;
    // What the last frame built (crests, columns, vertices, triangles).
    const SurfBreakerStats& breakerStats() const { return m_stats; }
    // Surfers (G371): surf.rider makes one, surf.control steers it, update() steps them all on the shared clock.
    // The board they ride is the game's (surf.board loads <game>/surf/<name>.board.json; the editor edits it live).
    struct Rider {
        SurfRider sim;
        SurfControl control;
        std::vector<std::string> events; // since the script last read them
    };
    // Steps every surfer by dt seconds to the shared clock's now.
    void update(float dt);
    // The board every surfer rides, and the file it came from (empty: the default board).
    const SurfBoard& board() const { return m_board; }
    // Where the board came from (empty: the default).
    const std::string& boardFile() const { return m_boardFile; }
    // Swaps the board every surfer rides (the editor's live edits); `file` is where it came from.
    void setBoard(const SurfBoard& board, const std::string& file);
    // Loads a board by name or path: write folder first, then the game's.
    bool loadBoard(const std::string& name, std::string* why);
    // <folder>/surf/<name>.board.json for a bare name; a path ending in .json as it is.
    static std::string boardPath(const std::string& folder, const std::string& name);
    // The surfers in the water, by id.
    const std::map<int, Rider>& riders() const { return m_riders; }
    // The spray to emit for the frame that just ran (dt s up to the shared clock's now) round the camera.
    void spray(float dt, const glm::vec3& camera, std::vector<SurfSpray>& out) const;

private:
    Application* m_app = nullptr;
    SurfWaves m_waves;
    std::unique_ptr<OceanRenderer> m_breakers;
    std::vector<Vertex> m_vertices;
    std::vector<uint32_t> m_indices;
    SurfBreakerStats m_stats;
    SurfBoard m_board;
    std::string m_boardFile;
    std::map<int, Rider> m_riders;
    int m_nextRider = 1;
    bool m_loaded = false;
    std::string m_file;
};

// The ScriptSurf objects of the running games (one per ScriptModule), for the editor.
std::vector<ScriptSurf*>& surfSpotsInUse();

} // namespace khy
