// Credit: see kke/ShapeFit.h.
#include "kke/ShapeFit.h"

#include "kke/ModelAsset.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numeric>
#include <queue>

namespace kke::shapefit {

float Frustum::sdf(const glm::vec3& p) const {
    const glm::vec3 q = glm::conjugate(rotation) * (p - centre);
    const float hz = std::max(half.z, 1e-4f);
    const float t = glm::clamp((q.z + hz) / (2.0f * hz), 0.0f, 1.0f);
    const float k = std::max(1.0f - taper * t, 0.05f);
    const float hx = half.x * k, hy = half.y * k;
    const float r = glm::clamp(roundness, 0.0f, 1.0f) * std::min(hx, hy);
    const glm::vec2 v = glm::abs(glm::vec2(q.x, q.y)) - (glm::vec2(hx, hy) - glm::vec2(r));
    const float side = glm::length(glm::max(v, glm::vec2(0.0f))) + std::min(std::max(v.x, v.y), 0.0f) - r;
    const float dz = std::abs(q.z) - hz;
    const float d = glm::length(glm::max(glm::vec2(side, dz), glm::vec2(0.0f))) + std::min(std::max(side, dz), 0.0f);
    return d - dilation;
}

namespace {

struct Grid {
    glm::vec3 origin{ 0.0f };
    float cell = 1.0f;
    int nx = 0, ny = 0, nz = 0;
    [[nodiscard]] int index(int x, int y, int z) const { return (z * ny + y) * nx + x; }
    [[nodiscard]] glm::vec3 centre(int x, int y, int z) const { return origin + (glm::vec3(float(x), float(y), float(z)) + 0.5f) * cell; }
    [[nodiscard]] size_t size() const { return static_cast<size_t>(nx) * ny * nz; }
};

// Fills the inside of a closed mesh: a ray up each column of voxels, the surfaces it crosses in pairs.
std::vector<uint8_t> voxelize(const Grid& g, const std::vector<glm::vec3>& pos, const std::vector<uint32_t>& idx) {
    std::vector<std::vector<float>> hits(static_cast<size_t>(g.nx) * g.ny);
    // The column centres are nudged off the grid lines so an edge that lies exactly on one is not counted twice.
    const float jx = 1.7e-4f * g.cell, jy = 2.9e-4f * g.cell;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3 a = pos[idx[i]], b = pos[idx[i + 1]], c = pos[idx[i + 2]];
        const float minx = std::min({ a.x, b.x, c.x }), maxx = std::max({ a.x, b.x, c.x });
        const float miny = std::min({ a.y, b.y, c.y }), maxy = std::max({ a.y, b.y, c.y });
        const int x0 = std::max(0, int(std::floor((minx - g.origin.x) / g.cell - 0.5f)));
        const int x1 = std::min(g.nx - 1, int(std::ceil((maxx - g.origin.x) / g.cell - 0.5f)));
        const int y0 = std::max(0, int(std::floor((miny - g.origin.y) / g.cell - 0.5f)));
        const int y1 = std::min(g.ny - 1, int(std::ceil((maxy - g.origin.y) / g.cell - 0.5f)));
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::abs(area) < 1e-12f) continue; // edge-on to the rays
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = g.origin.x + (float(x) + 0.5f) * g.cell + jx;
                const float py = g.origin.y + (float(y) + 0.5f) * g.cell + jy;
                const float w0 = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area;
                const float w1 = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                hits[static_cast<size_t>(y) * g.nx + x].push_back(w0 * a.z + w1 * b.z + w2 * c.z);
            }
    }
    std::vector<uint8_t> occ(g.size(), 0);
    for (int y = 0; y < g.ny; ++y)
        for (int x = 0; x < g.nx; ++x) {
            auto& h = hits[static_cast<size_t>(y) * g.nx + x];
            if (h.size() < 2 || (h.size() & 1u)) continue; // an open mesh has no inside here
            std::sort(h.begin(), h.end());
            for (size_t k = 0; k + 1 < h.size(); k += 2)
                for (int z = 0; z < g.nz; ++z) {
                    const float cz = g.origin.z + (float(z) + 0.5f) * g.cell;
                    if (cz >= h[k] && cz < h[k + 1]) occ[g.index(x, y, z)] = 1;
                }
        }
    return occ;
}

