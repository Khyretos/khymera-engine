#pragma once

#include "khy/ParticleEffects.h"

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy {

// Ready-made particle effects by name: "explosion", "campfire", "dust",
// "wood_chips", "glass_shatter", "confetti", "snow", "rain", "magic",
// "shockwave" and more, played into a khy::ParticleEffects. Each effect is
// data (JSON or YAML, khy::datafile): a few layers, each a burst or a
// steady stream of one kind of particle with ranges for speed, size,
// life and colour. The built-in set is listed by names() and written out
// in docs/PARTICLE_EFFECTS.md; load() adds your own or replaces one.
//
//   m_fx = std::make_unique<khy::ParticleEffects>(app);
//   m_library = std::make_unique<khy::ParticleLibrary>(*m_fx);
//   m_library->play("explosion", { hit.point, hit.normal });             // a burst, once
//   auto fire = m_library->start("campfire", { glm::vec3(0) });           // keeps going
//   m_library->move(fire, { torch.position });                           // follow something
//   m_library->stop(fire);                                               // what's in the air finishes
//   m_library->update(dt, wind);                                         // every frame: emits, then m_fx->update
//   m_fx->draw(ctx);                                                     // renderTranslucent()
class ParticleLibrary {
public:
    // Effects drawn by `sim`, the built-in ones loaded; `seed` makes the randomness repeatable.
    explicit ParticleLibrary(ParticleSim& sim, uint32_t seed = 0x2545f491u);
    explicit ParticleLibrary(ParticleEffects& fx, uint32_t seed = 0x2545f491u) : ParticleLibrary(fx.sim(), seed) {} // the same on fx's sim
    ~ParticleLibrary();
    // The editor lists every library by its address (khy/EditorWatch.h): not copied.
    ParticleLibrary(const ParticleLibrary&) = delete;
    ParticleLibrary& operator=(const ParticleLibrary&) = delete;

    // Where an effect plays.
    struct Spot {
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};  // away from the surface it came off (bursts spray around it)
        glm::vec3 velocity{0.0f};            // of what it came from (a moving car's sparks, a running torch)
        float scale = 1.0f;                  // x speed, size and area: 2 = an effect twice as big
        float floor = 0.0f;                  // y of the ground: sparks bounce, flakes and chips land there
        float rate = 1.0f;                   // x every stream's rate: 0.5 = half the rain (the player's weather setting)
    };

    // Adds the effects in a data file (a map of name -> effect, JSON or
    // YAML), replacing any of the same name. False with `error` if it
    // can't be read or any effect in it is wrong (then none are added).
    [[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr);
    bool add(const nlohmann::json& effects, std::string* error = nullptr); // the same from data already read
    // Checks a map of effects without adding them (a tool, a test, a mod
    // loader): false with `error` naming the effect and what's wrong.
    static bool validate(const nlohmann::json& effects, std::string* error = nullptr);
    // The built-in effects, as YAML: the same format load() reads.
    static const char* builtInYaml();

    // The names of all effects.
    std::vector<std::string> names() const;
    // True when an effect of this name exists.
    bool has(const std::string& name) const;
    // What an effect looks like, in words.
    std::string description(const std::string& name) const;
    bool looping(const std::string& name) const; // has a steady stream (start() it), not only bursts

    // Once: every burst layer fires, every stream layer runs for its
    // `duration` (or a second if it has none). False for an unknown name.
    bool play(const std::string& name, const Spot& spot);

    // Keeps going until stop(): bursts fire once, streams go on.
    using EmitterId = uint32_t;
    EmitterId start(const std::string& name, const Spot& spot); // 0 for an unknown name
    void move(EmitterId id, const Spot& spot); // the emitter goes there (following layers carry their particles)
    void stop(EmitterId id);                   // no new particles; those in the air live out their life
    // The editor's eye (task 40t): a hidden emitter emits nothing, so what is in the air finishes and no new particles come; showing it
    // again picks up the stream where it is (no backlog). False when no such emitter is playing.
    bool setHidden(EmitterId id, bool hidden);
    void stopAll();
    size_t running() const { return m_emitters.size(); } // emitters going now

    // Emits for everything running, moves every particle (sim.update), then
    // plays each dying particle's onDeath effect where it died (at most
    // kMaxDeathsPerUpdate a frame, so a chain of them can't run away).
    void update(float dt, const glm::vec3& wind = glm::vec3(0.0f));
    static constexpr int kMaxDeathsPerUpdate = 64;

    // The particle simulation the effects run on.
    ParticleSim& sim() { return m_sim; }

    // A range from a minimum to a maximum.
    struct Range {
        float min = 0.0f, max = 0.0f;
    };
    // One layer of an effect: a kind of particle, how many or how fast, and how it looks.
    struct Layer {
        ParticleEffects::Kind kind = ParticleEffects::Kind::Smoke;
        float count = 0.0f;      // a burst of this many
        float rate = 0.0f;       // or a stream of this many a second
        float duration = 0.0f;   // a stream's length when played once (0: a second)
        float delay = 0.0f;      // s after the effect starts
        Range speed{ 1.0f, 2.0f };
        float spread = 30.0f;    // degrees around the spot's normal (180: every way)
        bool up = false;         // spray around world up, not the normal
        float inherit = 0.0f;    // x the spot's velocity
        // Task 133j: 0..1, how much of each move() of a start()ed emitter its living particles take
        // with them (1: they ride along, as a flame on a carried torch; 0: they stay where they were
        // born and a moving emitter leaves a trail of them). CPU layers only.
        float follow = 0.0f;
        // m/s of lean for each metre the emitter moves (with follow): a carried torch's flame bends back from its way.
        float sway = 0.0f;
        // m the flame's tip wavers side to side, slowly, even standing still (a torch's flame is never still).
        float waver = 0.0f;
        float jitter = 0.0f;     // born up to this far from the spot (m)
        glm::vec3 box{0.0f};     // or anywhere in this box around it (half sizes, m): rain, snow
        glm::vec3 offset{0.0f};  // G887 r2: born this far from the spot (m, world axes, scaled): a bolt's column over the ground
        std::vector<glm::vec3> colors{ glm::vec3(0.8f) }; // one picked at random
        glm::vec3 colorEnd{-1.0f};
        float brightness = 0.0f; // +- random brightness, 0..1
        Range radius{ 0.1f, 0.2f };
        float growth = 0.0f;
        float opacity = 1.0f;
        Range life{ 1.0f, 1.5f };
        float drag = 1.0f;
        float rise = 0.0f;
        Range spin{ 0.0f, 0.0f };
        Range flip{ 0.0f, 0.0f };
        float flutter = 0.0f;
        float stretch = 0.03f;
        float thickness = 0.15f;
        ParticleEffects::Shape shape = ParticleEffects::Shape::Square;
        bool flat = false;
        // ENG-G18: curves over life (keys evenly spaced from birth to death;
        // size and opacity multiply, colour replaces), a swirl round the
        // spot (m/s) and a pull to it (m/s^2, negative pushes), bouncing off
        // the world (when the game set a collider), and an effect to play
        // where each particle dies.
        std::vector<float> sizeOverLife;
        std::vector<glm::vec3> colorOverLife;
        std::vector<float> opacityOverLife;
        float vortex = 0.0f;
        float attract = 0.0f;
        bool collide = false;
        std::string onDeath;
        // ENG-F11: swirling air, m/s, and the size of its eddies (m).
        float turbulence = 0.0f;
        float turbulenceSize = 2.0f;
        // ENG-G18 part 4: the GPU moves these (written once at birth, closed-form
        // motion; ParticleSim::emitGpu): cheap in the hundreds of thousands, but no
        // onDeath or curves, and never sorted (best for light and small falling
        // things: rain, snow, sparks, confetti). ENG-F11: with attract, turbulence
        // or collide they are stepped on the GPU each frame, colliding with what
        // was on screen last frame.
        bool gpu = false;
        // ENG-F11: a trail behind each particle (seconds of its path; trailWidth x its radius),
        // and a ribbon joining the stream's particles into one strip (the CPU's only).
        float trail = 0.0f;
        float trailWidth = 1.0f;
        bool ribbon = false;
        // Task 203: glow layers drawn as tongues of flame this many times as tall as wide (1..8; 0: round
        // glows). The look (core, edges, noise, haze) is khy::ParticleEffects::FlameLook. CPU layers only.
        float flame = 0.0f;
        // Row "mesh and textured-card particle kinds": draw each particle as a model from an
        // asset pack (flakes: a leaf, a shard, a pack's FX mesh, tumbling as the flake does) or
        // as a picture on a camera-facing card (smoke or flake: a pack's smoke or spark
        // texture), by asset name. With a model, texture swaps the model's own. A build that
        // can't load it (no paid art in a public build) draws the layer as its kind. CPU only.
        std::string model;
        std::string texture;
        uint16_t curve = 0; // set by add(): the sim's OverLife for the curves above
        uint16_t look = 0;  // set by add(): the sim's Look for model/texture
        uint16_t death = 0; // set by add(): onDeath's index in m_deathNames + 1
    };
    // An effect: its words and its layers.
    struct Effect {
        std::string description;
        std::vector<Layer> layers;
    };
    // An effect by name, or null.
    const Effect* effect(const std::string& name) const;
    // The same, to change live (the editor's inspector): emitters playing it
    // follow at once. A change to a curve, onDeath or the layer count needs
    // add() again; the numbers, colours, kinds and shapes don't.
    Effect* editEffect(const std::string& name);
    // How long a particle of `effect` can live, at most (s): when the last
    // one out of a stopped emitter is gone.
    static float longestLife(const Effect& effect);

    // Effects tuned in the editor and saved (task 158): editor_effects.json
    // next to the game's scripts, a map of effect name -> {"layers": [...]}
    // holding only what the editor changes per layer (kind, count, rate,
    // duration, delay, speed, spread, radius, growth, life, first colour,
    // opacity, drag, rise, turbulence); the rest of the effect (curves,
    // onDeath, trails) stays as the game made it. Laid over the effect of
    // that name in every library, now and as libraries are made or load
    // effects. ScriptModule sets them from the scripts folder; null takes
    // them off (effects already changed keep their values until reloaded).
    // An entry {"effect": {...}} (toJson's form) is the whole effect instead: it replaces the effect of that name, or
    // adds it when there is none (the editor's Effects panel saves effects this way, new ones too).
    static void setEdits(std::shared_ptr<const nlohmann::json> edits);
    static std::shared_ptr<const nlohmann::json> edits(); // the saved edits now (null: none)
    // The editor's Effects panel: `effect` (toJson's form) becomes the whole effect `name` in the saved edits and on
    // every library at once (a new name adds it). Checked first: false with `error` (the same text load() gives) and
    // nothing changed when it is wrong. Write edits() to editsFileIn(scriptsDir) to keep it.
    static bool setEffect(const std::string& name, const nlohmann::json& effect, std::string* error = nullptr);
    // Takes an effect out of the saved edits (whole or per layer): libraries keep what they have until the game
    // loads it again; a later run has the game's own.
    static void dropEdit(const std::string& name);
    // A whole effect in the form load() and add() read (JSON; khy::datafile writes it as YAML too), leaving out values
    // that are the defaults: add({name: toJson(e)}) makes the same effect.
    static nlohmann::json toJson(const Effect& effect);
    // One effect's editable values, in that file's form.
    static nlohmann::json editsOf(const Effect& effect);
    // Lays `patch` (editsOf's form) over `effect`, layer by layer.
    static void applyEdits(Effect& effect, const nlohmann::json& patch);
    // Where a game keeps those edits: <scripts>/editor_effects.json.
    static std::filesystem::path editsFileIn(const std::filesystem::path& scriptsDir) { return scriptsDir / "editor_effects.json"; }

    // What is playing now, for the editor (docs/EDITOR.md "Effects"): every
    // emitter, the ones play() made (they end by themselves, endsAt >= 0)
    // and the ones start() made (endsAt < 0, until stop()).
    struct Emitter {
        EmitterId id = 0;
        const Effect* effect = nullptr;
        std::string name;                  // the effect's
        Spot spot;
        float age = 0.0f;
        float endsAt = -1.0f;              // < 0: until stop()
        float startedAt = 0.0f;            // on clock()
        bool chained = false;              // played by another effect's onDeath
        bool hidden = false;               // the editor's eye: it keeps its time but emits nothing (setHidden)
        std::vector<float> owed;           // per layer: particles due but not yet emitted
        std::vector<bool> burst;           // per layer: burst fired
    };
    // The emitters that are playing.
    const std::vector<Emitter>& emitters() const { return m_emitters; }
    // Emitters that stopped emitting lately (stopped, or a play() that is
    // done), newest last, at most kFinishedKept: their particles are still in
    // the air until doneAt. Effects onDeath played are left out (a chain
    // can make dozens a frame).
    struct Finished {
        EmitterId id = 0;
        std::string name;
        Spot spot;
        float startedAt = 0.0f, stoppedAt = 0.0f, doneAt = 0.0f; // on clock()
        bool stopped = false; // stop() ended it (false: a play() that ran its course)
    };
    // The effects that finished.
    const std::vector<Finished>& finished() const { return m_finished; }
    static constexpr size_t kFinishedKept = 32;
    // Seconds update() has moved on since the library was made.
    float clock() const { return m_clock; }

private:
    void applyEditsTo(const std::vector<std::string>& names); // the saved edits, to these effects (all when empty)
    // With `file` and `text` (what was read), errors start "file:line: ".
    [[nodiscard]] static bool parseEffects(const nlohmann::json& effects, std::map<std::string, Effect>& out, std::string* error,
                             const std::filesystem::path& file = {}, const std::string& text = {});
    void commit(std::map<std::string, Effect>& parsed);  // adds what parseEffects read, then the editor's saved changes
    void install(std::map<std::string, Effect>& parsed); // adds them as they are
    // `ribbon`: the stream id its particles join into (0: none).
    // `carrier`: the emitter whose move()s carry the layer's particles (0: none; Layer::follow).
    void emitLayer(const Layer& layer, const Spot& spot, int count, uint32_t ribbon = 0, uint32_t carrier = 0);
    float random01();
    float pick(const Range& r) { return r.min + (r.max - r.min) * random01(); } // a random value in r

    ParticleSim& m_sim;
    std::map<std::string, Effect> m_effects;
    std::vector<std::string> m_deathNames; // the onDeath effects layers name
    void finish(const Emitter& e, bool stopped); // dev builds: remembers it for the editor's list of finished emitters
    std::vector<Emitter> m_emitters;
    std::vector<Finished> m_finished;
    float m_clock = 0.0f;
    bool m_chaining = false; // play() from an onDeath
    EmitterId m_nextId = 1;
    uint32_t m_rng;
};

} // namespace khy
