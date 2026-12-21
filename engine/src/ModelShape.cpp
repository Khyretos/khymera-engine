// See khy/ModelShape.h (task 133h).
#include "khy/ModelShape.h"

#include "khy/PlayBlocks.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

glm::vec3 modelCentreAt(const ModelData& d, float from, float to) {
    const glm::vec3 lo = d.boundsMin, hi = d.boundsMax;
    if (from > to) std::swap(from, to);
    const float h = hi.y - lo.y;
    const float y0 = lo.y + from * h, y1 = lo.y + to * h;
    glm::dvec3 sum(0.0);
    size_t n = 0;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (const ModelVertex& v : m.vertices) {
            if (v.position.y < y0 || v.position.y > y1) continue;
            sum += glm::dvec3(v.position);
            ++n;
        }
    }
    if (n == 0) return { (lo.x + hi.x) * 0.5f, (y0 + y1) * 0.5f, (lo.z + hi.z) * 0.5f };
    return glm::vec3(sum / double(n));
}

float modelWalkTop(const ModelData& d) {
    std::vector<std::pair<float, float>> faces; // height, area
    double total = 0.0;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const uint32_t a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2];
            if (a >= m.vertices.size() || b >= m.vertices.size() || c >= m.vertices.size()) continue;
            const glm::vec3 pa = m.vertices[a].position, pb = m.vertices[b].position, pc = m.vertices[c].position;
            const glm::vec3 n = glm::cross(pb - pa, pc - pa);
            const float twiceArea = glm::length(n);
            if (twiceArea <= 1e-12f || n.y < 0.7f * twiceArea) continue; // not facing up
            faces.emplace_back((pa.y + pb.y + pc.y) / 3.0f, twiceArea * 0.5f);
            total += double(twiceArea) * 0.5;
        }
    }
    if (faces.empty()) return d.boundsMax.y;
    std::sort(faces.begin(), faces.end());
    double below = 0.0;
    for (const auto& [y, area] : faces) {
        below += double(area);
        if (below >= total * 0.5) return y;
    }
    return faces.back().first;
}

namespace {
// Points along every triangle edge, `step` m apart: a low-poly grip has vertices only at its two
// ends, and a slice between them would look empty.
std::vector<glm::vec3> edgePoints(const ModelData& d, float step) {
    std::vector<glm::vec3> out;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
            for (int e = 0; e < 3; ++e) {
                const uint32_t ia = m.indices[i + static_cast<size_t>(e)], ib = m.indices[i + static_cast<size_t>((e + 1) % 3)];
                if (ia >= m.vertices.size() || ib >= m.vertices.size()) continue;
                const glm::vec3 pa = m.vertices[ia].position, pb = m.vertices[ib].position;
                const int n = std::clamp(static_cast<int>(glm::length(pb - pa) / step), 1, 256);
                for (int k = 0; k < n; ++k) out.push_back(pa + (pb - pa) * (static_cast<float>(k) / static_cast<float>(n)));
            }
    }
    return out;
}
} // namespace

int modelHandleEnd(const ModelData& d, int axis) {
    if (axis < 0 || axis > 2) return 0;
    const float len = d.boundsMax[axis] - d.boundsMin[axis];
    if (!(len > 1e-5f)) return 0;
    const std::vector<glm::vec3> points = edgePoints(d, len / 96.0f);
    return modelHandleEnd(points, axis);
}

