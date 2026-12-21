#include "khy/ShapeCook.h"

#include "khy/ModelAsset.h"
#include "khy/SolidGrid.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace khy::shapecook {
namespace {

// Closest point on a triangle (Ericson, "Real-Time Collision Detection", 5.1.5).
glm::vec3 closestOnTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float den = 1.0f / (va + vb + vc);
    return a + ab * (vb * den) + ac * (vc * den);
}

// The main axes of a set of points (the eigenvectors of their spread, Jacobi rotations), longest first, right-handed.
glm::mat3 mainAxes(const std::vector<glm::vec3>& pts) {
    glm::dvec3 mean(0.0);
    for (const glm::vec3& p : pts) mean += glm::dvec3(p);
    mean /= double(std::max<size_t>(1, pts.size()));
    double a[3][3] = {};
    for (const glm::vec3& p : pts) {
        const glm::dvec3 d = glm::dvec3(p) - mean;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) a[i][j] += d[i] * d[j];
    }
    double v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int sweep = 0; sweep < 32; ++sweep) {
        int p = 0, q = 1;
        for (int i = 0; i < 3; ++i)
            for (int j = i + 1; j < 3; ++j)
                if (std::abs(a[i][j]) > std::abs(a[p][q])) {
                    p = i;
                    q = j;
                }
        if (std::abs(a[p][q]) < 1e-12 * (std::abs(a[0][0]) + std::abs(a[1][1]) + std::abs(a[2][2]) + 1e-30)) break;
        const double th = 0.5 * std::atan2(2.0 * a[p][q], a[q][q] - a[p][p]);
        const double c = std::cos(th), s = std::sin(th);
        for (int k = 0; k < 3; ++k) { // a = J^T a J, columns then rows
            const double kp = a[k][p], kq = a[k][q];
            a[k][p] = c * kp - s * kq;
            a[k][q] = s * kp + c * kq;
        }
        for (int k = 0; k < 3; ++k) {
            const double pk = a[p][k], qk = a[q][k];
            a[p][k] = c * pk - s * qk;
            a[q][k] = s * pk + c * qk;
        }
        for (int k = 0; k < 3; ++k) {
            const double kp = v[k][p], kq = v[k][q];
            v[k][p] = c * kp - s * kq;
            v[k][q] = s * kp + c * kq;
        }
    }
    int order[3] = {0, 1, 2};
    std::sort(order, order + 3, [&](int x, int y) { return a[x][x] > a[y][y]; });
    glm::mat3 axes(1.0f);
    for (int c = 0; c < 3; ++c) axes[c] = glm::normalize(glm::vec3(float(v[0][order[c]]), float(v[1][order[c]]), float(v[2][order[c]])));
    axes[2] = glm::normalize(glm::cross(axes[0], axes[1]));
    axes[1] = glm::normalize(glm::cross(axes[2], axes[0]));
    return axes;
}

// The box round the points along these axes.
shapefit::Frustum boxAlong(const std::vector<glm::vec3>& pts, const glm::mat3& ax) {
    shapefit::Frustum f;
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : pts) {
        const glm::vec3 l(glm::dot(p, ax[0]), glm::dot(p, ax[1]), glm::dot(p, ax[2]));
        lo = glm::min(lo, l);
        hi = glm::max(hi, l);
    }
    const glm::vec3 mid = (lo + hi) * 0.5f;
    f.centre = ax[0] * mid.x + ax[1] * mid.y + ax[2] * mid.z;
    f.rotation = glm::normalize(glm::quat_cast(ax));
    f.half = glm::max((hi - lo) * 0.5f, glm::vec3(1e-3f)); // a flat sheet is a 2 mm thick box
    return f;
}

// The smaller of the box along the points' main axes and the box along the model's own: a tower with a few bolts in it keeps its
// square box (the bolts tip the main axes a little).
shapefit::Frustum boxAround(const std::vector<glm::vec3>& pts) {
    const shapefit::Frustum turned = boxAlong(pts, mainAxes(pts)), straight = boxAlong(pts, glm::mat3(1.0f));
    const float vt = turned.half.x * turned.half.y * turned.half.z, vs = straight.half.x * straight.half.y * straight.half.z;
    return vt < 0.98f * vs ? turned : straight;
}

