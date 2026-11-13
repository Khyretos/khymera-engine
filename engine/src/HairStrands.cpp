#include "kke/HairStrands.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace kke {

namespace {

// Deterministic 0..1 from two integers (the same hairs every run).
float rand01(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return float(h & 0xFFFFFFu) / float(0x1000000);
}

// engine/shaders/hair_common.glsl's partedBlend: how much of a neighbour's blend
// is kept when two guides `root` apart at the scalp are `now` apart here.
float partedBlend(float root, float now) {
    return std::clamp(2.0f - now / (1.5f * root + 0.005f), 0.0f, 1.0f);
}

glm::vec3 perpendicular(const glm::vec3& d) {
    const glm::vec3 a = std::fabs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    return glm::normalize(glm::cross(d, a));
}

} // namespace

glm::vec3 HairStrands::plaitOffset(int strands, float width, float turns, float phase, const glm::vec2& rope, float s, glm::vec3* change) {
    // Its strand's centre: three strands on one figure of eight, a third of
    // the way round it apart (each crosses over the middle, then under);
    // two twist round each other; one (a loc) is the rope itself. Then
    // where in its strand the hair lies, turning with it. The tip ends a
    // little narrower (sealed).
    const float da = glm::two_pi<float>() * turns;
    const float a = da * s + phase;
    const float taper = 1.0f - 0.4f * glm::smoothstep(0.94f, 1.0f, s);
    float cx = 0.0f, cy = 0.0f, dx = 0.0f, dy = 0.0f, strand = width; // strand = one strand's radius
    if (strands == 3) {
        const float r = width / 1.45f; // strands this far from the middle, each 0.9 r across
        cx = r * std::sin(a);
        cy = 0.5f * r * std::sin(2.0f * a);
        dx = r * da * std::cos(a);
        dy = r * da * std::cos(2.0f * a);
        strand = 0.45f * r;
    } else if (strands == 2) {
        const float r = 0.5f * width;
        cx = r * std::cos(a);
        cy = r * std::sin(a);
        dx = -r * da * std::sin(a);
        dy = r * da * std::cos(a);
        strand = r;
    }
    const float ra = a + rope.y, rr = strand * rope.x;
    const float x = cx + rr * std::cos(ra), y = cy + rr * std::sin(ra);
    if (change) *change = glm::vec3((dx - rr * da * std::sin(ra)) * taper, (dy + rr * da * std::cos(ra)) * taper, 0.0f);
    return glm::vec3(x * taper, y * taper, 0.0f);
}

