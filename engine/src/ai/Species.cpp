// Credit: original (task 60: no source found in the code, docs or notes, so written here): the animal species rules are our own.

#include "khy/ai/AiWorld.h"

#include "khy/DataFile.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace khy::ai {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

UtilityAction action(std::string name, std::string behavior, float weight, std::vector<Consideration> cs, float momentum = 0.15f) {
    UtilityAction a;
    a.name = std::move(name);
    a.behavior = std::move(behavior);
    a.weight = weight;
    a.considerations = std::move(cs);
    a.momentum = momentum;
    return a;
}

} // namespace

const char* attitudeName(Attitude a) {
    switch (a) {
    case Attitude::Ignore: return "ignore";
    case Attitude::Friendly: return "friendly";
    case Attitude::Curious: return "curious";
    case Attitude::Fear: return "fear";
    case Attitude::Hostile: return "hostile";
    case Attitude::Hunt: return "hunt";
    }
    return "ignore";
}

bool attitudeFromName(const std::string& nameIn, Attitude& out) {
    const std::string name = lower(nameIn);
    for (Attitude a : { Attitude::Ignore, Attitude::Friendly, Attitude::Curious, Attitude::Fear, Attitude::Hostile, Attitude::Hunt }) {
        if (name == attitudeName(a)) {
            out = a;
            return true;
        }
    }
    return false;
}

const char* orderKindName(Order::Kind k) {
    switch (k) {
    case Order::Kind::None: return "none";
    case Order::Kind::MoveTo: return "moveto";
    case Order::Kind::Follow: return "follow";
    case Order::Kind::Attack: return "attack";
    case Order::Kind::Hold: return "hold";
    case Order::Kind::Flee: return "flee";
    case Order::Kind::Interact: return "interact";
    }
    return "none";
}

bool orderKindFromName(const std::string& nameIn, Order::Kind& out) {
    const std::string name = lower(nameIn);
    for (Order::Kind k : { Order::Kind::None, Order::Kind::MoveTo, Order::Kind::Follow, Order::Kind::Attack, Order::Kind::Hold,
                           Order::Kind::Flee, Order::Kind::Interact }) {
        if (name == orderKindName(k)) {
            out = k;
            return true;
        }
    }
    return false;
}

const char* activityName(Activity a) {
    switch (a) {
    case Activity::Always: return "always";
    case Activity::Day: return "day";
    case Activity::Night: return "night";
    case Activity::Twilight: return "twilight";
    }
    return "always";
}

bool activityFromName(const std::string& nameIn, Activity& out) {
    const std::string name = lower(nameIn);
    for (Activity a : { Activity::Always, Activity::Day, Activity::Night, Activity::Twilight }) {
        if (name == activityName(a)) {
            out = a;
            return true;
        }
    }
    // Biologists' words too.
    if (name == "diurnal") out = Activity::Day;
    else if (name == "nocturnal") out = Activity::Night;
    else if (name == "crepuscular") out = Activity::Twilight;
    else if (name == "cathemeral") out = Activity::Always;
    else return false;
    return true;
}

namespace {

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 1 at `centre` o'clock, fading over about `width` hours either side (round the clock).
float bell(float hour, float centre, float width) {
    float d = std::fabs(hour - centre);
    d = std::min(d, 24.0f - d);
    return std::exp(-(d / width) * (d / width));
}

} // namespace

float activityAwake(Activity a, float hourIn) {
    float hour = std::fmod(hourIn, 24.0f);
    if (hour < 0.0f) hour += 24.0f;
    const float day = smooth(5.5f, 7.0f, hour) * (1.0f - smooth(19.5f, 21.0f, hour));
    switch (a) {
    case Activity::Always: return 1.0f;
    case Activity::Day: return day;
    case Activity::Night: return 1.0f - smooth(6.5f, 8.0f, hour) * (1.0f - smooth(18.0f, 19.5f, hour));
    case Activity::Twilight: return std::clamp(std::max({ bell(hour, 6.0f, 2.0f), bell(hour, 19.5f, 2.5f), 0.45f * (1.0f - day) }), 0.0f, 1.0f);
    }
    return 1.0f;
}