// How many steps each voxel is from one that is not set (two sweeps, steps along the axes).
std::vector<uint16_t> depthOf(const Grid& g, const std::vector<uint8_t>& set) {
    std::vector<uint16_t> d(g.size(), 0);
    constexpr uint16_t far = 60000;
    for (size_t i = 0; i < d.size(); ++i) d[i] = set[i] ? far : 0;
    auto at = [&](int x, int y, int z) -> uint16_t { return (x < 0 || y < 0 || z < 0 || x >= g.nx || y >= g.ny || z >= g.nz) ? 0 : d[g.index(x, y, z)]; };
    for (int z = 0; z < g.nz; ++z)
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x) {
                uint16_t& v = d[g.index(x, y, z)];
                if (!v) continue;
                v = std::min<uint16_t>(v, uint16_t(std::min({ at(x - 1, y, z), at(x, y - 1, z), at(x, y, z - 1) }) + 1));
            }
    for (int z = g.nz - 1; z >= 0; --z)
        for (int y = g.ny - 1; y >= 0; --y)
            for (int x = g.nx - 1; x >= 0; --x) {
                uint16_t& v = d[g.index(x, y, z)];
                if (!v) continue;
                v = std::min<uint16_t>(v, uint16_t(std::min({ at(x + 1, y, z), at(x, y + 1, z), at(x, y, z + 1) }) + 1));
            }
    return d;
}

// Main axes of a set of points: Jacobi turns of the covariance matrix. Columns are the axes, the longest first.
glm::mat3 mainAxes(const std::vector<glm::vec3>& pts) {
    glm::vec3 mean(0.0f);
    for (const auto& p : pts) mean += p;
    mean /= float(std::max<size_t>(pts.size(), 1));
    double c[3][3] = {};
    for (const auto& p : pts) {
        const glm::vec3 d = p - mean;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) c[i][j] += double(d[i]) * double(d[j]);
    }
    double v[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    for (int sweep = 0; sweep < 24; ++sweep) {
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(c[p][q]) < 1e-12) continue;
                const double theta = (c[q][q] - c[p][p]) / (2.0 * c[p][q]);
                const double t = (theta >= 0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
                const double cs = 1.0 / std::sqrt(t * t + 1.0), sn = t * cs;
                for (int k = 0; k < 3; ++k) {
                    const double a = c[k][p], b = c[k][q];
                    c[k][p] = cs * a - sn * b;
                    c[k][q] = sn * a + cs * b;
                }
                for (int k = 0; k < 3; ++k) {
                    const double a = c[p][k], b = c[q][k];
                    c[p][k] = cs * a - sn * b;
                    c[q][k] = sn * a + cs * b;
                }
                for (int k = 0; k < 3; ++k) {
                    const double a = v[k][p], b = v[k][q];
                    v[k][p] = cs * a - sn * b;
                    v[k][q] = sn * a + cs * b;
                }
            }
    }
    std::array<int, 3> order{ 0, 1, 2 };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return c[a][a] > c[b][b]; });
    glm::vec3 axis[3];
    for (int i = 0; i < 3; ++i) axis[i] = glm::normalize(glm::vec3(float(v[0][order[i]]), float(v[1][order[i]]), float(v[2][order[i]])));
    // x, y the two short ones, z the long one, right-handed.
    glm::vec3 z = axis[0], x = axis[1], y = glm::cross(z, x);
    return glm::mat3(x, y, z);
}