int modelHandleEnd(const std::vector<glm::vec3>& points, int axis) {
    if (points.size() < 8 || axis < 0 || axis > 2) return 0;
    glm::vec3 mn(points.front()), mx(points.front());
    for (const glm::vec3& p : points) {
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    const float len = mx[axis] - mn[axis];
    if (!(len > 1e-5f)) return 0;
    // How far each slice along the length reaches out from the length's middle line.
    constexpr int kBins = 32;
    float reach[kBins];
    bool any[kBins] = {};
    std::fill(reach, reach + kBins, 0.0f);
    const glm::vec3 centre = (mn + mx) * 0.5f;
    for (const glm::vec3& p : points) {
        const int b = std::clamp(static_cast<int>((p[axis] - mn[axis]) / len * kBins), 0, kBins - 1);
        glm::vec3 off = p - centre;
        off[axis] = 0.0f;
        reach[b] = std::max(reach[b], glm::length(off));
        any[b] = true;
    }
    int widest = -1;
    std::vector<float> filled;
    for (int b = 0; b < kBins; ++b) {
        if (!any[b]) continue;
        filled.push_back(reach[b]);
        if (widest < 0 || reach[b] > reach[widest]) widest = b;
    }
    if (widest < 0 || filled.size() < 6) return 0;
    std::nth_element(filled.begin(), filled.begin() + static_cast<std::ptrdiff_t>(filled.size() / 2), filled.end());
    const float median = filled[filled.size() / 2];
    const float w = reach[widest];
    if (!(w >= 1.6f * median)) return 0; // no part clearly wider than the rest: can't tell
    // The wide part: every slice within 10% of the widest (a hammer's head is several slices).
    int first = widest, last = widest;
    for (int b = 0; b < kBins; ++b)
        if (any[b] && reach[b] >= 0.9f * w) {
            first = std::min(first, b);
            last = std::max(last, b);
        }
    const float u = (static_cast<float>(first + last) * 0.5f + 0.5f) / kBins;
    // A cross guard: a thin plate across the length, narrow slices on both sides of it (the grip on
    // one, the blade on the other). The hand holds the end it is nearer.
    constexpr int kSide = 3; // ~9% of the length
    const auto narrow = [&](int b) { return b >= 0 && b < kBins && any[b] && reach[b] < 0.5f * w; };
    if (last - first <= kSide && narrow(first - kSide) && narrow(last + kSide) && u > 0.06f && u < 0.94f) return u < 0.5f ? -1 : 1;
    // A head (a hammer's, an axe's, a torch's basket) at one end: the hand holds the other end.
    if (u <= 0.15f) return 1;
    if (u >= 0.85f) return -1;
    return 0;
}

HeldShape modelHeldShape(const ModelData& d, float grip, float lyingRatio) {
    HeldShape out;
    std::vector<glm::vec3> points;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (const ModelVertex& v : m.vertices) points.push_back(v.position);
    }
    const glm::vec3 size = d.boundsMax - d.boundsMin;
    const float g = std::clamp(grip, 0.0f, 1.0f);
    const LongAxis la = points.empty() ? LongAxis{} : findLongAxis(points);
    const bool lying = !points.empty() && std::fabs(la.axis.y) < 0.5f && la.length > lyingRatio * std::max(size.y, 1e-4f);
    // Which end the hand holds (task 202b): a sword's cross guard, or a head at one end, says it. A
    // Polytope sword stands point down in its file, and the hand held it by the blade.
    glm::vec3 up = lying ? la.axis : glm::vec3(0.0f, 1.0f, 0.0f);
    int a = 1;
    if (lying) a = std::fabs(up.x) > 0.5f ? 0 : 2;
    if (const int end = modelHandleEnd(d, a); end != 0) {
        up = glm::vec3(0.0f);
        up[a] = end < 0 ? 1.0f : -1.0f; // from the handle's end toward the other
    }
    if (up.y > 0.5f) { // as it stands: height is length (task 133h)
        const glm::vec3 handle = modelCentreAt(d, std::max(0.0f, g - 0.05f), std::min(1.0f, g + 0.05f));
        const glm::vec3 head = modelCentreAt(d, 0.9f, 1.0f);
        out.grip = glm::translate(glm::mat4(1.0f), glm::vec3(handle.x, d.boundsMin.y + g * size.y, handle.z));
        out.top = glm::vec3(head.x, d.boundsMax.y, head.z);
        out.head = head;
        out.length = size.y;
        return out;
    }
    // A turn that takes the long axis (handle -> head) to +y: a quarter turn about a level axis, or
    // half a turn about x for a piece standing on its head.
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    const glm::mat4 toUp = up.y < -0.5f ? glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f))
                                        : glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), glm::normalize(glm::cross(up, y))); // model -> upright
    const glm::mat4 fromUp = glm::transpose(toUp);                                     // upright -> model
    // Measured upright, as for a standing piece.
    glm::vec3 qlo(1e30f), qhi(-1e30f);
    std::vector<glm::vec3> q;
    q.reserve(points.size());
    for (const glm::vec3& p : points) {
        q.push_back(glm::vec3(toUp * glm::vec4(p, 1.0f)));
        qlo = glm::min(qlo, q.back());
        qhi = glm::max(qhi, q.back());
    }
    const float lo = qlo.y, hi = qhi.y, h = std::max(hi - lo, 1e-6f);
    auto centreAt = [&](float from, float to) {
        const float y0 = lo + from * h, y1 = lo + to * h;
        glm::dvec3 sum(0.0);
        size_t n = 0;
        for (const glm::vec3& p : q)
            if (p.y >= y0 && p.y <= y1) {
                sum += glm::dvec3(p);
                ++n;
            }
        // No vertex in the band: the (turned) box's middle there, as modelCentreAt does.
        return n ? glm::vec3(sum / double(n)) : glm::vec3((qlo.x + qhi.x) * 0.5f, (y0 + y1) * 0.5f, (qlo.z + qhi.z) * 0.5f);
    };
    const glm::vec3 handle = centreAt(std::max(0.0f, g - 0.05f), std::min(1.0f, g + 0.05f));
    const glm::vec3 head = centreAt(0.9f, 1.0f);
    out.grip = fromUp * glm::translate(glm::mat4(1.0f), glm::vec3(handle.x, lo + g * h, handle.z));
    out.top = glm::vec3(fromUp * glm::vec4(head.x, hi, head.z, 1.0f));
    out.head = glm::vec3(fromUp * glm::vec4(head, 1.0f));
    out.up = up;
    out.length = h;
    out.turned = true;
    return out;
}

