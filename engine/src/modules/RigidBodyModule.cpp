#include "khy/modules/RigidBodyModule.h"
#include "khy/Parse.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif

#include "khy/Application.h"
#include "khy/GameManifest.h"
#include "khy/BenchRecorder.h"
#include "khy/Profiler.h"
#include "khy/ClothGpu.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"
#include "khy/MaterialLibrary.h"
#include "khy/PhysicsBridge.h"
#include "khy/PhysicsWorld.h"
#include "khy/Ragdoll.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

#include "khy/Gui.h"
#include "khy/SpawnGuard.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>

namespace khy {

namespace tb = ui::icons::tb;

RigidBodyModule::RigidBodyModule(const RigidWorld::Settings& settings) : m_settings(settings) {}

std::vector<ModuleDependency> RigidBodyModule::dependencies() const {
#if KHY_ENABLE_FEMFX
    // Optional: when FEMFX is there it steps first, so what its bodies push
    // reaches Jolt in the same step (PhysicsBridgeModule, ENG-G10).
    return { { typeid(PhysicsModule), false, "FEMFX steps first: its pushes reach Jolt in the same step" } };
#else
    return {};
#endif
}

void RigidBodyModule::init(Application& app) {
    ensureWorld(app);
    // Full cloth protection searches its pairs on the GPU when the GPU has
    // a queue of its own for it (khy/ClothGpu.h); otherwise on the CPU.
    if (app.glTier()) {
        log::get(name())->info("cloth pairs are searched on the CPU: the GL tier has no compute");
    } else {
        try {
            m_world->setClothGpu(ClothGpu::create(app.gpu()));
        } catch (const std::exception& e) {
            log::get(name())->info("cloth pairs are searched on the CPU: {}", e.what());
        }
    }
    log::get(name())->info("Jolt rigid-body world ready ({} max bodies)", m_settings.maxBodies);
}

RigidWorld& RigidBodyModule::ensureWorld(Application& app) {
    if (m_world) return *m_world;
    m_app = &app;
    // Threads from the resource governor (Jolt's pool plus the calling
    // thread), unless the game set a count. KHY_RIGID_THREADS overrides
    // both (0 = run on the calling thread only).
    if (m_settings.threads < 0) m_settings.threads = std::max(0, app.resourceBudget().workerThreads - 1);
    if (const char* t = std::getenv("KHY_RIGID_THREADS")) m_settings.threads = khy::toInt(t);
    m_world = std::make_unique<RigidWorld>(m_settings);
    // The game's own allowed overlap (game.json "physics": {"overlapAllowed": 0.001}; Game settings > Physics).
    {
        const GameManifest manifest = currentProjectManifest({});
        if (manifest.overlapAllowed >= 0.0f) m_world->setOverlapAllowed(manifest.overlapAllowed);
        if (manifest.pushOutSpeed >= 0.0f) m_world->setPushOutSpeed(manifest.pushOutSpeed);
        m_world->setSolverRounds(manifest.solverSpeedRounds, manifest.solverPushRounds); // 0 leaves the engine's own
        if (manifest.stepsPerFrame > 0) m_world->setStepsPerFrame(manifest.stepsPerFrame);
        m_world->setCrumbsTouchCrumbs(manifest.crumbsTouchCrumbs);
    }
    watch::add("Game", *m_world); // the editor's Cloth panel lists its cloth
    return *m_world;
}

void RigidBodyModule::frameStart(const UpdateContext&) { m_frameContacts.clear(); }

void RigidBodyModule::fixedUpdate(const FixedUpdateContext& ctx) {
    if (paused) return;
    Stopwatch lap;
    {
        KHY_PROFILE_SCOPE("Jolt.beforeStep");
        for (const auto& fn : m_beforeStep) fn();
    }
    const double beforeMs = lap.lapMs();
    m_world->step(ctx.fixedDt);
    spawnguard::checkFalls(*m_world, ctx.tickIndex, ctx.fixedDt); // fall guard (khy/SpawnGuard.h, test runs only)
    // Where the step went (PF2c), in the benchmark report's parts.
    if (BenchRecorder* bench = m_app ? m_app->benchmark() : nullptr) {
        const RigidWorld::StepParts p = m_world->lastStepParts();
        bench->addPart("Jolt: before step", beforeMs);
        bench->addPart("Jolt: characters", p.charactersMs);
        bench->addPart("Jolt: update", p.updateMs);
        bench->addPart("Jolt: main waited for physics workers", p.updateWaitMs); // G823, within "Jolt: update"
        bench->addPart("Jolt: vehicles", p.vehiclesMs);
        bench->setCount("Jolt: awake bodies", double(p.awakeBodies));
        bench->setCount("Jolt: held bodies", double(p.heldBodies));
        bench->setCount("Jolt: touching pairs", double(p.touchingPairs));
        m_world->reportClothParts(*bench);
    }
    std::vector<RigidWorld::Contact> c = m_world->takeContacts();
    m_frameContacts.insert(m_frameContacts.end(), c.begin(), c.end());
    noteOverlaps();
    {
        // G823: a capture's counter track, next to the module times.
        static const uint32_t waitedId = Profiler::get().intern("main thread waited for physics workers (ms)");
        Profiler::get().counter(waitedId, m_world->lastStepParts().updateWaitMs);
        m_waitAvg = m_waitAvg * 0.95 + m_world->lastStepParts().updateWaitMs * 0.05;
    }
    const double ms = m_world->lastStepMs();
    m_msAvg = m_msAvg * 0.95 + ms * 0.05;
    m_msMax = std::max(m_msMax * 0.995, ms);
}

uint32_t RigidBodyModule::addBodyNamer(std::function<std::string(RigidWorld::BodyId)> namer) {
    const uint32_t id = m_nextNamer++;
    m_namers.emplace_back(id, std::move(namer));
    return id;
}

void RigidBodyModule::removeBodyNamer(uint32_t id) {
    std::erase_if(m_namers, [id](const auto& n) { return n.first == id; });
}

std::string RigidBodyModule::bodyName(RigidWorld::BodyId body) const {
    for (auto it = m_namers.rbegin(); it != m_namers.rend(); ++it)
        if (std::string name = it->second(body); !name.empty()) return name;
    // Nobody knows it: what it is made of (task 220) and where it is, so it can be found in the view.
    const std::string made = MaterialLibrary::shared().madeOf(body);
    const glm::vec3 at = m_world ? m_world->position(body) : glm::vec3(0.0f);
    char where[96];
    std::snprintf(where, sizeof where, " at (%.2f, %.2f, %.2f)", double(at.x), double(at.y), double(at.z));
    return (made.empty() ? std::string("a body") : "a body of " + made) + where;
}

void RigidBodyModule::noteOverlaps() {
    std::vector<RigidWorld::DeepOverlap> found = m_world->takeDeepOverlaps();
    if (found.empty()) return;
    constexpr size_t kKept = 64, kWarned = 24; // a wreck can start hundreds deep in each other: the first ones by name
    for (const RigidWorld::DeepOverlap& o : found) {
        Overlap kept;
        kept.where = o;
        kept.a = bodyName(o.a);
        kept.b = bodyName(o.b);
        kept.seconds = m_world->simulatedTime();
        ++m_overlapsSeen;
        if (m_overlapsWarned < kWarned) {
            ++m_overlapsWarned;
            log::get(name())->warn("{} and {} start {:.0f} cm inside each other at ({:.2f}, {:.2f}, {:.2f}): physics pushes them apart "
                                   "(at most {:.1f} m/s, Game settings > Physics). Move one so they only touch.",
                                   kept.a, kept.b, double(o.depth) * 100.0, double(o.point.x), double(o.point.y), double(o.point.z),
                                   double(m_world->pushOutSpeed()));
        } else if (m_overlapsWarned == kWarned) {
            ++m_overlapsWarned;
            log::get(name())->warn("more things start inside each other: only the first {} pairs are named (the editor's view marks the newest)", kWarned);
        }
        m_overlaps.push_back(std::move(kept));
    }
    if (m_overlaps.size() > kKept) m_overlaps.erase(m_overlaps.begin(), m_overlaps.end() - std::ptrdiff_t(kKept));
}

void RigidBodyModule::renderUi() {
    const float s = gui::fontSize() / 13.0f;
    gui::setNextWindowSize(glm::vec2(260 * s, 0), gui::Cond::FirstUseEver);
    if (!gui::begin(ui::title(tb::BoxMultiple, "Rigid bodies (Jolt)").c_str())) { gui::end(); return; }
    gui::text("Bodies: %zu (%zu awake)", m_world->bodyCount(), m_world->activeBodyCount());
    gui::sameLine();
    ui::info("Rigid bodies are the things physics moves or collides with (crates, walls, rubble). Awake ones are moving and cost time each step; resting ones sleep and cost almost nothing.", "Fewer bodies, or bodies that come to rest sooner, make physics cheaper.");
    gui::text("Step: %.2f ms avg, %.2f ms peak", m_msAvg, m_msMax);
    gui::text("Main thread waited for workers: %.2f ms avg", m_waitAvg); // G823
    gui::sameLine();
    ui::info("How long one physics step takes in milliseconds (ms): the average and the slowest lately. At 60 fps a whole frame has 16.7 ms.", "Over about 4 ms leaves little room for drawing: fewer awake bodies or simpler collision shapes bring it down.");
    if (m_world->ragdollCount()) {
        gui::text("Ragdolls: %zu", m_world->ragdollCount());
        gui::sameLine();
        ui::info("Ragdolls: characters gone limp, each a chain of bodies and joints, so each costs as much as several crates.");
    }
    gui::checkbox("Paused", &paused);
    ui::tip("Stop the rigid body simulation; everything else keeps running.");
    gui::end();
}

RigidBodyModule::RagdollHandle RigidBodyModule::createRagdoll(const RagdollDesc& desc, const glm::vec3& initialVelocity) {
    const RigidWorld::RagdollId id = m_world->addRagdoll(desc, initialVelocity);
    if (!id) log::get(name())->warn("createRagdoll: refused ({} bodies, {} joints)", desc.bodies.size(), desc.joints.size());
    return id;
}

void RigidBodyModule::destroyRagdoll(RagdollHandle handle) { m_world->removeRagdoll(handle); }

bool RigidBodyModule::ragdollBodyTransforms(RagdollHandle handle, std::vector<glm::mat4>& out) const {
    return m_world->ragdollTransforms(handle, out);
}

void RigidBodyModule::pushRagdollBody(RagdollHandle handle, int body, const glm::vec3& deltaVelocity) {
    const std::vector<RigidWorld::BodyId> bodies = m_world->ragdollBodies(handle);
    if (body < 0 || body >= static_cast<int>(bodies.size())) return;
    m_world->addVelocity(bodies[static_cast<size_t>(body)], deltaVelocity);
}

bool RigidBodyModule::driveRagdoll(RagdollHandle handle, const RagdollDrive& drive) { return m_world->driveRagdoll(handle, drive); }

bool RigidBodyModule::ragdollFloorHeight(const glm::vec3& at, float& y) const {
    const RigidWorld::RayHit r = m_world->raycast(at + glm::vec3(0.0f, 1.5f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 4.0f,
                                                  [](RigidWorld::BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; });
    if (!r.hit) return false;
    y = r.point.y;
    return true;
}

IPhysicsWorld::Stats RigidBodyModule::physicsStats() const {
    Stats s;
    s.bodies = m_world->bodyCount();
    s.awake = m_world->activeBodyCount();
    s.stepMs = m_world->lastStepMs();
    return s;
}

IPhysicsWorld::Hit RigidBodyModule::physicsRaycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) const {
    Hit h;
    const RigidWorld::RayHit r = m_world->raycast(origin, direction, maxDistance);
    if (!r.hit) return h;
    h.hit = true;
    h.point = r.point;
    h.normal = r.normal;
    h.distance = r.distance;
    h.body = r.body;
    h.world = this;
    return h;
}

size_t RigidBodyModule::physicsBlast(const glm::vec3& center, float radius, float speed) {
    if (radius <= 0.0f) return 0;
    std::vector<RigidWorld::BodyBox> found;
    m_world->bodiesInBox(center - glm::vec3(radius), center + glm::vec3(radius), found);
    size_t pushed = 0;
    for (const RigidWorld::BodyBox& b : found) {
        if (b.motion != RigidWorld::Motion::Dynamic) continue;
        const glm::vec3 dv = blastVelocity(center, radius, speed, b.center);
        if (glm::dot(dv, dv) <= 0.0f) continue;
        const glm::vec3 v = m_world->velocity(b.id);
        m_world->addVelocity(b.id, blastedVelocity(v, dv) - v);
        ++pushed;
    }
    return pushed;
}

bool RigidBodyModule::physicsImpulse(uint64_t body, const glm::vec3& point, const glm::vec3& impulse, float /*radius*/) {
    const RigidWorld::BodyId id = static_cast<RigidWorld::BodyId>(body);
    if (!m_world->exists(id) || m_world->mass(id) <= 0.0f) return false;
    m_world->addImpulse(id, impulse, point);
    return true;
}

void RigidBodyModule::physicsBoundsInBox(const glm::vec3& min, const glm::vec3& max, std::vector<std::pair<glm::vec3, glm::vec3>>& out) const {
    std::vector<RigidWorld::BodyBox> found;
    m_world->bodiesInBox(min, max, found);
    for (const RigidWorld::BodyBox& b : found) {
        if (b.motion == RigidWorld::Motion::Static) continue;
        BridgeBox box;
        box.center = b.center;
        box.rotation = b.rotation;
        box.halfExtents = b.halfExtents;
        glm::vec3 lo, hi;
        boxBounds(box, lo, hi);
        out.emplace_back(lo, hi);
    }
}

} // namespace khy
