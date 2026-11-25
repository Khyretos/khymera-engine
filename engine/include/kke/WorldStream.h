#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace kke {

// World and level streaming (ENG-F64, ENG-F78, docs/SCENES.md "Streaming"):
// Unreal's World Partition and level streaming, Unity's additive scenes, as
// one small system. A big world is cut into cells; the cells near the
// player load, the ones far away unload, and the game never stops to load
// a level.
//
// The streamer decides; the game (a StreamBackend) does the work, so it can
// load a scene, spawn objects from a file, build terrain, anything, in the
// background or at once. Decisions:
//   - a cell loads when a focus (the player, the camera, a second player) comes
//     within its load radius, and unloads only when every focus is beyond
//     its unload radius (the gap is the hysteresis: standing on a border does
//     not load and unload every frame)
//   - nearest first, at most a few loads in flight and started per frame, so
//     a fast flight does not stall the game; a load that fails is retried
//     after a delay, a few times; one that takes too long is given up on
//   - cells inside `requiredRadius` are the ones a loading screen waits for
//     (progress(), ready())
//   - persistent cells (the always-there part of the world) load first and
//     never unload; a cell can be pinned (kept) or forced (loaded whatever
//     the distance)
//
// OriginShifter is the other half of a big world: floats lose precision far
// from zero (at 10 km a float step is 1 mm; at 100 km it is 8 mm and
// physics jitters), so the world is moved back instead of the player moving
// out. Unit-tested in tests/test_world_stream.cpp.

// One cell of the world: its name and the ground it covers.
struct StreamCell {
    std::string name;               // unique
    glm::vec2 min{ 0.0f }, max{ 0.0f }; // the ground it covers (x, z), metres
    float loadRadius = -1.0f;       // this cell's own radii (-1: the streamer's)
    float unloadRadius = -1.0f;
    float bias = 0.0f;              // metres taken off its distance when choosing what loads first (a cell that matters more)
    bool persistent = false;
    std::string layer;              // the data layer it belongs to ("" none): a layer switched off keeps its cells unloaded
    std::string data;               // whatever the game ties to it: a scene's name
};

// Where a cell is: unloaded, loading, loaded or failed.
enum class CellState : uint8_t { Unloaded, Loading, Loaded, Failed };
// The state's name.
const char* cellStateName(CellState s);

// How a cell load is going: pending, ready or failed.
enum class CellLoad : uint8_t { Pending, Ready, Failed };

// What loads a cell for the streamer; write one to load cells your own way.
class StreamBackend {
public:
    virtual ~StreamBackend() = default;
    // Starts loading the cell (in the background or at once). False (with a reason) when it cannot start.
    [[nodiscard]] virtual bool begin(const StreamCell& cell, std::string* error) = 0;
    // Ready when it is loaded and can be added to the world; Failed (with a reason) if it will never be.
    virtual CellLoad poll(const StreamCell& cell, std::string* error) = 0;
    // The cell is ready: put it in the world (on the main thread).
    virtual void activate(const StreamCell& cell) { (void)cell; }
    // Take it out of the world and free it (also what cancels a load that is no longer wanted).
    virtual void unload(const StreamCell& cell) = 0;
};

// When to load and unload: distances, how many at once, and time-outs.
struct StreamConfig {
    float loadRadius = 100.0f;      // metres from a focus to the cell's edge
    float unloadRadius = 130.0f;    // beyond this from every focus the cell goes (at least loadRadius)
    float requiredRadius = 40.0f;   // cells this close must be loaded before ready()
    int maxLoading = 2;             // loads in flight at once
    int maxStartsPerUpdate = 1;     // loads begun in one update
    int maxUnloadsPerUpdate = 4;
    float loadTimeout = 30.0f;      // seconds before a load that is still pending is given up
    float retryDelay = 5.0f;        // seconds before a failed cell is tried again
    int maxRetries = 3;
    int maxLoaded = 0;              // the most cells loaded or loading at once (0: no limit); a forced or persistent cell still loads, the others wait (and ready() does not wait for them)
    // Cells in front of a focus that has a facing (setFocus with `forward`: the camera) load sooner: up to this
    // many metres (at most half) are taken off the distance of a cell straight ahead, none off one beside or behind. 0: off.
    float lookAhead = 0.0f;
};

