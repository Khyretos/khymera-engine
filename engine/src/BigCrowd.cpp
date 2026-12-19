// Credit: see khy/BigCrowd.h.

#include "khy/BigCrowd.h"

#include "khy/AnimRig.h"
#include "khy/Hash.h"
#include "khy/Index.h"
#include "khy/MeshLod.h"
#include "khy/Impostor.h"
#include "khy/Random.h"
#include "khy/TaskPool.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <queue>
#include <stdexcept>

namespace khy {

namespace {

constexpr float kPi = 3.14159265358979f;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// "Armature|Walk_Loop" -> "walk_loop"
std::string clipKey(const std::string& name) {
    const size_t bar = name.find_last_of('|');
    return lower(bar == std::string::npos ? name : name.substr(bar + 1));
}

constexpr const char* kPalettePrefix = "palette:";
constexpr size_t kMaxPaletteColours = 64;
constexpr uint32_t kPaletteCell = 16; // texels a colour, each way

// A clip name's held frame: "IdleToLay@end" is the clip's last frame as a still pose (1), "@start" its first (-1), else 0.
int heldFrame(std::string& key) {
    for (const auto& [tail, held] : { std::pair{ std::string("@end"), 1 }, std::pair{ std::string("@start"), -1 } })
        if (key.size() > tail.size() && key.compare(key.size() - tail.size(), tail.size(), tail) == 0) {
            key.resize(key.size() - tail.size());
            return held;
        }
    return 0;
}

int findClip(const ModelData& rig, CrowdAction action, const CrowdBakeOptions& o, int& held) {
    for (const std::string& want : o.clipNames[static_cast<size_t>(action)]) {
        std::string key = clipKey(want);
        const int h = heldFrame(key);
        for (size_t i = 0; i < rig.animations.size(); ++i)
            if (clipKey(rig.animations[i].name) == key) {
                held = h;
                return static_cast<int>(i);
            }
    }
    for (const std::string& want : crowdClipNames(action)) {
        std::string key = want;
        const int h = heldFrame(key);
        for (size_t i = 0; i < rig.animations.size(); ++i)
            if (clipKey(rig.animations[i].name) == key) {
                held = h;
                return static_cast<int>(i);
            }
    }
    return -1;
}

int findCanonicalBone(const ModelData& m, const char* canonical) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (canonicalBoneName(m.bones[b].name) == canonical) return static_cast<int>(b);
    return -1;
}

std::vector<glm::mat4> worldOf(const ModelData& m, const std::vector<glm::mat4>& locals) {
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * locals[b] : locals[b];
    }
    return world;
}

float wrapAngle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

uint64_t splitmix(uint64_t& s) {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}
float unitOf(uint64_t& s) { return static_cast<float>(splitmix(s) >> 40) * (1.0f / 16777216.0f); }

} // namespace

const char* crowdActionName(CrowdAction a) {
    switch (a) {
    case CrowdAction::Idle: return "idle";
    case CrowdAction::Walk: return "walk";
    case CrowdAction::Run: return "run";
    case CrowdAction::Talk: return "talk";
    case CrowdAction::Sit: return "sit";
    case CrowdAction::SitTalk: return "sit and talk";
    case CrowdAction::Dance: return "dance";
    case CrowdAction::Cheer: return "cheer";
    case CrowdAction::Trot: return "trot";
    case CrowdAction::Eat: return "eat";
    case CrowdAction::Drink: return "drink";
    case CrowdAction::Sleep: return "sleep";
    case CrowdAction::Look: return "look";
    case CrowdAction::Call: return "call";
    case CrowdAction::Attack: return "attack";
    case CrowdAction::Swim: return "swim";
    case CrowdAction::Count: break;
    }
    return "?";
}

const std::vector<std::string>& crowdClipNames(CrowdAction a) {
    static const std::array<std::vector<std::string>, kCrowdActions> names{ {
        { "idle_loop", "idle", "idle_01" },
        { "walk_loop", "walk", "walking", "walk_formal_loop" },
        { "jog_fwd_loop", "jog", "run_loop", "run", "sprint_loop" },
        { "idle_talking_loop", "talk", "talking" },
        { "sitting_idle_loop", "sit_idle", "sitting" },
        { "sitting_talking_loop", "sitting_idle_loop" },
        { "dance_loop", "dance" },
        { "cheer_loop", "cheer", "victory", "celebration", "spell_simple_idle_loop" },
        { "trot", "trot_loop" },
        { "eat", "eat_loop", "eating", "graze" },
        { "drink", "drink_loop", "drinking" },
        // Lying down: a sleep loop, else the end of lying down (UAL2) or of a fall (UAL1) held still.
        { "sleep", "sleep_loop", "sleeping", "sleep_idle", "idletolay@end", "laytoidle@start", "death01@end" },
        { "look", "idle_look", "alert" },
        { "call", "howl", "roar" },
        { "attack", "attack_loop", "bite" },
        { "swim", "swim_loop", "swimming" },
    } };
    return names[static_cast<size_t>(a)];
}

bool crowdPalette(const std::string& albedo, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height) {
    const std::string prefix = kPalettePrefix;
    if (albedo.rfind(prefix, 0) != 0) return false;
    std::vector<std::array<uint8_t, 3>> colours;
    for (size_t at = prefix.size(); at < albedo.size(); at += 7) { // "rrggbb," each
        unsigned r = 0, g = 0, b = 0;
        if (at + 6 > albedo.size() || std::sscanf(albedo.c_str() + at, "%2x%2x%2x", &r, &g, &b) != 3) return false;
        colours.push_back({ static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b) });
    }
    if (colours.empty() || colours.size() > kMaxPaletteColours) return false;
    width = kPaletteCell * static_cast<uint32_t>(colours.size());
    height = kPaletteCell;
    rgba.assign(size_t(width) * height * 4, 255);
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x)
            std::copy_n(colours[x / kPaletteCell].begin(), 3, rgba.begin() + static_cast<std::ptrdiff_t>((size_t(y) * width + x) * 4));
    return true;
}

bool crowdActionMoves(CrowdAction a) {
    return a == CrowdAction::Walk || a == CrowdAction::Run || a == CrowdAction::Trot || a == CrowdAction::Swim;
}

ModelData withClipsFrom(const ModelData& body, const std::vector<const ModelData*>& sources) {
    ModelData out = body;
    for (const ModelData* src : sources) {
        if (!src || src == &body || src->animations.empty()) continue;
        const BoneMatch match = matchBones(*src, body);
        if (match.matched < 8) continue;
        std::vector<ModelAnimation> clips = retargetAnimations(*src, body, match);
        for (ModelAnimation& c : clips) out.animations.push_back(std::move(c));
    }
    return out;
}

// ---------------------------------------------------------------- baking

void crowdPackUv(const glm::vec2& uv, uint8_t out[4]) {
    glm::vec2 u = uv - glm::floor(uv); // atlases repeat
    const uint32_t x = static_cast<uint32_t>(std::lround(std::clamp(u.x, 0.0f, 1.0f) * 65535.0f));
    const uint32_t y = static_cast<uint32_t>(std::lround(std::clamp(u.y, 0.0f, 1.0f) * 65535.0f));
    out[0] = static_cast<uint8_t>(x >> 8);
    out[1] = static_cast<uint8_t>(x & 255u);
    out[2] = static_cast<uint8_t>(y >> 8);
    out[3] = static_cast<uint8_t>(y & 255u);
}

glm::vec2 crowdUnpackUv(const uint8_t in[4]) {
    return { static_cast<float>((uint32_t(in[0]) << 8) | in[1]) / 65535.0f, static_cast<float>((uint32_t(in[2]) << 8) | in[3]) / 65535.0f };
}

uint32_t crowdPackLook(uint32_t body, uint32_t layer, CrowdAction action, CrowdAction from, float blend) {
    const uint32_t b = static_cast<uint32_t>(std::lround(std::clamp(blend, 0.0f, 1.0f) * 255.0f));
    return (body & 255u) | ((layer & 255u) << 8) | ((static_cast<uint32_t>(action) & 15u) << 16) | ((static_cast<uint32_t>(from) & 15u) << 20) | (b << 24);
}

const glm::vec4* crowdPaletteFrame(const CrowdBodyBake& bake, CrowdAction action, float seconds) {
    const CrowdClipBake* c = &bake.clips[static_cast<size_t>(action)];
    if (c->frames == 0) c = &bake.clips[0];
    if (c->frames == 0 || bake.palette.empty()) return nullptr;
    float t = seconds;
    if (c->loop && c->duration > 0.0f) t = std::fmod(std::fmod(t, c->duration) + c->duration, c->duration);
    const uint32_t f = std::min(c->frames - 1, static_cast<uint32_t>(std::lround(std::max(0.0f, t * c->fps))) % std::max(1u, c->frames));
    return &bake.palette[(static_cast<size_t>(c->firstFrame + f) * bake.bones) * 3];
}

