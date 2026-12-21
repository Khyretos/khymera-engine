// What things are made of (khy/MaterialLibrary.h, task 220). The numbers: densities, Young's moduli, Poisson's ratios
// and strengths are textbook values (rounded), e.g. Ashby & Jones, "Engineering Materials 1" (5th ed., 2019), and the
// manufacturers' data for Kevlar 49 (DuPont). Hit strength and crush energy are bent for games (task 144). Adamantium
// is made up. Our own code.
#include "khy/MaterialLibrary.h"

#include "khy/DataFile.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace khy {

namespace {

// The first six are the structure materials as they were before task 220 (khy/RigidFracture.h): same numbers.
constexpr const char* kBuiltIn = R"(# Built-in materials (khy/MaterialLibrary.h, docs/MATERIALS.md). Units: density kg/m3; compression, tension and
# shear MPa; hit_strength N s per m2 of bond; young GPa; crush_energy MJ/m3; colour sRGB. Write big numbers out in full:
# khy::datafile keeps 1.0e9 as text (it would not keep its spelling as a number).
stone:
  label: Stone
  crack_strength: 4
  crack_run: 1.5
  bullet_resistance: 20000
  ricochet: 8
  about: breaks into sharp chunks
  density: 2500
  compression: 20
  tension: 1
  shear: 2
  hit_strength: 1500
  young: 50
  poisson: 0.25
  crush_energy: 0.8
  piece: 0.3
  breaks: crumble
  cell_spread: 0.2
  color: [0.55, 0.53, 0.5]
  roughness: 0.85
  sound: stone
  particles: stone_chips
  rubble_friction: 0.9
  rubble_bounce: 0.02
  rubble_spin_loss: 0.8
concrete:
  label: Concrete
  crack_strength: 3
  crack_run: 1
  bullet_resistance: 25000
  ricochet: 10
  about: crumbles into chunks and dust; weak when pulled
  density: 2400
  compression: 25
  tension: 1.2
  shear: 2.5
  hit_strength: 1200
  young: 30
  poisson: 0.2
  crush_energy: 0.6
  piece: 0.3
  breaks: crumble
  cell_spread: 0.25
  color: [0.62, 0.61, 0.58]
  roughness: 0.9
  sound: stone
  particles: dust
  rubble_friction: 0.9
  rubble_bounce: 0.02
  rubble_spin_loss: 0.8
brick:
  label: Brick
  crack_strength: 2
  crack_run: 1
  bullet_resistance: 15000
  ricochet: 8
  about: crumbles brick by brick; the mortar gives first
  density: 1900
  compression: 10
  tension: 0.4
  shear: 0.8
  hit_strength: 900
  young: 15
  poisson: 0.2
  crush_energy: 0.3
  piece: 0.22
  breaks: crumble
  cell_spread: 0.3
  color: [0.58, 0.3, 0.22]
  roughness: 0.9
  sound: stone
  particles: dust
  rubble_friction: 0.85
  rubble_bounce: 0.03
  rubble_spin_loss: 0.7
wood:
  label: Wood
  crack_strength: 10
  crack_run: 2
  bullet_resistance: 4000
  about: splinters along the grain
  density: 600
  compression: 10
  tension: 20
  shear: 1.5
  hit_strength: 400
  young: 11
  poisson: 0.35
  crush_energy: 0.25
  piece: 0.25
  breaks: splinter
  grain: 4
  cell_spread: 0.3
  color: [0.55, 0.38, 0.22]
  roughness: 0.75
  sound: wood
  particles: wood_chips
  rubble_friction: 0.7
  rubble_bounce: 0.08
  rubble_spin_loss: 0.4
steel:
  label: Steel
  tear_strain: 0.2
  bullet_resistance: 120000
  bullet_limit: 700
  ricochet: 30
  about: bends and dents; tears only under a big force
  density: 7850
  compression: 250
  tension: 250
  shear: 150
  hit_strength: 1000000000
  young: 200
  poisson: 0.3
  crush_energy: 1000000
  piece: 0.4
  breaks: bend
  dent: 0.06
  stretch: 1.0
  crease: 1500
  bend_strength: 15000
  color: [0.3, 0.33, 0.38]
  metallic: 1
  roughness: 0.45
  sound: metal
  particles: sparks
glass:
  label: Glass
  crack_strength: 40
  crack_run: 8
  bullet_resistance: 1500
  about: shatters into sharp shards from where it is hit
  density: 2500
  compression: 50
  tension: 3
  shear: 3
  hit_strength: 120
  young: 70
  poisson: 0.22
  crush_energy: 0.05
  piece: 0.25
  breaks: shatter
  color: [0.75, 0.9, 0.95]
  roughness: 0.05
  sound: glass
  particles: glass_shatter
aluminium:
  label: Aluminium
  tear_strain: 0.12
  bullet_resistance: 60000
  bullet_limit: 450
  ricochet: 20
  about: dents easily and tears sooner than steel
  density: 2700
  compression: 100
  tension: 110
  shear: 65
  hit_strength: 6000
  young: 69
  poisson: 0.33
  crush_energy: 5
  piece: 0.3
  breaks: tear
  dent: 0.12
  stretch: 0.7
  crease: 500
  bend_strength: 4000
  color: [0.7, 0.72, 0.75]
  metallic: 1
  roughness: 0.35
  sound: metal
  particles: sparks
car_glass:
  label: Car glass (laminated)
  crack_strength: 60
  crack_run: 3
  bullet_resistance: 3000
  about: cracks into a spider web and stays in one sheet
  density: 2500
  compression: 50
  tension: 6
  shear: 5
  hit_strength: 400
  young: 70
  poisson: 0.22
  crush_energy: 0.1
  piece: 0.2
  breaks: crack
  color: [0.7, 0.85, 0.9]
  roughness: 0.05
  sound: glass
tempered_glass:
  label: Tempered glass
  crack_strength: 120
  crack_run: 20
  bullet_resistance: 2000
  about: bursts into small cubes all at once
  density: 2500
  compression: 50
  tension: 12
  shear: 8
  hit_strength: 250
  young: 70
  poisson: 0.22
  crush_energy: 0.03
  piece: 0.1
  breaks: burst
  color: [0.72, 0.88, 0.92]
  roughness: 0.05
  sound: glass
  particles: glass_shatter
ice:
  label: Ice
  crack_strength: 5
  crack_run: 6
  bullet_resistance: 3000
  about: shatters like glass, but softer
  density: 920
  compression: 5
  tension: 1
  shear: 1
  hit_strength: 200
  young: 9
  poisson: 0.33
  crush_energy: 0.1
  piece: 0.2
  breaks: shatter
  color: [0.8, 0.92, 1.0]
  roughness: 0.1
  sound: glass
cardboard:
  label: Cardboard
  tear_strain: 0.05
  contact_time: 0.004
  bullet_resistance: 300
  bullet_limit: 6
  about: a hollow box of thin board; it creases, crumples and tears, it doesn't shatter
  density: 120
  compression: 0.8
  tension: 4
  shear: 1
  hit_strength: 110
  young: 0.4
  poisson: 0.3
  crush_energy: 0.03
  piece: 0.15
  breaks: tear
  dent: 0.2
  stretch: 0.35
  crease: 0.4
  fold_give: 0.03
  shell: 0.005
  color: [0.62, 0.47, 0.3]
  roughness: 0.95
  sound: wood
plastic:
  label: Plastic
  tear_strain: 0.3
  contact_time: 0.002
  bullet_resistance: 2000
  bullet_limit: 40
  about: a hollow moulded shell (a barrel, a crate); it dents and springs, and splits along a crack when hit hard
  density: 950
  compression: 25
  tension: 25
  shear: 18
  hit_strength: 3000
  young: 1
  poisson: 0.42
  crush_energy: 2
  piece: 0.2
  breaks: crack
  dent: 0.08
  stretch: 0.9
  crease: 400
  shell: 0.006
  color: [0.2, 0.35, 0.7]
  roughness: 0.5
  sound: plastic
kevlar:
  label: Kevlar
  tear_strain: 0.5
  bullet_resistance: 400000
  about: soaks up bullets; frays and tears only after many hits
  density: 1440
  compression: 400
  tension: 3000
  shear: 50
  hit_strength: 20000
  young: 112
  poisson: 0.36
  crush_energy: 50
  piece: 0.2
  breaks: tear
  dent: 0.04
  stretch: 0.55
  cell_spread: 0.1
  color: [0.78, 0.66, 0.3]
  roughness: 0.8
  sound: plastic
adamantium:
  label: Adamantium
  bullet_resistance: 1000000000
  about: 'never breaks (made up: the "not destructible" reference)'
  density: 9000
  compression: 1000000
  tension: 1000000
  shear: 1000000
  hit_strength: 1000000000000
  young: 1000
  poisson: 0.3
  crush_energy: 1000000000
  piece: 0.5
  breaks: none
  color: [0.42, 0.45, 0.5]
  metallic: 1
  roughness: 0.25
  sound: metal
  particles: sparks
)";