struct Scorer {
    const Grid& g;
    const std::vector<uint8_t>& occ;        // the solid
    const std::vector<uint8_t>& remaining;  // the solid no part covers yet
    // Lower is better: the new solid a part covers counts -1, a voxel outside the solid +2 (spill); solid already covered is free.
    float score(const Frustum& f) const {
        const glm::mat3 r = glm::mat3_cast(f.rotation);
        const glm::vec3 ext = glm::vec3(glm::abs(r[0]) * f.half.x + glm::abs(r[1]) * f.half.y + glm::abs(r[2]) * f.half.z) + f.dilation;
        const glm::vec3 lo = (f.centre - ext - g.origin) / g.cell, hi = (f.centre + ext - g.origin) / g.cell;
        const int x0 = std::max(0, int(std::floor(lo.x))), x1 = std::min(g.nx - 1, int(std::ceil(hi.x)));
        const int y0 = std::max(0, int(std::floor(lo.y))), y1 = std::min(g.ny - 1, int(std::ceil(hi.y)));
        const int z0 = std::max(0, int(std::floor(lo.z))), z1 = std::min(g.nz - 1, int(std::ceil(hi.z)));
        float s = 0.0f;
        for (int z = z0; z <= z1; ++z)
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    if (f.sdf(g.centre(x, y, z)) > 0.0f) continue;
                    const int i = g.index(x, y, z);
                    s += !occ[i] ? 2.0f : (remaining[i] ? -1.0f : 0.0f);
                }
        // Parts that reach outside the grid altogether cost a little, so the search keeps them in.
        const glm::vec3 gmax = g.origin + glm::vec3(float(g.nx), float(g.ny), float(g.nz)) * g.cell;
        const glm::vec3 over = glm::max(g.origin - (f.centre - ext), glm::vec3(0.0f)) + glm::max((f.centre + ext) - gmax, glm::vec3(0.0f));
        return s + (over.x + over.y + over.z) / g.cell;
    }
};

// A coordinate search: nudge each control up and down, keep what lowers the score, make the steps smaller when nothing does.
Frustum refine(const Scorer& sc, Frustum f, float cell) {
    float best = sc.score(f);
    float stepMove = 2.0f * cell, stepSize = 2.0f * cell, stepShape = 0.3f, stepTurn = 0.2f;
    for (int round = 0; round < 40 && stepMove > 0.05f * cell; ++round) {
        bool improved = false;
        auto tryIt = [&](const Frustum& c) {
            const float s = sc.score(c);
            if (s < best - 1e-4f) {
                best = s;
                f = c;
                improved = true;
            }
        };
        for (int axis = 0; axis < 3; ++axis)
            for (const float sgn : { -1.0f, 1.0f }) {
                Frustum c = f;
                c.centre[axis] += sgn * stepMove;
                tryIt(c);
                Frustum d = f;
                d.half[axis] = std::max(0.5f * cell, d.half[axis] + sgn * stepSize);
                tryIt(d);
                Frustum e = f;
                glm::vec3 ax(0.0f);
                ax[axis] = 1.0f;
                e.rotation = glm::normalize(f.rotation * glm::angleAxis(sgn * stepTurn, ax));
                tryIt(e);
            }
        for (const float sgn : { -1.0f, 1.0f }) {
            Frustum c = f;
            c.roundness = glm::clamp(c.roundness + sgn * stepShape, 0.0f, 1.0f);
            tryIt(c);
            Frustum d = f;
            d.taper = glm::clamp(d.taper + sgn * stepShape, -0.9f, 0.9f);
            tryIt(d);
        }
        if (!improved) {
            stepMove *= 0.5f;
            stepSize *= 0.5f;
            stepShape *= 0.5f;
            stepTurn *= 0.5f;
        }
    }
    return f;
}

} // namespace

