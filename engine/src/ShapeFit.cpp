// Credit: see khy/ShapeFit.h.
#include "khy/ShapeFit.h"
#include "khy/SolidGrid.h"

#include "khy/ModelAsset.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numeric>
#include <queue>
#include <system_error>

namespace khy::shapefit {

float Frustum::sdf(const glm::vec3& p) const {
    if (!planes.empty()) { // a hull part: how far past its furthest face (exact inside a face's reach, close enough off a corner)
        float d = -1e30f;
        for (const glm::vec4& pl : planes) d = std::max(d, glm::dot(glm::vec3(pl), p) - pl.w);
        return d;
    }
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

// Points closer than `tol` are one point (a flat-shaded model repeats each corner per face).
std::vector<glm::vec3> uniquePoints(const std::vector<glm::vec3>& in, float tol, size_t most) {
    std::vector<glm::vec3> out;
    for (const glm::vec3& p : in) {
        if (std::any_of(out.begin(), out.end(), [&](const glm::vec3& q) { return glm::length(p - q) <= tol; })) continue;
        out.push_back(p);
        if (out.size() > most) break; // too many: the caller gives up
    }
    return out;
}

// The faces of the convex hull of a few points: every plane through three of them with all the others behind it (outward normal, offset).
std::vector<glm::vec4> hullPlanes(const std::vector<glm::vec3>& pts, float tol) {
    std::vector<glm::vec4> planes;
    const size_t n = pts.size();
    for (size_t a = 0; a < n; ++a)
        for (size_t b = a + 1; b < n; ++b)
            for (size_t c = b + 1; c < n; ++c) {
                glm::vec3 nrm = glm::cross(pts[b] - pts[a], pts[c] - pts[a]);
                const float len = glm::length(nrm);
                if (len < 1e-9f) continue;
                nrm /= len;
                float off = glm::dot(nrm, pts[a]);
                bool front = false, back = false;
                for (const glm::vec3& p : pts) {
                    const float d = glm::dot(nrm, p) - off;
                    front |= d > tol;
                    back |= d < -tol;
                }
                if (front && back) continue; // points on both sides: inside, not a face
                if (front) {
                    nrm = -nrm;
                    off = -off;
                }
                if (std::any_of(planes.begin(), planes.end(), [&](const glm::vec4& q) { return glm::dot(glm::vec3(q), nrm) > 1.0f - 1e-4f && std::abs(q.w - off) <= tol; }))
                    continue;
                planes.emplace_back(nrm, off);
            }
    return planes;
}

// A hull that is a box (six faces in three square-on pairs): the exact box, which collides cheaper than a hull.
bool hullAsBox(const std::vector<glm::vec3>& pts, const std::vector<glm::vec4>& planes, Frustum& box) {
    if (planes.size() != 6 || pts.size() != 8) return false;
    glm::vec3 axis[3];
    float half[3];
    int found = 0;
    std::vector<bool> used(6, false);
    for (size_t i = 0; i < 6 && found < 3; ++i) {
        if (used[i]) continue;
        for (size_t j = i + 1; j < 6; ++j)
            if (!used[j] && glm::dot(glm::vec3(planes[i]), glm::vec3(planes[j])) < -1.0f + 1e-4f) {
                used[i] = used[j] = true;
                axis[found] = glm::vec3(planes[i]);
                half[found] = 0.5f * (planes[i].w + planes[j].w);
                ++found;
                break;
            }
    }
    if (found != 3) return false;
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b)
            if (std::abs(glm::dot(axis[a], axis[b])) > 1e-3f) return false;
    glm::vec3 centre(0.0f);
    for (const glm::vec3& p : pts) centre += p;
    centre /= 8.0f;
    // Its own axes: z the longest, as the fitted parts have them; right-handed.
    std::array<int, 3> o{ 0, 1, 2 };
    std::sort(o.begin(), o.end(), [&](int l, int r) { return half[l] < half[r]; });
    const glm::vec3 x = axis[o[0]], z = axis[o[2]], y = glm::cross(z, x);
    box = Frustum{};
    box.centre = centre;
    box.rotation = glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
    box.half = glm::vec3(half[o[0]], half[o[1]], half[o[2]]);
    return true;
}

struct Grid {
    glm::vec3 origin{ 0.0f };
    float cell = 1.0f;
    int nx = 0, ny = 0, nz = 0;
    [[nodiscard]] int index(int x, int y, int z) const { return (z * ny + y) * nx + x; }
    [[nodiscard]] glm::vec3 centre(int x, int y, int z) const { return origin + (glm::vec3(float(x), float(y), float(z)) + 0.5f) * cell; }
    [[nodiscard]] size_t size() const { return static_cast<size_t>(nx) * size_t(ny) * size_t(nz); }
};

// Fills the inside of a closed mesh: a ray up each column of voxels, the surfaces it crosses in pairs.
std::vector<uint8_t> voxelize(const Grid& g, const std::vector<glm::vec3>& pos, const std::vector<uint32_t>& idx) {
    std::vector<std::vector<float>> hits(static_cast<size_t>(g.nx) * size_t(g.ny));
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
                hits[static_cast<size_t>(y) * size_t(g.nx) + size_t(x)].push_back(w0 * a.z + w1 * b.z + w2 * c.z);
            }
    }
    std::vector<uint8_t> occ(g.size(), 0);
    for (int y = 0; y < g.ny; ++y)
        for (int x = 0; x < g.nx; ++x) {
            auto& h = hits[static_cast<size_t>(y) * size_t(g.nx) + size_t(x)];
            if (h.size() < 2 || (h.size() & 1u)) continue; // an open mesh has no inside here
            std::sort(h.begin(), h.end());
            for (size_t k = 0; k + 1 < h.size(); k += 2)
                for (int z = 0; z < g.nz; ++z) {
                    const float cz = g.origin.z + (float(z) + 0.5f) * g.cell;
                    if (cz >= h[k] && cz < h[k + 1]) occ[size_t(g.index(x, y, z))] = 1;
                }
        }
    return occ;
}

