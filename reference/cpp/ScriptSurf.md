# khy/ScriptSurf.h

surf.* for Lua (G369): a game's surf spot (khy/SurfWave.h), loaded from <game>/surf/<name>.surf.json and computed from the session's shared clock (net.time), so every player sees the same breakers without them being sent. The editor's Surf spot view edits the same spot live (surfSpotsInUse()).

- `class ScriptSurf`: surf.* for Lua (G369): a game's surf spot (khy/SurfWave.h), loaded from <game>/surf/<name>.surf.json and computed from the session's shared clock (net.time), so every player sees the same breakers without them being sent. The editor's Surf spot view edits the same spot live (surfSpotsInUse()).
- `std::function<std::string()> writeFolder, readFolder`: Where a game's files are: written ones (the editor saves there) first, then the game's own.
- `std::function<double()> clock`: The shared clock, seconds (NetModule::sharedTime); without it the time Lua passes or 0.
- `void bind(ScriptVM& vm)`: Adds the surf.* functions to a script.
- `bool loaded() const`: The spot in use (none: !loaded()).
- `const SurfWaves& waves() const`: The surf spot's waves.
- `void setSpot(const SurfSpot& spot, const std::string& file)`: Swaps the spot in use (the editor's live edits); `file` is where it came from (empty: made in Lua).
- `const std::string& file() const`: where the spot came from (empty: made in Lua)
- `double now() const`: The game time the waves are at, in seconds.
- `static std::string spotPath(const std::string& folder, const std::string& name)`: <folder>/surf/<name>.surf.json for a bare name; a path ending in .json as it is.
- `bool load(const std::string& name, std::string* why)`: Loads a spot by name or path: write folder first, then the game's.
- `void render(const RenderContext& ctx, const OceanWaves* sea, float seaTime)`: Draws the breaking waves (G370, khy/SurfBreakers.h) round the camera with the water shader. `sea` is the drawn sea's waves and `seaTime` its clock, so the breakers ride the same small waves (none: the spot's own swell).
- `const SurfBreakerStats& breakerStats() const`: What the last frame built (crests, columns, vertices, triangles).
- `struct Rider`: Surfers (G371): surf.rider makes one, surf.control steers it, update() steps them all on the shared clock. The board they ride is the game's (surf.board loads <game>/surf/<name>.board.json; the editor edits it live).
- `void update(float dt)`: Steps every surfer by dt seconds to the shared clock's now.
- `const SurfBoard& board() const`: The board every surfer rides, and the file it came from (empty: the default board).
- `const std::string& boardFile() const`: Where the board came from (empty: the default).
- `void setBoard(const SurfBoard& board, const std::string& file)`: Swaps the board every surfer rides (the editor's live edits); `file` is where it came from.
- `bool loadBoard(const std::string& name, std::string* why)`: Loads a board by name or path: write folder first, then the game's.
- `static std::string boardPath(const std::string& folder, const std::string& name)`: <folder>/surf/<name>.board.json for a bare name; a path ending in .json as it is.
- `const std::map<int, Rider>& riders() const`: The surfers in the water, by id.
- `void spray(float dt, const glm::vec3& camera, std::vector<SurfSpray>& out) const`: The spray to emit for the frame that just ran (dt s up to the shared clock's now) round the camera.
- `std::vector<ScriptSurf*>& surfSpotsInUse()`: The ScriptSurf objects of the running games (one per ScriptModule), for the editor.