// The built-in materials in the order names() lists them (a data file's map comes back sorted by name).
constexpr const char* kBuiltInOrder[] = { "stone", "concrete", "brick", "wood", "steel", "glass", "aluminium", "car_glass", "tempered_glass", "ice", "cardboard", "plastic", "kevlar", "adamantium" };

constexpr const char* kStyleNames[kBreakStyleCount] = { "shatter", "burst", "crack", "splinter", "crumble", "bend", "tear", "none" };

const char* kFields[] = { "label", "about", "like", "density", "compression", "tension", "shear", "hit_strength", "young", "poisson", "crush_energy",
                          "breaks", "piece", "grain", "dent", "stretch", "crease", "fold_give", "shell", "bullet_resistance", "bullet_limit", "ricochet", "crack_strength", "crack_run", "tear_strain", "contact_time", "bend_strength", "cell_spread", "color", "metallic", "roughness", "sound", "particles",
                          "rubble_friction", "rubble_bounce", "rubble_spin_loss", "rubble_weight",
                          "texture", "texture_size", "texture_tint" };

std::string sentence(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 'a' + 'A');
    if (!s.empty() && s.back() != '.' && s.back() != ')') s += '.';
    else if (!s.empty() && s.back() == ')') s += '.';
    return s;
}

} // namespace

