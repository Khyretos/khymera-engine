#include "PhysicsTheoryModule.h"

#include "TheoryBench.h"

#include "khy/Parse.h"
#include "khy/Application.h"
#include "khy/ConvexPieces.h"
#include "khy/DemoControls.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/UserData.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/UiModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <typeindex>

namespace khy_theory {
namespace {

constexpr float kPen = 1.5f;        // half the side of a pane's floor (m)
constexpr float kPaneStep = 3.6f;   // from one pane's middle to the next
constexpr float kWall = 6.0f;       // the unseen walls' height, so a tall drop stays in
constexpr float kFeel = 0.025f;     // real faces are felt with points at most this far apart (m)
constexpr int kPieces = 16;         // the most convex pieces one thing is cut into
constexpr float kTolerances[] = {0.02f, 0.001f, 0.0005f};
const glm::vec3 kPole{-0.8f, 0.0f, 0.0f};
constexpr float kPoleHalf = 0.04f, kPoleTop = 0.7f;
constexpr int kMostRings = 5, kMostBalls = 36;

// Flat-shaded triangles (every 3 corners one face) as a model of one colour.
khy::ModelData flatModel(const std::vector<glm::vec3>& triangles, const glm::vec3& colour, const std::string& name) {
    khy::ModelData d;
    khy::ModelMaterial material;
    material.name = name;
    material.baseColor = colour;
    material.roughness = 0.7f;
    d.materials.push_back(material);
    khy::ModelMesh mesh;
    mesh.name = name;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
        glm::vec3 n = glm::cross(triangles[i + 1] - triangles[i], triangles[i + 2] - triangles[i]);
        const float length = glm::length(n);
        if (length < 1e-12f) continue;
        n /= length;
        for (size_t k = 0; k < 3; ++k) {
            khy::ModelVertex v;
            v.position = triangles[i + k];
            v.normal = n;
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
            mesh.indices.push_back(uint32_t(mesh.vertices.size()));
            mesh.vertices.push_back(v);
        }
    }
    d.meshes.push_back(std::move(mesh));
    d.boundsMin = lo;
    d.boundsMax = hi;
    return d;
}

std::vector<glm::vec3> trianglesOf(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) {
    std::vector<glm::vec3> out;
    out.reserve(indices.size());
    for (uint32_t i : indices) out.push_back(points[i]);
    return out;
}

glm::mat4 place(const glm::vec3& at, const glm::vec3& size) { return glm::scale(glm::translate(glm::mat4(1.0f), at), size); }

} // namespace

std::vector<khy::ModuleDependency> PhysicsTheoryModule::dependencies() const {
    return { { std::type_index(typeid(khy::ModelModule)), true, "draws the things that fall" } };
}

float PhysicsTheoryModule::random01() {
    m_rng = m_rng * 1664525u + 1013904223u;
    return float(m_rng >> 8) / float(1u << 24);
}

khy::ModelModule::ModelId PhysicsTheoryModule::modelOf(const std::string& key, const std::vector<glm::vec3>& triangles, const glm::vec3& colour) {
    return m_models->add(flatModel(triangles, colour, key), "physics_theory/" + key);
}

int PhysicsTheoryModule::addShape(TheoryShape shape) {
    measure(shape);
    ShapeData d;
    d.model = modelOf(shape.name, trianglesOf(shape.points, shape.indices), shape.colour);
    d.map = khy::DistanceMap::bake(shape.points, shape.indices, 48);
    d.feel = khy::DistanceMap::shellPoints(shape.points, shape.indices, kFeel);
    for (const glm::vec3& p : shape.points) d.reach = std::max(d.reach, glm::length(p));
    if (shape.dented) {
        d.wrapModel = modelOf(shape.name + " wrap", shape.wrap, glm::vec3(0.95f, 0.95f, 1.0f));
        d.pieces = khy::convexPieces(shape.points, shape.indices, kPieces);
        std::vector<glm::vec3> all;
        for (const std::vector<glm::vec3>& piece : d.pieces) {
            const std::vector<glm::vec3> hull = khy::convexHullTriangles(piece, 1.0e-4f);
            all.insert(all.end(), hull.begin(), hull.end());
        }
        if (!all.empty()) d.piecesModel = modelOf(shape.name + " pieces", all, glm::vec3(0.95f, 0.95f, 1.0f));
    }
    d.shape = std::move(shape);
    m_shapes.push_back(std::move(d));
    return int(m_shapes.size()) - 1;
}

void PhysicsTheoryModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    m_camera = app.getModule<khy::OrbitCameraModule>();
    m_lines = app.getModule<khy::DebugDrawModule>();

    m_setup = std::make_unique<khy::RigidWorld>();
    m_ring = addShape(makeRing(0.17f, 0.045f));
    m_tube = addShape(makeTube(0.14f, 0.10f, 0.30f));
    m_cup = addShape(makeCup(0.15f, 0.12f, 0.26f, 0.03f));
    m_dumbbell = addShape(makeDumbbell(0.11f, 0.035f, 0.42f));
    m_ball = addShape(makeBall(0.08f));
    m_crate = addShape(makeCrate(glm::vec3(0.13f, 0.10f, 0.16f)));
    {
        // Through the hole: a bucket and a tall pipe that hold many balls.
        TheoryShape bucket = makeCup(0.25f, 0.215f, 0.36f, 0.035f);
        bucket.name = "bucket";
        m_bucket = addShape(std::move(bucket));
        TheoryShape pipe = makeTube(0.135f, 0.10f, 0.62f);
        pipe.name = "pipe";
        m_pipe = addShape(std::move(pipe));
    }
    m_setup.reset();
    {
        TheoryShape box = makeCrate(glm::vec3(1.0f));
        m_boxModel = modelOf("box", trianglesOf(box.points, box.indices), glm::vec3(1.0f));
    }

    m_panes[0].way = Way::Wrap;
    m_panes[0].title = "LEFT: one wrap (the usual default)";
    m_panes[1].way = Way::Pieces;
    m_panes[1].title = "MIDDLE: automatic pieces (the engine today)";
    m_panes[2].way = Way::Faces;
    m_panes[2].title = "RIGHT: automatic (the theory)";
    m_panes[0].shortTitle = "Usual: one wrap";
    m_panes[1].shortTitle = "Engine today: pieces";
    m_panes[2].shortTitle = "Kontact: real faces";
    for (size_t i = 0; i < m_panes.size(); ++i) m_panes[i].x = (1.0f - float(i)) * kPaneStep; // the camera looks along -z: +x is the left of the screen

    // For films and screenshots from a script: KHY_THEORY_SCENE=pile, KHY_THEORY_COUNT=<bodies>, KHY_THEORY_SEEN=1.
    if (const char* e = std::getenv("KHY_THEORY_SCENE"); e && e[0] == 'p') m_sceneIndex = 1;
    if (const char* e = std::getenv("KHY_THEORY_COUNT")) m_count = std::clamp(khy::toInt(e), 10, 600);
    if (const char* e = std::getenv("KHY_THEORY_SEEN")) m_showSeen = e[0] == '1';
    if (const char* e = std::getenv("KHY_THEORY_CLOSE")) m_closeUp = e[0] == '1'; // the camera close to the real-faces pane

    restart();
    defineInput();
    buildPanel();
    // KHY_THEORY_BENCH=1: the benchmark starts by itself (a phone driven over adb cannot press the panel's button).
    if (const char* e = std::getenv("KHY_THEORY_BENCH"); e && e[0] == '1') runBench();
}

void PhysicsTheoryModule::shutdown() {
    m_signs.closePage(); // while the UI still runs
    if (m_bench.joinable()) m_bench.join();
    m_tint.reset(); // (its GPU buffers, while the device is still there)
    for (Pane& pane : m_panes) {
        clearPane(pane);
        pane.world.reset();
    }
}

void PhysicsTheoryModule::clearPane(Pane& pane) {
    for (Thing& t : pane.things) {
        m_models->remove(t.drawn);
        if (t.seen) m_models->remove(t.seen);
    }
    for (khy::ModelModule::InstanceId id : pane.scenery) m_models->remove(id);
    pane.things.clear();
    pane.scenery.clear();
    const Way way = pane.way;
    const char* title = pane.title;
    const char* shortTitle = pane.shortTitle;
    const uint32_t sign = pane.sign;
    const float x = pane.x;
    pane.world.reset();
    pane = Pane{};
    pane.way = way;
    pane.title = title;
    pane.shortTitle = shortTitle;
    pane.sign = sign;
    pane.x = x;
}

khy::ModelModule::InstanceId PhysicsTheoryModule::addBox(Pane& pane, const glm::vec3& middle, const glm::vec3& half, const glm::vec3& colour, bool drawn) {
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Box;
    b.halfExtents = half;
    b.motion = khy::RigidWorld::Motion::Static;
    b.position = middle;
    pane.world->add(b);
    if (!drawn) return 0;
    const khy::ModelModule::InstanceId id = m_models->spawn(m_boxModel, place(middle + glm::vec3(pane.x, 0.0f, 0.0f), half));
    m_models->setTint(id, colour);
    pane.scenery.push_back(id);
    return id;
}