const char* eventKindName(AiEvent::Kind k) {
    switch (k) {
    case AiEvent::Kind::Spotted: return "Spotted";
    case AiEvent::Kind::Lost: return "Lost";
    case AiEvent::Kind::Heard: return "Heard";
    case AiEvent::Kind::Scared: return "Scared";
    case AiEvent::Kind::Calmed: return "Calmed";
    case AiEvent::Kind::Attack: return "Attack";
    case AiEvent::Kind::Arrived: return "Arrived";
    case AiEvent::Kind::ActionChanged: return "ActionChanged";
    case AiEvent::Kind::Crossing: return "Crossing";
    case AiEvent::Kind::Landed: return "Landed";
    case AiEvent::Kind::Called: return "Called";
    }
    return "Spotted";
}

std::vector<UtilityAction> defaultActions(const Species& s) {
    const Curve on = Curve::step(0.5f);
    std::vector<UtilityAction> out{
        // Orders beat everything the agent wants by itself.
        action("order_moveto", "goto", 3.0f, { { "order_moveto", on } }),
        action("order_follow", "follow", 3.0f, { { "order_follow", on } }),
        action("order_attack", "attack", 3.0f, { { "order_attack", on } }),
        action("order_hold", "hold", 3.0f, { { "order_hold", on } }),
        action("order_flee", "flee", 3.0f, { { "order_flee", on } }),
        action("order_interact", "interact", 3.0f, { { "order_interact", on } }),
        // Survival: running from what it fears and fighting what it hates
        // outrank eating and wandering.
        action("flee", "flee", 2.0f, { { "fear", Curve::logistic(0.3f, 12.0f) } }, 0.35f),
        action("fight", "fight", 1.8f, { { "hostile", Curve::logistic(0.3f, 12.0f) } }, 0.3f),
    };
    if (!s.hunts.empty())
        out.push_back(action("hunt", "hunt", 1.5f, { { "prey", Curve::logistic(0.25f, 12.0f) }, { "hunger", Curve::linear(0.7f, 0.3f) } }, 0.3f));
    out.push_back(action("investigate", "investigate", 0.9f, { { "curious", Curve::logistic(0.3f, 10.0f) }, { "fear", Curve::inverse() } }));
    out.push_back(action("watch", "watch", 0.7f, { { "alert", Curve::linear() } }));
    if (!s.eats.empty())
        out.push_back(action("graze", "graze", 1.0f, { { "hunger", Curve::logistic(0.45f, 10.0f) }, { "food", Curve::step(0.5f) } }, 0.4f));
    if (!s.drinks.empty())
        out.push_back(action("drink", "drink", 1.0f, { { "thirst", Curve::logistic(0.5f, 10.0f) }, { "water", Curve::step(0.5f) } }, 0.4f));
    out.push_back(action("rest", "rest", 0.9f, { { "tiredness", Curve::logistic(0.7f, 12.0f) } }, 0.5f));
    if (s.flocks) out.push_back(action("regroup", "regroup", 0.6f, { { "alone", Curve::linear() } }));
    // Its day: asleep when its time is over (beats eating and wandering, not running for its life),
    // unless it is starving: hunger gets a hunter up to hunt in the day, a deer up to graze at night.
    if (s.activity != Activity::Always)
        out.push_back(action("sleep", "sleep", 1.6f, { { "awake", Curve::logistic(0.35f, 12.0f, true) }, { "hunger", Curve::logistic(0.85f, 16.0f, true) } }, 0.5f));
    if (s.plays) {
        UtilityAction play = action("play", "play", 0.8f, { { "feel_play", Curve::logistic(0.45f, 10.0f) } }, 0.3f);
        play.cooldown = 15.0f;
        out.push_back(play);
    }
    if (s.callLoudness > 0.0f) {
        UtilityAction call = action("call", "call", 1.2f, { { "call_urge", Curve::logistic(0.5f, 12.0f) } }, 0.5f);
        call.cooldown = 30.0f;
        out.push_back(call);
    }
    out.push_back(action("wander", "wander", 0.35f, { { "restless", Curve::linear() } }));
    out.push_back(action("idle", "idle", 0.3f, { { "restless", Curve::inverse() } }));
    return out;
}