void HairStrands::build(const HairDesc& desc) {
    m_style = desc.style;
    m_invBind = glm::inverse(desc.bindPose);
    m_headCenter = desc.headCenter;
    m_headRadius = desc.headRadius;
    m_strand = hairStrandVertices(desc.style);
    m_points = 2 * (m_strand - 2) + 1; // the follicle to the tip, two per guide segment (a smooth curve through the guide)
    m_hairs.clear();
    m_restSegment.clear();
    m_restLength.clear();
    m_rootAcross.clear();
    m_indexHairs = 0;
    const size_t guides = desc.roots.size();
    if (guides == 0) return;
    const glm::mat3 toHead(m_invBind);
    // The guides at rest: how long each segment is (the coils unwind as
    // it stretches) and which way is across each at the root.
    const std::vector<glm::vec3> rest = hairRestPose(desc);
    const size_t strand = size_t(m_strand);
    std::vector<float> restLength(guides, 0.0f);
    m_restSegment.resize(guides * (strand - 2));
    for (size_t g = 0; g < guides; ++g) {
        const glm::vec3* q = rest.data() + g * strand + 1; // from the follicle
        for (size_t k = 0; k + 2 < strand; ++k) {
            const float len = std::max(glm::distance(q[k + 1], q[k]), 1e-6f);
            m_restSegment[g * (strand - 2) + k] = len;
            restLength[g] += len;
        }
        m_rootAcross.push_back(glm::normalize(toHead * perpendicular(glm::normalize(q[1] - q[0] + glm::vec3(0.0f, 1e-7f, 0.0f)))));
    }
    m_restLength = restLength;
    // Each guide's nearest neighbours (up to 8): the nearest sets how far
    // its hairs spread and how much scalp it covers; the drawn hairs blend
    // between the nearest ones to where they grow.
    constexpr size_t kNear = 8;
    std::vector<uint32_t> near(guides * kNear, 0);
    std::vector<uint8_t> nearCount(guides, 0);
    std::vector<float> spacing(guides, 0.02f);
    for (size_t g = 0; g < guides; ++g) {
        std::pair<float, uint32_t> best[kNear];
        size_t n = 0;
        for (size_t o = 0; o < guides; ++o) {
            if (o == g) continue;
            const glm::vec3 d = desc.roots[o] - desc.roots[g];
            const std::pair<float, uint32_t> c(glm::dot(d, d), uint32_t(o));
            // best[0..n) stays sorted, nearest first: the new one goes in at
            // its place and the ones behind it move up one (the farthest
            // drops off when all 8 are taken). One pass of at most 8 steps;
            // a std::sort here did the same with more work, and GCC could
            // not see its bounds (-Warray-bounds false alarm at -O2/-O3).
            if (n == kNear && !(c < best[kNear - 1])) continue;
            size_t at = n < kNear ? n++ : kNear - 1;
            for (; at > 0 && c < best[at - 1]; --at) best[at] = best[at - 1];
            best[at] = c;
        }
        for (size_t k = 0; k < n; ++k) near[g * kNear + k] = best[k].second;
        nearCount[g] = uint8_t(n);
        if (n > 0) spacing[g] = std::sqrt(best[0].first);
    }
    const int toBlend = std::clamp(desc.style.guidesPerHair, 1, 3);
    m_hairs.reserve(guides * size_t(std::max(1, desc.style.hairsPerGuide)));
    for (size_t g = 0; g < guides; ++g) {
        const glm::vec3 dir = g < desc.directions.size() ? glm::normalize(desc.directions[g]) : glm::vec3(0, 1, 0);
        const glm::vec3 a = perpendicular(dir), b = glm::cross(dir, a);
        // How many: per guide, or per cm2 of the scalp it stands for (its
        // cell, about a hexagon as wide as the gap to its nearest).
        int per = std::max(1, desc.style.hairsPerGuide);
        if (desc.style.hairsPerCm2 > 0.0f && desc.style.plait == 0) {
            const float cellCm2 = 0.866f * spacing[g] * spacing[g] * 1e4f;
            per = std::clamp(int(std::lround(desc.style.hairsPerCm2 * cellCm2)), 1, 1024);
        }
        for (int h = 0; h < per; ++h) {
            Hair hair;
            hair.guide = uint32_t(g);
            hair.other = hair.other2 = uint32_t(g);
            // Even spread over a disc around the root (sunflower pattern),
            // flat on the scalp; wide enough that neighbouring discs meet
            // (a hexagon's corner is 0.58 of the gap away).
            const float r = 0.6f * desc.style.spread * spacing[g] * std::sqrt((float(h) + 0.5f) / float(per));
            const float ang = float(h) * 2.39996f + rand01(uint32_t(g), 7u) * glm::two_pi<float>();
            glm::vec3 off = (a * std::cos(ang) + b * std::sin(ang)) * r;
            if (toBlend > 1 && nearCount[g] > 0) {
                // Skinned to the guides nearest where it grows (its own
                // and up to two neighbours), by inverse squared distance,
                // so between two clumps a hair follows both: no gap opens
                // as they move apart (Chai, Zheng and Zhou 2016 skin each
                // drawn hair to several guides the same way).
                const glm::vec3 at = desc.roots[g] + off;
                std::pair<float, uint32_t> pick[2] = { { 1e30f, uint32_t(g) }, { 1e30f, uint32_t(g) } };
                for (size_t k = 0; k < nearCount[g]; ++k) {
                    const uint32_t o = near[g * kNear + k];
                    const glm::vec3 d = desc.roots[o] - at;
                    const std::pair<float, uint32_t> c(glm::dot(d, d), o);
                    if (c < pick[0]) {
                        pick[1] = pick[0];
                        pick[0] = c;
                    } else if (c < pick[1]) {
                        pick[1] = c;
                    }
                }
                const glm::vec3 dg = desc.roots[g] - at;
                const float eps = 1e-3f * spacing[g] * spacing[g];
                float w0 = 1.0f / (glm::dot(dg, dg) + eps);
                float w1 = 1.0f / (pick[0].first + eps);
                float w2 = toBlend > 2 ? 1.0f / (pick[1].first + eps) : 0.0f;
                // A neighbour counts only once the hair is past halfway to
                // it, so most hairs near their guide still move with it.
                w1 *= std::clamp(2.0f * w1 / (w0 + w1) , 0.0f, 1.0f);
                w2 *= std::clamp(2.0f * w2 / (w0 + w2), 0.0f, 1.0f);
                const float sum = w0 + w1 + w2;
                hair.other = pick[0].second;
                hair.other2 = pick[1].second;
                hair.blend = w1 / sum;
                hair.blend2 = w2 / sum;
                const glm::vec3 blended = desc.roots[g] * (1.0f - hair.blend - hair.blend2) + desc.roots[hair.other] * hair.blend +
                                          desc.roots[hair.other2] * hair.blend2;
                off = at - blended;
            }
            hair.offset = toHead * off;
            hair.length = 1.0f - 0.2f * rand01(uint32_t(g), uint32_t(h) * 3u + 1u);
            hair.color = glm::vec3(0.85f + 0.3f * rand01(uint32_t(g), uint32_t(h) * 3u + 2u));
            hair.phase = rand01(uint32_t(h), uint32_t(g) * 5u + 3u) * glm::two_pi<float>();
            if (desc.style.plait > 0) {
                // A plait: its hairs in `plait` strands (each a rope of
                // them, evenly filled) crossing over each other along the guide.
                const int strands = std::min(desc.style.plait, 3);
                const int inStrand = h / strands, perStrand = (per + strands - 1) / strands;
                hair.offset = glm::vec3(0.0f);
                hair.other = hair.other2 = uint32_t(g);
                hair.blend = hair.blend2 = 0.0f;
                hair.length = 1.0f;
                hair.coilTurns = desc.style.plaitTurns * restLength[g];
                hair.coilPhase = glm::two_pi<float>() * float(h % strands) / float(strands);
                hair.rope = glm::vec2(std::sqrt((float(inStrand) + 0.5f) / float(perStrand)), float(inStrand) * 2.39996f);
                // Three points a crossing (up to a limit).
                constexpr int kMostPoints = 161;
                m_points = std::max(m_points, std::min(kMostPoints, int(std::ceil(hair.coilTurns * 12.0f)) + 1));
            } else if (desc.style.coil > 0.0f && desc.style.coilRadius > 0.0f) {
                // Defined: a clump's hairs coil together (a ringlet);
                // undefined: each on its own, sizes varying.
                const float loose = 1.0f - std::clamp(desc.style.definition, 0.0f, 1.0f);
                hair.coilTurns = desc.style.coil * hair.length * restLength[g];
                hair.coilPhase = (rand01(uint32_t(g), 11u) + loose * rand01(uint32_t(h), uint32_t(g) * 7u + 5u)) * glm::two_pi<float>();
                hair.coilScale = 1.0f + loose * 0.5f * (rand01(uint32_t(g) * 3u + 1u, uint32_t(h)) - 0.5f);
                // Enough points for every turn to stay round (up to a limit).
                constexpr int kMostPoints = 97;
                m_points = std::max(m_points, std::min(kMostPoints, int(std::ceil(hair.coilTurns * 8.0f)) + 1));
            }
            m_hairs.push_back(hair);
        }
    }
}

