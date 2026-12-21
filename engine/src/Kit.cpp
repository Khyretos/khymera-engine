// Kit tags (khy/Kit.h, task 171, docs/KITS.md). The first guess reads a piece's name the way a
// person skims a pack: the category after SM_/SK_ (Env, Prop, Bld, Wep, Item, Veh), then the
// first word that names a thing (Wall, Door, Torch, Chest ...), a few later words that refine it
// (a wall with a door frame is a doorway, a wall's corner is a corner) and words that are only
// descriptions (Stone, Large, Ornate) kept as tags. Bounds, when measured, give the footprint in
// grid cells, the pivot and the sockets. Synty names its pieces this way in every POLYGON pack;
// the rules are written anew here from the packs' file lists (no tool's rules copied).
#include "khy/Kit.h"
#include "khy/Isolation.h"
#include "khy/Parse.h"

#include "khy/ModelShape.h"
#include "khy/RuntimeFolder.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <system_error>
#include <tuple>
#include <utility>

namespace khy::kit {

namespace {

constexpr std::array<const char*, static_cast<size_t>(Role::Count)> kRoleNames{
    "floor", "wall", "corner", "door", "window", "stair", "ceiling", "roof", "pillar", "trim",
    "road", "path", "sidewalk", "building",
    "light", "plant", "rock", "water",
    "prop", "furniture", "container", "vehicle", "character", "weapon", "item", "effect", "backdrop",
};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isNumber(const std::string& w) {
    if (w.empty()) return false;
    // "01", "010", "03a": a number with at most one letter after it.
    size_t digits = 0;
    while (digits < w.size() && std::isdigit(static_cast<unsigned char>(w[digits]))) ++digits;
    return digits > 0 && w.size() - digits <= 1;
}

// How a word names a thing. strong: it decides even after another word (a grass path is a path);
// normal: the first one decides; weak: only when nothing else did (Stone_Lantern is a lantern).
enum class Strength : uint8_t { Weak, Normal, Strong };
struct Word {
    const char* word;
    Role role;
    Strength strength;
    const char* tags; // game words it adds, space separated
};

// Lower-case words. Order doesn't matter: the name's word order does.
const std::vector<Word>& wordTable() {
    static const std::vector<Word> t = {
        // Structure.
        { "floor", Role::Floor, Strength::Normal, "" }, { "tiles", Role::Floor, Strength::Normal, "" },
        { "tile", Role::Floor, Strength::Normal, "" }, { "grate", Role::Floor, Strength::Normal, "" },
        { "platform", Role::Floor, Strength::Normal, "" }, { "ground", Role::Floor, Strength::Weak, "" },
        { "wall", Role::Wall, Strength::Normal, "" }, { "walls", Role::Wall, Strength::Normal, "" },
        { "wallpanel", Role::Wall, Strength::Normal, "" }, { "cave", Role::Wall, Strength::Normal, "" },
        { "fence", Role::Wall, Strength::Normal, "" }, { "spikefence", Role::Wall, Strength::Normal, "" },
        { "brick", Role::Wall, Strength::Weak, "" }, { "tunnel", Role::Wall, Strength::Normal, "" },
        { "minetunnel", Role::Wall, Strength::Normal, "" },
        { "corner", Role::Corner, Strength::Weak, "" },
        { "door", Role::Door, Strength::Normal, "interactable openable" }, { "doors", Role::Door, Strength::Normal, "interactable openable" },
        { "gate", Role::Door, Strength::Normal, "interactable openable" }, { "portcullis", Role::Door, Strength::Normal, "interactable openable" },
        { "archway", Role::Door, Strength::Normal, "" }, { "entrance", Role::Door, Strength::Normal, "" },
        { "hatch", Role::Door, Strength::Normal, "interactable openable" },
        { "window", Role::Window, Strength::Normal, "breakable" },
        { "stairs", Role::Stair, Strength::Normal, "" }, { "stair", Role::Stair, Strength::Normal, "" },
        { "spiralstairs", Role::Stair, Strength::Normal, "" }, { "steps", Role::Stair, Strength::Normal, "" },
        { "ladder", Role::Stair, Strength::Normal, "climbable interactable" }, { "fireescape", Role::Stair, Strength::Normal, "climbable" },
        { "ceiling", Role::Ceiling, Strength::Normal, "" }, { "underside", Role::Ceiling, Strength::Normal, "" },
        { "roof", Role::Roof, Strength::Normal, "" }, { "skylight", Role::Roof, Strength::Normal, "" },
        { "pillar", Role::Pillar, Strength::Normal, "" }, { "column", Role::Pillar, Strength::Normal, "" },
        { "support", Role::Pillar, Strength::Normal, "" }, { "supports", Role::Pillar, Strength::Normal, "" },
        { "beam", Role::Pillar, Strength::Normal, "" }, { "pole", Role::Pillar, Strength::Weak, "" },
        { "reinforedpole", Role::Pillar, Strength::Normal, "" }, { "obelisk", Role::Pillar, Strength::Normal, "" },
        { "trim", Role::Trim, Strength::Normal, "" }, { "edge", Role::Trim, Strength::Weak, "" },
        { "railing", Role::Trim, Strength::Normal, "" }, { "cornice", Role::Trim, Strength::Normal, "" },
        { "cover", Role::Trim, Strength::Normal, "" }, { "awning", Role::Trim, Strength::Normal, "" },
        { "divider", Role::Trim, Strength::Normal, "" }, { "barrier", Role::Trim, Strength::Normal, "" },
        // Streets.
        { "road", Role::Road, Strength::Strong, "" }, { "crossing", Role::Road, Strength::Normal, "" },
        { "median", Role::Road, Strength::Normal, "" }, { "street", Role::Road, Strength::Weak, "" },
        { "minetrack", Role::Road, Strength::Normal, "" },
        { "path", Role::Path, Strength::Strong, "" },
        { "sidewalk", Role::Sidewalk, Strength::Strong, "" }, { "pavement", Role::Sidewalk, Strength::Strong, "" },
        { "kerb", Role::Sidewalk, Strength::Normal, "" }, { "curb", Role::Sidewalk, Strength::Normal, "" },
        { "bridge", Role::Floor, Strength::Weak, "" },
        // Buildings.
        { "apartment", Role::Building, Strength::Normal, "" }, { "shop", Role::Building, Strength::Normal, "" },
        { "officeold", Role::Building, Strength::Normal, "" }, { "officesquare", Role::Building, Strength::Normal, "" },
        { "officeround", Role::Building, Strength::Normal, "" }, { "officeoctagon", Role::Building, Strength::Normal, "" },
        { "office", Role::Building, Strength::Weak, "" }, { "house", Role::Building, Strength::Normal, "" },
        { "tower", Role::Building, Strength::Normal, "" }, { "station", Role::Building, Strength::Normal, "" },
        { "cityhall", Role::Building, Strength::Normal, "" }, { "spire", Role::Building, Strength::Normal, "" },
        { "tent", Role::Building, Strength::Normal, "" }, { "subwayentrance", Role::Building, Strength::Normal, "" },
        { "building", Role::Building, Strength::Normal, "" }, { "construction", Role::Building, Strength::Weak, "" },
        // Light.
        { "torch", Role::Light, Strength::Normal, "light-source" }, { "torchstick", Role::Light, Strength::Normal, "light-source" },
        { "candle", Role::Light, Strength::Normal, "light-source" }, { "candles", Role::Light, Strength::Normal, "light-source" },
        { "lantern", Role::Light, Strength::Normal, "light-source" }, { "lamp", Role::Light, Strength::Normal, "light-source" },
        { "brazier", Role::Light, Strength::Normal, "light-source" }, { "chandelier", Role::Light, Strength::Normal, "light-source" },
        { "lightpole", Role::Light, Strength::Normal, "light-source" }, { "light", Role::Light, Strength::Normal, "light-source" },
        { "lights", Role::Light, Strength::Normal, "light-source" }, { "glowingorb", Role::Light, Strength::Normal, "light-source" },
        { "bonfire", Role::Light, Strength::Normal, "light-source" }, { "fireplace", Role::Light, Strength::Normal, "light-source" },
        { "firepit", Role::Light, Strength::Normal, "light-source" }, { "trafficlight", Role::Light, Strength::Normal, "light-source" },
        { "lightray", Role::Effect, Strength::Normal, "" },
        // Plants.
        { "tree", Role::Plant, Strength::Normal, "" }, { "palmtree", Role::Plant, Strength::Normal, "" },
        { "bush", Role::Plant, Strength::Normal, "" }, { "shrub", Role::Plant, Strength::Normal, "" },
        { "grass", Role::Plant, Strength::Normal, "" }, { "flower", Role::Plant, Strength::Normal, "" },
        { "flowers", Role::Plant, Strength::Normal, "" }, { "mushroom", Role::Plant, Strength::Normal, "" },
        { "mushrooms", Role::Plant, Strength::Normal, "" }, { "vine", Role::Plant, Strength::Normal, "climbable" },
        { "vines", Role::Plant, Strength::Normal, "climbable" }, { "plant", Role::Plant, Strength::Normal, "" },
        { "potplant", Role::Plant, Strength::Normal, "breakable" }, { "planter", Role::Plant, Strength::Normal, "" },
        { "planterwindow", Role::Plant, Strength::Normal, "" }, { "hedge", Role::Plant, Strength::Normal, "" },
        { "moss", Role::Plant, Strength::Normal, "" }, { "roots", Role::Plant, Strength::Normal, "" },
        { "gardenbox", Role::Plant, Strength::Normal, "" }, { "shrooms", Role::Plant, Strength::Normal, "" },
        // Rock and water.
        { "rock", Role::Rock, Strength::Normal, "" }, { "rocks", Role::Rock, Strength::Normal, "" },
        { "rockpile", Role::Rock, Strength::Normal, "" }, { "stalagmite", Role::Rock, Strength::Normal, "" },
        { "stalactite", Role::Rock, Strength::Normal, "" }, { "rubble", Role::Rock, Strength::Normal, "" },
        { "boulder", Role::Rock, Strength::Normal, "" }, { "cliff", Role::Rock, Strength::Normal, "" },
        { "groundmound", Role::Rock, Strength::Normal, "" }, { "volcanic", Role::Rock, Strength::Normal, "" },
        { "pit", Role::Rock, Strength::Weak, "" }, { "stone", Role::Rock, Strength::Weak, "" },
        { "water", Role::Water, Strength::Normal, "" }, { "wateredge", Role::Water, Strength::Normal, "" },
        { "canal", Role::Water, Strength::Normal, "" }, { "fountain", Role::Water, Strength::Normal, "" },
        // Furniture.
        { "table", Role::Furniture, Strength::Normal, "breakable" }, { "stonetable", Role::Furniture, Strength::Normal, "" },
        { "picnictable", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "chair", Role::Furniture, Strength::Normal, "sittable interactable breakable" },
        { "stonechair", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "stool", Role::Furniture, Strength::Normal, "sittable interactable breakable" },
        { "bench", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "parkbench", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "couch", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "sofa", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "deckchair", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "throne", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "bed", Role::Furniture, Strength::Normal, "sittable interactable" },
        { "desk", Role::Furniture, Strength::Normal, "" }, { "shelf", Role::Furniture, Strength::Normal, "" },
        { "bookcase", Role::Furniture, Strength::Normal, "" }, { "cabinet", Role::Furniture, Strength::Normal, "openable interactable" },
        { "display", Role::Furniture, Strength::Normal, "" }, { "rug", Role::Furniture, Strength::Normal, "" },
        { "weaponrack", Role::Furniture, Strength::Normal, "" },
        // Containers.
        { "chest", Role::Container, Strength::Normal, "openable interactable" },
        { "coffin", Role::Container, Strength::Normal, "openable interactable" },
        { "barrel", Role::Container, Strength::Normal, "breakable" }, { "crate", Role::Container, Strength::Normal, "breakable" },
        { "box", Role::Container, Strength::Normal, "breakable" }, { "carboardbox", Role::Container, Strength::Normal, "garbage breakable pickup interactable" },
        { "cardboardbox", Role::Container, Strength::Normal, "garbage breakable pickup interactable" },
        { "vase", Role::Container, Strength::Normal, "breakable" }, { "urn", Role::Container, Strength::Normal, "breakable" },
        { "jar", Role::Container, Strength::Normal, "breakable" }, { "pot", Role::Container, Strength::Normal, "breakable" },
        { "cauldron", Role::Container, Strength::Normal, "" }, { "vessel", Role::Container, Strength::Normal, "breakable" },
        { "trashbin", Role::Container, Strength::Normal, "interactable" }, { "trashcan", Role::Container, Strength::Normal, "interactable" },
        { "bin", Role::Container, Strength::Normal, "interactable" }, { "skip", Role::Container, Strength::Normal, "" },
        { "mailbox", Role::Container, Strength::Normal, "interactable" }, { "basket", Role::Container, Strength::Normal, "pickup interactable" },
        { "bucket", Role::Container, Strength::Normal, "pickup interactable" }, { "sack", Role::Container, Strength::Normal, "pickup interactable" },
        { "bags", Role::Container, Strength::Normal, "pickup interactable" }, { "bag", Role::Container, Strength::Normal, "pickup interactable" },
        { "cage", Role::Container, Strength::Normal, "" },
        // Vehicles.
        { "car", Role::Vehicle, Strength::Normal, "" }, { "van", Role::Vehicle, Strength::Normal, "" },
        { "truck", Role::Vehicle, Strength::Normal, "" }, { "bus", Role::Vehicle, Strength::Weak, "" },
        { "minecart", Role::Vehicle, Strength::Normal, "" }, { "cart", Role::Vehicle, Strength::Normal, "" },
        { "boat", Role::Vehicle, Strength::Normal, "" }, { "bike", Role::Vehicle, Strength::Normal, "" },
        // Weapons (grips by kind: guessGrip).
        { "sword", Role::Weapon, Strength::Normal, "pickup" }, { "straightsword", Role::Weapon, Strength::Normal, "pickup" },
        { "greatsword", Role::Weapon, Strength::Normal, "pickup" }, { "longsword", Role::Weapon, Strength::Normal, "pickup" },
        { "brokensword", Role::Weapon, Strength::Normal, "pickup" }, { "doublesword", Role::Weapon, Strength::Normal, "pickup" },
        { "cutlass", Role::Weapon, Strength::Normal, "pickup" }, { "machete", Role::Weapon, Strength::Normal, "pickup" },
        { "dagger", Role::Weapon, Strength::Normal, "pickup" }, { "knife", Role::Weapon, Strength::Normal, "pickup" },
        { "shiv", Role::Weapon, Strength::Normal, "pickup" }, { "cleaver", Role::Weapon, Strength::Normal, "pickup" },
        { "axe", Role::Weapon, Strength::Normal, "pickup" }, { "handaxe", Role::Weapon, Strength::Normal, "pickup" },
        { "greataxe", Role::Weapon, Strength::Normal, "pickup" }, { "hammer", Role::Weapon, Strength::Normal, "pickup" },
        { "warhammer", Role::Weapon, Strength::Normal, "pickup" }, { "mace", Role::Weapon, Strength::Normal, "pickup" },
        { "club", Role::Weapon, Strength::Normal, "pickup" }, { "baton", Role::Weapon, Strength::Normal, "pickup" },
        { "bar", Role::Weapon, Strength::Weak, "pickup" }, { "spear", Role::Weapon, Strength::Normal, "pickup" },
        { "halberd", Role::Weapon, Strength::Normal, "pickup" }, { "halberdl", Role::Weapon, Strength::Normal, "pickup" },
        { "staff", Role::Weapon, Strength::Normal, "pickup" }, { "wand", Role::Weapon, Strength::Normal, "pickup" },
        { "waraxe", Role::Weapon, Strength::Normal, "pickup" }, { "longwaraxe", Role::Weapon, Strength::Normal, "pickup" },
        { "shortwaraxe", Role::Weapon, Strength::Normal, "pickup" }, { "pike", Role::Weapon, Strength::Normal, "pickup" },
        { "longbow", Role::Weapon, Strength::Normal, "pickup" },
        { "quiver", Role::Item, Strength::Normal, "pickup inventory interactable" }, { "sheath", Role::Item, Strength::Normal, "pickup inventory interactable" }, { "shield", Role::Weapon, Strength::Normal, "pickup" },
        { "bow", Role::Weapon, Strength::Normal, "pickup" }, { "crossbow", Role::Weapon, Strength::Normal, "pickup" },
        { "arrow", Role::Weapon, Strength::Normal, "pickup inventory" }, { "scissors", Role::Weapon, Strength::Normal, "pickup" },
        { "banner", Role::Prop, Strength::Normal, "" }, { "warbanner", Role::Item, Strength::Normal, "" },
        // Items.
        { "potion", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "coins", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "coin", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "key", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "vial", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "scroll", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "book", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "bookpile", Role::Item, Strength::Normal, "" },
        { "jewel", Role::Item, Strength::Normal, "pickup inventory interactable treasure" },
        { "inkwell", Role::Item, Strength::Normal, "pickup interactable" },
        { "smartphone", Role::Item, Strength::Normal, "pickup inventory interactable" },
        { "soda", Role::Item, Strength::Normal, "garbage pickup interactable" },
        { "buger", Role::Item, Strength::Normal, "garbage pickup interactable" },
        { "burger", Role::Item, Strength::Normal, "garbage pickup interactable" },
        { "newspaper", Role::Item, Strength::Normal, "garbage pickup interactable" },
        { "paper", Role::Item, Strength::Normal, "garbage pickup interactable" },
        { "trashbag", Role::Item, Strength::Normal, "garbage pickup interactable" },
        { "bottle", Role::Item, Strength::Normal, "garbage pickup interactable breakable" },
        { "cone", Role::Prop, Strength::Normal, "pickup interactable" },
        // Props that name what they are (so they are not the fallback).
        { "gem", Role::Prop, Strength::Normal, "treasure" }, { "bone", Role::Prop, Strength::Normal, "" },
        { "bonepile", Role::Prop, Strength::Normal, "" }, { "skeleton", Role::Prop, Strength::Normal, "" },
        { "statue", Role::Prop, Strength::Normal, "" }, { "alter", Role::Prop, Strength::Normal, "interactable" },
        { "altar", Role::Prop, Strength::Normal, "interactable" }, { "rune", Role::Prop, Strength::Normal, "" },
        { "trap", Role::Prop, Strength::Normal, "" }, { "toture", Role::Prop, Strength::Normal, "" },
        { "torture", Role::Prop, Strength::Normal, "" }, { "chain", Role::Prop, Strength::Normal, "" },
        { "log", Role::Prop, Strength::Normal, "" }, { "plank", Role::Prop, Strength::Normal, "pickup interactable" },
        { "forge", Role::Prop, Strength::Normal, "interactable" }, { "lever", Role::Prop, Strength::Normal, "interactable" },
        { "switchboard", Role::Prop, Strength::Normal, "interactable" }, { "tech", Role::Prop, Strength::Weak, "" },
        { "sign", Role::Prop, Strength::Normal, "" }, { "largesign", Role::Prop, Strength::Normal, "" },
        { "billboard", Role::Prop, Strength::Normal, "" }, { "poster", Role::Prop, Strength::Normal, "" },
        { "hydrant", Role::Prop, Strength::Normal, "" }, { "busstop", Role::Prop, Strength::Normal, "" },
        { "hotdogstand", Role::Prop, Strength::Normal, "" }, { "atm", Role::Prop, Strength::Normal, "interactable" },
        { "phones", Role::Prop, Strength::Normal, "interactable" }, { "parkingmeter", Role::Prop, Strength::Normal, "interactable" },
        { "umbrella", Role::Prop, Strength::Normal, "" }, { "parasol", Role::Prop, Strength::Normal, "" },
        { "pallet", Role::Prop, Strength::Normal, "" }, { "pipe", Role::Prop, Strength::Normal, "" },
        { "vents", Role::Prop, Strength::Normal, "" }, { "aircon", Role::Prop, Strength::Normal, "" },
        { "satdish", Role::Prop, Strength::Normal, "" }, { "manhole", Role::Prop, Strength::Normal, "" },
        { "powerbox", Role::Prop, Strength::Normal, "" }, { "washingline", Role::Prop, Strength::Normal, "" },
        { "securitycamera", Role::Prop, Strength::Normal, "" }, { "drum", Role::Prop, Strength::Normal, "" },
        { "rotisserie", Role::Prop, Strength::Normal, "" }, { "meat", Role::Prop, Strength::Normal, "" },
        { "spikes", Role::Prop, Strength::Weak, "" }, { "branch", Role::Prop, Strength::Normal, "pickup interactable" },
        { "bolt", Role::Prop, Strength::Normal, "" }, { "weight", Role::Prop, Strength::Normal, "" },
        { "bricks", Role::Prop, Strength::Normal, "pickup interactable" },
        { "sidewalkpoles", Role::Prop, Strength::Normal, "" }, { "watertower", Role::Prop, Strength::Normal, "" },
        { "power", Role::Prop, Strength::Weak, "" },
        // Backdrops and effects.
        { "background", Role::Backdrop, Strength::Normal, "" }, { "skyline", Role::Backdrop, Strength::Normal, "" },
        { "backdrop", Role::Backdrop, Strength::Normal, "" },
        { "particle", Role::Effect, Strength::Weak, "" }, { "electricity", Role::Effect, Strength::Normal, "" },
    };
    return t;
}

const Word* lookup(const std::string& w) {
    static const std::map<std::string, const Word*> byWord = [] {
        std::map<std::string, const Word*> m;
        for (const Word& x : wordTable()) m[x.word] = &x;
        return m;
    }();
    const auto it = byWord.find(w);
    return it == byWord.end() ? nullptr : it->second;
}

// Joined CamelCase words that the table knows as one ("DoorDouble" -> door + double is split,
// but "TorchStick" is one thing: a torch on a stick). Tried before the split parts.
std::string joinedKnown(const std::vector<std::string>& parts, size_t i, size_t& used) {
    for (size_t n = std::min<size_t>(3, parts.size() - i); n >= 2; --n) {
        std::string s;
        for (size_t k = 0; k < n; ++k) s += lower(parts[i + k]);
        if (lookup(s)) {
            used = n;
            return s;
        }
    }
    used = 1;
    return lower(parts[i]);
}

void addTag(std::vector<std::string>& tags, const std::string& tag) {
    if (tag.empty()) return;
    if (std::find(tags.begin(), tags.end(), tag) == tags.end()) tags.push_back(tag);
}
void addTags(std::vector<std::string>& tags, const char* list) {
    std::istringstream in(list);
    std::string t;
    while (in >> t) addTag(tags, t);
}

// The category word after SM_/SK_ and what it says.
enum class Category : uint8_t { None, Env, Prop, Bld, Veh, Wep, Item, Chr, Skinned, Fx };

Category categoryOf(const std::string& w) {
    if (w == "env" || w == "generic") return Category::Env;
    if (w == "prop" || w == "props") return Category::Prop;
    if (w == "bld" || w == "building") return Category::Bld;
    if (w == "veh") return Category::Veh;
    if (w == "wep") return Category::Wep;
    if (w == "item") return Category::Item;
    if (w == "chr") return Category::Chr;
    return Category::None;
}

// Plainness: how many words describe it, from its name (the fewer, the plainer: SM_Env_Wall_01
// over SM_Env_Wall_Window_Bars_01). The category word and the numbers don't count.
int plainness(const std::string& name) {
    const std::vector<std::string> parts = words(name);
    int n = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
        const std::string w = lower(parts[i]);
        if (isNumber(w)) continue;
        if (i > 0 && w.size() == 1 && isNumber(lower(parts[i - 1])) && std::islower(static_cast<unsigned char>(parts[i][0]))) continue;
        if (i == 0 && (w == "sm" || w == "sk" || w == "fx" || w == "pt" || w == "bp")) continue;
        if (i <= 1 && categoryOf(w) != Category::None) continue;
        ++n;
    }
    return n;
}
int plainness(const Piece& p) { return plainness(p.name); }

// The words that name a role itself: a plain "wall" before a "cave" that is a wall.
bool namesItsRole(const Piece& p) {
    static const std::map<Role, std::vector<std::string>> own = {
        { Role::Floor, { "floor", "tiles", "tile" } }, { Role::Wall, { "wall" } }, { Role::Door, { "door" } },
        { Role::Stair, { "stairs", "stair" } }, { Role::Ceiling, { "ceiling" } }, { Role::Roof, { "roof" } },
        { Role::Pillar, { "pillar" } }, { Role::Road, { "road" } }, { Role::Sidewalk, { "sidewalk" } },
        { Role::Path, { "path" } }, { Role::Window, { "window" } }, { Role::Corner, { "corner" } },
    };
    const auto it = own.find(p.role);
    if (it == own.end()) return true;
    for (const std::string& w : it->second)
        if (p.has(w)) return true;
    return false;
}


} // namespace

