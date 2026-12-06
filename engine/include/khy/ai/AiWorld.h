#pragma once
// Credit: see khy/ai/Utility.h.

#include "khy/ai/Emotion.h"
#include "khy/ai/Learning.h"
#include "khy/ai/NavMesh.h"
#include "khy/ai/Perception.h"
#include "khy/ai/Steering.h"
#include "khy/ai/Utility.h"

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <utility>

namespace khy::ai {

// The AI core: animals, enemies, companions and soldiers all run on this
// (docs/AI.md). One AiWorld holds every agent in a level and, each
// update, runs the same four layers for each one:
//
//   perceive  sight / hearing / smell / touch -> awareness of others (Perception.h)
//   need      hunger, thirst, tiredness rise over time; eating, drinking, resting lower them
//   decide    utility AI picks the action that scores highest (Utility.h);
//             a player's order is an action that wins while it stands
//   move      the action's behaviour steers (Steering.h), along navmesh
//             paths when there is a NavMesh (NavMesh.h)
//
// What an agent is (a sheep, a goblin) is its Species: senses, speeds,
// temperament, who it fears / hunts / likes, what it eats, and its list
// of utility actions (built from the rest when not given). Species load
// from JSON or YAML (loadSpecies) and have built-in defaults for the farm
// (builtinSpecies).
//
// The game owns bodies, meshes and animation. Ids are the game's own
// (the sandbox's thing ids, an ECS entity): add an agent with an id and a
// position; each frame read back position, velocity, yaw and `anim`
// (idle / walk / run / eat / rest / alert / sniff / attack), or, when
// the game moves the body itself (a character controller, a ragdoll), read
// `desiredVelocity` and call setTransform. Players and anything else the
// AI doesn't drive are *actors*: perceived, never moved.
//
// Deterministic for a given seed and update sequence (its own random
// generator; no clocks), so tests and replays see the same choices.
// Pure CPU, no GPU: unit-tested in tests/test_ai.cpp.

using AgentId = uint32_t;

// How one agent feels about another.
enum class Attitude : uint8_t {
    Ignore,   // doesn't care
    Friendly, // same herd, same team, its owner
    Curious,  // goes to have a look (from a safe distance)
    Fear,     // runs away
    Hostile,  // stands its ground and attacks (a goose at a dog, an enemy soldier)
    Hunt,     // chases it (a fox and a chicken)
};
// The attitude's name.
const char* attitudeName(Attitude a);
// Finds an attitude from its name; false when unknown.
bool attitudeFromName(const std::string& name, Attitude& out);

// How an animal tends to act: bold, curious, aggressive, social.
struct Temperament {
    float boldness = 0.3f;    // 0 flees at first sight, 1 never flees
    float curiosity = 0.4f;   // goes to look at unknown things
    float aggression = 0.1f;  // > 0.6: attacks what it fears instead of fleeing
    float sociability = 0.6f; // stays with its herd
};

// A need rises by `perSecond` (0..1 per second) and is lowered by the
// action that satisfies it. The built-in ones: hunger (graze), thirst
// (drink), tiredness (rest). Species can add their own; scripts read and
// set them (ai.need / ai.setNeed).
struct NeedDef {
    std::string name;
    float perSecond = 1.0f / 300.0f;
    float start = 0.2f;
};

// When a species is up and about (Species::activity): the "awake" input
// over the day (AiWorld::hour), and the "sleep" action when it is not.
enum class Activity : uint8_t {
    Always,   // no day: rests when tired (the farm's animals)
    Day,      // up at dawn, asleep after dusk (deer, rabbits, squirrels, most birds)
    Night,    // out at dusk, back at dawn (foxes, raccoons, badgers, owls)
    Twilight, // busiest at dawn and dusk, some of the night too (wolves, cougars, moose)
};
// The activity's name.
const char* activityName(Activity a);
// Finds an activity from its name; false when unknown.
bool activityFromName(const std::string& name, Activity& out);
// 0 asleep .. 1 wide awake for that activity at `hour` (0..24).
float activityAwake(Activity a, float hour);

// A kind of animal or enemy: its speeds, size, senses and what it does.
struct Species {
    std::string id;     // "sheep"
    std::string label;  // "Sheep"
    float walkSpeed = 1.2f;  // m/s
    float runSpeed = 5.0f;
    float acceleration = 8.0f;
    float turnRate = 360.0f; // degrees per second
    float radius = 0.4f;
    // Crossing navmesh links (NavMeshSettings::Link): metres per second
    // across a jump, and up or down a ladder.
    float jumpSpeed = 4.0f;
    float climbSpeed = 1.2f;
    Senses senses;
    Temperament temperament;
    // Species ids (or "*" for everything else).
    std::vector<std::string> fears, hunts, friends, hostileTo;
    // Place kinds it eats and drinks from ("grass", "grain", "water").
    std::vector<std::string> eats{ "grass" };
    std::vector<std::string> drinks{ "water" };
    float fearDistance = 12.0f;       // runs until the threat is this far
    float investigateDistance = 3.0f; // how close a curious look gets
    float attackRange = 1.2f;
    float attackCooldown = 1.5f;
    float homeRadius = 25.0f;         // wanders this far from where it was put
    bool flocks = false;              // herd / flock / pack with its own kind
    float flockRadius = 6.0f;
    FlockWeights flock;
    // Footsteps others hear (metres, see Noise), walking and running.
    float footstepsWalk = 1.5f, footstepsRun = 5.0f;
    // Smells to others this strongly (0 = no scent trail).
    float scent = 1.0f;
    std::vector<NeedDef> needs{ { "hunger", 1.0f / 240.0f, 0.3f }, { "thirst", 1.0f / 360.0f, 0.2f }, { "tiredness", 1.0f / 600.0f, 0.1f } };
    // Its day (docs/AI.md "Emotions and the day"). Not Always: a "sleep"
    // action that wins when it should be asleep, at a place of `sleepsAt`
    // ("den", "burrow", "nest") near home when there is one.
    Activity activity = Activity::Always;
    std::vector<std::string> sleepsAt;
    // Plays with its own kind when content and awake (a "play" action): cubs, foxes, otters.
    bool plays = false;
    // Calls (a howl, a roar, a bugle): a "call" action when lonely, angry at
    // something near, or (callsAtDusk) as the light goes. It's a noise this
    // many metres loud (0: never calls); its own kind that hear it may answer.
    float callLoudness = 0.0f;
    bool callsAtDusk = false;
    // Empty: defaultActions(*this) when defined.
    std::vector<UtilityAction> actions;
};

// The standard action set, from a species' temperament and lists (see
// docs/AI.md "Actions"): orders, flee, fight, hunt, defend, investigate,
// watch, graze, drink, rest, regroup, wander, idle.
std::vector<UtilityAction> defaultActions(const Species& s);
// sheep, cow, pig, chicken, horse, goose, cat, dog, fox, farmer: the farm.
std::vector<Species> builtinSpecies();
// The wild (docs/AI.md "Emotions and the day"): deer, moose, boar, wolf,
// bear, fox (the night fox, hunting rabbits as well as hens), rabbit,
// raccoon, cougar, squirrel, beaver, and person (a walker the wild keeps
// clear of; an actor). Each with its day, den, calls and play. Not defined
// by default: AiWorld::defineSpecies them (the crowd demo's edge does).
std::vector<Species> forestSpecies();

// From / to JSON (the same shape in YAML). Missing keys keep defaults.
bool speciesFromJson(const nlohmann::json& j, Species& out, std::string* error = nullptr);
// A species as JSON (what speciesFromJson reads).
nlohmann::json speciesToJson(const Species& s);

// A player's (or a script's) instruction. Wins over everything the agent
// wants on its own while it stands.
struct Order {
    // What the order asks.
    enum class Kind : uint8_t {
        None,
        MoveTo,   // go to `position`, then hold there
        Follow,   // stay within `distance` of `target`
        Attack,   // go for `target` until it is gone or the order changes
        Hold,     // stay at `position` (facing and engaging what comes)
        Flee,     // run from `target` (or `position`)
        Interact, // go to `target`; fires Arrived and ends (fetch, pet, open)
    };
    // The order's kind (None: no order).
    Kind kind = Kind::None;
    AgentId target = 0;
    glm::vec3 position{0.0f};
    float distance = 2.5f; // Follow: how close; MoveTo/Interact: arrival radius
    bool run = false;      // hurry
};
// The order kind's name.
const char* orderKindName(Order::Kind k);
// Finds an order kind from its name; false when unknown.
bool orderKindFromName(const std::string& name, Order::Kind& out);

// One thing the AI thinks for: its species, team, position, what it knows and what it does.
struct Agent {
    AgentId id = 0;
    int species = -1; // index into AiWorld's species
    bool actor = false;   // perceived only; the game moves it (the player)
    bool enabled = true;  // false: ragdolled, asleep, carried: no thinking, no moving
    uint32_t team = 0;    // nonzero: same team = Friendly, other nonzero team = Hostile

    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float yaw = 0.0f; // degrees, 0 = +z, 90 = +x
    glm::vec3 home{0.0f};