void PhysicsTheoryModule::buildPane(Pane& pane) {
    khy::RigidWorld::Settings s;
    s.threads = m_oneCore ? 0 : -1;
    s.stepsPerFrame = m_stepsPerFrame;
    s.overlapAllowed = kTolerances[m_tolerance];
    if (pane.way == Way::Faces) {
        s.contactMemory = m_rememberLoosely ? 0.005f : 0.001f;
        s.mapOnePlane = m_onePlane;
        s.mapGapRule = m_gapRule;
    }
    pane.world = std::make_unique<khy::RigidWorld>(s);

    const glm::vec3 floorColour = pane.way == Way::Wrap ? glm::vec3(0.42f, 0.34f, 0.34f) : pane.way == Way::Pieces ? glm::vec3(0.34f, 0.37f, 0.44f) : glm::vec3(0.33f, 0.43f, 0.35f);
    addBox(pane, glm::vec3(0.0f, -0.25f, 0.0f), glm::vec3(kPen, 0.25f, kPen), floorColour, true);
    // The walls: a low rim to see, a tall wall to keep a high drop in.
    for (int side = 0; side < 4; ++side) {
        const bool alongX = side < 2;
        const float sign = side % 2 == 0 ? -1.0f : 1.0f;
        const glm::vec3 middle = alongX ? glm::vec3(0.0f, 0.0f, sign * (kPen + 0.05f)) : glm::vec3(sign * (kPen + 0.05f), 0.0f, 0.0f);
        const glm::vec3 half = alongX ? glm::vec3(kPen + 0.1f, 0.0f, 0.05f) : glm::vec3(0.05f, 0.0f, kPen);
        addBox(pane, middle + glm::vec3(0.0f, kWall * 0.5f, 0.0f), half + glm::vec3(0.0f, kWall * 0.5f, 0.0f), floorColour, false);
        const khy::ModelModule::InstanceId rim = m_models->spawn(m_boxModel, place(middle + glm::vec3(pane.x, 0.06f, 0.0f), half + glm::vec3(0.0f, 0.06f, 0.0f)));
        m_models->setTint(rim, floorColour * 0.8f);
        pane.scenery.push_back(rim);
    }

    if (m_sceneIndex == 0) {
        // Through the hole: a pole to throw rings over, a cup and a pipe to drop balls into. The cup and the pipe are
        // moving bodies (heavy, so they stand): a thing that never moves may be its exact faces in any engine.
        addBox(pane, kPole + glm::vec3(0.0f, kPoleTop * 0.5f, 0.0f), glm::vec3(kPoleHalf, kPoleTop * 0.5f, kPoleHalf), glm::vec3(0.85f, 0.85f, 0.8f), true);
        addThing(pane, m_bucket, glm::vec3(0.1f, 0.181f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 4000.0f);
        pane.cup = pane.things.back().body;
        addThing(pane, m_pipe, glm::vec3(0.9f, 0.311f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 4000.0f);
        pane.tube = pane.things.back().body;
        return;
    }
    // The pile: everything at once, in layers, nothing starting inside anything else. The same numbers in every pane.
    const int kinds[6] = {m_ring, m_tube, m_cup, m_dumbbell, m_ball, m_crate};
    const int perSide = 5;
    const float spacing = 0.56f;
    for (int i = 0; i < m_count; ++i) {
        const int layer = i / (perSide * perSide), cell = i % (perSide * perSide);
        const glm::vec3 at((float(cell % perSide) - 2.0f) * spacing, 0.5f + float(layer) * spacing, (float(cell / perSide) - 2.0f) * spacing);
        const glm::vec3 axis = glm::normalize(glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) + glm::vec3(1e-3f));
        addThing(pane, kinds[i % 6], at, glm::angleAxis(random01() * 6.28f, axis));
    }
}

void PhysicsTheoryModule::addThing(Pane& pane, int shapeIndex, const glm::vec3& at, const glm::quat& turn, float density) {
    const ShapeData& d = m_shapes[size_t(shapeIndex)];
    khy::RigidWorld::BodyDesc b;
    b.position = at;
    b.rotation = turn;
    b.density = density;
    b.friction = 0.5f;
    b.restitution = 0.05f;
    if (d.shape.ballRadius > 0.0f) {
        b.shape = khy::RigidWorld::Shape::Sphere; // a ball is a ball everywhere
        b.radius = d.shape.ballRadius;
        b.spinLoss = 0.8f; // a true ball never stops rolling by itself and would keep its whole pile awake
    } else if (pane.way == Way::Faces) {
        // "Physics on" and nothing else: the engine picks per model. No dents: its wrap, which is then the thing itself
        // and cheapest (contact-theory.md, section 13). Dents or holes: its real faces.
        b.shape = khy::RigidWorld::Shape::Automatic;
        b.points = d.shape.points;
        b.indices = d.shape.indices;
        b.mapPointSpacing = kFeel;
        b.shareKey = "theory/" + d.shape.name;
    } else if (!d.shape.dented || pane.way == Way::Wrap) {
        b.shape = khy::RigidWorld::Shape::ConvexHull;
        b.points = d.shape.points;
        b.shareKey = "theory/" + d.shape.name;
    } else {
        b.shape = khy::RigidWorld::Shape::Compound;
        b.parts = d.pieces;
    }
    Thing t;
    t.shape = shapeIndex;
    t.body = pane.world->add(b);
    const glm::mat4 shown = glm::translate(glm::mat4(1.0f), glm::vec3(pane.x, 0.0f, 0.0f)) * pane.world->transform(t.body);
    t.drawn = m_models->spawn(d.model, shown);
    const khy::ModelModule::ModelId seen = !d.shape.dented ? 0 : pane.way == Way::Wrap ? d.wrapModel : pane.way == Way::Pieces ? d.piecesModel : 0;
    if (seen) {
        t.seen = m_models->spawn(seen, shown);
        m_models->setOpacity(t.seen, 0.45f);
        m_models->setVisible(t.seen, m_showSeen);
    }
    pane.things.push_back(t);
}

void PhysicsTheoryModule::showSeen() {
    for (Pane& pane : m_panes)
        for (Thing& t : pane.things)
            if (t.seen) m_models->setVisible(t.seen, m_showSeen);
}

void PhysicsTheoryModule::restart() {
    m_rng = 0x1234abcdu;
    for (Pane& pane : m_panes) {
        clearPane(pane);
        const uint32_t seed = m_rng; // every pane gets the same drop
        buildPane(pane);
        if (&pane != &m_panes.back()) m_rng = seed;
    }
    m_dropTimer = 0.5f;
    m_dropped = 0;
    m_simSeconds = 0.0;
    m_measureTimer = 0.0f;
    if (m_camera) {
        if (m_sceneIndex == 0) m_camera->setView(glm::vec3(-1.9f, 0.4f, 0.0f), 10.5f, -0.42f, 0.0f); // off to one side: the panel covers the right of the screen
        else m_camera->setView(glm::vec3(-2.15f, 1.0f, 0.0f), 11.5f, -0.35f, 0.0f);
        if (m_closeUp) lookCloser();
    }
}

// Through the hole: one more thing into every pane, the same one at the same spot. Rings over the pole, balls over the
// cup and the pipe in turn.
void PhysicsTheoryModule::dropNext() {
    const int turn = m_dropped++;
    const float dx = (random01() - 0.5f) * 0.03f, dz = (random01() - 0.5f) * 0.03f, tilt = (random01() - 0.5f) * 0.2f;
    for (Pane& pane : m_panes) {
        if (turn % 3 == 0 && pane.rings < kMostRings) {
            addThing(pane, m_ring, kPole + glm::vec3(dx, kPoleTop + 0.6f, dz), glm::angleAxis(tilt, glm::vec3(1.0f, 0.0f, 0.0f)));
            ++pane.rings;
        } else if (pane.balls < kMostBalls) {
            const glm::vec3 over = pane.world->position(turn % 3 == 1 ? pane.cup : pane.tube);
            addThing(pane, m_ball, glm::vec3(over.x + dx, 1.5f, over.z + dz), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            ++pane.balls;
        }
    }
}

void PhysicsTheoryModule::count(Pane& pane) {
    pane.ringsOnPole = pane.ballsInside = 0;
    if (m_sceneIndex != 0) return;
    const glm::vec3 cup = pane.world->position(pane.cup), tube = pane.world->position(pane.tube);
    const auto beside = [](const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); };
    for (const Thing& t : pane.things) {
        const glm::vec3 p = pane.world->position(t.body);
        if (t.shape == m_ring && beside(p, kPole) < 0.1f && p.y < kPoleTop - 0.02f) ++pane.ringsOnPole;
        if (t.shape == m_ball && ((beside(p, cup) < 0.215f && p.y < cup.y + 0.18f) || (beside(p, tube) < 0.10f && p.y < tube.y + 0.31f))) ++pane.ballsInside;
    }
}

// How deep neighbours sit in each other, on their real faces (the same maps in every pane, whatever shape the pane's
// physics used): each thing's points against the other's map, both ways.
void PhysicsTheoryModule::measureOverlap(Pane& pane) {
    pane.deepest = 0.0f;
    pane.touching = pane.deeper2 = pane.deeper5 = 0;
    const size_t n = pane.things.size();
    std::vector<glm::mat4> at(n);
    std::vector<glm::vec3> middle(n);
    for (size_t i = 0; i < n; ++i) {
        at[i] = pane.world->transform(pane.things[i].body);
        middle[i] = glm::vec3(at[i][3]);
    }
    for (size_t i = 0; i < n; ++i) {
        const ShapeData& a = m_shapes[size_t(pane.things[i].shape)];
        for (size_t j = i + 1; j < n; ++j) {
            const ShapeData& b = m_shapes[size_t(pane.things[j].shape)];
            const float reach = a.reach + b.reach;
            const glm::vec3 d = middle[i] - middle[j];
            if (glm::dot(d, d) > reach * reach) continue;
            const float depth = std::max(khy::DistanceMap::deepestInside(a.feel, at[i], b.map, at[j]),
                                         khy::DistanceMap::deepestInside(b.feel, at[j], a.map, at[i]));
            if (depth <= 0.0f) continue;
            ++pane.touching;
            if (depth > pane.deepest) {
                pane.deepest = depth;
                pane.deepestA = pane.things[i].shape;
                pane.deepestB = pane.things[j].shape;
            }
            if (depth > 0.002f) ++pane.deeper2;
            if (depth > 0.005f) ++pane.deeper5;
        }
    }
}

void PhysicsTheoryModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    if (m_paused) return;
    m_simSeconds += double(ctx.fixedDt);
    if (m_sceneIndex == 0) {
        m_dropTimer -= ctx.fixedDt;
        if (m_dropTimer <= 0.0f) {
            m_dropTimer = 0.55f;
            dropNext();
        }
    }
    for (Pane& pane : m_panes) {
        pane.world->step(ctx.fixedDt);
        const double ms = pane.world->lastStepMs();
        pane.msAverage = pane.msAverage <= 0.0 ? ms : pane.msAverage + (ms - pane.msAverage) * 0.03;
        if (m_simSeconds > 0.25) pane.msWorst = std::max(pane.msWorst, ms);
        pane.awake = pane.world->activeBodyCount();
        if (pane.awake > 0) pane.restedAt = -1.0;
        else if (pane.restedAt < 0.0) pane.restedAt = m_simSeconds;
        count(pane);
    }
    // The overlap numbers: one pane every sixth of a second, so each is fresh twice a second.
    m_measureTimer -= ctx.fixedDt;
    if (m_measureTimer <= 0.0f) {
        m_measureTimer = 1.0f / 6.0f;
        measureOverlap(m_panes[size_t(m_measurePane)]);
        m_measurePane = (m_measurePane + 1) % int(m_panes.size());
    }
}