float HairStrands::drawnClump() const {
    // Plaits keep their shape; loose hair's tips fan out with volume.
    return m_style.plait > 0 ? m_style.clump : m_style.clump + (-1.0f - m_style.clump) * m_volume;
}

float HairStrands::drawnLift() const {
    return std::max(m_style.lift, 0.0f) + m_volume * std::min(0.03f, 0.2f * m_style.length);
}

float HairStrands::coilUnwind(float stretch, float pulled, float hold) {
    const float k = std::max(stretch, 1e-3f);
    const float unwind = pulled > 1.0001f ? k * std::sqrt(std::max((pulled / k) * (pulled / k) - 1.0f, 0.0f)) / std::sqrt(pulled * pulled - 1.0f) : 1.0f;
    // A strand the solver stretches for a moment would otherwise draw its
    // coils pulled out straight: a spike in an afro.
    return std::max(unwind, std::clamp(hold, 0.0f, 1.0f));
}

glm::vec3 HairStrands::keepOffHead(const glm::vec3& p, const glm::vec4& sphere, float lift, float length, float s) {
    if (sphere.w <= 0.0f) return p;
    // The full lift a few lifts' length past the root (at most a third of
    // the hair), so the root itself stays on the scalp.
    const float rise = std::clamp(3.0f * lift / std::max(length, 1e-4f), 1e-3f, 0.34f);
    const float t = std::clamp(s / rise, 0.0f, 1.0f);
    const float radius = sphere.w + lift * t * t * (3.0f - 2.0f * t);
    const glm::vec3 d = p - glm::vec3(sphere);
    const float l = glm::length(d);
    return l < radius && l > 1e-9f ? glm::vec3(sphere) + d * (radius / l) : p;
}