// How many steps each voxel is from one that is not set (two sweeps, steps along the axes).
std::vector<uint16_t> depthOf(const Grid& g, const std::vector<uint8_t>& set) {
    std::vector<uint16_t> d(g.size(), 0);
    constexpr uint16_t far = 60000;
    for (size_t i = 0; i < d.size(); ++i) d[i] = set[i] ? far : 0;
    auto at = [&](int x, int y, int z) -> uint16_t { return (x < 0 || y < 0 || z < 0 || x >= g.nx || y >= g.ny || z >= g.nz) ? 0 : d[size_t(g.index(x, y, z))]; };
    for (int z = 0; z < g.nz; ++z)
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x) {
                uint16_t& v = d[size_t(g.index(x, y, z))];
                if (!v) continue;
                v = std::min<uint16_t>(v, uint16_t(std::min({ at(x - 1, y, z), at(x, y - 1, z), at(x, y, z - 1) }) + 1));
            }
    for (int z = g.nz - 1; z >= 0; --z)
        for (int y = g.ny - 1; y >= 0; --y)
            for (int x = g.nx - 1; x >= 0; --x) {
                uint16_t& v = d[size_t(g.index(x, y, z))];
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
    for (int i = 0; i < 3; ++i) axis[i] = glm::normalize(glm::vec3(float(v[0][order[size_t(i)]]), float(v[1][order[size_t(i)]]), float(v[2][order[size_t(i)]])));
    // x, y the two short ones, z the long one, right-handed.
    glm::vec3 z = axis[0], x = axis[1], y = glm::cross(z, x);
    return glm::mat3(x, y, z);
}

