// Credit: see khy/GrassField.h.

#include "khy/GrassField.h"

#include "khy/Application.h"
#include "khy/Picking.h" // khy::Frustum
#include "khy/GlFrame.h"
#include "khy/Module.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

// Mirrors shaders/grass.vert's and grass.frag's GrassPush (128 bytes, every GPU's smallest push block).
struct GrassPush {
    glm::vec4 shape;     // time, height, width, bend
    glm::vec4 motion;    // tilt, wind amount, translucency, roughness
    glm::vec4 wind;      // direction x z (unit), speed m/s, keep-all distance
    glm::vec4 root;      // rgb, dry share
    glm::vec4 tip;       // rgb, radius
    glm::vec4 dry;       // rgb, unused
    glm::vec4 push[GrassField::kPushers]; // world centre, radius (0 = none)
};
static_assert(sizeof(GrassPush) == 128, "must match shaders/grass.vert");

constexpr int kSegments = 3;                    // a blade: 3 pairs of side vertices and its tip
constexpr int kBladeVerts = kSegments * 2 + 1;  // 7
constexpr int kBladeIndices = (kSegments - 1) * 6 + 3;
constexpr float kTwoPi = 6.2831853f;

uint32_t mix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}
float unit(uint32_t h) { return float(mix32(h) >> 8) / float(1u << 24); }
uint32_t cellHash(int x, int z, uint32_t seed) { return mix32(uint32_t(x) * 0x8da6b343u ^ uint32_t(z) * 0xd8163841u ^ seed * 0xcb1ab31fu); }

} // namespace

GrassField::GrassField(Application& app, const GrassSettings& settings, Ground ground) : m_app(&app), m_s(settings), m_ground(std::move(ground)) {
    makePipeline(app);
}

GrassField::~GrassField() {
    for (auto& [key, c] : m_chunks)
        if (c.mesh) m_app->retire(std::move(c.mesh));
}

void GrassField::makePipeline(Application& app) {
    PipelineConfig pc;
    pc.cullMode = rhi::CullMode::None; // a blade has two sides
    pc.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(GrassPush) };
    pc.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout() };
    m_pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/grass.vert.spv", tierShader(app.glTier(), "shaders/grass.frag.spv"), pc);
}

void GrassField::setSettings(const GrassSettings& s) {
    const bool rebuild = s.density != m_s.density || s.chunk != m_s.chunk || s.seed != m_s.seed || s.clumpSize != m_s.clumpSize ||
                         s.clumpPull != m_s.clumpPull || s.clumpHeight != m_s.clumpHeight || s.heightSpread != m_s.heightSpread ||
                         s.dry != m_s.dry;
    m_s = s;
    m_s.chunk = std::max(m_s.chunk, 2.0f);
    m_s.density = std::clamp(m_s.density, 0.0f, 400.0f);
    m_s.radius = std::clamp(m_s.radius, 2.0f, 200.0f);
    if (rebuild)
        for (auto& [key, c] : m_chunks) {
            if (c.mesh) m_app->retire(std::move(c.mesh));
            c.lod = -1;
        }
}

void GrassField::groundChanged(const glm::vec2& lo, const glm::vec2& hi) {
    for (auto& [key, c] : m_chunks)
        if (c.hi.x >= lo.x && c.lo.x <= hi.x && c.hi.z >= lo.y && c.lo.z <= hi.y) {
            if (c.mesh) m_app->retire(std::move(c.mesh));
            c.lod = -1;
        }
}

void GrassField::setPushers(const std::vector<glm::vec4>& centreRadius) {
    m_pushers.assign(centreRadius.begin(), centreRadius.begin() + std::ptrdiff_t(std::min<size_t>(centreRadius.size(), kPushers)));
}

size_t GrassField::blades() const {
    size_t n = 0;
    for (const auto& [key, c] : m_chunks) n += c.blades;
    return n;
}

float GrassField::keepAt(const GrassSettings& s, float distance) {
    if (distance <= s.fullDensityTo) return 1.0f;
    const float t = std::clamp((distance - s.fullDensityTo) / std::max(1.0f, s.radius - s.fullDensityTo), 0.0f, 1.0f);
    return std::exp2(-4.0f * t); // 1 .. 1/16
}

std::vector<GrassField::Blade> GrassField::bladesIn(int cx, int cz, int lod) const { return bladesIn(m_s, m_ground, cx, cz, lod); }