void PhysicsTheoryModule::update(const khy::UpdateContext& ctx) {
    for (Pane& pane : m_panes) {
        const glm::mat4 shift = glm::translate(glm::mat4(1.0f), glm::vec3(pane.x, 0.0f, 0.0f));
        for (Thing& t : pane.things) {
            const glm::mat4 shown = shift * pane.world->transform(t.body);
            m_models->setTransform(t.drawn, shown);
            if (t.seen && m_showSeen) m_models->setTransform(t.seen, shown);
        }
    }
    if (m_showTouch && m_lines) drawTouchPoints();
    else m_tintShown = false;
    // The signs over the panes: what each is, what a step costs there now, and in the pile why the real faces cost more.
    auto* ui = m_app->getModule<khy::UiModule>();
    if (!ui) return;
    m_signTimer -= ctx.dt;
    if (m_signTimer <= 0.0f) {
        m_signTimer = 0.5f;
        for (Pane& pane : m_panes) {
            const glm::vec3 over(pane.x, m_sceneIndex == 0 ? 1.9f : 3.2f, 0.0f);
            if (!pane.sign) pane.sign = m_signs.add({ over, pane.shortTitle, "", 60.0f });
            m_signs.move(pane.sign, over);
            char line[256];
            if (m_sceneIndex == 0)
                std::snprintf(line, sizeof line, "A step costs %.2f ms. Rings over the pole: %d of %d. Balls inside: %d of %d.", pane.msAverage, pane.ringsOnPole, pane.rings, pane.ballsInside, pane.balls);
            else
                std::snprintf(line, sizeof line, "A step costs %.2f ms. Awake: %zu of %zu. Touching pairs: %zu.%s", pane.msAverage, pane.awake, pane.things.size(), pane.touching,
                              pane.way == Way::Faces ? " Slower here: every real touch in the pile is worked out; a wrap has far fewer." : "");
            m_signs.setText(pane.sign, pane.shortTitle, line);
        }
    }
    m_signs.show(*ui, m_app->camera());
}

