#pragma once

// Dormancy (G430, Kees 2026-12-08: "a house stays one cheap static mesh until a player is close or hits it ... when players
// leave, the changed state goes back to sleep"): which buildings are awake (their pieces and joints live in the physics
// world) and which are dormant (one static mesh and a simple collider). Pure logic, no world: the game builds or removes the
// pieces when told, so a house far from everyone costs one draw and one body, whatever it is made of.
//
//   khy::Dormancy d;                                   // wake at 8 m, sleep again beyond 16 m, after 2 s at rest
//   const int house = d.add(centre, 12.0f);            // dormant
//   for (const auto& e : d.update(playersAt, dt)) { if (e.change == Dormancy::Change::Wake) buildPieces(e.id); else keep(e.id, e.changed); }
//   d.touch(house);                                    // a hit or a blast: wakes it now (next update) and marks it changed
//
// Every player counts (one near is enough to wake it, all must be far to sleep it), so it is per player in multiplayer. The
// wake distance is shorter than the sleep distance (hysteresis), so a player at the edge does not make it flicker.

#include <glm/glm.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace khy {

// Which buildings are awake and which dormant, from where the players are (see above).
class Dormancy {
public:
    // The distances (m, from a building's edge: its centre's distance less its radius) and the rest time.
    struct Config {
        float wakeDistance = 8.0f;   // a viewer this close (or closer) wakes a dormant building
        float sleepDistance = 16.0f; // every viewer must be at least this far to put an awake one back to sleep
        float settleSeconds = 2.0f;  // ... for this long, with its pieces at rest
        // Buildings put to sleep in one update at most (0 = no limit): each sleep may bake its static mesh, and town 1's first
        // eight in one frame took 7 s on the phone (G430, 521b9f99a); the rest wait, still ready, for the next updates.
        int sleepsPerStep = 1;
    };
    // Whether a building's pieces exist (Awake) or it is the one static mesh (Dormant).
    enum class State : unsigned char { Dormant, Awake };
    // What update() tells: the building must be woken (made into pieces) or put to sleep (back to its static mesh).
    enum class Change : unsigned char { Wake, Sleep };
    struct Event {
        int id = -1;
        Change change = Change::Wake;
        bool changed = false; // Sleep: something was hit or moved since it woke, so the static mesh must be baked again
    };

    Dormancy() : Dormancy(Config{}) {}
    // With these settings.
    explicit Dormancy(Config config);
    // A building at `centre` with a `radius` that has to be kept clear of near viewers; returns its id. Dormant unless `awake`.
    int add(const glm::vec3& centre, float radius, bool awake = false);
    // Forgets a building.
    void remove(int id);
    // A blow or a blast on it: it wakes at the next update, whoever is near, and counts as changed.
    void touch(int id);
    // Its pieces moved or broke by themselves (a fire, a collapse): it will need a new static mesh when it sleeps.
    void markChanged(int id);
    // Whether all its pieces are at rest (default true); it does not go to sleep while they are not.
    void setAtRest(int id, bool atRest);
    // One step of `dt` seconds with the viewers' positions (every player); returns the buildings to wake or sleep.
    std::vector<Event> update(std::span<const glm::vec3> viewers, float dt);

    // A building's state.
    State state(int id) const;
    // How many buildings are awake now.
    size_t awakeCount() const;
    // How many buildings are dormant now.
    size_t dormantCount() const;
    // Whether a point is within `reach` of the building's edge (a blast's reach).
    bool near(int id, const glm::vec3& point, float reach) const;
    // The settings.
    const Config& config() const { return m_config; }
    // Changes the settings (the sleep distance is kept above the wake distance).
    void setConfig(Config config);

private:
    // One building: where and how big, awake or not, and how long everyone has been far.
    struct Entry {
        glm::vec3 centre{ 0.0f };
        float radius = 0.0f;
        State state = State::Dormant;
        bool alive = false, touched = false, changed = false, atRest = true;
        float farFor = 0.0f; // s all viewers have been beyond the sleep distance
    };
    Config m_config;
    std::vector<Entry> m_entries;
};

} // namespace khy
