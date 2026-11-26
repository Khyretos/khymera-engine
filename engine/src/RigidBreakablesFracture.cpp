// Real fracture for RigidBreakables (Options::fracture, task 144): the
// pieces round a hit are cut with a pattern placed on the hit
// (kke/ImpactFracture.h; Müller et al. 2013), sized by the hit (Hahn and
// Wojtan 2016), and bonded where they touch.
#include "kke/RigidBreakables.h"
#include "kke/Profiler.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace kke {

namespace {

struct Tri {
    glm::vec3 p[3];
    uint32_t neighbour; // crack faces: the piece on the other side; UINT32_MAX: the outside
};

void boundsOf(const std::vector<glm::vec3>& pts, glm::vec3& lo, glm::vec3& hi) {
    lo = glm::vec3(1e30f);
    hi = glm::vec3(-1e30f);
    for (const glm::vec3& p : pts) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
}

float boxDistance(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi) { return glm::length(glm::max(glm::max(lo - p, p - hi), glm::vec3(0.0f))); }

void fan(const std::vector<glm::vec3>& poly, std::vector<glm::vec3>& to) {
    for (size_t i = 1; i + 1 < poly.size(); ++i) to.insert(to.end(), { poly[0], poly[i], poly[i + 1] });
}

glm::vec3 triNormal(const glm::vec3* p) {
    const glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
    const float len = glm::length(n);
    return len > 1e-20f ? n / len : glm::vec3(0.0f);
}

} // namespace

const std::pair<glm::vec3, glm::vec3>& RigidBreakables::Object::boxOf(uint32_t chunk) {
    if (chunkBox.size() > fracture.chunks.size()) chunkBox.clear(); // a new set of pieces
    if (chunkBox.size() < fracture.chunks.size()) {
        const size_t was = chunkBox.size();
        chunkBox.resize(fracture.chunks.size());
        for (size_t c = was; c < chunkBox.size(); ++c) boundsOf(fracture.chunks[c].hull, chunkBox[c].first, chunkBox[c].second);
    }
    return chunkBox[chunk];
}