// At most `most` of the points that matter for their wrap: the farthest out along 26 ways first, then each next the one farthest
// from those kept (the same order on every machine).
std::vector<glm::vec3> wrapCorners(const std::vector<glm::vec3>& pts, int most) {
    std::vector<glm::vec3> keep;
    if (pts.empty()) return keep;
    std::vector<uint8_t> taken(pts.size(), 0);
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            for (int z = -1; z <= 1; ++z) {
                if (!x && !y && !z) continue;
                const glm::vec3 w(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
                size_t best = 0;
                for (size_t i = 1; i < pts.size(); ++i)
                    if (glm::dot(pts[i], w) > glm::dot(pts[best], w)) best = i;
                if (!taken[best]) {
                    taken[best] = 1;
                    keep.push_back(pts[best]);
                }
            }
    std::vector<float> gap(pts.size(), 1e30f);
    for (size_t i = 0; i < pts.size(); ++i)
        for (const glm::vec3& k : keep) gap[i] = std::min(gap[i], glm::length(pts[i] - k));
    while (int(keep.size()) < most) {
        size_t farthest = 0;
        for (size_t i = 1; i < pts.size(); ++i)
            if (gap[i] > gap[farthest]) farthest = i;
        if (gap[farthest] <= 1e-4f) break;
        keep.push_back(pts[farthest]);
        for (size_t i = 0; i < pts.size(); ++i) gap[i] = std::min(gap[i], glm::length(pts[i] - pts[farthest]));
    }
    if (int(keep.size()) > most) keep.resize(size_t(most));
    return keep;
}

float boxVolume(const shapefit::Frustum& f) { return 8.0f * f.half.x * f.half.y * f.half.z; }

// The simplest part for these corners: their box when none of its corners is further than boxSlack outside their wrap (the box is
// the wrap), else the wrap.
shapefit::Frustum simplest(const std::vector<glm::vec3>& pts, const Options& o) {
    shapefit::Frustum box = boxAround(pts);
    shapefit::Frustum wrap = shapefit::hullPart(wrapCorners(pts, std::clamp(o.hullCorners, 8, 64)));
    if (wrap.points.empty()) return box; // flat or too few: the thin box
    const glm::mat3 rot = glm::mat3_cast(box.rotation);
    for (int k = 0; k < 8; ++k) {
        const glm::vec3 c = box.centre + rot * (box.half * glm::vec3((k & 1) ? 1.0f : -1.0f, (k & 2) ? 1.0f : -1.0f, (k & 4) ? 1.0f : -1.0f));
        if (wrap.sdf(c) > o.boxSlack) return wrap;
    }
    return box;
}

// A part's volume: exact for a box, counted on a grid for a wrap.
float volumeOf(const shapefit::Frustum& f) { return f.points.empty() ? boxVolume(f) : shapefit::volume(f); }

// Points spread over a part's surface: from a grid over its box, the ones within half a step of the surface, about `want` of them.
std::vector<glm::vec3> surfaceSamples(const shapefit::Frustum& f, int want) {
    std::vector<glm::vec3> out;
    const glm::mat3 r = glm::mat3_cast(f.rotation);
    const glm::vec3 h = f.half; // a wrap's box is world-aligned (its rotation is none)
    const float area = 8.0f * (h.x * h.y + h.y * h.z + h.z * h.x);
    const float step = std::max(1e-3f, std::sqrt(area / float(std::max(want, 16))));
    const glm::ivec3 n = glm::max(glm::ivec3(glm::ceil(2.0f * h / step)), glm::ivec3(1));
    for (int z = 0; z <= n.z; ++z)
        for (int y = 0; y <= n.y; ++y)
            for (int x = 0; x <= n.x; ++x) {
                const glm::vec3 l = -h + glm::vec3(float(x), float(y), float(z)) * (2.0f * h / glm::vec3(n));
                const glm::vec3 p = f.centre + r * l;
                if (std::abs(f.sdf(p)) > 0.5f * step) continue;
                // onto the surface: down the distance's slope, twice (a face's middle in one step, an edge or corner in two)
                glm::vec3 q = p;
                for (int it = 0; it < 2; ++it) {
                    const float e = 1e-3f * std::max(1.0f, step);
                    const glm::vec3 g(f.sdf(q + glm::vec3(e, 0, 0)) - f.sdf(q - glm::vec3(e, 0, 0)), f.sdf(q + glm::vec3(0, e, 0)) - f.sdf(q - glm::vec3(0, e, 0)),
                                      f.sdf(q + glm::vec3(0, 0, e)) - f.sdf(q - glm::vec3(0, 0, e)));
                    if (glm::dot(g, g) < 1e-12f) break;
                    q -= glm::normalize(g) * f.sdf(q);
                }
                out.push_back(q);
            }
    return out;
}

// The model's islands: triangles joined by corners at one place (0.1 mm).
std::vector<std::vector<uint32_t>> islandsOf(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) {
    std::vector<uint32_t> up(points.size());
    for (size_t i = 0; i < up.size(); ++i) up[i] = uint32_t(i);
    auto root = [&](uint32_t a) {
        while (up[a] != a) a = up[a] = up[up[a]];
        return a;
    };
    std::unordered_map<uint64_t, uint32_t> at;
    auto key = [](const glm::vec3& p) {
        auto q = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 10000.0f)) & 0x1FFFFF); };
        return q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
    };
    for (size_t i = 0; i < points.size(); ++i) {
        const auto [it, added] = at.emplace(key(points[i]), uint32_t(i));
        if (!added) up[root(uint32_t(i))] = root(it->second);
    }
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        up[root(indices[t + 1])] = root(indices[t]);
        up[root(indices[t + 2])] = root(indices[t]);
    }
    std::unordered_map<uint32_t, size_t> which;
    std::vector<std::vector<uint32_t>> out; // first index of each triangle
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const uint32_t r = root(indices[t]);
        const auto [it, added] = which.emplace(r, out.size());
        if (added) out.emplace_back();
        out[it->second].push_back(uint32_t(t));
    }
    return out;
}