std::vector<GrassField::Blade> GrassField::bladesIn(const GrassSettings& gs, const Ground& ground, int cx, int cz, int lod) {
    std::vector<Blade> out;
    if (gs.density <= 0.0f) return out;
    // A jittered grid (blue-ish noise: no two blades on top of each other), every blade with its own hash; level `lod`
    // keeps those with hash < 1 / 2^lod, so a nearer level always holds every blade of a farther one (no popping).
    const float step = 1.0f / std::sqrt(gs.density);
    const int n = std::max(1, int(std::ceil(gs.chunk / step)));
    const float cell = gs.chunk / float(n);
    const float keep = std::exp2(-float(lod));
    const glm::vec2 corner(float(cx) * gs.chunk, float(cz) * gs.chunk);
    const float clump = std::max(0.2f, gs.clumpSize);
    out.reserve(size_t(float(n * n) * keep * 1.1f));
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const int gx = cx * n + i, gz = cz * n + j;
            const uint32_t h = cellHash(gx, gz, gs.seed);
            const float hash = unit(h ^ 0x51ed27u);
            if (hash >= keep) continue;
            const float x = corner.x + (float(i) + unit(h)) * cell;
            const float z = corner.y + (float(j) + unit(h ^ 0xa5a5u)) * cell;
            const GrassGround g = ground ? ground(x, z) : GrassGround{};
            if (g.cover <= 0.0f || unit(h ^ 0x3c6ef3u) >= g.cover) continue;
            // The nearest clump seed (one per clump cell, jittered): Voronoi cells.
            const int kx = int(std::floor(x / clump)), kz = int(std::floor(z / clump));
            float best = 1e9f;
            glm::vec2 seedAt(x, z);
            uint32_t seedHash = 0;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx) {
                    const uint32_t sh = cellHash(kx + dx, kz + dz, gs.seed ^ 0x9e3779b9u);
                    const glm::vec2 s((float(kx + dx) + unit(sh)) * clump, (float(kz + dz) + unit(sh ^ 0x77u)) * clump);
                    const float d2 = (s.x - x) * (s.x - x) + (s.y - z) * (s.y - z);
                    if (d2 < best) {
                        best = d2;
                        seedAt = s;
                        seedHash = sh;
                    }
                }
            Blade b;
            b.root = glm::vec3(x, g.height, z);
            b.hash = hash;
            b.clump = unit(seedHash ^ 0x1234567u);
            // Facing: its own, pulled toward (or, for half the clumps, away from) the clump's middle.
            const float own = unit(h ^ 0x7f4a7c15u) * kTwoPi;
            const glm::vec2 toSeed = seedAt - glm::vec2(x, z);
            float facing = own;
            if (glm::dot(toSeed, toSeed) > 1e-6f) {
                float toward = std::atan2(toSeed.y, toSeed.x);
                if (b.clump < 0.5f) toward += kTwoPi * 0.5f;
                float d = std::remainder(toward - own, kTwoPi);
                facing = own + d * std::clamp(gs.clumpPull, 0.0f, 1.0f);
            }
            b.facing = facing;
            const float own01 = unit(h ^ 0xdeadbeefu) * 2.0f - 1.0f;
            const float clump01 = b.clump * 2.0f - 1.0f;
            // Taller in the middle of a clump (it reads as a tuft), shorter where little grass grows.
            const float middle = 1.0f - std::clamp(std::sqrt(best) / clump, 0.0f, 1.0f) * 0.35f;
            b.scale = std::max(0.15f, (1.0f + own01 * gs.heightSpread + clump01 * gs.clumpHeight) * middle * (0.45f + 0.55f * g.cover));
            out.push_back(b);
            (void)g.normal;
        }
    return out;
}

int GrassField::lodFor(int cx, int cz, const glm::vec3& camera) const {
    // From the chunk's nearest point: the level whose share covers every blade the shader keeps in it.
    const glm::vec2 lo(float(cx) * m_s.chunk, float(cz) * m_s.chunk), hi = lo + glm::vec2(m_s.chunk);
    const glm::vec2 near(std::clamp(camera.x, lo.x, hi.x), std::clamp(camera.z, lo.y, hi.y));
    const float d = glm::length(near - glm::vec2(camera.x, camera.z));
    if (d > m_s.radius) return -2;
    const float keep = keepAt(m_s, d);
    return std::clamp(int(std::floor(-std::log2(std::max(keep, 1e-4f)))), 0, 4);
}