const char* roleName(Role role) {
    const size_t i = static_cast<size_t>(role);
    return i < kRoleNames.size() ? kRoleNames[i] : "prop";
}

bool roleFromName(const std::string& name, Role& out) {
    for (size_t i = 0; i < kRoleNames.size(); ++i)
        if (name == kRoleNames[i]) {
            out = static_cast<Role>(i);
            return true;
        }
    return false;
}

bool Piece::has(const std::string& tag) const { return std::find(tags.begin(), tags.end(), tag) != tags.end(); }

const Piece* Kit::find(const std::string& name) const {
    for (const Piece& p : pieces)
        if (p.name == name) return &p;
    return nullptr;
}
Piece* Kit::find(const std::string& name) {
    for (Piece& p : pieces)
        if (p.name == name) return &p;
    return nullptr;
}

std::vector<std::string> words(const std::string& name) {
    std::vector<std::string> out;
    std::string cur;
    auto flush = [&] {
        if (!cur.empty()) out.push_back(cur);
        cur.clear();
    };
    for (size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if (c == '_' || c == ' ' || c == '-' || c == '.') {
            flush();
            continue;
        }
        const bool up = std::isupper(static_cast<unsigned char>(c)) != 0;
        const bool digit = std::isdigit(static_cast<unsigned char>(c)) != 0;
        if (!cur.empty()) {
            const char prev = cur.back();
            const bool prevLower = std::islower(static_cast<unsigned char>(prev)) != 0;
            const bool prevDigit = std::isdigit(static_cast<unsigned char>(prev)) != 0;
            // A new word at a capital after a small letter (DoorDouble), or at a digit after letters
            // (Tiles010 is rare, but Cube1 happens); letters after digits stay with them (03a).
            if ((up && prevLower) || (digit && !prevDigit)) flush();
        }
        cur += c;
    }
    flush();
    for (std::string& w : out) {
        const std::string l = lower(w);
        if (l == "coner") w = "Corner"; // SM_Env_Wall_End_Coner_Inner_01
    }
    return out;
}

