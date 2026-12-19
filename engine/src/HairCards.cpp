#include "khy/HairCards.h"

#include "khy/HairStrands.h"
#include "khy/Mesh.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy {

namespace {

float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// Some direction square to t.
glm::vec3 squareTo(const glm::vec3& t) {
    const glm::vec3 c = std::fabs(t.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    return glm::normalize(glm::cross(t, c));
}

uint8_t toByte(float x) { return uint8_t(std::clamp(std::lround(x * 255.0f), 0L, 255L)); }

} // namespace

HairLodMix hairLodMix(const HairDrawLod& lod, float pixels) {
    HairLodMix mix;
    if (!lod.enabled || lod.cardsBelow <= 0.0f) return mix;
    const float fade = std::clamp(lod.fade, 0.01f, 0.9f);
    // Strands to cards: in the first half of the band the cards come in under the strands, in the second the strands
    // thin out over the cards, so there is never a frame with neither.
    const float top = lod.cardsBelow, bottom = lod.cardsBelow * (1.0f - fade);
    const float k = (top - pixels) / std::max(top - bottom, 1e-3f); // 0 at the top of the band, 1 at its bottom
    mix.cards = smooth01(2.0f * k);
    mix.strands = 1.0f - smooth01(2.0f * k - 1.0f);
    // Cards to the shell, below the first band.
    const float shellTop = std::min(lod.shellBelow, bottom), shellBottom = shellTop * (1.0f - fade);
    if (shellTop > 0.0f) mix.shell = smooth01((shellTop - pixels) / std::max(shellTop - shellBottom, 1e-3f));
    return mix;
}

float hairGuideSpacing(const std::vector<glm::vec3>& rest, int strandVertices) {
    if (strandVertices <= 1) return 0.0f;
    const size_t n = rest.size() / size_t(strandVertices);
    if (n < 2) return 0.0f;
    // Each guide's follicle is its point 1 (point 0 anchors it inside the scalp, as hair_common.glsl's guidePoint reads them).
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 a = rest[i * size_t(strandVertices) + 1];
        float best = std::numeric_limits<float>::max();
        for (size_t j = 0; j < n; ++j) {
            if (j == i) continue;
            const glm::vec3 d = rest[j * size_t(strandVertices) + 1] - a;
            best = std::min(best, glm::dot(d, d));
        }
        sum += double(std::sqrt(best));
    }
    return float(sum / double(n));
}

size_t hairCardGuide(size_t variant, size_t variants, size_t guides) {
    if (guides == 0 || variants == 0) return 0;
    return std::min(guides - 1, (variant * guides + guides / 2) / variants);
}