const char* breakStyleName(BreakStyle style) {
    const int i = int(style);
    return i >= 0 && i < kBreakStyleCount ? kStyleNames[i] : "none";
}

bool breakStyleFromName(const std::string& name, BreakStyle& out) {
    for (int i = 0; i < kBreakStyleCount; ++i)
        if (name == kStyleNames[i]) {
            out = BreakStyle(i);
            return true;
        }
    return false;
}

float MaterialInfo::dentDepth(float energy) const {
    if (dent <= 0.0f || energy <= 0.0f) return 0.0f;
    return std::min(dent, energy / (std::max(young, 1.0e-3f) * 600.0f));
}

float MaterialInfo::foldDepth(float energy) const {
    if (crease <= 0.0f || energy <= crease) return 0.0f;
    const float give = foldGive > 0.0f ? foldGive : 1.0f / (std::max(young, 1.0e-3f) * 600.0f);
    return std::min(4.0f * std::max(dent, 0.01f), (energy - crease) * give);
}

MaterialInfo::Response MaterialInfo::impact(const Impact& blow) const {
    Response r;
    const float mass = std::max(blow.mass, 0.0f), speed = std::max(blow.speed, 0.0f), radius = std::max(blow.radius, 1e-4f);
    r.energy = 0.5f * mass * speed * speed;
    r.force = mass * speed / std::max(contactTime, 1e-5f);
    const float h = blow.thickness > 0.0f ? blow.thickness : shell > 0.0f ? shell : 0.05f;
    switch (breaks) {
    case BreakStyle::None: return r;
    case BreakStyle::Bend:
    case BreakStyle::Tear: {
        // Plastic stretch work of a dent, pi/2 x yield x h x depth^2, set equal to the blow's energy.
        const float yield = std::max(tension, 1e-3f) * 1.0e6f;
        float depth = std::sqrt(2.0f * r.energy / (3.14159265f * yield * h));
        if (depth < 0.001f) return r;
        r.radius = radius + depth;
        const float strain = 0.5f * (depth / r.radius) * (depth / r.radius);
        if (dent > 0.0f) depth = std::min(depth, dent);
        r.depth = depth;
        r.kind = tearStrain > 0.0f && strain > tearStrain ? Blow::Tear : Blow::Dent;
        return r;
    }
    default: {
        // Brittle: metres of wall the force breaks through.
        const float strength = std::max(crackStrength > 0.0f ? crackStrength : tension, 1e-3f) * 1.0e6f;
        const float fail = r.force / (strength * h);
        if (fail < 0.5f * radius) return r;
        if (fail < 1.5f * radius && crackRun * fail < 3.0f * radius) {
            r.kind = Blow::Chip;
            r.radius = fail;
            return r;
        }
        r.radius = fail * std::max(crackRun, 1.0f);
        r.kind = r.radius > 0.25f * blow.size ? Blow::Shatter : Blow::Break;
        if (r.kind == Blow::Shatter) r.radius = blow.size;
        return r;
    }
    }
}