Piece guess(const std::string& name) {
    Piece p;
    p.name = name;
    const std::vector<std::string> parts = words(name);
    // The family and number: the last number word (Chest_01_Lid: family Chest, variant 1, then "lid").
    {
        int last = -1;
        for (size_t i = 0; i < parts.size(); ++i)
            if (isNumber(parts[i])) last = static_cast<int>(i);
        if (last >= 0) {
            p.variant = khy::toInt(parts[static_cast<size_t>(last)].c_str());
            const size_t cut = name.rfind(parts[static_cast<size_t>(last)]);
            std::string fam = name.substr(0, cut);
            while (!fam.empty() && (fam.back() == '_' || fam.back() == ' ')) fam.pop_back();
            p.family = fam;
        } else {
            p.family = name;
        }
    }
    size_t i = 0;
    Category cat = Category::None;
    if (!parts.empty()) {
        const std::string first = lower(parts[0]);
        if (first == "sk" || first == "character" || first == "characters") { cat = Category::Skinned; i = 1; }
        else if (first == "fx") { cat = Category::Fx; i = 1; }
        else if (first == "sm" || first == "pt" || first == "bp") i = 1;
        if (cat == Category::None && i < parts.size()) {
            const Category c = categoryOf(lower(parts[i]));
            if (c != Category::None) { cat = c; ++i; }
        }
        // SK_Chr_..., SM_Chr_Attach_...: a character (skinned) or a character's attachment (item).
        if (cat == Category::Skinned && i < parts.size() && (lower(parts[i]) == "chr" || lower(parts[i]) == "character")) ++i;
    }
    // The describing words: lower case, numbers left out; known joined words kept joined.
    std::vector<std::string> desc;
    for (size_t k = i; k < parts.size();) {
        if (isNumber(parts[k])) {
            ++k;
            // A small letter after the number is the variant's colour or look (Polytope's PT_Sword_01_a).
            if (k < parts.size() && parts[k].size() == 1 && std::islower(static_cast<unsigned char>(parts[k][0]))) ++k;
            continue;
        }
        size_t used = 1;
        const std::string w = joinedKnown(parts, k, used);
        desc.push_back(w);
        // A joined word's parts are tags too: a ParkBench is a bench, a WarHammer a hammer.
        if (used > 1)
            for (size_t q = 0; q < used; ++q) addTag(p.tags, lower(parts[k + q]));
        k += used;
    }
    for (const std::string& w : desc) addTag(p.tags, w);
    // Suffix words that say "part of another piece" or "another look of it".
    if (p.has("glass") && cat != Category::Prop) addTag(p.tags, "glass-part");
    if (p.has("lid")) addTag(p.tags, "part");
    if (p.has("particle")) addTag(p.tags, "effect-part");
    if (p.has("texture")) addTag(p.tags, "texture-variant");
    if (p.has("double") && p.has("sided")) addTag(p.tags, "double-sided");

    auto decide = [&](Role role, const std::string& why) {
        p.role = role;
        p.rule = why;
    };
    switch (cat) {
    case Category::Skinned: decide(Role::Character, "a skinned character (SK_ / Character_)"); break;
    case Category::Fx: decide(Role::Effect, "an effect (FX_)"); break;
    case Category::Veh: decide(Role::Vehicle, "category Veh"); break;
    case Category::Wep: decide(Role::Weapon, "category Wep"); addTag(p.tags, "pickup"); break;
    default: {
        const Word* chosen = nullptr;
        const Word* weak = nullptr;
        size_t at = 0;
        for (size_t k = 0; k < desc.size(); ++k) {
            const Word* w = lookup(desc[k]);
            if (!w) continue;
            // A prop's structure words say where it hangs, not what it is (SM_Prop_Wall_Banner_01).
            // (and its street and shop words what it belongs to: SM_Prop_Sidewalk_Panel, SM_Prop_ShopInterior_Display).
            if (cat == Category::Prop) {
                static const std::set<std::string> where = { "wall", "walls", "floor", "ceiling", "roof", "sidewalk", "road", "street", "path", "shop", "building" };
                if (where.count(desc[k])) {
                    if (w->role == Role::Wall) addTag(p.tags, "wall-mounted");
                    continue;
                }
            }
            if (w->strength == Strength::Weak) {
                if (!weak) weak = w;
                continue;
            }
            if (!chosen || (w->strength == Strength::Strong && chosen->strength != Strength::Strong && cat != Category::Prop)) {
                chosen = w;
                at = k;
            }
        }
        if (!chosen && weak) chosen = weak;
        if (chosen) {
            decide(chosen->role, std::string("word '") + chosen->word + "'" + (chosen == weak ? " (only a weak word)" : ""));
            // Refiners: a later word that makes a wall or a building something more exact.
            for (size_t k = at + 1; k < desc.size(); ++k) {
                const std::string& w = desc[k];
                if (p.role == Role::Wall && (w == "door" || w == "doorframe" || w == "archway")) decide(Role::Door, p.rule + " then '" + w + "'");
                else if (p.role == Role::Wall && w == "trim") decide(Role::Trim, p.rule + " then 'trim'");
                else if (p.role == Role::Wall && w == "pillar") decide(Role::Pillar, p.rule + " then 'pillar'");
                else if (p.role == Role::Wall && w == "corner") decide(Role::Corner, p.rule + " then 'corner'");
                else if (p.role == Role::Wall && w == "background") decide(Role::Backdrop, p.rule + " then 'background'");
                else if (p.role == Role::Building && (w == "cover" || w == "awning")) decide(Role::Trim, p.rule + " then '" + w + "'");
                else if (p.role == Role::Building && (w == "roof")) decide(Role::Roof, p.rule + " then 'roof'");
                else if (p.role == Role::Building && (w == "stairs")) decide(Role::Stair, p.rule + " then 'stairs'");
            }
            for (const std::string& w : desc)
                if (const Word* x = lookup(w)) addTags(p.tags, x->tags);
        } else if (cat == Category::Item || cat == Category::Chr) {
            decide(Role::Item, cat == Category::Item ? "category Item" : "a character's attachment (SM_Chr_)");
        } else if (cat == Category::Bld) {
            decide(Role::Building, "category Bld");
        } else if (cat == Category::Prop) {
            decide(Role::Prop, "category Prop");
        } else {
            decide(Role::Prop, "no word it knows: a prop until a person says");
            p.fallback = true;
        }
        if (cat == Category::Item || cat == Category::Chr) {
            addTag(p.tags, "pickup");
            addTag(p.tags, "inventory");
        }
        if (p.role == Role::Light && (p.has("stick") || p.has("torchstick"))) addTag(p.tags, "handheld");
        break;
    }
    }
    if (p.role == Role::Weapon) addTag(p.tags, "pickup");
    if (p.has("pickup") || p.has("openable") || p.has("sittable") || p.has("climbable")) addTag(p.tags, "interactable");
    std::sort(p.tags.begin(), p.tags.end());
    if (p.role == Role::Weapon) {
        Grip g;
        if (guessGrip(p, g)) {
            p.hasGrip = true;
            p.grip = std::move(g);
        }
    }
    return p;
}

