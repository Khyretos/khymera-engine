#pragma once
// Credit: idea only (the "attack token" rule of crowd combat games, where only one or two enemies strike at once while the rest circle; the
// patrol / alert / chase / flee loop of stealth and action games). Our own state machine, written from the description (task 185).
//
// EnemyBrain: what an enemy fighter decides each frame. A pure state machine over what it senses (where the target is, what the target's
// swing is doing, its own health); it says where to move, which way to face and which action to take (swing, guard, dodge). The game or
// khy::ScriptCombat does the moving and calls Combatant. Everything about how it behaves is in Personality, so a boss and a grunt are two
// sets of numbers, and difficulty is how fast it reads a swing and how often it reads it right (docs/COMBAT.md "Enemy AI").
//
//   patrol -> alert -> approach -> circle -> attack -> (guard | dodge) -> circle ...
//   wounded (holds the wound, screams) -> flee when its morale is gone -> cower, then back to alert once it has recovered
//   a limb cut off (task 186): wounded at once (it screams, holds the stump); without its weapon arm it flees and never
//   comes back; without a leg it crawls away
//
// AttackTokens: only a few enemies of a team strike at once (default 2); the rest circle until a token is free.
#include "khy/Combat.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <vector>

namespace khy::enemy {

// Every number that makes one enemy act unlike another.
struct Personality {
    float sightRange = 12.0f;      // m: it notices a target this near, inside sightCone
    float sightCone = 140.0f;      // degrees across: what it sees in front; behind it only hears (hearRange)
    float hearRange = 4.0f;        // m: it notices a target this near from any side
    float alertTime = 0.6f;        // s it stares at the target before it goes for it
    float attackRange = 1.7f;      // m: it swings from this near
    float circleRadius = 3.0f;     // m: it keeps this far while it waits for a token
    float patrolSpeed = 1.3f;      // m/s
    float walkSpeed = 2.2f;        // m/s: approaching and circling
    float runSpeed = 4.2f;         // m/s: stepping in to strike and fleeing
    float aggression = 0.5f;       // 0 to 1: how soon it asks for a token and how often it swings heavy
    float reaction = 0.35f;        // s it needs to read an incoming swing (difficulty)
    float accuracy = 0.7f;         // 0 to 1: how often it reads the swing's side right (difficulty)
    float parryChance = 0.3f;      // 0 to 1: how often a read swing is parried (the guard goes up late) instead of just blocked
    float dodgeChance = 0.25f;     // 0 to 1: how often it dodges a swing it read instead of guarding
    float woundedHealth = 0.5f;    // health share below which it holds its wound
    float woundedTime = 1.2f;      // s it holds the wound (stands still, hurt)
    float courage = 0.7f;          // morale at the start and the most it recovers to, 0 to 1
    float fleeMorale = 0.25f;      // below this morale it runs
    float woundMorale = 1.4f;      // morale lost per share of its health lost
    float allyDeathMorale = 0.2f;  // morale lost when an ally nearby dies
    float moraleRecovery = 0.03f;  // morale back per second
    float cowerTime = 3.0f;        // s it cowers once it got away
    float maimMorale = 0.5f;       // morale lost per limb cut off (task 186)
    float crawlSpeed = 0.45f;      // m/s it crawls away without a leg
};

// What the enemy is doing.
// Crawl (task 186): a leg was cut off; it drags itself away from its target.
enum class Mode : uint8_t { Patrol, Alert, Approach, Circle, Attack, Guard, Dodge, Retreat, Wounded, Flee, Cower, Dead, Crawl };
// The mode's name ("patrol", "circle" ...).
const char* modeName(Mode m);

// What the enemy senses this frame (the game or ScriptCombat fills it from the combat world).
struct Senses {
    glm::vec3 feet{ 0.0f };
    glm::vec3 facing{ 0.0f, 0.0f, 1.0f };
    float healthFraction = 1.0f;
    bool alive = true;
    bool busy = false;                    // in an attack, stunned, dodging or down: it cannot act now
    bool hasTarget = false;
    glm::vec3 targetFeet{ 0.0f };
    glm::vec3 targetFacing{ 0.0f, 0.0f, 1.0f };
    Combatant::State targetState = Combatant::State::Idle;
    SwingFrom targetSwingFrom = SwingFrom::Any;  // where the target's swing comes from, as the target sees it
    float targetWindupLeft = 0.0f;        // s until the target's swing lands (while it winds up)
    int alliesDeadNearby = 0;             // how many allies near are dead (it counts the new ones)
    // Task 186, wounds (Combatant::wounds()): limbs that lost a part, whether it still holds its weapon, whether it crawls.
    int limbsOff = 0;
    bool armed = true;
    bool crawling = false;
};

// What the enemy wants to do this frame.
struct Decision {
    // What it does this frame: swing light or heavy, raise or lower the guard, dodge.
    enum class Action : uint8_t { None, Light, Heavy, GuardUp, GuardDown, Dodge };
    glm::vec3 velocity{ 0.0f };           // m/s on the ground
    glm::vec3 face{ 0.0f, 0.0f, 1.0f };   // the direction to face
    Action action = Action::None;
    SwingFrom side = SwingFrom::Any;      // Light and Heavy: the side the swing starts from; GuardUp: the side the swing it answers starts from (as its attacker sees it; the guard goes to the matching side)
    Mode mode = Mode::Patrol;
    bool wounded = false;                 // true on the frame it starts to hold its wound or a limb comes off (play the scream)
    bool parry = false;                   // GuardUp: the guard goes up late on purpose, for a parry
};

// Which enemies of a team may strike now.
class AttackTokens {
public:
    // At most `maxAtOnce` fighters hold a token at once.
    explicit AttackTokens(int maxAtOnce = 2) : m_max(maxAtOnce) {}
    // Changes the most strikers at once (at least 1).
    void setMax(int maxAtOnce) { m_max = maxAtOnce < 1 ? 1 : maxAtOnce; }
    // The most strikers at once.
    int max() const { return m_max; }
    // True when `id` holds a token now, or was just given one.
    bool request(CombatantId id);
    // `id` is done (its swing is over, or it fled or died).
    void release(CombatantId id);
    // How many tokens are out.
    int out() const { return static_cast<int>(m_holders.size()); }
    // True when `id` holds one.
    bool holds(CombatantId id) const;

private:
    int m_max = 2;
    std::vector<CombatantId> m_holders;
};

// One enemy's mind.
class Brain {
public:
    // A mind with these numbers; the seed makes its random choices (the same seed and senses give the same choices).
    explicit Brain(const Personality& p = {}, uint32_t seed = 1);
    // The numbers, to read or tune.
    Personality& personality() { return m_p; }
    // The numbers (read only).
    const Personality& personality() const { return m_p; }
    // Where it walks while nothing is wrong: the points in order, round and round. None: it stands.
    void setPatrol(std::vector<glm::vec3> points) { m_patrol = std::move(points); m_patrolAt = 0; }
    // What it does this frame. `tokens` (may be null) says who may strike; `self` is this fighter's id for it.
    Decision think(const Senses& s, float dt, AttackTokens* tokens = nullptr, CombatantId self = 0);
    // What it is doing now.
    Mode mode() const { return m_mode; }
    // How much heart it has left, 0 to 1.
    float morale() const { return m_morale; }
    // Hurts its morale by `amount` (an ally died far away, a scare).
    void frighten(float amount) { m_morale = m_morale > amount ? m_morale - amount : 0.0f; }

private:
    // The next random number, 0 to 1 (seeded: the same seed gives the same run).
    float random();
    // Changes mode and resets the time in it.
    void enter(Mode m);
    Personality m_p;
    uint32_t m_rng = 1;
    Mode m_mode = Mode::Patrol;
    float m_time = 0.0f;           // s in this mode
    float m_morale = 0.7f;
    float m_lastHealth = 1.0f;
    int m_alliesDead = 0;
    int m_limbsOff = 0;            // limbs it knew were cut off (task 186)
    bool m_woundedDone = false;    // it has held its wound once for this fight
    std::vector<glm::vec3> m_patrol;
    size_t m_patrolAt = 0;
    float m_circleDir = 1.0f;      // 1 or -1: which way it circles
    float m_circleFor = 0.0f;      // s until it may change the circling direction
    float m_waitFor = 0.0f;        // s until it asks for a token
    float m_swingSeenAt = -1.0f;   // when it saw the target's swing begin (mode time of the brain, m_clock)
    bool m_reacted = false;        // it has answered this swing
    float m_clock = 0.0f;
    int m_comboLeft = 0;
    bool m_swung = false;          // in Attack: the swing was pressed
    SwingFrom m_guardSide = SwingFrom::Any;
    bool m_guardParry = false;
    float m_guardDelay = 0.0f;
    bool m_guardRaised = false;
    bool m_dodgePicked = false;
};

} // namespace khy::enemy