std::string MaterialInfo::sign() const {
    char weight[64];
    std::snprintf(weight, sizeof(weight), "%.0f kg/m3", double(density));
    std::string out = (label.empty() ? id : label) + ": " + weight + ".";
    if (!about.empty()) out += " " + sentence(about);
    return out;
}

MaterialLibrary::MaterialLibrary() { reset(); }

MaterialLibrary& MaterialLibrary::shared() {
    static MaterialLibrary library;
    return library;
}

void MaterialLibrary::set(const MaterialInfo& m) {
    if (m.id.empty()) return;
    if (!m_materials.count(m.id)) m_order.push_back(m.id);
    m_materials[m.id] = m;
    ++m_revision;
}

std::string MaterialLibrary::madeOf(uint32_t body) const {
    if (auto it = m_tags.find(body); it != m_tags.end()) return it->second;
    return m_lookup ? m_lookup(body) : std::string();
}

void MaterialLibrary::tagBody(uint32_t body, const std::string& id) {
    if (id.empty())
        m_tags.erase(body);
    else
        m_tags[body] = id;
}

void MaterialLibrary::reset() {
    m_materials.clear();
    m_order.clear();
    m_looks.clear();
    nlohmann::json builtIn;
    std::string error;
    if (!datafile::parse(kBuiltIn, datafile::Format::Yaml, builtIn, &error) || !add(builtIn, &error))
        std::fprintf(stderr, "MaterialLibrary: the built-in materials are wrong: %s\n", error.c_str());
    std::vector<std::string> order;
    for (const char* id : kBuiltInOrder)
        if (m_materials.count(id)) order.push_back(id);
    for (const std::string& id : m_order)
        if (std::find(order.begin(), order.end(), id) == order.end()) order.push_back(id);
    m_order = std::move(order);
}

const char* MaterialLibrary::builtInYaml() { return kBuiltIn; }