void measure(Piece& p, const Bounds& b, float module) {
    p.bounds = b;
    p.sockets.clear();
    if (!b.known) {
        p.cells = { 1, 1 };
        p.fitsCell = false;
        p.pivot.clear();
        return;
    }
    const glm::vec3 s = b.size();
    const float m = module > 0.0f ? module : 1.0f;
    p.cells = { std::max(1, static_cast<int>(std::lround(s.x / m))), std::max(1, static_cast<int>(std::lround(s.z / m))) };
    const bool thin = p.role == Role::Wall || p.role == Role::Door || p.role == Role::Window || p.role == Role::Trim || p.role == Role::Corner;
    if (thin) p.cells.y = 1;
    const auto fits = [&](float size, int cells) { return std::abs(size - static_cast<float>(cells) * m) <= 0.15f * m; };
    p.fitsCell = module > 0.0f && fits(s.x, p.cells.x) && (thin || fits(s.z, p.cells.y));
    // The pivot: where the origin is in the box.
    const float tolX = 0.15f * std::max(s.x, 0.01f), tolZ = 0.15f * std::max(s.z, 0.01f);
    const bool startX = std::abs(b.min.x) <= tolX && b.max.x > 0.0f;
    const bool midX = std::abs(b.min.x + b.max.x) <= tolX;
    const bool cornerZ = (std::abs(b.min.z) <= tolZ && b.max.z > 0.0f) || (std::abs(b.max.z) <= tolZ && b.min.z < 0.0f);
    const bool midZ = std::abs(b.min.z + b.max.z) <= tolZ;
    if (midX && midZ) p.pivot = "centre";
    else if (startX && cornerZ && !thin) p.pivot = "corner";
    else if (startX) p.pivot = "start";
    else p.pivot = "offset";
    // Sockets, in model space.
    const glm::vec3 c{ (b.min.x + b.max.x) * 0.5f, b.min.y, (b.min.z + b.max.z) * 0.5f };
    if (thin) {
        p.sockets.push_back({ "start", { b.min.x, b.min.y, c.z }, { -1, 0, 0 } });
        p.sockets.push_back({ "end", { b.max.x, b.min.y, c.z }, { 1, 0, 0 } });
        p.sockets.push_back({ "top", { c.x, b.max.y, c.z }, { 0, 1, 0 } });
        if (p.role == Role::Door) p.sockets.push_back({ "doorway", c, { 0, 0, 1 } });
    } else if (p.role == Role::Floor || p.role == Role::Road || p.role == Role::Sidewalk || p.role == Role::Path || p.role == Role::Ceiling || p.role == Role::Roof) {
        p.sockets.push_back({ "north", { c.x, b.max.y, b.min.z }, { 0, 0, -1 } });
        p.sockets.push_back({ "south", { c.x, b.max.y, b.max.z }, { 0, 0, 1 } });
        p.sockets.push_back({ "west", { b.min.x, b.max.y, c.z }, { -1, 0, 0 } });
        p.sockets.push_back({ "east", { b.max.x, b.max.y, c.z }, { 1, 0, 0 } });
    } else if (p.role == Role::Stair) {
        p.sockets.push_back({ "bottom", { c.x, b.min.y, b.min.z }, { 0, 0, -1 } });
        p.sockets.push_back({ "top", { c.x, b.max.y, b.max.z }, { 0, 0, 1 } });
    } else if (p.role == Role::Pillar) {
        p.sockets.push_back({ "top", { c.x, b.max.y, c.z }, { 0, 1, 0 } });
    }
    // A weapon's long axis, and its handle at the end nearer the origin: store weapons have their
    // pivot at the grip (Polytope's swords hang from it, blade down; Synty's stand on it). The
    // model's own shape (kit guess --measure, gripFromShape) settles it where it can.
    if (p.hasGrip && !p.grip.measured && p.by != "hand") {
        int axis = 1;
        if (s.x >= s.y && s.x >= s.z) axis = 0;
        else if (s.z >= s.y && s.z >= s.x) axis = 2;
        p.grip.axis = axis;
        if (p.grip.kind == "shield" || p.grip.kind == "bow" || p.grip.kind == "longbow" || p.grip.kind == "crossbow") p.grip.handleEnd = 0;
        else p.grip.handleEnd = std::abs(b.max[axis]) < std::abs(b.min[axis]) ? 1 : -1;
        p.sockets.push_back({ "hilt", glm::vec3(0.0f), glm::vec3(0.0f) });
        p.sockets.back().pos[axis] = p.grip.handleEnd > 0 ? b.max[axis] - (p.grip.hiltFrom + p.grip.hiltTo) * 0.5f * s[axis]
                                                          : b.min[axis] + (p.grip.hiltFrom + p.grip.hiltTo) * 0.5f * s[axis];
        p.sockets.back().dir[axis] = p.grip.handleEnd > 0 ? -1.0f : 1.0f; // toward the far end
    }
}

