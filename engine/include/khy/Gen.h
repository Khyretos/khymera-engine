#pragma once
// Credit: see khy/Wfc.h.

#include "khy/Blueprint.h"

// World generators as bricks of one shape (task 170, docs/WORLD_GENERATORS.md; plan
// research/souls-dungeon-tools.md section 3): one command makes a dungeon, a city or a level.
//
//   ./khy gen list                          every generator and its parameters
//   ./khy gen dungeon --seed 42             a dungeon, printed as a map
//   ./khy gen dungeon --seed 42 --rooms 12 --scene play/levels/dungeon_42.scene.json
//   ./khy gen city --seed 7 --blocks 6 --out city_7.json
//
//   local job = gen.start("dungeon", { seed = 42, rooms = 12 })   -- Lua, on a worker
//   local r = gen.poll(job)                                       -- nil while it runs
//
// Every generator is the same brick:
// - a parameter schema (name, type, range, default, tooltip). Every generator has `seed`.
//   The command line, Lua and the editor's World Blueprint view (task 174) all read the same
//   schema, so a new generator gets its flags, its Lua table and its editor panel for free.
// - stages run in order (layout, rooms, corridors, dress, props, spawns, ...), timed one by
//   one. A run can stop after any stage (the editor's stage slider) or be cancelled between two.
// - one Layout out: graph (nodes, links, locks), a grid of glyphs, markers, placements of
//   kit pieces, colliders, room tags and counts. toJson() writes it, toScene() makes a level
//   file the editor and every game open (khy/SceneFile.h).
//
// Same generator version + same parameters = the same bytes (fingerprint()), on every
// platform and thread: every random number comes from Context::rng(stage[, salt]), a seed
// tree hash(seed, stage, salt) (as task 163 plans for the voxel world), never from the clock
// or a shared generator. tests/test_gen.cpp holds every registered generator to it.
//
// A generator lives where its code lives: the engine registers its own (registerBuiltins:
// "dungeon", "wfc"); a demo or game adds its own with registry().add() (the crowd demo's town:
// demos/crowd_demo/src/CityGen.h, "city"). Pure CPU, no GPU, no window.

#include "khy/Random.h"

#include <glm/glm.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {
struct SceneFile;
}

namespace khy::gen {

// ---------------------------------------------------------------- parameters

// The kind of a generator setting: whole number, number, flag, text or choice.
enum class ParamType : uint8_t { Int, Float, Bool, Text, Choice };
// The kind's name.
const char* paramTypeName(ParamType type);

// One setting of a generator: its name, kind, default, range and a one-line tip.
struct Param {
    std::string name; // the flag (--rooms) and the Lua field (rooms =)
    ParamType type = ParamType::Int;
    std::string tip;  // one line for --help and the editor's tooltip
    double def = 0.0, lo = 0.0, hi = 0.0; // Int, Float (lo == hi: no range); Bool: def 0 or 1
    std::string defText;                  // Text, Choice
    std::vector<std::string> choices;     // Choice

    // A whole-number setting with a default and a range.
    static Param integer(std::string name, int def, int lo, int hi, std::string tip);
    // A number setting with a default and a range.
    static Param real(std::string name, double def, double lo, double hi, std::string tip);
    // A yes/no setting.
    static Param flag(std::string name, bool def, std::string tip);
    // A text setting.
    static Param text(std::string name, std::string def, std::string tip);
    // A pick-one setting with its choices.
    static Param choice(std::string name, std::vector<std::string> choices, std::string def, std::string tip);

    // The default as it is written on a command line ("42", "0.5", "true", "dense").
    std::string defaultText() const;
};

// Resolved parameter values: every schema entry present, checked against its range.
class Params {
public:
    // An Int setting's value; throws std::out_of_range for a name the schema doesn't have (as do the others).
    int integer(const std::string& name) const;
    // A Float setting's value.
    double real(const std::string& name) const;
    // A Bool setting's value.
    bool flag(const std::string& name) const;
    const std::string& text(const std::string& name) const; // Text and Choice
    // The `seed` setting.
    uint64_t seed() const { return static_cast<uint64_t>(integer("seed")); }

