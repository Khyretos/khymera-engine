#pragma once

#include "khy/SurfWave.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class ScriptVM;

// surf.* for Lua (G369): a game's surf spot (khy/SurfWave.h), loaded from <game>/surf/<name>.surf.json and computed
// from the session's shared clock (net.time), so every player sees the same breakers without them being sent.
// The editor's Surf spot view edits the same spot live (surfSpotsInUse()).
class ScriptSurf {
public:
    ScriptSurf();
    ~ScriptSurf();
    // Where a game's files are: written ones (the editor saves there) first, then the game's own.
    std::function<std::string()> writeFolder, readFolder;
    // The shared clock, seconds (NetModule::sharedTime); without it the time Lua passes or 0.
    std::function<double()> clock;
    void bind(ScriptVM& vm);

    // The spot in use (none: !loaded()).
    bool loaded() const { return m_loaded; }
    const SurfWaves& waves() const { return m_waves; }
    // Swaps the spot in use (the editor's live edits); `file` is where it came from (empty: made in Lua).
    void setSpot(const SurfSpot& spot, const std::string& file);
    const std::string& file() const { return m_file; }
    double now() const { return clock ? clock() : 0.0; }
    // <folder>/surf/<name>.surf.json for a bare name; a path ending in .json as it is.
    static std::string spotPath(const std::string& folder, const std::string& name);
    // Loads a spot by name or path: write folder first, then the game's.
    bool load(const std::string& name, std::string* why);

private:
    SurfWaves m_waves;
    bool m_loaded = false;
    std::string m_file;
};

// The ScriptSurf objects of the running games (one per ScriptModule), for the editor.
std::vector<ScriptSurf*>& surfSpotsInUse();

} // namespace khy