struct Scorer {
    const Grid& g;
    const std::vector<uint8_t>& occ;        // the solid
    const std::vector<uint8_t>& remaining;  // the solid no part covers yet
    float floor = -1e30f;                   // the mesh's lowest point: a part reaching below it would hold the model up off the ground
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
                    s += !occ[size_t(i)] ? 2.0f : (remaining[size_t(i)] ? -1.0f : 0.0f);
                }
        // Parts that reach outside the grid altogether cost a little, so the search keeps them in.
        const glm::vec3 gmax = g.origin + glm::vec3(float(g.nx), float(g.ny), float(g.nz)) * g.cell;
        const glm::vec3 over = glm::max(g.origin - (f.centre - ext), glm::vec3(0.0f)) + glm::max((f.centre + ext) - gmax, glm::vec3(0.0f));
        // Below the model costs a lot: the body would stand on it, the model hovering above the floor (a prism stood 14 cm up).
        float lowest = 1e30f; // the lowest of its box's corners (the -z end full size, the +z end tapered)
        for (int k = 0; k < 8; ++k) {
            const float sz = (k & 4) ? 1.0f : -1.0f, w = (k & 4) ? std::max(1.0f - f.taper, 0.05f) : 1.0f;
            const glm::vec3 local((k & 1 ? 1.0f : -1.0f) * f.half.x * w, (k & 2 ? 1.0f : -1.0f) * f.half.y * w, sz * f.half.z);
            lowest = std::min(lowest, (f.centre + f.rotation * local).y);
        }
        const float below = std::max(floor - (lowest - f.dilation), 0.0f) / g.cell;
        return s + (over.x + over.y + over.z) / g.cell + 8.0f * below;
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