// What every surface point of the things in the real-faces pane did in the touch test, drawn on the thing:
// orange with a short line the way it is pushed = counts as a touch; yellow = near but does not count; white = was
// read, too far; grey = never asked (its whole group was too far). The grey ones are left out in a big pile.
// The camera close to the real-faces pane: the pole and its rings, or the foot of the pile.
void PhysicsTheoryModule::lookCloser() {
    if (!m_camera) return;
    const float x = m_panes.back().x;
    if (m_sceneIndex == 0) m_camera->setView(glm::vec3(x + kPole.x - 0.35f, 0.22f, kPole.z), 2.0f, -0.45f, 0.35f);
    else m_camera->setView(glm::vec3(x - 0.5f, 0.35f, 0.0f), 3.2f, -0.4f, 0.3f);
}

void PhysicsTheoryModule::drawTouchPoints() {
    // Kees 2026-12-05: the old marks (crosses drawn with 2 cm thick lines) were big squares over the faces they were
    // about. Now nothing is drawn on top: the faces that touch are tinted (handoff kontact-view/TINTED-FACES-SPEC.md).
    // A corner of the thing's model takes the strongest state of the surface points within one point spacing of it,
    // fading with the distance, so a patch fades over a triangle and the triangle grid does not show:
    //   touching  brand orange, mixed in 0.75; deeper than the allowed overlap it goes to red at 0.9 ("too deep"),
    //   near      yellow at 0.4,
    // (0.45 and 0.25, as first written in the spec, read as thin faint bands in the still: Kontact thread, 5 Dec.)
    // A corner takes points within two spacings, fading only near the edge of that, so a patch reaches the model's
    // corners even where they are several centimetres apart (a ring's lathe).
    //   read, never asked: no tint (the panel still counts them).
    // The touched triangles are drawn again a hair off the face with those corner colours and the thing's own light.
    using State = khy::RigidWorld::TouchViewPoint::State;
    const glm::vec3 orange(1.0f, 0.54f, 0.12f), yellow(1.0f, 0.85f, 0.2f), red(0.94f, 0.42f, 0.35f);
    const float spacing = 2.0f * kFeel; // how far a corner takes points from: two of their spacings on the faces
    std::vector<khy::Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<glm::vec3> world;
    std::vector<float> strength;
    std::vector<glm::vec3> tint;
    std::vector<const khy::RigidWorld::TouchViewPoint*> lit;
    for (size_t& n : m_touchCount) n = 0;
    for (Pane& pane : m_panes) {
        if (pane.way != Way::Faces || !pane.world) continue;
        const float allowed = std::max(pane.world->overlapAllowed(), 1e-4f);
        for (const Thing& t : pane.things) {
            if (!pane.world->touchView(t.body, m_touchView)) continue;
            lit.clear();
            for (const khy::RigidWorld::TouchViewPoint& p : m_touchView) {
                ++m_touchCount[size_t(p.state)];
                if (p.state == State::Touch || p.state == State::Near) lit.push_back(&p);
            }
            if (lit.empty() || !t.drawn) continue;
            const TheoryShape& shape = m_shapes[size_t(t.shape)].shape;
            // (touchView's points are where the physics has the body: the pane's own zero. The drawn copy is moved
            // over to its pane; the body's own place is the drawn place less that shift.)
            const glm::vec3 shift(pane.x, 0.0f, 0.0f);
            const glm::mat4 drawnAt = m_models->transform(t.drawn);
            world.resize(shape.points.size());
            strength.assign(shape.points.size(), 0.0f);
            tint.assign(shape.points.size(), shape.colour);
            for (size_t i = 0; i < shape.points.size(); ++i) {
                world[i] = glm::vec3(drawnAt * glm::vec4(shape.points[i], 1.0f));
                float touchS = 0.0f, nearS = 0.0f;
                glm::vec3 touchTint = orange;
                for (const khy::RigidWorld::TouchViewPoint* p : lit) {
                    const float d = glm::length(world[i] - (p->at + shift));
                    if (d >= spacing) continue;
                    const float fade = 1.0f - (d / spacing) * (d / spacing);
                    if (p->state == State::Touch) {
                        const float deep = std::clamp(-p->gap / allowed, 0.0f, 1.0f); // 0 at a gap of 0, 1 at the allowed overlap
                        const float s = (0.75f + 0.15f * deep) * fade;
                        if (s > touchS) {
                            touchS = s;
                            touchTint = glm::mix(orange, red, deep);
                        }
                    } else {
                        nearS = std::max(nearS, 0.4f * fade);
                    }
                }
                if (touchS > 0.0f) { // the strongest state wins
                    strength[i] = touchS;
                    tint[i] = touchTint;
                } else if (nearS > 0.0f) {
                    strength[i] = nearS;
                    tint[i] = yellow;
                }
            }
            for (size_t k = 0; k + 2 < shape.indices.size(); k += 3) {
                const uint32_t a = shape.indices[k], b = shape.indices[k + 1], c = shape.indices[k + 2];
                if (strength[a] <= 0.0f && strength[b] <= 0.0f && strength[c] <= 0.0f) continue;
                glm::vec3 n = glm::cross(world[b] - world[a], world[c] - world[a]);
                const float len = glm::length(n);
                if (len < 1e-12f) continue;
                n /= len;
                for (uint32_t corner : { a, b, c }) {
                    khy::Vertex v{};
                    v.position = world[corner] + n * 0.0008f; // a hair off the face, so the face itself does not cover it
                    v.normal = n;
                    v.color = glm::mix(shape.colour, tint[corner], strength[corner]);
                    indices.push_back(uint32_t(vertices.size()));
                    vertices.push_back(v);
                }
            }
            if (m_showPush) {
                // One thin line per thing that touches: from the middle of its touching points, the way they push.
                glm::vec3 middle(0.0f), out(0.0f);
                int n = 0;
                for (const khy::RigidWorld::TouchViewPoint* p : lit)
                    if (p->state == State::Touch) {
                        middle += p->at;
                        out += p->out;
                        ++n;
                    }
                if (n > 0 && glm::length(out) > 1e-6f)
                    m_lines->line(middle / float(n) + shift, middle / float(n) + shift + glm::normalize(out) * 0.03f, orange, 0.0012f, false);
            }
        }
    }
    if (!m_tint) m_tint = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_tintShown = !indices.empty();
    if (m_tintShown) m_tint->upload(vertices, indices);
}