std::vector<Species> builtinSpecies() {
    std::vector<Species> out;
    auto add = [&](Species s) { out.push_back(std::move(s)); };
    {
        Species s;
        s.id = "sheep";
        s.label = "Sheep";
        s.walkSpeed = 1.1f;
        s.runSpeed = 5.5f;
        s.radius = 0.45f;
        s.senses.sightRange = 22.0f;
        s.senses.fovDegrees = 300.0f;
        s.senses.hearing = 1.2f;
        s.temperament = { 0.15f, 0.35f, 0.0f, 0.95f };
        s.fears = { "dog", "fox", "wolf" };
        s.friends = { "farmer" };
        s.flocks = true;
        s.flockRadius = 7.0f;
        s.fearDistance = 14.0f;
        s.scent = 0.0f;
        add(s);
    }
    {
        Species s;
        s.id = "cow";
        s.label = "Cow";
        s.walkSpeed = 1.0f;
        s.runSpeed = 4.0f;
        s.acceleration = 4.0f;
        s.turnRate = 150.0f;
        s.radius = 0.8f;
        s.senses.fovDegrees = 300.0f;
        s.temperament = { 0.55f, 0.75f, 0.1f, 0.7f };
        s.fears = { "wolf" };
        s.flocks = true;
        s.flockRadius = 9.0f;
        s.flock.separationDistance = 1.5f;
        s.fearDistance = 8.0f;
        s.investigateDistance = 2.5f;
        s.scent = 0.0f;
        add(s);
    }
    {
        Species s;
        s.id = "pig";
        s.label = "Pig";
        s.walkSpeed = 0.9f;
        s.runSpeed = 3.5f;
        s.radius = 0.5f;
        s.senses.fovDegrees = 250.0f;
        s.senses.smell = 2.5f;
        s.temperament = { 0.4f, 0.65f, 0.05f, 0.4f };
        s.fears = { "dog", "wolf" };
        s.eats = { "grain", "grass" };
        s.fearDistance = 8.0f;
        s.scent = 0.0f;
        add(s);
    }
    {
        Species s;
        s.id = "chicken";
        s.label = "Chicken";
        s.walkSpeed = 0.8f;
        s.runSpeed = 3.2f;
        s.acceleration = 14.0f;
        s.turnRate = 720.0f;
        s.radius = 0.2f;
        s.senses.sightRange = 12.0f;
        s.senses.fovDegrees = 300.0f;
        s.temperament = { 0.05f, 0.3f, 0.0f, 0.6f };
        s.fears = { "dog", "fox", "cat", "wolf" };
        s.eats = { "grain" };
        s.flocks = true;
        s.flockRadius = 4.0f;
        s.flock.separationDistance = 0.3f;
        s.fearDistance = 6.0f;
        s.homeRadius = 12.0f;
        s.scent = 0.0f;
        s.footstepsWalk = 0.5f;
        s.footstepsRun = 2.0f;
        add(s);
    }
    {
        Species s;
        s.id = "horse";
        s.label = "Horse";
        s.walkSpeed = 1.6f;
        s.runSpeed = 8.0f;
        s.acceleration = 5.0f;
        s.turnRate = 180.0f;
        s.radius = 0.9f;
        s.senses.sightRange = 30.0f;
        s.senses.fovDegrees = 340.0f;
        s.temperament = { 0.35f, 0.5f, 0.1f, 0.7f };
        s.fears = { "dog", "wolf" };
        s.flocks = true;
        s.flockRadius = 12.0f;
        s.flock.separationDistance = 2.0f;
        s.fearDistance = 12.0f;
        s.scent = 0.0f;
        add(s);
    }
    {
        Species s;
        s.id = "goose";
        s.label = "Goose";
        s.walkSpeed = 0.9f;
        s.runSpeed = 2.8f;
        s.radius = 0.3f;
        s.senses.sightRange = 16.0f;
        s.temperament = { 0.8f, 0.3f, 0.85f, 0.7f };
        s.hostileTo = { "dog", "fox", "cat" };
        s.flocks = true;
        s.flockRadius = 5.0f;
        s.fearDistance = 7.0f; // how far it chases before giving up
        s.attackRange = 0.8f;
        s.attackCooldown = 1.0f;
        s.homeRadius = 15.0f;
        s.scent = 0.0f;
        add(s);
    }
    {
        Species s;
        s.id = "cat";
        s.label = "Cat";
        s.walkSpeed = 1.0f;
        s.runSpeed = 6.0f;
        s.acceleration = 16.0f;
        s.turnRate = 720.0f;
        s.radius = 0.25f;
        s.senses.fovDegrees = 200.0f;
        s.senses.smell = 1.5f;
        s.senses.hearing = 1.5f;
        s.temperament = { 0.3f, 0.8f, 0.2f, 0.0f };
        s.fears = { "dog", "fox" };
        s.hunts = { "mouse" };
        s.eats = { "milk" };
        s.fearDistance = 10.0f;
        s.homeRadius = 30.0f;
        s.footstepsWalk = 0.3f;
        s.footstepsRun = 1.0f;
        add(s);
    }
    {
        Species s;
        s.id = "dog";
        s.label = "Dog";
        s.walkSpeed = 1.5f;
        s.runSpeed = 7.0f;
        s.acceleration = 14.0f;
        s.turnRate = 540.0f;
        s.radius = 0.35f;
        s.senses.sightRange = 25.0f;
        s.senses.fovDegrees = 240.0f;
        s.senses.smell = 3.0f;
        s.senses.hearing = 1.5f;
        s.temperament = { 0.8f, 0.7f, 0.4f, 0.5f };
        s.friends = { "farmer" };
        s.hostileTo = { "fox", "wolf" };
        s.eats = { "dogfood" };
        s.footstepsWalk = 1.5f;
        s.footstepsRun = 6.0f;
        add(s);
    }
    {
        Species s;
        s.id = "fox";
        s.label = "Fox";
        s.walkSpeed = 1.2f;
        s.runSpeed = 7.0f;
        s.acceleration = 14.0f;
        s.turnRate = 540.0f;
        s.radius = 0.3f;
        s.senses.sightRange = 25.0f;
        s.senses.smell = 3.0f;
        s.senses.hearing = 1.5f;
        s.temperament = { 0.4f, 0.5f, 0.3f, 0.0f };
        s.fears = { "dog", "farmer", "wolf" };
        s.hunts = { "chicken" };
        s.eats = {};
        s.fearDistance = 18.0f;
        s.homeRadius = 60.0f;
        s.footstepsWalk = 0.6f;
        s.footstepsRun = 2.5f;
        add(s);
    }
    {
        Species s;
        s.id = "farmer";
        s.label = "Farmer";
        s.walkSpeed = 1.4f;
        s.runSpeed = 5.0f;
        s.radius = 0.35f;
        s.senses.sightRange = 30.0f;
        s.senses.fovDegrees = 180.0f;
        s.senses.smell = 0.0f;
        s.temperament = { 0.9f, 0.3f, 0.3f, 0.2f };
        s.friends = { "dog", "sheep", "cow", "pig", "chicken", "horse", "cat" };
        s.hostileTo = { "fox" };
        s.eats = {};
        s.drinks = {};
        s.needs = { { "tiredness", 1.0f / 900.0f, 0.1f } };
        s.footstepsWalk = 2.0f;
        s.footstepsRun = 6.0f;
        add(s);
    }
    return out;
}

