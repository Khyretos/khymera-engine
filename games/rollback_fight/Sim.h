#pragma once
// The whole fight as plain integers (games/rollback_fight/README.md): what
// rollback saves, loads and re-runs. No floats, no clocks, no pointers, so
// the same inputs give the same bytes on every machine, and save() is a
// memcpy. Units: millimetres, and one frame is 1/60 s.

#include <array>
#include <cstdint>
#include <vector>

namespace rbf {

// One byte of input per player per frame.
enum Button : uint8_t {
    kLeft = 1, kRight = 2, kUp = 4, kDown = 8, kPunch = 16, kKick = 32, kBlock = 64,
};

enum class Action : uint8_t { Idle, Walk, Crouch, Jump, Punch, Kick, Sweep, AirKick, Block, Hitstun, Blockstun, Down };
enum class Phase : uint8_t { Intro, Fight, RoundOver, MatchOver };

struct Fighter {
    int32_t x = 0, y = 0;     // feet, mm
    int32_t vx = 0, vy = 0;   // mm per frame
    int32_t health = 0;       // 0..kHealth
    int8_t facing = 1;        // +1 looks towards +x
    Action action = Action::Idle;
    uint8_t held = 0;         // last frame's buttons (presses are edges)
    uint8_t hitDone = 0;      // this attack already hit
    uint16_t actionFrame = 0; // frames into the action
    uint16_t stun = 0;        // hitstun/blockstun frames left
    uint8_t wins = 0;
    uint8_t combo = 0;        // hits in a row the other has taken
};

struct State {
    int32_t frame = 0;
    Phase phase = Phase::Intro;
    uint8_t round = 1;
    uint8_t lastWinner = 255; // 255: none yet; 2: a draw
    uint8_t pad = 0;
    int32_t phaseFrame = 0;
    int32_t clock = 0;        // frames left in the round
    uint32_t hits = 0;        // every hit and block of the match (the HUD's sparks key off it)
    int32_t lastHitX = 0, lastHitY = 0;
    uint8_t lastHitBlocked = 0;
    uint8_t pad2[3] = {};
    Fighter f[2];
};

constexpr int32_t kHealth = 1000;
constexpr int32_t kStageHalf = 4200;
constexpr int32_t kRoundFrames = 60 * 60;
constexpr int kWinsNeeded = 2;

void reset(State& s);                                   // a new match
void step(State& s, const uint8_t input[2]);            // one frame
std::vector<uint8_t> save(const State& s);
bool load(State& s, const std::vector<uint8_t>& bytes);

// Pose data for drawing (not part of the state): an attack's progress 0..1 and whether it is out.
struct AttackInfo { int startup, active, recovery, damage, reach, low, high, hitstun, blockstun, push; };
const AttackInfo* attackOf(Action a);
bool crouching(const Fighter& f);

// A sparring partner that only reads the state and its own seat: deterministic, so a match of
// two bots is the same on every machine (the soucouyant test runs two of them online).
uint8_t botInput(const State& s, int seat, uint32_t salt);

} // namespace rbf
