#pragma once
// Credit: idea only (the freeflow combat of the Batman: Arkham games, where the stick picks the next enemy and the hero steps to them; the lock-on
// of the Souls games). Our own rule, written from the description, nothing taken from either game (task 184).
//
// CombatTargeting: which enemy a fighter means to hit, and how it gets to them. The pieces are plain functions over positions, so a game, a bot
// and a test all use the same rule (docs/COMBAT.md "Targeting").
//
//   - pick(): the soft lock. The stick (or the mouse) points a way; the enemy that is most that way, near and dangerous wins. Nothing pointed:
//     the one already chosen stays, else the nearest in front. An enemy outside the cone the stick points into is not chosen.
//   - Lock: the hard lock (souls style), a toggle. It stays on its enemy until it dies or gets too far; flicking the stick moves it to the
//     next enemy in that direction.
//   - approach(): the turn and the step to the chosen enemy, within the body: it turns no faster than turnRate and steps no faster than
//     stepSpeed, and an enemy out of reach is only faced (no teleport, no sliding past a person's running speed).
#include "kke/Combat.h"

#include <glm/glm.hpp>

#include <vector>

namespace kke::targeting {

// The numbers of targeting; a fighter keeps its own.
struct Config {
    float reach = 4.0f;            // m: an attack steps to an enemy this near, not further
    float coneDegrees = 70.0f;     // half the angle round the stick's direction in which an enemy may be chosen
    float angleWeight = 2.0f;      // how much being in the stick's direction counts
    float distanceWeight = 1.5f;   // how much being near counts
    float threatWeight = 0.8f;     // how much an enemy that is winding up or striking counts
    float stickiness = 0.35f;      // a bonus for the enemy already chosen, so the choice does not flicker
    float maxLockRange = 14.0f;    // m: a hard lock lets go of an enemy beyond this
    float turnRate = 720.0f;       // degrees a second the fighter turns at
    float stepSpeed = 7.0f;        // m/s at most when stepping to the enemy (a sprint, not a jump)
    float stopDistance = 1.2f;     // m: it stops this far from the enemy (a weapon's length)
};

// An enemy that may be chosen.
struct Candidate {
    CombatantId id = 0;
    glm::vec3 feet{ 0.0f };
    float threat = 0.0f;           // 0 idle to 1 striking at us
};

// The soft lock: the id chosen, 0 for none. `aim` is the direction the stick points in world space (its y is ignored; zero = no direction);
// `current` is the enemy chosen before (0 for none). `chosenScore`, when given, gets its score (higher is better).
[[nodiscard]] CombatantId pick(const glm::vec3& self, const glm::vec3& facing, const glm::vec3& aim, const std::vector<Candidate>& enemies,
                               CombatantId current, const Config& config = {}, float* chosenScore = nullptr);

// The hard lock of one fighter.
struct Lock {
    CombatantId target = 0;
    bool hard = false;
    // Locks on (the soft pick, else the nearest in front) when it is off, lets go when it is on. Returns whether it is on now.
    bool toggle(const glm::vec3& self, const glm::vec3& facing, const std::vector<Candidate>& enemies, const Config& config = {});
    // Each step: lets go of an enemy that is gone (not in `enemies`) or beyond maxLockRange. True while still locked.
    bool update(const glm::vec3& self, const std::vector<Candidate>& enemies, const Config& config = {});
    // Moves a hard lock to the next enemy in the direction the stick flicks, seen from the locked enemy (so the lock walks along a line
    // of enemies). Returns the new target, or the old one when nobody is that way.
    CombatantId flick(const glm::vec3& aim, const std::vector<Candidate>& enemies, const Config& config = {});
};

// What the body does this step to face and reach `target`.
struct Approach {
    float yawDegrees = 0.0f;       // where it faces after turning (0 = +z, as atan2(x, z))
    glm::vec3 velocity{ 0.0f };    // m/s to step at this step (horizontal; zero when it need not or cannot)
    float distance = 0.0f;         // m from the feet to the enemy's
    bool reaches = false;          // the enemy is within reach (config.reach)
    bool arrived = false;          // it is within stopDistance already
};
// The turn and step of one frame from `self` (facing `facing`) toward `target`, within the body's limits (config.turnRate, config.stepSpeed).
[[nodiscard]] Approach approach(const glm::vec3& self, const glm::vec3& facing, const glm::vec3& target, float dt, const Config& config = {});

} // namespace kke::targeting