    // What the AI wants this frame (read these when the game moves the body).
    glm::vec3 desiredVelocity{0.0f};
    std::string anim = "idle";
    AgentId focus = 0;          // what it's attending to (fleeing, chasing, watching)
    glm::vec3 lookAt{0.0f};
    bool hasLookAt = false;

    Temperament mood;           // starts as the species' temperament
    EmotionState emotions;      // how it feels (khy/ai/Emotion.h), every perception tick
    float hurt = 0.0f;          // pain (AiWorld::hurt), fades over about ten seconds
    float lastCall = -1e9f;     // when it last called (AiWorld::time)
    float heardCall = -1e9f;    // when it last heard its own kind call
    float wokeAt = -1e9f;       // a noise or a touch woke it: wide awake for 20 s after
    Conspicuity conspicuity;
    bool autoConspicuity = true; // derive visibility from speed
    std::vector<std::pair<std::string, float>> needs;
    std::vector<Awareness> memory;
    std::unordered_map<AgentId, Attitude> attitudeOverrides;

    Order order;
    int action = -1;            // index into the species' actions
    float actionScore = 0.0f;
    float actionTime = 0.0f;    // seconds in the current action

    // Internals (movement and timers); stable enough to show in debug views.
    std::vector<glm::vec3> path;
    std::vector<size_t> pathLinks;                       // corners of `path` where a link starts (it ends at the next)
    std::vector<NavMeshSettings::LinkKind> pathLinkKinds; // one per pathLinks
    size_t pathIndex = 0;
    // On a link (a jump, a ladder, a drop): moved by the AI, off the
    // navmesh, first the last steps from `approach` to the link's start
    // `from` (approachTime seconds), then over it until it lands at `to`.
    // anim is "jump", "climb" or "fall".
    struct Crossing {
        bool active = false;
        NavMeshSettings::LinkKind kind = NavMeshSettings::LinkKind::Jump;
        glm::vec3 approach{0.0f}, from{0.0f}, to{0.0f};
        float time = 0.0f, approachTime = 0.0f, duration = 0.0f; // duration: the link alone
    } crossing;
    glm::vec3 pathGoal{0.0f};
    float repathTimer = 0.0f;
    uint32_t pathRevision = 0; // NavMesh::revision() the path was found on (a moved obstacle: find it again)
    float wanderAngle = 0.0f;
    float thinkTimer = 0.0f;
    float perceiveTimer = 0.0f;
    float attackTimer = 0.0f;
    float restless = 0.5f;
    float restlessTimer = 0.0f;
    glm::vec3 fleeGoal{0.0f};
    float fleeTimer = 0.0f;
    std::vector<float> cooldownUntil;
    uint64_t lastNoise = 0;
    // Values scripts and games set for their own considerations
    // (ai.setInput(thing, "health", 0.3)); read before the built-in inputs.
    std::vector<std::pair<std::string, float>> inputs;
};

// Something the AI noticed or did: who, to whom, and where.
struct AiEvent {
    // What happened: spotted, lost, heard, scared, calmed or attack.
    enum class Kind : uint8_t {
        Spotted,       // who became aware of other (awareness passed "spotted")
        Lost,          // who lost track of other
        Heard,         // who heard a noise at position (other = who made it)
        Scared,        // who started fleeing from other
        Calmed,        // who stopped fleeing
        Attack,        // who attacks other (in range, cooldown over): the game deals the damage
        Arrived,       // who reached its order's goal (other = the Interact target)
        ActionChanged, // who switched to `action`
        Crossing,      // who set off over a navmesh link: `action` is "jump", "ladder" or "drop", from `from` to `position`
        Landed,        // who reached the far end of the link (at `position`)
        Called,        // who called (howled, roared) at position: `action` is why ("lonely", "dusk", "angry", "answer")
    };
    // What happened (see Kind).
    Kind kind = Kind::Spotted;
    AgentId who = 0;
    AgentId other = 0;
    glm::vec3 position{0.0f};
    std::string action;
    glm::vec3 from{0.0f}; // Crossing: where the link starts
};
// The event kind's name.
const char* eventKindName(AiEvent::Kind k);

// A place animals use: food, water, a bed, cover.
struct Place {
    uint32_t id = 0;
    std::string kind; // "grass", "grain", "water", "bed", ...
    glm::vec3 position{0.0f};
    float radius = 1.5f;
};

// The AI world: it holds the species and agents, and thinks for all of them each update.
class AiWorld {
public:
    // An AI world with the built-in species; `seed` makes its random choices repeatable.
    explicit AiWorld(uint64_t seed = 1);

