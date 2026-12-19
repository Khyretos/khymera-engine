// The sport center (Court.h's layout): ten courts with their lines, nets,
// fences and benches, the promenade between the two rows, the FEMFX walls
// and roof that keep each court's ball in, and the cameras.

#include "TennisModule.h"
#include "khy/Steps.h"

#include "khy/Lightmap.h"
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/TaskPool.h"
#include "khy/PhysicsBridge.h"
#include "khy/SphereImpostors.h"
#include "khy/Viewports.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/PhysicsModule.h"
#include "khy/modules/RigidBodyModule.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace tennis {

namespace {

using Verts = std::vector<khy::Vertex>;
using Indices = std::vector<uint32_t>;

// An axis-aligned box in court space, turned with the court.
void appendBox(const CourtPlace& place, const glm::vec3& center, const glm::vec3& half, const glm::vec3& color, Verts& v, Indices& idx,
               glm::vec2 uv = glm::vec2(0.0f)) {
    const glm::vec3 normals[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& n : normals) {
        const glm::vec3 u = std::abs(n.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(n, u);
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
            v.push_back({ place.toWorld(center + (n + u * k.x + w * k.y) * half), color, place.dirToWorld(n), uv });
        if (glm::dot(glm::cross(u, w), n) >= 0.0f) idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        else idx.insert(idx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

// A flat panel (for the translucent windscreens and the net): both faces.
void appendPanel(const CourtPlace& place, const glm::vec3& a, const glm::vec3& b, float bottom, float top, const glm::vec3& color, float density,
                 float milk, Verts& v, Indices& idx) {
    const glm::vec3 along = b - a;
    const glm::vec3 n = glm::normalize(glm::cross(along, glm::vec3(0, 1, 0)));
    for (int face = 0; face < 2; ++face) {
        const glm::vec3 nn = face == 0 ? n : -n;
        const uint32_t base = static_cast<uint32_t>(v.size());
        const glm::vec3 p[4] = { { a.x, bottom, a.z }, { b.x, bottom, b.z }, { b.x, top, b.z }, { a.x, top, a.z } };
        for (const glm::vec3& q : p) v.push_back({ place.toWorld(q), color, place.dirToWorld(nn), glm::vec2(density, milk) });
        if (face == 0) idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        else idx.insert(idx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

// A thin cord or wire from a to b (court space): two crossed ribbons, each
// drawn from both sides, so it reads from any angle with no texture.
void appendCord(const CourtPlace& place, const glm::vec3& a, const glm::vec3& b, float width, const glm::vec3& color, Verts& v, Indices& idx) {
    const glm::vec3 along = b - a;
    const float len = glm::length(along);
    if (len < 1e-5f) return;
    const glm::vec3 d = along / len;
    const glm::vec3 u = glm::normalize(std::abs(d.y) < 0.9f ? glm::cross(d, glm::vec3(0, 1, 0)) : glm::cross(d, glm::vec3(1, 0, 0)));
    const glm::vec3 w = glm::cross(d, u);
    for (const glm::vec3& side : { u, w }) {
        const glm::vec3 n = side == u ? w : u;
        const uint32_t base = static_cast<uint32_t>(v.size());
        const glm::vec3 o = side * (0.5f * width);
        for (const glm::vec3& q : { a - o, b - o, b + o, a + o }) v.push_back({ place.toWorld(q), color, place.dirToWorld(n), glm::vec2(0.0f) });
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

// A band between two rows of points (the net's tape, its centre strap):
// quads from both sides.
void appendBand(const CourtPlace& place, const std::vector<glm::vec3>& lo, const std::vector<glm::vec3>& hi, const glm::vec3& color, const glm::vec3& normal,
                Verts& v, Indices& idx) {
    for (size_t i = 0; i + 1 < lo.size(); ++i) {
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (const glm::vec3& q : { lo[i], lo[i + 1], hi[i + 1], hi[i] }) v.push_back({ place.toWorld(q), color, place.dirToWorld(normal), glm::vec2(0.0f) });
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

} // namespace

// The net (Netting.h): cords in a mesh, the white tape along its sagging
// top, the centre strap, all dented where the ball pushes it. Still, a
// cord is one straight piece post to post (or ground to tape); dented, it
// bends at every knot.
static void buildNetMesh(const CourtPlace& p, const NetPocket& pocket, std::vector<khy::Vertex>& cv, std::vector<uint32_t>& ci, std::vector<khy::Vertex>& fv,
                  std::vector<uint32_t>& fi) {
    const NetLook& look = netLook();
    const NetGrid g = netGrid(pocket, look);
    const bool still = pocket.depth == 0.0f;
    const int stepX = still ? 12 : 1, stepY = still ? g.rows - 1 : 1;
    const glm::vec3 cord(0.04f, 0.045f, 0.05f), white(0.95f, 0.95f, 0.95f);
    for (int c = 0; c < g.columns; ++c)
        for (int r = 0; r < g.rows - 1; r += stepY) appendCord(p, g.at(c, r), g.at(c, std::min(g.rows - 1, r + stepY)), look.cord, cord, cv, ci);
    for (int r = 0; r < g.rows; ++r)
        for (int c = 0; c < g.columns - 1; c += stepX) {
            const int c2 = std::min(g.columns - 1, c + stepX);
            appendCord(p, g.at(c, r), g.at(c2, r), look.cord, cord, cv, ci);
        }
    // The tape: 5 cm folded over the cable, a hair in front and behind the mesh.
    std::vector<glm::vec3> lo, hi;
    for (int c = 0; c < g.columns; c += (still ? 6 : 2)) {
        const glm::vec3 top = g.at(c, g.rows - 1);
        lo.push_back(top + glm::vec3(0.0f, -0.025f, 0.0f));
        hi.push_back(top + glm::vec3(0.0f, 0.035f, 0.0f));
    }
    if (lo.back().x < kPostX - 1e-3f) {
        const glm::vec3 top = g.at(g.columns - 1, g.rows - 1);
        lo.push_back(top + glm::vec3(0.0f, -0.025f, 0.0f));
        hi.push_back(top + glm::vec3(0.0f, 0.035f, 0.0f));
    }
    for (float dz : { -0.007f, 0.007f }) {
        std::vector<glm::vec3> l = lo, h = hi;
        for (glm::vec3& q : l) q.z += dz;
        for (glm::vec3& q : h) q.z += dz;
        appendBand(p, l, h, white, glm::vec3(0.0f, 0.0f, dz > 0.0f ? 1.0f : -1.0f), cv, ci);
    }
    // The centre strap: down from the tape to the court, holding it at 0.914 m.
    const int mid = g.columns / 2;
    std::vector<glm::vec3> left, right;
    for (int r = 0; r < g.rows; ++r) {
        const glm::vec3 q = g.at(mid, r);
        left.push_back(q + glm::vec3(-0.025f, 0.0f, 0.0f));
        right.push_back(q + glm::vec3(0.025f, 0.0f, 0.0f));
    }
    left.front().y = right.front().y = 0.0f;
    for (float dz : { -0.006f, 0.006f }) {
        std::vector<glm::vec3> l = left, rr = right;
        for (glm::vec3& q : l) q.z += dz;
        for (glm::vec3& q : rr) q.z += dz;
        appendBand(p, l, rr, white, glm::vec3(0.0f, 0.0f, dz > 0.0f ? 1.0f : -1.0f), cv, ci);
    }
    // A faint see-through fill between the cords: from far away a net is a
    // grey veil, not lines (drawTranslucent: uv = density, milk).
    for (int c = 0; c < g.columns - 1; c += stepX * (still ? 1 : 4))
        for (int r = 0; r < g.rows - 1; r += std::max(stepY, still ? 1 : 3)) {
            const int c2 = std::min(g.columns - 1, c + stepX * (still ? 1 : 4)), r2 = std::min(g.rows - 1, r + std::max(stepY, still ? 1 : 3));
            const glm::vec3 q[4] = { g.at(c, r), g.at(c2, r), g.at(c2, r2), g.at(c, r2) };
            for (int face = 0; face < 2; ++face) {
                const uint32_t base = static_cast<uint32_t>(fv.size());
                const glm::vec3 n(0.0f, 0.0f, face == 0 ? 1.0f : -1.0f);
                for (const glm::vec3& k : q) fv.push_back({ p.toWorld(k), glm::vec3(0.18f, 0.19f, 0.2f), p.dirToWorld(n), glm::vec2(0.35f, 0.03f) });
                if (face == 0) fi.insert(fi.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
                else fi.insert(fi.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
            }
        }
}

void TennisModule::buildWorld() {
    khy::RigidWorld& w = m_rigid->world();
    m_seeThrough.clear();
    auto solid = [&](const CourtPlace& place, const glm::vec3& c, const glm::vec3& h, bool seeThrough = false) {
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.position = place.toWorld(c);
        d.rotation = glm::angleAxis(glm::radians(place.yawDegrees), glm::vec3(0, 1, 0));
        d.halfExtents = h;
        m_statics.push_back(w.add(d));
        if (seeThrough) m_seeThrough.push_back(m_statics.back());
    };
    const CourtPlace world; // identity: world space
    Verts cv, sv, tv, wv;
    Indices ci, si, ti, wi;

    // The ground: the promenade's paving, and the Jolt floor under everything.
    const glm::vec3 hallC = (m_center.hallMin + m_center.hallMax) * 0.5f;
    const glm::vec3 hallH = (m_center.hallMax - m_center.hallMin) * 0.5f;
    appendBox(world, { hallC.x, -0.25f, hallC.z }, { hallH.x + 30.0f, 0.25f, hallH.z + 30.0f }, { 0.52f, 0.5f, 0.46f }, cv, ci);
    solid(world, { hallC.x, -0.25f, hallC.z }, { hallH.x + 30.0f, 0.25f, hallH.z + 30.0f });
    // Grass beyond the sport center's edge.
    for (int s : { -1, 1 }) {
        appendBox(world, { hallC.x, -0.24f, static_cast<float>(s) * (hallH.z + 18.0f) }, { hallH.x + 30.0f, 0.25f, 12.0f }, { 0.32f, 0.5f, 0.24f }, cv, ci);
        appendBox(world, { static_cast<float>(s) * (hallH.x + 18.0f), -0.24f, hallC.z }, { 12.0f, 0.25f, hallH.z + 30.0f }, { 0.32f, 0.5f, 0.24f }, cv, ci);
    }

    const glm::vec3 surround(0.24f, 0.47f, 0.33f), court(0.2f, 0.36f, 0.62f), line(0.95f, 0.95f, 0.95f);
    const glm::vec3 bench(0.55f, 0.36f, 0.2f), post(0.2f, 0.22f, 0.24f), netPost(0.09f, 0.2f, 0.13f);
    const glm::vec3 wire(0.32f, 0.34f, 0.35f);
    std::vector<khy::BridgeBox> femfxBoxes;
    for (int c = 0; c < SportCenter::kCourts; ++c) {
        const CourtPlace& p = m_center.courts[static_cast<size_t>(c)];
        // Surface: the green surround to the fence, the blue court, the lines.
        appendBox(p, { 0.0f, 0.005f, 0.0f }, { kFenceHalfX, 0.005f, kFenceHalfZ }, surround, cv, ci);
        appendBox(p, { 0.0f, 0.015f, 0.0f }, { kDoublesHalfWidth + 0.3f, 0.005f, kHalfLength + 0.3f }, court, cv, ci);
        // A centimetre per layer: thinner and the far lines flicker (depth precision).
        const float lw = kLineWidth * 0.5f, ly = 0.025f, lh = 0.005f;
        for (float z : { -kHalfLength, kHalfLength }) appendBox(p, { 0.0f, ly, z }, { kDoublesHalfWidth, lh, lw }, line, cv, ci);
        for (float x : { -kDoublesHalfWidth, kDoublesHalfWidth, -kSinglesHalfWidth, kSinglesHalfWidth })
            appendBox(p, { x, ly, 0.0f }, { lw, lh, kHalfLength }, line, cv, ci);
        for (float z : { -kServiceLine, kServiceLine }) appendBox(p, { 0.0f, ly, z }, { kSinglesHalfWidth, lh, lw }, line, cv, ci);
        appendBox(p, { 0.0f, ly, 0.0f }, { lw, lh, kServiceLine }, line, cv, ci);
        for (float z : { -kHalfLength, kHalfLength }) appendBox(p, { 0.0f, ly, z - 0.05f * (z > 0 ? 1.0f : -1.0f) }, { lw, lh, 0.05f }, line, cv, ci);
        // The net's posts (round-ish, a winder on one); the mesh, the tape
        // and the strap are their own mesh, dented by the ball (updateNets).
        for (float x : { -kPostX, kPostX }) {
            appendBox(p, { x, kNetHeightPost * 0.5f + 0.02f, 0.0f }, { 0.038f, kNetHeightPost * 0.5f + 0.02f, 0.038f }, netPost, cv, ci);
            appendBox(p, { x, kNetHeightPost * 0.5f + 0.02f, 0.0f }, { 0.027f, kNetHeightPost * 0.5f + 0.02f, 0.048f }, netPost, cv, ci);
            appendBox(p, { x, kNetHeightPost * 0.5f + 0.02f, 0.0f }, { 0.048f, kNetHeightPost * 0.5f + 0.02f, 0.027f }, netPost, cv, ci);
            appendBox(p, { x, kNetHeightPost + 0.05f, 0.0f }, { 0.045f, 0.012f, 0.045f }, netPost, cv, ci);
        }
        appendBox(p, { kPostX + 0.06f, 0.75f, 0.0f }, { 0.03f, 0.04f, 0.03f }, post, cv, ci);
        // The fence: posts every 3 m, rails at the top, the middle and the
        // foot, and chain-link you see through (task 199: no windscreens,
        // play shows from every camera): wires every 25 cm and a faint veil
        // between them. Jolt walls so nobody walks through it. The ball's
        // own walls and roof are FEMFX boxes (Ball::courtBoxes), invisible,
        // up to kLidHeight.
        const float fx = kFenceHalfX, fz = kFenceHalfZ, fh = kFenceHeight;
        auto fenceSide = [&](const glm::vec3& a, const glm::vec3& b) {
            const float len = glm::length(b - a);
            const int posts = std::max(1, static_cast<int>(std::round(len / 3.0f)));
            for (int i = 0; i <= posts; ++i) {
                const glm::vec3 q = a + (b - a) * (static_cast<float>(i) / static_cast<float>(posts));
                appendBox(p, { q.x, fh * 0.5f, q.z }, { 0.035f, fh * 0.5f, 0.035f }, post, sv, si);
            }
            const glm::vec3 mid = (a + b) * 0.5f;
            const glm::vec3 half = glm::abs(b - a) * 0.5f + glm::vec3(0.025f);
            for (float y : { fh, fh * 0.5f, 0.06f }) appendBox(p, { mid.x, y, mid.z }, { half.x, 0.022f, half.z }, post, sv, si);
            const int wires = std::max(1, static_cast<int>(std::round(len / 0.25f)));
            for (int i = 1; i < wires; ++i) {
                const glm::vec3 q = a + (b - a) * (static_cast<float>(i) / static_cast<float>(wires));
                appendCord(p, { q.x, 0.06f, q.z }, { q.x, fh, q.z }, 0.004f, wire, wv, wi);
            }
            for (const float y : khy::stepsBelow<float>(0.31f, fh - 0.1f, 0.25f)) appendCord(p, { a.x, y, a.z }, { b.x, y, b.z }, 0.004f, wire, wv, wi);
            appendPanel(p, a, b, 0.06f, fh, glm::vec3(0.4f, 0.42f, 0.43f), 0.12f, 0.02f, tv, ti);
            // Cameras see through it (seeThrough): they stay behind the
            // player instead of jumping in front of the fence.
            solid(p, { mid.x, fh * 0.5f, mid.z }, { std::max(half.x, 0.06f), fh * 0.5f, std::max(half.z, 0.06f) }, true);
        };
        fenceSide({ -fx, 0, -fz }, { fx, 0, -fz });
        fenceSide({ -fx, 0, fz }, { fx, 0, fz });
        fenceSide({ -fx, 0, -fz }, { -fx, 0, fz });
        fenceSide({ fx, 0, -fz }, { fx, 0, fz });
        // Benches along both long sides, outside the fence, and the umpire's chair.
        for (int sx : { -1, 1 }) {
            const float x = static_cast<float>(sx) * (fx + 0.75f);
            appendBox(p, { x, 0.22f, 0.0f }, { 0.22f, 0.03f, 11.0f }, bench, sv, si);
            for (float z : { -10.5f, -5.25f, 0.0f, 5.25f, 10.5f }) appendBox(p, { x, 0.1f, z }, { 0.2f, 0.1f, 0.05f }, post, sv, si);
            solid(p, { x, 0.22f, 0.0f }, { 0.22f, 0.25f, 11.0f });
        }
        appendBox(p, { kPostX + 1.1f, 0.9f, 0.0f }, { 0.35f, 0.9f, 0.35f }, { 0.25f, 0.35f, 0.5f }, sv, si);
        // Floodlights at the corners.
        for (int sx : { -1, 1 })
            for (int sz : { -1, 1 }) {
                const glm::vec3 base(static_cast<float>(sx) * (fx + 0.3f), 0.0f, static_cast<float>(sz) * (fz + 0.3f));
                appendBox(p, base + glm::vec3(0.0f, 5.0f, 0.0f), { 0.08f, 5.0f, 0.08f }, post, sv, si);
                solid(p, base + glm::vec3(0.0f, 5.0f, 0.0f), { 0.1f, 5.0f, 0.1f }); // nobody walks through it
                appendBox(p, base + glm::vec3(0.0f, 10.1f, 0.0f), { 0.5f, 0.2f, 0.25f }, { 0.9f, 0.9f, 0.8f }, sv, si);
            }
        // The spectators' benches, behind the seats where the crowd sits
        // (to look at: the seat itself is where their feet go).
        for (const SportCenter::Seat& seat : m_center.seats(c)) {
            if (!seat.sitting) continue;
            const float yr = glm::radians(seat.yawDegrees);
            const glm::vec3 back = -glm::vec3(std::sin(yr), 0.0f, std::cos(yr));
            const glm::vec3 at = p.toLocal(seat.pos + back * 0.32f);
            appendBox(p, { at.x, 0.21f, at.z }, { 0.2f, 0.21f, 0.55f }, bench, sv, si);
        }
        Ball::courtBoxes(p, static_cast<uint64_t>(c) * 64u, femfxBoxes);
    }
    // The promenade: benches down the middle and a low wall round the
    // sport center (Jolt too: nobody wanders off into the grass).
    for (int i = -SportCenter::kBenches; i <= SportCenter::kBenches; ++i) {
        const float x = static_cast<float>(i) * SportCenter::kBenchEvery;
        appendBox(world, { x, 0.22f, 0.0f }, { SportCenter::kBenchHalfX, 0.03f, SportCenter::kBenchHalfZ }, bench, sv, si);
        appendBox(world, { x, 0.1f, 0.0f }, { 1.8f, 0.1f, 0.2f }, post, sv, si);
        solid(world, { x, 0.22f, 0.0f }, { SportCenter::kBenchHalfX, 0.25f, SportCenter::kBenchHalfZ });
    }
    const glm::vec3 mn = m_center.hallMin, mx = m_center.hallMax;
    const glm::vec3 wall(0.62f, 0.6f, 0.56f);
    for (int s : { -1, 1 }) {
        const float z = s > 0 ? mx.z : mn.z, x = s > 0 ? mx.x : mn.x;
        appendBox(world, { hallC.x, 0.5f, z }, { hallH.x, 0.5f, 0.25f }, wall, sv, si);
        solid(world, { hallC.x, 1.0f, z }, { hallH.x, 1.0f, 0.25f });
        appendBox(world, { x, 0.5f, hallC.z }, { 0.25f, 0.5f, hallH.z }, wall, sv, si);
        solid(world, { x, 1.0f, hallC.z }, { 0.25f, 1.0f, hallH.z });
    }
    m_courtMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_standMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    lightmapPark(cv, ci, sv, si); // KHY_TENNIS_LIGHTMAP only: the meshes cut along the atlas's seams, uv = their place in it
    m_courtMesh->upload(cv, ci);
    m_standMesh->upload(sv, si);
    m_fenceMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_fenceMesh->upload(tv, ti);
    m_wireMesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_wireMesh->upload(wv, wi);
    // Every court's net, still (updateNets dents the ones a ball hits).
    m_nets.clear();
    for (int c = 0; c < SportCenter::kCourts; ++c) {
        CourtNet n;
        n.cords = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        n.fill = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        Verts nv, fv;
        Indices ni, fi;
        buildNetMesh(m_center.courts[static_cast<size_t>(c)], NetPocket{}, nv, ni, fv, fi);
        n.cords->upload(nv, ni);
        n.fill->upload(fv, fi);
        m_nets.push_back(std::move(n));
    }
    std::sort(m_seeThrough.begin(), m_seeThrough.end());
    m_physics->setExternalBoxes(femfxBoxes);
    khy::log::get(name())->info("sport center: {} courts, {} FEMFX walls and nets for the balls, {} Jolt bodies", SportCenter::kCourts,
                                femfxBoxes.size(), m_statics.size());
}

void TennisModule::lightmapPark(Verts& court, Indices& courtIndices, Verts& stands, Indices& standIndices) {
    const char* mode = std::getenv("KHY_TENNIS_LIGHTMAP");
    if (!mode || !*mode || std::string(mode) == "0") return;
    const bool load = std::string(mode) == "load";
    const char* fileSetting = std::getenv("KHY_TENNIS_LIGHTMAP_FILE"); // R7 allowed: a file named in a setting (the A/B's)
    const std::string file = fileSetting && *fileSetting ? fileSetting : "lightmaps/tennis-park.png";
    const char* texels = std::getenv("KHY_TENNIS_LIGHTMAP_TEXELS");
    khy::LightmapLayoutOptions options;
    options.texelsPerMeter = texels && *texels ? std::clamp(static_cast<float>(std::atof(texels)), 0.25f, 32.0f) : 4.0f;
    // The ground and the stands (walls, benches): still, and what shades the courts. The wires are too thin to bake
    // (their shadow stays live), the fences are see-through.
    const std::vector<khy::LightmapMesh> meshes = { khy::lightmapMesh(court, courtIndices), khy::lightmapMesh(stands, standIndices) };
    const auto started = std::chrono::steady_clock::now();
    const khy::LightmapLayout layout = khy::layoutLightmap(meshes, options);
    if (!layout.error.empty()) {
        khy::log::get(name())->warn("lightmap: no atlas ({}); live light", layout.error);
        return;
    }
    if (!load) {
        glm::vec3 sun(0.3f, 1.0f, 0.2f);
        const khy::Light& key = m_app->lighting().lights[0];
        if (key.enabled && key.isDirectional && glm::length(key.direction) > 1e-6f) sun = -glm::normalize(key.direction);
        khy::LightmapImage mask = khy::bakeLightmask(meshes, layout, sun);
        khy::dilateLightmap(mask, 4);
        if (!khy::writeLightmaskPng(mask, file)) {
            khy::log::get(name())->warn("lightmap: could not write {}; live light", file);
            return;
        }
    }
    Verts cv, sv;
    Indices ci, si;
    khy::lightmappedVertices(court, layout.meshes[0], cv, ci);
    khy::lightmappedVertices(stands, layout.meshes[1], sv, si);
    if (!m_courtMesh->setLightmap(file) || !m_standMesh->setLightmap(file)) {
        m_courtMesh->setLightmap("");
        m_standMesh->setLightmap("");
        khy::log::get(name())->warn("lightmap: {} did not load; live light", file);
        return;
    }
    court = std::move(cv);
    courtIndices = std::move(ci);
    stands = std::move(sv);
    standIndices = std::move(si);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    khy::log::get(name())->info("lightmap: the park {} {} ({} x {} texels, {:.1f} a metre) in {:.0f} ms", load ? "drawn with" : "baked into",
                                file, layout.width, layout.height, layout.texelsPerMeter, ms);
}

void TennisModule::rebuildNets() {
    for (size_t c = 0; c < m_nets.size(); ++c) {
        std::vector<khy::Vertex> nv, fv;
        std::vector<uint32_t> ni, fi;
        NetPocket still;
        for (auto& m : m_matches)
            if (m->ball && static_cast<size_t>(m->court) == c) still = m->ball->netPocket();
        buildNetMesh(m_center.courts[c], still, nv, ni, fv, fi);
        m_nets[c].cords->upload(nv, ni);
        m_nets[c].fill->upload(fv, fi);
    }
}

// The nets a ball pushed in, or that still swing back: built again this
// frame (a few frames a point; the rest stay as they were uploaded).
void TennisModule::updateNets(float dt) {
    auto show = [&](Ball& ball, int court) {
        if (court < 0 || static_cast<size_t>(court) >= m_nets.size()) return;
        ball.relaxNet(dt);
        const NetPocket& pocket = ball.netPocket();
        CourtNet& n = m_nets[static_cast<size_t>(court)];
        if (pocket.depth == n.shownDepth && pocket.x == n.shownX && pocket.y == n.shownY) return;
        n.shownDepth = pocket.depth;
        n.shownX = pocket.x;
        n.shownY = pocket.y;
        std::vector<khy::Vertex> nv, fv;
        std::vector<uint32_t> ni, fi;
        buildNetMesh(m_center.courts[static_cast<size_t>(court)], pocket, nv, ni, fv, fi);
        n.cords->upload(nv, ni);
        n.fill->upload(fv, fi);
    };
    for (auto& m : m_matches)
        if (m->ball) show(*m->ball, m->court);
    // KHY_TENNIS_BALLTEST shoots on the first court (its net-hit shot is the net video).
    if (m_testBall) show(*m_testBall, 0);
}

void TennisModule::renderCourts(const khy::RenderContext& ctx) {
    if (m_courtMesh) m_courtMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    if (m_standMesh) m_standMesh->draw(ctx, glm::mat4(1.0f), 0.1f, 0.7f);
    if (m_wireMesh) m_wireMesh->draw(ctx, glm::mat4(1.0f), 0.6f, 0.45f);
    for (const CourtNet& n : m_nets) n.cords->draw(ctx, glm::mat4(1.0f), 0.0f, 0.85f);
    if (m_markMesh && !m_markIdx.empty()) m_markMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
}

void TennisModule::renderTranslucent(const khy::RenderContext& ctx) {
    if (m_shadowMesh && !m_shadowIdx.empty()) m_shadowMesh->drawTranslucent(ctx, glm::mat4(1.0f), 0.95f);
    if (m_fenceMesh) m_fenceMesh->drawTranslucent(ctx, glm::mat4(1.0f), 0.6f);
    for (const CourtNet& n : m_nets) n.fill->drawTranslucent(ctx, glm::mat4(1.0f), 0.8f);
}

// The players' bodies this frame: what each one does (handed to
// poseBodies(), which works them out).
void TennisModule::updateBodies() {
    for (auto& m : m_matches) {
        const CourtPlace& place = m_center.courts[static_cast<size_t>(m->court)];
        const Replay* replay = m->replay && m->replay->playing ? m->replay.get() : nullptr;
        for (size_t i = 0; i < m->players.size(); ++i) {
            const int idx = m->players[i];
            Player& p = player(idx);
            if (!p.look) continue;
            if (replay && i < replay->frames[0].who.size()) {
                // A replay: everyone as they were at that moment.
                // (Between two frames: a slow replay draws four times for each.)
                const Replay::Who& w = replay->frame(replay->at).who[i];
                const Replay::Who& n = replay->frame(std::min(replay->at + 1, replay->to)).who[i];
                const float u = replay->part;
                const float yaw = w.yaw + std::remainder(n.yaw - w.yaw, 360.0f) * u;
                SwingPose sp{ w.stroke, w.backhand, w.swingT, w.contact, w.tossing };
                if (n.stroke == w.stroke && n.backhand == w.backhand) sp.t += (n.swingT - w.swingT) * u;
                const glm::vec3 feet = glm::mix(w.feet, n.feet, u);
                aimSwing(*m, p, feet, sp);
                m_bodyJobs.push_back({ p.look.get(), feet, yaw, glm::mix(w.vel, n.vel, u), sp, Body::Mood::Play });
                continue;
            }
            const glm::vec3 fw = place.dirToWorld(p.facing);
            const float yaw = glm::degrees(std::atan2(fw.x, fw.z));
            SwingPose sp;
            sp.stroke = p.stroke;
            sp.backhand = p.backhand;
            sp.t = p.swingT;
            sp.contact = p.swingContact;
            sp.tossing = p.tossAge >= 0.0f;
            if (!m_poseTest.empty() && m->players[static_cast<size_t>(std::max(0, m_closeUp))] == idx) {
                // KHY_TENNIS_POSE=<stroke>[,b],<t>: this player held in one moment of a stroke (screenshots).
                const size_t c1 = m_poseTest.find(','), c2 = m_poseTest.rfind(',');
                const std::string name = m_poseTest.substr(0, c1);
                for (int k = 0; k < static_cast<int>(Stroke::Count); ++k)
                    if (name == strokeName(static_cast<Stroke>(k))) sp.stroke = static_cast<Stroke>(k);
                sp.backhand = m_poseTest.find(",b,") != std::string::npos;
                sp.t = c2 != std::string::npos ? std::strtof(m_poseTest.c_str() + c2 + 1, nullptr) : 0.0f;
                sp.contact = glm::vec3(0.0f);
                sp.tossing = false;
            }
            Body::Mood mood = Body::Mood::Play;
            if (p.celebrate > 0.0f) mood = p.cheer ? Body::Mood::Cheer : Body::Mood::Groan;
            if (m->phase == Match::Phase::MatchOver) mood = m->score.winner() == p.team ? Body::Mood::Cheer : Body::Mood::Stand;
            // Drawn between the last two physics steps (no 60 Hz shake).
            const glm::vec3 drawn = m_rigid->world().characterDrawPosition(p.body, m_app->fixedAlpha());
            if (m_poseTest.empty()) {
                // The racket aims at the ball where the rules met it (the
                // logic's feet), from wherever the body is drawn.
                aimSwing(*m, p, place.toWorld(glm::vec3(p.feet.x, 0.0f, p.feet.z)), sp);
                sp.measure = p.hitFrame;
                sp.lieSearch = m_lieSearch;
                // The frame of the hit shows contact itself, even when more
                // than one rules step ran this frame (the next one already
                // started the follow-through).
                if (p.hitFrame) sp.t = 0.0f;
                if (p.hitFrame) m_measured.push_back(idx);
                p.hitFrame = false;
            }
            m_bodyJobs.push_back({ p.look.get(), drawn, yaw, m_rigid->world().characterVelocity(p.body), sp, mood });
        }
    }
}

// The swing's contact and the shot's way, from the rules' body frame
// (net-facing, at `feetWorld`) into the world, and the ball for the eyes.
void TennisModule::aimSwing(const Match& m, const Player& p, const glm::vec3& feetWorld, SwingPose& sp) const {
    const CourtPlace& place = m_center.courts[static_cast<size_t>(m.court)];
    const float s = static_cast<float>(m.score.sideOf(p.team));
    const glm::vec3 c = sp.contact, f = p.swingFace;
    sp.worldAim = true;
    sp.contactWorld = glm::vec3(feetWorld.x, 0.0f, feetWorld.z) + place.dirToWorld(glm::vec3(c.x * s, 0.0f, -c.z * s)) + glm::vec3(0.0f, c.y, 0.0f);
    sp.faceWorld = place.dirToWorld(glm::vec3(f.x * s, 0.0f, -f.z * s));
    if (m.ball && m_eyesOnBall) {
        sp.seeBall = true;
        sp.ballWorld = m.ball->worldPosition();
    }
}

// Every body queued this frame (players, then the crowd): posed over the
// threads, since each one's pose is its own (Body::pose), then handed to
// the models in the same order on this thread (Body::apply). The same
// result on any number of threads: KHY_TENNIS_THREADS=1 poses them one by
// one, in order.
void TennisModule::poseBodies(float dt) {
    {
        KHY_PROFILE_SCOPE("Tennis.bodies");
        Timing::Part t(m_timing, Timing::Pose);
        khy::TaskPool::forRanges(m_bodyPool.get(), m_bodyJobs.size(), 4, [this, dt](size_t begin, size_t end) {
            for (size_t i = begin; i < end; ++i) {
                const BodyJob& j = m_bodyJobs[i];
                j.body->pose(j.feet, j.yaw, j.velocity, j.swing, j.mood, dt);
            }
        });
    }
    KHY_PROFILE_SCOPE("Tennis.bodies.apply");
    Timing::Part t(m_timing, Timing::Apply);
    for (const BodyJob& j : m_bodyJobs) j.body->apply(dt);
    m_bodyJobs.clear();
    // How well each racket met its ball this frame (task 199).
    for (int idx : m_measured) {
        Player& p = player(idx);
        if (!p.look) continue;
        const Body::ContactReport r = p.look->takeReport();
        if (!r.fresh) continue;
        m_contacts.add(p.stroke, p.backhand, r);
        char line[160];
        std::snprintf(line, sizeof line, "Last hit (%s%s): ball %.1f cm off the face, face %.0f deg off the shot", p.backhand ? "backhand " : "",
                      strokeName(p.stroke), static_cast<double>(r.gap * 100.0f), static_cast<double>(r.faceDegrees));
        m_lastContact = line;
        if (m_swingLog)
            khy::log::get(name())->info("contact: {} {}{}: ball {:.1f} cm off the face's middle, face {:.0f} deg off the shot, ball {:.1f} cm in front, arms in body {:.1f}/{:.1f} cm (met at x {:.2f} y {:.2f} z {:.2f} m), shaft turned {:.0f} deg in the strings' plane (score before {:.1f})",
                                        p.name, p.backhand ? "backhand " : "", strokeName(p.stroke), r.gap * 100.0f, r.faceDegrees, r.ballInFront * 100.0f,
                                        r.penetration[0] * 100.0f, r.penetration[1] * 100.0f, p.swingContact.x, p.swingContact.y, p.swingContact.z, r.lieTurn,
                                        r.scoreBeforeLie);
    }
    m_measured.clear();
    if (m_stringTest)
        for (size_t i = 0; i < m_players.size(); ++i)
            if (m_players[i].look && m_players[i].look->stringDepth() > 0.0f)
                khy::log::get(name())->info("strings: player {} pocket {:.1f} mm", i, m_players[i].look->stringDepth() * 1000.0f);
}

namespace {
constexpr float kLookSpeed = 200.0f; // degrees a second, the right stick held over
constexpr float kCamPitch = -11.0f;  // looking a little down, over the net
} // namespace

void TennisModule::updateCameras(float dt) {
    std::vector<khy::Application::View>& views = m_app->views();
    views.clear();
    khy::Camera& main = m_app->camera();
    // A replay fills the screen, whoever plays: the ball camera.
    for (auto& m : m_matches)
        if (replayCamera(*m, dt / m_app->timeScale(), main)) return;
    const float k = 1.0f - std::exp(-3.5f * dt);
    // Everyone at this screen: in a match (behind their baseline), or
    // walking the sport center (behind them), in the order of their controllers.
    struct Seen { int input; Player* p; Match* m; khy::Camera* walkerCam; };
    std::vector<Seen> seen;
    if (!m_inMenu) {
        for (auto& m : m_matches)
            for (int idx : m->players)
                // (KHY_TENNIS_AUTOPLAY: the CPU plays for the person here, who keeps their camera.)
                if ((!player(idx).cpu || (m_autoplay && player(idx).input >= 0)) && !player(idx).remote) seen.push_back({ player(idx).input, &player(idx), m.get(), nullptr });
        std::vector<khy::Camera*> walkerCams;
        updateWalkerCameras(dt, walkerCams);
        size_t wc = 0;
        for (const Walker& w : m_walkers)
            if (!w.cpu && !w.remote && !w.gone && w.playing < 0 && w.body && wc < walkerCams.size()) seen.push_back({ w.input, nullptr, nullptr, walkerCams[wc++] });
    }
    std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.input < b.input; });
    if (seen.empty()) {
        const Match* m = m_matches.empty() ? nullptr : m_matches.front().get();
        if (m_inCenter && !m_inMenu && m_bench) {
            benchCamera(dt, main);
            return;
        }
        if (m_inCenter && !m_inMenu) {
            // Nobody here plays: a slow turn above the whole sport center.
            m_overviewYaw += dt * 4.0f;
            const float a = glm::radians(m_overviewYaw);
            const glm::vec3 want(std::sin(a) * 62.0f, 34.0f, std::cos(a) * 62.0f);
            main.position = m_broadcastInit ? main.position + (want - main.position) * k : want;
            main.target = glm::vec3(0.0f, 0.0f, 0.0f);
            m_broadcastInit = true;
            return;
        }
        const CourtPlace& place = m_center.courts[static_cast<size_t>(m ? m->court : 0)];
        if (m && m_closeUp >= 0 && m_closeUp < static_cast<int>(m->players.size())) {
            // KHY_TENNIS_CLOSEUP: side on to one player, close, for looking at the strokes.
            const Player& p = player(m->players[static_cast<size_t>(m_closeUp)]);
            const float s = static_cast<float>(m->score.sideOf(p.team));
            const float d = m_closeUpDistance / 3.8f;
            main.position = place.toWorld(p.feet + glm::vec3(-3.6f * s * d, 1.1f + 0.4f * std::abs(d), -1.2f * s * d));
            main.target = place.toWorld(p.feet + glm::vec3(0.0f, 1.1f, 0.0f));
            return;
        }
        if (m_testBall && m_closeUp >= 0) {
            // KHY_TENNIS_BALLTEST + KHY_TENNIS_CLOSEUP: low and side on to the
            // net's middle, to watch the mesh catch the ball (task 199).
            main.position = place.toWorld({ 3.2f, 1.1f, 2.6f });
            main.target = place.toWorld({ 0.0f, 0.55f, 0.0f });
            return;
        }
        glm::vec3 ball = m && m->ball ? m->ball->position() : glm::vec3(0.0f);
        if (m_testBall) ball = m_testBall->position();
        // The TV view: high behind one end, the whole court in sight over
        // the near fence, drifting a little with the ball.
        const glm::vec3 want = place.toWorld({ ball.x * 0.25f, 13.0f, kHalfLength + 10.0f });
        const glm::vec3 look = place.toWorld({ ball.x * 0.2f, 0.0f, 6.0f }); // aimed so both baselines and a few steps behind them fit
        main.position = m_broadcastInit ? main.position + (want - main.position) * k : want;
        main.target = m_broadcastInit ? main.target + (look - main.target) * k : look;
        m_broadcastInit = true;
        return;
    }
    const std::vector<khy::ViewRect> rects = khy::splitScreen(static_cast<int>(seen.size()), true);
    int playing = 0;
    for (const Seen& s : seen) playing += s.p ? 1 : 0;
    for (size_t i = 0; i < seen.size(); ++i) {
        khy::Camera* src = seen[i].walkerCam;
        if (seen[i].p) {
            Player& p = *seen[i].p;
            const Match& m = *seen[i].m;
            const CourtPlace& place = m_center.courts[static_cast<size_t>(m.court)];
            const int side = m.score.sideOf(p.team);
            const float s = static_cast<float>(side);
            // Close behind the player, a little above (khy::CameraRig, like
            // Climb Race): the ball comes toward you, so you see it come and
            // can get the racket back in time. The right stick looks round;
            // let go and it settles back to looking over the net (and swings
            // round when ends change).
            const glm::vec3 toNet = place.dirToWorld({ 0.0f, 0.0f, -s });
            const float home = glm::degrees(std::atan2(toNet.x, -toNet.z));
            glm::vec2 look(0.0f);
            if (p.input >= 0) look = m_input->map(p.input).axis2("look.rate");
            p.idleLook = glm::length(look) > 0.05f ? 0.0f : p.idleLook + dt;
            if (p.camSide != side) p.idleLook = 10.0f;
            p.camSide = side;
            p.rig.addLook(look.x * kLookSpeed * dt, look.y * kLookSpeed * 0.7f * dt);
            if (!p.cameraInit) {
                p.rig.yaw = home;
                p.rig.pitch = kCamPitch;
            } else if (p.idleLook > 0.8f) {
                const float back = 1.0f - std::exp(-2.5f * dt);
                p.rig.yaw += std::remainder(home - p.rig.yaw, 360.0f) * back;
                p.rig.pitch += (kCamPitch - p.rig.pitch) * back;
            }
            p.rig.settings.armLength = playing > 2 ? 4.8f : 4.2f;
            p.rig.settings.pivotHeight = 2.0f;
            p.rig.settings.shoulderOffset = 0.45f; // over the shoulder: the ball coming in isn't behind you
            p.rig.settings.positionLag = 8.0f;
            p.rig.settings.pitchMin = -45.0f;
            p.rig.settings.pitchMax = 20.0f;
            p.rig.settings.fovDegrees = main.fovDegrees;
            khy::RigidWorld& world = m_rigid->world();
            p.rig.update(dt, world.characterDrawPosition(p.body, m_app->fixedAlpha()),
                         [this, &world](const glm::vec3& from, const glm::vec3& dir, float maxDist) {
                             const auto hit = world.raycast(from, dir, maxDist, [this](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return !seeThrough(b); });
                             return hit.hit ? hit.distance : maxDist;
                         },
                         p.camera);
            // The camera never moves on its own (Kees 2026-11-25): what is between it and you is cut away round you.
            m_app->lighting().cutouts[std::min(i, m_app->lighting().cutouts.size() - 1)] = p.rig.cutout();
            p.cameraInit = true;
            src = &p.camera;
        }
        khy::Camera& cam = i == 0 ? main : *src;
        if (&cam != &main) {
            cam.fovDegrees = main.fovDegrees;
            cam.nearPlane = main.nearPlane;
            cam.farPlane = main.farPlane;
        } else {
            main.position = src->position;
            main.target = src->target;
        }
        if (seen.size() > 1) views.push_back({ cam, rects[i] });
    }
}

} // namespace tennis
