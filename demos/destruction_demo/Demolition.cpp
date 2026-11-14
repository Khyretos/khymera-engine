#include "Demolition.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace kke_destruct {

FrameBuilding frameBuilding(int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel) {
    FrameBuilding out;
    const float colH = 3.0f, slabT = 0.25f, col = steel ? 0.26f : 0.4f, wallT = 0.2f, girder = 0.22f;
    const float half = float(bays) * span * 0.5f;
    out.storey = colH + slabT;
    out.materials.resize(3);
    kke::structureMaterial("concrete", out.materials[0]);
    kke::structureMaterial("brick", out.materials[1]);
    kke::structureMaterial("steel", out.materials[2]);
    std::vector<kke::StructurePart>& parts = out.parts;
    uint32_t seed = 11;
    for (int f = 0; f < floors; ++f) {
        const float y0 = float(f) * (colH + slabT);
        for (int i = 0; i <= bays; ++i)
            for (int j = 0; j <= bays; ++j) {
                kke::StructurePart c;
                c.centre = glm::vec3(-half + float(i) * span, y0 + colH * 0.5f, -half + float(j) * span);
                c.size = glm::vec3(col, steel ? colH - girder : colH, col);
                if (steel) c.centre.y -= girder * 0.5f;
                c.chunk = steel ? 0.0f : 0.75f;
                c.material = steel ? 2 : 0;
                c.seed = seed++;
                parts.push_back(c);
                out.columns.push_back({ glm::vec3(c.centre.x, y0, c.centre.z), f, i > 0 && i < bays && j > 0 && j < bays });
            }
        if (steel) {
            // Girders along every grid line just under the slab, on the columns' heads.
            for (int i = 0; i <= bays; ++i)
                for (int axis = 0; axis < 2; ++axis) {
                    kke::StructurePart g;
                    const float at = -half + float(i) * span;
                    g.centre = axis == 0 ? glm::vec3(0.0f, y0 + colH - girder * 0.5f, at) : glm::vec3(at, y0 + colH - girder * 0.5f, 0.0f);
                    g.size = axis == 0 ? glm::vec3(2.0f * half + col, girder, col * 0.8f) : glm::vec3(col * 0.8f, girder, 2.0f * half + col);
                    if (axis == 1) {
                        // Between the x girders, not through them.
                        for (int j = 0; j < bays; ++j) {
                            kke::StructurePart piece = g;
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
        kke::StructurePart slab;
        slab.centre = glm::vec3(0.0f, y0 + colH + slabT * 0.5f, 0.0f);
        slab.size = glm::vec3(2.0f * half + col, slabT, 2.0f * half + col);
        slab.chunk = 1.4f;
        slab.seed = seed++;
        parts.push_back(slab);
        if (f < wallsFrom) continue;
        for (int side = 0; side < 4; ++side)
            for (int i = 0; i < bays; ++i) {
                kke::StructurePart w;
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
    out.structureOptions.maxPiecesPerPart = 48;
    kke::RigidBreakables::Options& o = out.options;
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

size_t fireDue(std::vector<Charge>& charges, float since, kke::ScriptBreakables& breakables, const std::vector<uint32_t>& objects, float power,
               std::vector<glm::vec3>* dust, std::vector<glm::vec3>* fired) {
    std::vector<kke::RigidBreakables::Blast> due;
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
    kke::RigidBreakables& rb = breakables.rigid();
    for (uint32_t id : objects) {
        const kke::RigidFracture* f = rb.fracture(id);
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

float highestPiece(const kke::RigidBreakables& rb, uint32_t object) {
    const kke::RigidFracture* f = rb.fracture(object);
    float top = -std::numeric_limits<float>::max();
    if (!f) return top;
    for (uint32_t c = 0; c < f->chunks.size(); ++c)
        if (rb.chunkPresent(object, c)) top = std::max(top, glm::vec3(rb.chunkTransform(object, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y);
    return top;
}

} // namespace kke_destruct

namespace kke_destruct {

Street street() {
    // A street is layers: asphalt in small pieces on gravel on packed soil.
    // The soil is held by the ground; the gravel and the asphalt only by
    // their joints, so the hammer breaks the asphalt up into lumps and
    // digs into the gravel under it.
    std::vector<kke::StructurePart> parts;
    std::vector<kke::RigidFracture::Material> mats(3);
    kke::structureMaterial("concrete", mats[0]);
    mats[0].name = "asphalt";
    mats[0].strength = 700.0f;
    kke::structureMaterial("stone", mats[1]);
    mats[1].name = "gravel";
    mats[1].strength = 250.0f;
    mats[1].density = 1800.0f;
    kke::structureMaterial("stone", mats[2]);
    mats[2].name = "soil";
    mats[2].density = 1600.0f;
    const float soil = 0.1f, gravel = 0.15f, asphalt = 0.08f;
    // One part per layer (tiles would leave straight seams a ray, or the
    // chisel, could slip down).
    kke::StructurePart a;
    a.centre = glm::vec3(0.0f, soil + gravel + asphalt * 0.5f, 0.0f);
    a.size = glm::vec3(4.0f, asphalt, 3.0f);
    a.chunk = 0.18f;
    a.seed = 31;
    parts.push_back(a);
    kke::StructurePart g = a;
    g.centre.y = soil + gravel * 0.5f;
    g.size.y = gravel;
    g.material = 1;
    g.chunk = 0.25f;
    g.seed = 32;
    parts.push_back(g);
    kke::StructurePart base;
    base.centre = glm::vec3(0.0f, soil * 0.5f, 0.0f);
    base.size = glm::vec3(4.0f, soil, 3.0f);
    base.material = 2;
    base.anchor = true;
    parts.push_back(base);
    kke::StructureOptions so;
    so.cell = 0.04f;
    so.maxPiecesPerPart = 200;
    Street out;
    out.fracture = kke::makeStructure(parts, mats, so);
    kke::RigidBreakables::Options& o = out.options;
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

float toughness(const std::string& m) {
    if (m == "brick") return 5.5e5f;
    if (m == "concrete" || m == "asphalt") return 8.0e5f;
    if (m == "stone") return 9.0e5f;
    if (m == "wood") return 3.0e5f;
    if (m == "glass") return 1.5e5f;
    if (m == "gravel") return 3.0e5f;
    // Packed soil under a road: the chisel stops on it (it is the street's
    // anchor, one piece held by the ground; crumbled, everything bonded to
    // it would come loose at once).
    if (m == "soil") return 0.0f;
    return 0.0f; // steel, the ground
}

bool pieceAt(const kke::RigidBreakables& rb, kke::RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk) {
    object = chunk = 0;
    const uint32_t id = rb.ownerOf(body);
    const kke::RigidFracture* f = id ? rb.fracture(id) : nullptr;
    if (!f) return false;
    // The piece of that body nearest the point.
    uint32_t best = 0;
    float bd = std::numeric_limits<float>::max();
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (rb.bodyOf(id, c) != body) continue;
        const glm::vec3 at = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const float d = glm::dot(at - point, at - point);
        if (d < bd) {
            bd = d;
            best = c;
        }
    }
    object = id;
    chunk = best;
    return true;
}

namespace {

// The widest side of a piece (object space).
float pieceSize(const kke::RigidFracture::Chunk& c) {
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (const glm::vec3& p : c.hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
}

uint64_t key(uint32_t object, uint32_t chunk) { return (uint64_t(object) << 32) | chunk; }

} // namespace

std::string Wear::materialOf(uint32_t object, uint32_t chunk) const {
    const kke::RigidFracture* f = m_b.rigid().fracture(object);
    if (f && !f->materials.empty() && chunk < f->chunks.size()) return f->materials[std::min<size_t>(f->chunks[chunk].material, f->materials.size() - 1)].name;
    auto it = objectStuff.find(object);
    return it != objectStuff.end() ? it->second : "stone";
}

float Wear::worn(uint32_t object, uint32_t chunk) const {
    auto it = m_worn.find(key(object, chunk));
    return it == m_worn.end() ? 0.0f : it->second;
}

uint32_t Wear::crumble(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push) {
    kke::RigidBreakables& rb = m_b.rigid();
    const kke::RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size() || !rb.chunkPresent(object, chunk)) return 0;
    const float size = pieceSize(f->chunks[chunk]);
    const uint32_t made = m_b.crumble(object, chunk, std::max(0.035f, size / 3.0f), spread, push);
    if (made) {
        auto it = objectStuff.find(object);
        if (it != objectStuff.end()) objectStuff[made] = it->second; // a pane's or a plank's crumbs are glass, wood
    }
    return made;
}

void Wear::add(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal,
               std::vector<Broke>* broke) {
    kke::RigidBreakables& rb = m_b.rigid();
    const kke::RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size() || !rb.chunkPresent(object, chunk)) return;
    const std::string material = materialOf(object, chunk);
    const float tough = toughness(material);
    if (tough <= 0.0f) return;
    const float need = tough * scale * std::max(f->chunks[chunk].volume, 1e-6f);
    float& w = m_worn[key(object, chunk)];
    w += energy;
    if (w < need) return;
    const float left = w - need;
    m_worn.erase(key(object, chunk));
    // The bits spall off the face it was hit on, back the way the shot came,
    // and on through for what went through.
    Broke b;
    b.object = object;
    b.centre = glm::vec3(rb.chunkTransform(object, chunk) * glm::vec4(f->chunks[chunk].centre, 1.0f));
    b.left = left;
    b.material = material;
    const glm::vec3 push = normal * 1.5f + dir * std::min(4.0f, 0.5f + left * 0.0005f);
    if (!crumble(object, chunk, 1.2f, push)) {
        rb.takeChunk(object, chunk); // too small to cut again: it goes to dust
        b.dust = true;
    }
    if (broke) broke->push_back(b);
    // What was left over wears the pieces round it (a .50, a hammer driven on).
    if (left > 400.0f) {
        f = rb.fracture(object); // crumble may have moved things round
        if (!f) return;
        const float reach = std::clamp(0.12f + std::sqrt(left) * 0.0015f, 0.12f, 0.4f);
        std::vector<std::pair<uint32_t, float>> near;
        for (uint32_t k = 0; k < f->chunks.size(); ++k) {
            if (k == chunk || !rb.chunkPresent(object, k)) continue;
            const glm::vec3 at = glm::vec3(rb.chunkTransform(object, k) * glm::vec4(f->chunks[k].centre, 1.0f));
            const float d = glm::length(at - point);
            if (d < reach) near.emplace_back(k, d);
        }
        std::sort(near.begin(), near.end(), [](const auto& x, const auto& y) { return x.second < y.second; });
        if (near.size() > 6) near.resize(6);
        for (const auto& [k, d] : near) add(object, k, left * 0.5f * (1.0f - d / reach), point, dir, normal, broke);
    }
}

Blow hammerBlow(kke::RigidWorld& world, kke::ScriptBreakables& breakables, Wear& wear, const glm::vec3& from, const glm::vec3& dir, float reach,
                float power) {
    Blow out;
    const kke::RigidWorld::RayHit hit = world.raycastWithDebris(from, dir, reach);
    if (!hit.hit) return out;
    out.hit = true;
    out.point = hit.point;
    out.normal = hit.normal;
    out.body = hit.body;
    kke::RigidBreakables& rb = breakables.rigid();
    const bool onPiece = pieceAt(rb, hit.body, hit.point, out.object, out.chunk);
    if (!onPiece || rb.anchored(out.object, out.chunk)) {
        // On the ground, or on what the ground holds (the road, its soil):
        // a loose lump half pressed into it, right at the chisel's edge,
        // still takes the blow (a ray down its middle can meet the ground
        // first; Kees: "some stones will just not break"; task 132c: lumps
        // sunk a centimetre into the soil, which no longer wears away).
        std::vector<kke::RigidWorld::BodyBox> near;
        world.bodiesInBox(hit.point - glm::vec3(0.06f, 0.1f, 0.06f), hit.point + glm::vec3(0.06f, 0.04f, 0.06f), near, true);
        float best = std::numeric_limits<float>::max();
        uint32_t lumpObject = 0, lumpChunk = 0;
        for (const kke::RigidWorld::BodyBox& b : near) {
            uint32_t object = 0, chunk = 0;
            if (b.motion == kke::RigidWorld::Motion::Static || b.id == hit.body || !pieceAt(rb, b.id, hit.point, object, chunk) ||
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
    if (const kke::RigidFracture* f = rb.fracture(out.object);
        f && out.chunk < f->bondsOfChunk.size() && rb.chunkPresent(out.object, out.chunk) && !f->chunks[out.chunk].anchor) {
        float total = 0.0f, gone = 0.0f;
        std::vector<std::pair<uint32_t, uint32_t>> rest;
        for (uint32_t k : f->bondsOfChunk[out.chunk]) {
            const kke::RigidFracture::Bond& bd = f->bonds[k];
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

} // namespace kke_destruct