// Something that happened to a cell: loaded, unloaded, failed or retrying.
struct StreamEvent {
    // What happened.
    enum class Kind : uint8_t { Loaded, Unloaded, Failed, Retrying } kind = Kind::Loaded;
    std::string name;
    std::string reason; // Failed: why
};

// Counts of loads, unloads, failures, retries and time-outs.
struct StreamStats {
    uint64_t loads = 0, unloads = 0, failures = 0, retries = 0, timeouts = 0, cancelled = 0;
    int loadedNow = 0, loadingNow = 0;
    int heldBack = 0;                    // cells that want to load but wait for the maxLoaded budget
    double lastLoadSeconds = 0.0, slowestLoadSeconds = 0.0; // how long a cell took from begin() to loaded (seconds of streamer time)
};

// Loads and unloads the cells around the focus points as they move.
class WorldStreamer {
public:
    explicit WorldStreamer(StreamBackend* backend = nullptr, const StreamConfig& config = {});
    // Sets what loads the cells.
    void setBackend(StreamBackend* b) { m_backend = b; }
    // The settings, to change.
    StreamConfig& config() { return m_config; }
    // The settings.
    const StreamConfig& config() const { return m_config; }

    static constexpr size_t kMaxCells = 100000, kMaxFocus = 16;

    // ---- the world
    // False (with a reason) for a name used already or a cell without an area.
    bool addCell(const StreamCell& cell, std::string* error = nullptr);
    // A grid of square cells named "<prefix>_<x>_<z>" (x and z are cell indices, both ends included); data is the same name.
    size_t addGrid(const std::string& prefix, float cellSize, int x0, int z0, int x1, int z1, std::string* error = nullptr);
    // Every cell, in the order they were added (for tools that draw the world).
    std::vector<const StreamCell*> cells() const;
    // Puts a cell in a data layer ("" takes it out). False for an unknown cell.
    bool setCellLayer(const std::string& name, const std::string& layer);
    // Switches a data layer on or off: a layer that is off keeps all its cells unloaded (whatever the distance, pin or force) until it is on again.
    void setLayerEnabled(const std::string& layer, bool on);
    // Whether a data layer is on (layers are on unless switched off).
    bool layerEnabled(const std::string& layer) const { return m_disabledLayers.count(layer) == 0; }
    // The data layers cells are in, and the ones switched off, by name.
    std::vector<std::string> layers() const;
    // Whether a cell is pinned.
    bool pinned(const std::string& name) const;
    // Whether a cell is forced.
    bool forced(const std::string& name) const;
    // Whether the cell wants to load but waits for the maxLoaded budget.
    bool heldBack(const std::string& name) const;
    // Seconds its last load took (begin() to loaded); 0 when it has not loaded yet.
    double loadSeconds(const std::string& name) const;
    // Whether a cell with this name has been added.
    bool hasCell(const std::string& name) const { return m_index.count(name) != 0; }
    // The cell with this name; nullptr when there is none.
    const StreamCell* cell(const std::string& name) const;
    // How many cells have been added.
    size_t cellCount() const { return m_cells.size(); }
    // Unloads everything and forgets the cells.
    void clear();

    // ---- who is looking
    // Up to 16 foci by id (a player, the camera). Moving one is just setting it again.
    // `forward` (optional, only its ground direction counts): where the focus looks; see StreamConfig::lookAhead.
    bool setFocus(const std::string& id, const glm::vec3& position, const glm::vec3& forward = glm::vec3(0.0f));
    // Forgets a focus; false when no focus has that id.
    bool removeFocus(const std::string& id);
    // How many foci there are.
    size_t focusCount() const { return m_focus.size(); }
    // The foci by id with where each is.
    std::vector<std::pair<std::string, glm::vec3>> foci() const { return { m_focus.begin(), m_focus.end() }; }

    // ---- control
    // A pinned cell is kept loaded once it is (never unloaded for distance); a forced cell is loaded whatever the distance.
    bool pin(const std::string& name, bool on);
    // false for pin() and force() when no cell has that name.
    bool force(const std::string& name, bool on);
    // Advances the clock by dt seconds, settles loads that finished or failed, then starts and unloads cells by distance. Does nothing without a backend.
    void update(float dt);