Frustum hullPart(const std::vector<glm::vec3>& points) {
    Frustum f;
    if (points.size() < 4) return f;
    glm::vec3 lo = points[0], hi = points[0];
    for (const glm::vec3& p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const float tol = 1e-4f * std::max(glm::length(hi - lo), 1e-3f);
    std::vector<glm::vec3> pts = uniquePoints(points, tol, 64);
    if (pts.size() > 64) pts.resize(64);
    std::vector<glm::vec4> planes = hullPlanes(pts, tol);
    if (planes.size() < 4) return f; // flat
    // Only the hull's corners (a point inside or on a face's middle adds nothing).
    std::vector<glm::vec3> corners;
    for (const glm::vec3& p : pts) {
        int on = 0;
        for (const glm::vec4& pl : planes) on += std::abs(glm::dot(glm::vec3(pl), p) - pl.w) <= tol;
        if (on >= 3) corners.push_back(p);
    }
    f.points = std::move(corners);
    f.planes = std::move(planes);
    f.centre = (lo + hi) * 0.5f;
    f.half = glm::max((hi - lo) * 0.5f, glm::vec3(1e-4f));
    return f;
}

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

    // G815 (SHAPE-1): a mesh that is not closed (an open Synty crate) has no inside the columns can count: it is filled from the
    // outside (khy::SolidGrid), its faces' voxels counted in (a bucket's walls are all there is of it). Closed but several pieces
    // (pushed through each other): the columns miss the overlaps, so what the fill shuts in is added.
    std::vector<uint8_t> occ;
    const bool closedMesh = SolidGrid::watertight(positions, indices);
    if (closedMesh) occ = voxelize(g, positions, indices);
    else occ.assign(g.size(), 0);
    if (!closedMesh || SolidGrid::pieces(indices, positions.size()) > 1) {
        const SolidGrid solidGrid = SolidGrid::build(positions, indices, g.cell, /*closeGaps=*/closedMesh ? 0 : 1,
                                                     /*maxCells=*/std::max({ g.nx, g.ny, g.nz }), /*closeBottom=*/!closedMesh);
        for (int z = 0; z < g.nz; ++z)
            for (int y = 0; y < g.ny; ++y)
                for (int x = 0; x < g.nx; ++x) {
                    const SolidGrid::State st = solidGrid.at(g.centre(x, y, z));
                    if (st == SolidGrid::Inside || (!closedMesh && st == SolidGrid::Shell)) occ[size_t(g.index(x, y, z))] = 1;
                }
    }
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
                if (seen[size_t(j)] || depth[size_t(j)] < thick) continue;
                seen[size_t(j)] = 1;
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
        const Scorer sc{ g, occ, remaining, lo.y };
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
            // Square or round, whichever is nearer in score (a search that drifted to 0.85 on a box is still a box).
            Frustum square = best, circle = best;
            square.roundness = 0.0f;
            circle.roundness = 1.0f;
            const float ss = sc.score(square), cs = sc.score(circle), bs = sc.score(best);
            const Frustum& pick = ss <= cs ? square : circle;
            if (std::min(ss, cs) <= bs + tolerance) best = pick;
        }

        // Take what it covers away.
        size_t took = 0;
        for (int z = 0; z < g.nz; ++z)
            for (int y = 0; y < g.ny; ++y)
                for (int x = 0; x < g.nx; ++x) {
                    const int i = g.index(x, y, z);
                    if (remaining[size_t(i)] && best.sdf(g.centre(x, y, z)) <= 0.0f) {
                        remaining[size_t(i)] = 0;
                        ++took;
                    }
                }
        if (took == 0 || (float(took) < options.minPartShare * float(solid) && !out.parts.empty())) break;
        left -= took;
        out.parts.push_back(best);
    }

    // No part reaches below the model's lowest point (the grid's rounding let one by up to a cell): the body would stand on it, the model
    // hovering. Lifted by what is left over.
    for (Frustum& part : out.parts) {
        float lowest = 1e30f;
        for (const glm::vec3& p : hullPoints(part)) lowest = std::min(lowest, p.y);
        if (lowest < lo.y) part.centre.y += lo.y - lowest;
    }

    // A flat-sided convex mesh (a prism, a wedge, a ramp: few face planes, every corner behind each of them) is its own hull, exactly, unless
    // one plain part already fits it: round parts on flat faces stuck out past them and below the model (a prism stood 14 cm up on its tubes).
    // A box model is its exact box.
    {
        const float tol = 0.005f * longest;
        const std::vector<glm::vec3> pts = uniquePoints(positions, 1e-4f * longest, 64);
        // One plain part (a box, a ball, a cylinder) that covers it with little sticking out stays: cheaper to collide than a hull.
        bool plainFits = false;
        if (out.parts.size() == 1 && float(solid - left) >= 0.9f * float(solid)) {
            size_t in = 0, spilled = 0;
            for (int z = 0; z < g.nz; ++z)
                for (int y = 0; y < g.ny; ++y)
                    for (int x = 0; x < g.nx; ++x)
                        if (out.parts[0].sdf(g.centre(x, y, z)) <= 0.0f) {
                            ++in;
                            spilled += !occ[size_t(g.index(x, y, z))];
                        }
            // (A part that would collide as a hull anyway is no cheaper than the exact one.)
            plainFits = in > 0 && float(spilled) <= 0.12f * float(in) && collider(out.parts[0]).kind != Collider::Kind::Hull;
        }
        if (pts.size() >= 4 && pts.size() <= 64) {
            bool convex = true;
            for (size_t i = 0; i + 2 < indices.size() && convex; i += 3) {
                const glm::vec3 a = positions[indices[i]], b = positions[indices[i + 1]], c = positions[indices[i + 2]];
                glm::vec3 nrm = glm::cross(b - a, c - a);
                const float len = glm::length(nrm);
                if (len < 1e-12f) continue;
                nrm /= len;
                bool front = false, back = false;
                for (const glm::vec3& p : pts) {
                    const float d = glm::dot(nrm, p - a);
                    front |= d > tol;
                    back |= d < -tol;
                }
                convex = !(front && back);
            }
            Frustum hull = convex ? hullPart(pts) : Frustum{};
            if (!hull.points.empty() && hull.planes.size() <= 12) {
                // Only for a closed mesh whose solid the hull is: an open one (a missing face) has no inside to stand for.
                size_t in = 0, solidIn = 0;
                for (int z = 0; z < g.nz; ++z)
                    for (int y = 0; y < g.ny; ++y)
                        for (int x = 0; x < g.nx; ++x)
                            if (hull.sdf(g.centre(x, y, z)) <= 0.0f) {
                                ++in;
                                solidIn += occ[size_t(g.index(x, y, z))];
                            }
                if (in > 0 && float(solidIn) >= 0.85f * float(in) && float(solidIn) >= 0.9f * float(solid)) {
                    Frustum box;
                    if (hullAsBox(hull.points, hull.planes, box)) out.parts = { box }; // a box model: its exact box, not the search's
                    else if (!plainFits) out.parts = { std::move(hull) };
                }
            }
        }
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
                if (occ[size_t(g.index(x, y, z))]) ++covered;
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
    if (!part.points.empty()) return part.points;
    std::vector<glm::vec3> out = section(part, 0.0f, 4);
    const std::vector<glm::vec3> far = section(part, 1.0f, 4);
    out.insert(out.end(), far.begin(), far.end());
    return out;
}

