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