    // As written on a command line, in schema order ("seed" first).
    const std::vector<std::pair<std::string, std::string>>& written() const { return m_written; }

private:
    // resolve() fills the values.
    friend bool resolve(const struct Generator&, const std::map<std::string, std::string>&, Params&, std::string&);
    // One setting's value: the number (Int, Float, Bool) or the text (Text, Choice).
    struct Value {
        double number = 0.0;
        std::string text;
    };
    std::map<std::string, Value> m_values;
    std::vector<std::pair<std::string, std::string>> m_written;
};

// ---------------------------------------------------------------- the layout

// A room, area or place in the generator's graph (the dungeon's rooms, the town's blocks).
struct Node {
    std::string kind;              // "entrance", "room", "boss", "block", ...
    glm::ivec2 cell{ 0 }, size{ 1 }; // its rectangle on the grid
    int depth = 0;                 // steps from the entrance
    int keyLevel = 0;              // keys needed to reach it (task 172's lock-and-key graph)
    float intensity = 0.0f;        // 0 calm .. 1 the hardest room
    std::vector<std::string> tags; // "torch-room", "chest", "kill-quota", "mist", ...
};

// A link between two nodes of a layout (a door), with a key level that opens it.
struct Link {
    int a = 0, b = 0;   // node indices
    int lock = 0;       // > 0: the key level that opens it
    bool oneWay = false; // only from a to b
    bool loop = false;   // an extra link over the tree (a second way round)
};

// What stands somewhere, for a theme or a game to dress: a torch, a door, a chest, the spawn.
struct Marker {
    std::string kind;
    glm::vec3 pos{ 0.0f }; // metres
    float yaw = 0.0f;      // degrees around +Y, as SceneObject
    int node = -1;         // its room (-1: none)
    int level = 0;         // a key's or a locked door's key level (task 195), else 0
};

// A kit piece placed by name (as SceneObject: centred on pos in x/z, bottom at pos.y).
struct Placement {
    std::string asset; // file stem, e.g. "SM_Env_Wall_01"
    std::string pack;  // "" any pack
    glm::vec3 pos{ 0.0f };
    float yaw = 0.0f;
    glm::vec3 scale{ 1.0f };
    bool collide = true;
    // Why it is here (task 158-8, the editor's "Generated by"); left out of the JSON and the
    // fingerprint, like the timings: the same world, however it is explained.
    std::string stage;     // the stage that placed it ("dress")
    std::string rule;      // the rule that chose it ("floor", "wall north", "torch marker")
    std::string source;    // what made its cell, when the generator knows ("WFC tile 'bend', turned 90 deg ...")
    glm::ivec2 cell{ -1 }; // its grid cell (-1: none)
    int node = -1;         // its room or area (-1: none)
    // The blueprint key it stands for (task 158-9, khy/Blueprint.h): "e:0:3,4:n" a wall, "i:torch@3,4" an
    // item; "" a piece the blueprint does not track (a floor tile). Left out of the JSON and the fingerprint.
    std::string blueprint;
};

// A box a layout adds to the world: a wall, or a gate a game opens.
struct Collider {
    glm::vec3 centre{ 0.0f }, half{ 0.5f };
    // "" a wall; a gate a game opens (removes): "door:<level>", "cracked" (a bomb), "outside:<item>"
    std::string gate;
};

// How long one stage took.
struct StageTime {
    std::string stage;
    double ms = 0.0;
};

// What a generator made: its name, seed, settings, nodes, links, colliders and timings.
struct Layout {
    std::string generator;
    int version = 1;
    // The seed it was made with.
    uint64_t seed = 0;
    std::vector<std::pair<std::string, std::string>> params; // as written (Params::written)