glm::vec3 crowdSkinPosition(const CrowdBodyBake& bake, const glm::vec4* frame, const CrowdVertex& v) {
    const glm::vec4 p(v.position, 1.0f);
    glm::vec3 out(0.0f);
    for (int k = 0; k < 4; ++k) {
        if (!v.weights[k]) continue;
        const uint32_t j = std::min<uint32_t>(v.joints[k], bake.bones - 1);
        const glm::vec4* r = frame + static_cast<size_t>(j) * 3;
        out += (static_cast<float>(v.weights[k]) / 255.0f) * glm::vec3(glm::dot(r[0], p), glm::dot(r[1], p), glm::dot(r[2], p));
    }
    return out;
}

namespace {

glm::vec3 skinNormal(const CrowdBodyBake& bake, const glm::vec4* frame, const CrowdVertex& v) {
    glm::vec3 n(0.0f);
    for (int k = 0; k < 4; ++k) {
        if (!v.weights[k]) continue;
        const uint32_t j = std::min<uint32_t>(v.joints[k], bake.bones - 1);
        const glm::vec4* r = frame + static_cast<size_t>(j) * 3;
        n += (static_cast<float>(v.weights[k]) / 255.0f) * glm::vec3(glm::dot(glm::vec3(r[0]), v.normal), glm::dot(glm::vec3(r[1]), v.normal), glm::dot(glm::vec3(r[2]), v.normal));
    }
    const float len = glm::length(n);
    return len > 1e-8f ? n / len : v.normal;
}

// The card: a little CPU rasteriser (as khy::bakeImpostor) storing each
// covered pixel's UV and normal, so any colour variant of the body can be
// drawn from one set of pictures.
void bakeCards(CrowdBodyBake& b, const std::vector<const glm::vec4*>& poses, const CrowdBakeOptions& o) {
    const int V = std::clamp(o.cardViews, 2, 16), S = std::clamp(o.cardSize, 8, 256), ss = std::clamp(o.supersample, 1, 4);
    const int P = static_cast<int>(poses.size());
    b.cardViews = V;
    b.cardSize = S;
    b.cardPoses = P;
    // One sphere for every pose: the card doesn't jump in size between them.
    std::vector<std::vector<glm::vec3>> posed(poses.size()), normals(poses.size());
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (size_t p = 0; p < poses.size(); ++p) {
        posed[p].resize(b.vertices.size());
        normals[p].resize(b.vertices.size());
        for (size_t i = 0; i < b.vertices.size(); ++i) {
            posed[p][i] = crowdSkinPosition(b, poses[p], b.vertices[i]);
            normals[p][i] = skinNormal(b, poses[p], b.vertices[i]);
            lo = glm::min(lo, posed[p][i]);
            hi = glm::max(hi, posed[p][i]);
        }
    }
    b.cardCentre = 0.5f * (lo + hi);
    float r = 0.0f;
    for (const auto& ps : posed)
        for (const glm::vec3& q : ps) r = std::max(r, glm::length(q - b.cardCentre));
    b.cardRadius = std::max(0.05f, r * 1.02f);
    const size_t W = static_cast<size_t>(b.cardWidth()), H = static_cast<size_t>(b.cardHeight());
    b.cardNormal.assign(W * H * 4, 0);
    b.cardUv.assign(W * H * 4, 0);
    const int SS = S * ss;
    struct Px {
        float depth;
        glm::vec3 n;
        glm::vec2 uv;
        bool hit;
    };
    std::vector<Px> px(static_cast<size_t>(SS) * static_cast<size_t>(SS));
    const CrowdBodyBake::Range& full = b.levels[0];
    for (int p = 0; p < P; ++p)
        for (int vj = 0; vj < V; ++vj)
            for (int vi = 0; vi < V; ++vi) {
                const glm::vec3 d = impostorFrameDirection(vi, vj, V);
                glm::vec3 right, up;
                impostorFrameBasis(d, right, up);
                std::fill(px.begin(), px.end(), Px{ -1e30f, glm::vec3(0.0f), glm::vec2(0.0f), false });
                const auto& ps = posed[static_cast<size_t>(p)];
                const auto& ns = normals[static_cast<size_t>(p)];
                for (uint32_t t = full.first; t + 2 < full.first + full.count; t += 3) {
                    glm::vec3 s[3];
                    uint32_t id[3];
                    for (int k = 0; k < 3; ++k) {
                        id[k] = b.indices[t + static_cast<uint32_t>(k)];
                        const glm::vec3 q = ps[id[k]] - b.cardCentre;
                        s[k] = { (glm::dot(q, right) / b.cardRadius * 0.5f + 0.5f) * static_cast<float>(SS),
                                 (0.5f - glm::dot(q, up) / b.cardRadius * 0.5f) * static_cast<float>(SS), glm::dot(q, d) };
                    }
                    const float area = (s[1].x - s[0].x) * (s[2].y - s[0].y) - (s[2].x - s[0].x) * (s[1].y - s[0].y);
                    if (std::abs(area) < 1e-12f) continue;
                    const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ s[0].x, s[1].x, s[2].x }))));
                    const int x1 = std::min(SS - 1, static_cast<int>(std::ceil(std::max({ s[0].x, s[1].x, s[2].x }))));
                    const int y0 = std::max(0, static_cast<int>(std::floor(std::min({ s[0].y, s[1].y, s[2].y }))));
                    const int y1 = std::min(SS - 1, static_cast<int>(std::ceil(std::max({ s[0].y, s[1].y, s[2].y }))));
                    for (int y = y0; y <= y1; ++y)
                        for (int x = x0; x <= x1; ++x) {
                            const float fx = static_cast<float>(x) + 0.5f, fy = static_cast<float>(y) + 0.5f;
                            const float w0 = ((s[1].x - fx) * (s[2].y - fy) - (s[2].x - fx) * (s[1].y - fy)) / area;
                            const float w1 = ((s[2].x - fx) * (s[0].y - fy) - (s[0].x - fx) * (s[2].y - fy)) / area;
                            const float w2 = 1.0f - w0 - w1;
                            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                            const float depth = w0 * s[0].z + w1 * s[1].z + w2 * s[2].z;
                            Px& out = px[static_cast<size_t>(y) * static_cast<size_t>(SS) + static_cast<size_t>(x)];
                            if (out.hit && depth <= out.depth) continue;
                            glm::vec3 n = w0 * ns[id[0]] + w1 * ns[id[1]] + w2 * ns[id[2]];
                            const float len = glm::length(n);
                            n = len > 1e-8f ? n / len : d;
                            const glm::vec2 uv = w0 * b.vertices[id[0]].uv + w1 * b.vertices[id[1]].uv + w2 * b.vertices[id[2]].uv;
                            out = { depth, n, uv, true };
                        }
                }
                for (int y = 0; y < S; ++y)
                    for (int x = 0; x < S; ++x) {
                        glm::vec3 n(0.0f);
                        int hits = 0;
                        const Px* first = nullptr;
                        for (int sy = 0; sy < ss; ++sy)
                            for (int sx = 0; sx < ss; ++sx) {
                                const Px& q = px[static_cast<size_t>(y * ss + sy) * static_cast<size_t>(SS) + static_cast<size_t>(x * ss + sx)];
                                if (!q.hit) continue;
                                if (!first || q.depth > first->depth) first = &q; // the nearest one's UV (UVs don't average)
                                n += q.n;
                                ++hits;
                            }
                        if (!hits) continue;
                        n = glm::length(n) > 1e-8f ? glm::normalize(n) : first->n;
                        const size_t ox = toIndex((p * V + vi) * S + x), oy = toIndex(vj * S + y);
                        uint8_t* nm = &b.cardNormal[(oy * W + ox) * 4];
                        nm[0] = static_cast<uint8_t>(std::lround((n.x * 0.5f + 0.5f) * 255.0f));
                        nm[1] = static_cast<uint8_t>(std::lround((n.y * 0.5f + 0.5f) * 255.0f));
                        nm[2] = static_cast<uint8_t>(std::lround((n.z * 0.5f + 0.5f) * 255.0f));
                        nm[3] = static_cast<uint8_t>(std::lround(255.0f * static_cast<float>(hits) / static_cast<float>(ss * ss)));
                        crowdPackUv(first->uv, &b.cardUv[(oy * W + ox) * 4]);
                    }
            }
}

} // namespace

