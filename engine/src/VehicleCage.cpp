// A car body on a cage that bends like sheet metal (khy/VehicleCage.h, task 200 step 2).
// Learned from, written anew (nothing copied):
// - Mueller, Heidelberger, Hennix, Ratcliff 2007, "Position Based Dynamics" (Journal of Visual Communication and Image
//   Representation 18(2)): the springs' cage, distance constraints put right in Gauss-Seidel passes, velocity from the
//   move.
// - O'Brien, Bargteil, Hodgins 2002, "Graphical modeling and animation of ductile fracture" (SIGGRAPH): plastic flow as
//   the rest shape taking the strain past yield, here per edge.

#include "khy/VehicleCage.h"

#include "khy/JigglePhysics.h"
#include "khy/VehicleFlex.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace khy {

size_t VehicleCage::freeCorners() const {
    size_t n = 0;
    for (const uint8_t h : held) n += h ? 0 : 1;
    return n;
}

VehicleCage buildVehicleCage(const ModelData& body, float scale, const VehicleCageOptions& options) {
    VehicleCage cage;
    const float s = std::max(scale, 1e-4f);
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    for (const ModelMesh& mesh : body.meshes) {
        if (mesh.skinned) continue;
        const uint32_t base = static_cast<uint32_t>(positions.size());
        for (const ModelVertex& v : mesh.vertices) positions.push_back(v.position * s);
        for (const uint32_t i : mesh.indices) indices.push_back(base + i);
    }
    if (indices.size() < 3) return cage;
    VoxelTetMesh vox = voxelizeToTets(positions, indices, std::max(options.cell, 0.05f), std::max<size_t>(options.maxCells, 8));
    cage.tets = std::move(vox.mesh);
    cage.cell = vox.cellSize;
    if (cage.tets.tets.empty()) return cage;
    // The volume's outer faces: those only one tet has.
    std::map<std::array<uint32_t, 3>, int> faces;
    static constexpr int kFace[4][3] = { { 0, 1, 2 }, { 0, 1, 3 }, { 0, 2, 3 }, { 1, 2, 3 } };
    for (const std::array<uint32_t, 4>& t : cage.tets.tets)
        for (const auto& f : kFace) {
            std::array<uint32_t, 3> key{ t[size_t(f[0])], t[size_t(f[1])], t[size_t(f[2])] };
            std::sort(key.begin(), key.end());
            ++faces[key];
        }
    std::vector<uint8_t> outer(cage.tets.vertices.size(), 0);
    for (const auto& [key, count] : faces)
        if (count == 1)
            for (const uint32_t v : key) outer[v] = 1;
    float floorY = std::numeric_limits<float>::max();
    for (const glm::vec3& v : cage.tets.vertices) floorY = std::min(floorY, v.y);
    const float floorBand = std::max(vox.cellSize3.y, 1e-3f) * 0.5f;
    cage.held.assign(cage.tets.vertices.size(), 0);
    for (size_t v = 0; v < cage.tets.vertices.size(); ++v)
        cage.held[v] = (!outer[v] || cage.tets.vertices[v].y <= floorY + floorBand) ? 1 : 0;
    return cage;
}

std::vector<CagePush> cagePushes(const VehicleCage& cage, const std::vector<glm::vec3>& now, const glm::vec3& point, const glm::vec3& direction,
                                 float depth, float radius) {
    std::vector<CagePush> out;
    const float len = glm::length(direction);
    if (depth <= 0.0f || radius <= 0.0f || len < 1e-6f) return out;
    const glm::vec3 dir = direction / len;
    const bool useNow = now.size() == cage.tets.vertices.size();
    for (size_t v = 0; v < cage.tets.vertices.size(); ++v) {
        if (v < cage.held.size() && cage.held[v]) continue;
        const glm::vec3& at = useNow ? now[v] : cage.tets.vertices[v];
        const float f = metalDentShape(glm::length(at - point), radius);
        if (f > 0.0f) out.push_back({ static_cast<uint32_t>(v), dir * (depth * f) });
    }
    return out;
}