    std::vector<Node> nodes;
    std::vector<Link> links;
    int width = 0, height = 0; // the grid, in cells
    float cell = 1.0f;         // metres a cell
    std::vector<std::string> rows; // glyphs, one string a row ('#' rock, '.' floor, ...)
    std::string legend;            // what the glyphs mean, for a person ("# rock  . floor ...")
    std::vector<Marker> markers;
    std::vector<Placement> placements;
    // What made each grid cell, row-major (a WFC tile and its turn: "bend, turned 1"); empty when the
    // generator has nothing to say. Not part of the result (left out of the JSON and the fingerprint).
    std::vector<std::string> cellSource;
    std::vector<Collider> colliders;
    std::vector<std::string> packs;      // the packs its placements come from
    std::map<std::string, double> stats; // counts and measures ("rooms", "corridor-cells", ...)
    std::vector<std::string> notes;      // what a person should know ("WFC took 3 tries")
    bool hasSpawn = false;
    glm::vec3 spawn{ 0.0f };
    float spawnYaw = 0.0f;
    // The rule book (task 195, khy/RuleBook.h): where it starts and ends on the grid, the walk the
    // check traced from one to the other (through keys, bombs and gates), and its report.
    glm::ivec2 startCell{ -1 }, endCell{ -1 };
    std::vector<glm::ivec2> route;
    std::string rules;       // the book's name ("" none ran)
    std::string rulesReport; // Report::text()
    // The one building model (task 158-9): its walls, doors and items as a document the editor's plans and
    // 3D view edit; hand edits are laid over it each run. Left out of the JSON and the fingerprint.
    ::khy::blueprint::Document blueprint;

    // How long each stage took: not part of the result (left out of the fingerprint).
    std::vector<StageTime> timings;

    char at(int x, int y) const; // '#' off the grid
    // Makes a w x h grid of glyph `c` (negative sizes count as 0).
    void fill(int w, int h, char c);
    // Sets one cell's glyph; ignored off the grid.
    void set(int x, int y, char c);
    // A cell's middle in metres: the grid centred on the origin, rows along +z.
    glm::vec3 cellPos(int x, int y, float yUp = 0.0f) const;
    // How many markers of a kind there are.
    size_t count(const std::string& markerKind) const;
    // The node whose rectangle holds the cell (-1: none), and what made the cell ("" when unknown).
    int nodeAt(int x, int y) const;
    // What made the cell (cellSource), "" when unknown or off the grid.
    std::string sourceAt(int x, int y) const;
};

// The layout as JSON (format "khy.layout" v1), keys and numbers written the same way every time.
std::string toJson(const Layout& layout, bool withTimings = false);
// hash64 of toJson without timings: the same parameters give the same number.
uint64_t fingerprint(const Layout& layout);
// fingerprint() as 16 hex digits.
std::string fingerprintHex(const Layout& layout);
// A level file: placements as objects, colliders as invisible boxes are left to the game,
// markers named in the description, the spawn, a ground under the grid (khy/Ground.h's rule:
// placed pieces sit on it, it never shows through them).
SceneFile toScene(const Layout& layout);

// ---------------------------------------------------------------- the brick

// What a stage works with: the settings and the layout it is building.
class Context {
public:
    Context(const Params& params, Layout& layout) : m_params(params), m_layout(layout) {}
    // The settings.
    const Params& params() const { return m_params; }
    // The seed this try runs on: the given seed on the first try, a seed made from it and the try
    // after a reject() (so `--seed 42` is still the command that makes this layout again).
    uint64_t seed() const;
    // Which try this is (0 the first; see reject()).
    int attempt() const { return m_attempt; }
    // The layout being built.
    Layout& layout() { return m_layout; }
    // The seed tree: a generator for this stage (and, with salt, this cell or room). The same
    // seed, stage and salt always give the same numbers, whatever ran before.
    Rng rng(const std::string& stage, uint64_t salt = 0) const;
    // The stage running now (for rng() without a name).
    const std::string& stage() const { return m_stage; }
    // rng() for the stage running now.
    Rng rng(uint64_t salt = 0) const { return rng(m_stage, salt); }
    // Adds a line to the layout's notes.
    void note(std::string text) { m_layout.notes.push_back(std::move(text)); }
    // A stage that can't go on: the run stops and reports it.
    void fail(std::string why) { m_failure = std::move(why); }
    // Whether a stage called fail().
    bool failed() const { return !m_failure.empty(); }
    // The result breaks its rule book (task 195): the run starts over from the first stage with
    // the next try's seed, up to the generator's `attempts` parameter (1 without one).
    void reject(std::string why) { m_rejected = std::move(why); }
    // Whether a stage called reject().
    bool rejected() const { return !m_rejected.empty(); }
    // Why the run failed ("" when it didn't).
    const std::string& failure() const { return m_failure; }