CrowdBodyBake bakeCrowdBody(const ModelData& body, const ModelData& clipSource, const CrowdBakeOptions& o) {
    if (!body.isSkinned() || body.bones.empty()) throw std::runtime_error("bakeCrowdBody: the body has no skinned mesh");
    if (body.bones.size() > 255) throw std::runtime_error("bakeCrowdBody: more than 255 bones");
    CrowdBodyBake b;
    b.name = body.sourcePath;
    b.bones = static_cast<uint32_t>(body.bones.size());

    // The clips on this skeleton.
    ModelData rig;
    rig.bones = body.bones;
    rig.boundsMin = body.boundsMin;
    rig.boundsMax = body.boundsMax;
    if (&clipSource == &body || clipSource.animations.empty()) {
        rig.animations = body.animations;
    } else {
        const BoneMatch match = matchBones(clipSource, body);
        if (match.matched < 8) throw std::runtime_error("bakeCrowdBody: the clips' skeleton doesn't match the body's");
        rig.animations = retargetAnimations(clipSource, body, match);
    }

    // The mesh: every skinned part as one (Synty people are one part on one atlas). With no texture anywhere, the
    // parts' flat colours become one picture: a column a material.
    bool textured = false, coloured = false;
    for (const ModelMesh& m : body.meshes) {
        if (!m.skinned || m.material >= body.materials.size()) continue;
        textured = textured || !body.materials[m.material].albedoTexture.empty();
        coloured = coloured || body.materials[m.material].baseColor != glm::vec3(1.0f);
    }
    const bool palette = !textured && coloured && body.materials.size() <= kMaxPaletteColours;
    if (palette) {
        b.albedo = kPalettePrefix;
        for (size_t i = 0; i < body.materials.size(); ++i) {
            const glm::vec3 rgb = glm::clamp(body.materials[i].baseColor, 0.0f, 1.0f) * 255.0f + 0.5f;
            char hex[8];
            std::snprintf(hex, sizeof hex, "%02x%02x%02x", static_cast<int>(rgb.r), static_cast<int>(rgb.g), static_cast<int>(rgb.b));
            b.albedo += std::string(i ? "," : "") + hex;
        }
    }
    for (const ModelMesh& m : body.meshes) {
        if (!m.skinned) continue;
        const uint32_t base = static_cast<uint32_t>(b.vertices.size());
        for (const ModelVertex& v : m.vertices) {
            CrowdVertex c;
            c.position = v.position;
            c.normal = v.normal;
            c.uv = palette && m.material < body.materials.size()
                       ? glm::vec2((static_cast<float>(m.material) + 0.5f) / static_cast<float>(body.materials.size()), 0.5f)
                       : v.uv;
            // Weights to bytes summing to 255 (the biggest takes the rounding).
            const float sum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
            int total = 0, biggest = 0;
            for (int k = 0; k < 4; ++k) {
                const float w = sum > 1e-6f ? v.weights[k] / sum : (k == 0 ? 1.0f : 0.0f);
                c.weights[k] = static_cast<uint8_t>(std::lround(std::clamp(w, 0.0f, 1.0f) * 255.0f));
                c.joints[k] = static_cast<uint8_t>(std::min<uint32_t>(v.joints[k], 254u));
                total += c.weights[k];
                if (c.weights[k] > c.weights[biggest]) biggest = k;
            }
            c.weights[biggest] = static_cast<uint8_t>(std::clamp(c.weights[biggest] + (255 - total), 0, 255));
            b.vertices.push_back(c);
        }
        for (uint32_t i : m.indices) b.indices.push_back(base + i);
        if (b.albedo.empty() && m.material < body.materials.size()) b.albedo = body.materials[m.material].albedoTexture;
    }
    b.levels[0] = { 0, static_cast<uint32_t>(b.indices.size()) };
    {
        // Coarser levels: fewer triangles over the same vertices.
        ModelMesh whole;
        whole.skinned = true;
        whole.vertices.reserve(b.vertices.size());
        for (const CrowdVertex& c : b.vertices) {
            ModelVertex v;
            v.position = c.position;
            v.normal = c.normal;
            v.uv = c.uv;
            whole.vertices.push_back(v);
        }
        whole.indices = b.indices;
        for (int l = 1; l < kCrowdMeshLevels; ++l) {
            std::vector<uint32_t> lod = simplifyIndices(whole, o.ratios[static_cast<size_t>(l)], o.maxError[static_cast<size_t>(l)]);
            if (lod.empty() || lod.size() >= whole.indices.size()) lod = l > 1 ? std::vector<uint32_t>(b.indices.begin() + b.levels[static_cast<size_t>(l - 1)].first,
                                                                                                       b.indices.begin() + b.levels[static_cast<size_t>(l - 1)].first + b.levels[static_cast<size_t>(l - 1)].count)
                                                                              : whole.indices;
            b.levels[static_cast<size_t>(l)] = { static_cast<uint32_t>(b.indices.size()), static_cast<uint32_t>(lod.size()) };
            b.indices.insert(b.indices.end(), lod.begin(), lod.end());
        }
    }

    // Turned to face +Z.
    const glm::vec3 fwd = modelForward(body);
    const float turn = -std::atan2(fwd.x, fwd.z);
    const glm::mat4 face = glm::rotate(glm::mat4(1.0f), turn, glm::vec3(0, 1, 0));
    const int pelvis = findCanonicalBone(rig, "pelvis");
    const int footL = findCanonicalBone(rig, "foot_l"), footR = findCanonicalBone(rig, "foot_r");

    // Each action's clip into skin matrices, its travel taken out.
    struct Frames {
        std::vector<std::vector<glm::mat4>> skin;
        float fps = 30.0f, duration = 0.0f, speed = 0.0f;
        bool givenSpeed = false; // from the options: metres already
        std::string name;
        // A held pose (lying down): where its head, middle and feet are, to lay it straight on the spot.
        bool held = false;
        glm::vec3 head{ 0.0f }, feet{ 0.0f };
    };
    std::array<Frames, kCrowdActions> baked;
    const int headBone = findCanonicalBone(rig, "head");
    for (int a = 0; a < kCrowdActions; ++a) {
        int held = 0;
        const int ci = findClip(rig, static_cast<CrowdAction>(a), o, held);
        if (ci < 0) continue;
        const ModelAnimation& clip = rig.animations[static_cast<size_t>(ci)];
        if (clip.frames.empty()) continue;
        Frames& f = baked[static_cast<size_t>(a)];
        f.name = clip.name;
        const int step = std::max(1, static_cast<int>(std::lround(clip.sampleRate / std::max(1.0f, o.fps))));
        f.fps = clip.sampleRate / static_cast<float>(step);
        std::vector<std::vector<glm::mat4>> world;
        if (held != 0) {
            // One frame, still.
            world.push_back(worldOf(rig, held > 0 ? clip.frames.back() : clip.frames.front()));
            f.held = true;
            f.name += held > 0 ? " (last frame)" : " (first frame)";
            const auto at = [&](int bone) { return bone >= 0 ? glm::vec3(face * world[0][static_cast<size_t>(bone)][3]) : glm::vec3(0.0f); };
            f.head = at(headBone >= 0 ? headBone : pelvis);
            f.feet = footL >= 0 && footR >= 0 ? (at(footL) + at(footR)) * 0.5f : at(pelvis);
        } else {
            for (size_t i = 0; i < clip.frames.size(); i += static_cast<size_t>(step)) world.push_back(worldOf(rig, clip.frames[i]));
        }
        const size_t n = world.size();
        f.duration = static_cast<float>(n) / f.fps;
        // Travel: the pelvis's drift from the first frame to the last.
        glm::vec3 drift(0.0f);
        if (pelvis >= 0 && n > 1) {
            drift = glm::vec3(world.back()[static_cast<size_t>(pelvis)][3]) - glm::vec3(world.front()[static_cast<size_t>(pelvis)][3]);
            drift.y = 0.0f;
        }
        const float span = static_cast<float>(n > 1 ? n - 1 : 1) / f.fps;
        f.speed = glm::length(drift) / span;
        const bool moves = crowdActionMoves(static_cast<CrowdAction>(a));
        if (f.speed < 0.2f && moves && o.speeds[static_cast<size_t>(a)] > 0.0f) {
            // In place, and the caller knows its pace (an animal: no human feet to measure).
            f.speed = o.speeds[static_cast<size_t>(a)];
            f.givenSpeed = true;
            drift = glm::vec3(0.0f);
        } else if (f.speed < 0.2f && footL >= 0 && footR >= 0 && n > 2 && moves) {
            // In place already: the planted (lower) foot slides back at the walking speed. (The median of the
            // nearly-still frames reads a jog's push-offs as twice its pace; this mean matches the clips by eye.)
            float sum = 0.0f;
            for (size_t i = 1; i < n; ++i) {
                const glm::vec3 l0 = world[i - 1][static_cast<size_t>(footL)][3], l1 = world[i][static_cast<size_t>(footL)][3];
                const glm::vec3 r0 = world[i - 1][static_cast<size_t>(footR)][3], r1 = world[i][static_cast<size_t>(footR)][3];
                const glm::vec3 d = (l1.y < r1.y) ? l1 - l0 : r1 - r0;
                sum += glm::length(glm::vec2(d.x, d.z)) * f.fps;
            }
            f.speed = sum / static_cast<float>(n - 1);
            drift = glm::vec3(0.0f);
        }
        f.skin.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const float t = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) : 0.0f;
            const glm::mat4 back = glm::translate(glm::mat4(1.0f), -drift * t);
            f.skin[i].resize(rig.bones.size());
            for (size_t bi = 0; bi < rig.bones.size(); ++bi) f.skin[i][bi] = face * back * world[i][bi] * rig.bones[bi].inverseBind;
        }
    }
    if (baked[0].skin.empty()) {
        // No idle: the rest pose.
        Frames& f = baked[0];
        std::vector<glm::mat4> locals(rig.bones.size());
        for (size_t bi = 0; bi < rig.bones.size(); ++bi) locals[bi] = rig.bones[bi].localRest;
        const std::vector<glm::mat4> world = worldOf(rig, locals);
        f.skin.assign(1, std::vector<glm::mat4>(rig.bones.size()));
        for (size_t bi = 0; bi < rig.bones.size(); ++bi) f.skin[0][bi] = face * world[bi] * rig.bones[bi].inverseBind;
        f.duration = 1.0f;
        f.name = "rest pose";
    }

    // Feet on y = 0 (the idle's first frame).
    auto skinPoint = [&](const std::vector<glm::mat4>& skin, const CrowdVertex& v) {
        glm::vec3 p(0.0f);
        for (int k = 0; k < 4; ++k)
            if (v.weights[k]) p += (static_cast<float>(v.weights[k]) / 255.0f) * glm::vec3(skin[v.joints[k]] * glm::vec4(v.position, 1.0f));
        return p;
    };
    float lowY = 1e30f, highY = -1e30f;
    for (const CrowdVertex& v : b.vertices) {
        const glm::vec3 p = skinPoint(baked[0].skin[0], v);
        lowY = std::min(lowY, p.y);
        highY = std::max(highY, p.y);
    }
    // Held poses (lying in bed): head to -Z, the middle between head and feet on the spot, the lowest point
    // on the idle's ground (the spot's height is the bed's top).
    for (Frames& f : baked) {
        if (!f.held || f.skin.empty()) continue;
        const glm::vec3 along = f.head - f.feet;
        const float turnBy = glm::length(glm::vec2(along.x, along.z)) > 1e-3f ? kPi - std::atan2(along.x, along.z) : 0.0f;
        const glm::mat4 r = glm::rotate(glm::mat4(1.0f), turnBy, glm::vec3(0, 1, 0));
        const glm::vec3 mid = glm::vec3(r * glm::vec4((f.head + f.feet) * 0.5f, 1.0f));
        float low = 1e30f;
        for (const CrowdVertex& v : b.vertices) low = std::min(low, skinPoint(f.skin[0], v).y);
        const glm::mat4 lay = glm::translate(glm::mat4(1.0f), glm::vec3(-mid.x, lowY - low, -mid.z)) * r;
        for (glm::mat4& m : f.skin[0]) m = lay * m;
    }
    const float tall = std::max(1e-4f, highY - lowY);
    const float scale = o.height > 0.0f ? o.height / tall : 1.0f;
    b.height = std::max(0.1f, tall * scale);
    const glm::mat4 ground = glm::scale(glm::mat4(1.0f), glm::vec3(scale)) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -lowY, 0.0f));

    // Into the palette: three rows per bone per frame.
    uint32_t frame = 0;
    for (int a = 0; a < kCrowdActions; ++a) {
        const Frames& f = baked[static_cast<size_t>(a)];
        CrowdClipBake& c = b.clips[static_cast<size_t>(a)];
        if (f.skin.empty()) continue;
        c.name = f.name;
        c.firstFrame = frame;
        c.frames = static_cast<uint32_t>(f.skin.size());
        c.fps = f.fps;
        c.duration = f.duration;
        c.speed = crowdActionMoves(static_cast<CrowdAction>(a)) ? (f.givenSpeed ? f.speed : f.speed * scale) : 0.0f;
        c.loop = true;
        for (const auto& bones : f.skin)
            for (const glm::mat4& m0 : bones) {
                const glm::mat4 m = ground * m0;
                for (int r = 0; r < 3; ++r) b.palette.push_back(glm::vec4(m[0][r], m[1][r], m[2][r], m[3][r]));
            }
        frame += c.frames;
    }

    // A sphere holding every pose of every clip (culling).
    float radius = 0.0f;
    const glm::vec3 mid(0.0f, b.height * 0.5f, 0.0f);
    for (int a = 0; a < kCrowdActions; ++a) {
        const CrowdClipBake& c = b.clips[static_cast<size_t>(a)];
        for (uint32_t fr = 0; fr < c.frames; fr += 3) {
            const glm::vec4* rows = &b.palette[(static_cast<size_t>(c.firstFrame + fr) * b.bones) * 3];
            for (size_t i = 0; i < b.vertices.size(); i += 2) radius = std::max(radius, glm::length(crowdSkinPosition(b, rows, b.vertices[i]) - mid));
        }
    }
    b.radius = std::max(0.3f, radius * 1.05f);

    // The card's poses: standing, the walk spread over its loop, sitting.
    std::vector<const glm::vec4*> poses;
    poses.push_back(crowdPaletteFrame(b, CrowdAction::Idle, 0.0f));
    const CrowdClipBake& walk = b.clips[static_cast<size_t>(CrowdAction::Walk)];
    const int walkPoses = walk.frames ? std::clamp(o.cardWalkPoses, 1, 16) : 0;
    for (int k = 0; k < walkPoses; ++k) poses.push_back(crowdPaletteFrame(b, CrowdAction::Walk, walk.duration * static_cast<float>(k) / static_cast<float>(walkPoses)));
    const bool sit = b.clips[static_cast<size_t>(CrowdAction::Sit)].frames > 0;
    if (sit) poses.push_back(crowdPaletteFrame(b, CrowdAction::Sit, 0.0f));
    for (int a = 0; a < kCrowdActions; ++a) {
        CrowdClipBake& c = b.clips[static_cast<size_t>(a)];
        const CrowdAction act = static_cast<CrowdAction>(a);
        if ((act == CrowdAction::Walk || act == CrowdAction::Run || act == CrowdAction::Trot) && walkPoses) {
            c.cardPose = 1;
            c.cardPoses = static_cast<uint32_t>(walkPoses);
        } else if ((act == CrowdAction::Sit || act == CrowdAction::SitTalk) && sit) {
            c.cardPose = static_cast<uint32_t>(1 + walkPoses);
            c.cardPoses = 1;
        }
    }
    if (o.cards) bakeCards(b, poses, o);
    return b;
}

