#include "CrowdWorld.h"
#include "khy/Steps.h"

#include "khy/Random.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace khy_crowd {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool hasAny(const std::string& name, std::initializer_list<const char*> words) {
    for (const char* w : words)
        if (name.find(w) != std::string::npos) return true;
    return false;
}

bool inPacks(const khy::CatalogAsset& a, const std::vector<std::string>& packs) {
    if (packs.empty()) return true;
    const std::string p = lower(a.pack);
    for (const std::string& want : packs)
        if (p == lower(want)) return true;
    return false;
}

// Kit parts and bits a whole thing is made of: never placed on their own.
bool isPart(const std::string& n) {
    return hasAny(n, { "wall", "floor", "roof", "door", "window", "stair", "pillar", "frame", "trim", "glass", "_sign", "interior", "_int_",
                       "part", "piece", "modular", "_mod_", "beam", "railing", "fence", "awning", "balcony", "chimney", "ledge", "column",
                       "panel", "tile", "plank", "pipe", "cable", "rubble", "debris", "wheel", "tyre", "tire", "steering", "seat", "_lod",
                       "collider", "collision", "preset", "_cutout", "decal", "_card", "billboard", "leaf", "leaves", "branch",
                       "ground", "terrain", "_road", "path_", "sidewalk", "pavement", "water", "ocean", "skybox", "icon", "ui_" });
}

bool roleName(WorldRole role, const khy::CatalogAsset& a) {
    const std::string n = lower(a.name);
    if (a.skinned || n.rfind("sk_", 0) == 0) return false;
    switch (role) {
    case WorldRole::Building:
        return a.category == "Buildings" && !isPart(n);
    case WorldRole::Vehicle:
        return a.category == "Vehicles" && !isPart(n) && !hasAny(n, { "plane", "heli", "boat", "ship", "train", "tram", "rocket", "space", "mech" });
    case WorldRole::Lamp:
        return hasAny(n, { "lamp", "lightpole", "light_pole", "streetlight", "street_light", "lamppost", "lamp_post" }) &&
               !hasAny(n, { "wall", "ceiling", "desk", "table", "floor", "hanging", "bulb", "_glow", "crosslight" });
    case WorldRole::Bench:
        return hasAny(n, { "bench" }) && !hasAny(n, { "work", "weight", "_lab", "tool", "press" });
    case WorldRole::Bin:
        return hasAny(n, { "trashbin", "trash_bin", "trashcan", "trash_can", "garbagebin", "bin_0", "_bin" }) && !hasAny(n, { "cabin", "bag", "lid" });
    case WorldRole::Nature:
        return (a.category == "Environment" || a.category == "Props") && !isPart(n) &&
               hasAny(n, { "tree", "rock", "bush", "shrub", "fern", "cactus", "plant", "pine", "birch", "oak", "boulder", "stump", "log_" }) &&
               !hasAny(n, { "grass", "flower", "vine", "moss", "pot", "dead_leaf", "treehouse" });
    case WorldRole::Landmark:
        return !isPart(n) && (a.category == "Props" || a.category == "Environment" || a.category == "Buildings") &&
               hasAny(n, { "fountain", "statue", "stage", "gazebo", "kiosk", "stall", "tent", "ferris", "carousel", "shrine", "monument",
                           "bandstand", "booth", "foodcart", "food_cart", "hotdog", "icecream", "totem", "bonfire", "well_", "market", "marquee",
                           "playground", "slide", "swing", "obelisk", "sculpture", "bigtree", "tree_large", "tree_big" });
    }
    return false;
}

float facing(glm::vec2 dir) { return glm::degrees(std::atan2(dir.x, dir.y)); }

const WorldModel* pick(const std::vector<WorldModel>& from, khy::Rng& rng) {
    if (from.empty()) return nullptr;
    return &from[rng.below(static_cast<uint32_t>(from.size()))];
}

} // namespace