void guessModule(Kit& kit) {
    // The plainest measured wall, else floor tile, road or pavement: Synty's modules are whole
    // half metres (2.5 m, 5 m), and the pieces overlap a few centimetres at their joints (a
    // POLYGON_Dungeon wall is 5.17 m for a 5 m grid), so the width rounds to 0.5 m.
    const Piece* best = nullptr;
    for (const Role r : { Role::Wall, Role::Floor, Role::Road, Role::Sidewalk }) {
        for (const Piece& p : kit.pieces) {
            if (p.role != r || !p.bounds.known || p.has("glass-part") || p.bounds.size().x < 1.0f) continue;
            if (p.has("broken") || p.has("half") || p.has("quarter") || p.has("end")) continue;
            if (!best || std::make_tuple(plainness(p), p.variant, p.name) < std::make_tuple(plainness(*best), best->variant, best->name)) best = &p;
        }
        if (best) break;
    }
    if (!best) {
        kit.module = 0.0f;
        kit.height = 0.0f;
        return;
    }
    const glm::vec3 s = best->bounds.size();
    kit.module = std::max(0.5f, std::round(s.x * 2.0f) / 2.0f);
    kit.height = best->role == Role::Wall && best->has("wall") ? std::max(0.5f, std::round(s.y * 2.0f) / 2.0f) : 0.0f;
    kit.notes.erase(std::remove_if(kit.notes.begin(), kit.notes.end(), [](const std::string& n) { return n.rfind("module:", 0) == 0; }), kit.notes.end());
    char line[256];
    std::snprintf(line, sizeof line, "module: %.2f m from %s (%.2f x %.2f m)", static_cast<double>(kit.module), best->name.c_str(),
                  static_cast<double>(s.x), static_cast<double>(s.y));
    kit.notes.push_back(line);
}

Kit guessKit(const std::string& pack, const std::vector<std::string>& names, const std::map<std::string, Bounds>& bounds, const Kit* previous) {
    Kit kit;
    kit.pack = pack;
    if (previous) {
        kit.aliases = previous->aliases;
        kit.scale = previous->scale;
        for (const std::string& n : previous->notes)
            if (n.rfind("module:", 0) != 0) kit.notes.push_back(n);
    }
    std::set<std::string> seen;
    for (const std::string& n : names) {
        if (n.empty() || !seen.insert(n).second) continue;
        Piece p = guess(n);
        if (previous)
            if (const Piece* old = previous->find(n)) {
                if (old->by == "hand") p = *old; // a person's answer stands
                else {
                    if (!old->file.empty()) p.file = old->file;
                    p.weight = old->weight;
                    if (old->bounds.known) p.bounds = old->bounds;
                    if (old->hasGrip && old->grip.measured) p.grip = old->grip;
                }
            }
        const auto b = bounds.find(n);
        if (b != bounds.end() && p.by != "hand") p.bounds = b->second;
        kit.pieces.push_back(std::move(p));
    }
    std::sort(kit.pieces.begin(), kit.pieces.end(), [](const Piece& a, const Piece& b) { return a.name < b.name; });
    guessModule(kit);
    for (Piece& p : kit.pieces) measure(p, p.bounds, kit.module);
    return kit;
}