// ---------------------------------------------------------------------------
// JSON / YAML

namespace {

template <typename T>
void get(const nlohmann::json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return;
    // Numbers in any spelling: YAML keeps "0.900000", "9e-1" or "-.5" as text (khy/DataFile.h, task 160).
    if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) out = datafile::as<T>(*it);
    else out = it->get<T>();
}

bool curveFromJson(const nlohmann::json& j, Curve& c, std::string* error) try {
    std::string kind = "linear";
    get(j, "curve", kind);
    if (!curveKindFromName(kind, c.kind)) {
        if (error) *error = "unknown curve \"" + kind + "\" (linear, inverse, quadratic, logistic, logit, step, constant)";
        return false;
    }
    if (lower(kind) == "inverse") c.invert = true;
    if (c.kind == Curve::Kind::Logistic) c = Curve::logistic();
    if (c.kind == Curve::Kind::Step) c = Curve::step();
    if (c.kind == Curve::Kind::Quadratic) c = Curve::quadratic();
    get(j, "m", c.m);
    get(j, "steepness", c.m);
    get(j, "slope", c.m);
    get(j, "k", c.k);
    get(j, "exponent", c.k);
    get(j, "c", c.c);
    get(j, "mid", c.c);
    get(j, "threshold", c.c);
    get(j, "b", c.b);
    get(j, "value", c.b);
    get(j, "invert", c.invert);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

nlohmann::json curveToJson(const Curve& c) {
    return { { "curve", curveKindName(c.kind) }, { "m", c.m }, { "k", c.k }, { "c", c.c }, { "b", c.b }, { "invert", c.invert } };
}

} // namespace