bool MaterialLibrary::parseOne(const std::string& id, const nlohmann::json& v, const std::map<std::string, MaterialInfo>& known, MaterialInfo& out,
                               std::string* error) const {
    auto fail = [&](const std::string& why) {
        if (error) *error = "material '" + id + "': " + why;
        return false;
    };
    if (id.empty() || id.size() > 64) return fail("the id must be 1 to 64 letters");
    for (char c : id)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return fail("use a-z, 0-9 and _ in ids");
    if (!v.is_object()) return fail("must be a map of fields");
    for (auto it = v.begin(); it != v.end(); ++it)
        if (std::find_if(std::begin(kFields), std::end(kFields), [&](const char* f) { return it.key() == f; }) == std::end(kFields))
            return fail("unknown field '" + it.key() + "'");
    // Start from what it replaces, or from the material it is "like".
    if (auto like = v.find("like"); like != v.end()) {
        if (!like->is_string()) return fail("like must name a material");
        auto base = known.find(like->get<std::string>());
        if (base == known.end()) return fail("like: no material '" + like->get<std::string>() + "'");
        out = base->second;
    } else if (auto same = known.find(id); same != known.end()) {
        out = same->second;
    } else {
        out = MaterialInfo{};
    }
    out.id = id;
    auto text = [&](const char* key, std::string& field) {
        auto f = v.find(key);
        if (f == v.end()) return true;
        if (!f->is_string()) return false;
        field = f->get<std::string>();
        return true;
    };
    auto number = [&](const char* key, float& field, float lo, float hi) {
        auto f = v.find(key);
        if (f == v.end()) return true;
        if (!f->is_number()) return false; // "1e9" written in YAML stays text: write it out in full
        const double x = f->get<double>();
        if (!std::isfinite(x) || x < double(lo) || x > double(hi)) return false;
        field = float(x);
        return true;
    };
    if (!text("label", out.label)) return fail("label must be text");
    if (!text("about", out.about)) return fail("about must be text");
    if (!text("sound", out.sound)) return fail("sound must be text");
    if (!text("particles", out.particles)) return fail("particles must be text");
    if (!number("density", out.density, 1.0f, 1.0e5f)) return fail("density must be 1 to 100000 kg/m3");
    if (!number("compression", out.compression, 1.0e-3f, 1.0e7f)) return fail("compression must be 0.001 to 1e7 MPa");
    if (!number("tension", out.tension, 1.0e-3f, 1.0e7f)) return fail("tension must be 0.001 to 1e7 MPa");
    if (!number("shear", out.shear, 1.0e-3f, 1.0e7f)) return fail("shear must be 0.001 to 1e7 MPa");
    if (!number("hit_strength", out.hitStrength, 1.0f, 1.0e13f)) return fail("hit_strength must be 1 to 1e13");
    if (!number("young", out.young, 1.0e-4f, 1.0e5f)) return fail("young must be 0.0001 to 100000 GPa");
    if (!number("poisson", out.poisson, -0.99f, 0.5f)) return fail("poisson must be -0.99 to 0.5");
    if (!number("crush_energy", out.crushEnergy, 1.0e-4f, 1.0e10f)) return fail("crush_energy must be 0.0001 to 1e10 MJ/m3");
    if (!number("cell_spread", out.cellSpread, 0.0f, 0.9f)) return fail("cell_spread must be 0 to 0.9");
    if (!number("piece", out.piece, 0.02f, 5.0f)) return fail("piece must be 0.02 to 5 m");
    if (!number("grain", out.grain, 1.0f, 10.0f)) return fail("grain must be 1 to 10");
    if (!number("dent", out.dent, 0.0f, 1.0f)) return fail("dent must be 0 to 1 m");
    if (!number("stretch", out.stretch, 0.0f, 10.0f)) return fail("stretch must be 0 to 10 (a share of its length)");
    if (!number("crease", out.crease, 0.0f, 1.0e9f)) return fail("crease must be 0 to 1e9 J");
    if (!number("fold_give", out.foldGive, 0.0f, 1.0f)) return fail("fold_give must be 0 to 1 m per J (0 = from young)");
    if (!number("shell", out.shell, 0.0f, 1.0f)) return fail("shell must be 0 to 1 m (0 = solid)");
    if (!number("bullet_resistance", out.bulletResistance, 0.0f, 1.0e12f)) return fail("bullet_resistance must be 0 to 1e12 J/m");
    if (!number("bullet_limit", out.bulletLimit, 0.0f, 1.0e5f)) return fail("bullet_limit must be 0 to 100000 m/s (0 = by bullet_resistance)");
    if (!number("ricochet", out.ricochet, 0.0f, 90.0f)) return fail("ricochet must be 0 to 90 degrees");
    if (!number("crack_strength", out.crackStrength, 0.0f, 1.0e6f)) return fail("crack_strength must be 0 to 1e6 MPa");
    if (!number("crack_run", out.crackRun, 0.0f, 100.0f)) return fail("crack_run must be 0 to 100");
    if (!number("tear_strain", out.tearStrain, 0.0f, 10.0f)) return fail("tear_strain must be 0 to 10");
    if (!number("contact_time", out.contactTime, 1.0e-5f, 1.0f)) return fail("contact_time must be 0.00001 to 1 s");
    if (!number("bend_strength", out.bendStrength, 0.0f, 1.0e13f)) return fail("bend_strength must be 0 to 1e13 N s per m2");
    if (!number("rubble_friction", out.rubbleFriction, -1.0f, 2.0f)) return fail("rubble_friction must be 0 to 2 (-1: the breakable's own)");
    if (!number("rubble_bounce", out.rubbleBounce, -1.0f, 1.0f)) return fail("rubble_bounce must be 0 to 1 (-1: the breakable's own)");
    if (!number("rubble_spin_loss", out.rubbleSpinLoss, -1.0f, 50.0f)) return fail("rubble_spin_loss must be 0 to 50 per second (-1: automatic)");
    if (!number("rubble_weight", out.rubbleWeight, 0.2f, 5.0f)) return fail("rubble_weight must be 0.2 to 5 (1: as the breakable says)");
    if (!number("metallic", out.metallic, 0.0f, 1.0f)) return fail("metallic must be 0 to 1");
    if (!number("roughness", out.roughness, 0.0f, 1.0f)) return fail("roughness must be 0 to 1");
    if (auto f = v.find("breaks"); f != v.end())
        if (!f->is_string() || !breakStyleFromName(f->get<std::string>(), out.breaks))
            return fail("breaks must be one of shatter, burst, crack, splinter, crumble, bend, tear, none");
    auto colour = [&](const char* key, glm::vec3& field) {
        auto f = v.find(key);
        if (f == v.end()) return true;
        if (!f->is_array() || f->size() != 3) return false;
        for (int i = 0; i < 3; ++i) {
            if (!(*f)[size_t(i)].is_number()) return false;
            field[i] = std::clamp((*f)[size_t(i)].get<float>(), 0.0f, 1.0f);
        }
        return true;
    };
    if (!colour("color", out.color)) return fail("color must be [r, g, b]");
    if (!text("texture", out.texture)) return fail("texture must be text");
    if (!number("texture_size", out.textureSize, 0.05f, 100.0f)) return fail("texture_size must be 0.05 to 100 m");
    // A variant "like" another with its own colour is painted it (a red house of the textured brick).
    if (v.contains("like") && v.contains("color")) out.textureTint = out.color;
    if (!colour("texture_tint", out.textureTint)) return fail("texture_tint must be [r, g, b]");
    if (out.label.empty()) out.label = id;
    return true;
}