// ---------------------------------------------------------------- grips

bool guessGrip(const Piece& p, Grip& g) {
    if (p.role != Role::Weapon) return false;
    g = Grip{};
    auto set = [&](const char* kind, float hf, float ht, float guard, const char* strike, float sf, float st, const char* hand, const char* hands) {
        g.kind = kind;
        g.hiltFrom = hf;
        g.hiltTo = ht;
        g.guard = guard;
        g.strike = strike;
        g.strikeFrom = sf;
        g.strikeTo = st;
        g.hand = hand;
        g.hands = hands;
    };
    // The kind, from the most telling word (a WarHammer is a hammer, a GreatAxe two-handed).
    auto any = [&](std::initializer_list<const char*> ws) {
        for (const char* w : ws)
            if (p.has(w)) return true;
        return false;
    };
    if (any({ "greatsword", "longsword", "doublesword" }) || (p.has("sword") && any({ "great", "long", "large" })))
        set(p.has("longsword") ? "longsword" : "greatsword", 0.02f, 0.24f, 0.26f, "edge", 0.3f, 1.0f, "power", "both");
    else if (any({ "dagger", "knife", "shiv", "scissors" })) set("dagger", 0.03f, 0.38f, 0.40f, "point", 0.42f, 1.0f, "power", "either");
    else if (any({ "sword", "straightsword", "brokensword", "cutlass", "machete", "cleaver" }))
        set("sword", 0.02f, 0.18f, 0.20f, "edge", 0.24f, 1.0f, "power", "either");
    else if (any({ "wand" })) set("wand", 0.02f, 0.3f, -1.0f, "none", 0.0f, 0.0f, "power", "either");
    else if (any({ "greataxe", "longwaraxe" }) || (p.has("axe") && p.has("large"))) set("greataxe", 0.05f, 0.6f, -1.0f, "edge", 0.75f, 1.0f, "power", "both");
    else if (any({ "axe", "handaxe", "waraxe", "shortwaraxe" })) set("axe", 0.05f, 0.65f, -1.0f, "edge", 0.78f, 1.0f, "power", "either");
    else if (any({ "warhammer", "hammer", "mace", "club", "baton", "bar" })) {
        const bool big = p.has("large") || p.has("warhammer");
        set(p.has("mace") ? "mace" : (p.has("club") || p.has("baton") || p.has("bar")) ? "club" : "hammer", 0.05f, big ? 0.55f : 0.6f, -1.0f, "face",
            (p.has("club") || p.has("baton") || p.has("bar")) ? 0.5f : 0.75f, 1.0f, "power", big ? "both" : "either");
    } else if (any({ "spear", "halberd", "halberdl", "pike" })) set(p.has("halberd") || p.has("halberdl") ? "halberd" : "spear", 0.25f, 0.6f, -1.0f, "point", 0.85f, 1.0f, "power", "both");
    else if (any({ "staff", "banner" })) set("staff", 0.3f, 0.7f, -1.0f, "face", 0.85f, 1.0f, "power", "both");
    else if (any({ "shield" })) set("shield", 0.45f, 0.55f, -1.0f, "face", 0.0f, 1.0f, "by_handle", "either");
    else if (any({ "crossbow" })) set("crossbow", 0.2f, 0.35f, -1.0f, "none", 0.0f, 0.0f, "power", "both");
    else if (any({ "bow", "longbow" })) set(p.has("longbow") ? "longbow" : "bow", 0.45f, 0.55f, -1.0f, "none", 0.0f, 0.0f, "power", "either");
    else if (any({ "arrow" })) set("arrow", 0.0f, 0.1f, -1.0f, "point", 0.95f, 1.0f, "pinch", "either");
    else if (any({ "handle" })) set("handle", 0.05f, 0.95f, -1.0f, "none", 0.0f, 0.0f, "power", "either");
    else set("weapon", 0.05f, 0.3f, -1.0f, "edge", 0.4f, 1.0f, "power", "either");
    g.axis = 1;
    g.handleEnd = -1; // Synty and Polytope weapons stand on their handle or their point: measure() decides
    g.measured = false;
    return true;
}

Grip gripFromShape(const std::vector<glm::vec3>& points, const Grip& byName) {
    Grip g = byName;
    if (points.size() < 4) return g;
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& v : points) {
        lo = glm::min(lo, v);
        hi = glm::max(hi, v);
    }
    const glm::vec3 size = hi - lo;
    int axis = 1;
    if (size.x >= size.y && size.x >= size.z) axis = 0;
    else if (size.z >= size.y && size.z >= size.x) axis = 2;
    const float len = size[axis];
    if (len <= 1e-4f) return g;
    g.axis = axis;
    // Shields and bows: held in the middle, whichever end is which.
    if (byName.kind == "shield" || byName.kind == "bow" || byName.kind == "crossbow") {
        g.handleEnd = 0;
        g.measured = true;
        return g;
    }
    const int end = modelHandleEnd(points, axis);
    g.handleEnd = end != 0 ? end : (byName.handleEnd != 0 ? byName.handleEnd : -1);
    // The cross section along the length, from the handle's end (0) to the far end (1).
    constexpr int kSlices = 24;
    std::array<glm::vec2, kSlices> mn, mx;
    mn.fill(glm::vec2(1e30f));
    mx.fill(glm::vec2(-1e30f));
    const int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
    for (const glm::vec3& v : points) {
        float t = (v[axis] - lo[axis]) / len;
        if (g.handleEnd > 0) t = 1.0f - t;
        const int s = std::clamp(static_cast<int>(t * kSlices), 0, kSlices - 1);
        mn[static_cast<size_t>(s)] = glm::min(mn[static_cast<size_t>(s)], glm::vec2(v[a1], v[a2]));
        mx[static_cast<size_t>(s)] = glm::max(mx[static_cast<size_t>(s)], glm::vec2(v[a1], v[a2]));
    }
    std::array<float, kSlices> width{};
    for (size_t s = 0; s < kSlices; ++s) width[s] = mx[s].x >= mn[s].x ? std::max(mx[s].x - mn[s].x, mx[s].y - mn[s].y) : 0.0f;
    auto at = [&](int s) { return (static_cast<float>(s) + 0.5f) / static_cast<float>(kSlices); };
    const bool bladed = g.kind == "sword" || g.kind == "greatsword" || g.kind == "longsword" || g.kind == "dagger";
    if (bladed) {
        // The guard: the widest slice in the handle's 45%, wider than the slices round it.
        int best = -1;
        for (int s = 1; s < kSlices * 45 / 100; ++s)
            if (best < 0 || width[static_cast<size_t>(s)] > width[static_cast<size_t>(best)]) best = s;
        if (best > 0 && width[static_cast<size_t>(best)] > 1.3f * width[0]) {
            g.guard = at(best);
            g.hiltFrom = 0.02f;
            g.hiltTo = std::max(0.06f, g.guard - 0.03f);
            g.strikeFrom = std::min(0.95f, g.guard + 0.04f);
            g.strikeTo = 1.0f;
        }
    } else if (g.kind != "arrow" && g.kind != "handle") {
        // A head: from the far end back while the slices stay at least half the head's width.
        float headWidth = 0.0f;
        for (int s = kSlices * 2 / 3; s < kSlices; ++s) headWidth = std::max(headWidth, width[static_cast<size_t>(s)]);
        int s = kSlices - 1;
        while (s > kSlices / 3 && width[static_cast<size_t>(s - 1)] >= 0.5f * headWidth) --s;
        if (headWidth > 1.5f * width[0]) {
            g.strikeFrom = static_cast<float>(s) / static_cast<float>(kSlices);
            g.strikeTo = 1.0f;
            g.hiltTo = std::min(byName.hiltTo, std::max(g.hiltFrom + 0.1f, g.strikeFrom - 0.08f));
        }
    }
    g.measured = true;
    return g;
}

// ---------------------------------------------------------------- files