std::vector<Species> forestSpecies() {
    std::vector<Species> out;
    // A species with the senses and temperament given (boldness, curiosity, aggression, sociability).
    auto base = [](const char* id, const char* label, float walk, float run, float radius, Temperament t, Activity day) {
        Species s;
        s.id = id;
        s.label = label;
        s.walkSpeed = walk;
        s.runSpeed = run;
        s.radius = radius;
        s.temperament = t;
        s.activity = day;
        s.homeRadius = 80.0f;
        s.sleepsAt = { std::string(id) + "_den" };
        return s;
    };
    const std::vector<std::string> people{ "person", "farmer", "dog" };
    auto plus = [](std::vector<std::string> a, std::initializer_list<const char*> more) {
        for (const char* m : more) a.emplace_back(m);
        return a;
    };
    {
        Species s = base("deer", "Deer", 1.3f, 9.0f, 0.5f, { 0.15f, 0.35f, 0.05f, 0.85f }, Activity::Day);
        s.senses.sightRange = 40.0f;
        s.senses.fovDegrees = 310.0f;
        s.senses.hearing = 1.8f;
        s.senses.smell = 2.0f;
        s.fears = plus(people, { "wolf", "bear", "cougar" });
        s.eats = { "grass" };
        s.flocks = true;
        s.flockRadius = 8.0f;
        s.fearDistance = 45.0f;
        s.scent = 0.6f;
        s.homeRadius = 120.0f;
        out.push_back(s);
    }
    {
        Species s = base("moose", "Moose", 1.2f, 7.0f, 0.9f, { 0.6f, 0.2f, 0.45f, 0.1f }, Activity::Twilight);
        s.senses.sightRange = 25.0f;
        s.senses.hearing = 2.0f;
        s.senses.smell = 2.5f;
        s.fears = { "bear", "person" };
        s.hostileTo = { "wolf", "dog" };
        s.eats = { "grass", "water_plants" };
        s.fearDistance = 25.0f;
        s.attackRange = 1.6f;
        s.callLoudness = 300.0f; // the bull's grunt and bugle
        s.homeRadius = 140.0f;
        out.push_back(s);
    }
    {
        Species s = base("boar", "Wild boar", 1.0f, 7.5f, 0.5f, { 0.45f, 0.4f, 0.55f, 0.75f }, Activity::Night);
        s.senses.sightRange = 15.0f;
        s.senses.smell = 3.5f;
        s.senses.hearing = 1.5f;
        s.fears = plus(people, { "bear" });
        s.hostileTo = { "wolf", "fox" };
        s.eats = { "grass", "roots", "bins" };
        s.flocks = true; // a sounder
        s.flockRadius = 6.0f;
        s.fearDistance = 20.0f;
        s.plays = true;   // the piglets
        s.homeRadius = 100.0f;
        out.push_back(s);
    }
    {
        Species s = base("wolf", "Wolf", 1.6f, 10.0f, 0.45f, { 0.55f, 0.45f, 0.4f, 0.9f }, Activity::Twilight);
        s.senses.sightRange = 45.0f;
        s.senses.smell = 4.0f;
        s.senses.hearing = 2.5f;
        s.fears = { "person", "farmer", "bear" };
        s.hunts = { "deer", "rabbit", "boar", "sheep" };
        s.hostileTo = { "cougar", "fox", "dog" };
        s.eats = { "meat" };
        s.flocks = true; // the pack
        s.flockRadius = 10.0f;
        s.fearDistance = 35.0f;
        s.plays = true;
        s.callLoudness = 800.0f; // a howl carries
        s.callsAtDusk = true;
        s.attackRange = 1.0f;
        s.homeRadius = 220.0f;
        s.scent = 1.2f;
        out.push_back(s);
    }
    {
        Species s = base("bear", "Brown bear", 1.1f, 9.0f, 0.9f, { 0.85f, 0.5f, 0.55f, 0.0f }, Activity::Twilight);
        s.senses.sightRange = 25.0f;
        s.senses.smell = 5.0f;
        s.senses.hearing = 1.6f;
        s.fears = { "person" };
        s.hostileTo = { "wolf", "cougar", "dog" };
        s.hunts = { "deer" };
        s.eats = { "berries", "fish", "meat", "bins" };
        s.fearDistance = 20.0f;
        s.attackRange = 1.4f;
        s.attackCooldown = 2.0f;
        s.callLoudness = 120.0f; // a roar
        s.homeRadius = 200.0f;
        s.needs = { { "hunger", 1.0f / 200.0f, 0.4f }, { "thirst", 1.0f / 400.0f, 0.2f }, { "tiredness", 1.0f / 500.0f, 0.1f } };
        out.push_back(s);
    }
    {
        Species s = base("fox", "Fox", 1.2f, 9.5f, 0.3f, { 0.4f, 0.6f, 0.3f, 0.1f }, Activity::Night);
        s.senses.sightRange = 25.0f;
        s.senses.smell = 3.0f;
        s.senses.hearing = 2.2f;
        s.fears = plus(people, { "wolf", "bear", "cougar" });
        s.hunts = { "rabbit", "chicken", "squirrel" };
        s.eats = { "meat", "berries", "bins" };
        s.fearDistance = 22.0f;
        s.plays = true;
        s.callLoudness = 150.0f; // the vixen's scream
        s.footstepsWalk = 0.6f;
        s.footstepsRun = 2.5f;
        s.homeRadius = 120.0f;
        out.push_back(s);
    }
    {
        Species s = base("rabbit", "Rabbit", 0.8f, 8.0f, 0.2f, { 0.05f, 0.25f, 0.0f, 0.6f }, Activity::Twilight);
        s.senses.sightRange = 30.0f;
        s.senses.fovDegrees = 350.0f;
        s.senses.hearing = 2.5f;
        s.fears = plus(people, { "fox", "wolf", "cougar", "raccoon", "cat" });
        s.eats = { "grass" };
        s.flocks = true;
        s.flockRadius = 5.0f;
        s.fearDistance = 18.0f;
        s.plays = true;
        s.scent = 0.4f;
        s.homeRadius = 40.0f;
        s.footstepsWalk = 0.3f;
        s.footstepsRun = 1.0f;
        out.push_back(s);
    }
    {
        Species s = base("raccoon", "Raccoon", 0.9f, 5.5f, 0.3f, { 0.5f, 0.9f, 0.25f, 0.2f }, Activity::Night);
        s.senses.sightRange = 15.0f;
        s.senses.smell = 3.0f;
        s.fears = plus(people, { "wolf", "bear", "cougar", "fox" });
        s.eats = { "bins", "berries", "fish" };
        s.fearDistance = 15.0f;
        s.plays = true;
        s.homeRadius = 160.0f;
        out.push_back(s);
    }
    {
        Species s = base("cougar", "Cougar", 1.1f, 11.0f, 0.5f, { 0.7f, 0.3f, 0.5f, 0.0f }, Activity::Twilight);
        s.senses.sightRange = 50.0f;
        s.senses.hearing = 2.0f;
        s.senses.smell = 1.5f;
        s.fears = { "person", "farmer", "bear" };
        s.hunts = { "deer", "rabbit", "boar", "raccoon" };
        s.hostileTo = { "wolf" };
        s.eats = { "meat" };
        s.fearDistance = 30.0f;
        s.callLoudness = 250.0f;
        s.scent = 0.3f;   // stalks
        s.footstepsWalk = 0.4f;
        s.footstepsRun = 2.0f;
        s.homeRadius = 260.0f;
        out.push_back(s);
    }
    {
        Species s = base("squirrel", "Squirrel", 0.9f, 6.0f, 0.15f, { 0.25f, 0.6f, 0.05f, 0.3f }, Activity::Day);
        s.senses.sightRange = 20.0f;
        s.fears = plus(people, { "fox", "cat", "cougar", "raccoon" });
        s.eats = { "nuts", "grass" };
        s.drinks = { "water" };
        s.fearDistance = 10.0f;
        s.plays = true;
        s.homeRadius = 30.0f;
        s.scent = 0.2f;
        s.footstepsWalk = 0.2f;
        s.footstepsRun = 0.6f;
        out.push_back(s);
    }
    {
        Species s = base("beaver", "Beaver", 0.7f, 3.5f, 0.35f, { 0.3f, 0.3f, 0.1f, 0.5f }, Activity::Night);
        s.fears = plus(people, { "wolf", "bear", "cougar" });
        s.eats = { "water_plants", "leaves" };
        s.flocks = true;
        s.flockRadius = 8.0f;
        s.fearDistance = 15.0f;
        s.homeRadius = 50.0f;
        out.push_back(s);
    }
    {
        // A walker on the edge (an actor the game moves): what the wild keeps clear of.
        Species s = base("person", "Person", 1.3f, 3.5f, 0.35f, { 0.6f, 0.4f, 0.0f, 0.6f }, Activity::Always);
        s.sleepsAt.clear();
        s.eats.clear();
        s.drinks.clear();
        s.scent = 1.0f;
        out.push_back(s);
    }
    return out;
}