// ---------------------------------------------------------------- the town

uint32_t CrowdWalkMap::addNode(const glm::vec3& pos, float width) {
    nodes.push_back({ pos, width });
    return static_cast<uint32_t>(nodes.size() - 1);
}

void CrowdWalkMap::link(uint32_t a, uint32_t b, int crossing) {
    if (a == b || a >= nodes.size() || b >= nodes.size()) return;
    links.push_back({ a, b, crossing });
}

CrowdTown::BodyClips CrowdTown::clipsOf(const CrowdBodyBake& bake) {
    BodyClips out{};
    for (int a = 0; a < kCrowdActions; ++a) {
        const CrowdClipBake& c = bake.clips[static_cast<size_t>(a)].frames ? bake.clips[static_cast<size_t>(a)] : bake.clips[0];
        out[static_cast<size_t>(a)] = glm::vec2(c.duration, bake.clips[static_cast<size_t>(a)].speed);
    }
    return out;
}

namespace {
// The grid's cell size (CrowdTown::m_cell).
constexpr float kTownCell = 2.0f;
// A spot is walked to in a straight line from a pavement node this near (no further: the line could cross a road or a wall).
constexpr float kSpotReach = 8.0f;

// For every goal, a shortest-path tree over the links: next[goal * N + n] is the node after n.
void routeMap(const CrowdWalkMap& map, const std::vector<std::vector<uint32_t>>& adjacent, std::vector<uint16_t>& next) {
    const size_t N = map.nodes.size();
    next.assign(N * N, 0xFFFFu);
    std::vector<float> dist(N);
    using Item = std::pair<float, uint32_t>;
    for (uint32_t g = 0; g < N; ++g) {
        std::fill(dist.begin(), dist.end(), std::numeric_limits<float>::infinity());
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        dist[g] = 0.0f;
        next[g * N + g] = static_cast<uint16_t>(g);
        open.push({ 0.0f, g });
        while (!open.empty()) {
            const auto [d, n] = open.top();
            open.pop();
            if (d > dist[n]) continue;
            for (uint32_t li : adjacent[n]) {
                const CrowdWalkMap::Link& l = map.links[li];
                const uint32_t o = l.a == n ? l.b : l.a;
                // Crossings cost a little more: people keep to the pavement when it's as short.
                const float len = glm::length(map.nodes[o].pos - map.nodes[n].pos) * (l.crossing >= 0 ? 1.15f : 1.0f);
                if (d + len < dist[o]) {
                    dist[o] = d + len;
                    next[g * N + o] = static_cast<uint16_t>(n); // from o, step to n
                    open.push({ dist[o], o });
                }
            }
        }
    }
}

// Each spot's nearest node, and per node the spots within reach (one pass, squared lengths).
void spotTables(const CrowdWalkMap& map, const std::vector<CrowdSpot>& spots, std::vector<uint32_t>& spotNode,
                std::vector<std::vector<uint32_t>>& spotsNear) {
    spotNode.assign(spots.size(), 0);
    spotsNear.assign(map.nodes.size(), {});
    constexpr float reach2 = kSpotReach * kSpotReach;
    for (size_t s = 0; s < spots.size(); ++s) {
        float best = std::numeric_limits<float>::infinity();
        for (uint32_t n = 0; n < map.nodes.size(); ++n) {
            const glm::vec3 d = map.nodes[n].pos - spots[s].pos;
            const float d2 = glm::dot(d, d);
            if (d2 < best) {
                best = d2;
                spotNode[s] = n;
            }
            if (d2 < reach2) spotsNear[n].push_back(static_cast<uint32_t>(s));
        }
    }
}
} // namespace