std::vector<uint32_t> RigidBreakables::cutChunk(Object& o, uint32_t c, const ImpactPattern& pattern, std::vector<glm::vec3>& dust) {
    RigidFracture& f = o.fracture;
    const RigidFracture::Chunk parent = f.chunks[c]; // a copy: chunks grows below
    std::vector<Tri> tris;
    tris.reserve((parent.outerFaces.size() + parent.crackFaces.size()) / 3);
    for (size_t t = 0; t + 2 < parent.outerFaces.size(); t += 3)
        tris.push_back({ { parent.outerFaces[t], parent.outerFaces[t + 1], parent.outerFaces[t + 2] }, UINT32_MAX });
    for (size_t t = 0; t + 2 < parent.crackFaces.size(); t += 3)
        tris.push_back({ { parent.crackFaces[t], parent.crackFaces[t + 1], parent.crackFaces[t + 2] },
                         t / 3 < parent.crackFaceNeighbour.size() ? parent.crackFaceNeighbour[t / 3] : c });
    if (tris.size() < 4) return {};
    // Its solid: exact when it is convex (every corner behind every face's
    // plane: a piece cut exactly, kke::StructureOptions::exact), otherwise
    // Müller's 26-dop round its corners (a voxel piece).
    std::vector<glm::vec3> pts;
    std::vector<glm::vec4> planes;
    for (const Tri& t : tris) {
        pts.insert(pts.end(), t.p, t.p + 3);
        const glm::vec3 n = triNormal(t.p);
        if (glm::dot(n, n) < 0.5f) continue;
        const float d = glm::dot(n, t.p[0]);
        if (std::none_of(planes.begin(), planes.end(), [&](const glm::vec4& q) { return glm::dot(glm::vec3(q), n) > 0.9999f && std::fabs(q.w - d) < 1e-4f; }))
            planes.push_back(glm::vec4(n, d));
    }
    glm::vec3 lo, hi;
    boundsOf(pts, lo, hi);
    const float size = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
    bool convex = planes.size() >= 4;
    for (size_t k = 0; k < planes.size() && convex; ++k)
        for (const glm::vec3& p : pts)
            if (glm::dot(glm::vec3(planes[k]), p) > planes[k].w + 5e-4f) {
                convex = false;
                break;
            }
    const ConvexSolid solid = convex ? planesSolid(planes, lo - glm::vec3(0.01f), hi + glm::vec3(0.01f)) : dopSolid(pts, 26);
    if (solid.empty()) return {};
    ImpactCut cut = cutWithPattern(solid, pattern);
    if (cut.pieces.size() < 2) return {};
    // Pieces smaller than Fracture::dust are blown off as dust (the slivers a
    // cell's corner leaves on a piece's edge).
    {
        ImpactCut kept;
        // Where `dust` and the dust volume stood before this cut: the way back if nothing is worth cutting (a
        // piece moved into `kept` below reads as volume 0 afterwards, so counting the small ones again by their
        // volume popped too many: from an empty `dust` that wrote through a vector whose end was below its begin,
        // the heap error of task 218-1).
        const size_t dustBefore = dust.size();
        const float dustVolumeBefore = m_dustVolume;
        const float d = o.options.fracture.dust;
        const float dustVolume = d * d * d;
        for (size_t k = 0; k < cut.pieces.size(); ++k) {
            const float v = cut.pieces[k].volume();
            if (v < dustVolume) {
                dust.push_back(cut.pieces[k].centre());
                m_dustVolume += v;
            }
            if (v >= dustVolume) {
                kept.pieces.push_back(std::move(cut.pieces[k]));
                kept.cell.push_back(cut.cell[k]);
                kept.planes.push_back(std::move(cut.planes[k]));
            }
        }
        if (kept.pieces.size() < 2) {
            // Nothing worth cutting after all: the dust stays part of it.
            dust.resize(dustBefore);
            m_dustVolume = dustVolumeBefore;
            return {};
        }
        cut = std::move(kept);
    }
    const uint32_t base = uint32_t(f.chunks.size());
    std::vector<glm::vec3> triLo(tris.size()), triHi(tris.size());
    for (size_t ti = 0; ti < tris.size(); ++ti) {
        triLo[ti] = glm::min(tris[ti].p[0], glm::min(tris[ti].p[1], tris[ti].p[2]));
        triHi[ti] = glm::max(tris[ti].p[0], glm::max(tris[ti].p[1], tris[ti].p[2]));
    }
    std::map<uint32_t, uint32_t> childOfCell;
    for (size_t k = 0; k < cut.pieces.size(); ++k) childOfCell[cut.cell[k]] = base + uint32_t(k);
    const float strength = (f.materials.empty() ? o.options.strength : f.materials[std::min<size_t>(parent.material, f.materials.size() - 1)].strength) *
                           o.options.fracture.cutStrength;
    float lowest = 1e30f;
    for (const glm::vec3& p : parent.hull) lowest = std::min(lowest, p.y);

    // The children: each the parent's own faces clipped to its cell (so an
    // exact piece keeps its exact surface), plus the new cuts between them.
    std::vector<RigidFracture::Chunk> kids(cut.pieces.size());
    std::vector<std::vector<Tri>> kidTris(cut.pieces.size()); // its faces from the parent, for the bonds
    std::map<std::pair<uint32_t, uint32_t>, std::pair<float, glm::vec3>> sibling; // (a, b) -> area, area x centre
    std::map<std::pair<uint32_t, uint32_t>, glm::vec3> siblingNormal;
    for (size_t k = 0; k < cut.pieces.size(); ++k) {
        RigidFracture::Chunk& ch = kids[k];
        const ConvexSolid& s = cut.pieces[k];
        const uint32_t me = base + uint32_t(k);
        ch.parent = c;
        ch.material = parent.material;
        ch.volume = s.volume();
        ch.centre = s.centre();
        glm::vec3 klo, khi;
        s.bounds(klo, khi);
        klo -= glm::vec3(1e-4f);
        khi += glm::vec3(1e-4f);
        for (size_t ti = 0; ti < tris.size(); ++ti) {
            const Tri& t = tris[ti];
            // Faces nowhere near this piece can't be on it.
            if (glm::any(glm::greaterThan(triLo[ti], khi)) || glm::any(glm::lessThan(triHi[ti], klo))) continue;
            std::vector<glm::vec3> poly(t.p, t.p + 3);
            for (const glm::vec4& pl : cut.planes[k]) {
                poly = clipPolygon(poly, glm::vec3(pl), pl.w);
                if (poly.empty()) break;
            }
            if (poly.size() < 3 || polygonArea(poly) < 1e-10f) continue;
            if (t.neighbour == UINT32_MAX) {
                fan(poly, ch.outerFaces);
            } else {
                const size_t before = ch.crackFaces.size();
                fan(poly, ch.crackFaces);
                ch.crackFaceNeighbour.insert(ch.crackFaceNeighbour.end(), (ch.crackFaces.size() - before) / 3, t.neighbour);
            }
            for (size_t i = 1; i + 1 < poly.size(); ++i) kidTris[k].push_back({ { poly[0], poly[i], poly[i + 1] }, t.neighbour });
        }
        for (const ConvexPolygon& face : s.faces) {
            if (!(face.tag & kSiblingTag)) continue;
            auto it = childOfCell.find(face.tag & ~kSiblingTag);
            const uint32_t other = it == childOfCell.end() ? c : it->second;
            const size_t before = ch.crackFaces.size();
            fan(face.corners, ch.crackFaces);
            ch.crackFaceNeighbour.insert(ch.crackFaceNeighbour.end(), (ch.crackFaces.size() - before) / 3, other);
            if (other == c || other <= me) continue; // the bond is counted from its lower side
            auto& [area, at] = sibling[{ me, other }];
            const float a = polygonArea(face.corners);
            area += a;
            at += polygonCentre(face.corners) * a;
            siblingNormal[{ me, other }] = triNormal(face.corners.data());
        }
        // Collides as its solid, pulled in a little (so cut neighbours don't start overlapping).
        const float shrink = std::min(0.005f, 0.1f * std::cbrt(std::max(ch.volume, 1e-12f)));
        float low = 1e30f;
        for (const glm::vec3& p : s.corners()) {
            const glm::vec3 in = ch.centre - p;
            const float len = glm::length(in);
            ch.hull.push_back(len > 2.0f * shrink ? p + in / len * shrink : p);
            low = std::min(low, p.y);
        }
        ch.anchor = parent.anchor && low <= lowest + 0.02f + 0.1f * size;
    }

    // Bonds the parent had go to the children that touch the same neighbour:
    // where a child's face and the neighbour's lie in one plane facing each
    // other (Müller 2013 §3.1 (c)), as much as they overlap.
    std::vector<RigidFracture::Bond> made;
    for (const auto& [pair, val] : sibling) {
        RigidFracture::Bond b;
        b.a = pair.first;
        b.b = pair.second;
        b.area = val.first;
        b.centre = val.second / std::max(val.first, 1e-12f);
        b.normal = siblingNormal[pair];
        b.health = strength;
        made.push_back(b);
    }
    std::vector<std::vector<glm::vec4>> kidPlanes(cut.pieces.size());
    for (size_t k = 0; k < cut.pieces.size(); ++k)
        for (const ConvexPolygon& face : cut.pieces[k].faces) {
            const glm::vec3 fn = triNormal(face.corners.data());
            kidPlanes[k].push_back(glm::vec4(fn, glm::dot(fn, face.corners[0])));
        }
    // Each child's faces on the parent's surface, by plane, for the bonds.
    const std::vector<uint32_t> oldBonds = f.bondsOfChunk[c];
    for (uint32_t bi : oldBonds) {
        const RigidFracture::Bond old = f.bonds[bi];
        const uint32_t nb = old.a == c ? old.b : old.a;
        // A broken bond holds nothing: its children needn't know of it (and
        // the faces along it show open whichever piece is behind them).
        if (nb >= f.chunks.size() || old.broken()) continue;
        glm::vec3 out = old.a == c ? old.normal : -old.normal;
        if (glm::dot(out, out) < 1e-6f) out = f.chunks[nb].centre - parent.centre;
        if (glm::dot(out, out) < 1e-12f) continue;
        out = glm::normalize(out);
        const float tol = 0.002f + 0.02f * size;
        const float plane = glm::dot(out, old.centre);
        // The neighbour's faces on that plane, facing back.
        std::vector<Tri> theirs;
        const RigidFracture::Chunk& n = f.chunks[nb];
        auto gather = [&](const std::vector<glm::vec3>& faces) {
            for (size_t t = 0; t + 2 < faces.size(); t += 3) {
                const Tri tr{ { faces[t], faces[t + 1], faces[t + 2] }, 0 };
                if (glm::dot(triNormal(tr.p), out) > -0.95f) continue;
                if (std::fabs(glm::dot(out, tr.p[0]) - plane) > tol || std::fabs(glm::dot(out, tr.p[1]) - plane) > tol) continue;
                theirs.push_back(tr);
            }
        };
        gather(n.outerFaces);
        gather(n.crackFaces);
        std::vector<float> share(kids.size(), 0.0f), flat(kids.size(), 0.0f);
        std::vector<glm::vec3> at(kids.size(), glm::vec3(0.0f));
        float total = 0.0f;
        // The parent's crack faces towards this neighbour are where they touch:
        // each child's part of them is its share (no overlap tests needed).
        for (size_t k = 0; k < kids.size(); ++k)
            for (const Tri& mine : kidTris[k]) {
                if (mine.neighbour != nb) continue;
                const float a = 0.5f * glm::length(glm::cross(mine.p[1] - mine.p[0], mine.p[2] - mine.p[0]));
                share[k] += a;
                at[k] += (mine.p[0] + mine.p[1] + mine.p[2]) * (a / 3.0f);
                total += a;
            }
        if (total < 0.5f * old.area) {
            std::fill(share.begin(), share.end(), 0.0f);
            std::fill(at.begin(), at.end(), glm::vec3(0.0f));
            total = 0.0f;
        } else {
            theirs.clear(); // done
        }
        for (size_t k = 0; k < kids.size() && !theirs.empty(); ++k)
            for (const Tri& mine : kidTris[k]) {
                if (std::fabs(glm::dot(out, mine.p[0]) - plane) > tol) continue;
                if (glm::dot(triNormal(mine.p), out) < 0.95f) continue;
                flat[k] += polygonArea({ mine.p[0], mine.p[1], mine.p[2] });
                glm::vec3 mlo, mhi;
                boundsOf({ mine.p[0], mine.p[1], mine.p[2] }, mlo, mhi);
                for (const Tri& t : theirs) {
                    glm::vec3 tlo, thi;
                    boundsOf({ t.p[0], t.p[1], t.p[2] }, tlo, thi);
                    if (glm::any(glm::greaterThan(tlo, mhi + glm::vec3(tol))) || glm::any(glm::greaterThan(mlo, thi + glm::vec3(tol)))) continue;
                    const std::vector<glm::vec3> o2 = overlapOnTriangle({ mine.p[0], mine.p[1], mine.p[2] }, t.p[0], t.p[1], t.p[2]);
                    const float a = polygonArea(o2);
                    if (a <= 0.0f) continue;
                    share[k] += a;
                    at[k] += polygonCentre(o2) * a;
                    total += a;
                }
            }
        if (total < 0.25f * old.area) {
            // Faces that don't line up (a voxel piece's steps): shared out by
            // each child's face on the plane, or all to the nearest child.
            float sum = 0.0f;
            for (float a : flat) sum += a;
            if (sum <= 0.0f) {
                size_t best = 0;
                float bd = 1e30f;
                for (size_t k = 0; k < kids.size(); ++k) {
                    const float d = glm::length(kids[k].centre - old.centre);
                    if (d < bd) {
                        bd = d;
                        best = k;
                    }
                }
                flat[best] = 1.0f;
                sum = 1.0f;
            }
            for (size_t k = 0; k < kids.size(); ++k) {
                share[k] = old.area * flat[k] / sum;
                at[k] = old.centre * share[k];
            }
        }
        for (size_t k = 0; k < kids.size(); ++k) {
            if (share[k] <= 0.0f) continue;
            RigidFracture::Bond b;
            const uint32_t me = base + uint32_t(k);
            b.a = std::min(me, nb);
            b.b = std::max(me, nb);
            b.area = share[k];
            b.centre = at[k] / share[k];
            b.normal = b.a == me ? out : -out;
            b.health = old.health; // the damage it had taken (broken stays broken)
            made.push_back(b);
        }
        // The neighbour's crack faces towards the parent now face the child they touch.
        RigidFracture::Chunk& nn = f.chunks[nb];
        for (size_t t = 0; t < nn.crackFaceNeighbour.size(); ++t) {
            if (nn.crackFaceNeighbour[t] != c || t * 3 + 2 >= nn.crackFaces.size()) continue;
            const glm::vec3 mid = (nn.crackFaces[t * 3] + nn.crackFaces[t * 3 + 1] + nn.crackFaces[t * 3 + 2]) / 3.0f;
            size_t best = 0;
            float bd = 1e30f;
            for (size_t k = 0; k < kidPlanes.size(); ++k) {
                // Outside the solid by the most any face plane says (<= 0: inside).
                float worst = -1e30f;
                for (const glm::vec4& pl : kidPlanes[k]) worst = std::max(worst, glm::dot(glm::vec3(pl), mid) - pl.w);
                if (worst < bd) {
                    bd = worst;
                    best = k;
                }
                if (bd <= 1e-4f) break;
            }
            nn.crackFaceNeighbour[t] = base + uint32_t(best);
        }
        f.bonds[bi].health = 0.0f; // the parent is gone: its bonds with it
    }
    std::vector<uint32_t> out;
    const uint32_t root = c < o.rootOf.size() ? o.rootOf[c] : c;
    for (size_t k = 0; k < kids.size(); ++k) {
        f.chunks.push_back(std::move(kids[k]));
        o.rootOf.push_back(root);
        out.push_back(base + uint32_t(k));
    }
    f.bondsOfChunk.resize(f.chunks.size());
    for (const RigidFracture::Bond& b : made) {
        const uint32_t i = uint32_t(f.bonds.size());
        f.bonds.push_back(b);
        f.bondsOfChunk[b.a].push_back(i);
        f.bondsOfChunk[b.b].push_back(i);
    }
    return out;
}

