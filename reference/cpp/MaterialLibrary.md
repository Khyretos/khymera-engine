# khy/MaterialLibrary.h

What things are made of, for every game (task 220, docs/MATERIALS.md): steel, brick, glass, wood, Kevlar, adamantium and the rest, each with its weight, its strength and how it breaks. The engine has them built in (builtInYaml(), written out in docs/MATERIALS.md), so a game names "steel" and gets steel without defining it. A game or a mod adds its own or changes one with load() (JSON or YAML, khy::datafile): a match setting that makes a base out of wood or adamantium is just another material.

- `enum class BreakStyle : uint8_t`: How a material gives way.
- `const char* breakStyleName(BreakStyle style)`: / The style's name in data files: "shatter", "burst", "crack", "splinter", "crumble", "bend", "tear", "none".
- `bool breakStyleFromName(const std::string& name, BreakStyle& out)`: / A style by that name; false for anything else.
- `struct MaterialInfo`: / One material: what it is, what it weighs, what it takes and how it breaks.
- `bool indestructible() const`: / True for a material nothing breaks (BreakStyle::None).
- `float dentDepth(float energy) const`: / How deep a blow of `energy` joules bends it in, in metres: stiffer bends less (energy / (young x 600)), never / past dent. 0 for a material that doesn't dent.
- `float foldDepth(float energy) const`: / How deep a blow of `energy` joules folds a plate of it in at the crease, in metres: 0 below `crease`, then / what is left over times foldGive (or, without it, energy / (young x 600)), up to 4 x dent.
- `enum class Blow : uint8_t`: / What one blow does to it (impact()): nothing, a chip, a break round the hit, the whole thing shatters, a dent, or a tear.
- `struct Impact`: / What a blow is and what it hits: the hitting thing's mass (kg), radius (m) and speed (m/s); the wall's thickness / (m: a plate, a vase's wall; 0 = shell, or 5 cm) and the hit thing's size (m: what "all of it" is).
- `struct Response`: / The answer: what happens, how wide (radius of the patch, m), how deep a dent is (m), the blow's energy (J) and force (N).
- `Response impact(const Impact& blow) const`: / One blow, by the material (physics research 8.2, research/impact-physics.md). Ductile (bend, tear): the dent's / depth from the energy against the yield (tension) and thickness, depth = sqrt(2 E / (pi x yield x h)), as wide as / the hitter plus its depth; it tears once the stretch 0.5 (depth / radius)^2 passes tear_strain. Brittle: by the / force (impulse / contact_time) against crack_strength x thickness: a chip, a break crack_run times as wide, or / all of it once that passes a quarter of its size. Never deeper than `dent`. Costs a few nanoseconds.
- `std::string sign() const`: / The sign text: "Steel: 7850 kg/m3. Bends and dents; tears only under a big force."
- `struct MaterialLook`: / How a material looks, laid over whatever defines it (the editor's choices, a project's material_looks.json): / the fields that are set win over the material's own.
- `class MaterialLibrary`: / Every material the game knows: the built-in ones and what load() or add() put in.
- `static MaterialLibrary& shared()`: / The one every part of the engine reads (structures, Lua, the editor). A game's load() goes here.
- `[[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr)`: / Adds the materials in a data file (a map of id -> material, JSON or YAML), replacing any with the same id. / Fields left out keep the built-in material's value when it replaces one, else the defaults; "like: brick" / starts from another material. False with `error` when the file can't be read or a material in it is wrong / (then none are added).
- `bool add(const nlohmann::json& materials, std::string* error = nullptr)`: / The same from data already read.
- `bool validate(const nlohmann::json& materials, std::string* error = nullptr) const`: / Checks a map of materials without adding them: false with `error` naming the material and what's wrong.
- `static const char* builtInYaml()`: / The built-in materials, as YAML: the format load() reads.
- `const MaterialInfo* find(const std::string& id) const`: / The material with this id, or null.
- `bool has(const std::string& id) const`: / True when a material with this id exists.
- `std::vector<std::string> names() const`: / Every id: the built-in ones first (stone, concrete, brick, wood, steel, glass, aluminium, car_glass, / tempered_glass, ice, kevlar, adamantium), then the added ones in the order they came (a file's by name).
- `static nlohmann::json toJson(const MaterialInfo& m)`: / The material as data (the format load() reads).
- `void setLook(const std::string& id, const MaterialLook& look)`: / Lays a look over material `id` (merged with the one it has), now and each time something defines it again.
- `const std::map<std::string, MaterialLook>& looks() const`: / The looks laid over the materials, by id.
- `bool addLooks(const nlohmann::json& looks, std::string* error = nullptr)`: / Looks from data ({ id = { texture =, texture_size =, texture_tint = } }), each laid over its material. / False with `error` (and none taken) when one is wrong.
- `nlohmann::json looksJson() const`: / looks() as data, the format addLooks() reads.
- `void reset()`: / Back to the built-in materials only. What bodies are tagged with (tagBody) stays.
- `void set(const MaterialInfo& m)`: / Puts `m` in under m.id, replacing the one there (or adding it): the editor's live edits (task 220). Some objects / read a material at their next hit (dented plates), others only when they are built (walls, breakables).
- `uint64_t revision() const`: / Goes up with every change (add, load, set, reset): who draws materials looks again when it does.
- `std::string madeOf(uint32_t body) const`: / What physics body `body` (a khy::RigidWorld::BodyId) is made of, for the editor's "Made of" section and aim / labels: the id a game tagged it with, else what the game's lookup says, else "" (not known).
- `void tagBody(uint32_t body, const std::string& id)`: / Says what a body is made of (a material id); "" forgets it.
- `void setBodyLookup(std::function<std::string(uint32_t body)> lookup)`: / For a game whose bodies don't each have one material (a breakable's pieces): asked when a body has no tag. / An empty function removes it.
