// Row 29c step 2: things that bend when hit and stand still otherwise (research/femfx-worlds.md H1 + H2). A steel beam,
// a car door and a brick wall stand by the street (editor-placed: scripts/editor_placed.json; move, turn or delete them
// in the editor). Any copy whose interactions entry is tagged "bends" is one of them: it costs nothing while it stands (a
// still hull in the physics, its model drawn as it is). A bullet, a sledge blow or a grenade wakes the one it hit as a
// soft body on a coarse cage of tetrahedra with its drawn mesh glued in it (khy::WakeBodies: FEMFX when the build has
// it, else the cage's springs): it dents, settles, and sleeps again with the dent baked into its mesh. Past the awake
// tetrahedra budget a hit wakes it on a coarser cage, or bakes a less important awake one early, or bends nothing. One
// also tagged "breaks" (the brick wall) breaks when a dent goes deeper than m_wakeBreakDepth: its copy is hidden and a
// brick wall of its box takes its place in the rigid breakables, blown out where it was hit.
// Round 1 limits: the still hull is not dented with the mesh; the thrown ball, the car and the crane's ball don't wake
// them (only bullets, the sledge and blasts); the wall that breaks out is a plain brick box (its own look comes back
// whole on the next scene load).
// Off: KHY_OPTION_DESTRUCT_WAKE_ZONES=off (or the panel): they stand as still props, as any placed model.

#include "DestructionDemoModule.h"

#include "khy/Application.h"
#include "khy/FracturePattern.h"
#include "khy/Interactions.h"
#include "khy/Log.h"
#include "khy/MaterialLibrary.h"
#include "khy/PropMaterials.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/net/ScriptSpawns.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

namespace khy_destruct {

namespace {
// The copies of things that bend: those whose interactions entry is tagged "bends".
template <class F> void forEachBends(khy::ModelModule& models, khy::ScriptModule& scripts, F&& f) {
    for (const khy::ModelModule::InstanceId id : models.instanceIds()) {
        const khy::interact::Entry* e = scripts.interactionsOf(id);
        if (e && e->hasTag("bends")) f(id, *e);
    }
}
} // namespace

void DestructionDemoModule::removeWakeThings() {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    for (const WakeThing& t : m_wakeThings) {
        if (m_rigid && t.collider != khy::RigidWorld::kNoBody && m_rigid->world().exists(t.collider)) m_rigid->world().remove(t.collider);
        if (models && models->instanceModel(t.copy)) {
            if (models->isDeformed(t.copy)) models->setDeformedVertices(t.copy, {}, {}); // its own mesh again: the dents were this scene's
            models->setVisible(t.copy, true);                                           // a broken one stands again
        }
    }
    m_wakeThings.clear();
    m_wake.reset();
}

// The placed things on the street's load (and looked for again while there are none: the scripts place them).
void DestructionDemoModule::placeWakeThings() {
    removeWakeThings();
    if (!m_wakeOn || m_scene != kStreet || !m_rigid) return;
    auto* models = m_app->getModule<khy::ModelModule>();
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!models || !scripts) return;
    khy::WakeBodyOptions o;
    o.zones.margin = m_wakeMargin;
    o.zones.tetBudget = size_t(std::max(0.0f, m_wakeBudget));
    o.zones.bake = m_wakeBake;
    o.cage.cell = m_wakeCell;
    m_wake = std::make_unique<khy::WakeBodies>(o);
    khy::RigidWorld& w = m_rigid->world();
    bool any = false;
    forEachBends(*models, *scripts, [&](khy::ModelModule::InstanceId id, const khy::interact::Entry& e) {
        any = true;
        const khy::ModelData* data = models->model(models->instanceModel(id));
        if (!data || data->meshes.empty()) return;
        const glm::mat4 at = models->transform(id);
        const std::string label = data->meshes.front().name.empty() ? "copy " + std::to_string(id) : data->meshes.front().name;
        const uint32_t zone = m_wake->add(uint32_t(id), *data, at, 1.0f, label);
        if (!zone) {
            khy::log::get(name())->info("wake: {} has no triangles to cage: it stays a still prop", label);
            return;
        }
        WakeThing t;
        t.copy = id;
        t.label = label;
        t.lo = glm::vec3(1e30f);
        t.hi = glm::vec3(-1e30f);
        for (const khy::ModelMesh& mesh : data->meshes)
            for (const khy::ModelVertex& v : mesh.vertices) {
                const glm::vec3 p = glm::vec3(at * glm::vec4(v.position, 1.0f));
                t.lo = glm::min(t.lo, p);
                t.hi = glm::max(t.hi, p);
            }
        t.zone = zone;
        t.breaks = e.hasTag("breaks");
        m_wake->setBreakDepth(zone, t.breaks ? m_wakeBreakDepth : 0.0f);
        // A still hull of its model where it stands: what bullets and the sledge hit (and what stops you).
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.shape = khy::RigidWorld::Shape::ConvexHull;
        glm::mat3 axes(at);
        const glm::vec3 scale(glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2]));
        for (int c = 0; c < 3; ++c) axes[c] = scale[c] > 1e-6f ? axes[c] / scale[c] : glm::vec3(c == 0, c == 1, c == 2);
        d.position = glm::vec3(at[3]);
        d.rotation = glm::normalize(glm::quat_cast(axes));
        for (const khy::ModelMesh& mesh : data->meshes)
            for (const khy::ModelVertex& v : mesh.vertices) d.points.push_back(v.position * scale);
        if (d.points.size() >= 4) t.collider = w.add(d);
        models->setVisible(id, true);
        const khy::WakeBodies::Body* b = m_wake->body(zone);
        khy::log::get(name())->info("wake: {} stands still at {:.1f} {:.1f} {:.1f}: {} tets awake ({} on its coarser cage){}; box {:.2f} {:.2f} {:.2f} .. {:.2f} {:.2f} {:.2f}",
                                    label, double(at[3].x), double(at[3].y), double(at[3].z), b ? b->cage.tets.tets.size() : 0,
                                    b ? b->coarseCage.tets.tets.size() : 0,
                                    t.breaks ? ", breaks past a dent of " + std::to_string(m_wakeBreakDepth) + " m" : std::string(), double(t.lo.x),
                                    double(t.lo.y), double(t.lo.z), double(t.hi.x), double(t.hi.y), double(t.hi.z));
        m_wakeThings.push_back(t);
    });
    if (!any && !m_wakeTold) {
        khy::log::get(name())->info("wake: nothing placed that bends (the editor: place a model whose interactions are tagged \"bends\", "
                                    "e.g. POLYGON_Construction/SM_Prop_I_Beam_01)");
        m_wakeTold = true;
    }
}

