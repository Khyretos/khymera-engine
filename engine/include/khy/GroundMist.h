#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace khy {

// Ground mist that moves out of the way (docs/RENDERING_PRINCIPLES.md
// "Ground mist"): a low layer of fog that parts round whoever walks or
// swings through it, curls behind them and slowly flows back.
//
// The idea (Hector VFX's breakdown of the Kokiri Forest fog in the Ocarina
// of Time remake, 2026): don't simulate a 3D volume. Mist hugs the ground,
// so one flat 2D map seen from above is enough: each cell holds how much
// mist stands there (0 = none, 1 = full). The picture gets its third
// dimension back when it is drawn: a cell with more mist is both thicker
// and taller. A 128 x 128 map is 16 thousand cells; the same area as a 3D
// grid 32 cells high would be half a million.
//
// What moves it (round 2, task 96b; Kees wanted it to react, not to be a
// clear circle round the player): the mist is a thin layer that can be
// shoved, so it behaves like shallow water rather than like smoke in a box.
//  - A push or a gust moves the air; the air carries the mist. Where air
//    spreads out the layer thins, where it meets it piles up into a bank,
//    and a bank slumps back under its own weight ("shallow water": the
//    layer's extra height is its pressure). So a swing leaves a cleared
//    fan with a rolling bank at its edge that flows back in.
//  - Stirred air keeps curling a while (vorticity confinement, Fedkiw,
//    Stam and Jensen 2001), so wakes swirl instead of smoothing out.
//  - The weather's wind carries all of it, and the resting pattern rolls
//    and wobbles as it goes (a slow domain warp), so it moves on its own.
//  - The idea of reacting smoke that is pushed away by an event and then
//    flows back is the one Valve showed for Counter-Strike 2's smoke
//    grenades (bullets and explosions open it, it refills; Valve 2023).
//    This code is our own: a 2D layer, not their voxel smoke.
// Only the change from the resting pattern is simulated (cells()), and
// only where something happened: the resting pattern itself is a formula
// the GPU works out once per drawn cell each frame (ground_mist_bake.comp),
// so wind and the rolling cost the CPU nothing. Fixed 1/60 s steps: the
// same pushes always give the same mist, on any machine.
//
// Drawing: per pixel, along each view ray, exactly (lighting_ubo.glsl).
// It used to live in the volumetric fog grid, whose depth slices cut the
// thin layer into rings round the camera when seen from above.
struct GroundMistSettings {
    uint32_t size = 128;      // cells along each side of the square map
    float extent = 64.0f;     // metres along each side: the mist follows the focus inside this square
    float baseHeight = 0.0f;  // world y of the ground, where no ground function is given
    float thickness = 1.4f;   // metres of mist above the ground where the map is 1
    float density = 0.55f;    // extinction per metre where the map is 1 (0.55: a person 4 m away is half hidden)
    float coverage = 0.75f;   // 0 = thin wisps only, 1 = a full blanket (the resting pattern's fill)
    float patchSize = 9.0f;   // metres across one patch of the resting pattern
    float drift = 0.35f;      // metres per second the mist creeps along +x even without wind
    float refill = 0.12f;     // per second: how fast the mist grows back (0.12: a path is half closed after 6 s)
    float drag = 1.1f;        // per second: how fast stirred air comes to rest
    float pushStrength = 1.0f; // scales every push (0 = the mist ignores everything)
    // How it answers the world (round 2). Each is a scale: 0 = off, 1 = the engine's feel.
    float wake = 1.0f;         // movers: a run throws the mist aside and leaves a swirling wake, a slow walk barely stirs it
    float gustStrength = 1.0f; // scales every gust() (swings, throws, landings, blasts)
    float windResponse = 0.5f; // share of the wind's speed the mist drifts at (low mist moves slower than the air above)
    float turbulence = 1.0f;   // how much the resting mist rolls and wobbles as it drifts
    float swirl = 1.0f;        // how long stirred mist keeps curling before it smooths out
    float slump = 1.0f;        // how fast a bank of shoved mist rolls back into the gap
    // How heavy it moves (task 96d; Kees: the 96b mist "feels more like water"). 0 = round 2's feel,
    // quick and sloshing like a liquid; 1 = mist pushed by the wind: it takes a moment to get going
    // (a gust's air reaches it over a fifth of a second instead of at once), moves slower, spreads
    // softer, creeps back instead of rolling back in a wave, and curls lazily; 2 = heavier still.
    float heaviness = 1.0f;
    // How it is drawn (task 96c: the GPU cost). Each frame one small GPU step works the drawn mist
    // (the resting pattern plus the change) out once per drawn cell, so each pixel's steps read four
    // numbers instead of working the pattern out again (lighting_ubo.glsl groundMistAlong).
    uint32_t drawDetail = 2;   // drawn cells per map cell along each side (1..4; 2 = 25 cm cells on the default map)
    int drawSteps = 8;         // steps along each view ray through the mist (1..16): fewer = cheaper, coarser
    // How the lamps light it (G178, Kees 14 Dec: the dungeon's mist made the torches' light "reach farther"). lampsAlong:
    // each step takes the lamps' light where it is, so a lamp glows in a tight halo and far mist stays dark; false = the
    // lamps read once at the middle of the stretch (the look before). lampGlow scales the lamps' light in the mist.
    // Off by default: outdoor mist keeps its sky colour and sun (a dark place turns it on, as the dungeon does).
    bool lampsAlong = false;
    float lampGlow = 1.0f;
    // With lampsAlong the mist has no light of its own (no fog colour, no sun: it only hides, toward black) and a lamp
    // lights only the mist within lampReach metres of it (178 r2, PC 5d4b9a34d: brighter than no mist across the room).
    float lampReach = 1.5f;
};