    // ---- Species
    // Adds or replaces (by id). Empty `actions` get defaultActions.
    void defineSpecies(Species s);
    // A species by id; null when unknown.
    const Species* species(const std::string& id) const;
    // An agent's species; null for an unknown agent.
    const Species* speciesOf(AgentId id) const;
    // Every species' id.
    std::vector<std::string> speciesIds() const;
    // A JSON or YAML file (khy/DataFile.h): one species object, a list of
    // them, or { "species": [ ... ] }. Returns how many were defined.
    int loadSpecies(const std::filesystem::path& file, std::string* error = nullptr);

    // ---- Agents
    // False when the id is taken or the species unknown.
    bool addAgent(AgentId id, const std::string& species, const glm::vec3& position, float yawDegrees = 0.0f);
    // Perceived by agents, never moved or thinking (a player, a car).
    bool addActor(AgentId id, const std::string& species, const glm::vec3& position);
    // Removes an agent or actor; false for an unknown id.
    bool remove(AgentId id);
    // True when that agent or actor exists.
    bool has(AgentId id) const;
    // An agent by id; null when unknown.
    Agent* agent(AgentId id);
    // The same, read only.
    const Agent* agent(AgentId id) const;
    // Every agent and actor.
    const std::vector<Agent>& agents() const { return m_agents; }
    // The game moved it (an actor every frame; an agent after physics).
    void setTransform(AgentId id, const glm::vec3& position, const glm::vec3& velocity, float yawDegrees);
    // Off: it stops thinking and moving (ragdolled, asleep, carried) and drops its path.
    void setEnabled(AgentId id, bool enabled);
    // Nonzero teams: the same team is Friendly, another nonzero team Hostile.
    void setTeam(AgentId id, uint32_t team);
    // How `who` treats `towards`, over what its team and species say.
    void setAttitude(AgentId who, AgentId towards, Attitude a);
    // Back to the attitude team and species give.
    void clearAttitude(AgentId who, AgentId towards);
    // How `who` treats `towards` now (a set one, else team, else species).
    Attitude attitude(AgentId who, AgentId towards) const;