std::vector<std::vector<glm::vec3>> outline(const Frustum& part, int rings) {
    std::vector<std::vector<glm::vec3>> out;
    if (!part.points.empty()) { // a hull: its edges, where two faces meet
        const float tol = 1e-4f * std::max(glm::length(part.half), 1e-3f) * 2.0f;
        for (size_t a = 0; a < part.points.size(); ++a)
            for (size_t b = a + 1; b < part.points.size(); ++b) {
                int shared = 0;
                for (const glm::vec4& pl : part.planes)
                    shared += std::abs(glm::dot(glm::vec3(pl), part.points[a]) - pl.w) <= tol && std::abs(glm::dot(glm::vec3(pl), part.points[b]) - pl.w) <= tol;
                if (shared >= 2) out.push_back({ part.points[a], part.points[b] });
            }
        return out;
    }
    rings = std::max(2, rings);
    for (int i = 0; i < rings; ++i) out.push_back(section(part, float(i) / float(rings - 1), 6));
    return out;
}

Result fitModel(const khy::ModelData& model, const Options& options) {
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
    if (!part.points.empty()) {
        c.kind = Collider::Kind::Hull;
        c.hull = part.points;
        return c;
    }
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

// ---- FitCache
namespace {
constexpr char kFitMagic[8] = { 'K', 'H', 'Y', 'F', 'I', 'T', 'S', '1' };

struct Out {
    std::string b;
    template <class T>
    void pod(const T& v) { b.append(reinterpret_cast<const char*>(&v), sizeof v); }
    template <class T>
    void list(const std::vector<T>& v) {
        pod(uint32_t(v.size()));
        if (!v.empty()) b.append(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T));
    }
    void text(const std::string& t) {
        pod(uint32_t(t.size()));
        b += t;
    }
};

struct In {
    const char* p;
    const char* end;
    template <class T>
    bool pod(T& v) {
        if (size_t(end - p) < sizeof v) return false;
        std::memcpy(&v, p, sizeof v);
        p += sizeof v;
        return true;
    }
    template <class T>
    bool list(std::vector<T>& v) {
        uint32_t n = 0;
        if (!pod(n) || n > 4096u || size_t(end - p) < size_t(n) * sizeof(T)) return false;
        v.resize(n);
        if (n) std::memcpy(v.data(), p, size_t(n) * sizeof(T));
        p += size_t(n) * sizeof(T);
        return true;
    }
    bool text(std::string& t) {
        uint32_t n = 0;
        if (!pod(n) || n > 65536u || size_t(end - p) < n) return false;
        t.assign(p, n);
        p += n;
        return true;
    }
};

std::string record(const std::string& key, const Result& r) {
    Out o;
    o.text(key);
    o.pod(r.coverage);
    o.pod(r.spill);
    o.pod(r.solidVolume);
    o.pod(uint32_t(r.parts.size()));
    for (const Frustum& f : r.parts) {
        o.pod(f.centre);
        o.pod(f.rotation);
        o.pod(f.half);
        o.pod(f.roundness);
        o.pod(f.taper);
        o.pod(f.dilation);
        o.list(f.points);
        o.list(f.planes);
    }
    return o.b;
}
} // namespace