// A hit at `point` pushing along `push`, `depth` m deep. With `body` only when it is one of the things' hulls (a bullet,
// the sledge); without, any thing whose box holds the point (a blast). True: it bent (the caller skips its own marks).
bool DestructionDemoModule::wakeHit(const glm::vec3& point, const glm::vec3& push, float depth, khy::RigidWorld::BodyId body) {
    if (!m_wake || m_wakeThings.empty() || depth <= 0.0f || glm::length(push) < 1e-6f) return false;
    if (body != khy::RigidWorld::kNoBody &&
        std::none_of(m_wakeThings.begin(), m_wakeThings.end(), [body](const WakeThing& t) { return !t.broken && t.collider == body; }))
        return false;
    const khy::WakeBodies::Hit h = m_wake->hit(point, push, depth, m_app->camera().position);
    if (!h.zone) return false;
    for (WakeThing& t : m_wakeThings)
        if (t.zone == h.zone) {
            t.lastHit = point;
            t.lastPush = glm::normalize(push);
        }
    ++m_wakeHits;
    const khy::WakeBodies::Body* b = m_wake->body(h.zone);
    if (std::getenv("KHY_DESTRUCT_DEBUG") || (h.woke && b && b->wakes == 1 && b->bakes == 0) || h.refused)
        std::printf("[destruct] wake: %s hit at %.2f %.2f %.2f, %.3f m deep: %s%s (%zu tets awake of %zu)\n", b ? b->name.c_str() : "?", double(point.x), double(point.y),
                    double(point.z), double(depth), h.refused ? "refused (over the budget)" : h.woke ? "awake" : "not woken", h.coarse ? " on its coarser cage" : "",
                    m_wake->zones().awakeTets(), m_wake->zones().options().tetBudget);
    return h.woke;
}

// A blast at `at`: every thing within `reach` of it is hit where it is closest, away from the blast, less further off.
void DestructionDemoModule::wakeBlast(const glm::vec3& at, float reach, float depth) {
    if (!m_wake || reach <= 0.0f) return;
    for (const WakeThing& t : std::vector<WakeThing>(m_wakeThings)) {
        if (t.broken) continue;
        const glm::vec3 closest = m_wake->closestPoint(t.zone, at);
        const float dist = glm::length(closest - at);
        if (dist > reach) continue;
        const glm::vec3 push = dist > 1e-3f ? (closest - at) / dist : glm::vec3(0.0f, -1.0f, 0.0f);
        wakeHit(closest, push, depth * (1.0f - dist / reach));
    }
}