Result fit(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, const Options& options) {
    Result out;
    if (positions.empty() || indices.size() < 3) return out;
    glm::vec3 lo = positions[0], hi = positions[0];
    for (const auto& p : positions) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const float longest = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
    if (!(longest > 1e-6f)) return out;
    Grid g;
    g.cell = longest / float(std::clamp(options.grid, 8, 96));
    g.origin = lo - glm::vec3(g.cell);
    const glm::vec3 span = (hi - lo) / g.cell;
    g.nx = int(std::ceil(span.x)) + 2;
    g.ny = int(std::ceil(span.y)) + 2;
    g.nz = int(std::ceil(span.z)) + 2;
    for (const uint32_t i : indices)
        if (i >= positions.size()) return out;

    const std::vector<uint8_t> occ = voxelize(g, positions, indices);
    const size_t solid = static_cast<size_t>(std::count(occ.begin(), occ.end(), uint8_t(1)));
    if (solid == 0) return out;
    out.solidVolume = float(solid) * g.cell * g.cell * g.cell;
    std::vector<uint8_t> remaining = occ;
    size_t left = solid;

    for (int n = 0; n < std::max(1, options.maxParts); ++n) {
        if (float(solid - left) >= options.coverage * float(solid)) break;
        const std::vector<uint16_t> depth = depthOf(g, remaining);
        size_t seed = 0;
        uint16_t deepest = 0;
        for (size_t i = 0; i < depth.size(); ++i)
            if (depth[i] > deepest) {
                deepest = depth[i];
                seed = i;
            }
        if (deepest == 0) break;
        // The region around the seed that is nearly as thick, found by flooding along the axes.
        const uint16_t thick = std::max<uint16_t>(1, uint16_t(deepest / 2));
        std::vector<glm::vec3> region;
        std::vector<uint8_t> seen(g.size(), 0);
        std::queue<int> q;
        q.push(int(seed));
        seen[seed] = 1;
        while (!q.empty()) {
            const int i = q.front();
            q.pop();
            const int x = i % g.nx, y = (i / g.nx) % g.ny, z = i / (g.nx * g.ny);
            region.push_back(g.centre(x, y, z));
            const int nb[6][3] = { { x - 1, y, z }, { x + 1, y, z }, { x, y - 1, z }, { x, y + 1, z }, { x, y, z - 1 }, { x, y, z + 1 } };
            for (const auto& c : nb) {
                if (c[0] < 0 || c[1] < 0 || c[2] < 0 || c[0] >= g.nx || c[1] >= g.ny || c[2] >= g.nz) continue;
                const int j = g.index(c[0], c[1], c[2]);
                if (seen[j] || depth[j] < thick) continue;
                seen[j] = 1;
                q.push(j);
            }
        }
        const glm::mat3 axes = mainAxes(region);
        const glm::mat3 inv = glm::transpose(axes);
        glm::vec3 pmin(1e9f), pmax(-1e9f);
        for (const auto& p : region) {
            const glm::vec3 l = inv * p;
            pmin = glm::min(pmin, l);
            pmax = glm::max(pmax, l);
        }
        Frustum start;
        start.rotation = glm::normalize(glm::quat_cast(axes));
        start.centre = axes * ((pmin + pmax) * 0.5f);
        start.half = (pmax - pmin) * 0.5f + glm::vec3(0.5f * g.cell * float(deepest));
        const Scorer sc{ g, occ, remaining };
        Frustum best = refine(sc, start, g.cell);
        Frustum round = start;
        round.roundness = 1.0f;
        round = refine(sc, round, g.cell);
        if (sc.score(round) < sc.score(best)) best = round;
        // The search leaves a little roundness or taper where none is needed: make the part plain again when that costs next to nothing,
        // so a box is a box and a cylinder a cylinder.
        const float tolerance = 0.5f + 0.01f * std::abs(sc.score(best));
        for (int pass = 0; pass < 2; ++pass) {
            Frustum plain = best;
            plain.taper = 0.0f;
            if (std::abs(best.taper) < 0.25f && sc.score(plain) <= sc.score(best) + tolerance) best = plain;
            plain = best;
            plain.roundness = best.roundness < 0.5f ? 0.0f : 1.0f;
            if (sc.score(plain) <= sc.score(best) + tolerance) best = plain;
        }

        // Take what it covers away.
        size_t took = 0;
        for (int z = 0; z < g.nz; ++z)
            for (int y = 0; y < g.ny; ++y)
                for (int x = 0; x < g.nx; ++x) {
                    const int i = g.index(x, y, z);
                    if (remaining[i] && best.sdf(g.centre(x, y, z)) <= 0.0f) {
                        remaining[i] = 0;
                        ++took;
                    }
                }
        if (took == 0 || (float(took) < options.minPartShare * float(solid) && !out.parts.empty())) break;
        left -= took;
        out.parts.push_back(best);
    }

    // How well the parts fit.
    size_t inside = 0, covered = 0, spilled = 0;
    for (int z = 0; z < g.nz; ++z)
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x) {
                const glm::vec3 c = g.centre(x, y, z);
                bool in = false;
                for (const Frustum& p : out.parts)
                    if (p.sdf(c) <= 0.0f) {
                        in = true;
                        break;
                    }
                if (!in) continue;
                ++inside;
                if (occ[g.index(x, y, z)]) ++covered;
                else ++spilled;
            }
    out.coverage = float(covered) / float(solid);
    out.spill = inside ? float(spilled) / float(inside) : 0.0f;
    return out;
}