    // ---- Orders
    void order(AgentId id, const Order& o);
    // Drops the agent's order; it chooses for itself again.
    void clearOrder(AgentId id);

    // ---- Needs and mood
    float need(AgentId id, const std::string& name) const; // -1 when unknown
    // Sets a need (0..1; a new name adds it); false for an unknown agent.
    bool setNeed(AgentId id, const std::string& name, float value);
    // Sets the agent's temperament (each 0..1); false for an unknown agent.
    bool setMood(AgentId id, const Temperament& t);
    // Pain (0..1 more), from a bite or a fall: it frightens, angers the
    // aggressive, and fades. The game deals damage; this is how it feels.
    bool hurt(AgentId id, float amount);
    // A custom input for this agent's considerations (see Agent::inputs).
    bool setInput(AgentId id, const std::string& name, float value);

    // ---- The world around them
    void setNavMesh(const NavMesh* mesh) { m_nav = mesh; }
    // The NavMesh agents walk on (null: none).
    const NavMesh* navMesh() const { return m_nav; }
    // A place agents go to for a need ("grass", "water", "bed"); returns its id.
    uint32_t addPlace(const std::string& kind, const glm::vec3& position, float radius = 1.5f);
    // Removes a place; false for an unknown id.
    bool removePlace(uint32_t id);
    // Every place.
    const std::vector<Place>& places() const { return m_places; }
    // A round obstacle agents steer around.
    void addObstacle(const CircleObstacle& o) { m_obstacles.push_back(o); }
    // Removes every obstacle.
    void clearObstacles() { m_obstacles.clear(); }
    // The scent marks things leave as they move, which agents smell (khy/ai/Perception.h).
    ScentField& scent() { return m_scent; }
    // The same, read only.
    const ScentField& scent() const { return m_scent; }
    // Heard by every agent in range at the next perception tick.
    void makeNoise(const Noise& n);