CrowdTown::Prepared CrowdTown::prepare(CrowdWalkMap map, std::vector<CrowdSpot> spots) {
    Prepared p;
    p.map = std::move(map);
    p.spots = std::move(spots);
    if (p.map.nodes.size() >= 0xFFFFu) p.map.nodes.resize(0xFFFEu);
    p.adjacent.assign(p.map.nodes.size(), {});
    for (uint32_t i = 0; i < p.map.links.size(); ++i) {
        const CrowdWalkMap::Link& l = p.map.links[i];
        if (l.a >= p.map.nodes.size() || l.b >= p.map.nodes.size()) continue;
        p.adjacent[l.a].push_back(i);
        p.adjacent[l.b].push_back(i);
    }
    routeMap(p.map, p.adjacent, p.next);
    // The grid covers the map and a margin.
    glm::vec2 lo(1e30f), hi(-1e30f);
    for (const CrowdWalkMap::Node& n : p.map.nodes) {
        lo = glm::min(lo, glm::vec2(n.pos.x, n.pos.z));
        hi = glm::max(hi, glm::vec2(n.pos.x, n.pos.z));
    }
    if (p.map.nodes.empty()) lo = hi = glm::vec2(0.0f);
    p.gridMin = lo - glm::vec2(20.0f);
    p.gridSize = glm::max(glm::ivec2(1), glm::ivec2(glm::ceil((hi - lo + glm::vec2(40.0f)) / kTownCell)));
    spotTables(p.map, p.spots, p.spotNode, p.spotsNear);
    return p;
}

void CrowdTown::use(Prepared p) {
    m_map = std::move(p.map);
    m_adjacent = std::move(p.adjacent);
    m_next = std::move(p.next);
    m_gridMin = p.gridMin;
    m_gridSize = p.gridSize;
    m_spots = std::move(p.spots);
    m_spotNode = std::move(p.spotNode);
    m_spotsNear = std::move(p.spotsNear);
    m_seats.assign(m_spots.size(), {});
    for (size_t s = 0; s < m_spots.size(); ++s) m_seats[s].assign(static_cast<size_t>(std::max(1, m_spots[s].capacity)), -1);
    for (Walker& w : m_walkers) {
        w.spot = w.seat = -1;
        if (w.state == ToSpot || w.state == AtSpot) w.state = Walking;
    }
}

void CrowdTown::setMap(CrowdWalkMap map) { use(prepare(std::move(map), std::move(m_spots))); }

void CrowdTown::setSpots(std::vector<CrowdSpot> spots) {
    m_spots = std::move(spots);
    m_seats.assign(m_spots.size(), {});
    for (size_t s = 0; s < m_spots.size(); ++s) m_seats[s].assign(static_cast<size_t>(std::max(1, m_spots[s].capacity)), -1);
    spotTables(m_map, m_spots, m_spotNode, m_spotsNear);
    for (Walker& w : m_walkers) {
        w.spot = w.seat = -1;
        if (w.state == ToSpot || w.state == AtSpot) w.state = Walking;
    }
}

uint32_t CrowdTown::nextHop(uint32_t from, uint32_t goal) const {
    const size_t N = m_map.nodes.size();
    if (from >= N || goal >= N) return from;
    const uint16_t n = m_next[static_cast<size_t>(goal) * N + from];
    return n == 0xFFFFu ? from : n;
}

bool CrowdTown::lightGreen(int group) const {
    const double period = std::max(2.0, static_cast<double>(m_settings.lightSeconds));
    const bool first = std::fmod(m_time, 2.0 * period) < period;
    return group == 0 ? first : !first;
}

float CrowdTown::clipDuration(const Walker& w, CrowdAction a) const {
    if (w.body < m_bodyClips.size()) return std::max(0.05f, m_bodyClips[w.body][static_cast<size_t>(a)].x);
    return 1.0f;
}

void CrowdTown::setAction(Walker& w, CrowdAction a) {
    if (w.action == a) return;
    w.fromAction = w.action;
    w.fromPhase = w.phase;
    w.action = a;
    w.blend = m_settings.fadeSeconds > 0.0f ? 0.0f : 1.0f;
    // Walks start at a random point of their loop, so neighbours aren't in step.
    w.phase = (a == CrowdAction::Walk || a == CrowdAction::Run) ? w.lane * 0.37f + 0.5f : 0.0f;
}

void CrowdTown::pickGoal(Walker& w, uint64_t& rng) {
    if (m_map.nodes.empty()) return;
    for (int tries = 0; tries < 8; ++tries) {
        const uint32_t g = static_cast<uint32_t>(splitmix(rng) % m_map.nodes.size());
        if (g != w.node && nextHop(w.node, g) != w.node) {
            w.goal = g;
            return;
        }
    }
    w.goal = w.node;
}

void CrowdTown::aimAtNode(Walker& w) const {
    // A lane across the walkway: the side of the line from `from` to `node`.
    const glm::vec3 a = m_map.nodes[w.from].pos, b = m_map.nodes[w.node].pos;
    glm::vec3 dir = b - a;
    dir.y = 0.0f;
    const float len = glm::length(dir);
    const glm::vec3 side = len > 1e-4f ? glm::vec3(dir.z, 0.0f, -dir.x) / len : glm::vec3(1, 0, 0);
    const float width = std::min(m_map.nodes[w.from].width, m_map.nodes[w.node].width);
    w.target = b + side * (w.lane * width * 0.42f);
}