const std::array<WorldDistrict, 4>& worldDistricts() {
    static const std::array<WorldDistrict, 4> d{ {
        { "City",
          { "POLYGON_City_SourceFiles", "POLYGON_City", "POLYGON_Town", "POLYGON_Shops", "POLYGON_Coffee_Shop", "POLYGON_Casino", "POLYGON_Heist",
            "POLYGON_Office", "POLYGON_Shopping_Plaza_Map", "POLYGON_Construction", "POLYGON_Spy_Kit", "POLYGON_Street_Racer" },
          { "POLYGON_NatureBiomes_MeadowForest", "POLYGON_Nature" } },
        { "Sci-fi",
          { "POLYGON_SciFi_City", "POLYGON_Scifi_Space", "POLYGON_Mech", "POLYGON_Kaiju" },
          { "POLYGON_NatureBiomes_AlpineMountain", "POLYGON_Snow_Kit" } },
        { "Fantasy",
          { "POLYGON_Viking_Realm", "POLYGON_Dungeons_Realms", "POLYGON_Goblin_War_Camp", "POLYGON_Pirate_Pack", "POLYGON_Frog_Shrine",
            "POLYGON_Fantasy_Rivals", "POLYGON_Dungeon", "POLYGON_Werewolf" },
          { "POLYGON_NatureBiomes_MeadowForest", "POLYGON_Nature" } },
        { "Country",
          { "POLYGON_Farm", "POLYGON_Horror_Carnival", "POLYGON_Kids", "POLYGON_Generic", "POLYGON_Starter", "POLYGON_Explorer_Kit",
            "POLYGON_Easter", "POLYGON_Xmas", "POLYGON_Santa", "POLYGON_Snow_Kit" },
          { "POLYGON_NatureBiomes_AridDesert", "POLYGON_Nature" } },
    } };
    return d;
}

std::vector<const khy::CatalogAsset*> worldCandidates(const khy::AssetCatalog& catalog, WorldRole role, const std::vector<std::string>& packs,
                                                      uint64_t seed) {
    std::vector<const khy::CatalogAsset*> out;
    for (const khy::CatalogAsset& a : catalog.assets)
        if (inPacks(a, packs) && roleName(role, a)) out.push_back(&a);
    // Shuffled, but the same every run: a fixed seed.
    khy::Rng rng(seed ^ (static_cast<uint64_t>(role) * 0x9E3779B97F4A7C15ull));
    for (size_t i = out.size(); i > 1; --i) std::swap(out[i - 1], out[rng.below(static_cast<uint32_t>(i))]);
    return out;
}

float worldUnitScale(WorldRole role, glm::vec3 size) {
    const float across = std::max(size.x, size.z), tall = size.y;
    // Synty's whole-building and big-prop source files are often in centimetres.
    if (role == WorldRole::Building && across < 0.6f && tall < 0.9f) return 100.0f;
    if (role == WorldRole::Landmark && across < 0.08f && tall < 0.08f) return 100.0f;
    if (role == WorldRole::Vehicle && across < 0.15f) return 100.0f;
    if (role == WorldRole::Nature && tall < 0.03f && across < 0.03f) return 100.0f;
    return 1.0f;
}

std::array<int, 4> worldSideDetail(const khy::ModelData& model) {
    std::array<int, 4> out{};
    const glm::vec3 lo = model.boundsMin, hi = model.boundsMax, size = hi - lo;
    const std::array<glm::vec3, 4> dirs{ glm::vec3(0, 0, 1), glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0) };
    for (const khy::ModelMesh& mesh : model.meshes) {
        if (mesh.skinned) continue; // vertices not in model space
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const glm::vec3 a = mesh.vertices[mesh.indices[i]].position, b = mesh.vertices[mesh.indices[i + 1]].position,
                            c = mesh.vertices[mesh.indices[i + 2]].position;
            const glm::vec3 cr = glm::cross(b - a, c - a);
            const float len = glm::length(cr);
            if (len <= 0.0f) continue;
            const glm::vec3 n = cr / len, mid = (a + b + c) / 3.0f;
            for (size_t k = 0; k < 4; ++k) {
                if (glm::dot(n, dirs[k]) < 0.5f) continue;
                // Near that side: within a quarter of the model's size along the axis from its edge.
                const int axis = k < 2 ? 2 : 0;
                const float edge = (k % 2 == 0) ? hi[axis] : lo[axis];
                if (std::fabs(mid[axis] - edge) < 0.25f * size[axis]) ++out[k];
            }
        }
    }
    return out;
}

int worldDetailedSides(const std::array<int, 4>& sides, int* plainest) {
    const int most = *std::max_element(sides.begin(), sides.end());
    int count = 0, least = 0;
    for (int k = 0; k < 4; ++k) {
        if (sides[static_cast<size_t>(k)] >= 24 && sides[static_cast<size_t>(k)] * 5 >= most) ++count;
        if (sides[static_cast<size_t>(k)] < sides[static_cast<size_t>(least)]) least = k;
    }
    if (plainest) *plainest = least;
    return count;
}

float worldTurnFor(int plainest) {
    // Turning by a maps +z to (sin a, cos a) and +x to (cos a, -sin a): each side to -z.
    switch (plainest) {
    case 0: return 180.0f;
    case 2: return 90.0f;
    case 3: return -90.0f;
    default: return 0.0f;
    }
}

