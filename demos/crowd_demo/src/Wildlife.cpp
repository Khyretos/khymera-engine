#include "khy/Isolation.h"
#include "Wildlife.h"

#include "khy/Hash.h"
#include "khy/Log.h"
#include "khy/Random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace khy_crowd {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr uint32_t kPeopleBase = 1000000u; // actor ids of the walkers' stand-ins
constexpr size_t kPeople = 48;
const glm::vec3 kParked(100000.0f, -500.0f, 100000.0f); // a stand-in nobody is near

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
    return s;
}

// '*' matches any run of characters, case-sensitive (the packs' names as they are).
bool globMatch(const char* pat, const char* str) {
    if (*pat == '\0') return *str == '\0';
    if (*pat == '*') return globMatch(pat + 1, str) || (*str != '\0' && globMatch(pat, str + 1));
    return *str != '\0' && *pat == *str && globMatch(pat + 1, str + 1);
}

std::string lowerWild(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A take name an exporter gives when nobody named it: "Take 001", "mixamo.com", "Scene", "Armature|Take 001".
bool stockTakeName(const std::string& name) {
    const size_t bar = name.find_last_of('|');
    const std::string k = lowerWild(bar == std::string::npos ? name : name.substr(bar + 1));
    if (k.empty() || k == "mixamo.com" || k == "scene" || k == "default" || k == "anim") return true;
    if (k.rfind("take", 0) != 0) return false; // "take 001", "take_01", "take" (never "takeoff")
    size_t i = 4;
    if (i < k.size() && (k[i] == ' ' || k[i] == '_')) ++i;
    return std::all_of(k.begin() + static_cast<std::ptrdiff_t>(i), k.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
}

glm::vec2 polar(float degrees, float distance) {
    const float r = degrees * kPi / 180.0f;
    return { std::sin(r) * distance, std::cos(r) * distance };
}

// The yaw (degrees, 0 = +z, 90 = +x) that faces from `from` towards `to`.
float yawTowards(glm::vec2 from, glm::vec2 to) {
    const glm::vec2 d = to - from;
    return std::atan2(d.x, d.y) * 180.0f / kPi;
}

std::string clockOf(float hour) {
    const int m = static_cast<int>(std::fmod(std::max(0.0f, hour), 24.0f) * 60.0f);
    char buf[16]; // room for any int GCC 16 can imagine (-Wformat-truncation)
    std::snprintf(buf, sizeof(buf), "%02d:%02d", m / 60, m % 60);
    return buf;
}

std::string percent(float v) { return std::to_string(static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 100.0f))) + "%"; }

} // namespace

// ---------------------------------------------------------------- the manifest

khy::CrowdAction wildActionOf(const std::string& key) {
    using A = khy::CrowdAction;
    static const std::pair<const char*, A> keys[] = {
        { "idle", A::Idle }, { "walk", A::Walk },   { "run", A::Run },     { "sniff", A::Talk }, { "sit", A::Sit },    { "rest", A::SitTalk },
        { "groom", A::Dance }, { "die", A::Cheer }, { "trot", A::Trot },   { "eat", A::Eat },    { "drink", A::Drink }, { "sleep", A::Sleep },
        { "look", A::Look },   { "call", A::Call }, { "attack", A::Attack }, { "swim", A::Swim },
    };
    for (const auto& [k, a] : keys)
        if (key == k) return a;
    return A::Count;
}

bool loadWildManifest(const std::string& file, WildManifest& out, std::string* error) {
    khy::isolation::ifstream in(file);
    if (!in) {
        if (error) *error = "can't open " + file;
        return false;
    }
    nlohmann::json j;
    try {
        in >> j;
    } catch (const std::exception& e) {
        if (error) *error = file + ": " + e.what();
        return false;
    }
    if (!j.is_object() || !j.contains("species") || !j["species"].is_array()) {
        if (error) *error = file + ": no \"species\" list";
        return false;
    }
    std::vector<std::pair<std::string, std::string>> folders;
    out.assets = j.value("assets", std::string("unity-store"));
    for (auto it = j.begin(); it != j.end(); ++it) // "forest": "..." names {forest}
        if (it->is_string() && it.key() != "assets" && it.key().rfind('_', 0) != 0)
            folders.emplace_back("{" + it.key() + "}", it->get<std::string>());
    auto path = [&](std::string p) {
        for (const auto& [from, to] : folders) p = replaceAll(p, from, to);
        return p;
    };
    out.species.clear();
    for (const nlohmann::json& e : j["species"]) {
        WildSpeciesDef d;
        d.id = e.value("id", std::string());
        if (d.id.empty()) continue;
        d.count = e.value("count", 0);
        d.groups = std::max(1, e.value("groups", 1));
        d.lives = e.value("lives", std::string("forest"));
        d.height = e.value("height", 1.0f);
        d.length = e.value("length", 0.0f);
        d.burrows = e.value("burrow", false);
        d.model = path(e.value("model", std::string()));
        if (e.contains("clips") && e["clips"].is_array())
            for (const auto& c : e["clips"]) d.clips.push_back(path(c.get<std::string>()));
        if (e.contains("textures") && e["textures"].is_array())
            for (const auto& t : e["textures"]) d.textures.push_back(path(t.get<std::string>()));
        if (e.contains("actions") && e["actions"].is_object())
            for (auto it = e["actions"].begin(); it != e["actions"].end(); ++it) {
                const khy::CrowdAction a = wildActionOf(it.key());
                if (a == khy::CrowdAction::Count) {
                    if (error) *error = d.id + ": unknown action \"" + it.key() + "\"";
                    return false;
                }
                for (const auto& n : it.value()) d.actions[static_cast<size_t>(a)].push_back(n.get<std::string>());
            }
        if (e.contains("speeds") && e["speeds"].is_object())
            for (auto it = e["speeds"].begin(); it != e["speeds"].end(); ++it) {
                const khy::CrowdAction a = wildActionOf(it.key());
                if (a != khy::CrowdAction::Count) d.speeds[static_cast<size_t>(a)] = it.value().get<float>();
            }
        if (e.contains("ragdoll") && e["ragdoll"].is_object()) {
            const nlohmann::json& r = e["ragdoll"];
            khy::QuadrupedBones& b = d.ragdollBones;
            auto one = [&](const char* key, std::string& into) {
                if (r.contains(key) && r[key].is_string()) into = r[key].get<std::string>();
            };
            auto four = [&](const char* key, std::string (&into)[4]) {
                if (!r.contains(key) || !r[key].is_array()) return;
                for (size_t l = 0; l < 4 && l < r[key].size(); ++l)
                    if (r[key][l].is_string()) into[l] = r[key][l].get<std::string>();
            };
            one("hips", b.hips);
            one("torso", b.torso);
            one("shoulders", b.shoulders);
            one("neck", b.neck);
            one("head", b.head);
            four("upperLegs", b.upperLeg);
            four("lowerLegs", b.lowerLeg);
            four("feet", b.foot);
            if (r.contains("tail") && r["tail"].is_array()) {
                b.tail.clear();
                for (const auto& t : r["tail"])
                    if (t.is_string()) b.tail.push_back(t.get<std::string>());
            }
        }
        d.rain = d.burrows ? WildSpeciesDef::Rain::Burrow : WildSpeciesDef::Rain::Shelter;
        if (e.contains("rain")) {
            const std::string r = e["rain"].is_string() ? e["rain"].get<std::string>() : std::string();
            if (r == "shelter") d.rain = WildSpeciesDef::Rain::Shelter;
            else if (r == "burrow") d.rain = WildSpeciesDef::Rain::Burrow;
            else if (r == "huddle") d.rain = WildSpeciesDef::Rain::Huddle;
            else if (r == "ignore") d.rain = WildSpeciesDef::Rain::Ignore;
            else {
                if (error) *error = d.id + ": unknown rain \"" + r + "\" (shelter, burrow, huddle or ignore)";
                return false;
            }
        }
        out.species.push_back(std::move(d));
    }
    return true;
}