void CrowdTown::populate(uint32_t count, const std::vector<uint32_t>& layersPerBody, uint64_t seed) {
    m_walkers.clear();
    m_seed = seed;
    for (auto& seats : m_seats) std::fill(seats.begin(), seats.end(), -1);
    if (m_map.links.empty() || layersPerBody.empty()) return;
    // Pavement links, picked by length so people spread evenly.
    std::vector<float> cumulative;
    std::vector<uint32_t> pavement;
    float total = 0.0f;
    for (uint32_t i = 0; i < m_map.links.size(); ++i) {
        const CrowdWalkMap::Link& l = m_map.links[i];
        if (l.crossing >= 0) continue;
        total += glm::length(m_map.nodes[l.a].pos - m_map.nodes[l.b].pos);
        cumulative.push_back(total);
        pavement.push_back(i);
    }
    if (pavement.empty()) return;
    uint64_t rng = seed ^ 0x51ed270b2a2e4b7dull;
    m_walkers.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        Walker& w = m_walkers[i];
        const float pick = unitOf(rng) * total;
        const size_t k = static_cast<size_t>(std::lower_bound(cumulative.begin(), cumulative.end(), pick) - cumulative.begin());
        const CrowdWalkMap::Link& l = m_map.links[pavement[std::min(k, pavement.size() - 1)]];
        const bool flip = (splitmix(rng) & 1u) != 0;
        w.from = flip ? l.b : l.a;
        w.node = flip ? l.a : l.b;
        w.lane = unitOf(rng) * 2.0f - 1.0f;
        aimAtNode(w);
        const glm::vec3 start = m_map.nodes[w.from].pos;
        w.pos = w.prevPos = glm::mix(start, w.target, unitOf(rng));
        w.body = static_cast<uint32_t>(splitmix(rng) % layersPerBody.size());
        w.layer = static_cast<uint32_t>(splitmix(rng) % std::max(1u, layersPerBody[w.body]));
        w.runner = unitOf(rng) < m_settings.runnerShare;
        w.speed = m_settings.walkSpeed * (1.0f + (unitOf(rng) * 2.0f - 1.0f) * m_settings.speedSpread) * (w.runner ? 2.1f : 1.0f);
        const glm::vec3 d = w.target - w.pos;
        w.yaw = w.prevYaw = std::atan2(d.x, d.z);
        w.state = Walking;
        w.action = w.fromAction = w.runner ? CrowdAction::Run : CrowdAction::Walk;
        w.phase = unitOf(rng) * 4.0f;
        w.blend = 1.0f;
        pickGoal(w, rng);
    }
    m_steer.assign(count, glm::vec2(0.0f));
    m_chat.assign(count, -1);
}

void CrowdTown::buildGrid() {
    const size_t cells = static_cast<size_t>(m_gridSize.x) * static_cast<size_t>(m_gridSize.y);
    m_cellStart.assign(cells + 1, 0);
    size_t shown = 0;
    for (const Walker& w : m_walkers) shown += w.hidden ? 0u : 1u;
    m_cellItems.resize(shown);
    auto cellOf = [&](const glm::vec3& p) {
        const glm::ivec2 c = glm::clamp(glm::ivec2(glm::floor((glm::vec2(p.x, p.z) - m_gridMin) / m_cell)), glm::ivec2(0), m_gridSize - 1);
        return static_cast<size_t>(c.y) * static_cast<size_t>(m_gridSize.x) + static_cast<size_t>(c.x);
    };
    for (const Walker& w : m_walkers)
        if (!w.hidden) ++m_cellStart[cellOf(w.pos) + 1];
    for (size_t c = 0; c < cells; ++c) m_cellStart[c + 1] += m_cellStart[c];
    std::vector<uint32_t> fill(m_cellStart.begin(), m_cellStart.end() - 1);
    for (uint32_t i = 0; i < m_walkers.size(); ++i)
        if (!m_walkers[i].hidden) m_cellItems[fill[cellOf(m_walkers[i].pos)]++] = i;
}

template <class F> void CrowdTown::forNeighbours(const glm::vec3& p, float radius, F&& f) const {
    const glm::ivec2 lo = glm::clamp(glm::ivec2(glm::floor((glm::vec2(p.x, p.z) - radius - m_gridMin) / m_cell)), glm::ivec2(0), m_gridSize - 1);
    const glm::ivec2 hi = glm::clamp(glm::ivec2(glm::floor((glm::vec2(p.x, p.z) + radius - m_gridMin) / m_cell)), glm::ivec2(0), m_gridSize - 1);
    for (int y = lo.y; y <= hi.y; ++y)
        for (int x = lo.x; x <= hi.x; ++x) {
            const size_t c = static_cast<size_t>(y) * static_cast<size_t>(m_gridSize.x) + static_cast<size_t>(x);
            for (uint32_t k = m_cellStart[c]; k < m_cellStart[c + 1]; ++k) f(m_cellItems[k]);
        }
}