HairCardTextures bakeHairCards(HairStrands& strands, const std::vector<glm::vec3>& rest, const glm::mat4& head, const HairCardBake& bake,
                               float cardWidth) {
    HairCardTextures out;
    const int strand = strands.strandVertices();
    const size_t guides = strand > 2 ? rest.size() / size_t(strand) : 0;
    const int pts = strands.pointsPerHair();
    if (guides == 0 || strands.hairs() == 0 || pts < 2 || !(cardWidth > 0.0f)) return out;
    const int W = std::clamp(bake.width, 4, 256), H = std::clamp(bake.height, 4, 1024), V = std::clamp(bake.variants, 1, 16);
    out.width = W;
    out.height = H;
    out.variants = V;
    out.cardWidth = cardWidth;
    const int atlasW = W * V;
    // The hairs' centre lines at rest: HairStrands::ribbons lays each hair out as pairs of vertices either side of its
    // line, point after point, hair after hair; the middle of each pair is the line.
    std::vector<Vertex> ribbon;
    std::vector<uint32_t> indices;
    const glm::vec3 viewer = glm::vec3(head[3]) + glm::vec3(0.0f, 0.0f, 1000.0f); // only the lines are used, not the ribbons' turn
    strands.ribbons(rest, head, viewer, 0.0f, ribbon, indices);
    if (ribbon.size() < strands.hairs() * size_t(pts) * 2) return out;
    const glm::vec4 sphere = strands.headSphere(head);
    const int segs = strand - 2;
    const float hairWidth = std::max(strands.style().hairWidth, 1e-5f);
    // The full level: coverage composited hair over hair, and for the hair in front (the most out of the card, towards
    // where it is seen from) its depth, id, root-to-tip and way.
    const size_t texels = size_t(atlasW) * size_t(H);
    std::vector<float> cover(texels, 0.0f), depth(texels, -std::numeric_limits<float>::max()), along(texels, 0.0f);
    std::vector<glm::vec2> way(texels, glm::vec2(0.0f, 1.0f));
    std::vector<uint8_t> id(texels, 0);
    std::vector<uint32_t> lastHair(texels, UINT32_MAX); // each hair counts once in a texel
    std::vector<glm::vec3> line(size_t(segs) + 1), across(size_t(segs) + 1), outward(size_t(segs) + 1);
    std::vector<float> arc(size_t(segs) + 1);
    const std::vector<HairStrands::Hair>& hairs = strands.list();
    for (int v = 0; v < V; ++v) {
        const size_t g = hairCardGuide(size_t(v), size_t(V), guides);
        // The guide from its follicle, its length along the way, and the card's frame at each point: across = the
        // guide's way x out of the head (hair_card.vert's), and out of the card = across x the way.
        const glm::vec3* q = rest.data() + g * size_t(strand) + 1;
        arc[0] = 0.0f;
        for (int j = 0; j <= segs; ++j) {
            line[size_t(j)] = q[j];
            if (j > 0) arc[size_t(j)] = arc[size_t(j) - 1] + glm::distance(q[j], q[j - 1]);
        }
        const float length = std::max(arc[size_t(segs)], 1e-4f);
        for (int j = 0; j <= segs; ++j) {
            glm::vec3 t = line[size_t(std::min(j + 1, segs))] - line[size_t(std::max(j - 1, 0))];
            t = glm::length(t) > 1e-9f ? glm::normalize(t) : glm::vec3(0.0f, -1.0f, 0.0f);
            const glm::vec3 from = sphere.w > 0.0f ? line[size_t(j)] - glm::vec3(sphere) : glm::vec3(0.0f, 0.0f, 1.0f);
            glm::vec3 a = glm::cross(t, from);
            a = glm::length(a) > 1e-9f ? glm::normalize(a) : squareTo(t);
            across[size_t(j)] = a;
            outward[size_t(j)] = glm::cross(a, t);
        }
        // Where on the guide (point j + frac) a hair's point s lies: the same share of the guide as the hair's own.
        auto onGuide = [&](float f, glm::vec3& p, glm::vec3& a, glm::vec3& n, float& at) {
            const int k = std::clamp(int(f), 0, segs - 1);
            const float u = std::clamp(f - float(k), 0.0f, 1.0f);
            p = glm::mix(line[size_t(k)], line[size_t(k) + 1], u);
            a = glm::normalize(glm::mix(across[size_t(k)], across[size_t(k) + 1], u));
            n = glm::normalize(glm::mix(outward[size_t(k)], outward[size_t(k) + 1], u));
            at = glm::mix(arc[size_t(k)], arc[size_t(k) + 1], u) / length;
        };
        const float texelsPerMetre = float(W) / cardWidth;
        const float alpha = std::min(1.0f, hairWidth * texelsPerMetre); // a hair's share of a texel it crosses
        for (size_t h = 0; h < hairs.size(); ++h) {
            if (hairs[h].guide != g) continue;
            const uint8_t strandId = uint8_t((uint32_t(h) * 2654435761u) >> 24);
            glm::vec2 prev(0.0f);
            float prevDepth = 0.0f;
            for (int i = 0; i < pts; ++i) {
                const size_t base = (h * size_t(pts) + size_t(i)) * 2;
                const glm::vec3 c = 0.5f * (ribbon[base].position + ribbon[base + 1].position);
                const float s = float(i) / float(pts - 1);
                glm::vec3 gp, ga, gn;
                float at = 0.0f;
                onGuide(s * hairs[h].length * float(segs), gp, ga, gn, at);
                const glm::vec3 d = c - gp;
                const glm::vec2 here((glm::dot(d, ga) / cardWidth + 0.5f) * float(W), at * float(H));
                const float dep = glm::dot(d, gn);
                if (i > 0) {
                    // The segment from the last point, in half-texel steps.
                    const glm::vec2 step = here - prev;
                    const float len = glm::length(step);
                    const glm::vec2 dir = len > 1e-6f ? step / len : glm::vec2(0.0f, 1.0f);
                    const int n = std::max(1, int(std::ceil(len * 2.0f)));
                    for (int k = 0; k <= n; ++k) {
                        const float u = float(k) / float(n);
                        const glm::vec2 p = prev + step * u;
                        const int x = int(std::floor(p.x)), y = int(std::floor(p.y));
                        if (x < 0 || x >= W || y < 0 || y >= H) continue;
                        const size_t t = size_t(y) * size_t(atlasW) + size_t(v * W + x);
                        if (lastHair[t] == uint32_t(h)) continue;
                        lastHair[t] = uint32_t(h);
                        cover[t] = 1.0f - (1.0f - cover[t]) * (1.0f - alpha);
                        const float dp = glm::mix(prevDepth, dep, u);
                        if (dp > depth[t]) {
                            depth[t] = dp;
                            id[t] = strandId;
                            along[t] = s;
                            way[t] = dir;
                        }
                    }
                }
                prev = here;
                prevDepth = dep;
            }
        }
    }
    // The levels: the full one, then each half as big (2 x 2 texels averaged), while a tile is 2 texels wide or more.
    int levels = 1;
    while (levels < 8 && (W >> levels) >= 2 && (H >> levels) >= 1) ++levels;
    out.levels = levels;
    size_t total = 0;
    for (int l = 0; l < levels; ++l) total += size_t(std::max(atlasW >> l, 1)) * size_t(std::max(H >> l, 1)) * 4;
    out.surface.assign(total, 0);
    out.flow.assign(total, 0);
    for (size_t t = 0; t < texels; ++t) {
        const bool any = cover[t] > 0.0f;
        out.covered += any ? 1 : 0;
        uint8_t* sp = out.surface.data() + t * 4;
        sp[0] = toByte(cover[t]);
        sp[1] = any ? toByte(0.5f + depth[t] / cardWidth) : 128;
        sp[2] = id[t];
        sp[3] = toByte(along[t]);
        uint8_t* fp = out.flow.data() + t * 4;
        fp[0] = toByte(0.5f + 0.5f * way[t].x);
        fp[1] = toByte(0.5f + 0.5f * way[t].y);
        fp[2] = 0;
        fp[3] = any ? 255 : 0;
    }
    size_t from = 0, to = texels * 4;
    for (int l = 1; l < levels; ++l) {
        const int pw = std::max(atlasW >> (l - 1), 1), ph = std::max(H >> (l - 1), 1);
        const int w = std::max(atlasW >> l, 1), hgt = std::max(H >> l, 1);
        for (int y = 0; y < hgt; ++y)
            for (int x = 0; x < w; ++x)
                for (int c = 0; c < 4; ++c) {
                    int sumS = 0, sumF = 0;
                    for (int dy = 0; dy < 2; ++dy)
                        for (int dx = 0; dx < 2; ++dx) {
                            const int sx = std::min(2 * x + dx, pw - 1), sy = std::min(2 * y + dy, ph - 1);
                            const size_t s = from + (size_t(sy) * size_t(pw) + size_t(sx)) * 4 + size_t(c);
                            sumS += out.surface[s];
                            sumF += out.flow[s];
                        }
                    const size_t d = to + (size_t(y) * size_t(w) + size_t(x)) * 4 + size_t(c);
                    out.surface[d] = uint8_t((sumS + 2) / 4);
                    out.flow[d] = uint8_t((sumF + 2) / 4);
                }
        from = to;
        to += size_t(w) * size_t(hgt) * 4;
    }
    return out;
}

} // namespace khy