bool MaterialLibrary::validate(const nlohmann::json& materials, std::string* error) const {
    if (!materials.is_object()) {
        if (error) *error = "materials must be a map of id -> material";
        return false;
    }
    std::map<std::string, MaterialInfo> known = m_materials;
    for (auto it = materials.begin(); it != materials.end(); ++it) {
        MaterialInfo m;
        if (!parseOne(it.key(), it.value(), known, m, error)) return false;
        known[m.id] = m;
    }
    return true;
}

bool MaterialLibrary::add(const nlohmann::json& materials, std::string* error) {
    if (!validate(materials, error)) return false;
    for (auto it = materials.begin(); it != materials.end(); ++it) {
        MaterialInfo m;
        if (!parseOne(it.key(), it.value(), m_materials, m, nullptr)) continue; // validate() above passed, so this is only a guard
        if (!m_materials.count(m.id)) m_order.push_back(m.id);
        applyLook(m);
        m_materials[m.id] = std::move(m);
    }
    ++m_revision;
    return true;
}

void MaterialLibrary::applyLook(MaterialInfo& m) const {
    const auto it = m_looks.find(m.id);
    if (it == m_looks.end()) return;
    const MaterialLook& look = it->second;
    if (look.texture) m.texture = *look.texture;
    if (look.textureSize) m.textureSize = *look.textureSize;
    if (look.textureTint) m.textureTint = *look.textureTint;
}

void MaterialLibrary::setLook(const std::string& id, const MaterialLook& look) {
    if (id.empty()) return;
    MaterialLook& mine = m_looks[id];
    if (look.texture) mine.texture = look.texture;
    if (look.textureSize) mine.textureSize = std::clamp(*look.textureSize, 0.05f, 100.0f);
    if (look.textureTint) mine.textureTint = glm::clamp(*look.textureTint, glm::vec3(0.0f), glm::vec3(1.0f));
    if (auto it = m_materials.find(id); it != m_materials.end()) applyLook(it->second);
    ++m_revision;
}