glm::mat4 bladeFacedGrip(const ModelData& item, const glm::mat4& grip, float flatRatio) {
    const glm::vec3 handle(grip[3]);
    const glm::vec3 y = glm::normalize(glm::vec3(grip[1]));
    // The blade: the part well past the hand.
    std::vector<glm::vec3> blade;
    float reach = 0.0f;
    for (const ModelMesh& m : item.meshes)
        if (!m.skinned)
            for (const ModelVertex& v : m.vertices) reach = std::max(reach, glm::dot(v.position - handle, y));
    if (!(reach > 1e-4f)) return grip;
    for (const ModelMesh& m : item.meshes)
        if (!m.skinned)
            for (const ModelVertex& v : m.vertices)
                if (glm::dot(v.position - handle, y) > 0.3f * reach) blade.push_back(v.position - handle);
    if (blade.size() < 4) return grip;
    // Two directions across the length; try a few turns between them for the thinnest spread.
    glm::vec3 a = glm::cross(y, glm::vec3(1.0f, 0.0f, 0.0f));
    if (glm::dot(a, a) < 1e-6f) a = glm::cross(y, glm::vec3(0.0f, 0.0f, 1.0f));
    a = glm::normalize(a);
    const glm::vec3 b = glm::cross(y, a);
    float thinnest = 1e30f, widest = 0.0f;
    glm::vec3 thin = glm::vec3(grip[2]);
    for (int k = 0; k < 36; ++k) {
        const float t = glm::pi<float>() * static_cast<float>(k) / 36.0f;
        const glm::vec3 dir = a * std::cos(t) + b * std::sin(t);
        float lo = 1e30f, hi = -1e30f;
        for (const glm::vec3& p : blade) {
            const float q = glm::dot(p, dir);
            lo = std::min(lo, q);
            hi = std::max(hi, q);
        }
        const float spread = hi - lo;
        widest = std::max(widest, spread);
        if (spread < thinnest) {
            thinnest = spread;
            thin = dir;
        }
    }
    if (!(widest >= flatRatio * std::max(thinnest, 1e-5f))) return grip; // round (a hammer's shaft, a staff): as it was
    if (glm::dot(thin, glm::vec3(grip[2])) < 0.0f) thin = -thin; // the nearer of the two faces: the smallest turn
    glm::mat4 out(1.0f);
    out[0] = glm::vec4(glm::cross(y, thin), 0.0f);
    out[1] = glm::vec4(y, 0.0f);
    out[2] = glm::vec4(thin, 0.0f);
    out[3] = glm::vec4(handle, 1.0f);
    return out;
}