// A box's eight corners.
std::vector<glm::vec3> boxCorners(const shapefit::Frustum& f) {
    const glm::mat3 rot = glm::mat3_cast(f.rotation);
    std::vector<glm::vec3> out;
    out.reserve(8);
    for (int k = 0; k < 8; ++k)
        out.push_back(f.centre + rot * (f.half * glm::vec3((k & 1) ? 1.0f : -1.0f, (k & 2) ? 1.0f : -1.0f, (k & 4) ? 1.0f : -1.0f)));
    return out;
}

// A hollow piece as boxes (step 3b): its own SolidGrid at about maxError a voxel, the solid voxels (inside or on a face) taken
// greedily as the biggest box that grows from the first free one along x, then y, then z; each box then shrunk onto the
// piece's faces within two voxels of it (the faces run through the shell voxels, so a wall's box ends on its faces).
// At most maxParts boxes, biggest first; leftovers under 1% of the solid are dropped (step 5's `in` says how far they stick out).
std::vector<shapefit::Frustum> hollowBoxes(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const Options& o) {
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const float longest = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z});
    const SolidGrid g = SolidGrid::build(points, indices, std::max(o.maxError, longest / 192.0f), /*closeGaps=*/1, 192, /*closeBottom=*/false);
    if (g.empty()) return {};
    const glm::ivec3 n = g.size();
    std::vector<uint8_t> used(size_t(n.x) * size_t(n.y) * size_t(n.z), 0);
    auto id = [&](int x, int y, int z) { return (size_t(z) * size_t(n.y) + size_t(y)) * size_t(n.x) + size_t(x); };
    auto free = [&](int x, int y, int z) { return g.at(x, y, z) != SolidGrid::Outside && !used[id(x, y, z)]; };
    struct VoxBox {
        glm::ivec3 a, b; // first and last voxel
        size_t count() const { return size_t(b.x - a.x + 1) * size_t(b.y - a.y + 1) * size_t(b.z - a.z + 1); }
    };
    std::vector<VoxBox> found;
    size_t solid = 0;
    for (int z = 0; z < n.z; ++z)
        for (int y = 0; y < n.y; ++y)
            for (int x = 0; x < n.x; ++x) {
                if (!free(x, y, z)) continue;
                VoxBox v{{x, y, z}, {x, y, z}};
                while (v.b.x + 1 < n.x && free(v.b.x + 1, y, z)) ++v.b.x;
                auto rowFree = [&](int yy, int zz) {
                    for (int xx = v.a.x; xx <= v.b.x; ++xx)
                        if (!free(xx, yy, zz)) return false;
                    return true;
                };
                while (v.b.y + 1 < n.y && rowFree(v.b.y + 1, z)) ++v.b.y;
                auto slabFree = [&](int zz) {
                    for (int yy = v.a.y; yy <= v.b.y; ++yy)
                        if (!rowFree(yy, zz)) return false;
                    return true;
                };
                while (v.b.z + 1 < n.z && slabFree(v.b.z + 1)) ++v.b.z;
                for (int zz = v.a.z; zz <= v.b.z; ++zz)
                    for (int yy = v.a.y; yy <= v.b.y; ++yy)
                        for (int xx = v.a.x; xx <= v.b.x; ++xx) used[id(xx, yy, zz)] = 1;
                solid += v.count();
                found.push_back(v);
            }
    std::stable_sort(found.begin(), found.end(), [](const VoxBox& a, const VoxBox& b) { return a.count() > b.count(); });
    std::vector<shapefit::Frustum> out;
    const float c = g.cell();
    for (const VoxBox& v : found) {
        if (int(out.size()) >= std::max(1, o.maxParts) || float(v.count()) < 0.01f * float(solid)) break;
        const glm::vec3 boxLo = g.origin() + glm::vec3(v.a) * c, boxHi = g.origin() + glm::vec3(v.b + 1) * c;
        // What of the faces is in it: each triangle's bounds cut to the box (a half voxel over). Gate 21: corners alone left
        // a box with no corner in it (a piece of a long wall, of the floor) on its voxels, 20 mm past two faces: 28.3 mm at
        // the edge between them; a face's own bounds reach the box's side only where the face really goes on past it.
        glm::vec3 tightLo(1e30f), tightHi(-1e30f);
        for (size_t t = 0; t + 2 < indices.size(); t += 3) {
            const glm::vec3 &a = points[indices[t]], &b = points[indices[t + 1]], &d = points[indices[t + 2]];
            const glm::vec3 cutLo = glm::max(glm::min(a, glm::min(b, d)), boxLo - 0.5f * c);
            const glm::vec3 cutHi = glm::min(glm::max(a, glm::max(b, d)), boxHi + 0.5f * c);
            if (!glm::all(glm::lessThanEqual(cutLo, cutHi))) continue;
            tightLo = glm::min(tightLo, cutLo);
            tightHi = glm::max(tightHi, cutHi);
        }
        // Per side: onto the faces where they end within two voxels of it (the shell's overshoot taken off); elsewhere (a cut
        // through the middle of a long wall, the wall's faces go on past it) the voxels' own side stands.
        glm::vec3 useLo = boxLo, useHi = boxHi;
        for (int k = 0; k < 3; ++k) {
            if (tightLo[k] > tightHi[k]) continue; // no face in it
            // (two voxels: the shell's own voxel and the one closeGaps grew; gate 18, the tray's walls 40 mm out with one)
            if (tightLo[k] <= boxLo[k] + 2.0f * c) useLo[k] = std::clamp(tightLo[k], boxLo[k], boxHi[k]);
            if (tightHi[k] >= boxHi[k] - 2.0f * c) useHi[k] = std::clamp(tightHi[k], boxLo[k], boxHi[k]);
        }
        shapefit::Frustum f;
        f.centre = 0.5f * (useLo + useHi);
        f.half = glm::max(0.5f * (useHi - useLo), glm::vec3(0.0025f));
        out.push_back(f);
    }
    return out;
}

