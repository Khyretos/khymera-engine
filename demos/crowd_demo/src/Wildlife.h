#pragma once

// The wild edge of the crowd demo's island (docs/WILDLIFE.md): a ring of
// meadow and forest between the town and the mountains, with a lake, a farm
// and cottages, and the animals that live there on khy::ai (deer herds, a
// wolf pack, bears, foxes, rabbits, raccoons, a cougar, squirrels, beavers,
// and the farm's sheep, cows, pigs, horses, hens and geese).
//
// Each animal has a day (asleep in its den at its time), needs (hunger,
// thirst, tiredness), feelings (khy/ai/Emotion.h) and a place in the food
// web: wolves hunt deer, foxes hunt rabbits and hens, and what they kill is
// left as a carcass the hunters feed on. Births at dawn keep the numbers up.
// The town's walkers near the edge are "person" actors the wild keeps
// clear of. Everything is pure CPU and deterministic for a seed; the crowd
// renderer (khy::BigCrowdModule) draws the animals as baked bodies, so a
// few hundred cost about what a few hundred townspeople do.

#include "khy/BigCrowd.h"
#include "khy/LifeProfile.h"
#include "khy/ModelAsset.h"
#include "khy/Ragdoll.h"
#include "khy/ai/AiWorld.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace khy_crowd {

// ---------------------------------------------------------------- what lives there (data/wildlife.json)

struct WildSpeciesDef {
    std::string id;     // its khy::ai species ("wolf")
    int count = 0;      // how many at the start (and the number births keep it at)
    int groups = 1;     // herds, packs, sounders: each its own den
    std::string lives;  // forest, lake, far, hills, edge, meadow, farm
    bool burrows = false; // goes underground in its den: asleep there, or bolting into it scared
    float height = 1.0f; // standing, metres (the body is scaled to it)
    float length = 0.0f; // nose to tail, metres ("length"); 0: 1.8 times its height (a four-legged body). Sets the feet on slopes
    std::string model;  // the skinned model, under the packs' folder
    std::vector<std::string> clips;    // files of its clips (globs), beside the model's own
    std::vector<std::string> textures; // colour variants on the model's UVs
    std::array<std::vector<std::string>, khy::kCrowdActions> actions{}; // clip names per crowd action
    std::array<float, khy::kCrowdActions> speeds{};                     // metres a second per moving action
    // Its bones as a limp kill's ragdoll names them ("ragdoll": {"hips", "torso", "shoulders", "neck", "head",
    // "upperLegs", "lowerLegs", "feet" (front left, front right, back left, back right), "tail"}; what it leaves
    // out keeps the Quaternius farm animals' names, khy::QuadrupedBones).
    khy::QuadrupedBones ragdollBones;
    // What it does in rain and storms ("rain": "shelter" | "burrow" | "huddle" | "ignore"; row 32): shelter beds down
    // at its den (the farm's in the barn), burrow the same underground (a burrower's den), huddle lies down where it
    // is, ignore carries on. Left out: burrow for a burrower, shelter for the rest.
    enum class Rain : uint8_t { Shelter, Burrow, Huddle, Ignore };
    Rain rain = Rain::Shelter;
};

struct WildManifest {
    std::string assets = "unity-store"; // the folder under assets/ its paths are in ("assets": "synty" in the shipped one)
    std::vector<WildSpeciesDef> species;
};