bool MaterialLibrary::addLooks(const nlohmann::json& looks, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!looks.is_object()) return fail("material looks must be a map of id -> look");
    std::map<std::string, MaterialLook> read;
    for (auto it = looks.begin(); it != looks.end(); ++it) {
        const auto& v = it.value();
        if (!v.is_object()) return fail("material '" + it.key() + "': a look is a map of fields");
        MaterialLook look;
        for (auto f = v.begin(); f != v.end(); ++f) {
            if (f.key() == "texture" && f->is_string()) {
                look.texture = f->get<std::string>();
            } else if (f.key() == "texture_size" && f->is_number()) {
                look.textureSize = f->get<float>();
            } else if (f.key() == "texture_tint" && f->is_array() && f->size() == 3 && (*f)[0].is_number() && (*f)[1].is_number() && (*f)[2].is_number()) {
                look.textureTint = glm::vec3((*f)[0].get<float>(), (*f)[1].get<float>(), (*f)[2].get<float>());
            } else {
                return fail("material '" + it.key() + "': a look has texture (text), texture_size (m) and texture_tint ([r, g, b])");
            }
        }
        read[it.key()] = std::move(look);
    }
    for (const auto& [id, look] : read) setLook(id, look);
    return true;
}

nlohmann::json MaterialLibrary::looksJson() const {
    nlohmann::json out = nlohmann::json::object();
    for (const auto& [id, look] : m_looks) {
        nlohmann::json& v = out[id] = nlohmann::json::object();
        if (look.texture) v["texture"] = *look.texture;
        if (look.textureSize) v["texture_size"] = *look.textureSize;
        if (look.textureTint) v["texture_tint"] = { look.textureTint->r, look.textureTint->g, look.textureTint->b };
    }
    return out;
}

bool MaterialLibrary::load(const std::filesystem::path& file, std::string* error) {
    nlohmann::json data;
    std::string why;
    if (!datafile::loadFile(file, data, &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    if (!add(data, &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    return true;
}

const MaterialInfo* MaterialLibrary::find(const std::string& id) const {
    auto it = m_materials.find(id);
    return it == m_materials.end() ? nullptr : &it->second;
}

std::vector<std::string> MaterialLibrary::names() const { return m_order; }

nlohmann::json MaterialLibrary::toJson(const MaterialInfo& m) {
    return {
        { "label", m.label },       { "about", m.about },           { "density", m.density },
        { "compression", m.compression }, { "tension", m.tension }, { "shear", m.shear },
        { "hit_strength", m.hitStrength }, { "young", m.young },    { "poisson", m.poisson },
        { "crush_energy", m.crushEnergy }, { "breaks", breakStyleName(m.breaks) }, { "piece", m.piece }, { "grain", m.grain },
        { "dent", m.dent }, { "stretch", m.stretch }, { "crease", m.crease }, { "fold_give", m.foldGive }, { "shell", m.shell }, { "bullet_resistance", m.bulletResistance },
        { "bullet_limit", m.bulletLimit }, { "ricochet", m.ricochet },
        { "crack_strength", m.crackStrength }, { "crack_run", m.crackRun }, { "tear_strain", m.tearStrain }, { "contact_time", m.contactTime }, { "bend_strength", m.bendStrength },
        { "cell_spread", m.cellSpread },
        { "rubble_friction", m.rubbleFriction }, { "rubble_bounce", m.rubbleBounce }, { "rubble_spin_loss", m.rubbleSpinLoss }, { "rubble_weight", m.rubbleWeight },
        { "color", { m.color.r, m.color.g, m.color.b } }, { "metallic", m.metallic }, { "roughness", m.roughness },
        { "sound", m.sound },       { "particles", m.particles },
        { "texture", m.texture },   { "texture_size", m.textureSize },
        { "texture_tint", { m.textureTint.r, m.textureTint.g, m.textureTint.b } },
    };
}

} // namespace khy