    // ---- what is going on
    CellState state(const std::string& name) const;
    // The names of the cells that are loaded now.
    std::vector<std::string> loaded() const;
    // The names of the cells whose load is under way.
    std::vector<std::string> loading() const;
    // 0..1: of the cells that must be loaded (inside requiredRadius of a focus, persistent, forced), how many are.
    float progress() const;
    // Every cell that must be loaded is (a persistent or forced cell that has failed for good does not count).
    [[nodiscard]] bool ready() const;
    // The distance from the nearest focus to the cell's edge (huge with no focus).
    float distance(const std::string& name) const;
    // The loaded/unloaded/failed events since the last call, oldest first; the list is emptied. At most 100000 are kept.
    std::vector<StreamEvent> takeEvents();
    // Counts of loads, unloads, cancels and failures so far.
    const StreamStats& stats() const { return m_stats; }

private:
    // One added cell with its state, timers and pin/force/budget flags.
    struct Entry {
        StreamCell cell;
        CellState state = CellState::Unloaded;
        double startedAt = 0.0, retryAt = 0.0;
        int failures = 0;
        bool pinned = false, forced = false, held = false;
        double loadedIn = 0.0;
        std::string failure;
    };
    // Ground (x/z) distance from the nearest focus to the cell's rectangle; 0 inside it, huge with no focus.
    float distanceTo(const Entry& e) const;
    float loadOrder(const Entry& e) const; // distance less the look-ahead bonus: what decides which cell loads first
    // The cell's own load radius, or the config's when the cell's is negative.
    float loadRadiusOf(const Entry& e) const;
    // The cell's own unload radius (or the config's), never less than its load radius.
    float unloadRadiusOf(const Entry& e) const;
    bool wanted(const Entry& e) const;     // should be loaded now
    bool keep(const Entry& e) const;       // may stay loaded
    // Must be loaded before ready(): on an enabled layer, not held back, and persistent, forced or within requiredRadius.
    bool required(const Entry& e) const;
    // Tells the backend to unload the cell and marks it unloaded; a cancelled load counts as a cancel, not an unload event.
    void unloadEntry(Entry& e, bool cancelled);
    // Marks the cell failed, counts it and schedules a retry after retryDelay seconds.
    void fail(Entry& e, const std::string& reason);
    void push(StreamEvent::Kind kind, const std::string& name, const std::string& reason = {});

    StreamBackend* m_backend;
    StreamConfig m_config;
    std::vector<Entry> m_cells;
    std::map<std::string, size_t> m_index;
    std::map<std::string, glm::vec3> m_focus;
    std::map<std::string, glm::vec2> m_facing; // ground direction (unit), for foci that look somewhere
    std::set<std::string> m_disabledLayers;
    std::vector<StreamEvent> m_events;
    StreamStats m_stats;
    double m_time = 0.0;
};

// A floating origin: the world is shifted instead of the player travelling
// far from zero. update() takes the focus in the world's own (large)
// coordinates and says how far to shift everything this frame (zero most
// frames); the shifts are whole multiples of `step`, so nothing is rounded.
class OriginShifter {
public:
    // Non-positive threshold or step falls back to the defaults (2000 and 1000).
    explicit OriginShifter(double threshold = 2000.0, double step = 1000.0) : m_threshold(threshold > 0.0 ? threshold : 2000.0), m_step(step > 0.0 ? step : 1000.0) {}
    // The shift to apply to every object's local position (subtract it); zero when the focus is still near.
    glm::dvec3 update(const glm::dvec3& focusWorld);
    // Where the local origin is in the world.
    const glm::dvec3& origin() const { return m_origin; }
    // A local position as a world position (origin + local).
    glm::dvec3 toWorld(const glm::vec3& local) const { return m_origin + glm::dvec3(local); }
    // A world position as a local position (world - origin).
    glm::vec3 toLocal(const glm::dvec3& world) const { return glm::vec3(world - m_origin); }
    // How many times the origin has moved.
    int shifts() const { return m_shifts; }

private:
    double m_threshold, m_step;
    glm::dvec3 m_origin{ 0.0 };
    int m_shifts = 0;
};

} // namespace kke