// Reads data/wildlife.json (or wildlife_shipped.json): "{forest}" and the like in
// paths become the folders its top-level strings name. Action keys: idle, walk, trot, run, swim, eat, drink,
// sleep, rest (lying down), sit, look, sniff, groom, call, attack, die.
bool loadWildManifest(const std::string& file, WildManifest& out, std::string* error = nullptr);
// Which crowd action a manifest key fills (Count for an unknown key).
khy::CrowdAction wildActionOf(const std::string& key);
// The files under `root` a pattern names ("dir/*.FBX": * within the last part only), sorted.
std::vector<std::string> wildGlob(const std::string& root, const std::string& pattern);
// One clip file of a species: an animation-only FBX (MalberS keeps one file an
// action, polyperfect one file for all), loaded with its bones and clips and
// no mesh. A file with one take and no clip list names the take after the
// file ("Deer Walk"). Throws std::runtime_error like khy::loadModel.
khy::ModelData loadWildClips(const std::string& file);
// The clip names a species' files hold, added after the names the manifest asks for, so a pack that names its clips
// its own way ("Rac_Walk Forward", "Coug_Gallop") still walks, trots, runs and idles: a name holding the action's word,
// going forward first, never a turn, a start, a stop or a step back. The manifest's names stay first.
void addLooseClipNames(std::array<std::vector<std::string>, khy::kCrowdActions>& names, const std::vector<std::string>& clipNames);

// ---------------------------------------------------------------- the ring round the town

struct WildEdge {
    float inner = 190.0f, outer = 620.0f; // metres from the middle: meadow and forest between
    glm::vec2 lake{ 0.0f };
    float lakeRadius = 42.0f;
    glm::vec2 farm{ 0.0f };
    float farmRadius = 60.0f;
    glm::vec2 paddock{ 0.0f };            // the fenced field in the farm
    glm::vec2 paddockSize{ 44.0f, 32.0f };
    float farmYaw = 0.0f;                 // degrees: the farm faces the town
    struct Cottage {
        glm::vec2 pos{ 0.0f };
        float yaw = 0.0f; // faces the town
        // Built from the modular kit (TownKit.h, 7.5 x 5 m, the door to the town), furnished inside (Interiors.h).
    };
    std::vector<Cottage> cottages;
    // The buildings on the edge: the farm's (POLYGON Farm) and the cottages' (no model: the kit's).
    struct Building {
        std::string model;
        glm::vec2 pos{ 0.0f };
        float yaw = 0.0f;   // degrees
        float radius = 6.0f; // kept clear (the AI walks round it)
    };
    std::vector<Building> buildings;
    // Food and shelter for khy::ai places: kind ("deer_den", "berries", "bins", "water", ...) and where.
    struct Spot {
        std::string kind;
        glm::vec2 pos{ 0.0f };
        float radius = 2.0f;
    };
    std::vector<Spot> spots;
    // Grass the grazers eat (x, z, radius): the demo grows terrain.grass on each,
    // and khy::ai has a "grass" place there (eaten out: gone until it grows back).
    std::vector<glm::vec3> meadows;
    // Round things the wild walks round (the lake, the buildings): x, z, radius.
    std::vector<glm::vec3> obstacles;
    // Where each species' groups live: their dens (kind "<id>_den"), per species, per group.
    std::vector<std::vector<glm::vec2>> dens; // parallel to the manifest's species
};

// The ring for a town `townHalf` metres from its middle to its edge: the lake,
// the farm, the cottages, food, water, bins on the town's edge, and a den for
// each group of each species where it lives. `clearOf(x, z)` false keeps a den
// off a spot (water, a cliff): tried a few times, then taken anyway.
WildEdge makeWildEdge(const WildManifest& manifest, float townHalf, uint64_t seed,
                      const std::function<bool(float, float)>& clearOf = {});

// ---------------------------------------------------------------- the animals