    // Clear line of sight between two eye positions (the game casts a ray
    // against its level). Unset = always clear.
    std::function<bool(const glm::vec3& from, const glm::vec3& to)> lineOfSight;
    // Ground height at x, z (when there's no NavMesh). False = keep y.
    std::function<bool(float x, float z, float& y)> groundHeight;

    // ---- Teaching by example (khy/ai/Learning.h, docs/AI.md)
    // An example for the agent's species: what it senses right now, and
    // `action` (one of the species' action names) as what it should do.
    // False when the agent or the action is unknown.
    bool teach(AgentId id, const std::string& action);
    // Trains the species on its examples; from then on its agents lean
    // towards what they were taught (learnedWeight).
    LearnedPolicy::Result learn(const std::string& species, int epochs = 400);
    // Drops the training (and with `examples`, what was shown too).
    void unlearn(const std::string& species, bool examples = false);
    // A species' trained policy; null when it has none.
    const LearnedPolicy* policy(const std::string& species) const;
    // Replaces a species' policy (one loaded from a file). False when its
    // actions aren't the species' own.
    bool setPolicy(const std::string& species, LearnedPolicy policy);
    // How far the prediction moves the choice: added to each action's
    // utility score as weight x probability (orders weigh 3, fear's flee 2).
    float learnedWeight = 1.5f;

    // ---- Running
    // The time of day (0..24) the species' activity is read at; the game sets it (its clock).
    float hour = 12.0f;
    float perceptionInterval = 0.1f; // seconds (staggered across agents)
    float thinkInterval = 0.25f;
    // Moves everything forward by dt seconds.
    void update(float dt);
    // Events since the last call, oldest first.
    std::vector<AiEvent> takeEvents();
    // Seconds the world has run.
    double time() const { return m_time; }

    // ---- Why (debug overlays, the node editor, tests)
    // The inputs utility considerations read, for one agent right now.
    float input(AgentId id, const std::string& name) const;
    // Each of the species' actions' utility score now, in the species' order.
    std::vector<float> actionScores(AgentId id) const;
    // The action it is doing now ("idle" for none, "player" for an actor).
    std::string actionName(AgentId id) const;
    // What it makes of its moment right now (the emotions' input).
    Appraisal appraise(const Agent& a) const;
    // One line: "sheep 12 flee 0.83 (fear 0.9) from 3".
    std::string describe(AgentId id) const;

