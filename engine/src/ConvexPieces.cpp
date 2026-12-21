// See khy/ConvexPieces.h.
#include "khy/ConvexPieces.h"

#include <algorithm>
#include <unordered_set>

namespace khy {

std::vector<std::vector<glm::vec3>> convexPieces(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, int maxPieces) {
    struct Piece {
        std::vector<uint32_t> tris; // triangle numbers
        glm::vec3 lo{0.0f}, hi{0.0f};
    };
    const size_t triCount = indices.size() / 3;
    auto centre = [&](uint32_t t) { return (points[indices[t * 3]] + points[indices[t * 3 + 1]] + points[indices[t * 3 + 2]]) / 3.0f; };
    auto bound = [&](Piece& p) {
        p.lo = glm::vec3(1e30f);
        p.hi = glm::vec3(-1e30f);
        for (uint32_t t : p.tris)
            for (int k = 0; k < 3; ++k) {
                p.lo = glm::min(p.lo, points[indices[t * 3 + uint32_t(k)]]);
                p.hi = glm::max(p.hi, points[indices[t * 3 + uint32_t(k)]]);
            }
    };
    std::vector<Piece> pieces(1);
    for (uint32_t t = 0; t < triCount; ++t) pieces[0].tris.push_back(t);
    if (triCount == 0) return {};
    bound(pieces[0]);
    while (static_cast<int>(pieces.size()) < std::max(1, maxPieces)) {
        // The biggest piece (by its box's volume, plus its longest side so flat pieces still get cut).
        size_t big = 0;
        float bigSize = -1.0f;
        for (size_t i = 0; i < pieces.size(); ++i) {
            const glm::vec3 e = pieces[i].hi - pieces[i].lo;
            const float s = e.x * e.y * e.z + 1e-3f * std::max({ e.x, e.y, e.z });
            if (pieces[i].tris.size() >= 2 && s > bigSize) {
                bigSize = s;
                big = i;
            }
        }
        if (bigSize < 0.0f) break;
        Piece& p = pieces[big];
        glm::vec3 clo(1e30f), chi(-1e30f);
        for (uint32_t t : p.tris) {
            clo = glm::min(clo, centre(t));
            chi = glm::max(chi, centre(t));
        }
        const glm::vec3 e = chi - clo;
        const int axis = e.x >= e.y && e.x >= e.z ? 0 : (e.y >= e.z ? 1 : 2);
        if (e[axis] <= 1e-6f) break;
        std::vector<uint32_t> tris = std::move(p.tris);
        std::nth_element(tris.begin(), tris.begin() + static_cast<std::ptrdiff_t>(tris.size() / 2), tris.end(),
                         [&](uint32_t a, uint32_t b) { return centre(a)[axis] < centre(b)[axis]; });
        Piece a, b;
        a.tris.assign(tris.begin(), tris.begin() + static_cast<std::ptrdiff_t>(tris.size() / 2));
        b.tris.assign(tris.begin() + static_cast<std::ptrdiff_t>(tris.size() / 2), tris.end());
        bound(a);
        bound(b);
        pieces[big] = std::move(a);
        pieces.push_back(std::move(b));
    }
    std::vector<std::vector<glm::vec3>> out;
    for (const Piece& p : pieces) {
        std::unordered_set<uint32_t> seen;
        std::vector<glm::vec3> pts;
        for (uint32_t t : p.tris)
            for (int k = 0; k < 3; ++k)
                if (seen.insert(indices[t * 3 + uint32_t(k)]).second) pts.push_back(points[indices[t * 3 + uint32_t(k)]]);
        // A flat piece (one side of a thin wall whose other side went to the next piece) gets 1 cm of thickness: a hull
        // needs volume.
        const glm::vec3 e = p.hi - p.lo;
        const int thin = e.x <= e.y && e.x <= e.z ? 0 : (e.y <= e.z ? 1 : 2);
        if (e[thin] < 0.01f) {
            const size_t n = pts.size();
            glm::vec3 off(0.0f);
            off[thin] = 0.005f;
            for (size_t k = 0; k < n; ++k) {
                pts.push_back(pts[k] + off);
                pts[k] -= off;
            }
        }
        if (pts.size() >= 4) out.push_back(std::move(pts));
    }
    return out;
}

} // namespace khy