std::vector<std::string> wildGlob(const std::string& root, const std::string& pattern) {
    std::vector<std::string> out;
    std::error_code ec;
    // "Anims/**/*.fbx": every folder under Anims too (a pack that keeps its walk and run in Locomotion/).
    if (const size_t deep = pattern.find("/**/"); deep != std::string::npos) {
        const fs::path base = fs::path(root) / pattern.substr(0, deep);
        const std::string leaf = pattern.substr(deep + 4);
        for (fs::recursive_directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string name = it->path().filename().string();
            if (globMatch(leaf.c_str(), name.c_str())) out.push_back(it->path().string());
        }
        std::sort(out.begin(), out.end());
        return out;
    }
    const fs::path full = fs::path(root) / pattern;
    const std::string leaf = full.filename().string();
    if (leaf.find('*') == std::string::npos) {
        if (fs::exists(full, ec)) out.push_back(full.string());
        return out;
    }
    for (const fs::directory_entry& e : fs::directory_iterator(full.parent_path(), ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::string name = e.path().filename().string();
        if (globMatch(leaf.c_str(), name.c_str())) out.push_back(e.path().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

khy::ModelData loadWildClips(const std::string& file) {
    khy::ModelLoadOptions o;
    o.allowNoMeshes = true; // a clip file has bones and takes only
    khy::ModelData c = khy::loadModel(file, o);
    std::error_code ec;
    const std::string stem = fs::path(file).stem().string();
    if (c.animations.size() == 1 && !fs::exists(khy::clipListPath(file), ec)) c.animations.front().name = stem;
    else {
        // A take the exporter left a stock name ("Take 001", "mixamo.com", "Scene") is named for its file too.
        int stock = 0;
        for (khy::ModelAnimation& a : c.animations)
            if (stockTakeName(a.name)) a.name = stock++ ? stem + " " + std::to_string(stock) : stem;
    }
    return c;
}

void addLooseClipNames(std::array<std::vector<std::string>, khy::kCrowdActions>& names, const std::vector<std::string>& clipNames) {
    using A = khy::CrowdAction;
    static const std::pair<A, std::vector<const char*>> words[] = {
        { A::Idle, { "idle" } }, { A::Walk, { "walk" } }, { A::Trot, { "trot", "jog" } },
        { A::Run, { "run", "gallop", "sprint" } }, { A::Swim, { "swim" } },
    };
    static const char* const notThese[] = { "back", "left", "right", "turn", "start", "stop", "end", "death", "die", "sneak", "jump", "attack", "rm", "root" };
    for (const auto& [action, keys] : words) {
        std::vector<std::pair<int, std::string>> found; // rank (forward first, then shorter), name
        for (const std::string& n : clipNames) {
            const std::string key = lowerWild(n.substr(n.find_last_of('|') == std::string::npos ? 0 : n.find_last_of('|') + 1));
            if (std::none_of(keys.begin(), keys.end(), [&](const char* w) { return key.find(w) != std::string::npos; })) continue;
            bool skip = false;
            for (const char* w : notThese) {
                // a whole word: "end" in "Rac_End" or "end_walk", not in "Bend"
                for (size_t at = key.find(w); at != std::string::npos && !skip; at = key.find(w, at + 1)) {
                    const size_t after = at + std::strlen(w);
                    skip = (at == 0 || !std::isalpha(static_cast<unsigned char>(key[at - 1]))) && (after >= key.size() || !std::isalpha(static_cast<unsigned char>(key[after])));
                }
                if (skip) break;
            }
            if (skip) continue;
            const bool forward = key.find("forward") != std::string::npos || key.find("fwd") != std::string::npos;
            found.emplace_back((forward ? 0 : 1000) + static_cast<int>(key.size()), n);
        }
        std::stable_sort(found.begin(), found.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        std::vector<std::string>& list = names[static_cast<size_t>(action)];
        for (const auto& f : found)
            if (std::find(list.begin(), list.end(), f.second) == list.end()) list.push_back(f.second);
    }
}

// ---------------------------------------------------------------- the ring

WildEdge makeWildEdge(const WildManifest& manifest, float townHalf, uint64_t seed, const std::function<bool(float, float)>& clearOf) {
    WildEdge e;
    khy::Rng rng(seed, 0x77696c64u);
    e.inner = townHalf * 1.4143f + 40.0f; // past the town's corners
    e.outer = e.inner + 430.0f;
    const glm::vec2 town(0.0f);

    e.lake = polar(35.0f, e.inner + 135.0f);
    e.farm = polar(160.0f, e.inner + 110.0f);
    e.farmYaw = yawTowards(e.farm, town);
    const glm::vec2 out = glm::normalize(e.farm);
    const glm::vec2 side(out.y, -out.x);
    e.paddock = e.farm + out * 34.0f;
    e.buildings.push_back({ "SM_Bld_Farmhouse_01", e.farm - out * 8.0f, e.farmYaw, 9.0f });
    e.buildings.push_back({ "SM_Bld_Barn_01", e.farm + side * 22.0f, e.farmYaw + 90.0f, 12.0f });
    e.buildings.push_back({ "SM_Bld_Silo_01", e.farm + side * 22.0f + out * 14.0f, 0.0f, 4.0f });
    e.buildings.push_back({ "SM_Bld_Shelter_01", e.paddock + side * 14.0f, e.farmYaw, 5.0f });
    for (float a : { 215.0f, 240.0f, 268.0f, 296.0f, 322.0f }) {
        WildEdge::Cottage c;
        c.pos = polar(a + rng.range(-6.0f, 6.0f), e.inner + rng.range(15.0f, 45.0f));
        c.yaw = yawTowards(c.pos, town);
        (void)rng.unit(); // (was the farmhouse model's pick: the rest of the edge stays where it was)
        e.cottages.push_back(c);
        e.buildings.push_back({ "", c.pos, c.yaw, 6.0f }); // built from the kit (CrowdDemoModule::placeEdge)
    }

    // Water, fish and reeds round the lake; the farm's trough and grain.
    for (int k = 0; k < 10; ++k) e.spots.push_back({ "water", e.lake + polar(36.0f * float(k), e.lakeRadius + 1.5f), 3.0f });
    for (int k = 0; k < 4; ++k) {
        e.spots.push_back({ "fish", e.lake + polar(20.0f + 90.0f * float(k), e.lakeRadius + 1.0f), 3.0f });
        e.spots.push_back({ "water_plants", e.lake + polar(65.0f + 90.0f * float(k), e.lakeRadius + 1.0f), 3.0f });
    }
    e.spots.push_back({ "water", e.paddock - side * 10.0f, 2.0f });
    e.spots.push_back({ "grain", e.paddock + side * 6.0f, 3.0f });
    // Bins on the town's edge, three a side: what the night's foxes, raccoons and boar come for.
    for (int sideNo = 0; sideNo < 4; ++sideNo)
        for (int k = 0; k < 3; ++k) {
            const float along = (float(k) - 1.0f) * townHalf * 0.6f, off = townHalf + 6.0f;
            const glm::vec2 p = sideNo == 0 ? glm::vec2(off, along) : sideNo == 1 ? glm::vec2(-off, along) : sideNo == 2 ? glm::vec2(along, off) : glm::vec2(along, -off);
            e.spots.push_back({ "bins", p, 2.0f });
        }
    auto clear = [&](glm::vec2 p, bool farmOk) {
        if (glm::length(p - e.lake) < e.lakeRadius + 8.0f) return false;
        if (!farmOk && glm::length(p - e.farm) < e.farmRadius) return false;
        for (const WildEdge::Cottage& c : e.cottages)
            if (glm::length(p - c.pos) < 20.0f) return false;
        return !clearOf || clearOf(p.x, p.y);
    };
    auto inForest = [&](float from, float to) {
        glm::vec2 p(0.0f);
        for (int t = 0; t < 12; ++t) {
            p = polar(rng.range(0.0f, 360.0f), rng.range(from, to));
            if (clear(p, false)) break;
        }
        return p;
    };
    for (int k = 0; k < 16; ++k) e.spots.push_back({ "berries", inForest(e.inner + 40.0f, e.outer - 60.0f), 3.0f });
    for (int k = 0; k < 14; ++k) e.spots.push_back({ "nuts", inForest(e.inner + 30.0f, e.outer - 80.0f), 3.0f });
    for (int k = 0; k < 12; ++k) e.spots.push_back({ "roots", inForest(e.inner + 50.0f, e.outer - 40.0f), 3.0f });
    // Meadows: open grass between the town and the forest, a few clearings in it, and the paddock.
    for (int k = 0; k < 18; ++k) {
        const bool clearing = k >= 12;
        glm::vec2 p(0.0f);
        for (int t = 0; t < 12; ++t) {
            p = clearing ? polar(rng.range(0.0f, 360.0f), rng.range(e.inner + 150.0f, e.outer - 60.0f))
                         : polar(30.0f * float(k) + rng.range(-10.0f, 10.0f), e.inner + rng.range(25.0f, 110.0f));
            if (clear(p, false)) break;
        }
        e.meadows.emplace_back(p.x, p.y, clearing ? rng.range(12.0f, 18.0f) : rng.range(16.0f, 24.0f));
    }
    e.meadows.emplace_back(e.paddock.x, e.paddock.y, 16.0f);
    for (const glm::vec3& m : e.meadows) e.spots.push_back({ "grass", { m.x, m.y }, m.z * 0.8f });

    // Dens: each group of each species where it lives.
    const float farmAngle = std::atan2(e.farm.x, e.farm.y) * 180.0f / kPi;
    for (const WildSpeciesDef& d : manifest.species) {
        std::vector<glm::vec2> dens;
        for (int g = 0; g < d.groups; ++g) {
            glm::vec2 p(0.0f);
            for (int t = 0; t < 12; ++t) {
                if (d.lives == "farm") p = e.paddock + glm::vec2(rng.range(-6.0f, 6.0f), rng.range(-6.0f, 6.0f));
                else if (d.lives == "lake") p = e.lake + polar(rng.range(0.0f, 360.0f), e.lakeRadius + rng.range(12.0f, 35.0f));
                else if (d.lives == "far") p = polar(farmAngle + 180.0f + rng.range(-25.0f, 25.0f), e.outer - rng.range(20.0f, 70.0f));
                else if (d.lives == "hills") p = polar(rng.range(0.0f, 360.0f), e.outer + rng.range(10.0f, 110.0f));
                else if (d.lives == "edge") p = polar(rng.range(0.0f, 360.0f), e.inner + rng.range(-5.0f, 45.0f));
                else if (d.lives == "meadow") p = polar(rng.range(0.0f, 360.0f), e.inner + rng.range(20.0f, 120.0f));
                else p = polar(rng.range(0.0f, 360.0f), rng.range(e.inner + 60.0f, e.outer - 100.0f));
                if (clear(p, d.lives == "farm") || d.lives == "farm") break;
            }
            dens.push_back(p);
            e.spots.push_back({ d.id + "_den", p, d.lives == "farm" ? 8.0f : 4.0f });
        }
        e.dens.push_back(std::move(dens));
    }
    e.obstacles.emplace_back(e.lake.x, e.lake.y, e.lakeRadius - 2.0f);
    for (const WildEdge::Building& b : e.buildings) e.obstacles.emplace_back(b.pos.x, b.pos.y, b.radius);
    return e;
}

// ---------------------------------------------------------------- the animals

void Wildlife::setKinds(std::vector<Kind> kinds, const WildManifest& manifest) {
    m_kinds = std::move(kinds);
    m_defs = manifest.species;
    m_kinds.resize(m_defs.size());
    for (size_t i = 0; i < m_defs.size(); ++i)
        if (m_kinds[i].id.empty()) m_kinds[i].id = m_defs[i].id;
}

glm::vec3 Wildlife::ground(glm::vec2 p) const { return { p.x, m_ground ? m_ground(p.x, p.y) : 0.0f, p.y }; }

float Wildlife::feetY(const Animal& a, const khy::ai::Agent& agent) const {
    if (!m_ground || static_cast<size_t>(a.kind) >= m_defs.size()) return agent.position.y;
    const WildSpeciesDef& d = m_defs[static_cast<size_t>(a.kind)];
    const float half = 0.5f * a.scale() * (d.length > 0.0f ? d.length : 1.8f * d.height);
    const float yaw = agent.yaw * kPi / 180.0f;
    const glm::vec2 at(agent.position.x, agent.position.z), along(std::sin(yaw) * half, std::cos(yaw) * half);
    return std::min({ agent.position.y, m_ground(at.x + along.x, at.y + along.y), m_ground(at.x - along.x, at.y - along.y) });
}

void Wildlife::clear() {
    m_animals.clear();
    m_chronicle.clear();
    m_people.clear();
    m_peopleAt.clear();
    m_ai = khy::ai::AiWorld(1);
    for (Kind& k : m_kinds) k.alive = k.born = k.killed = 0;
}

void Wildlife::populate(const WildEdge& edge, uint64_t seed, float hour) {
    clear();
    m_edge = edge;
    m_rng = seed ? seed : 1;
    m_nextId = 1;
    m_hour = m_lastHour = hour;
    m_ai = khy::ai::AiWorld(seed);
    for (khy::ai::Species& s : khy::ai::forestSpecies()) m_ai.defineSpecies(std::move(s));
    // The farm's animals keep to the farm, and sleep in the barn at night.
    for (const char* id : { "sheep", "cow", "pig", "chicken", "horse", "goose" })
        if (const khy::ai::Species* s = m_ai.species(id)) {
            khy::ai::Species f = *s;
            f.homeRadius = 24.0f;
            f.activity = khy::ai::Activity::Day;
            f.sleepsAt = { f.id + "_den" };
            f.actions.clear(); // made again with the sleep action
            m_ai.defineSpecies(std::move(f));
        }
    // Rain and storms (row 32): one more thing each species can do, scored by the "rain" input setWeather gives
    // every animal (0 when dry: never chosen). Shelter and burrow bed down at the den ("sleep" walks there and
    // lies down; a burrower lying at home is underground), huddle lies down where it is ("rest"). It beats
    // grazing, drinking, resting and wandering, not hunting, fighting or running away; starving, it goes out.
    if (m_settings.weather)
        for (const WildSpeciesDef& d : m_defs) {
            const khy::ai::Species* s = d.rain == WildSpeciesDef::Rain::Ignore ? nullptr : m_ai.species(d.id);
            if (!s) continue;
            khy::ai::Species w = *s;
            if (w.actions.empty()) w.actions = khy::ai::defaultActions(w);
            const bool huddle = d.rain == WildSpeciesDef::Rain::Huddle;
            const char* name = huddle ? "huddle" : "shelter";
            if (std::any_of(w.actions.begin(), w.actions.end(), [](const khy::ai::UtilityAction& a) { return a.name == "shelter" || a.name == "huddle"; }))
                continue;
            khy::ai::UtilityAction a;
            a.name = name;
            a.behavior = huddle ? "rest" : "sleep";
            a.weight = 1.4f;
            a.considerations = { { "rain", khy::ai::Curve::linear() }, { "hunger", khy::ai::Curve::logistic(0.85f, 16.0f, true) } };
            a.momentum = 0.5f;
            w.actions.push_back(std::move(a));
            m_ai.defineSpecies(std::move(w));
        }
    m_ai.hour = hour;
    m_ai.groundHeight = [this](float x, float z, float& y) {
        if (!m_ground) return false;
        y = m_ground(x, z);
        return true;
    };
    m_meadows.clear();
    for (const WildEdge::Spot& s : edge.spots) {
        const uint32_t place = m_ai.addPlace(s.kind, ground(s.pos), s.radius);
        if (s.kind == "grass") m_meadows.push_back({ glm::vec3(s.pos.x, s.pos.y, s.radius / 0.8f), place, -1.0f });
    }
    m_eaten = 0.0f;
    m_meadowClock = 0.0f;
    for (const glm::vec3& o : edge.obstacles) m_ai.addObstacle({ ground({ o.x, o.y }), o.z });
    m_dens = edge.dens;
    m_dens.resize(m_defs.size());

    khy::Rng rng(m_rng, 0x706f70u);
    for (size_t k = 0; k < m_defs.size(); ++k) {
        const WildSpeciesDef& d = m_defs[k];
        if (!m_ai.species(d.id)) continue;
        Kind& kind = m_kinds[k];
        kind.target = std::max(0, static_cast<int>(std::lround(static_cast<float>(d.count) * m_settings.density)));
        if (m_dens[k].empty()) continue;
        // Herds and packs with young among them (a fifth, part grown), each beside its mother.
        const khy::ai::Species* sp = m_ai.species(d.id);
        const int young = sp && sp->flocks && kind.target >= 4 ? kind.target / 5 : 0;
        for (int n = 0; n < kind.target; ++n) {
            const int g = n % static_cast<int>(m_dens[k].size());
            const glm::vec2 at = m_dens[k][static_cast<size_t>(g)] + glm::vec2(rng.range(-6.0f, 6.0f), rng.range(-6.0f, 6.0f));
            const bool isYoung = n >= kind.target - young;
            spawn(static_cast<int>(k), g, ground(at), isYoung, isYoung ? rng.range(0.15f, 0.55f) : 1.0f);
        }
    }
    for (size_t p = 0; p < kPeople; ++p) {
        const uint32_t id = kPeopleBase + static_cast<uint32_t>(p);
        m_ai.addActor(id, "person", kParked);
        m_people.push_back(id);
        m_peopleAt.push_back(kParked);
    }
}

void Wildlife::spawn(int kind, int group, const glm::vec3& at, bool young, float age) {
    const WildSpeciesDef& d = m_defs[static_cast<size_t>(kind)];
    khy::Rng rng(m_rng + m_nextId * 0x9e3779b97f4a7c15ull, 0x737061776eu);
    const uint32_t id = m_nextId++;
    if (!m_ai.addAgent(id, d.id, at, rng.range(0.0f, 360.0f))) return;
    khy::ai::Agent* a = m_ai.agent(id);
    a->home = m_dens[static_cast<size_t>(kind)].empty() ? at : ground(m_dens[static_cast<size_t>(kind)][static_cast<size_t>(group)]);
    // Each its own: a little bolder or shyer, more or less curious and sociable, not all hungry at once.
    khy::ai::Temperament t = a->mood;
    t.boldness += rng.range(-0.12f, 0.12f);
    t.curiosity += rng.range(-0.15f, 0.15f);
    t.aggression += rng.range(-0.08f, 0.08f);
    t.sociability += rng.range(-0.1f, 0.1f);
    m_ai.setMood(id, t);
    m_ai.setNeed(id, "hunger", rng.range(0.0f, 0.5f));
    m_ai.setNeed(id, "thirst", rng.range(0.0f, 0.4f));
    m_ai.setNeed(id, "tiredness", rng.range(0.0f, 0.3f));
    if (m_settings.weather) m_ai.setInput(id, "rain", m_rainFelt); // born in the rain: shelters with the rest
    Animal an;
    an.id = id;
    an.kind = kind;
    an.group = group;
    const uint32_t layers = std::max(1u, m_kinds[static_cast<size_t>(kind)].layers);
    an.layer = static_cast<uint8_t>(static_cast<uint32_t>(rng.range(0.0f, static_cast<float>(layers) - 0.001f)) % layers);
    an.phase = rng.range(0.0f, 2.0f);
    an.drawn = at;
    an.health = young ? 0.7f : 1.0f;
    an.age = young ? std::clamp(age, 0.0f, 1.0f) : 1.0f;
    if (young) {
        // Its mother: the nearest grown one of its kind and group.
        float best = 1e30f;
        for (const Animal& m : m_animals) {
            if (m.kind != kind || m.group != group || m.dead || m.age < 1.0f) continue;
            const khy::ai::Agent* ma = m_ai.agent(m.id);
            const float dist = ma ? glm::length(ma->position - at) : 1e30f;
            if (dist < best) {
                best = dist;
                an.mother = m.id;
            }
        }
    }
    m_animals.push_back(an);
    ++m_kinds[static_cast<size_t>(kind)].alive;
}

int Wildlife::kindOf(uint32_t aiId) const {
    const size_t i = indexOf(aiId);
    return i == SIZE_MAX ? -1 : m_animals[i].kind;
}

size_t Wildlife::indexOf(uint32_t aiId) const {
    // Ids rise with the list (spawned in order, removed without reordering).
    auto it = std::lower_bound(m_animals.begin(), m_animals.end(), aiId, [](const Animal& a, uint32_t id) { return a.id < id; });
    return it != m_animals.end() && it->id == aiId ? static_cast<size_t>(it - m_animals.begin()) : SIZE_MAX;
}

void Wildlife::setWeather(float rain, bool storm) {
    if (!m_settings.weather) return;
    rain = std::isfinite(rain) ? std::clamp(rain, 0.0f, 1.0f) : 0.0f;
    // Heavy rain or a storm starts it, a drizzle or less with no storm ends it (between: as it was, no flicker).
    const bool was = m_rainFelt > 0.0f;
    const bool on = storm || rain >= 0.35f || (was && rain >= 0.2f);
    const float felt = !on ? 0.0f : storm ? 1.0f : 0.75f;
    if (felt == m_rainFelt) return;
    m_rainFelt = felt;
    for (const Animal& a : m_animals)
        if (!a.dead) m_ai.setInput(a.id, "rain", felt);
    if (m_animals.empty()) return;
    if (!was) note(storm ? "a storm: the wild takes cover" : "rain: the animals head for shelter");
    else if (!on) note("the rain eases; the animals come out again");
    else if (storm) note("the rain turns to a storm");
}

void Wildlife::note(const std::string& line) {
    m_chronicle.push_front(clockOf(m_hour) + " " + line);
    // In the log too, so a run's log shows what the panel's chronicle did ("a storm: the wild takes cover", row 32).
    khy::log::get("CrowdDemo")->info("wildlife: {} {}", clockOf(m_hour), line);
    while (m_chronicle.size() > 10) m_chronicle.pop_back();
}

void Wildlife::kill(size_t i, int byKind) {
    Animal& a = m_animals[i];
    if (a.dead) return;
    a.dead = true;
    a.deadFor = 0.0f;
    m_ai.setEnabled(a.id, false);
    const khy::ai::Agent* ag = m_ai.agent(a.id);
    const glm::vec3 at = ag ? ag->position : a.drawn;
    a.carcass = m_ai.addPlace("meat", at, 2.5f);
    Kind& k = m_kinds[static_cast<size_t>(a.kind)];
    ++k.killed;
    --k.alive;
    const glm::vec2 p(at.x, at.z);
    const char* where = glm::length(p - m_edge.lake) < m_edge.lakeRadius + 40.0f ? "by the lake"
                      : glm::length(p - m_edge.farm) < m_edge.farmRadius + 20.0f ? "at the farm"
                      : glm::length(p) < m_edge.inner + 20.0f                    ? "at the edge of town"
                                                                                  : "in the forest";
    note("a " + labelOf(byKind) + " killed a " + labelOf(a.kind) + " " + where);
}

bool Wildlife::killForTest(size_t i) {
    if (i >= m_animals.size() || m_animals[i].dead) return false;
    kill(i, -1);
    return true;
}

khy::CrowdAction Wildlife::pick(const Kind& k, const khy::ai::Agent& agent, float speed) const {
    using A = khy::CrowdAction;
    auto has = [&](A a) { return k.clips[static_cast<size_t>(a)].frames > 0; };
    auto first = [&](std::initializer_list<A> list) {
        for (A a : list)
            if (has(a)) return a;
        return A::Idle;
    };
    const khy::ai::Species* s = m_ai.species(k.id);
    const float walk = s ? s->walkSpeed : 1.2f, run = s ? s->runSpeed : 5.0f;
    const std::string& anim = agent.anim;
    if (anim == "walk" || anim == "run" || anim == "play" || anim == "jump" || anim == "climb" || anim == "fall") {
        if (speed < 0.15f) return A::Idle;
        if (speed < walk * 1.5f) return first({ A::Walk, A::Trot, A::Run });
        if (speed < run * 0.55f) return first({ A::Trot, A::Run, A::Walk });
        return first({ A::Run, A::Trot, A::Walk });
    }
    if (anim == "eat") return first({ A::Eat, A::Talk, A::Idle });
    if (anim == "drink") return first({ A::Drink, A::Eat, A::Idle });
    if (anim == "rest") return first({ A::SitTalk, A::Sit, A::Sleep, A::Idle });
    if (anim == "sleep") return first({ A::Sleep, A::SitTalk, A::Sit, A::Idle });
    if (anim == "alert") return first({ A::Look, A::Idle });
    if (anim == "sniff") return first({ A::Talk, A::Look, A::Idle });
    if (anim == "attack") return first({ A::Attack, A::Run, A::Idle });
    if (anim == "call") return first({ A::Call, A::Look, A::Idle });
    // Idle: now and then a scratch or a look round.
    const float t = static_cast<float>(m_ai.time()) * 0.07f + static_cast<float>(agent.id % 13u);
    const float wobble = t - std::floor(t);
    if (wobble > 0.85f && has(A::Dance)) return A::Dance;
    if (wobble > 0.70f && has(A::Look)) return A::Look;
    return A::Idle;
}

void Wildlife::animate(Animal& a, const khy::ai::Agent& agent, float dt) {
    const Kind& k = m_kinds[static_cast<size_t>(a.kind)];
    const float speed = std::sqrt(agent.velocity.x * agent.velocity.x + agent.velocity.z * agent.velocity.z);
    const khy::CrowdAction want = a.dead ? (k.clips[static_cast<size_t>(khy::CrowdAction::Cheer)].frames ? khy::CrowdAction::Cheer : khy::CrowdAction::Sleep)
                                         : pick(k, agent, speed);
    if (want != a.action) {
        a.from = a.action;
        a.fromPhase = a.phase;
        a.blend = 0.0f;
        a.action = want;
        a.phase = 0.0f;
    }
    const khy::CrowdClipBake& c = k.clips[static_cast<size_t>(a.action)];
    float rate = 1.0f;
    if (c.speed > 0.05f && !a.dead) rate = std::clamp(speed / (c.speed * a.scale()), 0.35f, 2.5f); // short legs step quicker
    a.phase += dt * rate;
    if (c.duration > 0.0f) {
        if (a.dead) a.phase = std::min(a.phase, c.duration - 0.02f);
        else a.phase = std::fmod(a.phase, c.duration);
    }
    const khy::CrowdClipBake& f = k.clips[static_cast<size_t>(a.from)];
    a.fromPhase += dt;
    if (f.duration > 0.0f) a.fromPhase = std::fmod(a.fromPhase, f.duration);
    a.blend = std::min(1.0f, a.blend + dt / 0.25f);
    a.drawn = agent.position;
    a.drawn.y = feetY(a, agent);
}

void Wildlife::step(float dt, float hour, const std::vector<glm::vec3>& people) {
    if (!(dt > 0.0f)) return;
    m_hour = hour;
    m_ai.hour = hour;
    // The walkers near the edge, as people the wild sees.
    for (size_t p = 0; p < m_people.size(); ++p) {
        const glm::vec3 to = p < people.size() ? people[p] : kParked;
        const glm::vec3 v = (p < people.size() && m_peopleAt[p] != kParked) ? (to - m_peopleAt[p]) / dt : glm::vec3(0.0f);
        const float yaw = glm::length(glm::vec2(v.x, v.z)) > 0.05f ? std::atan2(v.x, v.z) * 180.0f / kPi : 0.0f;
        m_ai.setTransform(m_people[p], to, glm::length(v) < 20.0f ? v : glm::vec3(0.0f), yaw);
        m_peopleAt[p] = to;
    }
    m_ai.update(dt);

    for (const khy::ai::AiEvent& e : m_ai.takeEvents()) {
        if (e.kind == khy::ai::AiEvent::Kind::Attack) {
            const size_t target = indexOf(e.other);
            if (target == SIZE_MAX || m_animals[target].dead) continue;
            const bool hunt = m_ai.attitude(e.who, e.other) == khy::ai::Attitude::Hunt;
            Animal& t = m_animals[target];
            t.health -= hunt && m_settings.hunting ? 0.35f : 0.12f;
            m_ai.hurt(e.other, hunt ? 0.45f : 0.3f);
            if (t.health <= 0.0f) {
                if (!hunt || !m_settings.hunting) {
                    t.health = 0.05f;
                    continue;
                }
                kill(target, kindOf(e.who));
                // Home with it, to the den where the young are (not across the island).
                const size_t hunter = indexOf(e.who);
                const khy::ai::Agent* h = m_ai.agent(e.who);
                const khy::ai::Agent* prey = m_ai.agent(e.other);
                if (m_settings.drag && hunter != SIZE_MAX && h && prey && !m_animals[hunter].dragging && !m_animals[hunter].dead &&
                    glm::length(glm::vec2(h->home.x - prey->position.x, h->home.z - prey->position.z)) < 260.0f) {
                    Animal& d = m_animals[hunter];
                    Animal& p = m_animals[target];
                    d.dragging = p.id;
                    d.dragFor = 0.0f;
                    p.draggedBy = d.id;
                    if (p.carcass) m_ai.removePlace(p.carcass); // the meat is where it ends up
                    p.carcass = 0;
                    m_ai.setEnabled(d.id, false);
                }
            }
        } else if (e.kind == khy::ai::AiEvent::Kind::Called && e.action == "dusk") {
            const int k = kindOf(e.who);
            if (k >= 0 && m_kinds[static_cast<size_t>(k)].id == "wolf") {
                // Once an evening is enough for the chronicle.
                if (m_chronicle.empty() || m_chronicle.front().find("howl") == std::string::npos) note("the wolves howl as the light goes");
            }
        }
    }

    // The dead lie a while, then are gone (and their meat with them).
    for (size_t i = 0; i < m_animals.size();) {
        Animal& a = m_animals[i];
        if (a.dead) {
            if (!a.draggedBy) a.deadFor += dt;
            if (a.deadFor > m_settings.carcassSeconds) {
                if (a.carcass) m_ai.removePlace(a.carcass);
                for (Animal& o : m_animals)
                    if (o.dragging == a.id) {
                        o.dragging = 0;
                        m_ai.setEnabled(o.id, true);
                    }
                m_ai.remove(a.id);
                m_animals.erase(m_animals.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
        } else {
            a.health = std::min(1.0f, a.health + dt * 0.01f);
        }
        ++i;
    }

    // Births at dawn: each species back up to its number, a quarter at a time.
    const bool dawn = (m_lastHour < 6.0f && hour >= 6.0f) || (m_lastHour > hour && hour >= 6.0f);
    if (dawn && m_settings.births) {
        khy::Rng rng(m_rng + static_cast<uint64_t>(m_ai.time() * 10.0), 0x626f726eu);
        for (size_t k = 0; k < m_kinds.size(); ++k) {
            Kind& kind = m_kinds[k];
            if (m_dens[k].empty() || kind.alive >= kind.target) continue;
            const int n = std::min(kind.target - kind.alive, std::max(1, kind.target / 4));
            for (int b = 0; b < n; ++b) {
                const int g = static_cast<int>(rng.range(0.0f, static_cast<float>(m_dens[k].size()) - 0.001f));
                spawn(static_cast<int>(k), g, ground(m_dens[k][static_cast<size_t>(g)] + glm::vec2(rng.range(-3.0f, 3.0f), rng.range(-3.0f, 3.0f))), true, 0.0f);
                ++kind.born;
            }
            std::string label = m_ai.species(kind.id)->label;
            for (char& c : label) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            note(std::to_string(n) + " young " + label + (n == 1 ? " was" : "s were") + " born");
        }
    }
    m_lastHour = hour;

    for (Animal& a : m_animals) {
        if (a.dragging) drag(a, dt);
        if (!a.dead && a.age < 1.0f) mind(a, dt);
    }
    graze(dt);
    for (Animal& a : m_animals) {
        const khy::ai::Agent* ag = m_ai.agent(a.id);
        if (!ag) continue;
        // Burrowers go underground at home: asleep in it, or bolting into it when scared.
        a.hidden = false;
        if (!a.dead && m_defs[static_cast<size_t>(a.kind)].burrows) {
            const float home = glm::length(glm::vec2(ag->position.x - ag->home.x, ag->position.z - ag->home.z));
            a.hidden = (ag->anim == "sleep" && home < 6.0f) || (ag->emotions.get(khy::ai::Emotion::Fear) > 0.5f && home < 4.0f);
        }
        animate(a, *ag, dt);
    }
}

// Grows; until it is six tenths grown it follows its mother (when she runs it
// runs, when she sleeps it sleeps by her) and she feeds it.
void Wildlife::mind(Animal& y, float dt) {
    const bool following = y.mother != 0 && y.age < 0.6f;
    y.age = std::min(1.0f, y.age + dt / kGrowSeconds);
    if (!following) return;
    const size_t mi = indexOf(y.mother);
    const khy::ai::Agent* mother = mi == SIZE_MAX || m_animals[mi].dead ? nullptr : m_ai.agent(y.mother);
    const khy::ai::Agent* self = m_ai.agent(y.id);
    if (!self) return;
    if (!mother || y.age >= 0.6f) { // lost her, or old enough: on its own
        if (!mother) y.mother = 0;
        if (self->order.kind == khy::ai::Order::Kind::Follow) m_ai.clearOrder(y.id);
        return;
    }
    m_ai.setNeed(y.id, "hunger", 0.1f); // fed by her
    if (mother->anim == "sleep") {
        if (self->order.kind == khy::ai::Order::Kind::Follow) m_ai.clearOrder(y.id); // sleeps by her (its den is hers)
        return;
    }
    const khy::ai::Species* s = m_ai.species(m_kinds[static_cast<size_t>(y.kind)].id);
    const float speed = std::sqrt(mother->velocity.x * mother->velocity.x + mother->velocity.z * mother->velocity.z);
    khy::ai::Order o;
    o.kind = khy::ai::Order::Kind::Follow;
    o.target = y.mother;
    o.distance = 1.5f + 2.0f * m_defs[static_cast<size_t>(y.kind)].height;
    o.run = s && speed > s->walkSpeed * 1.5f;
    if (self->order.kind != o.kind || self->order.target != o.target || self->order.run != o.run) m_ai.order(y.id, o);
}

std::string Wildlife::labelOf(int kind) const {
    const khy::ai::Species* s = kind >= 0 ? m_ai.species(m_kinds[static_cast<size_t>(kind)].id) : nullptr;
    std::string l = s ? s->label : std::string("animal");
    for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return l;
}

// A hunter with its kill: walks it home, the body dragged behind, and leaves
// it at the den as meat for the rest of them (or where it gave up).
void Wildlife::drag(Animal& a, float dt) {
    khy::ai::Agent* ag = m_ai.agent(a.id);
    const size_t p = indexOf(a.dragging);
    const khy::ai::Agent* prey = p == SIZE_MAX ? nullptr : m_ai.agent(a.dragging);
    auto let = [&](bool home) {
        if (p != SIZE_MAX) {
            Animal& body = m_animals[p];
            body.draggedBy = 0;
            if (prey && !body.carcass) body.carcass = m_ai.addPlace("meat", prey->position, 2.5f);
            if (home) note("a " + labelOf(a.kind) + " dragged a " + labelOf(body.kind) + " home to its den");
        }
        a.dragging = 0;
        m_ai.setEnabled(a.id, true);
    };
    if (!ag || !prey || a.dead) return let(false);
    a.dragFor += dt;
    const glm::vec2 to(ag->home.x - ag->position.x, ag->home.z - ag->position.z);
    const float dist = glm::length(to);
    if (dist < 3.0f) return let(true);
    if (a.dragFor > 150.0f) return let(false); // stuck: eaten where it is
    const khy::ai::Species* s = m_ai.species(m_kinds[static_cast<size_t>(a.kind)].id);
    const float speed = (s ? s->walkSpeed : 1.2f) * 0.7f; // heavy going
    const glm::vec2 dir = to / dist;
    const glm::vec2 at = glm::vec2(ag->position.x, ag->position.z) + dir * std::min(dist, speed * dt);
    const float yaw = std::atan2(dir.x, dir.y) * 180.0f / kPi;
    m_ai.setTransform(a.id, ground(at), glm::vec3(dir.x, 0.0f, dir.y) * speed, yaw);
    ag->anim = "walk";
    // The body behind, as far back as the two are long.
    const float behind = 0.5f * (m_defs[static_cast<size_t>(a.kind)].height + m_defs[static_cast<size_t>(m_animals[p].kind)].height) + 0.4f;
    m_ai.setTransform(a.dragging, ground(at - dir * behind), glm::vec3(0.0f), yaw + 180.0f);
}

// The grazers bite the grass they stand in; a meadow eaten down is closed to
// them (they go elsewhere) until it has grown back.
void Wildlife::graze(float dt) {
    if (!m_grazing.bite) return;
    for (Animal& a : m_animals) {
        if (a.dead || a.dragging) continue;
        const khy::ai::Agent* ag = m_ai.agent(a.id);
        if (!ag || ag->anim != "eat") continue;
        const khy::ai::Species* s = m_ai.species(m_kinds[static_cast<size_t>(a.kind)].id);
        if (!s || std::find(s->eats.begin(), s->eats.end(), "grass") == s->eats.end()) continue;
        a.grazeClock += dt;
        if (a.grazeClock < 1.0f) continue;
        a.grazeClock -= 1.0f;
        // A mouthful a second, wider for big animals: a cow crops a patch, a rabbit a tuft or two.
        const float h = m_defs[static_cast<size_t>(a.kind)].height;
        m_eaten += m_grazing.bite(ag->position.x, ag->position.z, std::clamp(0.5f * h + 0.3f, 0.4f, 1.6f), 0.12f);
    }
    if (!m_grazing.left) return;
    m_meadowClock += dt;
    if (m_meadowClock < 5.0f) return;
    m_meadowClock = 0.0f;
    for (Meadow& m : m_meadows) {
        const float left = m_grazing.left(m.at.x, m.at.y, m.at.z * 0.8f);
        if (m.full < 0.0f) m.full = left;
        if (m.full <= 0.0f) continue; // no grass was grown here: a place to graze all the same
        if (m.place && left < 0.3f * m.full) {
            m_ai.removePlace(m.place);
            m.place = 0;
        } else if (!m.place && left > 0.7f * m.full) {
            m.place = m_ai.addPlace("grass", ground({ m.at.x, m.at.y }), m.at.z * 0.8f);
        }
    }
}

int Wildlife::meadowsOpen() const {
    int n = 0;
    for (const Meadow& m : m_meadows) n += m.place != 0;
    return n;
}

void Wildlife::write(std::vector<khy::CrowdAgentGpu>& out) const {
    for (const Animal& a : m_animals) {
        const Kind& k = m_kinds[static_cast<size_t>(a.kind)];
        if (k.body < 0 || a.hidden || a.limp) continue;
        const khy::ai::Agent* ag = m_ai.agent(a.id);
        if (!ag) continue;
        khy::CrowdAgentGpu g;
        g.posYaw = glm::vec4(ag->position.x, feetY(a, *ag), ag->position.z, ag->yaw * kPi / 180.0f);
        g.look = khy::crowdPackLook(static_cast<uint32_t>(k.body), a.layer % std::max(1u, k.layers), a.action, a.from, a.blend);
        g.phase = a.phase;
        g.fromPhase = a.fromPhase;
        g.spare = a.age < 1.0f ? khy::crowdSpareScale(a.scale()) : 0.5f; // a young one smaller
        out.push_back(g);
    }
}

std::string Wildlife::name(size_t i) const {
    if (i >= m_animals.size()) return {};
    const Animal& a = m_animals[i];
    const khy::ai::Species* s = m_ai.species(m_kinds[static_cast<size_t>(a.kind)].id);
    return (s ? s->label : std::string("?")) + " " + std::to_string(a.id);
}

std::vector<std::string> Wildlife::describe(size_t i) const {
    std::vector<std::string> out;
    if (i >= m_animals.size()) return out;
    const Animal& a = m_animals[i];
    const khy::ai::Agent* ag = m_ai.agent(a.id);
    const khy::ai::Species* s = m_ai.species(m_kinds[static_cast<size_t>(a.kind)].id);
    if (!ag || !s) return out;
    const WildSpeciesDef& d = m_defs[static_cast<size_t>(a.kind)];
    std::string who = name(i);
    if (d.groups > 0 && s->flocks) who += " (" + std::string(d.lives == "farm" ? "the farm's" : "group " + std::to_string(a.group + 1)) + ")";
    out.push_back(who);
    if (a.dead) {
        out.push_back(a.draggedBy ? "Dead: killed, being dragged away" : "Dead: killed, lying where it fell");
        return out;
    }
    if (a.age < 1.0f)
        out.push_back("Young, " + percent(a.age) + " grown" + (a.mother && a.age < 0.6f ? std::string(", keeping to its mother") : std::string()));
    if (a.dragging) out.push_back("Dragging its kill home to the den");
    if (a.hidden) out.push_back("Underground in its burrow");
    if (const std::string act = m_ai.actionName(a.id); act == "shelter" || act == "huddle")
        out.push_back(act == "huddle" ? "Lying low where it is till the rain stops" : "Sheltering at its den till the rain stops");
    // Feelings, strongest first.
    std::vector<std::pair<float, khy::ai::Emotion>> feel;
    feel.reserve(static_cast<size_t>(khy::ai::kEmotions));
    for (size_t e = 0; e < khy::ai::kEmotions; ++e) feel.emplace_back(ag->emotions.level[e], static_cast<khy::ai::Emotion>(e));
    std::sort(feel.begin(), feel.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    std::string f = "Feels " + std::string(ag->emotions.label());
    for (size_t e = 0; e < 3; ++e)
        if (feel[e].first > 0.05f) f += (e == 0 ? ": " : ", ") + std::string(khy::ai::emotionName(feel[e].second)) + " " + percent(feel[e].first);
    out.push_back(f);
    std::string doing = "Doing: " + m_ai.actionName(a.id);
    if (ag->focus) {
        const int fk = kindOf(ag->focus);
        if (fk >= 0) doing += " (" + std::string(m_ai.species(m_kinds[static_cast<size_t>(fk)].id)->label) + ")";
        else if (ag->focus >= kPeopleBase) doing += " (a person)";
    }
    out.push_back(doing);
    std::string needs = "Needs:";
    for (const auto& [n, v] : ag->needs) needs += " " + n + " " + percent(v);
    out.push_back(needs);
    out.push_back("Its day: " + std::string(khy::ai::activityName(s->activity)) + ", awake " + percent(m_ai.input(a.id, "awake")) + "; health " +
                  percent(a.health));
    return out;
}

khy::LifeProfile Wildlife::profile(size_t i) const {
    khy::LifeProfile p;
    if (i >= m_animals.size()) return p;
    const Animal& a = m_animals[i];
    const khy::ai::Agent* ag = m_ai.agent(a.id);
    const khy::ai::Species* s = m_ai.species(m_kinds[static_cast<size_t>(a.kind)].id);
    const WildSpeciesDef& d = m_defs[static_cast<size_t>(a.kind)];
    p.kind = khy::LifeProfile::Kind::Animal;
    p.name = name(i);
    p.species = s ? s->label : d.id;
    p.age = a.age < 1.0f ? "young, " + percent(a.age) + " grown" : std::string("grown");
    const std::string where = d.lives == "forest" ? "in the forest" : d.lives == "lake" ? "by the lake" : d.lives == "far" ? "far out in the wild"
                            : d.lives == "hills" ? "up in the hills" : d.lives == "edge" ? "at the edge of town" : d.lives == "meadow" ? "in the meadows"
                                                                                                                  : "out in the wild";
    p.home = d.lives == "farm" ? std::string("the farm (the barn at night)") : (d.burrows ? "a burrow " : "a den ") + where;
    if (a.dead) {
        p.doing = a.draggedBy ? "dead: killed, being dragged away" : "dead: killed, lying where it fell";
        p.mood = "dead";
        return p;
    }
    if (!ag || !s) return p;
    p.doing = m_ai.actionName(a.id);
    if (a.hidden) p.doing = "underground in its burrow";
    else if (a.dragging) p.doing = "dragging its kill home to the den";
    else if (a.mother && a.age < 0.6f) p.doing += ", keeping to its mother";
    const char* up = s->activity == khy::ai::Activity::Day ? "Up by day" : s->activity == khy::ai::Activity::Night ? "Up at night"
                   : s->activity == khy::ai::Activity::Twilight                                                       ? "Up at dawn and dusk"
                                                                                                                       : "Up day and night, resting now and then";
    p.schedule.push_back(std::string(up) + (s->activity == khy::ai::Activity::Always ? "" : d.lives == "farm" ? ", asleep in the barn the rest" : ", asleep at its den the rest"));
    if (s->flocks) p.schedule.push_back(d.lives == "farm" ? "Keeps with the farm's herd" : "Keeps with group " + std::to_string(a.group + 1));
    const char* rain = d.rain == WildSpeciesDef::Rain::Huddle ? "lies low where it is" : d.rain == WildSpeciesDef::Rain::Ignore ? "carries on"
                     : d.rain == WildSpeciesDef::Rain::Burrow && d.burrows                                                     ? "goes underground"
                                                                                                                                : "shelters at its den";
    p.schedule.push_back(std::string("In heavy rain it ") + rain);
    for (const auto& [n, v] : ag->needs) p.needs.push_back({ n, std::clamp(v, 0.0f, 1.0f) });
    p.mood = ag->emotions.label();
    return p;
}

std::vector<std::string> Wildlife::census() const {
    std::vector<std::string> out;
    for (size_t k = 0; k < m_kinds.size(); ++k) {
        const Kind& kind = m_kinds[k];
        const khy::ai::Species* s = m_ai.species(kind.id);
        if (!s || kind.target == 0) continue;
        int asleep = 0, sheltering = 0;
        for (const Animal& a : m_animals)
            if (a.kind == static_cast<int>(k) && !a.dead) {
                const std::string act = m_ai.actionName(a.id);
                if (act == "shelter" || act == "huddle") ++sheltering;
                else if (const khy::ai::Agent* ag = m_ai.agent(a.id); ag && ag->anim == "sleep") ++asleep;
            }
        std::string line = s->label + " " + std::to_string(kind.alive);
        if (asleep) line += " (" + std::to_string(asleep) + " asleep)";
        if (sheltering) line += " (" + std::to_string(sheltering) + " out of the rain)";
        if (kind.killed) line += ", " + std::to_string(kind.killed) + " killed";
        if (kind.born) line += ", " + std::to_string(kind.born) + " born";
        if (kind.body < 0) line += " [not drawn: pack missing]";
        out.push_back(line);
    }
    return out;
}

uint64_t Wildlife::stateHash() const {
    uint64_t h = 1469598103934665603ull;
    for (const Animal& a : m_animals) {
        const khy::ai::Agent* ag = m_ai.agent(a.id);
        const int32_t v[6] = { static_cast<int32_t>(a.id), a.dead ? 1 : 0, static_cast<int32_t>(a.action),
                               ag ? static_cast<int32_t>(std::lround(ag->position.x * 100.0f)) : 0,
                               ag ? static_cast<int32_t>(std::lround(ag->position.z * 100.0f)) : 0, static_cast<int32_t>(std::lround(a.health * 1000.0f)) };
        h = khy::hash64(v, sizeof(v), h);
    }
    return h;
}

} // namespace khy_crowd