glm::vec4 HairStrands::headSphere(const glm::mat4& head) const {
    if (m_headRadius <= 0.0f) return glm::vec4(0.0f);
    return glm::vec4(glm::vec3(head * m_invBind * glm::vec4(m_headCenter, 1.0f)), m_headRadius + 0.5f * m_style.hairWidth);
}

void HairStrands::frames(const std::vector<glm::vec3>& guides, const glm::mat4& head, std::vector<glm::vec4>& out) const {
    out.resize(guides.size());
    const size_t strand = size_t(std::max(m_strand, 3));
    const size_t segs = strand - 2;
    const size_t count = std::min(guides.size() / strand, m_rootAcross.size());
    const glm::mat3 rot(head);
    for (size_t g = 0; g < count; ++g) {
        const glm::vec3* p = guides.data() + g * strand + 1; // from the follicle
        glm::vec4* o = out.data() + g * strand + 1;
        glm::vec3 n = rot * m_rootAcross[g];
        for (size_t k = 0; k <= segs; ++k) {
            glm::vec3 t = p[std::min(k + 1, segs)] - p[k > 0 ? k - 1 : 0];
            const float tl = glm::length(t);
            if (tl > 1e-9f) {
                t /= tl;
                const glm::vec3 m = n - t * glm::dot(n, t);
                if (glm::dot(m, m) > 1e-12f) n = glm::normalize(m);
            }
            const size_t seg = std::min(k, segs - 1);
            const float stretch = glm::distance(p[seg + 1], p[seg]) / m_restSegment[g * segs + seg];
            o[k] = glm::vec4(n, stretch);
        }
        o[-1] = o[0]; // the root, as the follicle
    }
    for (size_t i = count * strand; i < out.size(); ++i) out[i] = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
}