// A charge with a push stuck on or lying against an object (within blastContact m of a piece) cuts the pieces of its
// core (chargeCore x its radius) to about chargeCut, as crackHit does, so what it throws is rubble, not a few slabs.
void RigidBreakables::cutRoundCharges(ObjectId id, Object& o, const std::vector<Blast>& blasts) {
    if (o.follower) return;
    Options::Fracture& F = o.options.fracture;
    for (const Blast& b : blasts) {
        if (b.push <= 0.0f || glm::dot(b.dir, b.dir) > 0.0f) continue; // a hammer's burst cuts with its crack
        const float core = chargeCore * b.radius;
        if (!(core >= 2.0f * chargeCut)) continue;
        const size_t bodies = o.bodies.size(); // cutting adds bodies only by splitting later
        for (size_t k = 0; k < bodies; ++k) {
            const glm::mat4 inv = glm::inverse(m_world.transform(o.bodies[k].body));
            const glm::vec3 local = glm::vec3(inv * glm::vec4(b.point, 1.0f));
            float nearest = 1e30f;
            for (uint32_t c : o.bodies[k].chunks) {
                glm::vec3 lo, hi;
                boundsOf(o.fracture.chunks[c].hull, lo, hi);
                nearest = std::min(nearest, boxDistance(local, lo, hi));
            }
            if (nearest > blastContact) continue;
            const Options::Fracture keep = F;
            F.smallest = chargeCut;
            F.smallestPiece = std::min(F.smallestPiece, 0.5f * chargeCut);
            F.maxReach = core;
            F.chunksPerHit = std::max<size_t>(F.chunksPerHit, 12);
            F.extent = 1.0f;      // cut the core, not past it
            F.growth = std::min(F.growth, 0.15f); // the pieces stay rubble out to the core's edge
            F.piecesPerHit = 60;  // a charge's cost stays in a frame
            m_forceCut = true;
            fractureBody(id, o, k, local, o.fracture.centreOf(o.bodies[k].chunks) - local, std::max(b.impulse, 1.0f), 0.0f, core, 0.0f, F.hitterYoung);
            m_forceCut = false;
            F = keep;
        }
    }
}