void GrassField::build(Chunk& c, int cx, int cz, int lod) {
    const std::vector<Blade> blades = bladesIn(cx, cz, lod);
    if (c.mesh) m_app->retire(std::move(c.mesh));
    c.lod = lod;
    c.blades = blades.size();
    c.lo = glm::vec3(float(cx) * m_s.chunk, 1e9f, float(cz) * m_s.chunk);
    c.hi = glm::vec3(float(cx + 1) * m_s.chunk, -1e9f, float(cz + 1) * m_s.chunk);
    if (blades.empty()) return;
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    v.reserve(blades.size() * kBladeVerts);
    idx.reserve(blades.size() * kBladeIndices);
    for (const Blade& b : blades) {
        const GrassGround g = m_ground ? m_ground(b.root.x, b.root.z) : GrassGround{};
        glm::vec3 up = glm::length(g.normal) > 1e-4f ? glm::normalize(g.normal) : glm::vec3(0, 1, 0);
        // Grass grows up, not out of the slope: halfway between the ground's normal and straight up.
        up = glm::normalize(up + glm::vec3(0, 1, 0));
        const uint32_t base = uint32_t(v.size());
        for (int k = 0; k < kBladeVerts; ++k) {
            Vertex vert{};
            vert.position = b.root;
            vert.color = glm::vec3(b.facing / kTwoPi - std::floor(b.facing / kTwoPi), b.hash, b.clump);
            vert.normal = up * b.scale; // the length carries the blade's height scale (grass.vert)
            const int seg = k / 2;
            vert.uv = k == kBladeVerts - 1 ? glm::vec2(1.0f, 0.0f) : glm::vec2(float(seg) / float(kSegments), (k % 2) ? 1.0f : -1.0f);
            v.push_back(vert);
        }
        for (int s = 0; s < kSegments - 1; ++s) {
            const uint32_t a = base + uint32_t(s * 2), bb = a + 1, cc = a + 2, d = a + 3;
            idx.insert(idx.end(), { a, bb, cc, bb, d, cc });
        }
        const uint32_t a = base + uint32_t((kSegments - 1) * 2);
        idx.insert(idx.end(), { a, a + 1, base + uint32_t(kBladeVerts - 1) });
        const float top = m_s.height * b.scale * 1.6f;
        c.lo.y = std::min(c.lo.y, b.root.y);
        c.hi.y = std::max(c.hi.y, b.root.y + top);
    }
    // Wind and tilt move tips sideways: grow the box by the tallest blade.
    const float reach = m_s.height * (1.0f + m_s.heightSpread + m_s.clumpHeight) * 1.2f;
    c.lo -= glm::vec3(reach, 0.0f, reach);
    c.hi += glm::vec3(reach, 0.0f, reach);
    c.mesh = std::make_unique<Mesh>(m_app->gpu(), v, idx);
}

void GrassField::update(const glm::vec3& camera, float dt, int perFrame) {
    m_time += dt;
    const float ch = m_s.chunk;
    const int r = int(std::ceil(m_s.radius / ch)) + 1;
    const int ccx = int(std::floor(camera.x / ch)), ccz = int(std::floor(camera.z / ch));
    // Far ones go.
    for (auto it = m_chunks.begin(); it != m_chunks.end();) {
        if (lodFor(it->first.first, it->first.second, camera) == -2) {
            if (it->second.mesh) m_app->retire(std::move(it->second.mesh));
            it = m_chunks.erase(it);
        } else {
            ++it;
        }
    }
    // Nearest first: the ones that need building or a level with more blades (fewer blades can wait: the
    // shader keeps only what it needs, so a chunk with too many just costs a little).
    std::vector<std::pair<float, std::pair<int, int>>> want;
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            const int cx = ccx + dx, cz = ccz + dz;
            const int lod = lodFor(cx, cz, camera);
            if (lod == -2) continue;
            auto it = m_chunks.find({ cx, cz });
            const bool need = it == m_chunks.end() || it->second.lod < 0 || it->second.lod > lod || it->second.lod + 1 < lod;
            if (!need) continue;
            const float d = glm::length(glm::vec2((float(cx) + 0.5f) * ch - camera.x, (float(cz) + 0.5f) * ch - camera.z));
            want.push_back({ d, { cx, cz } });
        }
    std::sort(want.begin(), want.end());
    for (size_t i = 0; i < want.size() && int(i) < perFrame; ++i) {
        const auto key = want[i].second;
        build(m_chunks[key], key.first, key.second, lodFor(key.first, key.second, camera));
    }
}

void GrassField::render(const RenderContext& ctx) {
    m_drawn = 0;
    if (!m_pipeline || m_chunks.empty()) return;
    GrassPush pc{};
    pc.shape = glm::vec4(m_time, m_s.height, m_s.width, m_s.bend);
    pc.motion = glm::vec4(m_s.tilt, m_s.wind, m_s.translucency, m_s.roughness);
    glm::vec2 dir(m_wind.x, m_wind.z);
    const float speed = glm::length(dir);
    dir = speed > 1e-4f ? dir / speed : glm::vec2(1.0f, 0.0f);
    pc.wind = glm::vec4(dir.x, dir.y, speed, m_s.fullDensityTo);
    pc.root = glm::vec4(m_s.rootColor, m_s.dry);
    pc.tip = glm::vec4(m_s.tipColor, m_s.radius);
    pc.dry = glm::vec4(m_s.dryColor, 0.0f);
    for (size_t i = 0; i < m_pushers.size(); ++i) pc.push[i] = m_pushers[i];
    const Frustum f = Frustum::fromViewProj(ctx.proj * ctx.view);
    bool bound = false;
    for (const auto& [key, c] : m_chunks) {
        if (!c.mesh || !f.intersectsAabb(c.lo, c.hi)) continue;
        if (!bound) {
            m_pipeline->bind(*ctx.list);
            rhi::BindGroup groups[2] = { ctx.lightingGroup, ctx.shadowMapGroup };
            ctx.list->bindGroups(*m_pipeline, 0, { groups, 2 });
            ctx.list->pushConstants(*m_pipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
            bound = true;
        }
        c.mesh->bind(*ctx.list);
        c.mesh->draw(*ctx.list);
        m_drawn += c.blades;
    }
}

} // namespace khy