FitCache::FitCache(std::string file) : m_file(std::move(file)) {}

std::string FitCache::keyFor(const std::string& modelFile, const Options& o) {
    // The file's name and contents, not its folder or time: an install copies the game's art to a new place with new
    // times, and every first start after one fitted CB's props again (PC n115 cold start: shapes.fit 706 ms).
    if (modelFile.empty()) return {};
    std::ifstream in(modelFile, std::ios::binary);
    if (!in) return {};
    uint64_t hash = 0xcbf29ce484222325ull, size = 0;
    char buffer[1 << 16];
    while (in.read(buffer, sizeof buffer) || in.gcount() > 0) {
        const std::streamsize n = in.gcount();
        for (std::streamsize i = 0; i < n; ++i) hash = (hash ^ static_cast<unsigned char>(buffer[i])) * 0x100000001b3ull;
        size += static_cast<uint64_t>(n);
    }
    char opts[160];
    std::snprintf(opts, sizeof opts, "|%llu|%016llx|v%d g%d p%d c%.4f m%.4f", static_cast<unsigned long long>(size),
                  static_cast<unsigned long long>(hash), kVersion, o.grid, o.maxParts, static_cast<double>(o.coverage),
                  static_cast<double>(o.minPartShare));
    return std::filesystem::path(modelFile).filename().generic_string() + opts;
}

namespace {
// Every whole record of a fit file into `out` (a torn last record is left out). False when it is not a fit file.
bool readFitRecords(const std::string& file, std::map<std::string, Result>& out) {
    std::ifstream f(file, std::ios::binary);
    if (!f) return false;
    const std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < sizeof kFitMagic || std::memcmp(data.data(), kFitMagic, sizeof kFitMagic) != 0) return false;
    In in{ data.data() + sizeof kFitMagic, data.data() + data.size() };
    while (in.p < in.end) {
        std::string key;
        Result r;
        uint32_t n = 0;
        if (!in.text(key) || !in.pod(r.coverage) || !in.pod(r.spill) || !in.pod(r.solidVolume) || !in.pod(n) || n > 64u) break;
        r.parts.resize(n);
        bool whole = true;
        for (Frustum& p : r.parts)
            if (!in.pod(p.centre) || !in.pod(p.rotation) || !in.pod(p.half) || !in.pod(p.roundness) || !in.pod(p.taper) || !in.pod(p.dilation) ||
                !in.list(p.points) || !in.list(p.planes)) {
                whole = false;
                break;
            }
        if (!whole) break;
        out[key] = std::move(r);
    }
    return true;
}

// FNV-1a over bytes, 32 bits.
struct Fnv32 {
    uint32_t h = 2166136261u;
    void bytes(const void* data, size_t n) {
        const auto* b = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    }
    // A value counted in `step`s (floor(x / step + 0.5), as ship_shapes.py does).
    static int32_t count(float x, double step) {
        const double q = std::floor(static_cast<double>(x) / step + 0.5);
        return static_cast<int32_t>(std::clamp(q, -2147483648.0, 2147483647.0));
    }
    // A value counted in `step`s, as a little-endian int32.
    void counted(float x, double step) { number(count(x, step)); }
    // A whole number as a little-endian int32.
    void number(int32_t v) {
        const auto u = static_cast<uint32_t>(v);
        const unsigned char le[4] = { static_cast<unsigned char>(u), static_cast<unsigned char>(u >> 8), static_cast<unsigned char>(u >> 16),
                                      static_cast<unsigned char>(u >> 24) };
        bytes(le, 4);
    }
};