size_t RigidBreakables::fractureBody(ObjectId id, Object& o, size_t index, const glm::vec3& local, const glm::vec3& localDir, float impulse, float speed,
                                     float reach, float contactRadius, float hitterYoung, float* crater) {
    const Options::Fracture& F = o.options.fracture;
    RigidFracture& f = o.fracture;
    if ((!F.enabled && !m_forceCut) || o.follower || index >= o.bodies.size() || f.chunks.size() >= F.maxChunks) return 0;
    if (o.bodies[index].chunks.size() + F.maxCells * F.chunksPerHit > 4000) return 0; // a body holds 4096
    // The piece it landed on says what it is made of.
    uint32_t hit = UINT32_MAX;
    float best = 1e30f;
    std::vector<std::pair<float, uint32_t>> near;
    near.reserve(o.bodies[index].chunks.size());
    for (uint32_t c : o.bodies[index].chunks) {
        const auto& [lo, hi] = o.boxOf(c);
        const float d = boxDistance(local, lo, hi);
        near.emplace_back(d, c);
        if (d < best) {
            best = d;
            hit = c;
        }
    }
    if (hit == UINT32_MAX) return 0;
    const RigidFracture::Material* m = f.materials.empty() ? nullptr : &f.materials[std::min<size_t>(f.chunks[hit].material, f.materials.size() - 1)];
    const ImpactPatternKind kind = m ? m->pattern : F.pattern;
    const float young = m ? m->young : F.young, poisson = m ? m->poisson : F.poisson;
    const float tensile = m ? m->limits.tension : F.tensile, crush = m ? m->crushEnergy : F.crushEnergy;
    if ((m && m->strength >= 1.0e8f) || crush >= 1.0e11f) return 0; // steel doesn't shatter
    // Laminated glass isn't cut into crumbs where it is hit: its film holds the glass, so it only cracks between the
    // pieces it has (the bonds break and RigidBreakables::hangLaminated keeps them hanging together).
    if (m && m->laminated) return 0;
    // A bending material (steel) isn't cut either: a big hit bends it where it lands (RigidBreakables::bendHinges).
    if (m && m->bend > 0.0f) return 0;
    float r = reach;
    if (!(r > 0.0f)) {
        const float v = std::max(speed, 0.1f);
        const float mass = impulse / v;
        const float t = hertzContactTime(young, poisson, hitterYoung, 0.3f, mass, contactRadius > 0.0f ? contactRadius : F.contactRadius, v);
        r = F.reachScale * impactReach(impulse, t, tensile, 0.5f * impulse * v, crush);
    }
    r = std::min(r, F.maxReach);
    const float smallest = std::max(F.smallest, 0.005f);
    if (!(r >= 1.5f * smallest)) return 0;
    // The pieces in reach big enough to cut, nearest first.
    const float minSize = 2.0f * std::max(smallest, F.smallestPiece);
    std::sort(near.begin(), near.end());
    std::vector<uint32_t> cands;
    for (const auto& [d, c] : near) {
        if (d >= r || cands.size() >= F.chunksPerHit) break;
        const auto& [lo, hi] = o.boxOf(c);
        // At least two of the pattern's cells across where it is, or it would
        // only be cut into a big piece and slivers (Müller's welding, early).
        const float cell = smallest + F.growth * d + (d > r ? 2.0f * F.growth * (d - r) : 0.0f);
        if (std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) >= std::max(minSize, 2.0f * cell)) cands.push_back(c);
    }
    if (cands.empty()) return 0;

    ImpactPatternOptions po;
    po.kind = kind;
    po.smallest = smallest;
    po.growth = F.growth;
    po.reach = r;
    po.extent = std::max(r * F.extent, 2.0f * smallest);
    po.maxCells = F.maxCells;
    po.direction = glm::length(localDir) > 1e-6f ? localDir : glm::vec3(0.0f, -1.0f, 0.0f);
    // The same hits give the same cuts: the pattern's spin from the hit
    // number and where it landed (to the millimetre).
    const glm::ivec3 q = glm::ivec3(glm::round(local * 1000.0f));
    po.seed = (o.fractureSeed++ * 2654435761u) ^ (uint32_t(q.x) * 73856093u) ^ (uint32_t(q.y) * 19349663u) ^ (uint32_t(q.z) * 83492791u) ^ id;
    if (kind == ImpactPatternKind::Splinters) {
        // Along the grain: the hit piece's longest side.
        glm::vec3 lo, hi;
        boundsOf(f.chunks[hit].hull, lo, hi);
        const glm::vec3 e = hi - lo;
        po.grain = e.x >= e.y && e.x >= e.z ? glm::vec3(1, 0, 0) : e.y >= e.z ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
        po.stretch = F.splinterStretch;
    } else if (kind == ImpactPatternKind::Shards && o.options.structural && F.stressStretch > 1.0f && !o.stress.bonds.empty()) {
        // Hahn 2016 §3: cracks open across the largest tension. The bonds round
        // the hit that are pulled (weight hanging on them, a bent slab's
        // stretched side) give it.
        glm::mat3 sigma(0.0f);
        float top = 0.0f;
        for (const StressSolver::Bond& b : o.stress.bonds) {
            if (b.broken || b.area <= 0.0f) continue;
            const float d = glm::length(b.centre - local);
            if (d > 2.0f * r) continue;
            const float pull = std::max(0.0f, -glm::dot(b.force, b.normal)) / b.area;
            sigma += (pull * (1.0f - 0.5f * d / r)) * glm::outerProduct(b.normal, b.normal);
        }
        const glm::vec3 axis = largestPrincipal(sigma, &top);
        if (top > 0.05f * tensile) {
            po.grain = axis;
            po.stretch = 1.0f / F.stressStretch;
        }
    }
    const ImpactPattern pattern = makeImpactPattern(local, po);

    Piece& p = o.bodies[index];
    std::vector<uint32_t> chunks = p.chunks;
    size_t madeNow = 0;
    std::vector<glm::vec3> dust;
    for (uint32_t c : cands) {
        if (f.chunks.size() >= F.maxChunks || madeNow >= F.piecesPerHit) break;
        const std::vector<uint32_t> kids = cutChunk(o, c, pattern, dust);
        if (kids.empty()) continue;
        chunks.erase(std::find(chunks.begin(), chunks.end(), c));
        chunks.insert(chunks.end(), kids.begin(), kids.end());
        madeNow += kids.size();
    }
    if (!madeNow) return 0;
    const glm::mat4 toWorld = m_world.transform(p.body);
    for (const glm::vec3& d : dust) m_dust.push_back(glm::vec3(toWorld * glm::vec4(d, 1.0f)));
    if (m_dust.size() > 4096) m_dust.erase(m_dust.begin(), m_dust.end() - 4096);
    // The body again, the same place and motion, with the new pieces.
    const glm::vec3 pos = m_world.position(p.body);
    const glm::quat rot = m_world.rotation(p.body);
    const glm::vec3 vel = m_world.velocity(p.body), spin = m_world.angularVelocity(p.body);
    const bool fixed = isFixed(o, chunks);
    if (p.chunks.size() == 1 && !p.fixed && m_debris) --m_debris; // a single piece was debris; now it is several
    m_owner.erase(p.body);
    m_world.remove(p.body);
    std::sort(chunks.begin(), chunks.end());
    // Bodies hold their pieces' centre as given: a compound's origin is the object's, so pos/rot stay right.
    const BodyId b = makeBody(o, chunks, pos, rot, fixed ? glm::vec3(0.0f) : vel, fixed ? glm::vec3(0.0f) : spin, fixed);
    p.chunks = std::move(chunks);
    p.fixed = fixed;
    p.body = b;
    p.rubble = b != RigidWorld::kNoBody && m_world.isDebris(b);
    p.lain = 0.0f;
    if (b != RigidWorld::kNoBody) {
        m_owner[b] = id;
    } else {
        o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(index)); // the world is full: those pieces are gone
    }
    reindex(o);
    ++o.version;
    if (!o.lastVelocity.empty()) o.lastVelocity.resize(f.chunks.size(), glm::vec3(0.0f, std::numeric_limits<float>::quiet_NaN(), 0.0f));
    o.stressDirty = true; // the solver's nodes stay the roots (stepStress)
    ++m_fractures;
    m_fracturePieces += madeNow;
    if (crater) *crater = r;
    return madeNow;
}

