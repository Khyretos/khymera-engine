# khy/SurfRider.h

A surfboard's feel (G371): the file the editor's Surf spot view edits (<game>/surf/<name>.board.json, kind "khymera.surfboard"). Every number a surfer's ride depends on is here, none in the code that steps it.

- `struct SurfBoard`: A surfboard's feel (G371): the file the editor's Surf spot view edits (<game>/surf/<name>.board.json, kind "khymera.surfboard"). Every number a surfer's ride depends on is here, none in the code that steps it.
- `bool loadJson(const std::string& path, std::string* why = nullptr)`: Reads a board file; false (and why) when it can't be read or isn't a board.
- `bool saveJson(const std::string& path, std::string* why = nullptr) const`: Writes the board file.
- `std::string toJson() const`: The board as the file's JSON text.
- `bool fromJson(const std::string& text, std::string* why = nullptr)`: Reads the board from JSON text; numbers out of range are clamped.
- `struct SurfControl`: What the player (or a bot) asks of the surfer this step.
- `class SurfRider`: One surfer and their board on a surf spot's waves (G371): lying and paddling, catching a wave, popping up, riding and carving the face, and wiping out (the lip landing on them, over the falls) with the board on a leash. Steps on the shared clock's waves (khy::SurfWaves), so every machine agrees what wave is where; the surfer's own state is the player's to send (G372).
- `enum class State : uint8_t`: What the surfer is doing: paddling, popping up, riding or wiping out.
- `static const char* stateName(State s)`: The state's name, for logs.
- `void setBoard(const SurfBoard& board)`: Swaps the board's feel (the editor's live edits); the surfer stays where they are.
- `const SurfBoard& board() const`: The board's feel.
- `void place(const glm::vec2& xz, float heading, const SurfWaves& waves, double t)`: Puts the surfer lying on the board at (x, z), heading in radians (from +x towards +z).
- `void step(const SurfWaves& waves, double t, float dt, const SurfControl& control)`: Moves on by dt seconds to time t (the shared clock).
- `State state() const`: Lying, popping up, riding or wiped out.
- `glm::vec3 boardPosition() const`: The board's middle on the water (world).
- `glm::vec3 boardVelocity() const`: m/s (y: how fast the water lifts or drops it).
- `float heading() const`: Radians, from +x towards +z.
- `glm::vec2 headingDir() const`: The heading as a unit (x, z) direction.
- `glm::vec3 boardUp() const`: the water's normal under the board
- `glm::vec3 riderPosition() const`: on the board, except in a wipeout
- `float speed() const`: m/s over the water's surface
- `bool caught() const`: the wave has the board (pop up now)
- `int64_t wave() const`: the wave under the board (-1: none)
- `float rideTime() const`: s standing on this wave so far
- `float stateTime() const`: s in this state
- `float underWater() const`: s left held under in a wipeout (0: surfaced)
- `std::vector<std::string> takeEvents()`: What happened since the last call: "caught", "popup", "ride", "wipeout", "surfaced", "recovered", "kickout".