namespace {

using json = nlohmann::ordered_json;

float tidy(float v) { return std::round(v * 1000.0f) / 1000.0f; }
json vec(const glm::vec3& v) { return json::array({ tidy(v.x), tidy(v.y), tidy(v.z) }); }
bool readVec(const nlohmann::json& j, glm::vec3& out) {
    if (!j.is_array() || j.size() != 3) return false;
    for (const auto& x : j)
        if (!x.is_number()) return false;
    out = { j[0].get<float>(), j[1].get<float>(), j[2].get<float>() };
    return true;
}

json pieceJson(const Piece& p) {
    json j;
    j["name"] = p.name;
    if (!p.file.empty()) j["file"] = p.file;
    j["role"] = roleName(p.role);
    j["tags"] = p.tags;
    if (p.bounds.known) j["bounds"] = json::array({ vec(p.bounds.min), vec(p.bounds.max) });
    if (p.hasGrip) {
        const Grip& g = p.grip;
        json gj;
        gj["kind"] = g.kind;
        gj["axis"] = g.axis;
        gj["handleEnd"] = g.handleEnd;
        gj["hilt"] = json::array({ tidy(g.hiltFrom), tidy(g.hiltTo) });
        gj["guard"] = tidy(g.guard);
        gj["strike"] = g.strike;
        gj["strikeAt"] = json::array({ tidy(g.strikeFrom), tidy(g.strikeTo) });
        gj["hand"] = g.hand;
        gj["hands"] = g.hands;
        if (g.measured) gj["measured"] = true;
        j["grip"] = gj;
    }
    if (p.weight != 1.0f) j["weight"] = tidy(p.weight);
    j["by"] = p.by;
    if (!p.rule.empty()) j["rule"] = p.rule;
    if (p.fallback) j["fallback"] = true;
    return j;
}

} // namespace

std::string toJson(const Kit& kit) {
    // One piece a line: a person reads and fixes a kit file by hand, and a change shows as one line.
    json head;
    head["format"] = "khy.kit";
    head["version"] = 1;
    head["pack"] = kit.pack;
    head["aliases"] = kit.aliases;
    head["module"] = tidy(kit.module);
    head["height"] = tidy(kit.height);
    head["scale"] = tidy(kit.scale);
    head["source"] = kit.source;
    head["notes"] = kit.notes;
    std::string out = "{\n";
    for (auto it = head.begin(); it != head.end(); ++it) out += "  " + json(it.key()).dump() + ": " + it.value().dump() + ",\n";
    out += "  \"pieces\": [\n";
    for (size_t i = 0; i < kit.pieces.size(); ++i) out += "    " + pieceJson(kit.pieces[i]).dump() + (i + 1 < kit.pieces.size() ? ",\n" : "\n");
    out += "  ]\n}\n";
    return out;
}

bool fromJson(const std::string& text, Kit& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not JSON");
    if (j.value("format", std::string()) != "khy.kit") return fail("format is not \"khy.kit\"");
    if (j.value("version", 0) != 1) return fail("version " + std::to_string(j.value("version", 0)) + " (this engine reads 1)");
    Kit k;
    k.pack = j.value("pack", std::string());
    if (k.pack.empty()) return fail("no pack name");
    if (j.contains("aliases") && j["aliases"].is_array())
        for (const auto& a : j["aliases"])
            if (a.is_string()) k.aliases.push_back(a.get<std::string>());
    k.module = j.value("module", 0.0f);
    k.height = j.value("height", 0.0f);
    k.scale = j.value("scale", 1.0f);
    k.source = j.value("source", std::string());
    if (j.contains("notes") && j["notes"].is_array())
        for (const auto& n : j["notes"])
            if (n.is_string()) k.notes.push_back(n.get<std::string>());
    if (!j.contains("pieces") || !j["pieces"].is_array()) return fail("no pieces");
    for (const auto& pj : j["pieces"]) {
        if (!pj.is_object() || !pj.contains("name") || !pj["name"].is_string()) return fail("a piece without a name");
        const std::string name = pj["name"].get<std::string>();
        Piece p = guess(name); // family, variant and the name's words
        p.file = pj.value("file", std::string());
        const std::string role = pj.value("role", std::string());
        if (!roleFromName(role, p.role)) return fail(name + ": unknown role '" + role + "' (roles: floor, wall, door, stair, prop ...)");
        p.tags.clear();
        if (pj.contains("tags") && pj["tags"].is_array())
            for (const auto& t : pj["tags"])
                if (t.is_string()) addTag(p.tags, lower(t.get<std::string>()));
        std::sort(p.tags.begin(), p.tags.end());
        if (pj.contains("bounds")) {
            const auto& b = pj["bounds"];
            if (!b.is_array() || b.size() != 2 || !readVec(b[0], p.bounds.min) || !readVec(b[1], p.bounds.max)) return fail(name + ": bounds must be [[x,y,z],[x,y,z]]");
            p.bounds.known = true;
        }
        p.hasGrip = false;
        if (pj.contains("grip") && pj["grip"].is_object()) {
            const auto& g = pj["grip"];
            p.hasGrip = true;
            p.grip.kind = g.value("kind", std::string("weapon"));
            p.grip.axis = std::clamp(g.value("axis", 1), 0, 2);
            p.grip.handleEnd = std::clamp(g.value("handleEnd", -1), -1, 1);
            if (g.contains("hilt") && g["hilt"].is_array() && g["hilt"].size() == 2) {
                p.grip.hiltFrom = g["hilt"][0].get<float>();
                p.grip.hiltTo = g["hilt"][1].get<float>();
            }
            p.grip.guard = g.value("guard", -1.0f);
            p.grip.strike = g.value("strike", std::string("edge"));
            if (g.contains("strikeAt") && g["strikeAt"].is_array() && g["strikeAt"].size() == 2) {
                p.grip.strikeFrom = g["strikeAt"][0].get<float>();
                p.grip.strikeTo = g["strikeAt"][1].get<float>();
            }
            p.grip.hand = g.value("hand", std::string("power"));
            p.grip.hands = g.value("hands", std::string("either"));
            p.grip.measured = g.value("measured", false);
            if (p.grip.strike != "edge" && p.grip.strike != "face" && p.grip.strike != "point" && p.grip.strike != "none")
                return fail(name + ": grip strike '" + p.grip.strike + "' (edge, face, point or none)");
        }
        p.weight = pj.value("weight", 1.0f);
        p.by = pj.value("by", std::string("guess"));
        p.rule = pj.value("rule", std::string());
        p.fallback = pj.value("fallback", false);
        k.pieces.push_back(std::move(p));
    }
    std::sort(k.pieces.begin(), k.pieces.end(), [](const Piece& a, const Piece& b) { return a.name < b.name; });
    for (Piece& p : k.pieces) measure(p, p.bounds, k.module);
    out = std::move(k);
    return true;
}

bool load(const std::filesystem::path& file, Kit& out, std::string* error) {
    isolation::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "can't open " + file.string();
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string why;
    if (!fromJson(ss.str(), out, &why)) {
        if (error) *error = file.filename().string() + ": " + why;
        return false;
    }
    return true;
}

bool save(const Kit& kit, const std::filesystem::path& file, std::string* error) {
    std::error_code ec;
    if (file.has_parent_path()) khy::isolation::makeFolders(file.parent_path(), ec);
    khy::isolation::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "can't write " + file.string();
        return false;
    }
    out << toJson(kit);
    return static_cast<bool>(out);
}

// ---------------------------------------------------------------- asking

std::vector<const Piece*> matches(const Kit& kit, const Want& want) {
    std::vector<const Piece*> out;
    for (const Piece& p : kit.pieces) {
        if (p.role != want.role || p.weight <= 0.0f) continue;
        if (want.fits && !p.fitsCell) continue;
        bool ok = true;
        for (const std::string& t : want.all) ok = ok && p.has(t);
        for (const std::string& t : want.none) ok = ok && !p.has(t);
        // Parts of another piece (a shop's glass, a chest's lid, a candle's flame) are never a piece on their own.
        if (ok && (p.has("glass-part") || p.has("part") || p.has("effect-part"))) {
            bool asked = false;
            for (const std::string& t : want.all) asked = asked || t == "glass-part" || t == "part" || t == "effect-part";
            ok = asked;
        }
        if (ok) out.push_back(&p);
    }
    struct Key {
        bool own;
        int plain;
        const Piece* p;
    };
    std::vector<Key> keys;
    keys.reserve(out.size());
    for (const Piece* p : out) keys.push_back({ namesItsRole(*p), plainness(*p), p });
    std::sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) {
        if (a.own != b.own) return a.own;
        if (a.plain != b.plain) return a.plain < b.plain;
        if (a.p->variant != b.p->variant) return a.p->variant < b.p->variant;
        return a.p->name < b.p->name;
    });
    for (size_t i = 0; i < keys.size(); ++i) out[i] = keys[i].p;
    return out;
}