struct Work {
    std::vector<glm::vec3> pts; // the pieces' corners
    Part part;
};

} // namespace

bool attachmentName(const std::string& name) {
    std::string n = name;
    for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const char* w : {"stair", "ladder", "rail", "step", "gate", "door"})
        if (n.find(w) != std::string::npos) return true;
    return false;
}

float outsideBy(const glm::vec3& p, const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const SolidGrid& inside,
                float floorY) {
    const SolidGrid::State s = inside.at(p);
    if (s == SolidGrid::Inside) return 0.0f;
    // On the floor a piece stands on (built with closeBottom): the solid is right over it. (Gate 18, an open crate: its box's
    // underside, on the floor row or a hair under it, read as outside and measured 0.45 m to the nearest wall.)
    if (p.y <= floorY + inside.cell() && inside.at(p + glm::vec3(0.0f, inside.cell(), 0.0f)) == SolidGrid::Inside) return 0.0f;
    float best = 1e30f;
    glm::vec3 nrm(0.0f), closest(0.0f);
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const glm::vec3 &a = points[indices[t]], &b = points[indices[t + 1]], &c = points[indices[t + 2]];
        const glm::vec3 lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        const glm::vec3 dq = glm::clamp(p, lo, hi) - p;
        if (glm::dot(dq, dq) >= best * best) continue;
        const glm::vec3 q = closestOnTriangle(p, a, b, c);
        const float d = glm::length(q - p);
        if (d < best) {
            best = d;
            closest = q;
            nrm = glm::cross(b - a, c - a);
        }
    }
    if (best >= 1e29f) return 0.0f;
    if (s == SolidGrid::Shell && glm::dot(p - closest, nrm) < 0.0f) return 0.0f; // on the faces' inner side
    return best;
}

