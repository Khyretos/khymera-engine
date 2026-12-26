# khy/SurfWave.h

A surf spot's waves (G369): the open sea's Gerstner swell (khy/Ocean.h) plus breaking waves that come in sets, stand up over a reef or sandbar and peel along their crest. Everything is a pure function of the time, so every player computes the same wave from the shared clock (NetClient::serverNow, Lua net.time) and nothing about the waves is sent over the network. The parameters are a data file (<game>/surf/<name>.surf.json) the editor edits (View > Surf spot); the barrel and the lip are drawn by a separate layer (G370) from face(), because a height field cannot fold over itself.

- `struct SurfCrest`: One breaking wave's place in the schedule and its own size (from the spot's seed and its number).
- `struct SurfBreak`: The breaking part of a surf spot. Distances are along the waves' travel (towards the beach) from the spot's origin; "along the crest" is sideways, + to the right looking at the beach.
- `float peelSpeed() const`: The peel line's speed along the crest, m/s.
- `float cycle() const`: One set and its lull, s.
- `struct SurfSpot`: A surf spot: the swell and the break, the file the editor edits.
- `static SurfSpot standard()`: A gentle swell for a new spot, running with the break.
- `bool loadJson(const std::string& path, std::string* why = nullptr)`: 
- `bool saveJson(const std::string& path, std::string* why = nullptr) const`: 
- `std::string toJson() const`: 
- `bool fromJson(const std::string& text, std::string* why = nullptr)`: 
- `struct SurfFace`: What a point on the water is doing (for the surfer, the camera, the barrel layer, foam).
- `class SurfWaves`: A surf spot's waves as a pure function of the shared clock: heights, faces and crests at any time.
- `const SurfSpot& spot() const`: The spot in use.
- `void setSpot(const SurfSpot& spot)`: Swaps the spot (the editor's live edits).
- `void crests(double t, std::vector<SurfCrest>& out) const`: The breaking waves alive at time t (seen from the shared clock), seaward first.
- `SurfCrest crest(int64_t n, double t) const`: Wave number n of the schedule.
- `float height(const glm::vec2& xz, double t) const`: The water's height at (x, z) at time t: swell and breakers.
- `SurfFace face(const glm::vec2& xz, double t) const`: Everything about the water at (x, z) at time t (khy::SurfFace).
- `float breakerHeight(const glm::vec2& xz, double t) const`: The breakers alone, without the swell (what the barrel layer and tests look at).
- `float crestProfile(const SurfCrest& c, float along, float side, double t, float* stage = nullptr, float* toPeel = nullptr, float* lip = nullptr) const`: One breaker's height at a point given in its own frame: `along` the travel from the spot's origin, `side` along the crest (+ right looking at the beach); its stage, distance to the peel and lip there (khy/SurfBreakers.h builds the barrel from these).
- `glm::vec2 travel() const`: The waves' travel direction and the crest's direction (x, z), unit length.
- `glm::vec2 across() const`: The direction along the crests, sideways to travel().