// Low mist that moves out of the way of things.
class GroundMist {
public:
    static constexpr float kMostMist = 2.5f; // a bank can stand this many times the full layer, no more

    explicit GroundMist(const GroundMistSettings& settings = {});

    // The settings.
    const GroundMistSettings& settings() const { return m_settings; }
    // New numbers. A new `size` starts the map again from the resting pattern.
    void configure(const GroundMistSettings& settings);

    // The ground under the mist (world x, z -> y), for hills. Read for each
    // cell as it comes into the map; without one the ground is baseHeight.
    void setGround(std::function<float(float x, float z)> ground);

    // Keeps the map centred on `focus` (the camera or the player): it moves
    // in whole cells, so mist never swims as the focus moves.
    void follow(const glm::vec3& focus);

    // Something moves through the mist this frame: a ball of `radius`
    // metres at `position`, moving at `velocity` (m/s). It shoves the mist
    // outwards and along with it. Above the mist's top it does nothing.
    // Call it every frame for as long as the thing is there.
    void push(const glm::vec3& position, float radius, const glm::vec3& velocity = glm::vec3(0.0f));

    // A burst of air: from `origin` along `direction` (zero = all ways out, a blast), `strength`
    // metres per second where it starts, reaching `radius` metres, fanning out by `spread` (0 = a
    // narrow jet, 1 = a half circle). Once: an axe swing, a throw, a landing, an explosion. Mist in
    // its way is thrown aside, piles up at its edge and rolls back. Above the mist's top it does nothing.
    void gust(const glm::vec3& origin, const glm::vec3& direction, float strength, float radius, float spread = 0.5f);

    // The wind (m/s along x and z), usually the weather's (Application passes it each frame). The
    // mist feels a change of wind over a moment (heaviness: 0.6 s at 1), not at once; the first wind
    // it gets before it has stepped is felt at once.
    void setWind(const glm::vec2& wind) {
        if (wind != m_wind) m_drawnStale = true;
        m_wind = wind;
        if (m_steps == 0) m_windFelt = wind;
    }
    // The wind.
    glm::vec2 wind() const { return m_wind; }
    // The wind the mist is moving with now (catching up with wind()).
    glm::vec2 windFelt() const { return m_windFelt; }
    // Metres per second the whole mist drifts now: the felt wind's share plus the creep.
    glm::vec2 driftVelocity() const;
    // How far the resting pattern has drifted since the start (metres, x and z), and how far its
    // rolling has turned: the GPU works the pattern out from these.
    glm::vec2 driftOffset() const { return m_shift; }
    float rollPhase() const { return m_roll; } // how far the rolling has turned (radians), with driftOffset
    // The change grid drifts with the wind: cells() hold the change at the map's cells moved by this
    // many metres (0 .. one cell along x and z). The ground stays on the map's cells.
    glm::vec2 changeOffset() const { return m_driftCells * cellSize(); }
    // How far the rolling moves the pattern, in metres (turbulence and the wind).
    float rollReach() const;

    // Advances by dt seconds, in fixed 1/60 s steps (at most 4 a call: a
    // long hitch slows the mist rather than stalling the game).
    void update(float dt);

    // The map: size * size cells, row by row along +x, rows along +z, each
    // (the change from the resting pattern: -1 = all of it pushed away, +1 = a
    // bank as thick again; ground y). Cell (0, 0)'s corner is at origin().
    // The mist drawn there is restAt + change (mistAt).
    struct Cell {
        float change = 0.0f;
        float ground = 0.0f;
    };
    // The mist cells.
    const std::vector<Cell>& cells() const { return m_cells; }
    glm::vec2 origin() const { return glm::vec2(m_originCell) * cellSize(); } // world x, z
    float cellSize() const { return m_settings.extent / static_cast<float>(m_settings.size); } // metres per map cell