class Wildlife {
public:
    struct Settings {
        float density = 1.0f;  // times every species' count
        bool births = true;    // at dawn, up to each species' count again
        bool hunting = true;   // predators kill (off: they chase and give up)
        float carcassSeconds = 180.0f;
        bool drag = true;      // a hunter drags its kill home to its den (its young eat there)
        bool weather = true;   // rain and storms send them to shelter (setWeather; off: they don't notice, as before row 32)
    };
    // The grass under the meadows (khy::ScriptTerrain::graze and grassAt): unset, nothing is eaten.
    struct Grazing {
        std::function<float(float x, float z, float radius, float bite)> bite; // -> how much was eaten
        std::function<float(float x, float z, float radius)> left;             // -> how much stands there
    };
    // One species as the renderer has it: its body (-1: not drawn) and clips.
    struct Kind {
        std::string id;
        int body = -1;
        uint32_t layers = 1;
        std::array<khy::CrowdClipBake, khy::kCrowdActions> clips{};
        int target = 0;            // how many it should have
        int alive = 0, born = 0, killed = 0;
    };
    struct Animal {
        uint32_t id = 0;   // its khy::ai id
        int kind = 0;      // into kinds()
        int group = 0;
        uint8_t layer = 0; // colour variant
        float health = 1.0f;
        bool dead = false;
        float deadFor = 0.0f;
        uint32_t carcass = 0; // its "meat" place once dead
        khy::CrowdAction action = khy::CrowdAction::Idle, from = khy::CrowdAction::Idle;
        float phase = 0.0f, fromPhase = 0.0f, blend = 1.0f;
        glm::vec3 drawn{ 0.0f }; // where it was drawn last (for the camera)
        bool hidden = false;     // underground in its burrow (not drawn)
        uint32_t dragging = 0;   // the kill it is dragging home (its id)
        uint32_t draggedBy = 0;  // dead and being dragged by this one
        float dragFor = 0.0f, grazeClock = 0.0f;
        bool limp = false;       // dead and drawn as a ragdoll (CrowdDemoModule's LimpKills), not by the crowd
        float age = 1.0f;        // 0 newborn .. 1 grown: drawn 45% to full size
        uint32_t mother = 0;     // a young one's mother (its id), followed until it is grown
        float scale() const { return 0.45f + 0.55f * age; }
    };
    // Real seconds a newborn takes to grow up (and to stop following its mother at 0.6 of it).
    static constexpr float kGrowSeconds = 1200.0f;

    Settings& settings() { return m_settings; }
    const Settings& settings() const { return m_settings; }

    // The species, in the manifest's order, with what the renderer baked.
    void setKinds(std::vector<Kind> kinds, const WildManifest& manifest);
    const std::vector<Kind>& kinds() const { return m_kinds; }
    // Ground height at x, z (the island's terrain); unset: y = 0.
    void setGround(std::function<float(float, float)> height) { m_ground = std::move(height); }
    // Where an animal's feet stand: on a slope its body stays level, so it is lowered until the higher end's feet are
    // on the ground and none of them float (the ground under its nose and tail, half its length each way).
    float feetY(const Animal& a, const khy::ai::Agent& agent) const;
    void setGrazing(Grazing grazing) { m_grazing = std::move(grazing); }
    float grassEaten() const { return m_eaten; } // tufts' worth, since populate
    int meadowsOpen() const;                     // meadows with grass left to eat

    // The weather now: `rain` 0..1 (khy::WeatherState::rainFall), `storm` thunder or a gale. Heavy rain (0.35 and
    // up) or a storm sends them to shelter (each species as its "rain" says) until it is down to a drizzle (under
    // 0.2) with no storm; a starving one still goes out to eat, a hunter with prey in reach still hunts, and
    // anything that frightens it still makes it run. Before populate is fine (it is kept).
    void setWeather(float rain, bool storm);
    bool sheltering() const { return m_rainFelt > 0.0f; }
    // The rain as the animals feel it (0 dry or a drizzle, 0.75 rain, 1 a storm): their "rain" input.
    float rainFelt() const { return m_rainFelt; }

    // Everyone at their dens, the places and obstacles of the ring in the AI.
    void populate(const WildEdge& edge, uint64_t seed, float hour);
    void clear();
    size_t size() const { return m_animals.size(); }
    const std::vector<Animal>& animals() const { return m_animals; }
    khy::ai::AiWorld& ai() { return m_ai; }
    const khy::ai::AiWorld& ai() const { return m_ai; }