namespace {
// Union-find over vertex numbers, with path halving.
struct Islands {
    std::vector<uint32_t> parent;
    explicit Islands(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0u); }
    uint32_t find(uint32_t a) {
        while (parent[a] != a) a = parent[a] = parent[parent[a]];
        return a;
    }
    void join(uint32_t a, uint32_t b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[std::max(a, b)] = std::min(a, b);
    }
};
} // namespace

HeldTrim modelHeldTrim(const ModelData& d, float widen) {
    HeldTrim out;
    // Every static vertex gets one number across the meshes.
    std::vector<size_t> first(d.meshes.size(), 0);
    size_t n = 0;
    for (size_t m = 0; m < d.meshes.size(); ++m) {
        first[m] = n;
        if (!d.meshes[m].skinned) n += d.meshes[m].vertices.size();
    }
    if (n == 0 || n >= UINT32_MAX) return out;
    Islands isl(n);
    // Vertices at the same place (to 0.1 mm) are one: a hard edge splits them in the file.
    std::unordered_map<uint64_t, uint32_t> at;
    at.reserve(n);
    auto key = [](const glm::vec3& p) {
        auto q = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 10000.0f)) & 0x1FFFFF); };
        return q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
    };
    for (size_t m = 0; m < d.meshes.size(); ++m) {
        const ModelMesh& mesh = d.meshes[m];
        if (mesh.skinned) continue;
        for (size_t v = 0; v < mesh.vertices.size(); ++v) {
            const auto id = static_cast<uint32_t>(first[m] + v);
            const auto [it, added] = at.emplace(key(mesh.vertices[v].position), id);
            if (!added) isl.join(it->second, id);
        }
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const uint32_t a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size()) continue;
            isl.join(static_cast<uint32_t>(first[m] + a), static_cast<uint32_t>(first[m] + b));
            isl.join(static_cast<uint32_t>(first[m] + a), static_cast<uint32_t>(first[m] + c));
        }
    }
    auto pos = [&](size_t m, uint32_t v) { return d.meshes[m].vertices[v].position; };
    // Islands, and the one with the highest vertex (the head).
    std::unordered_map<uint32_t, size_t> islandOf;
    uint32_t top = 0;
    float topY = -1e30f;
    for (size_t m = 0; m < d.meshes.size(); ++m) {
        if (d.meshes[m].skinned) continue;
        for (uint32_t v = 0; v < d.meshes[m].vertices.size(); ++v) {
            const uint32_t r = isl.find(static_cast<uint32_t>(first[m] + v));
            islandOf.emplace(r, islandOf.size());
            if (pos(m, v).y > topY) {
                topY = pos(m, v).y;
                top = r;
            }
        }
    }
    out.islands = islandOf.size();
    if (out.islands < 2) return out;
    // A piece lying on its side (khy::modelHeldShape turns it) has no upright column: left whole.
    if (modelHeldShape(d, 0.3f).turned) return out;
    // The head: the middle of the top island's vertices in the top tenth of the piece.
    const float h = std::max(d.boundsMax.y - d.boundsMin.y, 1e-6f);
    const float y0 = d.boundsMax.y - 0.1f * h;
    auto eachVertex = [&](auto&& fn) {
        for (size_t m = 0; m < d.meshes.size(); ++m) {
            if (d.meshes[m].skinned) continue;
            for (uint32_t v = 0; v < d.meshes[m].vertices.size(); ++v) fn(pos(m, v), isl.find(static_cast<uint32_t>(first[m] + v)));
        }
    };
    glm::dvec3 headSum(0.0);
    size_t headCount = 0;
    float topLo = 1e30f;
    eachVertex([&](const glm::vec3& p, uint32_t r) {
        if (r != top) return;
        topLo = std::min(topLo, p.y);
        if (p.y >= y0) {
            headSum += glm::dvec3(p);
            ++headCount;
        }
    });
    if (headCount == 0) return out;
    const glm::vec3 head(headSum / double(headCount));
    // The torch's axis: from the head down to the foot of the top island when that island is the
    // whole torch (basket and stick in one: the axis follows a wall torch's lean), else straight down.
    glm::vec3 axis(0.0f, 1.0f, 0.0f);
    if (topY - topLo >= 0.3f * h) {
        const float foot = topLo + 0.1f * (topY - topLo);
        glm::dvec3 footSum(0.0);
        size_t footCount = 0;
        eachVertex([&](const glm::vec3& p, uint32_t r) {
            if (r == top && p.y <= foot) {
                footSum += glm::dvec3(p);
                ++footCount;
            }
        });
        const glm::vec3 along = head - glm::vec3(footSum / double(std::max<size_t>(footCount, 1)));
        if (footCount > 0 && glm::length(along) > 1e-4f && along.y > 0.0f) axis = glm::normalize(along);
    }
    auto offAxis = [&](const glm::vec3& p) {
        const glm::vec3 r = p - head;
        return glm::length(r - axis * glm::dot(r, axis));
    };
    // The column: as wide as the head (its widest vertex off the axis), x widen.
    float radius = 0.0f;
    eachVertex([&](const glm::vec3& p, uint32_t r) {
        if (r == top && p.y >= y0) radius = std::max(radius, offAxis(p));
    });
    radius = std::max(0.03f, radius * std::max(1.0f, widen));
    // An island stays when its middle is in the column: the stick, rings round it. A bracket arm
    // that reaches the stick has its middle halfway to the wall; the wall plate is all outside.
    std::vector<glm::dvec3> centre(islandOf.size(), glm::dvec3(0.0));
    std::vector<size_t> verts(islandOf.size(), 0);
    eachVertex([&](const glm::vec3& p, uint32_t r) {
        const size_t i = islandOf[r];
        centre[i] += glm::dvec3(p);
        ++verts[i];
    });
    std::vector<char> keep(islandOf.size(), 0);
    for (size_t i = 0; i < keep.size(); ++i)
        keep[i] = verts[i] > 0 && offAxis(glm::vec3(centre[i] / double(verts[i]))) <= radius ? 1 : 0;
    keep[islandOf[top]] = 1;
    out.islandsDropped = static_cast<size_t>(std::count(keep.begin(), keep.end(), 0));
    if (out.islandsDropped == 0) return out;
    // The carried part: the same meshes with the dropped islands' triangles left out.
    out.model = d;
    glm::vec3 lo(1e30f), hi(-1e30f);
    glm::dvec3 dropped(0.0);
    size_t droppedVerts = 0;
    for (size_t m = 0; m < out.model.meshes.size(); ++m) {
        ModelMesh& mesh = out.model.meshes[m];
        if (mesh.skinned) continue;
        std::vector<uint32_t> kept;
        kept.reserve(mesh.indices.size());
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const uint32_t a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size()) continue;
            const bool stays = keep[islandOf[isl.find(static_cast<uint32_t>(first[m] + a))]] != 0;
            for (const uint32_t v : { a, b, c }) {
                const glm::vec3 p = mesh.vertices[v].position;
                if (stays) {
                    lo = glm::min(lo, p);
                    hi = glm::max(hi, p);
                } else {
                    dropped += glm::dvec3(p);
                    ++droppedVerts;
                }
            }
            if (stays) kept.insert(kept.end(), { a, b, c });
            else ++out.trianglesDropped;
        }
        // Only the vertices the kept triangles use (khy::modelCentreAt reads every vertex).
        std::vector<uint32_t> remap(mesh.vertices.size(), UINT32_MAX);
        std::vector<ModelVertex> vertsHere;
        for (uint32_t& i : kept) {
            if (remap[i] == UINT32_MAX) {
                remap[i] = static_cast<uint32_t>(vertsHere.size());
                vertsHere.push_back(mesh.vertices[i]);
            }
            i = remap[i];
        }
        for (ModelMorphTarget& t : mesh.morphs) {
            ModelMorphTarget kt;
            kt.name = t.name;
            std::vector<std::pair<uint32_t, size_t>> order; // new vertex, entry
            for (size_t e = 0; e < t.vertices.size(); ++e)
                if (t.vertices[e] < remap.size() && remap[t.vertices[e]] != UINT32_MAX) order.emplace_back(remap[t.vertices[e]], e);
            std::sort(order.begin(), order.end());
            for (const auto& [v, e] : order) {
                kt.vertices.push_back(v);
                kt.positions.push_back(e < t.positions.size() ? t.positions[e] : glm::vec3(0.0f));
                if (!t.normals.empty()) kt.normals.push_back(e < t.normals.size() ? t.normals[e] : glm::vec3(0.0f));
            }
            t = std::move(kt);
        }
        mesh.vertices = std::move(vertsHere);
        mesh.indices = std::move(kept);
    }
    if (lo.x > hi.x) return HeldTrim{}; // nothing left (cannot happen: the top island stays)
    // A mesh that was all bracket goes (an empty mesh is nothing to draw).
    out.model.meshes.erase(std::remove_if(out.model.meshes.begin(), out.model.meshes.end(),
                                          [](const ModelMesh& m) { return !m.skinned && m.indices.empty(); }),
                           out.model.meshes.end());
    out.model.boundsMin = lo;
    out.model.boundsMax = hi;
    out.droppedCentre = droppedVerts ? glm::vec3(dropped / double(droppedVerts)) : glm::vec3(0.0f);
    out.trimmed = true;
    return out;
}

} // namespace khy