bool worldSizeFits(WorldRole role, glm::vec3 s) {
    const float across = std::max(s.x, s.z), narrow = std::min(s.x, s.z);
    switch (role) {
    case WorldRole::Building: return narrow >= 4.0f && across <= 50.0f && s.y >= 3.0f && s.y <= 90.0f;
    case WorldRole::Vehicle: return across >= 2.5f && across <= 14.0f && narrow >= 1.0f && narrow <= 4.0f && s.y >= 0.8f && s.y <= 5.0f;
    case WorldRole::Lamp: return s.y >= 2.5f && s.y <= 12.0f && narrow <= 1.5f && across <= 5.0f;
    case WorldRole::Bench: return s.y >= 0.3f && s.y <= 1.6f && across >= 0.8f && across <= 4.5f;
    case WorldRole::Bin: return s.y >= 0.4f && s.y <= 2.0f && across <= 2.0f;
    case WorldRole::Nature: return s.y >= 0.4f && s.y <= 35.0f && across <= 25.0f;
    case WorldRole::Landmark: return across >= 1.2f && across <= 30.0f && s.y >= 1.0f && s.y <= 30.0f;
    }
    return false;
}

WorldLayout layoutWorld(const WorldInput& in) {
    WorldLayout out;
    khy::Rng rng(in.seed);
    const float E = in.halfSide;
    const float roadIn = E + 1.0f, roadOut = E + 15.0f, paveOut = E + 22.0f, lotOut = E + 72.0f;
    const float wild = std::max(160.0f, E * 0.45f);
    const float outer = lotOut + wild;
    out.roadInner = roadIn;
    out.roadOuter = roadOut;
    out.extent = outer;

    // The ground: the square's paving, then rings (each as four strips that don't overlap).
    auto ring = [&](float a, float b, glm::vec3 colour) {
        out.strips.push_back({ { -b, -b }, { b, -a }, 0.0f, colour }); // north
        out.strips.push_back({ { -b, a }, { b, b }, 0.0f, colour });   // south
        out.strips.push_back({ { -b, -a }, { -a, a }, 0.0f, colour }); // west
        out.strips.push_back({ { a, -a }, { b, a }, 0.0f, colour });   // east
    };
    out.strips.push_back({ { -roadIn, -roadIn }, { roadIn, roadIn }, 0.0f, glm::vec3(0.47f, 0.46f, 0.43f) });
    ring(roadIn, roadOut, glm::vec3(0.16f, 0.16f, 0.17f));
    ring(roadOut, paveOut, glm::vec3(0.55f, 0.54f, 0.51f));
    ring(paveOut, lotOut, glm::vec3(0.33f, 0.36f, 0.30f));

    // The four sides: n points out of the square, t along it.
    const std::array<glm::vec2, 4> normals{ glm::vec2(0, -1), glm::vec2(1, 0), glm::vec2(0, 1), glm::vec2(-1, 0) };
    for (int side = 0; side < 4; ++side) {
        const glm::vec2 n = normals[static_cast<size_t>(side)];
        const glm::vec2 t(-n.y, n.x);
        auto at = [&](float out_, float along) {
            const glm::vec2 p = n * out_ + t * along;
            return glm::vec3(p.x, 0.0f, p.y);
        };
        const std::vector<WorldModel>& blds = in.buildings[static_cast<size_t>(side)].empty() ? in.buildings[0] : in.buildings[static_cast<size_t>(side)];
        // Buildings shoulder to shoulder facing the square, from corner to corner.
        const float L = paveOut;
        float u = -L + 2.0f;
        int misses = 0;
        while (!blds.empty() && u < L - 4.0f && misses < 20) {
            const WorldModel* m = pick(blds, rng);
            const float w = m->size.x, d = m->size.z;
            if (u + w > L || d > lotOut - paveOut + 8.0f) {
                ++misses;
                continue;
            }
            out.pieces.push_back({ m->id, at(paveOut + 1.0f + d * 0.5f, u + w * 0.5f), facing(-n) + m->turn, 1.0f });
            u += w + rng.range(1.0f, 4.0f);
        }
        // The pavement: lamps along the kerb, benches looking at the square, bins.
        for (const float a : khy::steps<float>(-E, E, 24.0f)) {
            if (const WorldModel* m = pick(in.lamps, rng)) out.pieces.push_back({ m->id, at(roadOut + 1.0f, a), facing(-n), 1.0f });
            if (const WorldModel* m = pick(in.benches, rng)) out.pieces.push_back({ m->id, at(roadOut + 4.5f, a + 12.0f), facing(-n), 1.0f });
            if (static_cast<int>(std::lround(a / 24.0f)) % 2 == 0)
                if (const WorldModel* m = pick(in.bins, rng)) out.pieces.push_back({ m->id, at(roadOut + 1.2f, a + 5.0f), facing(-n), 1.0f });
        }
        // Parked along the outer lane, nose along the road.
        for (const float a : khy::steps<float>(-E, E, 8.0f)) {
            if (!rng.chance(0.55f)) continue;
            const WorldModel* m = pick(in.vehicles, rng);
            if (!m) break;
            // Long side along the road: a model longer in x than z turns a quarter more.
            const float yaw = facing(t) + (m->size.x > m->size.z ? 90.0f : 0.0f) + (rng.chance(0.5f) ? 180.0f : 0.0f);
            out.pieces.push_back({ m->id, at(roadOut - 2.6f, a), yaw, 1.0f });
        }
    }

    // Nature to the horizon, thinning out; each district's own.
    {
        const float area = 4.0f * (outer * outer - lotOut * lotOut);
        const int count = std::min(6000, static_cast<int>(area / 260.0f));
        for (int k = 0; k < count; ++k) {
            const glm::vec2 p(rng.range(-outer, outer), rng.range(-outer, outer));
            const float reach = std::max(std::fabs(p.x), std::fabs(p.y));
            if (reach < lotOut + 3.0f) continue;
            // Fewer the farther out: half as many at the edge.
            if (!rng.chance(1.0f - 0.5f * (reach - lotOut) / wild)) continue;
            const int side = std::fabs(p.x) > std::fabs(p.y) ? (p.x > 0.0f ? 1 : 3) : (p.y > 0.0f ? 2 : 0);
            const std::vector<WorldModel>& from = in.nature[static_cast<size_t>(side)].empty() ? in.nature[0] : in.nature[static_cast<size_t>(side)];
            if (const WorldModel* m = pick(from, rng)) out.pieces.push_back({ m->id, glm::vec3(p.x, 0.0f, p.y), rng.range(0.0f, 360.0f), rng.range(0.8f, 1.25f), true });
        }
        out.strips.push_back({ { -outer, -outer }, { outer, -lotOut }, 0.0f, glm::vec3(0.30f, 0.37f, 0.24f), true });
        out.strips.push_back({ { -outer, lotOut }, { outer, outer }, 0.0f, glm::vec3(0.30f, 0.37f, 0.24f), true });
        out.strips.push_back({ { -outer, -lotOut }, { -lotOut, lotOut }, 0.0f, glm::vec3(0.30f, 0.37f, 0.24f), true });
        out.strips.push_back({ { lotOut, -lotOut }, { outer, lotOut }, 0.0f, glm::vec3(0.30f, 0.37f, 0.24f), true });
    }

    // Things standing in the crowd: on a grid of 70 m, jittered, about half the places; the
    // biggest in the middle. At most 9 m across a radius, so the crowd flows round them.
    if (!in.landmarks.empty()) {
        std::vector<WorldModel> bySize = in.landmarks;
        std::sort(bySize.begin(), bySize.end(), [](const WorldModel& a, const WorldModel& b) {
            return std::max(a.size.x, a.size.z) > std::max(b.size.x, b.size.z);
        });
        auto place = [&](const WorldModel& m, glm::vec2 p) {
            const float across = std::max(m.size.x, m.size.z);
            const float scale = std::min(1.0f, 18.0f / std::max(across, 0.01f));
            const float radius = 0.5f * std::sqrt(m.size.x * m.size.x + m.size.z * m.size.z) * scale * 0.9f + 0.3f;
            out.pieces.push_back({ m.id, glm::vec3(p.x, 0.0f, p.y), rng.range(0.0f, 360.0f), scale });
            out.obstacles.emplace_back(p.x, p.y, radius);
            out.landmarks.emplace_back(p.x, m.size.y * scale, p.y);
        };
        place(bySize.front(), glm::vec2(0.0f));
        constexpr float kSpacing = 70.0f;
        const float lim = E - 15.0f;
        for (const float z : khy::steps<float>(-lim, lim, kSpacing))
            for (const float x : khy::steps<float>(-lim, lim, kSpacing)) {
                glm::vec2 p(x + rng.range(-12.0f, 12.0f), z + rng.range(-12.0f, 12.0f));
                if (glm::length(p) < 35.0f || std::max(std::fabs(p.x), std::fabs(p.y)) > lim || !rng.chance(0.55f)) continue;
                place(*pick(in.landmarks, rng), p);
            }
    }
    return out;
}

} // namespace khy_crowd