const Piece* pick(const Kit& kit, const Want& want) {
    const auto m = matches(kit, want);
    return m.empty() ? nullptr : m.front();
}

const Piece* pickVaried(const Kit& kit, const Want& want, float roll) {
    const auto m = matches(kit, want);
    if (m.empty()) return nullptr;
    float total = 0.0f;
    for (const Piece* p : m) total += p->weight;
    float at = std::clamp(roll, 0.0f, 0.999999f) * total;
    for (const Piece* p : m) {
        if (at < p->weight) return p;
        at -= p->weight;
    }
    return m.back();
}

// ---------------------------------------------------------------- reports

Report report(const Kit& kit) {
    Report r;
    for (const Piece& p : kit.pieces) {
        ++r.pieces;
        if (!p.fallback) ++r.named;
        if (p.bounds.known) ++r.measured;
        if (p.by == "hand") ++r.byHand;
        if (p.hasGrip) ++r.grips;
        ++r.perRole[roleName(p.role)];
    }
    return r;
}

std::string Report::text() const {
    char line[256];
    std::snprintf(line, sizeof line, "%d pieces, every one has a role; auto-guess hit rate %.1f%% (%d named by a rule, %d props by default); %d measured, %d fixed by hand, %d grips\n",
                  pieces, static_cast<double>(hitRate()) * 100.0, named, pieces - named, measured, byHand, grips);
    std::string s = line;
    s += "roles:";
    for (const auto& [role, n] : perRole) s += " " + role + " " + std::to_string(n);
    s += '\n';
    return s;
}

float accuracy(const Kit& kit, const std::map<std::string, Role>& truth, std::vector<std::string>* misses) {
    int n = 0, right = 0;
    for (const auto& [name, role] : truth) {
        const Piece* p = kit.find(name);
        if (!p) continue;
        ++n;
        if (p->role == role) ++right;
        else if (misses) misses->push_back(name + ": guessed " + roleName(p->role) + ", is " + roleName(role));
    }
    return n ? static_cast<float>(right) / static_cast<float>(n) : 0.0f;
}

namespace {
struct Need {
    const char* what;
    Want want;
};
const std::map<std::string, std::vector<Need>>& scenarioTable() {
    static const std::map<std::string, std::vector<Need>> t = {
        { "dungeon",
          { { "a floor tile", { Role::Floor, {}, {}, false } },
            { "a wall", { Role::Wall, {}, {}, false } },
            { "a door", { Role::Door, {}, {}, false } },
            { "a corner", { Role::Corner, {}, {}, false } },
            { "a stair", { Role::Stair, {}, {}, false } },
            { "a torch for a wall", { Role::Light, { "torch" }, { "handheld" }, false } },
            { "a chest", { Role::Container, { "chest" }, {}, false } } } },
        { "city",
          { { "a road", { Role::Road, {}, {}, false } },
            { "a crossing", { Role::Road, { "crossing" }, {}, false } },
            { "a pavement", { Role::Sidewalk, {}, {}, false } },
            { "a building", { Role::Building, {}, {}, false } },
            { "a street lamp", { Role::Light, { "lightpole" }, {}, false } },
            { "a tree", { Role::Plant, { "tree" }, {}, false } },
            { "a bench", { Role::Furniture, { "bench" }, {}, false } },
            { "a bin", { Role::Container, { "trashbin" }, {}, false } } } },
        { "weapons",
          { { "a sword", { Role::Weapon, { "sword" }, {}, false } },
            { "a shield", { Role::Weapon, { "shield" }, {}, false } },
            { "a bow", { Role::Weapon, { "bow" }, {}, false } },
            { "a hammer", { Role::Weapon, { "hammer" }, {}, false } } } },
    };
    return t;
}
} // namespace

std::vector<std::string> scenarios() {
    std::vector<std::string> s;
    for (const auto& [name, needs] : scenarioTable()) s.push_back(name);
    return s;
}

std::vector<std::string> missing(const Kit& kit, const std::string& scenario) {
    const auto it = scenarioTable().find(scenario);
    if (it == scenarioTable().end()) {
        std::string known;
        for (const std::string& s : scenarios()) known += (known.empty() ? "" : ", ") + s;
        return { "no scenario '" + scenario + "' (" + known + ")" };
    }
    std::vector<std::string> out;
    for (const Need& n : it->second) {
        if (pick(kit, n.want)) continue;
        std::string tags;
        for (const std::string& t : n.want.all) tags += " " + t;
        out.push_back(std::string(n.what) + " (role " + roleName(n.want.role) + (tags.empty() ? "" : ", tags" + tags) + ")");
    }
    return out;
}

// ---------------------------------------------------------------- the library

namespace {

struct Library {
    std::mutex lock;
    bool scanned = false;
    bool custom = false;
    std::vector<std::filesystem::path> folders;
    std::vector<std::unique_ptr<Kit>> kits;
    // Kits loaded before a setFolders(): a generator on a worker may still hold one, so they stay.
    std::vector<std::unique_ptr<Kit>> retired;
    std::string problem;
};
Library& lib() {
    static Library l;
    return l;
}

std::vector<std::filesystem::path> defaultFolders() {
    std::vector<std::filesystem::path> f;
    if (const char* d = std::getenv("KHY_KITS_DIR"); d && *d && !isolatedProject()) f.emplace_back(d); // R7: an isolated program ignores the setting
    if (const char* base = runtimeBasePath()) f.push_back(std::filesystem::path(base) / "assets" / "kits");
    f.push_back(std::filesystem::path("assets") / "kits");
    return f;
}

void scan(Library& l) {
    if (l.scanned) return;
    l.scanned = true;
    if (!l.custom) l.folders = defaultFolders();
    std::set<std::string> packs;
    for (const auto& dir : l.folders) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) continue;
        std::vector<std::filesystem::path> files;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string n = e.path().filename().string();
            if (n.size() > 9 && n.compare(n.size() - 9, 9, ".kit.json") == 0) files.push_back(e.path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& file : files) {
            auto k = std::make_unique<Kit>();
            std::string why;
            if (!load(file, *k, &why)) {
                l.problem = why;
                continue;
            }
            if (!packs.insert(lower(k->pack)).second) continue; // an earlier folder has it
            l.kits.push_back(std::move(k));
        }
    }
}

std::string packKey(std::string pack) {
    if (pack.rfind("unity:", 0) == 0) pack = pack.substr(6);
    return lower(pack);
}

} // namespace

const Kit* find(const std::string& pack) {
    Library& l = lib();
    const std::lock_guard<std::mutex> hold(l.lock);
    scan(l);
    const std::string key = packKey(pack);
    for (const auto& k : l.kits) {
        if (packKey(k->pack) == key) return k.get();
        for (const std::string& a : k->aliases)
            if (packKey(a) == key) return k.get();
    }
    return nullptr;
}

std::vector<const Kit*> all() {
    Library& l = lib();
    const std::lock_guard<std::mutex> hold(l.lock);
    scan(l);
    std::vector<const Kit*> out;
    out.reserve(l.kits.size());
    for (const auto& k : l.kits) out.push_back(k.get());
    std::sort(out.begin(), out.end(), [](const Kit* a, const Kit* b) { return a->pack < b->pack; });
    return out;
}

void setFolders(std::vector<std::filesystem::path> folders) {
    Library& l = lib();
    const std::lock_guard<std::mutex> hold(l.lock);
    l.folders = std::move(folders);
    l.custom = true;
    l.scanned = false;
    for (auto& k : l.kits) l.retired.push_back(std::move(k));
    l.kits.clear();
    l.problem.clear();
}

std::vector<std::filesystem::path> folders() {
    Library& l = lib();
    const std::lock_guard<std::mutex> hold(l.lock);
    return l.custom ? l.folders : defaultFolders();
}

std::string lastProblem() {
    Library& l = lib();
    const std::lock_guard<std::mutex> hold(l.lock);
    return l.problem;
}

} // namespace khy::kit