// Broke: its copy and hull go, a brick wall of its box takes its place (blown out where it was hit once it has armed).
void DestructionDemoModule::breakWakeThing(WakeThing& t) {
    if (t.broken || !m_wake) return;
    t.broken = true;
    ++m_wakeBroken;
    auto* models = m_app->getModule<khy::ModelModule>();
    if (m_rigid && t.collider != khy::RigidWorld::kNoBody && m_rigid->world().exists(t.collider)) m_rigid->world().remove(t.collider);
    t.collider = khy::RigidWorld::kNoBody;
    if (models && models->instanceModel(t.copy)) models->setVisible(t.copy, false);
    const khy::WakeBodies::Body* b = m_wake->body(t.zone);
    if (!b || !m_breakables) return;
    t.blastIn = 0.6f; // its pieces arm after 0.5 s (RigidBreakables::Options::armAfterSeconds)
    // Round 3 (BUILD r28: the broken wall and its pieces were a flat dark red, the library brick's colour, not the Office
    // wall's bricks): a breakable of the copy's own model where it stood, turned as it was, drawn with its own triangles
    // and the colours of its picture (the pack atlas) at their corners, as breakable.box{ model = } (ScriptModule's
    // modelLook); its pieces are bits of the wall. Made of what its asset is made of (khy/PropMaterials.h), else brick.
    // KHY_OPTION_DESTRUCT_WAKE_OWN_LOOK=off, or no look to be had: a brick wall of its box, as before.
    static const bool ownLook = [] {
        const char* v = std::getenv("KHY_OPTION_DESTRUCT_WAKE_OWN_LOOK");
        return !(v && std::string(v) == "off");
    }();
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    khy::ScriptBreakables* looks = scripts ? scripts->rigidBreakables() : nullptr;
    std::shared_ptr<const khy::BreakableLook> look;
    if (ownLook && looks && looks->modelLook && models && models->instanceModel(t.copy))
        look = looks->modelLook(static_cast<long long>(models->instanceModel(t.copy)));
    if (look) {
        const glm::mat4 at = models->transform(t.copy);
        glm::mat3 axes(at);
        const glm::vec3 scale(glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2]));
        for (int c = 0; c < 3; ++c) axes[c] = scale[c] > 1e-6f ? axes[c] / scale[c] : glm::vec3(c == 0, c == 1, c == 2);
        khy::script_net::RigidBoxSpawn d;
        d.size = glm::max(look->size * scale, glm::vec3(0.05f));
        d.position = glm::vec3(at * glm::vec4(look->centre, 1.0f));
        d.rotation = glm::normalize(glm::quat_cast(axes));
        d.pattern = int(khy::FracturePattern::Voronoi);
        d.chunk = std::min({ d.size.x, d.size.y, d.size.z }) > 0.5f ? 0.2f : 0.14f; // as the brick wall's below
        d.armSeconds = 0.5f;
        d.seed = uint32_t(std::abs(d.position.x * 7.0f + d.position.z * 13.0f)) + 1u;
        const bool knownStuff = !look->asset.empty() && !khy::PropMaterials::shared().of(look->asset).empty();
        if (const uint32_t id = m_breakables->make(d, "demo", /*standing=*/true, look, knownStuff ? std::string() : std::string("brick"))) {
            m_objects.push_back(id);
            const khy::MaterialInfo* made = m_breakables->materialOfObject(id);
            if (made) m_wear->objectStuff[id] = made->id;
            std::printf("[destruct] wake: %s broke (a dent of %.3f m past %.3f): itself in %s, %.2f x %.2f x %.2f m, in its place\n", b->name.c_str(),
                        double(b->deepest), double(m_wakeBreakDepth), made ? made->id.c_str() : "?", double(d.size.x), double(d.size.y), double(d.size.z));
            return;
        }
    }
    const glm::vec3 size = glm::max(b->hi - b->lo, glm::vec3(0.05f));
    const glm::vec3 base(0.5f * (b->lo.x + b->hi.x), b->lo.y, 0.5f * (b->lo.z + b->hi.z));
    addWall(base, size, "brick", std::min(size.x, size.z) > 0.5f ? 0.2f : 0.14f); // pieces as the field's brick wall's
    std::printf("[destruct] wake: %s broke (a dent of %.3f m past %.3f): a brick wall of %.2f x %.2f x %.2f m in its place\n", b->name.c_str(), double(b->deepest),
                double(m_wakeBreakDepth), double(size.x), double(size.y), double(size.z));
}

