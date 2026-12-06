#include "Demolition.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace khy_destruct {

FrameBuilding frameBuilding(int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel) {
    FrameBuilding out;
    const float colH = 3.0f, slabT = 0.25f, col = steel ? 0.26f : 0.4f, wallT = 0.2f, girder = 0.22f;
    const float half = float(bays) * span * 0.5f;
    out.storey = colH + slabT;
    out.materials.resize(3);
    khy::structureMaterial("concrete", out.materials[0]);
    khy::structureMaterial("brick", out.materials[1]);
    khy::structureMaterial("steel", out.materials[2]);
    std::vector<khy::StructurePart>& parts = out.parts;
    uint32_t seed = 11;
    for (int f = 0; f < floors; ++f) {
        const float y0 = float(f) * (colH + slabT);
        for (int i = 0; i <= bays; ++i)
            for (int j = 0; j <= bays; ++j) {
                khy::StructurePart c;
                c.centre = glm::vec3(-half + float(i) * span, y0 + colH * 0.5f, -half + float(j) * span);
                c.size = glm::vec3(col, steel ? colH - girder : colH, col);
                if (steel) c.centre.y -= girder * 0.5f;
                c.chunk = 0.75f; // steel: slices it can bend between (task 27); concrete: pieces it breaks into
                c.material = steel ? 2 : 0;
                c.seed = seed++;
                parts.push_back(c);
                out.columns.push_back({ glm::vec3(c.centre.x, y0, c.centre.z), f, i > 0 && i < bays && j > 0 && j < bays });
            }
        if (steel) {
            // Girders along every grid line just under the slab, on the columns' heads.
            for (int i = 0; i <= bays; ++i)
                for (int axis = 0; axis < 2; ++axis) {
                    khy::StructurePart g;
                    const float at = -half + float(i) * span;
                    g.centre = axis == 0 ? glm::vec3(0.0f, y0 + colH - girder * 0.5f, at) : glm::vec3(at, y0 + colH - girder * 0.5f, 0.0f);
                    g.size = axis == 0 ? glm::vec3(2.0f * half + col, girder, col * 0.8f) : glm::vec3(col * 0.8f, girder, 2.0f * half + col);
                    g.chunk = 0.75f; // slices: a hard hit kinks a girder there (task 27)
                    if (axis == 1) {
                        // Between the x girders, not through them.
                        for (int j = 0; j < bays; ++j) {
                            khy::StructurePart piece = g;
                            piece.size.z = span - col * 0.8f;
                            piece.centre.z = -half + (float(j) + 0.5f) * span;
                            piece.material = 2;
                            parts.push_back(piece);
                        }
                        continue;
                    }
                    g.material = 2;
                    parts.push_back(g);
                }
        }
        khy::StructurePart slab;
        slab.centre = glm::vec3(0.0f, y0 + colH + slabT * 0.5f, 0.0f);
        slab.size = glm::vec3(2.0f * half + col, slabT, 2.0f * half + col);
        slab.chunk = 1.4f;
        slab.seed = seed++;
        parts.push_back(slab);
        if (f < wallsFrom) continue;
        for (int side = 0; side < 4; ++side)
            for (int i = 0; i < bays; ++i) {
                khy::StructurePart w;
                const float along = -half + (float(i) + 0.5f) * span;
                const float edge = (side & 1) ? half : -half;
                const float wallH = steel ? colH - girder : colH; // under the girders
                w.centre = side < 2 ? glm::vec3(along, y0 + wallH * 0.5f, edge) : glm::vec3(edge, y0 + wallH * 0.5f, along);
                w.size = side < 2 ? glm::vec3(span - col, wallH, wallT) : glm::vec3(wallT, wallH, span - col);
                w.material = 1;
                w.chunk = wallChunk;
                w.seed = seed++;
                parts.push_back(w);
            }
    }
    out.structureOptions.cell = 0.1f;
    out.structureOptions.bend = true; // steel columns and girders kink where the wrecking ball lands (task 27)
    out.structureOptions.maxPiecesPerPart = 48;
    khy::RigidBreakables::Options& o = out.options;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    // A building gives fast once it goes: more joints may give per step
    // and the solver gets a bigger budget, so the slabs round a cut core
    // crack and sag before the outside columns go.
    o.maxStressBreaks = 24;
    o.stressIterations = 192;
    // What drops lands hard and breaks up where it lands (RigidBreakables::Options::landingCrush):
    // the floors above the charges pancake into the ones below instead of standing a storey lower.
    o.landingCrush = 0.005f;
    return out;
}

