// The breaking waves' own surface (G370): see khy/SurfBreakers.h.
#include "khy/SurfBreakers.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {
// 0..1 from integers (the spray's randomness: the same frame gives the same puffs).
float hash01(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return float(x >> 40) / float(1ULL << 24);
}
} // namespace

SurfBreakerStats buildSurfBreakers(const SurfWaves& waves, double t, const glm::vec3& camera, const SurfBreakerSettings& set,
                                   std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    vertices.clear();
    indices.clear();
    SurfBreakerStats stats;
    const SurfBreak& b = waves.spot().brk;
    const glm::vec2 dir = waves.travel(), across = waves.across();
    const glm::vec2 cam(camera.x, camera.z);
    const glm::vec2 camLocal(glm::dot(cam - b.origin, dir), glm::dot(cam - b.origin, across));
    const float radius = std::max(10.0f, set.radius);
    const int rowsP = std::max(6, set.profileRows), rowsC = std::max(2, set.curlRows);
    const int rows = rowsP + rowsC;
    const float back = 0.6f * b.width;
    // Across the wave: from well behind the crest (where the back slope has run out) to past the face's trough.
    const float u0 = -1.9f * back, u1 = 0.75f * b.width;
    std::vector<SurfCrest> crests;
    waves.crests(t, crests);
    std::vector<glm::vec2> section(static_cast<size_t>(rows)); // (u, y) per row
    std::vector<float> foamRow(static_cast<size_t>(rows));
    for (const SurfCrest& c : crests) {
        const float crestAt = b.startDistance + c.travelled;
        if (std::abs(crestAt - camLocal.x) > radius + b.width) continue;
        // Along the crest: its whole length (the far side of the peak fades over half the shoulder), cut to the
        // part within the radius.
        float s0 = -float(b.peelSide) * (0.5f * b.shoulder + 10.0f), s1 = float(b.peelSide) * (b.crestLength + 25.0f);
        if (s0 > s1) std::swap(s0, s1);
        const float reach = std::sqrt(std::max(0.0f, (radius + b.width) * (radius + b.width) - (crestAt - camLocal.x) * (crestAt - camLocal.x)));
        s0 = std::max(s0, camLocal.y - reach);
        s1 = std::min(s1, camLocal.y + reach);
        if (s1 - s0 < set.column) continue;
        const int columns = int(std::ceil((s1 - s0) / set.column)) + 1;
        const uint32_t first = uint32_t(vertices.size());
        int made = 0;
        for (int k = 0; k < columns; ++k) {
            const float side = s0 + (s1 - s0) * float(k) / float(columns - 1);
            float stage = 0.0f, lip = 0.0f;
            waves.crestProfile(c, crestAt, side, t, &stage, nullptr, &lip);
            // The profile across, back to front, and where its top is.
            int topRow = 0;
            for (int r = 0; r < rowsP; ++r) {
                const float u = u0 + (u1 - u0) * float(r) / float(rowsP - 1);
                section[size_t(r)] = glm::vec2(u, waves.crestProfile(c, crestAt + u, side, t));
                if (section[size_t(r)].y > section[size_t(topRow)].y) topRow = r;
            }
            // Where the profile runs out it would lie on the sea's own surface and fight it for the same pixels: tuck
            // the fringe a little under the sea, which then covers it.
            for (int r = 0; r < rowsP; ++r) section[size_t(r)].y -= 0.08f * std::clamp(1.0f - section[size_t(r)].y / 0.3f, 0.0f, 1.0f);
            const glm::vec2 crestTop = section[size_t(topRow)];
            const float h = std::max(0.0f, crestTop.y);
            // Under a thrown lip the face turns into a wall: the front is pulled in towards the top.
            for (int r = topRow + 1; r < rowsP; ++r) section[size_t(r)].x = crestTop.x + (section[size_t(r)].x - crestTop.x) * (1.0f - b.faceWall * lip);
            // The lip: thrown forward off the top and falling as it goes, like water leaving a ledge (forward fast at
            // first, then mostly down), out to lipCurl x 2 x the height for a full throw, down to a quarter of the
            // height above the trough. Its points sit on the sheet; the sheet has no thickness, so its edge is thin.
            const float throwOut = 2.0f * b.lipCurl * h * lip, drop = 0.75f * h * lip;
            for (int r = 0; r < rowsC; ++r) {
                const float s = float(r + 1) / float(rowsC);
                section[khy::toIndex(rowsP + r)] = crestTop + glm::vec2(throwOut * (1.0f - (1.0f - s) * (1.0f - s)), -drop * s * s);
            }
            // Foam: whitewater where it has broken (most just behind the peel, thinning as the bore rolls on), spray
            // white at the lip's edge.
            const float broken = stage > 1.0f ? std::clamp(1.2f - 0.25f * (stage - 1.0f), 0.35f, 1.0f) : 0.0f;
            for (int r = 0; r < rows; ++r) {
                float f = broken;
                if (r < rowsP) {
                    const float u = section[size_t(r)].x - crestTop.x;
                    f *= std::clamp(1.0f + u / back, 0.0f, 1.0f); // the bore's foam is on its front and top, not far down its back
                } else {
                    f = std::max(f, 0.6f * lip * float(r - rowsP + 1) / float(rowsC));
                }
                foamRow[size_t(r)] = f;
            }
            const glm::vec2 base = b.origin + dir * crestAt + across * side;
            for (int r = 0; r < rows; ++r) {
                const glm::vec2 xz = base + dir * section[size_t(r)].x;
                Vertex v{};
                v.position = glm::vec3(xz.x, section[size_t(r)].y, xz.y);
                v.color = glm::vec3(set.column, foamRow[size_t(r)], -1.0f); // r: cell size (wave fade), g: foam, b: breaker mode
                v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                v.uv = glm::vec2(0.0f);
                vertices.push_back(v);
            }
            ++made;
        }
        if (made < 2) {
            vertices.resize(first);
            continue;
        }
        // Normals from the neighbours (across the wave and along the crest), then the triangles.
        auto at = [&](int k, int r) -> Vertex& { return vertices[first + size_t(k) * size_t(rows) + size_t(r)]; };
        for (int k = 0; k < made; ++k)
            for (int r = 0; r < rows; ++r) {
                const glm::vec3 ar = at(k, std::min(r + 1, rows - 1)).position - at(k, std::max(r - 1, 0)).position;
                const glm::vec3 ak = at(std::min(k + 1, made - 1), r).position - at(std::max(k - 1, 0), r).position;
                glm::vec3 n = glm::cross(ar, ak) * float(b.peelSide);
                // The cross product's sign depends on which way the crest's columns run: keep the sheet's top side up
                // on the back slope (the first rows).
                if (r < rowsP && n.y < 0.0f) n = -n;
                const float len = glm::length(n);
                at(k, r).normal = len > 1e-6f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
            }
        // The lip's sheet: its normal carries on from the crest's (out and over), so it is lit from above like water.
        for (int k = 0; k < made; ++k)
            for (int r = rowsP; r < rows; ++r)
                if (glm::dot(at(k, r).normal, at(k, rowsP - 1).normal) < -0.2f) at(k, r).normal = -at(k, r).normal;
        for (int k = 0; k + 1 < made; ++k)
            for (int r = 0; r + 1 < rows; ++r) {
                if (r == rowsP - 1) { // the face's last row to the lip's first: the lip starts at the top, not the trough
                    continue;
                }
                const uint32_t a0 = first + uint32_t(k * rows + r), a1 = a0 + 1, b0 = a0 + uint32_t(rows), b1 = b0 + 1;
                indices.insert(indices.end(), { a0, b0, a1, a1, b0, b1 });
            }
        // The lip hangs from the top row of each column.
        for (int k = 0; k + 1 < made; ++k) {
            // top row index of a column = the highest profile row; recover it as the profile row nearest the lip's first point
            int topA = 0, topB = 0;
            float bestA = 1e9f, bestB = 1e9f;
            for (int r = 0; r < rowsP; ++r) {
                const float da = glm::length(at(k, r).position - at(k, rowsP).position), db = glm::length(at(k + 1, r).position - at(k + 1, rowsP).position);
                if (da < bestA) { bestA = da; topA = r; }
                if (db < bestB) { bestB = db; topB = r; }
            }
            const uint32_t a0 = first + uint32_t(k * rows + topA), b0 = first + uint32_t((k + 1) * rows + topB);
            const uint32_t a1 = first + uint32_t(k * rows + rowsP), b1 = first + uint32_t((k + 1) * rows + rowsP);
            indices.insert(indices.end(), { a0, b0, a1, a1, b0, b1 });
        }
        ++stats.crests;
        stats.columns += made;
    }
    stats.vertices = vertices.size();
    stats.triangles = indices.size() / 3;
    return stats;
}