    // Random number in [0, 1) from the world's generator.
    float random01();

private:
    // A species' index in m_species by id; -1 when unknown.
    int speciesIndex(const std::string& id) const;
    size_t indexOf(AgentId id) const; // SIZE_MAX when missing
    // Puts every agent into the spatial grid at its position now.
    void rebuildGrid();
    // Pushes apart any two bodies that still overlap after moving (half each; actors are never shoved).
    void separateBodies();
    // Sight, hearing, smell and touch: updates the agent's awareness of others (asleep it sees nothing and hears less).
    void perceive(Agent& a, float dt);
    // Scores the species' actions (plus what it was taught) and picks the one to do.
    void think(Agent& a);
    // Runs the chosen action's behaviour: the steering, the speed, the anim and the look.
    void act(Agent& a, float dt);
    // Moves the agent by the steering at most speedLimit, round obstacles and neighbours, and turns it.
    void move(Agent& a, const glm::vec3& steering, float speedLimit, float dt);
    // Steering along a navmesh path to `goal` (found again when the goal, the timer or the navmesh changes); straight there without a navmesh.
    glm::vec3 followPath(Agent& a, const glm::vec3& goal, float arriveRadius, float speed, float dt);
    // Starts crossing the link at path corner `corner` (a jump, a ladder, a drop).
    void startCrossing(Agent& a, size_t corner, NavMeshSettings::LinkKind kind);
    // Moves the agent along the link it is crossing, then lands it.
    void cross(Agent& a, float dt);
    // A place to run to away from `threat` (straight away first, then fanning out); false when none is found.
    bool pickFleeGoal(Agent& a, const glm::vec3& threat, glm::vec3& out);
    // The highest-scoring awareness of that attitude within range (its score in `score`); null when none.
    const Awareness* strongest(const Agent& a, Attitude kind, float* score = nullptr) const;
    // The nearest place of those kinds within maxDistance (on a tie, the one added first); null when none.
    const Place* nearestPlace(const Agent& a, const std::vector<std::string>& kinds, float maxDistance) const;
    const std::vector<size_t>* placesOf(const std::string& kind) const; // indices into m_places, nullptr: none
    Attitude attitudeOf(const Agent& a, const Awareness& m) const;      // cached on the memory until the next perception
    // Clears the attitudes cached on every agent's memory.
    void forgetAttitudes();
    // An input by name: the agent's own inputs, then its needs, then the built-in ones.
    float computeInput(const Agent& a, const std::string& name) const;
    LearnedPolicy& policyFor(int species); // made (and fitted to its actions) on first use
    // The policy's features (inputs) for the agent now.
    std::vector<float> learnedFeatures(const Agent& a, const LearnedPolicy& p) const;
    // Queues an event for takeEvents().
    void emit(AiEvent e) { m_events.push_back(std::move(e)); }
    // The enabled agents within `radius` of `a` (only its species when asked), for flocking and keeping clear.
    void neighbours(const Agent& a, float radius, bool sameSpeciesOnly, std::vector<Neighbour>& out) const;

    uint64_t m_rng;
    uint64_t m_seed; // as made: training seeds come from it
    double m_time = 0.0;
    std::vector<Species> m_species;
    // How each species stands to each other one by their lists (friends,
    // hunts, hostileTo, fears; "*" too), species x species, made on first
    // use after the species change: attitude() is the AI's hottest call.
    enum class Relation : uint8_t { None, Friend, Hunt, Hostile, Fear };
    mutable std::vector<Relation> m_relations;
    mutable size_t m_relationsFor = 0; // species count it was made for (0: stale)
    mutable std::unordered_map<std::string, std::vector<size_t>> m_placesByKind;
    mutable bool m_placesIndexed = false;
    std::unordered_map<int, LearnedPolicy> m_policies; // by species index
    std::vector<Agent> m_agents;
    std::unordered_map<AgentId, size_t> m_index;
    std::vector<Place> m_places;
    uint32_t m_nextPlace = 1;
    std::vector<CircleObstacle> m_obstacles;
    // A noise and when it was made, heard at the next perception tick.
    struct TimedNoise {
        Noise noise;
        double time = 0.0;
        uint64_t serial = 0;
    };
    std::vector<TimedNoise> m_noises;
    uint64_t m_noiseSerial = 0;
    ScentField m_scent;
    const NavMesh* m_nav = nullptr;
    SpatialGrid m_grid{ 6.0f };
    std::vector<AiEvent> m_events;
    mutable std::vector<uint32_t> m_query;
};

} // namespace khy::ai