glm::vec3 HairStrands::coilOffset(const HairStyle& style, const Hair& hair, float s, const glm::vec3& t, const glm::vec4& frame, glm::vec3* change) {
    if (change) *change = glm::vec3(0.0f);
    if (hair.coilTurns <= 0.0f) return glm::vec3(0.0f);
    if (style.plait > 0) {
        glm::vec3 n = glm::vec3(frame) - t * glm::dot(glm::vec3(frame), t);
        n = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : perpendicular(t);
        const glm::vec3 b = glm::cross(t, n);
        const glm::vec3 o = plaitOffset(std::min(style.plait, 3), style.plaitRadius, hair.coilTurns, hair.coilPhase, hair.rope, s, change);
        if (change) *change = n * change->x + b * change->y;
        return n * o.x + b * o.y;
    }
    // Stretched k times its rest length, a coil unwinds: the hair's own
    // length stays the same, so its radius shrinks, to nothing when it is
    // pulled straight (1 / (1 - shrinkage) x).
    const float pulled = 1.0f / (1.0f - std::clamp(style.shrinkage, 0.0f, 0.9f));
    const float unwind = coilUnwind(frame.w, pulled, style.coilHold);
    const float grow = std::clamp(s * hair.coilTurns * 2.0f, 0.0f, 1.0f); // the first half turn grows in from the root
    const float r = style.coilRadius * hair.coilScale * unwind * grow;
    glm::vec3 n = glm::vec3(frame) - t * glm::dot(glm::vec3(frame), t);
    n = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : perpendicular(t);
    const glm::vec3 b = glm::cross(t, n);
    const float da = glm::two_pi<float>() * hair.coilTurns;
    const float a = da * s + hair.coilPhase;
    const float ca = std::cos(a), sa = std::sin(a);
    if (!style.helix) {
        // Waves in one plane (type 2), carried down from the root.
        if (change) *change = n * (r * ca * da);
        return n * (r * sa);
    }
    // Round: a spiral. Zig-zag: a triangle wave whose plane turns a quarter
    // of the way round each turn, so the bends go every way (4B).
    const glm::vec3 spiral = n * ca + b * sa;
    const float th = 0.25f * a;
    const glm::vec3 plane = n * std::cos(th) + b * std::sin(th), planeTurn = b * std::cos(th) - n * std::sin(th);
    const float tri = std::asin(std::clamp(sa, -1.0f, 1.0f)) * (2.0f / glm::pi<float>());
    const float z = std::clamp(style.zigzag, 0.0f, 1.0f);
    if (change) {
        const glm::vec3 spiralD = (b * ca - n * sa) * da;
        const glm::vec3 zigD = plane * ((ca >= 0.0f ? 1.0f : -1.0f) * (2.0f / glm::pi<float>()) * da) + planeTurn * (0.25f * da * tri);
        *change = r * glm::mix(spiralD, zigD, z);
    }
    return r * glm::mix(spiral, plane * tri, z);
}

