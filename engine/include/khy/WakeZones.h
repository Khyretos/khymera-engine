#pragma once
// Wake-up zones (row 29c, step 1; research/femfx-worlds.md H1 + H2 and section 7): things that bend (a steel beam, a
// car door, a brick wall) stand still and cost nothing until something hits them; a hit wakes the one it struck into a
// live soft body (FEMFX, or khy::VehicleCage's springs), which bends, breaks and settles, then bakes its new shape
// back and frees its tetrahedra. This class is the bookkeeping only, the same for any solver: which thing a hit is
// in, whether it may wake (a budget of awake tetrahedra, so the frame time stays flat and the quality bends instead),
// which awake ones must bake early to make room, and when an awake one has settled. The caller makes and frees the
// soft bodies; WakeZones says when.
//
//   khy::WakeZones zones;                                        // 20 000 awake tets at most
//   const uint32_t beam = zones.add(lo, hi, 1800, 300);         // its box, its tets, a coarser cage's tets
//   khy::WakeZones::Decision d = zones.hit(point, camera);       // a bullet, a ball, a blast
//   for (uint32_t id : d.bakeNow) bakeAndFree(id);               // made room: these bake now
//   if (d.woke) wakeAsSoftBody(d.sleeper, d.coarse);             // else: d.refused, the rigid breakables take it
//   every step: zones.moving(id, fastestCornerSpeed) for each awake one;
//   for (const khy::WakeZones::Settled& s : zones.update(dt)) s.bake ? bakeAndFree(s.sleeper) : sleep(s.sleeper);
//
// Waking order when the budget is full: the hit thing's priority is its importance times how big it looks (its box's
// size over its distance from the eye). Awake ones of lower priority bake early, the lowest first (the oldest of
// equals), but only when that frees enough; else it wakes on its coarser cage if that fits; else it is refused and the
// caller falls back to what it had (rigid breakables, khy::Dents).
#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// How many may be awake, and when an awake one has settled.
struct WakeZoneOptions {
    size_t tetBudget = 20000;     // awake tetrahedra at once (about one car and two walls on a desktop CPU; bench P1 sets it)
    float settleSpeed = 0.05f;    // m/s: the fastest corner slower than this...
    float settleSeconds = 0.5f;   // ...this long, and it has settled
    float maxAwakeSeconds = 5.0f; // settled at the latest this long after its last wake (a thing that never stops shaking)
    bool bake = true;             // settled ones bake back and free their tets (H2); false: they only sleep, keeping them
    float margin = 0.05f;         // m: a hit this far outside a thing's box still counts as in it
};

// Which things a hit wakes and which settle again, kept under the awake-tetrahedra budget.
class WakeZones {
public:
    // What each thing is doing.
    enum class State : uint8_t {
        Static,  // as placed (or baked back): no tets awake
        Awake,   // a live soft body
        Resting, // settled but not baked (WakeZoneOptions::bake off): its tets still count
    };
    // What a hit or a wake decided.
    struct Decision {
        uint32_t sleeper = 0;          // the thing hit (0: the hit was in none)
        bool woke = false;             // it is awake now (newly, or it already was: see again)
        bool again = false;            // it was already awake or resting: its settle clock starts over
        bool coarse = false;           // woke on its coarser cage (the full one didn't fit)
        bool refused = false;          // over the budget even after baking what may bake: the caller's fallback takes the hit
        std::vector<uint32_t> bakeNow; // awake ones that must bake (and free their tets) now, to make room
    };
    // An awake one that has settled (update): bake it back (bake) or only let it sleep.
    struct Settled {
        uint32_t sleeper = 0;
        bool bake = true;
    };
    // Counts since the start (for a panel and the proof runs).
    struct Stats {
        size_t wakes = 0, coarseWakes = 0, refused = 0, forcedBakes = 0, settledBakes = 0, settledRests = 0;
    };

    // With these options (they can change later: options()).
    explicit WakeZones(const WakeZoneOptions& options = {});

    // A thing that can wake: its box in the world (lo, hi), its tets when awake, the tets of a coarser cage (0: none)
    // and how much it matters (1 = as much as anything; a quest prop 3, a background fence 0.3). Returns its id (never 0).
    uint32_t add(const glm::vec3& lo, const glm::vec3& hi, size_t tets, size_t coarseTets = 0, float importance = 1.0f);
    // Forgets a thing (taken away, or broken into rigid rubble for good). Its tets no longer count.
    void remove(uint32_t sleeper);
    // Moves a thing's box (a door that swung, a car that drove on): hits are found in the new box.
    void setBox(uint32_t sleeper, const glm::vec3& lo, const glm::vec3& hi);

    // A hit at `point` seen from `eye`: wakes the thing whose box holds it (the smallest, when boxes overlap).
    Decision hit(const glm::vec3& point, const glm::vec3& eye);
    // Wakes this thing (a hit already known to be in it, a vehicle driving onto it, a script).
    Decision wake(uint32_t sleeper, const glm::vec3& eye);

    // How fast the fastest corner of an awake thing moves now (m/s): tell it every step for each awake one.
    void moving(uint32_t sleeper, float fastestSpeed);
    // Runs the clocks `dt` seconds; returns the awake ones that settled now (they are Static, or Resting, already).
    std::vector<Settled> update(float dt);
    // The caller baked this one early or by itself (a level reload): Static, its tets free.
    void baked(uint32_t sleeper);

    // Its state (Static for an unknown id).
    State state(uint32_t sleeper) const;
    // Whether it woke on its coarser cage (while awake or resting).
    bool coarse(uint32_t sleeper) const;
    // Tets awake or resting now, against WakeZoneOptions::tetBudget.
    size_t awakeTets() const { return m_awakeTets; }
    // How many things are awake (not resting) now.
    size_t awakeCount() const;
    // How many things it knows.
    size_t size() const { return m_things.size(); }
    // The counts since the start.
    const Stats& stats() const { return m_stats; }
    // The options, to read or change (a smaller budget takes effect at the next wake).
    WakeZoneOptions& options() { return m_options; }
    // The options, to read.
    const WakeZoneOptions& options() const { return m_options; }

private:
    // One thing it tracks: its box, its tetrahedra and how long it has been still.
    struct Thing {
        uint32_t id = 0;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
        size_t tets = 0, coarseTets = 0;
        float importance = 1.0f;
        State state = State::Static;
        bool coarse = false;
        size_t holding = 0;        // tets it holds now (awake or resting)
        float priority = 0.0f;    // at its last wake
        uint64_t wokeAt = 0;      // wake counter at its last wake (older = smaller)
        float age = 0.0f;         // s since its last wake
        float still = 0.0f;       // s its fastest corner has been under settleSpeed
        float fastest = 1e9f;     // m/s, last told (huge until told: it cannot settle unseen)
    };
// The thing with this id (nullptr: not tracked).
    Thing* find(uint32_t id);
    const Thing* find(uint32_t id) const; // the same, read-only
// Puts a settled thing to sleep (or bakes it back) and frees its tetrahedra.
    void release(Thing& t);
    WakeZoneOptions m_options;
    std::vector<Thing> m_things;
    uint32_t m_nextId = 1;
    uint64_t m_wakeCounter = 0;
    size_t m_awakeTets = 0;
    Stats m_stats;
};

} // namespace khy