std::vector<Charge> implosionCharges(const FrameBuilding& b, const glm::vec3& origin, int floors, float outerDelay) {
    std::vector<Charge> out;
    for (const FrameBuilding::Column& c : b.columns) {
        if (c.floor >= floors) continue;
        for (const float h : { 0.5f, 1.5f, 2.5f }) {
            Charge ch;
            ch.at = origin + c.foot + glm::vec3(0.0f, h, 0.0f);
            ch.delay = c.inner ? 0.0f : outerDelay;
            out.push_back(ch);
        }
    }
    return out;
}

size_t fireDue(std::vector<Charge>& charges, float since, khy::ScriptBreakables& breakables, const std::vector<uint32_t>& objects, float power,
               std::vector<glm::vec3>* dust, std::vector<glm::vec3>* fired) {
    std::vector<khy::RigidBreakables::Blast> due;
    std::vector<glm::vec3> at;
    for (Charge& c : charges) {
        if (c.fired || since < c.delay) continue;
        c.fired = true;
        // A cutting charge: it shatters the column where it sits (a column
        // piece's bonds are ~0.16 m^2 of concrete) and throws the bits a little.
        due.push_back({ c.at, 2500.0f * power, 0.9f, 8.0f * power });
        at.push_back(c.at);
    }
    if (due.empty()) return 0;
    // A cutting charge severs the column where it sits: every joint of the
    // column pieces round it goes (a piece is ~0.75 m of a 0.4 m column),
    // whatever else the blast does.
    khy::RigidBreakables& rb = breakables.rigid();
    for (uint32_t id : objects) {
        const khy::RigidFracture* f = rb.fracture(id);
        if (!f) continue;
        std::vector<std::pair<uint32_t, uint32_t>> cut;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (!rb.chunkPresent(id, c)) continue;
            const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            bool near = false;
            for (const glm::vec3& a : at)
                if (glm::length(glm::vec2(centre.x - a.x, centre.z - a.z)) < 0.25f && std::fabs(centre.y - a.y) < 0.6f) near = true;
            if (!near) continue;
            for (uint32_t k : f->bondsOfChunk[c])
                if (!f->bonds[k].broken()) cut.emplace_back(f->bonds[k].a, f->bonds[k].b);
        }
        if (!cut.empty()) rb.applyBrokenBorders(id, cut);
    }
    rb.blast(due);
    // What the charge cut out of the column is gone (to dust), so what
    // stood on it has nothing left to stand on.
    for (const glm::vec3& c : at) rb.pulverize(c, 0.5f + 0.15f * power, 2, dust, true);
    if (fired) *fired = at;
    return at.size();
}