    // `dt` real seconds at `hour` o'clock; `people` are walkers near the
    // edge (feet), seen by the wild as people.
    void step(float dt, float hour, const std::vector<glm::vec3>& people);
    // Appends every animal to the crowd's people (CrowdTown::write's list); a limp one is drawn by its ragdoll instead.
    void write(std::vector<khy::CrowdAgentGpu>& out) const;
    // A dead one drawn as a ragdoll from now on (on), or by the crowd again (off).
    void setLimp(size_t animal, bool on) {
        if (animal < m_animals.size()) m_animals[animal].limp = on && m_animals[animal].dead;
    }
    // Its species, as the manifest has it (height, model, ragdoll bones).
    const WildSpeciesDef* def(size_t kind) const { return kind < m_defs.size() ? &m_defs[kind] : nullptr; }

    // What it is, how it feels, what it's doing and why (the follow panel).
    std::vector<std::string> describe(size_t animal) const;
    std::string name(size_t animal) const;
    // Its card (khy/LifeProfile.h, row 31b), from the sim as it is now: species, age (young and how grown, or grown),
    // its den, what it's doing, its day, its needs (hunger, thirst, tiredness) and its mood (khy/ai/Emotion.h).
    // A dead one's card has no needs (and isn't complete); an empty card past the last animal.
    khy::LifeProfile profile(size_t animal) const;
    // Per species: "Deer 22 (3 asleep), 2 killed, 4 born".
    std::vector<std::string> census() const;
    // The last things that happened ("19:42 the wolves killed a deer by the lake").
    const std::deque<std::string>& chronicle() const { return m_chronicle; }
    uint64_t stateHash() const;
    // A test's kill (KHY_WILD_KILL, row 30 films): animal i dies as a hunt's prey does, by no one (no hunter drags it).
    // false: no such animal, or already dead.
    bool killForTest(size_t i);

private:
    void spawn(int kind, int group, const glm::vec3& at, bool young, float age = 1.0f);
    void mind(Animal& young, float dt); // a young one keeps to its mother
    void kill(size_t animal, int byKind);
    void animate(Animal& a, const khy::ai::Agent& agent, float dt);
    khy::CrowdAction pick(const Kind& k, const khy::ai::Agent& agent, float speed) const;
    void note(const std::string& line);
    void drag(Animal& a, float dt);
    void graze(float dt);
    std::string labelOf(int kind) const; // lower case, for the chronicle
    glm::vec3 ground(glm::vec2 p) const;
    int kindOf(uint32_t aiId) const;
    size_t indexOf(uint32_t aiId) const;

    khy::ai::AiWorld m_ai{ 1 };
    Settings m_settings;
    std::vector<Kind> m_kinds;
    std::vector<WildSpeciesDef> m_defs;
    std::vector<Animal> m_animals;
    std::vector<std::vector<glm::vec2>> m_dens;
    std::function<float(float, float)> m_ground;
    WildEdge m_edge;
    std::deque<std::string> m_chronicle;
    std::vector<uint32_t> m_people; // actor ids of the walkers' stand-ins
    std::vector<glm::vec3> m_peopleAt;
    uint64_t m_rng = 1;
    uint32_t m_nextId = 1;
    float m_hour = 12.0f;
    float m_lastHour = 12.0f;
    Grazing m_grazing;
    float m_eaten = 0.0f, m_meadowClock = 0.0f;
    float m_rainFelt = 0.0f; // setWeather's: what every animal's "rain" input holds
    struct Meadow {
        glm::vec3 at{ 0.0f }; // x, z, radius
        uint32_t place = 0;   // its "grass" place while it has grass
        float full = -1.0f;   // how much stood there at first (-1: not measured yet)
    };
    std::vector<Meadow> m_meadows;
};

} // namespace khy_crowd