Result cook(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const std::vector<std::string>& triangleNames,
            const Options& o) {
    const auto t0 = std::chrono::steady_clock::now();
    Result r;
    if (points.empty() || indices.size() < 3) return r;
    for (const uint32_t i : indices)
        if (i >= points.size()) return r;
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const uint32_t i : indices) {
        lo = glm::min(lo, points[i]);
        hi = glm::max(hi, points[i]);
    }
    const float longest = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z});
    const SolidGrid inside = SolidGrid::build(points, indices, longest / 160.0f, /*closeGaps=*/1, 160, /*closeBottom=*/true);
    auto measureOut = [&](const shapefit::Frustum& f, int samples) {
        float worst = 0.0f;
        for (const glm::vec3& p : surfaceSamples(f, samples)) worst = std::max(worst, outsideBy(p, points, indices, inside, lo.y));
        return worst;
    };

    // 1. The pieces.
    const std::vector<std::vector<uint32_t>> islands = islandsOf(points, indices);
    r.pieces = islands.size();
    std::vector<Work> work(islands.size());
    float mainVolume = 0.0f;
    size_t mainPiece = 0;
    for (size_t i = 0; i < islands.size(); ++i) {
        Work& w = work[i];
        std::vector<uint8_t> seen(points.size(), 0);
        for (const uint32_t t : islands[i])
            for (int k = 0; k < 3; ++k) {
                const uint32_t v = indices[t + uint32_t(k)];
                if (!seen[v]) {
                    seen[v] = 1;
                    w.pts.push_back(points[v]);
                }
            }
        w.part.pieces = {int(i)};
        w.part.triangles = islands[i].size();
        if (!triangleNames.empty() && islands[i][0] / 3 < triangleNames.size()) w.part.name = triangleNames[islands[i][0] / 3];
        w.part.shape = boxAround(w.pts);
        if (boxVolume(w.part.shape) > mainVolume) {
            mainVolume = boxVolume(w.part.shape);
            mainPiece = i;
        }
    }
    // 2. Structure or attachment.
    const shapefit::Frustum mainBox = work.empty() ? shapefit::Frustum{} : work[mainPiece].part.shape;
    for (size_t i = 0; i < work.size(); ++i) {
        Work& w = work[i];
        // Small, on the main piece (touching its box) and out past it: stairs or a rail that came without a name. A small piece
        // away from it is a thing of its own (structure); one inside it, a bolt.
        bool sticksOut = false, touches = false;
        for (const glm::vec3& p : w.pts) {
            const float d = mainBox.sdf(p);
            sticksOut |= d > o.maxError;
            touches |= d <= o.maxError;
        }
        w.part.attachment = i != mainPiece && (attachmentName(w.part.name) || (boxVolume(w.part.shape) < o.attachShare * mainVolume && sticksOut &&
                                                                                 touches && boxVolume(w.part.shape) > 0.002f * mainVolume));
        // 3. The simplest shape.
        w.part.shape = simplest(w.pts, o);
    }
    // 3b. Hollow pieces (a tipper's tray, a skip, a bin: one island of welded faces round an empty middle): their wrap is a lid
    // over the hollow, sticking out by the hollow's depth. Such a piece is filled on its own voxel grid and its solid voxels taken
    // as boxes, biggest first (hollowBoxes: a tray's floor and four walls), each shrunk onto the piece's corners inside it; step 4
    // merges back what it can.
    {
        std::vector<Work> cut;
        for (Work& w : work) {
            if (w.part.triangles < 12 || measureOut(w.part.shape, std::max(64, o.samples / 4)) <= o.maxError) {
                cut.push_back(std::move(w));
                continue;
            }
            std::vector<glm::vec3> local;
            std::vector<uint32_t> localIndices;
            std::unordered_map<uint32_t, uint32_t> at;
            for (const uint32_t t : islands[size_t(w.part.pieces[0])])
                for (int k = 0; k < 3; ++k) {
                    const uint32_t v = indices[t + uint32_t(k)];
                    auto [it, added] = at.emplace(v, uint32_t(local.size()));
                    if (added) local.push_back(points[v]);
                    localIndices.push_back(it->second);
                }
            std::vector<shapefit::Frustum> boxes = hollowBoxes(local, localIndices, o);
            if (boxes.size() < 2) {
                cut.push_back(std::move(w));
                continue;
            }
            const size_t share = w.part.triangles / boxes.size();
            for (size_t b = 0; b < boxes.size(); ++b) {
                Work c;
                c.part = w.part;
                c.part.triangles = share + (b == 0 ? w.part.triangles % boxes.size() : 0);
                c.part.shape = boxes[b];
                for (const glm::vec3& p : local)
                    if (boxes[b].sdf(p) <= 1e-4f) c.pts.push_back(p);
                if (c.pts.size() < 4) c.pts = boxCorners(boxes[b]);
                cut.push_back(std::move(c));
            }
        }
        work = std::move(cut);
    }
    // 4. Merge structure parts while the wrap round two sticks out no more than maxError; then down to maxParts.
    auto mergedOf = [&](const Work& a, const Work& b) {
        Work m;
        m.pts = a.pts;
        m.pts.insert(m.pts.end(), b.pts.begin(), b.pts.end());
        m.part.name = a.part.name;
        m.part.pieces = a.part.pieces;
        m.part.pieces.insert(m.part.pieces.end(), b.part.pieces.begin(), b.part.pieces.end());
        m.part.triangles = a.part.triangles + b.part.triangles;
        m.part.shape = simplest(m.pts, o);
        return m;
    };
    auto touching = [&](const Work& a, const Work& b, float within) {
        // their turned boxes' outer spheres, then any corner of one within `within` of the other's box
        const float reach = glm::length(a.part.shape.half) + glm::length(b.part.shape.half) + within;
        if (glm::length(a.part.shape.centre - b.part.shape.centre) > reach) return false;
        for (const glm::vec3& p : a.pts)
            if (b.part.shape.sdf(p) <= within) return true;
        for (const glm::vec3& p : b.pts)
            if (a.part.shape.sdf(p) <= within) return true;
        return false;
    };
    bool merged = true;
    while (merged) { // passes until one merges nothing
        merged = false;
        for (size_t i = 0; i < work.size(); ++i) {
            if (work[i].part.attachment) continue;
            for (size_t j = i + 1; j < work.size(); ++j) {
                if (work[j].part.attachment || !touching(work[i], work[j], o.maxError)) continue;
                Work m = mergedOf(work[i], work[j]);
                // Cheap first: the volume it adds spread over its surface (about how thick the added skin is).
                const float added = volumeOf(m.part.shape) - volumeOf(work[i].part.shape) - volumeOf(work[j].part.shape);
                const glm::vec3 h = m.part.shape.half;
                const float skin = added / std::max(1e-6f, 8.0f * (h.x * h.y + h.y * h.z + h.z * h.x));
                if (skin > o.maxError) continue;
                if (measureOut(m.part.shape, std::max(64, o.samples / 4)) > o.maxError) continue;
                work[i] = std::move(m);
                work.erase(work.begin() + std::ptrdiff_t(j));
                --j; // the next one now sits at j
                merged = true;
            }
        }
    }
    while (int(work.size()) > std::max(1, o.maxParts)) {
        // Past the part limit: the two structure parts whose wrap adds the least volume.
        float best = 1e30f;
        size_t bi = 0, bj = 0;
        for (size_t i = 0; i < work.size(); ++i)
            for (size_t j = i + 1; j < work.size(); ++j) {
                if (work[i].part.attachment || work[j].part.attachment) continue;
                // (their boxes' corners stand for them: the pairs are many)
                std::vector<glm::vec3> corners;
                for (const Work* w : {&work[i], &work[j]}) {
                    const glm::mat3 rot = glm::mat3_cast(w->part.shape.rotation);
                    for (int k = 0; k < 8; ++k)
                        corners.push_back(w->part.shape.centre + rot * (w->part.shape.half * glm::vec3((k & 1) ? 1.0f : -1.0f, (k & 2) ? 1.0f : -1.0f,
                                                                                                         (k & 4) ? 1.0f : -1.0f)));
                }
                const float add = boxVolume(boxAround(corners)) - boxVolume(work[i].part.shape) - boxVolume(work[j].part.shape);
                if (add < best) {
                    best = add;
                    bi = i;
                    bj = j;
                }
            }
        if (best >= 1e29f) break; // only attachments left
        work[bi] = mergedOf(work[bi], work[bj]);
        work.erase(work.begin() + std::ptrdiff_t(bj));
    }
    // 5. Measure every part.
    for (Work& w : work) {
        w.part.out = measureOut(w.part.shape, o.samples);
        float in = 0.0f;
        for (const glm::vec3& p : w.pts) in = std::max(in, w.part.shape.sdf(p));
        w.part.in = std::max(0.0f, in);
        r.worstOut = std::max(r.worstOut, w.part.out);
        r.worstIn = std::max(r.worstIn, w.part.in);
        r.attachments += w.part.attachment ? 1 : 0;
        (w.part.box() ? r.boxes : r.wraps) += 1;
        r.parts.push_back(std::move(w.part));
    }
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return r;
}

Result cookModel(const khy::ModelData& model, const Options& options) {
    std::vector<glm::vec3> pos;
    std::vector<uint32_t> idx;
    std::vector<std::string> names;
    for (const ModelMesh& mesh : model.meshes) { // skinned ones too, in their bind pose (a Synty vehicle's body is skinned to its wheels)
        const uint32_t base = uint32_t(pos.size());
        for (const ModelVertex& v : mesh.vertices) pos.push_back(v.position);
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            for (int k = 0; k < 3; ++k) idx.push_back(base + mesh.indices[i + size_t(k)]);
            names.push_back(mesh.name);
        }
    }
    return cook(pos, idx, names, options);
}

} // namespace khy::shapecook