namespace khy {
namespace {
// The eigenvectors of a symmetric 3x3 matrix (Jacobi rotations), as columns, with their eigenvalues.
void symmetricEigen(glm::dmat3 a, glm::dmat3& vectors, glm::dvec3& values) {
    vectors = glm::dmat3(1.0);
    for (int sweep = 0; sweep < 24; ++sweep) {
        const double off = a[1][0] * a[1][0] + a[2][0] * a[2][0] + a[2][1] * a[2][1];
        if (off < 1e-18) break;
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(a[q][p]) < 1e-15) continue;
                const double theta = (a[q][q] - a[p][p]) / (2.0 * a[q][p]);
                const double t = (theta >= 0.0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
                glm::dmat3 j(1.0);
                j[p][p] = c;
                j[q][q] = c;
                j[q][p] = s;
                j[p][q] = -s;
                a = glm::transpose(j) * a * j;
                vectors = vectors * j;
            }
    }
    values = glm::dvec3(a[0][0], a[1][1], a[2][2]);
}
} // namespace

std::vector<ModelIsland> modelIslands(const ModelData& d) {
    std::vector<ModelIsland> out;
    std::vector<size_t> first(d.meshes.size(), 0);
    size_t n = 0;
    for (size_t m = 0; m < d.meshes.size(); ++m) {
        first[m] = n;
        if (!d.meshes[m].skinned) n += d.meshes[m].vertices.size();
    }
    if (n == 0 || n >= UINT32_MAX) return out;
    Islands isl(n);
    std::unordered_map<uint64_t, uint32_t> at;
    at.reserve(n);
    auto key = [](const glm::vec3& p) {
        auto q = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 10000.0f)) & 0x1FFFFF); };
        return q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
    };
    for (size_t m = 0; m < d.meshes.size(); ++m) {
        const ModelMesh& mesh = d.meshes[m];
        if (mesh.skinned) continue;
        for (size_t v = 0; v < mesh.vertices.size(); ++v) {
            const auto id = static_cast<uint32_t>(first[m] + v);
            const auto [it, added] = at.emplace(key(mesh.vertices[v].position), id);
            if (!added) isl.join(it->second, id);
        }
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const uint32_t a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size()) continue;
            isl.join(static_cast<uint32_t>(first[m] + a), static_cast<uint32_t>(first[m] + b));
            isl.join(static_cast<uint32_t>(first[m] + a), static_cast<uint32_t>(first[m] + c));
        }
    }
    std::unordered_map<uint32_t, size_t> islandOf;
    std::vector<std::vector<glm::vec3>> points;
    std::vector<glm::dvec2> uvSum;
    std::vector<size_t> uvCount;
    for (size_t m = 0; m < d.meshes.size(); ++m) {
        const ModelMesh& mesh = d.meshes[m];
        if (mesh.skinned) continue;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const uint32_t a = mesh.indices[i];
            if (a >= mesh.vertices.size() || mesh.indices[i + 1] >= mesh.vertices.size() || mesh.indices[i + 2] >= mesh.vertices.size()) continue;
            const uint32_t r = isl.find(static_cast<uint32_t>(first[m] + a));
            const auto [it, added] = islandOf.emplace(r, out.size());
            if (added) {
                out.emplace_back();
                points.emplace_back();
                uvSum.emplace_back(0.0);
                uvCount.push_back(0);
            }
            const size_t k = it->second;
            out[k].triangles.emplace_back(static_cast<uint32_t>(m), static_cast<uint32_t>(i));
            for (int c = 0; c < 3; ++c) {
                const ModelVertex& v = mesh.vertices[mesh.indices[i + size_t(c)]];
                points[k].push_back(v.position);
                uvSum[k] += glm::dvec2(v.uv);
                ++uvCount[k];
            }
        }
    }
    for (size_t k = 0; k < out.size(); ++k) {
        ModelIsland& o = out[k];
        const std::vector<glm::vec3>& p = points[k];
        o.boundsMin = glm::vec3(1e30f);
        o.boundsMax = glm::vec3(-1e30f);
        glm::dvec3 mean(0.0);
        for (const glm::vec3& q : p) {
            o.boundsMin = glm::min(o.boundsMin, q);
            o.boundsMax = glm::max(o.boundsMax, q);
            mean += glm::dvec3(q);
        }
        mean /= double(std::max<size_t>(1, p.size()));
        o.uv = uvCount[k] ? glm::vec2(uvSum[k] / double(uvCount[k])) : glm::vec2(0.0f);
        glm::dmat3 cov(0.0);
        for (const glm::vec3& q : p) {
            const glm::dvec3 e = glm::dvec3(q) - mean;
            cov += glm::outerProduct(e, e);
        }
        glm::dmat3 vec;
        glm::dvec3 val;
        symmetricEigen(cov, vec, val);
        // The box along a set of axes: its middle and half sizes; the smaller of the spread's axes and the model's own.
        auto fit = [&](const glm::mat3& axes, glm::vec3& centre, glm::vec3& half) {
            glm::vec3 lo(1e30f), hi(-1e30f);
            for (const glm::vec3& q : p) {
                const glm::vec3 l(glm::dot(q, axes[0]), glm::dot(q, axes[1]), glm::dot(q, axes[2]));
                lo = glm::min(lo, l);
                hi = glm::max(hi, l);
            }
            half = 0.5f * (hi - lo);
            const glm::vec3 mid = 0.5f * (hi + lo);
            centre = axes[0] * mid.x + axes[1] * mid.y + axes[2] * mid.z;
            return half.x * half.y * half.z;
        };
        glm::mat3 spread{ glm::vec3(vec[0]), glm::vec3(vec[1]), glm::vec3(vec[2]) };
        for (int c = 0; c < 3; ++c) spread[c] = glm::normalize(spread[c]);
        if (glm::dot(glm::cross(spread[0], spread[1]), spread[2]) < 0.0f) spread[2] = -spread[2];
        glm::vec3 c1(0.0f), h1(0.0f), c2(0.0f), h2(0.0f);
        const float v1 = fit(spread, c1, h1);
        const float v2 = fit(glm::mat3(1.0f), c2, h2);
        glm::mat3 axes = v2 <= v1 * 1.02f ? glm::mat3(1.0f) : spread; // a square-on piece keeps the model's axes
        glm::vec3 centre = v2 <= v1 * 1.02f ? c2 : c1, half = v2 <= v1 * 1.02f ? h2 : h1;
        // Longest first, right-handed.
        int order[3] = { 0, 1, 2 };
        const auto longer = [&](int a, int b) { if (half[order[a]] < half[order[b]]) std::swap(order[a], order[b]); };
        longer(0, 1);
        longer(1, 2);
        longer(0, 1);
        glm::mat3 sorted(axes[order[0]], axes[order[1]], axes[order[2]]);
        if (glm::dot(glm::cross(sorted[0], sorted[1]), sorted[2]) < 0.0f) sorted[2] = -sorted[2];
        o.axes = sorted;
        o.half = glm::vec3(half[order[0]], half[order[1]], half[order[2]]);
        o.centre = centre;
    }
    return out;
}

} // namespace khy