namespace {

// The springs' cage: one spring a tet edge, its rest length taking the strain past yield (metal that stays bent).
class SpringCage final : public CageSolver {
public:
    SpringCage(const VehicleCage& cage, const VehicleCageOptions& o) : m_o(o), m_clock(std::max(o.stepHz, 10.0f), 4) {
        m_rest = cage.tets.vertices;
        m_free.resize(m_rest.size());
        for (size_t v = 0; v < m_rest.size(); ++v) m_free[v] = (v < cage.held.size() && cage.held[v]) ? 0.0f : 1.0f;
        std::vector<std::pair<uint32_t, uint32_t>> edges;
        for (const std::array<uint32_t, 4>& t : cage.tets.tets)
            for (int i = 0; i < 4; ++i)
                for (int j = i + 1; j < 4; ++j) edges.emplace_back(std::min(t[size_t(i)], t[size_t(j)]), std::max(t[size_t(i)], t[size_t(j)]));
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
        for (const auto& e : edges) {
            if (m_free[e.first] + m_free[e.second] <= 0.0f) continue; // two held corners: nothing to put right
            m_edges.push_back(e);
            m_made.push_back(glm::length(m_rest[e.first] - m_rest[e.second]));
        }
        reset();
    }
    const char* name() const override { return "springs"; }
    void push(const std::vector<CagePush>& pushes) override {
        for (const CagePush& p : pushes) {
            if (p.corner >= m_x.size() || m_free[p.corner] <= 0.0f) continue;
            m_x[p.corner] = clampToMade(p.corner, m_x[p.corner] + p.push);
            m_v[p.corner] = glm::vec3(0.0f);
            m_moving = true;
            m_quiet = 0;
        }
    }
    bool step(float dt, std::vector<glm::vec3>& now) override {
        if (m_moving) {
            const int steps = m_clock.advance(dt);
            const float h = m_clock.step();
            float fastest = 0.0f;
            for (int k = 0; k < steps; ++k) fastest = std::max(fastest, substep(h));
            if (steps > 0) {
                m_quiet = fastest < 1e-3f ? m_quiet + steps : 0;
                if (m_quiet >= 10) m_moving = false;
            }
        }
        now = m_x;
        return m_moving;
    }
    void reset() override {
        m_x = m_rest;
        m_v.assign(m_rest.size(), glm::vec3(0.0f));
        m_length = m_made;
        m_moving = false;
        m_quiet = 0;
    }

private:
    glm::vec3 clampToMade(size_t v, const glm::vec3& p) const {
        const glm::vec3 off = p - m_rest[v];
        const float len = glm::length(off);
        return (m_o.maxDepth > 0.0f && len > m_o.maxDepth) ? m_rest[v] + off * (m_o.maxDepth / len) : p;
    }
    // One step of `h` s; returns the fastest corner's speed (m/s).
    float substep(float h) {
        std::vector<glm::vec3> before = m_x;
        // Plastic flow first, from the strain the last push left: what is past yield stays (else the passes below
        // would put it all right before it could count).
        const float yield = std::max(m_o.yield, 0.0f), creep = std::clamp(m_o.creep, 0.0f, 1.0f);
        for (size_t e = 0; e < m_edges.size(); ++e) {
            const float len = glm::length(m_x[m_edges[e].first] - m_x[m_edges[e].second]);
            const float made = std::max(m_made[e], 1e-6f);
            const float strain = (len - m_length[e]) / made;
            if (std::fabs(strain) <= yield) continue;
            m_length[e] += creep * (len - m_length[e] - std::copysign(yield, strain) * made);
            m_length[e] = std::clamp(m_length[e], 0.5f * made, 1.5f * made);
        }
        const float keep = std::max(0.0f, 1.0f - std::max(m_o.damping, 0.0f) * h);
        for (size_t v = 0; v < m_x.size(); ++v) {
            if (m_free[v] <= 0.0f) continue;
            m_v[v] *= keep;
            m_x[v] += m_v[v] * h;
        }
        const float k = std::clamp(m_o.stiffness, 0.0f, 1.0f);
        for (int pass = 0; pass < std::max(1, m_o.passes); ++pass)
            for (size_t e = 0; e < m_edges.size(); ++e) {
                const uint32_t a = m_edges[e].first, b = m_edges[e].second;
                const float wa = m_free[a], wb = m_free[b];
                const glm::vec3 d = m_x[a] - m_x[b];
                const float len = glm::length(d);
                if (len < 1e-9f) continue;
                const glm::vec3 fix = d * (k * (len - m_length[e]) / ((wa + wb) * len));
                m_x[a] -= fix * wa;
                m_x[b] += fix * wb;
            }
        float fastest = 0.0f;
        for (size_t v = 0; v < m_x.size(); ++v) {
            if (m_free[v] <= 0.0f) continue;
            m_x[v] = clampToMade(v, m_x[v]);
            m_v[v] = (m_x[v] - before[v]) / h;
            fastest = std::max(fastest, glm::length(m_v[v]));
        }
        return fastest;
    }

