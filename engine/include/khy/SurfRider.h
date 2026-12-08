#pragma once

#include "khy/SurfWave.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// A surfboard's feel (G371): the file the editor's Surf spot view edits (<game>/surf/<name>.board.json, kind
// "khymera.surfboard"). Every number a surfer's ride depends on is here, none in the code that steps it.
struct SurfBoard {
    std::string name = "board";
    float length = 2.1f;          // m (drawing and the leash's reach)
    // Lying down, paddling.
    float paddlePush = 1.8f;      // m/s^2 the arms push at full paddle
    float paddleSpeed = 1.7f;     // m/s the arms can't push past
    float paddleTurn = 1.6f;      // rad/s turning while lying down
    float paddleDrag = 0.9f;      // 1/s: the water slows a lying board forwards
    float paddleGrip = 2.5f;      // 1/s: and sideways
    // Catching and popping up.
    float catchSteepness = 0.12f; // the face must be at least this steep under the board (0 flat .. 1 vertical)
    float catchShare = 0.55f;     // and the board moving at least this share of the wave's speed towards the beach
    float popUpTime = 0.45f;      // s from pressing pop-up to standing
    // Standing, riding.
    float slopePull = 1.0f;       // share of gravity down the face that drives the board (1: a free slide)
    float rideDrag = 0.25f;       // 1/s forwards
    float railGrip = 7.0f;        // 1/s sideways: how hard the rails hold a line (low: it skids out)
    float carve = 2.4f;           // rad/s the board turns at full lean once it has speed
    float carveSpeed = 3.0f;      // m/s at which the full carve is reached (slower turns less)
    float carveDrag = 0.35f;      // 1/s of speed a full carve costs
    float sinkSpeed = 1.2f;       // m/s: slower than this off the wave and the rider drops back to lying down
    // Falling off.
    float maxSteepness = 0.82f;   // a face steeper than this pointed down it: over the falls
    float lipTime = 0.6f;         // s after the wave breaks at a spot during which the lip lands on whoever is there
    float holdDown = 2.5f;        // s under water after a wipeout on a wave of the spot's face height (scales with it)
    float leash = 2.4f;           // m of leash from the ankle to the board's tail
    float recover = 1.0f;         // s from surfacing to lying on the board again

    // Reads a board file; false (and why) when it can't be read or isn't a board.
    bool loadJson(const std::string& path, std::string* why = nullptr);
    // Writes the board file.
    bool saveJson(const std::string& path, std::string* why = nullptr) const;
    // The board as the file's JSON text.
    std::string toJson() const;
    // Reads the board from JSON text; numbers out of range are clamped.
    bool fromJson(const std::string& text, std::string* why = nullptr);
};

// What the player (or a bot) asks of the surfer this step.
struct SurfControl {
    float paddle = 0.0f; // 0..1: paddle (lying down); ignored standing
    float turn = 0.0f;   // -1..1: + turns to the right (towards +side of the heading); standing, the lean of the carve
    bool popUp = false;  // stand up (only works with the wave caught)
    bool bail = false;   // let go of the board on purpose (duck under a broken wave)
};

// One surfer and their board on a surf spot's waves (G371): lying and paddling, catching a wave, popping up,
// riding and carving the face, and wiping out (the lip landing on them, over the falls) with the board on a leash.
// Steps on the shared clock's waves (khy::SurfWaves), so every machine agrees what wave is where; the surfer's
// own state is the player's to send (G372).
class SurfRider {
public:
    // What the surfer is doing: paddling, popping up, riding or wiping out.
    enum class State : uint8_t { Paddling, PoppingUp, Riding, Wipeout };
    // The state's name, for logs.
    static const char* stateName(State s);

    explicit SurfRider(SurfBoard board = {});
    // Swaps the board's feel (the editor's live edits); the surfer stays where they are.
    void setBoard(const SurfBoard& board) { m_board = board; }
    // The board's feel.
    const SurfBoard& board() const { return m_board; }
    // Puts the surfer lying on the board at (x, z), heading in radians (from +x towards +z).
    void place(const glm::vec2& xz, float heading, const SurfWaves& waves, double t);

    // Moves on by dt seconds to time t (the shared clock).
    void step(const SurfWaves& waves, double t, float dt, const SurfControl& control);

    // Lying, popping up, riding or wiped out.
    State state() const { return m_state; }
    // The board's middle on the water (world).
    glm::vec3 boardPosition() const { return m_board3; }
    // m/s (y: how fast the water lifts or drops it).
    glm::vec3 boardVelocity() const { return m_vel; }
    // Radians, from +x towards +z.
    float heading() const { return m_heading; }
    // The heading as a unit (x, z) direction.
    glm::vec2 headingDir() const;
    glm::vec3 boardUp() const { return m_up; }        // the water's normal under the board
    glm::vec3 riderPosition() const { return m_rider; } // on the board, except in a wipeout
    float speed() const;                               // m/s over the water's surface
    bool caught() const { return m_caught; }           // the wave has the board (pop up now)
    int64_t wave() const { return m_wave; }            // the wave under the board (-1: none)
    float rideTime() const { return m_rideTime; }      // s standing on this wave so far
    float stateTime() const { return m_stateTime; }    // s in this state
    float underWater() const { return m_under; }       // s left held under in a wipeout (0: surfaced)

    // What happened since the last call: "caught", "popup", "ride", "wipeout", "surfaced", "recovered", "kickout".
    std::vector<std::string> takeEvents();

private:
    // Switches to a state, starting its timers.
    void become(State s);
    // One fixed physics step of the surfer on the waves.
    void stepOnce(const SurfWaves& waves, double t, float dt, const SurfControl& c);
    SurfBoard m_board;
    State m_state = State::Paddling;
    glm::vec3 m_board3{ 0.0f }, m_vel{ 0.0f }, m_up{ 0.0f, 1.0f, 0.0f };
    glm::vec3 m_rider{ 0.0f }, m_riderVel{ 0.0f };
    float m_heading = 0.0f;
    bool m_caught = false;
    int64_t m_wave = -1;
    float m_rideTime = 0.0f, m_stateTime = 0.0f, m_under = 0.0f;
    std::vector<std::string> m_events;
};

} // namespace khy