std::atomic<uint32_t> g_shippedShapes{ 0 };
} // namespace

uint32_t shapesNumber(const std::map<std::string, Result>& fits) {
    if (fits.empty()) return 0;
    constexpr double kPlace = 1e-4, kTurn = 1e-4; // 0.1 mm; a ten-thousandth of a turn's component
    Fnv32 h;
    for (const auto& [key, r] : fits) { // a map: by key, whatever the file's order
        h.bytes(key.data(), key.size());
        h.counted(static_cast<float>(r.parts.size()), 1.0);
        for (const Frustum& p : r.parts) {
            for (int i = 0; i < 3; ++i) h.counted(p.centre[i], kPlace);
            // q and -q are the same turn: counted, then signed so that the first non-zero count (w, x, y, z) is positive.
            int32_t q[4] = { Fnv32::count(p.rotation.w, kTurn), Fnv32::count(p.rotation.x, kTurn), Fnv32::count(p.rotation.y, kTurn),
                             Fnv32::count(p.rotation.z, kTurn) };
            const int32_t* lead = std::find_if(q, q + 4, [](int32_t v) { return v != 0; });
            const bool flip = lead != q + 4 && *lead < 0;
            for (int32_t v : q) h.number(flip ? -v : v);
            for (int i = 0; i < 3; ++i) h.counted(p.half[i], kPlace);
            h.counted(p.roundness, kTurn);
            h.counted(p.taper, kTurn);
            h.counted(p.dilation, kPlace);
            h.counted(static_cast<float>(p.points.size()), 1.0);
            for (const glm::vec3& c : p.points)
                for (int i = 0; i < 3; ++i) h.counted(c[i], kPlace);
        }
    }
    return h.h ? h.h : 1u; // 0 means "none"
}

uint32_t shapesNumber(const std::string& fitFile) {
    std::map<std::string, Result> fits;
    if (fitFile.empty() || !readFitRecords(fitFile, fits)) return 0;
    return shapesNumber(fits);
}

uint32_t shippedShapesNumber() { return g_shippedShapes.load(); }

bool FitCache::readShipped(const std::string& file) {
    std::map<std::string, Result> shipped;
    if (file.empty() || !readFitRecords(file, shipped)) return false;
    m_shippedNumber = shapesNumber(shipped);
    g_shippedShapes.store(m_shippedNumber);
    for (auto& [key, r] : shipped) m_kept[key] = std::move(r);
    return true;
}

void FitCache::read() {
    m_read = true;
    if (m_file.empty()) return;
    std::map<std::string, Result> kept;
    if (!readFitRecords(m_file, kept)) {
        std::error_code ec;
        m_restart = std::filesystem::exists(m_file, ec); // another format: the next keep starts it over
        return;
    }
    for (auto& [key, r] : kept) m_kept.emplace(key, std::move(r)); // a shipped fit read before stays
}

bool FitCache::find(const std::string& key, Result& out) {
    if (key.empty()) return false;
    if (!m_read) read();
    const auto it = m_kept.find(key);
    if (it == m_kept.end()) return false;
    out = it->second;
    return true;
}

void FitCache::keep(const std::string& key, const Result& result) {
    if (key.empty()) return;
    if (!m_read) read();
    m_kept[key] = result;
    if (m_file.empty()) return;
    std::error_code ec;
    const bool fresh = m_restart || std::filesystem::file_size(m_file, ec) < sizeof kFitMagic || ec;
    m_restart = false;
    if (fresh) std::filesystem::create_directories(std::filesystem::path(m_file).parent_path(), ec);
    std::ofstream f(m_file, fresh ? std::ios::binary | std::ios::trunc : std::ios::binary | std::ios::app);
    if (!f) return;
    if (fresh) f.write(kFitMagic, sizeof kFitMagic);
    const std::string r = record(key, result);
    f.write(r.data(), static_cast<std::streamsize>(r.size()));
}

} // namespace khy::shapefit