void DestructionDemoModule::updateWakeThings(float dt) {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
    if (!models || !scripts) return;
    m_wakeLookFor -= dt;
    if (m_scene != kStreet || !m_wakeOn) {
        if (m_wake) {
            removeWakeThings(); // shows them all again: hide them at once below
            m_wakeLookFor = 0.0f;
        }
        // Off the street they are hidden (as the excavator); with the switch off they stand there as still props.
        if (m_wakeLookFor <= 0.0f) {
            m_wakeLookFor = 1.0f;
            const bool show = m_scene == kStreet;
            forEachBends(*models, *scripts, [&](khy::ModelModule::InstanceId id, const khy::interact::Entry&) { models->setVisible(id, show); });
        }
        return;
    }
    if (m_wakeThings.empty()) {
        if (m_wakeLookFor > 0.0f) return;
        m_wakeLookFor = 1.0f;
        placeWakeThings();
        if (m_wakeThings.empty()) return;
    }
    // The awake ones step; those whose shape changed are drawn as they are now (in their own space: the copy's place holds).
    for (const uint32_t zone : m_wake->update(dt)) {
        const khy::WakeBodies::Body* b = m_wake->body(zone);
        if (!b) continue;
        const auto copy = khy::ModelModule::InstanceId(b->instance);
        if (!models->instanceModel(copy)) continue;
        if (m_wake->takeTopology(zone) || !models->isDeformed(copy)) models->setDeformedTopology(copy, b->dented.rest);
        models->setDeformedVertices(copy, b->dented.positions, b->dented.normals, true);
    }
    for (const uint32_t zone : m_wake->takeBroken())
        for (WakeThing& t : m_wakeThings)
            if (t.zone == zone) breakWakeThing(t);
    for (WakeThing& t : m_wakeThings) {
        if (t.blastIn < 0.0f) continue;
        t.blastIn -= dt;
        if (t.blastIn < 0.0f && m_breakables)
            m_breakables->rigid().blast(t.lastHit - t.lastPush * 0.3f, 400.0f, 0.9f, 4.0f); // from the side it was hit on, through it
    }
}

// KHY_DESTRUCT_WAKE_VIEW=<part of a name> (headless films): the camera fixed on the first wake thing whose mesh name holds
// it (any case), wherever it was placed or however it lies: from its thin side (a wall's face, across a beam), about
// 30 degrees down at its box's middle, so the rifle and the grenade (thrown from the camera, as with KHY_DESTRUCT_VIEW)
// hit it. KHY_DESTRUCT_VIEW wins over it; unset, nothing changes.
void DestructionDemoModule::aimAtWakeThing() {
    static const char* const want = std::getenv("KHY_DESTRUCT_WAKE_VIEW");
    if (!want || !*want || m_scene != kStreet) return;
    const auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    static const std::string part = lower(want);
    const auto it = std::find_if(m_wakeThings.begin(), m_wakeThings.end(),
                                 [&](const WakeThing& t) { return lower(t.label).find(part) != std::string::npos; });
    if (it == m_wakeThings.end()) return;
    const glm::vec3 mid = (it->lo + it->hi) * 0.5f;
    const glm::vec3 half = (it->hi - it->lo) * 0.5f;
    khy::Camera& cam = m_app->camera();
    // Its thinner side across the ground, on the side the camera is now (once: then it holds still).
    static glm::vec3 side(0.0f);
    static std::string sideOf;
    if (sideOf != it->label) {
        sideOf = it->label;
        const bool acrossX = half.x <= half.z;
        const float toward = acrossX ? cam.position.x - mid.x : cam.position.z - mid.z;
        side = acrossX ? glm::vec3(toward < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, toward < 0.0f ? -1.0f : 1.0f);
        khy::log::get(name())->info("wake: the camera on {} (KHY_DESTRUCT_WAKE_VIEW), looking at {:.2f} {:.2f} {:.2f}", it->label, double(mid.x),
                                    double(mid.y), double(mid.z));
    }
    const float back = 2.0f + std::max({ half.x, half.y, half.z });
    cam.position = mid + side * back + glm::vec3(0.0f, 0.6f * back, 0.0f);
    cam.target = mid;
}

} // namespace khy_destruct