    // The mist at a world point, 0..1 (0 outside the map): for gameplay
    // ("is the player hidden?") and tests.
    float mistAt(float x, float z) const;
    // The ground the mist lies on at a world point (baseHeight outside the map): with mistAt and
    // thickness, "is their head above the mist?".
    float groundUnder(float x, float z) const;
    // The resting pattern there at the current time, 0..1 (drifting with the wind and rolling;
    // lighting_ubo.glsl's groundMistRest is the same formula).
    float restAt(float x, float z) const;
    // How much the air is moving there (m/s, x and z) from pushes and gusts, wind not included.
    glm::vec2 stirAt(float x, float z) const;
    // Sum of how much mist was moved from its rest over the map (cells: |change| summed), for tests
    // and the demo's log: "how much did that swing move?".
    float disturbance() const;
    // How much of what lies `dist` metres along the view ray (ro, rd normalised; dist < 0: the sky)
    // gets through the mist, 0..1: the CPU copy of lighting_ubo.glsl groundMistAlong's light
    // path (the same slab, drawSteps even steps, the exact average up and down each step).
    // `steps` > 0 takes that many instead, for a reference. `amount` is the player's setting.
    float seeThrough(const glm::vec3& ro, const glm::vec3& rd, float dist, float amount = 1.0f, int steps = 0) const;
    // (mist, ground) at a world point as the shader reads it: blended between the four nearest
    // drawn cells (drawDetail per map cell), each the resting pattern plus the change there, faded
    // out over the map's last four cells. Ground is -1e6 off the drawn grid.
    glm::vec2 drawnAt(float x, float z) const;
    // The drawn grid (what ground_mist_bake.comp writes): cells per side, and (mist, ground) at a
    // drawn cell's middle, worked out from scratch.
    uint32_t drawnSize() const { return m_settings.size * m_settings.drawDetail; }
    glm::vec2 drawnCell(uint32_t x, uint32_t z) const; // (mist, ground) at drawn cell (x, z)'s middle

    // How the stirred air moves now, for tests and the demo's log (task 96d's "heavier" measure):
    // the fastest cell (m/s) and the sum of every cell's velocity (m/s, x and z: its sign shows
    // whether the mist is still going the way it was shoved, or sloshing back).
    float fastestStir() const;
    glm::vec2 totalStir() const; // the sum of every cell's air velocity (m/s, x and z)

    // How many fixed steps update() has run (for tests and replays).
    uint64_t steps() const { return m_steps; }
    // How many of the last update's pushes touched mist (the rest were above
    // its top, under the ground or off the map): 0 while things are being
    // pushed means the pushes are in the wrong place.
    uint32_t pushesLanded() const { return m_pushesLanded; }

private:
    // A body moving through the mist this step: where, how big and how fast.
    struct Push {
        glm::vec3 position;
        float radius;
        glm::vec3 velocity;
    };
    // A burst of air spreading out from `origin` (one gust call), given out over its length.
    struct Gust {
        glm::vec3 origin;
        glm::vec2 direction; // unit, or zero: all ways out
        float strength, radius, spread;
        float left;          // seconds of its burst still to come (heaviness: the air takes a moment)
        float length;        // seconds the whole burst lasts
    };
    void reset();                           // every cell back at rest, no air moving
    void step(float dt);                    // one fixed step: pushes, gusts, swirl, advection, drift
    void applyPushes(float dt);             // this step's pushes stir the air and shove the mist
    void applyGusts(float dt);              // the gusts still blowing do the same
    void swirlAndSlump(float dt);           // the stirred air curls and slows; pushed mist sinks back to rest
    void advect(float dt);                  // the mist rides the stirred air
    bool findActive();                      // the box of cells with any change or motion (and the pushes'): false when none
    void shiftChange(const glm::ivec2& by); // moves the change grid by whole cells as the drift goes; what leaves is lost
    float restAtCell(int x, int z) const; // the resting pattern at a map cell's middle
    float groundAt(int cx, int cz) const; // the ground height under a world cell's middle (baseHeight with no ground)
    size_t at(int x, int z) const { return static_cast<size_t>(z) * m_settings.size + static_cast<size_t>(x); } // map cell index

    GroundMistSettings m_settings;
    std::function<float(float, float)> m_ground;
    glm::ivec2 m_originCell{0};          // world cell index of map cell (0, 0)
    std::vector<Cell> m_cells;
    std::vector<glm::vec2> m_velocity;   // metres per second along x and z
    std::vector<float> m_scratchMist, m_curl, m_rest;
    std::array<int, 4> m_active{};       // x0, z0, x1, z1: where air moves or mist is off its rest this step
    std::vector<glm::vec2> m_scratchVelocity;
    std::vector<Push> m_pushes;
    std::vector<Gust> m_gusts;           // fired and not yet fully applied (each over its burst)
    glm::vec2 m_wind{0.0f};
    glm::vec2 m_windFelt{0.0f};          // the wind the mist moves with: follows m_wind over a moment
    glm::vec2 m_shift{0.0f};             // how far the resting pattern has drifted (m)
    glm::vec2 m_driftCells{0.0f};        // the change grid's offset from the map's cells, 0..1 cell (it drifts too)
    float m_roll = 0.0f;                 // how far its rolling has turned
    float m_time = 0.0f, m_carry = 0.0f;
    uint64_t m_steps = 0;
    uint32_t m_pushesLanded = 0;
    bool m_placed = false; // follow() has put the map somewhere
    // drawnAt's copy of the drawn grid, made again on the first read after the mist changed.
    mutable std::vector<glm::vec2> m_drawn;
    mutable bool m_drawnStale = true;
};

} // namespace khy