bool speciesFromJson(const nlohmann::json& j, Species& s, std::string* error) {
    if (!j.is_object()) {
        if (error) *error = "a species must be an object";
        return false;
    }
    try {
        get(j, "id", s.id);
        if (s.id.empty()) {
            if (error) *error = "a species needs an \"id\"";
            return false;
        }
        get(j, "label", s.label);
        if (s.label.empty()) s.label = s.id;
        get(j, "walkSpeed", s.walkSpeed);
        get(j, "runSpeed", s.runSpeed);
        get(j, "acceleration", s.acceleration);
        get(j, "turnRate", s.turnRate);
        get(j, "jumpSpeed", s.jumpSpeed);
        get(j, "climbSpeed", s.climbSpeed);
        get(j, "radius", s.radius);
        if (auto it = j.find("senses"); it != j.end() && it->is_object()) {
            const nlohmann::json& se = *it;
            get(se, "sightRange", s.senses.sightRange);
            get(se, "fov", s.senses.fovDegrees);
            get(se, "fovDegrees", s.senses.fovDegrees);
            get(se, "touchRange", s.senses.touchRange);
            get(se, "hearing", s.senses.hearing);
            get(se, "smell", s.senses.smell);
            get(se, "awarenessGain", s.senses.awarenessGain);
            get(se, "awarenessDecay", s.senses.awarenessDecay);
            get(se, "memorySeconds", s.senses.memorySeconds);
            get(se, "eyeHeight", s.senses.eyeHeight);
        }
        if (auto it = j.find("temperament"); it != j.end() && it->is_object()) {
            get(*it, "boldness", s.temperament.boldness);
            get(*it, "curiosity", s.temperament.curiosity);
            get(*it, "aggression", s.temperament.aggression);
            get(*it, "sociability", s.temperament.sociability);
        }
        get(j, "fears", s.fears);
        get(j, "hunts", s.hunts);
        get(j, "friends", s.friends);
        get(j, "hostileTo", s.hostileTo);
        get(j, "eats", s.eats);
        get(j, "drinks", s.drinks);
        get(j, "fearDistance", s.fearDistance);
        get(j, "investigateDistance", s.investigateDistance);
        get(j, "attackRange", s.attackRange);
        get(j, "attackCooldown", s.attackCooldown);
        get(j, "homeRadius", s.homeRadius);
        get(j, "flocks", s.flocks);
        get(j, "flockRadius", s.flockRadius);
        if (auto it = j.find("flock"); it != j.end() && it->is_object()) {
            get(*it, "separation", s.flock.separation);
            get(*it, "alignment", s.flock.alignment);
            get(*it, "cohesion", s.flock.cohesion);
            get(*it, "separationDistance", s.flock.separationDistance);
        }
        get(j, "footstepsWalk", s.footstepsWalk);
        get(j, "footstepsRun", s.footstepsRun);
        get(j, "scent", s.scent);
        if (auto it = j.find("activity"); it != j.end() && it->is_string()) {
            if (!activityFromName(it->get<std::string>(), s.activity)) {
                if (error) *error = "unknown activity \"" + it->get<std::string>() + "\" (always, day, night or twilight)";
                return false;
            }
        }
        get(j, "sleepsAt", s.sleepsAt);
        get(j, "plays", s.plays);
        get(j, "callLoudness", s.callLoudness);
        get(j, "callsAtDusk", s.callsAtDusk);
        if (auto it = j.find("needs"); it != j.end() && it->is_array()) {
            s.needs.clear();
            for (const nlohmann::json& n : *it) {
                NeedDef d;
                get(n, "name", d.name);
                get(n, "perSecond", d.perSecond);
                get(n, "start", d.start);
                if (d.name.empty()) {
                    if (error) *error = "a need needs a \"name\"";
                    return false;
                }
                s.needs.push_back(d);
            }
        }
        if (auto it = j.find("actions"); it != j.end() && it->is_array()) {
            s.actions.clear();
            for (const nlohmann::json& a : *it) {
                UtilityAction ua;
                get(a, "name", ua.name);
                get(a, "behavior", ua.behavior);
                get(a, "weight", ua.weight);
                get(a, "momentum", ua.momentum);
                get(a, "cooldown", ua.cooldown);
                if (ua.name.empty()) {
                    if (error) *error = "an action needs a \"name\"";
                    return false;
                }
                if (auto ct = a.find("considerations"); ct != a.end() && ct->is_array()) {
                    for (const nlohmann::json& c : *ct) {
                        Consideration con;
                        get(c, "input", con.input);
                        if (!curveFromJson(c, con.curve, error)) return false;
                        ua.considerations.push_back(con);
                    }
                }
                s.actions.push_back(std::move(ua));
            }
        }
    } catch (const datafile::BadValue& bad) {
        if (error) *error = std::string("species \"") + s.id + "\": " + datafile::describe(bad, j); // names the key ("/senses/sightRange")
        return false;
    } catch (const nlohmann::json::exception& e) {
        if (error) *error = std::string("species \"") + s.id + "\": " + e.what();
        return false;
    }
    return true;
}