size_t RigidBreakables::fractureAt(ObjectId id, const glm::vec3& worldPoint, const glm::vec3& dir, float impulse, float speed, float reach,
                                   float contactRadius, float* crater) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    Object& o = it->second;
    if (!o.options.fracture.enabled || o.follower) return 0;
    Stopwatch sw;
    size_t index = 0;
    float best = 1e30f;
    for (size_t b = 0; b < o.bodies.size(); ++b) {
        const glm::mat4 m = m_world.transform(o.bodies[b].body);
        for (uint32_t c : o.bodies[b].chunks) {
            const float d = glm::length(glm::vec3(m * glm::vec4(o.fracture.chunks[c].centre, 1.0f)) - worldPoint);
            if (d < best) {
                best = d;
                index = b;
            }
        }
    }
    if (o.bodies.empty()) return 0;
    const glm::mat4 inv = glm::inverse(m_world.transform(o.bodies[index].body));
    const size_t n = fractureBody(id, o, index, glm::vec3(inv * glm::vec4(worldPoint, 1.0f)), glm::mat3(inv) * dir, impulse, speed, reach, contactRadius,
                                  o.options.fracture.hitterYoung, crater);
    m_fractureMs += sw.ms();
    return n;
}


// --- Cracks that grow hit by hit (Kees 2026-11-25). One spot: where it was first hit and which way, how many
// hits, how deep. Each hit cuts the pieces round it (fractureBody, with the crack's own smallest piece), then
// every piece of the held body inside the crack's cylinder (its radius growing per hit, its depth a share of
// the object's thickness per hit) is moved in and tipped: their broken faces show as splits. When the crack
// is through, the next hit breaks every bond of the cracked pieces and throws them along the swing.
const std::vector<RigidBreakables::CrackField>& RigidBreakables::crackFields() {
    static const std::vector<CrackField> fields = {
        { "spot", "Same spot", "Metres: a hit this near an earlier crack makes that crack deeper and wider; further off, it starts a new crack.", 0.05f, 2.0f, &CrackSettings::spot },
        { "width", "Crack width", "Metres: the radius of the crack the first hit makes. Bigger: a wider crack and more pieces in it.", 0.02f, 1.5f, &CrackSettings::width },
        { "widen", "Widen per hit", "Each further hit on the same spot makes the crack this share of its first width wider (0.3: 30% per hit).", 0.0f, 3.0f, &CrackSettings::widen },
        { "hits", "Hits to go through", "How many hits it takes for a crack to reach the other side. The hit after that breaks the pieces out.", 1.0f, 20.0f, &CrackSettings::hits },
        { "open", "Crack opening", "Metres the cracked pieces are pushed in at the middle of the crack. Bigger: wider, darker splits.", 0.0f, 0.1f, &CrackSettings::open },
        { "tilt", "Piece tilt", "Degrees the cracked pieces are tipped, so the splits between them catch the light. 0: pushed straight in.", 0.0f, 30.0f, &CrackSettings::tilt },
        { "burst", "Break-out speed", "Metres a second the pieces fly at when a crack that is through is hit again.", 0.0f, 40.0f, &CrackSettings::burst },
        { "spall", "Break-out towards you", "Share of the break-out speed the front third of the crack flies back out of the hit face at, spread wide (the rest goes through). 0: everything goes through, the hitter sees only the hole.", 0.0f, 1.0f, &CrackSettings::spall },
        { "cut", "Crack: smallest piece", "Metres: the size of the pieces a hit cuts at its middle (bigger further out). 0: no cutting, the crack uses the pieces the object has.", 0.0f, 0.5f, &CrackSettings::cut },
        { "maxThrough", "Thickest to go through", "Metres: a crack never goes through anything thicker than this (a bunker, a dam); it only cracks.", 0.05f, 5.0f, &CrackSettings::maxThrough },
    };
    return fields;
}