void HairStrands::ribbons(const std::vector<glm::vec3>& guides, const glm::mat4& head, const glm::vec3& camera, float pixel,
                          std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    const size_t pts = size_t(std::max(m_points, 2));
    const size_t strands = m_strand > 0 ? guides.size() / size_t(m_strand) : 0;
    const int segs = m_strand - 2;
    if (m_hairs.empty() || strands == 0) {
        vertices.clear();
        indices.clear();
        return;
    }
    // Indices depend only on the counts: made once.
    if (m_indexHairs != m_hairs.size() || indices.size() != m_hairs.size() * (pts - 1) * 6) {
        indices.clear();
        indices.reserve(m_hairs.size() * (pts - 1) * 6);
        for (uint32_t h = 0; h < m_hairs.size(); ++h) {
            const uint32_t base = h * uint32_t(pts) * 2;
            for (uint32_t i = 0; i + 1 < pts; ++i) {
                const uint32_t v = base + i * 2;
                indices.insert(indices.end(), { v, v + 1, v + 2, v + 1, v + 3, v + 2 });
            }
        }
        m_indexHairs = uint32_t(m_hairs.size());
    }
    vertices.resize(m_hairs.size() * pts * 2);
    const glm::mat3 rot(head);
    const glm::vec4 sphere = headSphere(head);
    const float clump = drawnClump(), lift = drawnLift();
    const glm::vec3 root = m_style.rootColor, tip = m_style.tipColor; // sRGB
    m_line.resize(pts);
    Vertex* out = vertices.data();
    for (const Hair& hair : m_hairs) {
        if (hair.guide >= strands || hair.other >= strands || hair.other2 >= strands) {
            for (size_t i = 0; i < pts * 2; ++i) *out++ = Vertex{};
            continue;
        }
        const glm::vec3* g = guides.data() + size_t(hair.guide) * size_t(m_strand) + 1; // from the follicle
        const glm::vec3* o = guides.data() + size_t(hair.other) * size_t(m_strand) + 1;
        const glm::vec3* o2 = guides.data() + size_t(hair.other2) * size_t(m_strand) + 1;
        const glm::vec3 off = rot * hair.offset;
        // A guide at f segments from its follicle, on a Catmull-Rom curve
        // through its points (as engine/shaders/hair_common.glsl draws it).
        auto curve = [segs](const glm::vec3* q, float f) {
            const int k = std::clamp(int(f), 0, segs - 1);
            const float t = std::clamp(f - float(k), 0.0f, 1.0f);
            const glm::vec3 p0 = q[std::max(k - 1, 0)], p1 = q[k], p2 = q[k + 1], p3 = q[std::min(k + 2, segs)];
            const float t2 = t * t, t3 = t2 * t;
            return 0.5f * ((2.0f * p1) + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3);
        };
        // The centre line: the guide (leaning to its neighbour), sampled
        // over this hair's length, the offset shrinking as tips clump.
        for (size_t i = 0; i < pts; ++i) {
            const float s = float(i) / float(pts - 1);
            const float f = s * hair.length * float(segs);
            // Clumping tips gather on their own guide (blendAt in hair_common.glsl).
            // Where two guides part, the hair goes with its own (partedBlend there too).
            const float keep = 1.0f - std::max(clump, 0.0f) * s;
            const glm::vec3 g0 = curve(g, f), g1 = curve(o, f), g2 = curve(o2, f), r0 = curve(g, 0.0f);
            const float b1 = hair.blend * keep * partedBlend(glm::distance(r0, curve(o, 0.0f)), glm::distance(g0, g1));
            const float b2 = hair.blend2 * keep * partedBlend(glm::distance(r0, curve(o2, 0.0f)), glm::distance(g0, g2));
            glm::vec3 p = g0 * (1.0f - b1 - b2) + g1 * b1 + g2 * b2 + off * (1.0f - clump * s);
            if (m_style.frizz > 0.0f) {
                const float w = hair.phase + float(i) * 2.1f;
                p += m_style.frizz * s * glm::vec3(std::sin(w), std::cos(w * 1.3f), std::sin(w * 0.7f + 1.0f));
            }
            m_line[i] = p;
        }
        // Coils around the centre line.
        if (hair.coilTurns > 0.0f) {
            if (&hair == &m_hairs.front() || m_frames.size() != guides.size()) frames(guides, head, m_frames);
            const glm::vec4* fr = m_frames.data() + size_t(hair.guide) * size_t(m_strand) + 1;
            glm::vec3 prev = m_line[0];
            for (size_t i = 0; i < pts; ++i) {
                const float s = float(i) / float(pts - 1);
                const float f = s * hair.length * float(segs);
                const int k = std::clamp(int(f), 0, segs - 1);
                const glm::vec4 frame = glm::mix(fr[k], fr[k + 1], std::clamp(f - float(k), 0.0f, 1.0f));
                glm::vec3 t = m_line[std::min(i + 1, pts - 1)] - (i > 0 ? prev : m_line[0]);
                t = glm::length(t) > 1e-9f ? glm::normalize(t) : glm::vec3(0, -1, 0);
                prev = m_line[i];
                m_line[i] += coilOffset(m_style, hair, s, t, frame);
            }
        }
        // Out of the head, lifted off it past the root.
        if (sphere.w > 0.0f) {
            float len = 0.0f; // its guide's length now, as the shader measures it
            for (int k = 0; k < segs; ++k) len += glm::distance(g[k + 1], g[k]);
            for (size_t i = 0; i < pts; ++i) m_line[i] = keepOffHead(m_line[i], sphere, lift, len * hair.length, float(i) / float(pts - 1));
        }
        for (size_t i = 0; i < pts; ++i) {
            const float s = float(i) / float(pts - 1);
            const glm::vec3 p = m_line[i];
            glm::vec3 t = m_line[std::min(i + 1, pts - 1)] - m_line[i > 0 ? i - 1 : 0];
            const float tl = glm::length(t);
            t = tl > 1e-9f ? t / tl : glm::vec3(0, -1, 0);
            const glm::vec3 view = camera - p;
            const float dist = glm::length(view);
            glm::vec3 side = glm::cross(t, view);
            const float sl = glm::length(side);
            side = sl > 1e-9f ? side / sl : perpendicular(t);
            // Tapers to the tip, never thinner than most of a pixel (a
            // thinner ribbon would flicker in and out between pixels).
            const float w = 0.5f * std::max(m_style.hairWidth * (1.0f - 0.6f * s), 0.75f * pixel * dist);
            const glm::vec3 c = glm::mix(root, tip, s) * hair.color;
            *out++ = Vertex{ p - side * w, c, t, glm::vec2(-1.0f, s) };
            *out++ = Vertex{ p + side * w, c, t, glm::vec2(1.0f, s) };
        }
    }
}

} // namespace kke