void surfSpray(const SurfWaves& waves, double t, float dt, const glm::vec3& camera, const SurfBreakerSettings& set,
               std::vector<SurfSpray>& out) {
    out.clear();
    const SurfBreak& b = waves.spot().brk;
    if (b.spray <= 0.0f || dt <= 0.0f || set.sprayPerSecond <= 0) return;
    const glm::vec2 dir = waves.travel(), across = waves.across();
    const glm::vec2 cam(camera.x, camera.z);
    const glm::vec2 camLocal(glm::dot(cam - b.origin, dir), glm::dot(cam - b.origin, across));
    const float radius = std::max(10.0f, set.radius);
    const size_t budget = size_t(std::ceil(float(set.sprayPerSecond) * dt));
    const uint64_t frame = uint64_t(int64_t(std::floor(t * 240.0)));
    std::vector<SurfCrest> crests;
    waves.crests(t, crests);
    for (const SurfCrest& c : crests) {
        const float crestAt = b.startDistance + c.travelled;
        if (std::abs(crestAt - camLocal.x) > radius) continue;
        float s0 = -float(b.peelSide) * 0.5f * b.shoulder, s1 = float(b.peelSide) * b.crestLength;
        if (s0 > s1) std::swap(s0, s1);
        const float reach = std::sqrt(std::max(0.0f, radius * radius - (crestAt - camLocal.x) * (crestAt - camLocal.x)));
        s0 = std::max(s0, camLocal.y - reach);
        s1 = std::min(s1, camLocal.y + reach);
        const float step = 2.0f * std::max(0.5f, set.column);
        for (int sideStep = 0; s0 + float(sideStep) * step <= s1 && out.size() < budget; ++sideStep) {
            const float side = s0 + float(sideStep) * step;
            float stage = 0.0f, lip = 0.0f;
            const float h = waves.crestProfile(c, crestAt, side, t, &stage, nullptr, &lip);
            // Off the lip as it throws (a fine mist off its edge), and a burst where it lands (the first 0.6 s after
            // it breaks there: the stage runs from 1 to 1.6).
            const float throwing = lip * 0.35f;
            const float landing = stage > 1.0f && stage < 1.6f ? 1.0f - std::abs(stage - 1.25f) / 0.35f : 0.0f;
            const float rate = b.spray * (throwing + 2.5f * std::max(0.0f, landing)) * std::max(0.3f, h) * 20.0f; // puffs a second per step along the crest
            const uint64_t key = (uint64_t(c.index) * 1315423911ULL) ^ (uint64_t(int64_t(side * 4.0f)) << 20) ^ frame;
            const float want = rate * dt;
            int n = int(want) + (hash01(key) < want - std::floor(want) ? 1 : 0);
            for (int i = 0; i < n && out.size() < budget; ++i) {
                const float r1 = hash01(key + 7919ULL * uint64_t(i + 1)), r2 = hash01(key ^ (0x9e3779b97f4a7c15ULL + uint64_t(i)));
                const float lipOut = 2.0f * b.lipCurl * h * lip; // the lip's edge is this far ahead of the top
                const float forward = landing > 0.0f ? lipOut + 0.6f * h : lipOut;
                const glm::vec2 xz = b.origin + dir * (crestAt + forward) + across * (side + (r1 - 0.5f) * step);
                SurfSpray p;
                p.position = glm::vec3(xz.x, landing > 0.0f ? 0.3f * h : h * (1.0f - 0.3f * lip), xz.y);
                const float up = landing > 0.0f ? 2.0f + 3.0f * h * r2 : 0.8f + 1.5f * r2;
                const glm::vec2 v = dir * (b.speed * (landing > 0.0f ? 0.5f : 0.9f)) + across * ((r2 - 0.5f) * 1.5f);
                p.velocity = glm::vec3(v.x, up, v.y);
                p.radius = landing > 0.0f ? 0.5f + 0.6f * r1 : 0.25f + 0.25f * r1;
                out.push_back(p);
            }
        }
    }
}

} // namespace khy