void PhysicsTheoryModule::render(const khy::RenderContext& ctx) {
    if (m_showTouch && m_tintShown && m_tint) m_tint->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
}

std::string PhysicsTheoryModule::numbers(const Pane& pane, int row) const {
    char line[256] = "";
    switch (row) {
    case 0: std::snprintf(line, sizeof line, "step %.2f ms (worst %.2f)", pane.msAverage, pane.msWorst); break;
    case 1:
        if (pane.restedAt >= 0.0) std::snprintf(line, sizeof line, "at rest since %.1f s (%zu bodies)", pane.restedAt, pane.things.size());
        else std::snprintf(line, sizeof line, "awake %zu of %zu", pane.awake, pane.things.size());
        break;
    case 2:
        if (pane.deepest > 0.0f)
            std::snprintf(line, sizeof line, "deepest inside each other %.1f mm (%s and %s)", double(pane.deepest) * 1000.0, m_shapes[size_t(pane.deepestA)].shape.name.c_str(),
                          m_shapes[size_t(pane.deepestB)].shape.name.c_str());
        else std::snprintf(line, sizeof line, "nothing inside anything");
        break;
    case 3: std::snprintf(line, sizeof line, "pairs touching %zu, deeper than 2 mm %zu, than 5 mm %zu", pane.touching, pane.deeper2, pane.deeper5); break;
    default: std::snprintf(line, sizeof line, "rings over the pole %d of %d, balls inside %d of %d", pane.ringsOnPole, pane.rings, pane.ballsInside, pane.balls); break;
    }
    return line;
}