float highestPiece(const khy::RigidBreakables& rb, uint32_t object) {
    const khy::RigidFracture* f = rb.fracture(object);
    float top = -std::numeric_limits<float>::max();
    if (!f) return top;
    for (uint32_t c = 0; c < f->chunks.size(); ++c)
        if (rb.chunkPresent(object, c)) top = std::max(top, glm::vec3(rb.chunkTransform(object, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y);
    return top;
}

} // namespace khy_destruct

namespace khy_destruct {

Street street() {
    // A street is layers: asphalt in small pieces on gravel on packed soil.
    // The soil is held by the ground; the gravel and the asphalt only by
    // their joints, so the hammer breaks the asphalt up into lumps and
    // digs into the gravel under it.
    std::vector<khy::StructurePart> parts;
    std::vector<khy::RigidFracture::Material> mats(3);
    khy::structureMaterial("concrete", mats[0]);
    mats[0].name = "asphalt";
    mats[0].strength = 700.0f;
    khy::structureMaterial("stone", mats[1]);
    mats[1].name = "gravel";
    mats[1].strength = 250.0f;
    mats[1].density = 1800.0f;
    khy::structureMaterial("stone", mats[2]);
    mats[2].name = "soil";
    mats[2].density = 1600.0f;
    const float soil = 0.1f, gravel = 0.15f, asphalt = 0.08f;
    // One part per layer (tiles would leave straight seams a ray, or the
    // chisel, could slip down).
    khy::StructurePart a;
    a.centre = glm::vec3(0.0f, soil + gravel + asphalt * 0.5f, 0.0f);
    a.size = glm::vec3(4.0f, asphalt, 3.0f);
    a.chunk = 0.18f;
    a.seed = 31;
    parts.push_back(a);
    khy::StructurePart g = a;
    g.centre.y = soil + gravel * 0.5f;
    g.size.y = gravel;
    g.material = 1;
    g.chunk = 0.25f;
    g.seed = 32;
    parts.push_back(g);
    khy::StructurePart base;
    base.centre = glm::vec3(0.0f, soil * 0.5f, 0.0f);
    base.size = glm::vec3(4.0f, soil, 3.0f);
    base.material = 2;
    base.anchor = true;
    parts.push_back(base);
    khy::StructureOptions so;
    so.cell = 0.04f;
    so.maxPiecesPerPart = 200;
    Street out;
    out.fracture = khy::makeStructure(parts, mats, so);
    khy::RigidBreakables::Options& o = out.options;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = -1.0f; // the soil part is anchored
    o.mixedGrip = 1.0f;
    // A road lies on its soil: nothing in it gives under its own weight, but
    // every blow that breaks a joint starts the weight solve again. 16
    // iterations a frame instead of 64 spread it over more frames (cloud:
    // 2.5 ms on a frame with a break, about every fourth frame under the
    // breaker; task 132c).
    o.stressIterations = 16;
    return out;
}

namespace {
// How big a piece is: its longest side (a crumb is kCrumbSize or less).
constexpr float kCrumbSize = 0.05f;
float pieceSize(const khy::RigidBreakables& rb, uint32_t object, uint32_t chunk) {
    const khy::RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size()) return 1e9f;
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : f->chunks[chunk].hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
}
} // namespace

Blow hammerBlow(khy::RigidWorld& world, khy::ScriptBreakables& breakables, Wear& wear, const glm::vec3& from, const glm::vec3& dir, float reach,
                float power) {
    Blow out;
    khy::RigidBreakables& rb = breakables.rigid();
    // The chisel goes through crumbs (loose bits 5 cm or less) to the stone under them: since pieces weigh at least
    // 0.1 kg (RigidBreakables::Options::minPieceMass, 5 Dec) the dust no longer flies off, and a heap of it on a stone
    // took every blow (G299: 19 stones left under the breaker). Only crumbs and nothing under them: the crumb is hit.
    std::vector<khy::RigidWorld::BodyId> crumbs;
    const auto notACrumb = [&](khy::RigidWorld::BodyId id, khy::RigidWorld::Motion) {
        return std::find(crumbs.begin(), crumbs.end(), id) == crumbs.end();
    };
    khy::RigidWorld::RayHit hit = world.raycastWithDebris(from, dir, reach);
    for (khy::RigidWorld::RayHit first = hit; hit.hit && crumbs.size() < 8;) {
        uint32_t object = 0, chunk = 0;
        if (!pieceAt(rb, hit.body, hit.point, object, chunk) || rb.anchored(object, chunk) || pieceSize(rb, object, chunk) > kCrumbSize) break;
        crumbs.push_back(hit.body);
        hit = world.raycastWithDebris(from, dir, reach, notACrumb);
        uint32_t o2 = 0, c2 = 0;
        if (!hit.hit || !pieceAt(rb, hit.body, hit.point, o2, c2)) {
            hit = first; // under the crumbs only the ground: the crumb takes it
            break;
        }
    }
    if (!hit.hit) return out;
    out.hit = true;
    out.point = hit.point;
    out.normal = hit.normal;
    out.body = hit.body;
    const bool onPiece = pieceAt(rb, hit.body, hit.point, out.object, out.chunk);
    if (!onPiece || rb.anchored(out.object, out.chunk)) {
        // On the ground, or on what the ground holds (the road, its soil):
        // a loose lump half pressed into it, right at the chisel's edge,
        // still takes the blow (a ray down its middle can meet the ground
        // first; Kees: "some stones will just not break"; task 132c: lumps
        // sunk a centimetre into the soil, which no longer wears away).
        std::vector<khy::RigidWorld::BodyBox> near;
        world.bodiesInBox(hit.point - glm::vec3(0.06f, 0.1f, 0.06f), hit.point + glm::vec3(0.06f, 0.04f, 0.06f), near, true);
        float best = std::numeric_limits<float>::max();
        uint32_t lumpObject = 0, lumpChunk = 0;
        for (const khy::RigidWorld::BodyBox& b : near) {
            uint32_t object = 0, chunk = 0;
            if (b.motion == khy::RigidWorld::Motion::Static || b.id == hit.body || !pieceAt(rb, b.id, hit.point, object, chunk) ||
                rb.anchored(object, chunk))
                continue;
            const float d = glm::length(b.center - hit.point);
            if (d < best) {
                best = d;
                lumpObject = object;
                lumpChunk = chunk;
                out.body = b.id;
            }
        }
        if (lumpObject) {
            out.object = lumpObject;
            out.chunk = lumpChunk;
        } else if (!onPiece) {
            out.material = "ground";
            return out;
        }
    }
    out.material = wear.materialOf(out.object, out.chunk);
    // A breaker's chisel: ~25 N s a blow, driven in ~10 cm, so it works
    // the joints under the lump it sits on too, not only round its tip.
    // A loose lump takes no more than the chisel's own speed (~3 m/s): the
    // full 25 N s on a 1 kg bit of gravel sent it off at 25 m/s, through the
    // soil and the ground or 50 m up, and it never slept (task 132c: about
    // 170 of 200 bits awake under the breaker in the cloud, some falling for
    // ever under the yard).
    float push = 25.0f * power;
    if (!rb.anchored(out.object, out.chunk)) push = std::min(push, 3.0f * world.mass(out.body));
    rb.strike(out.object, hit.point + dir * 0.1f, dir * push, 0.25f);
    // A lump whose joints have mostly gone is rubble: it lifts out (the
    // last sliver of a joint doesn't hold a broken lump in a road). Not a
    // piece the ground holds (the street's soil): it is no lump, and its
    // last joints are what hold the rest of the street (task 132c: the
    // chisel reached the soil and all 113 held pieces came loose as one
    // body, 18-21 ms a frame from then on).
    if (const khy::RigidFracture* f = rb.fracture(out.object);
        f && out.chunk < f->bondsOfChunk.size() && rb.chunkPresent(out.object, out.chunk) && !f->chunks[out.chunk].anchor) {
        float total = 0.0f, gone = 0.0f;
        std::vector<std::pair<uint32_t, uint32_t>> rest;
        for (uint32_t k : f->bondsOfChunk[out.chunk]) {
            const khy::RigidFracture::Bond& bd = f->bonds[k];
            total += bd.area;
            if (bd.broken()) gone += bd.area;
            else rest.emplace_back(std::min(bd.a, bd.b), std::max(bd.a, bd.b));
        }
        if (!rest.empty() && total > 0.0f && gone >= 0.6f * total) rb.applyBrokenBorders(out.object, rest);
    }
    // Each blow wears the piece under the chisel: it crumbles out, and the
    // next blows go into what was behind it (through a wall, down a road).
    wear.add(out.object, out.chunk, 450.0f * power, hit.point, dir, hit.normal, &out.broke);
    return out;
}

ChiselRest chiselRest(const khy::RigidWorld& world, const glm::vec3& at, float radius, float above, float reach,
                      const std::function<bool(khy::RigidWorld::BodyId, khy::RigidWorld::Motion)>& accept) {
    ChiselRest out;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    bool middle = false;
    for (int i = 0; i <= (radius > 1e-4f ? kChiselRing : 0); ++i) {
        glm::vec3 from = at + up * above;
        if (i > 0) {
            const float a = 6.2831853f * static_cast<float>(i - 1) / static_cast<float>(kChiselRing);
            from += glm::vec3(std::cos(a), 0.0f, std::sin(a)) * radius;
        }
        const khy::RigidWorld::RayHit h = world.raycastWithDebris(from, -up, reach, accept);
        if (!h.hit) continue;
        if (i == 0) {
            out.middleY = h.point.y;
            middle = true;
        }
        out.y = out.hit ? std::max(out.y, h.point.y) : h.point.y;
        out.hit = true;
    }
    if (!middle) out.middleY = out.y;
    return out;
}

} // namespace khy_destruct