    // Scratch data stages hand each other (one generator's own type).
    std::shared_ptr<void> scratch;

private:
    friend struct Runner;
    const Params& m_params;
    Layout& m_layout;
    std::string m_stage, m_failure, m_rejected;
    int m_attempt = 0;
};

// One step of a generator: a name, a tip and the code that runs.
struct Stage {
    std::string name;
    std::string tip;
    // The code that runs this stage.
    std::function<void(Context&)> run;
};

// A generator: a name, a title, its settings and its stages in order.
struct Generator {
    std::string name;  // what follows `./khy gen`
    std::string title; // for a person ("Rooms and corridors dungeon")
    std::string tip;   // one line
    int version = 1;   // bump when the same parameters give another layout
    std::vector<Param> params; // "seed" is added by Registry::add when missing
    std::vector<Stage> stages;

    // One of its settings by name, or null.
    const Param* param(const std::string& name) const;
};

// The given values (as text: from the command line, Lua or the editor) checked against the
// schema, defaults filled in. False with a reason a person can act on (an unknown name with
// the names it has, a number out of range with the range, a choice with its choices).
bool resolve(const Generator& generator, const std::map<std::string, std::string>& given, Params& out, std::string& error);

// How to run it: stop after a stage, a way to cancel.
struct RunOptions {
    std::string stopAfter;                 // "" every stage; else the last one to run
    const std::atomic<bool>* cancel = nullptr; // checked between stages
};

// What a run gave: success or why not, the layout and the time.
struct Result {
    bool ok = false;
    std::string error; // why not
    // What the stages made.
    Layout layout;
    double ms = 0.0;   // every stage
};

// Runs a generator with settings and returns the result.
Result run(const Generator& generator, const Params& params, const RunOptions& options = {});
// resolve + run in one call (false ok + the reason when the parameters are wrong).
Result run(const Generator& generator, const std::map<std::string, std::string>& given, const RunOptions& options = {});

// The command that makes this layout again (the editor's "Copy as command"): only the
// parameters that differ from their defaults, and always the seed.
std::string toCommand(const Generator& generator, const Params& params);
// The same as Lua: gen.run("dungeon", { seed = 42, rooms = 12 })
std::string toLua(const Generator& generator, const Params& params);
// Every parameter, one a line, for --help.
std::string describe(const Generator& generator);

// ---------------------------------------------------------------- rule books (task 195)

// The rule-book parameters a grid generator takes: rules (the book: static, zelda, diggable,
// none), keys, cracked, shortcuts, fallback, attempts. -1 for keys/cracked/shortcuts: the book's.
void addRuleParams(Generator& generator, const std::string& book = "static");
// The stage that runs the book over the layout's grid (khy/RuleBook.h plan()): needs rows,
// startCell and endCell; adds keys, doors, cracked walls and their fallback as glyphs, markers
// and gate colliders' cells; writes route, rules, rulesReport, node key levels and stats; and
// reject()s a layout that breaks the book, so the generator makes another.
Stage rulesStage();

// ---------------------------------------------------------------- the registry

// All the generators the engine knows, by name.
class Registry {
// Adds a generator (or replaces the one with the same name).
public:
    // Adds (or replaces) a generator; adds `seed` when it has none.
    void add(Generator generator);
    // A generator by name, or null.
    const Generator* find(const std::string& name) const;
    std::vector<const Generator*> all() const; // by name
    // A close name for a typo ("dungen" -> "dungeon"), "" when none.
    std::string closest(const std::string& name) const;

private:
    std::map<std::string, Generator> m_generators;
};

// The process's registry, with the engine's own generators already in it.
Registry& registry();
// Adds the engine's own generators ("dungeon" and "wfc") to a registry.
void registerBuiltins(Registry& registry);

// The engine's own (GenDungeon.cpp): "dungeon" rooms and corridors with a graph, "wfc" the
// Wave Function Collapse corridors of task 162 as a level.
Generator dungeonGenerator();
// The "wfc" generator (see dungeonGenerator above).
Generator wfcDungeonGenerator();

} // namespace khy::gen
