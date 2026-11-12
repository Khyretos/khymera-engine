#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace kke {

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
// The map is a small fluid ("Stable Fluids", Stam 1999): things push the
// air (push()), the air carries the mist along, a few pressure sweeps make
// it curl round instead of piling up, and the mist grows back towards a
// patchy resting pattern. It runs on one core in fixed 1/60 s steps: the
// same pushes always give the same mist, on any machine.
//
// Drawing: kke::VolumetricFogPass adds it to the fog grid (the sun's
// shafts and lamp halos light it like the rest of the fog).
struct GroundMistSettings {
    uint32_t size = 128;      // cells along each side of the square map
    float extent = 64.0f;     // metres along each side: the mist follows the focus inside this square
    float baseHeight = 0.0f;  // world y of the ground, where no ground function is given
    float thickness = 1.4f;   // metres of mist above the ground where the map is 1
    float density = 0.55f;    // extinction per metre where the map is 1 (0.55: a person 4 m away is half hidden)
    float coverage = 0.75f;   // 0 = thin wisps only, 1 = a full blanket (the resting pattern's fill)
    float patchSize = 9.0f;   // metres across one patch of the resting pattern
    float drift = 0.35f;      // metres per second the resting pattern creeps (along +x)
    float refill = 0.12f;     // per second: how fast the mist grows back (0.12: a path is half closed after 6 s)
    float drag = 1.1f;        // per second: how fast stirred air comes to rest
    float pushStrength = 1.0f; // scales every push (0 = the mist ignores everything)
};

class GroundMist {
public:
    explicit GroundMist(const GroundMistSettings& settings = {});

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

    // Advances by dt seconds, in fixed 1/60 s steps (at most 4 a call: a
    // long hitch slows the mist rather than stalling the game).
    void update(float dt);

    // The map: size * size cells, row by row along +x, rows along +z, each
    // (mist 0..1, ground y). Cell (0, 0)'s corner is at origin().
    struct Cell {
        float mist = 0.0f;
        float ground = 0.0f;
    };
    const std::vector<Cell>& cells() const { return m_cells; }
    glm::vec2 origin() const { return glm::vec2(m_originCell) * cellSize(); } // world x, z
    float cellSize() const { return m_settings.extent / static_cast<float>(m_settings.size); }

    // The mist at a world point, 0..1 (0 outside the map): for gameplay
    // ("is the player hidden?") and tests.
    float mistAt(float x, float z) const;
    // The ground the mist lies on at a world point (baseHeight outside the map): with mistAt and
    // thickness, "is their head above the mist?".
    float groundUnder(float x, float z) const;
    // The resting pattern there at the current time, 0..1.
    float restAt(float x, float z) const;
    // How many fixed steps update() has run (for tests and replays).
    uint64_t steps() const { return m_steps; }
    // How many of the last update's pushes touched mist (the rest were above
    // its top, under the ground or off the map): 0 while things are being
    // pushed means the pushes are in the wrong place.
    uint32_t pushesLanded() const { return m_pushesLanded; }

private:
    struct Push {
        glm::vec3 position;
        float radius;
        glm::vec3 velocity;
    };
    void reset();
    void step(float dt);
    void applyPushes(float dt);
    void project();
    void advect(float dt);
    bool findActive();
    void refreshRest(int rows);
    float groundAt(int cx, int cz) const;
    size_t at(int x, int z) const { return static_cast<size_t>(z) * m_settings.size + static_cast<size_t>(x); }

    GroundMistSettings m_settings;
    std::function<float(float, float)> m_ground;
    glm::ivec2 m_originCell{0};          // world cell index of map cell (0, 0)
    std::vector<Cell> m_cells;
    std::vector<glm::vec2> m_velocity;   // metres per second along x and z
    std::vector<float> m_scratchMist, m_pressure, m_pressureNext, m_divergence;
    std::vector<float> m_rest;           // the resting pattern, refreshed a few rows a step
    std::array<int, 4> m_active{};       // x0, z0, x1, z1: where air moves this step
    int m_restRow = 0;
    std::vector<glm::vec2> m_scratchVelocity;
    std::vector<Push> m_pushes;
    float m_time = 0.0f, m_carry = 0.0f;
    uint64_t m_steps = 0;
    uint32_t m_pushesLanded = 0;
    bool m_placed = false; // follow() has put the map somewhere
};

} // namespace kke