nlohmann::json speciesToJson(const Species& s) {
    nlohmann::json j;
    j["id"] = s.id;
    j["label"] = s.label;
    j["walkSpeed"] = s.walkSpeed;
    j["runSpeed"] = s.runSpeed;
    j["acceleration"] = s.acceleration;
    j["turnRate"] = s.turnRate;
    j["jumpSpeed"] = s.jumpSpeed;
    j["climbSpeed"] = s.climbSpeed;
    j["radius"] = s.radius;
    j["senses"] = { { "sightRange", s.senses.sightRange }, { "fov", s.senses.fovDegrees }, { "touchRange", s.senses.touchRange },
                    { "hearing", s.senses.hearing }, { "smell", s.senses.smell }, { "awarenessGain", s.senses.awarenessGain },
                    { "awarenessDecay", s.senses.awarenessDecay }, { "memorySeconds", s.senses.memorySeconds },
                    { "eyeHeight", s.senses.eyeHeight } };
    j["temperament"] = { { "boldness", s.temperament.boldness }, { "curiosity", s.temperament.curiosity },
                         { "aggression", s.temperament.aggression }, { "sociability", s.temperament.sociability } };
    j["fears"] = s.fears;
    j["hunts"] = s.hunts;
    j["friends"] = s.friends;
    j["hostileTo"] = s.hostileTo;
    j["eats"] = s.eats;
    j["drinks"] = s.drinks;
    j["fearDistance"] = s.fearDistance;
    j["investigateDistance"] = s.investigateDistance;
    j["attackRange"] = s.attackRange;
    j["attackCooldown"] = s.attackCooldown;
    j["homeRadius"] = s.homeRadius;
    j["flocks"] = s.flocks;
    j["flockRadius"] = s.flockRadius;
    j["flock"] = { { "separation", s.flock.separation }, { "alignment", s.flock.alignment }, { "cohesion", s.flock.cohesion },
                   { "separationDistance", s.flock.separationDistance } };
    j["footstepsWalk"] = s.footstepsWalk;
    j["footstepsRun"] = s.footstepsRun;
    j["scent"] = s.scent;
    j["activity"] = activityName(s.activity);
    j["sleepsAt"] = s.sleepsAt;
    j["plays"] = s.plays;
    j["callLoudness"] = s.callLoudness;
    j["callsAtDusk"] = s.callsAtDusk;
    j["needs"] = nlohmann::json::array();
    for (const NeedDef& n : s.needs) j["needs"].push_back({ { "name", n.name }, { "perSecond", n.perSecond }, { "start", n.start } });
    j["actions"] = nlohmann::json::array();
    for (const UtilityAction& a : s.actions) {
        nlohmann::json ja = { { "name", a.name }, { "behavior", a.behavior }, { "weight", a.weight }, { "momentum", a.momentum },
                              { "cooldown", a.cooldown } };
        ja["considerations"] = nlohmann::json::array();
        for (const Consideration& c : a.considerations) {
            nlohmann::json jc = curveToJson(c.curve);
            jc["input"] = c.input;
            ja["considerations"].push_back(jc);
        }
        j["actions"].push_back(ja);
    }
    return j;
}

} // namespace khy::ai