void CrowdTown::step(float dt, TaskPool* pool) {
    if (dt <= 0.0f || m_walkers.empty() || m_map.nodes.empty()) return;
    m_time += static_cast<double>(dt);
    ++m_ticks;
    buildGrid();
    const size_t n = m_walkers.size();
    m_steer.resize(n);
    m_chat.resize(n);
    const CrowdTownSettings s = m_settings;

    // Phase 1, in parallel: where each walker wants to go, from last tick's state only.
    TaskPool::forRanges(pool, n, 256, [&](size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            const Walker& w = m_walkers[i];
            m_chat[i] = -1;
            if (w.hidden) {
                m_steer[i] = glm::vec2(0.0f);
                continue;
            }
            const bool moving = w.state == Walking || w.state == ToSpot;
            glm::vec2 want(0.0f);
            if (moving) {
                glm::vec2 to(w.target.x - w.pos.x, w.target.z - w.pos.z);
                const float len = glm::length(to);
                const float speed = w.state == ToSpot ? std::min(w.speed, 1.2f) : w.speed;
                if (len > 1e-3f) want = to / len * std::min(speed, len * 2.0f);
            }
            // Keep apart: pushed away from everyone too close, more the closer they are; walkers
            // also give way to those ahead (looking a second ahead along their way).
            glm::vec2 push(0.0f);
            const float space = s.personalSpace;
            const glm::vec3 ahead = w.pos + glm::vec3(want.x, 0.0f, want.y) * 0.6f;
            if (s.avoidance > 0.0f && (moving || w.state == Waiting))
                forNeighbours(w.pos, space * 2.5f, [&](uint32_t j) {
                    if (j == i) return;
                    const Walker& o = m_walkers[j];
                    glm::vec2 d(w.pos.x - o.pos.x, w.pos.z - o.pos.z);
                    float dist = glm::length(d);
                    if (dist < 1e-4f) {
                        d = glm::vec2(std::sin(static_cast<float>(i)), std::cos(static_cast<float>(i)));
                        dist = 1e-4f;
                    }
                    if (dist < space * 2.0f) push += d / dist * (1.0f - dist / (space * 2.0f)) * (o.state == AtSpot || o.state == Chatting ? 1.6f : 1.0f);
                    // Inside their personal space: a much firmer push (shoulders, not ghosts).
                    if (dist < space) push += d / dist * 2.5f * (1.0f - dist / space);
                    // Ahead in a second's time: step aside a little (to the right, so two walkers pass).
                    if (moving) {
                        const glm::vec2 a(ahead.x - o.pos.x, ahead.z - o.pos.z);
                        const float da = glm::length(a);
                        if (da < space * 1.6f && glm::length(want) > 0.1f) {
                            const glm::vec2 dir = glm::normalize(want);
                            push += glm::vec2(dir.y, -dir.x) * 0.35f * (1.0f - da / (space * 1.6f));
                        }
                    }
                    // Two walkers meeting may stop to chat.
                    // (Not those on their way somewhere: khy::LifeSim's commuters keep going.)
                    if (moving && w.state == Walking && o.state == Walking && !w.runner && !o.runner && !w.directed && !o.directed && dist < 1.4f &&
                        j > i && m_chat[i] < 0) {
                        uint64_t h = m_seed ^ (static_cast<uint64_t>(i) << 32) ^ j ^ (m_ticks * 0x9e3779b97f4a7c15ull);
                        if (unitOf(h) < s.chatChance * dt) m_chat[i] = static_cast<int32_t>(j);
                    }
                });
            m_steer[i] = want + push * (s.avoidance * 1.6f);
        }
    });

    // Phase 2, in order: decisions that touch others (seats, partners), then moving.
    for (size_t i = 0; i < n; ++i) {
        Walker& w = m_walkers[i];
        uint64_t rng = m_seed ^ (static_cast<uint64_t>(i) * 0xd1b54a32d192ed03ull) ^ (m_ticks * 0x9e3779b97f4a7c15ull);
        w.prevPos = w.pos;
        w.prevYaw = w.yaw;
        if (w.hidden) continue;
        if (m_chat[i] >= 0) {
            Walker& o = m_walkers[static_cast<size_t>(m_chat[i])];
            if (w.state == Walking && o.state == Walking && w.partner < 0 && o.partner < 0) {
                const float stay = 5.0f + unitOf(rng) * 9.0f;
                for (Walker* p : { &w, &o }) {
                    p->state = Chatting;
                    p->timer = stay;
                }
                w.partner = static_cast<int>(m_chat[i]);
                o.partner = static_cast<int>(i);
            }
        }
        glm::vec2 v = m_steer[i];
        switch (w.state) {
        case Walking: {
            const glm::vec2 to(w.target.x - w.pos.x, w.target.z - w.pos.z);
            if (glm::length(to) < 1.2f) {
                // At a node: the end of the walk, or the next link.
                const uint32_t at = w.node;
                if (at == w.goal && w.directed) {
                    // Sent here: stand and wait for what's next.
                    w.state = Arrived;
                    w.from = at;
                    break;
                }
                if (at == w.goal) {
                    bool stopped = false;
                    if (!m_spotsNear[at].empty() && unitOf(rng) < s.stopChance && !w.runner) {
                        const uint32_t sIdx = m_spotsNear[at][static_cast<size_t>(splitmix(rng) % m_spotsNear[at].size())];
                        const CrowdSpot& want = m_spots[sIdx];
                        auto& seats = m_seats[sIdx];
                        // Staff places are for those sent there; an audience needs its act.
                        const bool open = !want.staffOnly && (want.needs < 0 || spotTaken(want.needs));
                        for (size_t k = 0; open && k < seats.size(); ++k) {
                            const size_t seat = (k + static_cast<size_t>(splitmix(rng) % seats.size())) % seats.size();
                            if (seats[seat] >= 0) continue;
                            seats[seat] = static_cast<int32_t>(i);
                            w.spot = static_cast<int>(sIdx);
                            w.seat = static_cast<int>(seat);
                            const CrowdSpot& sp = m_spots[sIdx];
                            w.target = seatPoint(sp, static_cast<int>(seat), static_cast<int>(seats.size()));
                            w.state = ToSpot;
                            stopped = true;
                            break;
                        }
                    }
                    if (!stopped) pickGoal(w, rng);
                }
                if (w.state == Walking) {
                    const uint32_t next = nextHop(at, w.goal);
                    if (next == at) {
                        pickGoal(w, rng);
                    } else {
                        // A crossing on red: wait at the kerb.
                        int crossing = -1;
                        for (uint32_t li : m_adjacent[at]) {
                            const CrowdWalkMap::Link& l = m_map.links[li];
                            if ((l.a == at && l.b == next) || (l.b == at && l.a == next)) crossing = l.crossing;
                        }
                        if (crossing >= 0 && !lightGreen(crossing)) {
                            w.state = Waiting;
                            w.from = at;
                            w.node = next;
                        } else {
                            w.from = at;
                            w.node = next;
                            aimAtNode(w);
                        }
                    }
                }
            }
            break;
        }
        case Waiting: {
            int crossing = -1;
            for (uint32_t li : m_adjacent[w.from]) {
                const CrowdWalkMap::Link& l = m_map.links[li];
                if ((l.a == w.from && l.b == w.node) || (l.b == w.from && l.a == w.node)) crossing = l.crossing;
            }
            // Stand still, only nudged by the others; go on green.
            v *= 0.15f;
            if (crossing < 0 || lightGreen(crossing)) {
                w.state = Walking;
                aimAtNode(w);
            }
            break;
        }
        case ToSpot: {
            const glm::vec2 to(w.target.x - w.pos.x, w.target.z - w.pos.z);
            if (glm::length(to) < 0.35f) {
                const CrowdSpot& sp = m_spots[static_cast<size_t>(w.spot)];
                w.state = AtSpot;
                w.timer = sp.minStay + unitOf(rng) * std::max(0.0f, sp.maxStay - sp.minStay);
                w.pos = glm::vec3(w.target.x, w.pos.y, w.target.z);
                v = glm::vec2(0.0f);
            }
            break;
        }
        case AtSpot: {
            v = glm::vec2(0.0f);
            if (!w.directed) w.timer -= dt; // a claimed place is kept until released
            if (w.timer <= 0.0f) {
                if (w.spot >= 0 && w.seat >= 0) m_seats[static_cast<size_t>(w.spot)][static_cast<size_t>(w.seat)] = -1;
                const uint32_t back = w.spot >= 0 ? m_spotNode[static_cast<size_t>(w.spot)] : w.node;
                w.spot = w.seat = -1;
                w.state = Walking;
                w.from = back;
                w.node = back;
                w.target = m_map.nodes[back].pos;
                pickGoal(w, rng);
            }
            break;
        }
        case Chatting: {
            v = glm::vec2(0.0f);
            w.timer -= dt;
            if (w.timer <= 0.0f || w.partner < 0) {
                w.state = Walking;
                w.partner = -1;
            }
            break;
        }
        case Arrived: v = glm::vec2(0.0f); break;
        default: break;
        }

        // Move: velocity eases towards the wish, never faster than a sprint.
        const bool still = w.state == AtSpot || w.state == Chatting || w.state == Arrived;
        const float ease = std::min(1.0f, dt * 6.0f);
        w.vel = still ? glm::vec2(0.0f) : glm::mix(w.vel, v, ease);
        const float sp = glm::length(w.vel);
        if (sp > w.speed * 1.5f) w.vel *= w.speed * 1.5f / sp;
        w.pos += glm::vec3(w.vel.x, 0.0f, w.vel.y) * dt;
        const bool indoors = w.state == AtSpot && w.spot >= 0 && m_spots[static_cast<size_t>(w.spot)].inside; // on the floor, not the ground
        if (m_ground && !indoors) {
            float y = 0.0f;
            if (m_ground(w.pos.x, w.pos.z, y)) w.pos.y = y;
        }

        // Face: where it walks, or what it does at a stop.
        float wantYaw = w.yaw;
        if (still) {
            if (w.state == Chatting && w.partner >= 0) {
                const glm::vec3 d = m_walkers[static_cast<size_t>(w.partner)].pos - w.pos;
                wantYaw = std::atan2(d.x, d.z);
            } else if (w.spot >= 0) {
                const CrowdSpot& spt = m_spots[static_cast<size_t>(w.spot)];
                if (spt.faceCentre) {
                    const glm::vec3 d = spt.pos - w.pos;
                    if (glm::length(d) > 0.05f) wantYaw = std::atan2(d.x, d.z);
                } else if (glm::length(spt.lookAt) > 0.0f) {
                    const glm::vec3 d = spt.lookAt - w.pos;
                    wantYaw = std::atan2(d.x, d.z);
                } else {
                    wantYaw = spt.yaw;
                }
            }
        } else if (sp > 0.15f) {
            wantYaw = std::atan2(w.vel.x, w.vel.y);
        }
        const float turn = wrapAngle(wantYaw - w.yaw);
        const float maxTurn = 5.0f * dt;
        w.yaw = wrapAngle(w.yaw + std::clamp(turn, -maxTurn, maxTurn));

        // The clip: what it does, played at the speed it goes.
        CrowdAction act = CrowdAction::Idle;
        if (w.state == AtSpot && w.spot >= 0) act = m_spots[static_cast<size_t>(w.spot)].action;
        else if (w.state == Chatting) act = CrowdAction::Talk;
        else if (sp > 0.2f) act = w.runner && sp > w.speed * 0.6f ? CrowdAction::Run : CrowdAction::Walk;
        setAction(w, act);
        float rate = 1.0f;
        if (w.body < m_bodyClips.size() && (act == CrowdAction::Walk || act == CrowdAction::Run)) {
            const float clipSpeed = m_bodyClips[w.body][static_cast<size_t>(act)].y;
            if (clipSpeed > 0.1f) rate = std::clamp(sp / clipSpeed, 0.4f, 1.8f);
        }
        w.clipRate = rate;
        w.phase += dt * rate;
        const float dur = clipDuration(w, w.action);
        if (w.phase > dur * 64.0f) w.phase = std::fmod(w.phase, dur);
        w.fromPhase += dt;
        if (w.blend < 1.0f) w.blend = std::min(1.0f, w.blend + dt / std::max(0.01f, s.fadeSeconds));
    }
}

// ---------------------------------------------------------------- directed walkers (khy::LifeSim)

namespace {
// Lets go of a walker's place at a spot and its chat partner (it is leaving, or going in).
void leaveSpotAndChat(std::vector<CrowdTown::Walker>& walkers, std::vector<std::vector<int32_t>>& seats, CrowdTown::Walker& w) {
    if (w.spot >= 0 && w.seat >= 0 && static_cast<size_t>(w.spot) < seats.size()) {
        auto& s = seats[static_cast<size_t>(w.spot)];
        if (static_cast<size_t>(w.seat) < s.size()) s[static_cast<size_t>(w.seat)] = -1;
    }
    w.spot = w.seat = -1;
    if (w.partner >= 0 && static_cast<size_t>(w.partner) < walkers.size()) walkers[static_cast<size_t>(w.partner)].partner = -1;
    w.partner = -1;
}
} // namespace

