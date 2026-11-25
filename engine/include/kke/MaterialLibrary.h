#pragma once

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace kke {

// What things are made of, for every game (task 220, docs/MATERIALS.md): steel, brick, glass, wood, Kevlar,
// adamantium and the rest, each with its weight, its strength and how it breaks. The engine has them built in
// (builtInYaml(), written out in docs/MATERIALS.md), so a game names "steel" and gets steel without defining it.
// A game or a mod adds its own or changes one with load() (JSON or YAML, kke::datafile): a match setting that
// makes a base out of wood or adamantium is just another material.
//
//   const kke::MaterialInfo* steel = kke::MaterialLibrary::shared().find("steel");
//   steel->density;                 // 7850 kg/m^3
//   steel->breaks;                  // kke::BreakStyle::Bend
//   kke::MaterialLibrary::shared().load("my_game/materials.yml");
//
// Structures (breakable.structure, kke::makeStructure) take their numbers from here (kke::structureMaterial), and
// so does the colour of their pieces. In Lua: materials.get("brick"), materials.names(), materials.load(file).
//
// The numbers are real ones where they can be (density, stiffness, strength under pressing, pulling and sliding),
// bent for games where a game needs them to be (how much a hit takes, how big a crater it leaves), and made up for
// what is not real (adamantium).

// How a material gives way.
enum class BreakStyle : uint8_t {
    Shatter, // breaks into sharp pieces from where it was hit: plain glass, ice
    Burst,   // all at once into small cubes: tempered glass
    Crack,   // cracks into a web and stays in one sheet: laminated (car) glass
    Splinter,// along the grain, long shards and fibres: wood
    Crumble, // into chunks and dust: brick, concrete, stone
    Bend,    // dents and bends, tears only under a big force: steel
    Tear,    // dents easily and tears: aluminium; frays after many hits: Kevlar
    None,    // never breaks: adamantium
};
constexpr int kBreakStyleCount = 8;
/// The style's name in data files: "shatter", "burst", "crack", "splinter", "crumble", "bend", "tear", "none".
const char* breakStyleName(BreakStyle style);
/// A style by that name; false for anything else.
bool breakStyleFromName(const std::string& name, BreakStyle& out);

/// One material: what it is, what it weighs, what it takes and how it breaks.
struct MaterialInfo {
    std::string id;     ///< "steel": what games and data name it by
    std::string label;  ///< "Steel": what a sign or a panel shows
    std::string about;  ///< one line for the sign: "bends and dents; tears only under a big force"
    float density = 1000.0f;   ///< kg/m^3
    // What it carries before it gives (MPa): pressed together, pulled apart, slid along itself.
    float compression = 20.0f; ///< MPa
    float tension = 1.0f;      ///< MPa
    float shear = 2.0f;        ///< MPa
    float hitStrength = 1500.0f; ///< N s per m^2 of bond: the impulse a square metre of it takes from a hit
    float young = 50.0f;       ///< GPa: how stiff it is (Young's modulus)
    float poisson = 0.25f;     ///< how much it bulges sideways when pressed (Poisson's ratio)
    float crushEnergy = 0.8f;  ///< MJ to break up a cubic metre: how big the crater a hit leaves is
    BreakStyle breaks = BreakStyle::Crumble;
    float piece = 0.3f; ///< m: about how big the pieces it breaks into are (use it as a structure part's chunk)
    /// Wood's grain: its pieces are this many times longer along the grain (StructurePart::grainAxis) than across,
    /// and it splits along the grain more easily than across it. 1 = no grain.
    float grain = 1.0f;
    /// m: the deepest a hit can bend it in (steel 6 cm, aluminium 12 cm; kke::Dents::maxDepth). 0 = it doesn't dent.
    float dent = 0.0f;
    /// How far its surface may stretch in a dent before it tears, as a share of its length (kke::Dents::tearStretch).
    /// A game number tuned on the dent mesh, whose dents are sharper than real ones: steel 1.0 (a pistol never tears
    /// it, a few rifle rounds in one spot do), aluminium 0.7 (a few pistol rounds), Kevlar 0.55 (more). 0 = no tearing.
    float stretch = 0.0f;
    /// J: a blow at least this hard folds a plate of it along a line through the hit (a crease, kke::Dents::fold)
    /// instead of only denting it. 0 = it doesn't fold (cloth, Kevlar).
    float crease = 0.0f;
    /// N s per m^2 of bond: in a structure (a steel frame), a hit this hard bends a beam of it where it lands instead
    /// of breaking it: the beam kinks there and holds, and gives only once bent far (RigidBreakables::Options::bendGive).
    /// Steel 15000, aluminium 4000. 0 = it doesn't bend (it breaks, or never gives).
    float bendStrength = 0.0f;
    /// Per-cell strength: each fracture cell is up to this share stronger or weaker than the rest (0..0.9), so a
    /// wall gives at its weak spots first instead of all at once.
    float cellSpread = 0.0f;
    glm::vec3 color{ 0.55f, 0.53f, 0.5f }; ///< sRGB
    float metallic = 0.0f;
    float roughness = 0.7f;
    std::string sound;     ///< what a hit sounds like: a kke::AudioMaterialTable name ("metal", "stone", ...), "" = guess
    std::string particles; ///< what flies off a hit: a kke::ParticleLibrary effect ("dust", "wood_chips", ...), "" = none

    /// True for a material nothing breaks (BreakStyle::None).
    bool indestructible() const { return breaks == BreakStyle::None; }
    /// How deep a blow of `energy` joules bends it in, in metres: stiffer bends less (energy / (young x 600)), never
    /// past dent. 0 for a material that doesn't dent.
    float dentDepth(float energy) const;
    /// How deep a blow of `energy` joules folds a plate of it in at the crease, in metres: 0 below `crease`, then
    /// what is left over bends it like a dent does (energy / (young x 600)), up to 4 x dent.
    float foldDepth(float energy) const;
    /// The sign text: "Steel: 7850 kg/m3. Bends and dents; tears only under a big force."
    std::string sign() const;
};

/// Every material the game knows: the built-in ones and what load() or add() put in.
class MaterialLibrary {
public:
    /// With the built-in materials.
    MaterialLibrary();

    /// The one every part of the engine reads (structures, Lua, the editor). A game's load() goes here.
    static MaterialLibrary& shared();

    /// Adds the materials in a data file (a map of id -> material, JSON or YAML), replacing any with the same id.
    /// Fields left out keep the built-in material's value when it replaces one, else the defaults; "like: brick"
    /// starts from another material. False with `error` when the file can't be read or a material in it is wrong
    /// (then none are added).
    [[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr);
    /// The same from data already read.
    bool add(const nlohmann::json& materials, std::string* error = nullptr);
    /// Checks a map of materials without adding them: false with `error` naming the material and what's wrong.
    bool validate(const nlohmann::json& materials, std::string* error = nullptr) const;
    /// The built-in materials, as YAML: the format load() reads.
    static const char* builtInYaml();

    /// The material with this id, or null.
    const MaterialInfo* find(const std::string& id) const;
    /// True when a material with this id exists.
    bool has(const std::string& id) const { return find(id) != nullptr; }
    /// Every id: the built-in ones first (stone, concrete, brick, wood, steel, glass, aluminium, car_glass,
    /// tempered_glass, ice, kevlar, adamantium), then the added ones in the order they came (a file's by name).
    std::vector<std::string> names() const;
    /// The material as data (the format load() reads).
    static nlohmann::json toJson(const MaterialInfo& m);
    /// Back to the built-in materials only. What bodies are tagged with (tagBody) stays.
    void reset();
    /// Puts `m` in under m.id, replacing the one there (or adding it): the editor's live edits (task 220). Some objects
    /// read a material at their next hit (dented plates), others only when they are built (walls, breakables).
    void set(const MaterialInfo& m);

    /// What physics body `body` (a kke::RigidWorld::BodyId) is made of, for the editor's "Made of" section and aim
    /// labels: the id a game tagged it with, else what the game's lookup says, else "" (not known).
    std::string madeOf(uint32_t body) const;
    /// Says what a body is made of (a material id); "" forgets it.
    void tagBody(uint32_t body, const std::string& id);
    /// For a game whose bodies don't each have one material (a breakable's pieces): asked when a body has no tag.
    /// An empty function removes it.
    void setBodyLookup(std::function<std::string(uint32_t body)> lookup) { m_lookup = std::move(lookup); }

private:
    [[nodiscard]] bool parseOne(const std::string& id, const nlohmann::json& v, const std::map<std::string, MaterialInfo>& known, MaterialInfo& out,
                  std::string* error) const;
    std::map<std::string, MaterialInfo> m_materials;
    std::vector<std::string> m_order;
    std::map<uint32_t, std::string> m_tags;
    std::function<std::string(uint32_t)> m_lookup;
};

} // namespace kke