void PhysicsTheoryModule::defineInput() {
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (!c) return;
    c->scenes({ "Through the hole", "Pile" }, [this] { return m_sceneIndex; }, [this](int i) {
        m_sceneIndex = i;
        restart();
    });
    c->onPress(khy::demo_controls::kReset, "drop again", [this] { restart(); });
    c->onPress(khy::demo_controls::kUse, "show what the physics sees", [this] {
        m_showSeen = !m_showSeen;
        showSeen();
    });
    c->onPress("jump", "pause", [this] { m_paused = !m_paused; }); // not "fire": a click on the panel is a left click too
}

void PhysicsTheoryModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    const auto again = [this] { restart(); };
    const auto pile = [this] { return m_sceneIndex == 1; };

    auto& top = panel->section("Physics theory");
    top.choice("Scene", &m_sceneIndex, { "Through the hole", "Pile" }, again);
    top.text("{scene.next} scene  {reset} drop again  {use} what the physics sees  {jump} pause");
    top.toggle("Show what the physics sees", &m_showSeen, [this] { showSeen(); });
    top.note("The pale shell over a thing is the shape the physics uses for it there: left its wrap, middle its convex pieces. Where the shell stands off the colour, the physics is wrong by that much. The right pane has no shell: there the physics uses the thing itself.");
    top.showIf([this] { return m_showSeen; });
    top.toggle("Show the touch points (real faces)", &m_showTouch);
    top.button("Look closer at the real faces", [this] { lookCloser(); });
    top.text([this] {
        char line[200];
        std::snprintf(line, sizeof line, "touching %zu, near %zu, read %zu, never asked %zu", m_touchCount[3], m_touchCount[2], m_touchCount[1], m_touchCount[0]);
        return std::string(line);
    });
    top.showIf([this] { return m_showTouch; });
    top.toggle("Show the way each touch pushes", &m_showPush);
    top.showIf([this] { return m_showTouch; });
    top.note("The faces that touch are tinted: orange where they count as a touch, turning red where they are deeper than allowed, yellow where they are near but do not count. The rest of each thing looks as it always does.");
    top.showIf([this] { return m_showTouch; });
    top.note("The same drop three times. Only the collision shape of the dented things differs: balls are balls and crates are their own wrap in every pane.");

    auto& n = panel->section("The numbers");
    for (size_t i = 0; i < m_panes.size(); ++i) {
        n.heading(m_panes[i].title);
        for (int row = 0; row < 5; ++row) {
            n.text([this, i, row] { return numbers(m_panes[i], row); });
            if (row == 4) n.showIf([this] { return m_sceneIndex == 0; });
        }
    }
    n.note("Inside each other is measured on the real faces in every pane, each thing against its neighbour's. A ring lying round a ball in the left pane counts as touching and is not a fault.");

    auto& r = panel->section("The rules");
    r.slider("Bodies in the pile", &m_count, 10, 600, again).showIf(pile);
    r.slider("Steps per frame", &m_stepsPerFrame, 1, 4, again);
    r.choice("Overlap allowed", &m_tolerance, { "20 mm (usual)", "1 mm", "0.5 mm" }, again);
    r.toggle("One core", &m_oneCore, again);
    r.heading("Real faces only");
    r.toggle("One plane per pair", &m_onePlane, again);
    r.toggle("Gap rule", &m_gapRule, again);
    r.toggle("Remember touches loosely", &m_rememberLoosely, again);
    r.note("Every change drops everything again. Looking at the next frame (the path check) is always on, in every pane.");

    auto& b = panel->section("Benchmark");
    b.button("Run the benchmark", [this] { runBench(); });
    b.note("The same tests on every machine, one core, no graphics card: the usual way against ours. Takes seconds on a desktop, a few minutes on a phone; the panes pause meanwhile.");
    for (size_t row = 0; row < 12; ++row)
        b.text([this, row] {
            std::lock_guard<std::mutex> lock(m_benchLock);
            if (row < m_benchLines.size()) return m_benchLines[row];
            return std::string(row == m_benchLines.size() && m_benchRunning ? "working..." : "");
        });
}