void CrowdTown::hide(size_t i) {
    if (i >= m_walkers.size()) return;
    Walker& w = m_walkers[i];
    leaveSpotAndChat(m_walkers, m_seats, w);
    w.hidden = true;
    w.directed = true;
    w.state = Arrived;
    w.vel = glm::vec2(0.0f);
    w.prevPos = w.pos;
    w.prevYaw = w.yaw;
}

void CrowdTown::show(size_t i, uint32_t node) {
    if (i >= m_walkers.size() || node >= m_map.nodes.size()) return;
    Walker& w = m_walkers[i];
    leaveSpotAndChat(m_walkers, m_seats, w);
    // Out of the door onto its own lane of the walkway, so people leaving together don't stand in one point.
    const float ang = (w.lane + 1.0f) * 3.14159265f;
    const float r = m_map.nodes[node].width * 0.3f;
    w.pos = w.prevPos = m_map.nodes[node].pos + glm::vec3(std::sin(ang) * r, 0.0f, std::cos(ang) * r);
    w.hidden = false;
    w.directed = true;
    w.state = Arrived;
    w.from = w.node = w.goal = node;
    w.target = w.pos;
    w.vel = glm::vec2(0.0f);
    w.waiting = false;
    w.blend = 1.0f;
    w.action = w.fromAction = CrowdAction::Idle;
}

void CrowdTown::sendTo(size_t i, uint32_t node) {
    if (i >= m_walkers.size() || node >= m_map.nodes.size()) return;
    Walker& w = m_walkers[i];
    if (w.hidden) show(i, nearestNode(w.pos));
    leaveSpotAndChat(m_walkers, m_seats, w);
    w.directed = true;
    w.goal = node;
    if (w.state == Waiting) return; // crosses on green, then on to the new goal
    w.state = Walking;
    // From where it stands: on to the node it was heading for, unless that is behind it on the new way.
    if (w.node != node && nextHop(w.node, node) == w.from) w.node = w.from;
    aimAtNode(w);
}

glm::vec3 CrowdTown::seatPoint(const CrowdSpot& sp, int seat, int seats) {
    if (sp.row > 0.0f) {
        // Side by side across the way they face (yaw turns +z to (sin, cos), so its side is (cos, -sin)).
        const float along = (static_cast<float>(seat) - 0.5f * static_cast<float>(std::max(1, seats) - 1)) * sp.row;
        return sp.pos + glm::vec3(std::cos(sp.yaw) * along, 0.0f, -std::sin(sp.yaw) * along);
    }
    // Places spread round the spot (a circle, a crowd) or the point itself (a seat).
    const float ang = static_cast<float>(seat) * 2.39996f;
    const float r = sp.spread * std::sqrt((static_cast<float>(seat) + 0.5f) / static_cast<float>(std::max(1, seats)));
    return sp.pos + glm::vec3(std::sin(ang) * r, 0.0f, std::cos(ang) * r);
}

bool CrowdTown::claimSpot(size_t i, int spot) {
    if (i >= m_walkers.size() || spot < 0 || static_cast<size_t>(spot) >= m_spots.size()) return false;
    Walker& w = m_walkers[i];
    if (w.spot == spot && w.directed) return true;
    auto& seats = m_seats[static_cast<size_t>(spot)];
    size_t seat = seats.size();
    for (size_t k = 0; k < seats.size(); ++k)
        if (seats[k] < 0) {
            seat = k;
            break;
        }
    if (seat == seats.size()) return false;
    if (w.hidden) show(i, m_spotNode[static_cast<size_t>(spot)]);
    leaveSpotAndChat(m_walkers, m_seats, w);
    seats[seat] = static_cast<int32_t>(i);
    w.spot = spot;
    w.seat = static_cast<int>(seat);
    w.directed = true;
    const CrowdSpot& sp = m_spots[static_cast<size_t>(spot)];
    w.target = seatPoint(sp, static_cast<int>(seat), static_cast<int>(seats.size()));
    w.state = ToSpot;
    w.timer = 0.0f;
    if (sp.inside) {
        // In through the door: there now, settled, facing the way the bed or the chair does.
        w.target.y = sp.pos.y;
        w.pos = w.prevPos = w.target;
        w.yaw = w.prevYaw = sp.yaw;
        w.vel = glm::vec2(0.0f);
        w.state = AtSpot;
        w.timer = std::max(1.0f, sp.maxStay); // kept while claimed (directed); a stay if ever let go
        w.action = w.fromAction = sp.action; // no blend from standing to lying in the doorway
        w.blend = 1.0f;
    }
    return true;
}

void CrowdTown::moveSpot(int spot, const glm::vec3& pos) {
    if (spot < 0 || static_cast<size_t>(spot) >= m_spots.size()) return;
    const glm::vec3 by = pos - m_spots[static_cast<size_t>(spot)].pos;
    m_spots[static_cast<size_t>(spot)].pos = pos;
    for (Walker& w : m_walkers)
        if (w.spot == spot) {
            w.target += by;
            if (w.state == AtSpot) {
                w.pos += by;
                w.prevPos += by;
            }
        }
}

void CrowdTown::release(size_t i) {
    if (i >= m_walkers.size()) return;
    Walker& w = m_walkers[i];
    w.directed = false;
    if (w.hidden) return;
    if (w.state == AtSpot) {
        w.timer = 0.0f; // leaves its place on the next step, as anyone whose stay is over
    } else if (w.state == ToSpot || w.state == Arrived) {
        leaveSpotAndChat(m_walkers, m_seats, w);
        w.state = Walking;
        uint64_t rng = m_seed ^ (static_cast<uint64_t>(i) * 0x9e3779b97f4a7c15ull) ^ m_ticks;
        pickGoal(w, rng);
        aimAtNode(w);
    }
}

bool CrowdTown::spotTaken(int spot) const {
    if (spot < 0 || static_cast<size_t>(spot) >= m_seats.size()) return false;
    for (int32_t s : m_seats[static_cast<size_t>(spot)])
        if (s >= 0) return true;
    return false;
}

float CrowdTown::routeLength(uint32_t from, uint32_t to, int* crossings) const {
    const size_t N = m_map.nodes.size();
    if (crossings) *crossings = 0;
    if (from >= N || to >= N) return 0.0f;
    float len = 0.0f;
    uint32_t at = from;
    for (size_t hops = 0; at != to && hops < N; ++hops) {
        const uint32_t next = nextHop(at, to);
        if (next == at) return 0.0f;
        len += glm::length(m_map.nodes[next].pos - m_map.nodes[at].pos);
        if (crossings)
            for (uint32_t li : m_adjacent[at]) {
                const CrowdWalkMap::Link& l = m_map.links[li];
                if (l.crossing >= 0 && ((l.a == at && l.b == next) || (l.b == at && l.a == next))) ++*crossings;
            }
        at = next;
    }
    return len;
}

uint32_t CrowdTown::nearestNode(const glm::vec3& pos) const {
    uint32_t best = 0;
    float bestD = std::numeric_limits<float>::infinity();
    for (uint32_t n = 0; n < m_map.nodes.size(); ++n) {
        const glm::vec3 d = m_map.nodes[n].pos - pos;
        const float d2 = d.x * d.x + d.z * d.z;
        if (d2 < bestD) {
            bestD = d2;
            best = n;
        }
    }
    return best;
}

void CrowdTown::write(std::vector<CrowdAgentGpu>& out, float alpha) const {
    out.resize(m_walkers.size());
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    for (size_t i = 0; i < m_walkers.size(); ++i) {
        const Walker& w = m_walkers[i];
        CrowdAgentGpu& g = out[i];
        const glm::vec3 p = glm::mix(w.prevPos, w.pos, a);
        const float yaw = w.prevYaw + wrapAngle(w.yaw - w.prevYaw) * a;
        g.posYaw = glm::vec4(p, yaw);
        g.look = crowdPackLook(w.body, w.layer, w.action, w.fromAction, w.blend);
        g.phase = w.phase;
        g.fromPhase = w.fromPhase;
        g.spare = w.hidden ? -1.0f : 0.0f; // engine/shaders/crowd_cull.comp draws nobody below 0
    }
}

uint64_t CrowdTown::stateHash() const {
    uint64_t h = 0x84222325cbf29ce4ull;
    for (const Walker& w : m_walkers) {
        const float f[5] = { w.pos.x, w.pos.z, w.yaw, w.phase, w.timer };
        h = hash64(f, sizeof(f), h);
        const uint32_t u[5] = { w.node, w.goal, static_cast<uint32_t>(w.state), static_cast<uint32_t>(w.action),
                                static_cast<uint32_t>(w.hidden) | static_cast<uint32_t>(w.directed) << 1 };
        h = hash64(u, sizeof(u), h);
    }
    return h;
}

} // namespace khy