    VehicleCageOptions m_o;
    JiggleClock m_clock;
    std::vector<glm::vec3> m_rest, m_x, m_v;
    std::vector<float> m_free; // 1 free, 0 held (the inverse mass of a corner)
    std::vector<std::pair<uint32_t, uint32_t>> m_edges;
    std::vector<float> m_made, m_length; // per edge: as made, and now (plastic)
    bool m_moving = false;
    int m_quiet = 0; // steps in a row it stood
};

} // namespace

std::unique_ptr<CageSolver> makeSpringCage(const VehicleCage& cage, const VehicleCageOptions& options) {
    if (cage.empty()) return nullptr;
    return std::make_unique<SpringCage>(cage, options);
}

std::unique_ptr<CageSolver> makeCageSolver(const VehicleCage& cage, const VehicleCageOptions& options, const std::string& kind, std::string* why) {
    if (cage.empty()) {
        if (why) *why = "no cage (the body has no triangles)";
        return nullptr;
    }
    if (kind != "springs") {
        std::string femfxWhy;
        if (std::unique_ptr<CageSolver> f = makeFemfxCage(cage, options, &femfxWhy)) return f;
        if (why) *why = femfxWhy;
    }
    return makeSpringCage(cage, options);
}

CageSkin skinOnCage(const VehicleCage& cage, const DentedBody& body, float scale) {
    CageSkin skin;
    skin.scale = std::max(scale, 1e-4f);
    std::vector<glm::vec3> points;
    for (const std::vector<ModelVertex>& part : body.rest) {
        skin.partStart.push_back(points.size());
        for (const ModelVertex& v : part) points.push_back(v.position * skin.scale);
    }
    skin.embed = embedPoints(cage.tets, points);
    skin.restInverse.resize(cage.tets.tets.size(), glm::mat3(0.0f));
    for (size_t t = 0; t < cage.tets.tets.size(); ++t) {
        const auto& ids = cage.tets.tets[t];
        const glm::vec3& a = cage.tets.vertices[ids[0]];
        const glm::mat3 m(cage.tets.vertices[ids[1]] - a, cage.tets.vertices[ids[2]] - a, cage.tets.vertices[ids[3]] - a);
        if (std::fabs(glm::determinant(m)) > 1e-12f) skin.restInverse[t] = glm::inverse(m);
    }
    return skin;
}

void moveSkin(const VehicleCage& cage, const CageSkin& skin, const std::vector<glm::vec3>& now, DentedBody& body) {
    if (now.size() != cage.tets.vertices.size()) return;
    const float inv = 1.0f / skin.scale;
    // Each tet's turn and stretch now (F = edges now x edges as made^-1); a normal goes with F^-T.
    std::vector<glm::mat3> normalTurn(cage.tets.tets.size(), glm::mat3(1.0f));
    std::vector<uint8_t> known(cage.tets.tets.size(), 0);
    for (size_t p = 0; p < body.rest.size() && p < skin.partStart.size(); ++p) {
        if (p < body.skinned.size() && body.skinned[p]) continue;
        const std::vector<ModelVertex>& rest = body.rest[p];
        if (body.positions.size() <= p) body.positions.resize(p + 1);
        if (body.normals.size() <= p) body.normals.resize(p + 1);
        body.positions[p].resize(rest.size());
        body.normals[p].resize(rest.size());
        for (size_t i = 0; i < rest.size(); ++i) {
            const size_t k = skin.partStart[p] + i;
            if (k >= skin.embed.tet.size()) break;
            const uint32_t t = skin.embed.tet[k];
            if (t >= cage.tets.tets.size()) continue;
            const auto& ids = cage.tets.tets[t];
            const glm::vec4& w = skin.embed.weights[k];
            body.positions[p][i] = (now[ids[0]] * w.x + now[ids[1]] * w.y + now[ids[2]] * w.z + now[ids[3]] * w.w) * inv;
            if (!known[t]) {
                known[t] = 1;
                const glm::vec3& a = now[ids[0]];
                const glm::mat3 f = glm::mat3(now[ids[1]] - a, now[ids[2]] - a, now[ids[3]] - a) * skin.restInverse[t];
                if (std::fabs(glm::determinant(f)) > 1e-6f) normalTurn[t] = glm::transpose(glm::inverse(f));
            }
            const glm::vec3 n = normalTurn[t] * rest[i].normal;
            const float len = glm::length(n);
            body.normals[p][i] = len > 1e-6f ? n / len : rest[i].normal;
        }
    }
}

} // namespace khy