namespace {
// A number 0..1 from a piece's index: the same piece moves the same way every time.
float crackNoise(uint32_t c, uint32_t salt) {
    uint32_t h = c * 2654435761u ^ salt * 2246822519u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return float(h & 0xffffu) / 65535.0f;
}
} // namespace

RigidBreakables::CrackHit RigidBreakables::crackHit(const glm::vec3& worldPoint, const glm::vec3& dirIn, float impulse, float reach) {
    CrackHit out;
    if (!(glm::dot(dirIn, dirIn) > 1e-12f)) return out;
    const CrackSettings& K = crack;
    // The object, and its held body, with a piece nearest the point.
    ObjectId id = 0;
    size_t index = 0;
    float best = std::max(reach, 0.0f);
    for (auto& [oid, o] : m_objects) {
        if (o.follower) continue;
        for (size_t b = 0; b < o.bodies.size(); ++b) {
            if (!o.bodies[b].fixed) continue;
            const glm::mat4 inv = glm::inverse(m_world.transform(o.bodies[b].body));
            const glm::vec3 local = glm::vec3(inv * glm::vec4(worldPoint, 1.0f));
            for (uint32_t c : o.bodies[b].chunks) {
                const auto& [lo, hi] = o.boxOf(c);
                const float d = boxDistance(local, lo, hi);
                if (d < best) {
                    best = d;
                    id = oid;
                    index = b;
                }
            }
        }
    }
    if (!id) return out;
    Object& o = m_objects[id];
    out.object = id;
    glm::mat4 inv = glm::inverse(m_world.transform(o.bodies[index].body));
    const glm::vec3 local = glm::vec3(inv * glm::vec4(worldPoint, 1.0f));
    const glm::vec3 dir = glm::normalize(glm::mat3(inv) * dirIn);
    // The spot: an earlier crack this near (and hit from about the same side), or a new one.
    Object::CrackSpot* spot = nullptr;
    float nearest = K.spot;
    for (Object::CrackSpot& s : o.cracks) {
        const float d = glm::length(s.point - local);
        if (d <= nearest && glm::dot(s.dir, dir) > 0.3f) {
            nearest = d;
            spot = &s;
        }
    }
    if (!spot) {
        o.cracks.push_back({ local, dir, 0, 0.0f, 0.0f });
        spot = &o.cracks.back();
    }
    ++spot->hits;
    out.hits = spot->hits;
    const glm::vec3 axis = spot->dir;
    const float radius = K.width * (1.0f + K.widen * float(spot->hits - 1));
    // Along the axis: where the object starts and ends round the crack's line.
    auto across = [&](const glm::vec3& p) { return glm::length((p - spot->point) - axis * glm::dot(p - spot->point, axis)); };
    auto thickness = [&](const std::vector<uint32_t>& chunks) {
        float lo = 1e30f, hi = -1e30f;
        for (uint32_t c : chunks) {
            const RigidFracture::Chunk& ch = o.fracture.chunks[c];
            if (across(ch.centre) > radius + 0.5f * std::cbrt(std::max(ch.volume, 1e-9f))) continue;
            for (const glm::vec3& h : ch.hull) {
                const float t = glm::dot(h - spot->point, axis);
                lo = std::min(lo, t);
                hi = std::max(hi, t);
            }
        }
        return std::pair<float, float>(std::max(lo, -0.05f), hi);
    };
    // The crack through already: this hit breaks it out.
    if (spot->thick <= 0.0f) {
        const auto [entry, back] = thickness(o.bodies[index].chunks);
        spot->thick = std::max(back - std::max(entry, 0.0f), 1e-3f);
    }
    const float thick = spot->thick;
    const bool canGoThrough = thick <= K.maxThrough;
    if (canGoThrough && spot->depth >= thick - 1e-4f) {
        std::vector<uint32_t> loose;
        for (uint32_t c : o.bodies[index].chunks)
            // The crack's own pieces: inside it and no bigger than it (a big piece it only reaches into stays in
            // the wall; cloud film 2026-11-25: those came out too and the wall above fell in).
            if (c < o.cracked.size() && o.cracked[c] && across(o.fracture.chunks[c].centre) <= radius &&
                std::cbrt(std::max(o.fracture.chunks[c].volume, 0.0f)) <= radius)
                loose.push_back(c);
        if (loose.empty()) return out;
        std::vector<uint8_t> isLoose(o.fracture.chunks.size(), 0);
        for (uint32_t c : loose) isLoose[c] = 1;
        for (RigidFracture::Bond& b : o.fracture.bonds)
            if (!b.broken() && (isLoose[b.a] || isLoose[b.b])) b.health = 0.0f;
        for (uint32_t c : loose) {
            o.cracked[c] = 0;
            o.crackMove[c] = glm::mat4(1.0f);
        }
        const glm::vec3 spotPoint = spot->point; // the spot goes now
        o.cracks.erase(o.cracks.begin() + (spot - o.cracks.data()));
        const glm::vec3 swing = glm::normalize(dirIn);
        split(id, o, index, worldPoint, glm::vec3(0.0f), 0.0f);
        for (Piece& p : o.bodies) {
            if (p.fixed || p.chunks.empty() || !isLoose[p.chunks.front()]) continue;
            const glm::vec3 at = glm::vec3(m_world.transform(p.body) * glm::vec4(o.fracture.centreOf(p.chunks), 1.0f));
            const glm::vec3 d = at - worldPoint;
            const glm::vec3 side = d - swing * glm::dot(d, swing);
            // The front third of the crack spalls back out of the hit face, spread wide (as concrete and brick do
            // under a sledge: the face bursts towards the hitter, the core is punched through); the rest flies along
            // the swing, spread by where it is round the hit (as a blast with a dir).
            const bool front = K.spall > 0.0f && glm::dot(o.fracture.centreOf(p.chunks) - spotPoint, axis) < thick / 3.0f;
            const glm::vec3 to = front ? glm::normalize(-swing + 1.5f * side / std::max(radius, 0.05f) + glm::vec3(0.0f, 0.35f, 0.0f))
                                       : glm::normalize(swing * blastCone + side + glm::vec3(0.0f, 0.15f, 0.0f));
            const float speed = K.burst * (front ? K.spall : 1.0f) * (0.8f + 0.4f * crackNoise(p.chunks.front(), 7u));
            if (front) ++out.spalled;
            m_world.addImpulse(p.body, to * (m_world.mass(p.body) * speed), at);
            if (burstHold > 0.0f) m_bursting.push_back({ p.body, to, speed, burstHold, std::max(burstHold, burstQuiet) });
            if (o.options.singlesAreDebris && p.chunks.size() == 1 && !p.rubble) {
                m_world.setDebris(p.body, true);
                p.rubble = true;
                p.lain = 0.0f;
            }
            ++out.flew;
        }
        out.depth = 1.0f;
        ++o.version;
        m_settled = m_calming = m_down = m_sinceBreak = 0.0f;
        trimDebris();
        return out;
    }
    // Deeper by a share of the thickness.
    spot->depth = std::min(thick, spot->depth + thick / std::max(K.hits, 1.0f));
    if (!canGoThrough) spot->depth = std::min(spot->depth, 0.8f * thick);
    // Cut the pieces round the hit, at the front of the crack.
    if (K.cut > 0.0f && !o.follower) {
        Options::Fracture& F = o.options.fracture;
        const Options::Fracture keep = F;
        F.smallest = K.cut;
        F.smallestPiece = std::min(F.smallestPiece, 0.5f * K.cut);
        F.maxReach = std::max(F.maxReach, radius);
        F.chunksPerHit = std::max<size_t>(F.chunksPerHit, 6);
        F.extent = 1.2f;       // cut round the crack, not far past it
        F.piecesPerHit = 24;   // a hit's cost stays small, and the rubble a crack throws countable
        m_forceCut = true;
        const glm::vec3 at = spot->point + axis * std::max(0.0f, spot->depth - thick / std::max(K.hits, 1.0f));
        out.cut = fractureBody(id, o, index, at, axis, std::max(impulse, 1.0f), 8.0f, radius, 0.0f, F.hitterYoung);
        m_forceCut = false;
        F = keep;
    }
    // The held body round the spot again (cutting remade it).
    index = o.bodies.size();
    best = 1e30f;
    for (size_t b = 0; b < o.bodies.size(); ++b) {
        if (!o.bodies[b].fixed) continue;
        for (uint32_t c : o.bodies[b].chunks) {
            const float d = glm::length(o.fracture.chunks[c].centre - spot->point);
            if (d < best) {
                best = d;
                index = b;
            }
        }
    }
    o.crackMove.resize(o.fracture.chunks.size(), glm::mat4(1.0f));
    o.cracked.resize(o.fracture.chunks.size(), 0);
    if (index < o.bodies.size()) {
        const float depthShare = spot->depth / thick;
        for (uint32_t c : o.bodies[index].chunks) {
            const RigidFracture::Chunk& ch = o.fracture.chunks[c];
            const float r = across(ch.centre);
            if (r > radius) continue; // before its corners are looked at: most of a house is nowhere near the crack
            const float along = glm::dot(ch.centre - spot->point, axis);
            // In the crack: within its radius and its depth (a piece reaches in if any of it is in front of the depth).
            float front = 1e30f;
            for (const glm::vec3& h : ch.hull) front = std::min(front, glm::dot(h - spot->point, axis));
            if (r > radius || front > spot->depth) continue;
            o.cracked[c] = 1;
            ++out.cracked;
            // Pushed in most at the middle and the front, tipped about the line across the crack.
            const float fall = (1.0f - r / std::max(radius, 1e-3f)) * (1.0f - 0.5f * std::clamp(along / thick, 0.0f, 1.0f));
            const float amount = K.open * fall * (0.5f + 0.5f * depthShare) * (0.6f + 0.8f * crackNoise(c, 1u));
            glm::vec3 side = (ch.centre - spot->point) - axis * glm::dot(ch.centre - spot->point, axis);
            if (glm::length(side) < 1e-4f) side = glm::vec3(crackNoise(c, 2u) - 0.5f, crackNoise(c, 3u) - 0.5f, crackNoise(c, 4u) - 0.5f);
            glm::vec3 turn = glm::cross(axis, side);
            if (glm::length(turn) < 1e-6f) turn = glm::abs(axis.y) < 0.9f ? glm::cross(axis, glm::vec3(0, 1, 0)) : glm::cross(axis, glm::vec3(1, 0, 0));
            turn = glm::normalize(turn);
            const float angle = glm::radians(K.tilt) * fall * (crackNoise(c, 5u) * 2.0f - 0.3f);
            const glm::mat4 rot = glm::mat4_cast(glm::angleAxis(angle, turn));
            glm::mat4 m(1.0f);
            m = glm::translate(m, ch.centre + axis * amount);
            m = m * rot;
            m = glm::translate(m, -ch.centre);
            o.crackMove[c] = m;
        }
        out.depth = depthShare;
        out.through = canGoThrough && spot->depth >= thick - 1e-4f;
    }
    ++o.version;
    return out;
}

bool RigidBreakables::chunkCracked(ObjectId id, uint32_t chunk) const {
    auto it = m_objects.find(id);
    return it != m_objects.end() && chunk < it->second.cracked.size() && it->second.cracked[chunk] && chunkHeld(id, chunk);
}

void RigidBreakables::clearCracks(ObjectId id) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return;
    it->second.cracks.clear();
    it->second.cracked.clear();
    it->second.crackMove.clear();
    ++it->second.version;
}

} // namespace kke