namespace {
// One cross-section of a part, `t` from 0 (the -z end) to 1: the rounded rectangle's corners as points, `arc` on each rounded corner.
std::vector<glm::vec3> section(const Frustum& part, float t, int arc) {
    const glm::vec3 half = part.half + glm::vec3(part.dilation);
    const float k = std::max(1.0f - part.taper * t, 0.05f);
    const float hx = half.x * k, hy = half.y * k;
    const float r = glm::clamp(part.roundness, 0.0f, 1.0f) * std::min(hx, hy);
    const float z = -half.z + 2.0f * half.z * t;
    std::vector<glm::vec3> out;
    for (int corner = 0; corner < 4; ++corner) {
        const float sx = (corner == 0 || corner == 3) ? 1.0f : -1.0f, sy = corner < 2 ? 1.0f : -1.0f;
        const int steps = r > 1e-4f ? arc : 0; // a square corner is one point
        for (int a = 0; a <= steps; ++a) {
            const float ang = steps ? 0.5f * glm::pi<float>() * float(a) / float(steps) : 0.0f;
            const glm::vec3 local = steps ? glm::vec3(sx * (hx - r + r * std::cos(ang)), sy * (hy - r + r * std::sin(ang)), z) : glm::vec3(sx * hx, sy * hy, z);
            out.push_back(part.centre + part.rotation * local);
        }
    }
    return out;
}
} // namespace

std::vector<glm::vec3> hullPoints(const Frustum& part) {
    std::vector<glm::vec3> out = section(part, 0.0f, 4);
    const std::vector<glm::vec3> far = section(part, 1.0f, 4);
    out.insert(out.end(), far.begin(), far.end());
    return out;
}

std::vector<std::vector<glm::vec3>> outline(const Frustum& part, int rings) {
    std::vector<std::vector<glm::vec3>> out;
    rings = std::max(2, rings);
    for (int i = 0; i < rings; ++i) out.push_back(section(part, float(i) / float(rings - 1), 6));
    return out;
}

Result fitModel(const kke::ModelData& model, const Options& options) {
    std::vector<glm::vec3> pos;
    std::vector<uint32_t> idx;
    for (const ModelMesh& mesh : model.meshes) {
        const uint32_t base = uint32_t(pos.size());
        for (const ModelVertex& v : mesh.vertices) pos.push_back(v.position);
        for (const uint32_t i : mesh.indices) idx.push_back(base + i);
    }
    return fit(pos, idx, options);
}

Collider collider(const Frustum& part) {
    Collider c;
    c.centre = part.centre;
    c.rotation = part.rotation;
    c.half = part.half + glm::vec3(part.dilation);
    const bool straight = std::abs(part.taper) < 0.05f;
    const bool round = part.roundness > 0.9f;
    const float mx = std::max(c.half.x, c.half.y), mn = std::min(c.half.x, c.half.y);
    if (straight && part.roundness < 0.1f) {
        c.kind = Collider::Kind::Box;
        return c;
    }
    if (straight && round && mx < mn * 1.15f) {
        const float r = 0.5f * (c.half.x + c.half.y);
        if (c.half.z < r * 1.15f && c.half.z > r * 0.85f) {
            c.kind = Collider::Kind::Sphere;
            c.half = glm::vec3(r);
            return c;
        }
        if (c.half.z >= r) {
            c.kind = Collider::Kind::Capsule;
            c.half = glm::vec3(r, r, c.half.z);
            return c;
        }
    }
    c.kind = Collider::Kind::Hull;
    c.hull = hullPoints(part);
    return c;
}

float volume(const Frustum& part) {
    const glm::vec3 ext = glm::vec3(1.0f) * (glm::length(part.half) + part.dilation);
    constexpr int n = 28;
    const float cell = 2.0f * ext.x / float(n);
    size_t in = 0;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (part.sdf(part.centre - ext + (glm::vec3(float(x), float(y), float(z)) + 0.5f) * cell) <= 0.0f) ++in;
    return float(in) * cell * cell * cell;
}

} // namespace kke::shapefit