void PhysicsTheoryModule::runBench() {
    if (m_benchRunning.exchange(true)) return;
    if (m_bench.joinable()) m_bench.join();
    {
        std::lock_guard<std::mutex> lock(m_benchLock);
        m_benchLines.clear();
    }
    m_paused = true;
    m_bench = std::thread([this] {
        // Every line to the engine's log as well (on a phone: logcat), and all of them to a file: KHY_THEORY_BENCH_FILE,
        // or kontact-bench.txt in this user's data folder for the demo.
        const std::vector<std::string> lines = runTheoryBench([this](const std::string& line) {
            std::printf("%s\n", line.c_str());
            khy::log::get("Kontact")->info("{}", line);
            std::lock_guard<std::mutex> lock(m_benchLock);
            m_benchLines.push_back(line);
        });
        const char* named = std::getenv("KHY_THEORY_BENCH_FILE");
        const std::string path = named ? std::string(named) : khy::userDataFolder("physics_theory") + "kontact-bench.txt";
        khy::isolation::ofstream file(path);
        for (const std::string& line : lines) file << line << '\n';
        if (file) khy::log::get("Kontact")->info("benchmark written to {}", path);
        else khy::log::get("Kontact")->warn("benchmark not written: {} cannot be opened (the lines are in this log)", path);
        m_benchRunning = false;
    });
}

} // namespace khy_theory
