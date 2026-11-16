#include "kke/SoftBodyLabScene.h"

#if KKE_ENABLE_FEMFX

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>

namespace kke::softlab {

namespace {

// Collision groups (FEMFX: < 32). Each person's flesh has its own group that
// does not collide with itself (the parts overlap at the joints, like muscles
// round a joint) but does with everyone else's, the shields, the swords, the
// debris (0) and Jolt's proxies (PhysicsModule::kExternalCollisionGroup = 4).
constexpr uint32_t kFleshGroup0 = 8, kFleshGroups = 8, kShieldGroup = 20, kSwordGroup = 21, kDebrisGroup = 0, kProxyGroup = 4;
constexpr float kArmLength = 0.55f;
constexpr float kNoFracture = 1.0e12f;

glm::vec3 toG(const AMD::FmVector3& v) { return { v.x, v.y, v.z }; }
AMD::FmVector3 toF(const glm::vec3& v) { return AMD::FmInitVector3(v.x, v.y, v.z); }

AMD::FmTetMaterialParams femfxMaterial(const Material& m) {
    AMD::FmTetMaterialParams p;
    p.restDensity = m.density;
    p.youngsModulus = m.stiffness;
    p.poissonsRatio = m.poissonsRatio;
    p.plasticYieldThreshold = m.plasticYieldThreshold;
    p.plasticCreep = m.plasticCreep;
    p.fractureStressThreshold = m.fractureStressThreshold;
    return p;
}

// The blade's point: the vertex furthest along the blade, in the middle.
uint32_t swordTipVertex(const TetMeshData& mesh) {
    uint32_t tip = 0;
    for (uint32_t v = 1; v < mesh.vertices.size(); ++v) {
        const glm::vec3& a = mesh.vertices[v];
        const glm::vec3& b = mesh.vertices[tip];
        if (a.y > b.y + 1e-5f || (std::fabs(a.y - b.y) <= 1e-5f && std::fabs(a.x) < std::fabs(b.x))) tip = v;
    }
    return tip;
}

bool sameMatrix(const glm::mat4& a, const glm::mat4& b) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::fabs(a[c][r] - b[c][r]) > 1e-7f) return false;
    return true;
}

glm::mat4 translated(const glm::mat4& frame, const glm::vec3& by) {
    glm::mat4 m = frame;
    m[3] += glm::vec4(by, 0.0f);
    return m;
}

} // namespace

// ---------------------------------------------------------------- BareHost

struct BareHost::Object {
    AMD::FmTetMeshBuffer* buffer = nullptr;
    AMD::FmTetMesh* mesh = nullptr;
    std::vector<AMD::FmTetVertIds> tetVertIds;
    std::vector<AMD::FmArray<uint32_t>> incident;
    std::vector<AMD::FmFractureGroupCounts> groupCounts;
    std::vector<uint32_t> groupIds;
    std::vector<uint16_t> flags;
    uint32_t sceneId = 0;
};

BareHost::~BareHost() {
    while (!m_objects.empty()) remove(m_objects.back().first);
}

Host::Handle BareHost::spawn(const TetMeshData& m, const Material& mat, const SpawnOptions& so) {
    if (!m_scene || m.vertices.empty() || m.tets.empty()) {
        m_lastError = "no scene or an empty mesh";
        return 0;
    }
    auto o = std::make_unique<Object>();
    const uint32_t nv = static_cast<uint32_t>(m.vertices.size()), nt = static_cast<uint32_t>(m.tets.size());
    std::vector<AMD::FmVector3> rest(nv);
    for (uint32_t i = 0; i < nv; ++i) rest[i] = toF(m.vertices[i]);
    o->tetVertIds.resize(nt);
    o->incident.resize(nv);
    for (uint32_t t = 0; t < nt; ++t)
        for (int j = 0; j < 4; ++j) {
            o->tetVertIds[t].ids[j] = m.tets[t][static_cast<size_t>(j)];
            o->incident[m.tets[t][static_cast<size_t>(j)]].Add(t);
        }
    if (so.fracture) {
        o->groupCounts.resize(nt);
        o->groupIds.resize(nt);
    }
    o->flags = so.tetFlags;
    if (!o->flags.empty() && o->flags.size() != nt) o->flags.clear();
    AMD::FmTetMeshBufferBounds bounds;
    AMD::FmComputeTetMeshBufferBounds(&bounds, so.fracture ? o->groupCounts.data() : nullptr, so.fracture ? o->groupIds.data() : nullptr,
                                      o->incident.data(), o->tetVertIds.data(), o->flags.empty() ? nullptr : o->flags.data(), nv, nt,
                                      so.fracture);
    AMD::FmTetMeshBufferSetupParams sp;
    sp.numVerts = bounds.numVerts;
    sp.numTets = bounds.numTets;
    sp.numVertIncidentTets = bounds.numVertIncidentTets;
    sp.maxVertAdjacentVerts = bounds.maxVertAdjacentVerts;
    sp.maxVerts = bounds.maxVerts;
    sp.maxExteriorFaces = bounds.maxExteriorFaces;
    sp.maxTetMeshes = bounds.maxTetMeshes;
    sp.collisionGroup = so.collisionGroup < 32 ? so.collisionGroup : 0;
    sp.enablePlasticity = so.plastic;
    sp.enableFracture = so.fracture;
    sp.isKinematic = false;
    o->buffer = AMD::FmCreateTetMeshBuffer(sp, so.fracture ? o->groupCounts.data() : nullptr, so.fracture ? o->groupIds.data() : nullptr,
                                           &o->mesh);
    if (!o->buffer || !o->mesh) {
        m_lastError = "FmCreateTetMeshBuffer failed";
        return 0;
    }
    AMD::FmInitVertState(o->mesh, rest.data(), AMD::FmMatrix3::identity(), AMD::FmInitVector3(0.0f), 1.0f, AMD::FmInitVector3(0.0f));
    AMD::FmTetMaterialParams params = femfxMaterial(mat);
    if (so.solverIterations > 0) params.maxUnconstrainedSolveIterations = so.solverIterations;
    AMD::FmInitTetState(o->mesh, o->tetVertIds.data(), params);
    AMD::FmComputeMeshConstantMatrices(o->mesh);
    // A fresh incident list: FmComputeTetMeshBufferBounds consumes the first
    // (PhysicsModule.cpp, spawnTetMeshInternal).
    std::vector<AMD::FmArray<uint32_t>> conn(nv);
    for (uint32_t t = 0; t < nt; ++t)
        for (int j = 0; j < 4; ++j) conn[m.tets[t][static_cast<size_t>(j)]].Add(t);
    if (!AMD::FmInitConnectivity(o->mesh, conn.data())) {
        AMD::FmDestroyTetMeshBuffer(o->buffer);
        m_lastError = "FmInitConnectivity failed";
        return 0;
    }
    AMD::FmSetMassesFromRestDensities(o->mesh, 0.0f);
    for (uint32_t v : so.pinned) {
        if (v >= nv) continue;
        AMD::FmSetVertFlags(o->mesh, v, AMD::FmGetVertFlags(*o->mesh, v) | FM_VERT_FLAG_KINEMATIC);
        AMD::FmSetVertVelocity(nullptr, o->mesh, v, AMD::FmInitVector3(0.0f));
    }
    if (const int code = AMD::FmFinishTetMeshInit(o->mesh); code != 0) {
        AMD::FmDestroyTetMeshBuffer(o->buffer);
        m_lastError = "FmFinishTetMeshInit failed with code " + std::to_string(code);
        return 0;
    }
    for (uint32_t t = 0; t < o->flags.size(); ++t)
        if (o->flags[t]) AMD::FmSetTetFlags(o->mesh, t, o->flags[t]);
    AMD::FmEnableSelfCollision(o->mesh, false);
    AMD::FmEnableSleeping(m_scene, o->mesh, true);
    o->sceneId = AMD::FmAddTetMeshBufferToScene(m_scene, o->buffer);
    const Handle h = m_next++;
    m_objects.emplace_back(h, o.release());
    return h;
}

void BareHost::remove(Handle h) {
    for (size_t i = 0; i < m_objects.size(); ++i) {
        if (m_objects[i].first != h) continue;
        Object* o = m_objects[i].second;
        AMD::FmRemoveTetMeshBufferFromScene(m_scene, o->sceneId);
        AMD::FmDestroyTetMeshBuffer(o->buffer);
        delete o;
        m_objects.erase(m_objects.begin() + static_cast<std::ptrdiff_t>(i));
        return;
    }
}

void BareHost::forEachPiece(Handle h, const std::function<void(AMD::FmTetMesh&)>& fn) {
    for (const auto& [handle, o] : m_objects) {
        if (handle != h) continue;
        const uint32_t n = AMD::FmGetNumTetMeshes(*o->buffer);
        for (uint32_t i = 0; i < n; ++i)
            if (AMD::FmTetMesh* piece = AMD::FmGetTetMesh(*o->buffer, i)) fn(*piece);
        return;
    }
}

const char* caseName(Case c) {
    switch (c) {
    case Case::ShieldBlock: return "shield";
    case Case::SwordOnArm: return "arm";
    case Case::Arrow: return "arrow";
    case Case::All: return "all";
    }
    return "all";
}

const char* caseLabel(Case c) {
    switch (c) {
    case Case::ShieldBlock: return "Sword on the shield";
    case Case::SwordOnArm: return "Sword on the arm";
    case Case::Arrow: return "Arrow through the thigh";
    case Case::All: return "Everything at once";
    }
    return "";
}

bool parseCase(const std::string& text, Case& out) {
    for (Case c : { Case::ShieldBlock, Case::SwordOnArm, Case::Arrow, Case::All })
        if (text == caseName(c)) {
            out = c;
            return true;
        }
    return false;
}

LabOptions::LabOptions() {
    // Soft tissue: FEM codes use 10-100 kPa for muscle at rest; 60 kPa wobbles
    // visibly on a hit and holds its shape under gravity on a 5 cm layer.
    flesh.density = 1060.0f;
    flesh.stiffness = 6.0e4f;
    flesh.poissonsRatio = 0.45f;
    flesh.fractureStressThreshold = kNoFracture;
    flesh.plasticYieldThreshold = kNoFracture;
    flesh.plasticCreep = 0.0f;
    flesh.roughness = 0.6f;
    // Wood (the physics demo's preset, kke::MaterialGridModule).
    wood.density = 600.0f;
    wood.stiffness = 1.0e7f;
    wood.poissonsRatio = 0.3f;
    wood.fractureStressThreshold = 1.0e7f; // Pa: real wood breaks at 1-5e7; a steel edge chips it, a fist does not
    wood.plasticYieldThreshold = kNoFracture;
    wood.plasticCreep = 0.0f;
    wood.roughness = 0.75f;
    // Steel: the demo's iron, a bit stiffer; unbreakable. Yield only matters
    // with swordStaysBent.
    steel.density = 7850.0f;
    steel.stiffness = 3.0e8f;
    steel.poissonsRatio = 0.3f;
    steel.fractureStressThreshold = kNoFracture;
    steel.plasticYieldThreshold = 2.0e5f;
    steel.plasticCreep = 0.3f;
    steel.metallic = 0.9f;
    steel.roughness = 0.3f;
}

Lab::Lab(Host& host, LabOptions options) : m_host(host), m_options(std::move(options)), m_segments(humanoidSegments()) {}

Lab::~Lab() { clear(); }

void Lab::clear() {
    for (Part& p : m_parts)
        if (p.handle) m_host.remove(p.handle);
    m_parts.clear();
    m_people.clear();
    m_caseTime = -1.0f;
}

void Lab::setupGroups() {
    AMD::FmScene* scene = m_host.scene();
    if (!scene) return;
    const uint32_t others[] = { kDebrisGroup, kProxyGroup, kShieldGroup, kSwordGroup };
    for (uint32_t i = 0; i < kFleshGroups; ++i) {
        const uint32_t g = kFleshGroup0 + i;
        for (uint32_t j = 0; j < kFleshGroups; ++j) AMD::FmSetGroupsCanCollide(scene, g, kFleshGroup0 + j, i != j);
        for (uint32_t o : others) AMD::FmSetGroupsCanCollide(scene, g, o, true);
    }
    for (uint32_t g : { kShieldGroup, kSwordGroup })
        for (uint32_t o : { kDebrisGroup, kProxyGroup, kShieldGroup, kSwordGroup }) AMD::FmSetGroupsCanCollide(scene, g, o, true);
}

Swing Lab::swingFor(const Person& person, Case c) const {
    Swing s;
    s.armLength = kArmLength;
    const float reach = kArmLength + m_options.sword.gripLength + m_options.sword.bladeLength;
    glm::vec3 contact, back, raised;
    float press = m_options.swordPress;
    if (c == Case::SwordOnArm) {
        // A diagonal cut down onto the outside of the right upper arm.
        const Segment& arm = m_segments[static_cast<size_t>(findSegment(m_segments, "upper_arm_r"))];
        contact = person.base + 0.5f * (arm.a + arm.b) + glm::vec3(-arm.radius, 0.0f, 0.3f * arm.radius);
        back = glm::normalize(glm::vec3(-1.0f, 0.25f, 0.6f));
        raised = glm::normalize(glm::vec3(-0.2f, 1.0f, 0.3f));
        press *= 0.6f;
    } else {
        // Down onto the upper face of the shield, from the front.
        const Segment& fore = m_segments[static_cast<size_t>(findSegment(m_segments, "forearm_l"))];
        contact = person.base + fore.b + glm::vec3(0.0f, 0.02f + 0.12f, 0.06f + 0.5f * m_options.shield.thickness);
        back = glm::normalize(glm::vec3(-0.35f, 0.25f, 1.0f));
        raised = glm::normalize(glm::vec3(-0.3f, 1.0f, 0.2f));
    }
    // The point travels on a sphere of radius `reach` round the shoulder. With
    // the shoulder reach - press from the surface, the point first touches it
    // `first` radians before the swing ends (pointing straight at the target)
    // and ends `press` into it: there the blade bends, it never goes through.
    // The target sits below the contact point by what the point drops from
    // first touch to the end.
    press = std::clamp(press, -1.0f, 0.5f * reach); // below 0: the swing stops short (a swing at the air)
    const float distance = reach - press;
    const float first = std::acos(std::clamp(distance / reach, -1.0f, 1.0f));
    const glm::vec3 toTarget = -back;
    const glm::vec3 up = glm::normalize(raised - toTarget * glm::dot(raised, toTarget));
    s.target = contact - up * (distance * std::tan(first));
    s.shoulder = s.target + back * distance;
    s.axis = glm::normalize(glm::cross(up, toTarget));
    s.startAngle = -1.9f;
    s.endAngle = 0.0f;
    s.swingSeconds = 0.3f;
    return s;
}

void Lab::build() {
    clear();
    m_spawnFailures = 0;
    setupGroups();
    const int n = std::max(1, m_options.bodies);
    m_people.resize(static_cast<size_t>(n));
    const int fore = findSegment(m_segments, "forearm_l");
    for (int i = 0; i < n; ++i) {
        Person& person = m_people[static_cast<size_t>(i)];
        person.base = m_options.origin + glm::vec3((static_cast<float>(i) - 0.5f * static_cast<float>(n - 1)) * m_options.spacing, 0.0f, 0.0f);
        const uint32_t group = kFleshGroup0 + static_cast<uint32_t>(i) % kFleshGroups;
        for (size_t s = 0; s < m_segments.size(); ++s) {
            Cage cage = buildMuscleCage(m_segments[s], m_options.cage);
            for (glm::vec3& v : cage.mesh.vertices) v += person.base;
            Host::SpawnOptions so;
            so.pinned = cage.pinned;
            so.collisionGroup = group;
            so.color = glm::vec3(0.86f, 0.58f, 0.5f);
            Part part;
            part.handle = m_host.spawn(cage.mesh, m_options.flesh, so);
            part.body = i;
            part.segment = static_cast<int>(s);
            part.kind = Part::Flesh;
            part.restFrame = translated(cage.restFrame, person.base);
            part.tets = static_cast<uint32_t>(cage.mesh.tets.size());
            if (!part.handle) {
                ++m_spawnFailures;
                continue;
            }
            person.parts.push_back(static_cast<int>(m_parts.size()));
            m_parts.push_back(std::move(part));
        }
        // The shield on the left forearm: board facing forward, strapped a few
        // cm in front of the fist.
        {
            HeldMesh shield = buildShield(m_options.shield);
            const glm::vec3 center = person.base + m_segments[static_cast<size_t>(fore)].b + glm::vec3(0.0f, 0.02f, 0.06f);
            for (glm::vec3& v : shield.mesh.vertices) v += center;
            Host::SpawnOptions so;
            so.fracture = true;
            so.pinned = shield.grip;
            so.collisionGroup = kShieldGroup;
            so.color = glm::vec3(0.55f, 0.36f, 0.18f);
            // Tets on the handle stay with it when the board breaks.
            std::vector<bool> isGrip(shield.mesh.vertices.size(), false);
            for (uint32_t g : shield.grip) isGrip[g] = true;
            so.tetFlags.assign(shield.mesh.tets.size(), 0);
            for (size_t t = 0; t < shield.mesh.tets.size(); ++t)
                for (uint32_t v : shield.mesh.tets[t])
                    if (isGrip[v]) so.tetFlags[t] = FM_TET_FLAG_KINEMATIC;
            Material unarmed = m_options.wood;
            unarmed.fractureStressThreshold = kNoFracture;
            Part part;
            part.handle = m_host.spawn(shield.mesh, unarmed, so);
            part.body = i;
            part.kind = Part::Shield;
            part.tets = static_cast<uint32_t>(shield.mesh.tets.size());
            part.settlePeak.assign(shield.mesh.tets.size(), 0.0f);
            if (!part.handle) ++m_spawnFailures;
            if (part.handle) {
                person.shield = static_cast<int>(m_parts.size());
                person.parts.push_back(person.shield);
                m_parts.push_back(std::move(part));
            }
        }
        person.swing = swingFor(person, Case::ShieldBlock);
    }
    // Swords last (so a respawn keeps the parts' order stable).
    for (Person& person : m_people) {
        HeldMesh sword = buildSword(m_options.sword);
        const glm::mat4 grip = person.swing.gripAt(0.0f);
        const uint32_t tip = swordTipVertex(sword.mesh);
        for (glm::vec3& v : sword.mesh.vertices) v = glm::vec3(grip * glm::vec4(v, 1.0f));
        Host::SpawnOptions so;
        so.plastic = m_options.swordStaysBent;
        so.solverIterations = m_options.swordIterations;
        so.pinned = sword.grip;
        so.collisionGroup = kSwordGroup;
        so.color = glm::vec3(0.72f, 0.74f, 0.78f);
        Material steel = m_options.steel;
        if (!m_options.swordStaysBent) steel.plasticYieldThreshold = kNoFracture;
        Part part;
        part.handle = m_host.spawn(sword.mesh, steel, so);
        part.body = static_cast<int>(&person - m_people.data());
        part.kind = Part::Sword;
        part.restFrame = grip;
        part.tets = static_cast<uint32_t>(sword.mesh.tets.size());
        part.restTip = sword.mesh.vertices[tip];
        if (!part.handle) ++m_spawnFailures;
        if (part.handle) {
            person.sword = static_cast<int>(m_parts.size());
            person.parts.push_back(person.sword);
            m_parts.push_back(std::move(part));
        }
    }
    m_time = 0.0f;
}

void Lab::start(Case c) {
    const bool swordCase = c != Case::Arrow;
    const Case swingCase = c == Case::SwordOnArm ? Case::SwordOnArm : Case::ShieldBlock;
    for (Person& person : m_people) {
        if (swordCase) {
            const Swing want = swingFor(person, swingCase);
            if (person.sword >= 0 && glm::length(want.shoulder - person.swing.shoulder) > 1e-4f) {
                // Another swing starts somewhere else: a new sword in that hand.
                Part& old = m_parts[static_cast<size_t>(person.sword)];
                m_host.remove(old.handle);
                HeldMesh sword = buildSword(m_options.sword);
                const uint32_t tip = swordTipVertex(sword.mesh);
                const glm::mat4 grip = want.gripAt(0.0f);
                for (glm::vec3& v : sword.mesh.vertices) v = glm::vec3(grip * glm::vec4(v, 1.0f));
                Host::SpawnOptions so;
                so.plastic = m_options.swordStaysBent;
                so.solverIterations = m_options.swordIterations;
                so.pinned = sword.grip;
                so.collisionGroup = kSwordGroup;
                so.color = glm::vec3(0.72f, 0.74f, 0.78f);
                Material steel = m_options.steel;
                if (!m_options.swordStaysBent) steel.plasticYieldThreshold = kNoFracture;
                old.handle = m_host.spawn(sword.mesh, steel, so);
                old.restTip = sword.mesh.vertices[tip];
                old.restFrame = grip;
                old.lastDrive = glm::mat4(1.0f);
                old.timer.reset();
            }
            person.swing = want;
            person.swinging = true;
            person.swingTime = 0.0f;
        }
        if (c == Case::Arrow || c == Case::All) {
            const Segment& thigh = m_segments[static_cast<size_t>(findSegment(m_segments, "thigh_l"))];
            const glm::vec3 target = person.base + 0.5f * (thigh.a + thigh.b);
            Arrow a;
            a.speed = m_options.arrowSpeed;
            a.tip = target + glm::vec3(0.0f, 0.0f, m_options.arrowFrom);
            glm::vec3 dir = glm::normalize(target - a.tip);
            // Aim a little high: the arrow drops g d^2 / (2 v^2) on its way.
            const float drop = 9.81f * m_options.arrowFrom * m_options.arrowFrom / (2.0f * a.speed * a.speed);
            dir = glm::normalize(dir * m_options.arrowFrom + glm::vec3(0.0f, drop, 0.0f));
            a.dir = dir;
            person.arrow = a;
            person.arrowFlying = true;
            person.arrowUsed = true;
        }
    }
    m_case = c;
    m_caseTime = 0.0f;
    m_bendMax = 0.0f;
}

glm::mat4 Lab::drive(const Part& p, float t) const {
    const Person& person = m_people[static_cast<size_t>(p.body)];
    if (p.kind == Part::Sword) {
        if (!person.swinging) return glm::mat4(1.0f);
        const float ct = std::min(person.swingTime + (t - m_time), person.swing.duration());
        return person.swing.gripAt(ct) * glm::inverse(p.restFrame);
    }
    if (!m_options.allAwake) return glm::mat4(1.0f);
    // Idle sway: every bone turns a few degrees about its joint, so no part
    // ever stands still (the cost with nothing asleep). The shield rides the
    // left forearm.
    int seg = p.segment;
    if (p.kind == Part::Shield) seg = findSegment(m_segments, "forearm_l");
    if (seg < 0) return glm::mat4(1.0f);
    const glm::vec3 joint = person.base + m_segments[static_cast<size_t>(seg)].a;
    const float angle = 0.06f * std::sin(5.0f * t + 0.7f * static_cast<float>(seg) + 1.3f * static_cast<float>(p.body));
    glm::mat4 m = glm::translate(glm::mat4(1.0f), joint);
    m = glm::rotate(m, angle, glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::translate(m, -joint);
}

void Lab::drivePart(Part& p, float dt) {
    AMD::FmScene* scene = m_host.scene();
    const glm::mat4 next = drive(p, m_time + dt);
    const bool moved = !sameMatrix(next, p.lastDrive);
    const float inv = 1.0f / dt;
    // How the driver moves over this step, as a rigid motion of space.
    const glm::mat4 stepNow = next * glm::inverse(p.lastDrive);
    const float follow = p.kind == Part::Flesh ? m_options.followFlesh : m_options.followHeld;
    const bool predict = follow > 0.0f && (moved || p.driven);
    m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
        // A still driver over a sleeping piece: leave it asleep.
        if (!moved && !p.driven && AMD::FmIsTetMeshSleeping(piece)) return;
        const uint32_t nv = AMD::FmGetNumVerts(piece);
        for (uint32_t v = 0; v < nv; ++v) {
            const glm::vec3 pos = toG(AMD::FmGetVertPosition(piece, v));
            if (AMD::FmGetVertFlags(piece, v) & FM_VERT_FLAG_KINEMATIC) {
                // Kinematic vertices move with their velocity: aim it at
                // where the driver will be after this step.
                const glm::vec3 target = glm::vec3(next * glm::vec4(toG(AMD::FmGetVertRestPosition(piece, v)), 1.0f));
                AMD::FmSetVertVelocity(scene, &piece, v, toF((target - pos) * inv));
                continue;
            }
            if (!predict) continue;
            // The rest of the part gets the change of the driver's motion
            // (how a hand speeds up, turns, stops) straight away. FEMFX's CG
            // solve carries a push only about one cell per iteration, so a
            // metre of stiff blade held at the grip would otherwise trail the
            // hand like a rope. What is left to FEM is the bend: contacts,
            // and the whip where follow < 1.
            const glm::vec4 x(pos, 1.0f);
            const glm::vec3 now = (glm::vec3(stepNow * x) - pos) * inv;
            const glm::vec3 before = (glm::vec3(p.lastStep * x) - pos) * inv;
            const glm::vec3 vel = toG(AMD::FmGetVertVelocity(piece, v)) + follow * (now - before);
            AMD::FmSetVertVelocity(scene, &piece, v, toF(vel));
        }
    });
    p.driven = moved;
    p.lastDrive = next;
    p.lastStep = moved ? stepNow : glm::mat4(1.0f);
}

void Lab::sleepCheck(Part& p, float dt) {
    if (m_options.allAwake) return;
    const Person& person = m_people[static_cast<size_t>(p.body)];
    if (p.kind == Part::Sword && person.swinging) return;
    bool anyAwake = false;
    float maxSpeed = 0.0f;
    m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
        if (AMD::FmIsTetMeshSleeping(piece)) return;
        anyAwake = true;
        const uint32_t nv = AMD::FmGetNumVerts(piece);
        for (uint32_t v = 0; v < nv; ++v) maxSpeed = std::max(maxSpeed, glm::length(toG(AMD::FmGetVertVelocity(piece, v))));
    });
    if (!anyAwake) return;
    if (p.timer.slept()) p.timer.reset(); // woken by a hit: count again
    if (!p.timer.feed(maxSpeed, dt, m_options.sleep)) return;
    std::vector<uint32_t> ids;
    m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
        if (!AMD::FmIsTetMeshSleeping(piece)) ids.push_back(AMD::FmGetObjectId(piece));
    });
    if (!ids.empty()) AMD::FmCreateSleepingIsland(m_host.scene(), ids.data(), static_cast<uint32_t>(ids.size()), nullptr, 0);
}

void Lab::armShield(Part& p, float dt) {
    (void)dt;
    if (p.armed) return;
    AMD::FmTetMesh* first = nullptr;
    m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
        if (!first) first = &piece;
    });
    if (!first) return;
    const uint32_t nt = std::min<uint32_t>(AMD::FmGetNumTets(*first), static_cast<uint32_t>(p.settlePeak.size()));
    for (uint32_t t = 0; t < nt; ++t) p.settlePeak[t] = std::max(p.settlePeak[t], AMD::FmGetTetMaxStress(*first, t));
    if (m_time < m_options.armShieldAfter) return;
    // Settle, then arm (BUG-043): only stress a hit adds breaks the board,
    // not what it carries hanging on the strap.
    AMD::FmTetMaterialParams params = femfxMaterial(m_options.wood);
    const float base = params.fractureStressThreshold;
    for (uint32_t t = 0; t < nt; ++t) {
        params.fractureStressThreshold = base + 1.25f * p.settlePeak[t];
        AMD::FmUpdateTetMaterialParams(m_host.scene(), first, t, params);
    }
    p.armed = true;
}

void Lab::refreshBoxes() {
    for (Part& p : m_parts) {
        if (p.kind == Part::Sword) continue;
        glm::vec3 lo(1e30f), hi(-1e30f);
        m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
            const uint32_t nv = AMD::FmGetNumVerts(piece);
            for (uint32_t v = 0; v < nv; ++v) {
                const glm::vec3 q = toG(AMD::FmGetVertPosition(piece, v));
                lo = glm::min(lo, q);
                hi = glm::max(hi, q);
            }
        });
        p.lo = lo - glm::vec3(0.01f);
        p.hi = hi + glm::vec3(0.01f);
    }
}

TissueHit Lab::tissueAt(const glm::vec3& point, int* tetOut, AMD::FmTetMesh** pieceOut, glm::vec4* weightsOut) {
    for (size_t i = 0; i < m_parts.size(); ++i) {
        Part& p = m_parts[i];
        if (p.kind == Part::Sword) continue;
        if (glm::any(glm::lessThan(point, p.lo)) || glm::any(glm::greaterThan(point, p.hi))) continue;
        bool found = false;
        m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
            if (found) return;
            const uint32_t nt = AMD::FmGetNumTets(piece);
            for (uint32_t t = 0; t < nt; ++t) {
                const AMD::FmTetVertIds ids = AMD::FmGetTetVertIds(piece, t);
                glm::vec4 w;
                if (!pointInTet(point, toG(AMD::FmGetVertPosition(piece, ids.ids[0])), toG(AMD::FmGetVertPosition(piece, ids.ids[1])),
                                toG(AMD::FmGetVertPosition(piece, ids.ids[2])), toG(AMD::FmGetVertPosition(piece, ids.ids[3])), &w))
                    continue;
                if (tetOut) *tetOut = static_cast<int>(t);
                if (pieceOut) *pieceOut = &piece;
                if (weightsOut) *weightsOut = w;
                found = true;
                return;
            }
        });
        if (found) return { static_cast<int>(i), p.kind == Part::Shield ? m_options.woodArrow : m_options.fleshArrow };
    }
    return {};
}

void Lab::pushTissue(const glm::vec3& point, const glm::vec3& impulse, int part) {
    (void)part;
    int tet = -1;
    AMD::FmTetMesh* piece = nullptr;
    glm::vec4 w(0.0f);
    if (tissueAt(point, &tet, &piece, &w).object < 0 || !piece) return;
    const AMD::FmTetVertIds ids = AMD::FmGetTetVertIds(*piece, static_cast<uint32_t>(tet));
    for (int k = 0; k < 4; ++k) {
        const uint32_t v = ids.ids[k];
        if (AMD::FmGetVertFlags(*piece, v) & FM_VERT_FLAG_KINEMATIC) continue;
        const float mass = std::max(1e-3f, AMD::FmGetVertMass(*piece, v));
        glm::vec3 dv = impulse * (w[k] * m_options.channelPush / mass);
        const float len = glm::length(dv);
        if (len > 4.0f) dv *= 4.0f / len; // a channel dents, it doesn't explode
        AMD::FmSetVertVelocity(m_host.scene(), piece, v, toF(toG(AMD::FmGetVertVelocity(*piece, v)) + dv)); // wakes it
    }
}

void Lab::flyArrows(float dt) {
    bool any = false;
    for (const Person& person : m_people) any = any || person.arrowFlying;
    if (!any) return;
    refreshBoxes();
    for (Person& person : m_people) {
        if (!person.arrowFlying) continue;
        ArrowStepOptions o;
        o.wallZ = person.base.z + m_options.wallZ;
        stepArrow(
            person.arrow, dt, [this](const glm::vec3& p) { return tissueAt(p, nullptr, nullptr, nullptr); },
            [this](const glm::vec3& p, const glm::vec3& j, int part) { pushTissue(p, j, part); }, o);
        if (person.arrow.stuck) person.arrowFlying = false;
    }
}

void Lab::step(float dt) {
    if (dt <= 0.0f) return;
    if (m_caseTime >= 0.0f) {
        flyArrows(dt);
        m_caseTime += dt;
    }
    for (Person& person : m_people) {
        if (!person.swinging) continue;
        person.swingTime += dt;
        if (person.swingTime >= person.swing.duration() + dt) person.swinging = false;
    }
    for (Part& p : m_parts) {
        // The blade's bend, before this step moves anything: its point now
        // against where a straight blade in the hand would have it.
        if (p.kind == Part::Sword) {
            const float bend = glm::length(swordTipNow(p) - glm::vec3(p.lastDrive * glm::vec4(p.restTip, 1.0f)));
            if (p.body == 0 && m_caseTime >= 0.0f) m_bendMax = std::max(m_bendMax, bend);
            // The arm gives: a blade that meets a shield (or a bone) bends,
            // and past handGives the hand stops where it is instead of
            // driving the blade on as if the arm were infinitely strong.
            Person& person = m_people[static_cast<size_t>(p.body)];
            if (person.swinging && person.swingTime < person.swing.swingSeconds && bend > m_options.handGives) {
                person.swing.endAngle = person.swing.angleAt(person.swingTime);
                person.swingTime = person.swing.swingSeconds;
            }
        }
        if (p.kind == Part::Shield) armShield(p, dt);
        drivePart(p, dt);
        sleepCheck(p, dt);
    }
    m_time += dt;
    if (m_caseTime >= 0.0f) {
        bool done = true;
        for (const Person& person : m_people) done = done && !person.swinging && !person.arrowFlying;
        if (done && m_caseTime > 2.0f) m_caseTime = -1.0f;
    }
}

glm::vec3 Lab::swordTipNow(const Part& p) const {
    // By its rest position: FEMFX may number the vertices its own way.
    glm::vec3 tip(0.0f);
    float best = 1e30f;
    m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t nv = AMD::FmGetNumVerts(piece);
        for (uint32_t v = 0; v < nv; ++v) {
            const float d = glm::length(toG(AMD::FmGetVertRestPosition(piece, v)) - p.restTip);
            if (d < best) {
                best = d;
                tip = toG(AMD::FmGetVertPosition(piece, v));
            }
        }
    });
    return tip;
}

Lab::Stats Lab::stats() const {
    Stats s;
    s.bodies = static_cast<uint32_t>(m_people.size());
    s.spawnFailures = m_spawnFailures;
    for (const Part& p : m_parts) {
        uint32_t pieces = 0;
        bool awakePart = false;
        m_host.forEachPiece(p.handle, [&](AMD::FmTetMesh& piece) {
            const uint32_t nt = AMD::FmGetNumTets(piece);
            const bool awake = !AMD::FmIsTetMeshSleeping(piece);
            ++pieces;
            s.tets += nt;
            ++s.pieces;
            if (awake) {
                s.awakeTets += nt;
                ++s.awakePieces;
                awakePart = true;
            }
            if (p.kind == Part::Flesh) {
                s.fleshTets += nt;
                if (awake) s.awakeFleshTets += nt;
            }
        });
        if (p.kind == Part::Flesh) {
            ++s.parts;
            if (awakePart) ++s.partsAwake;
        }
        if (p.kind == Part::Shield && pieces > 1) s.shieldChips += pieces - 1;
        if (p.kind == Part::Sword && p.body == 0)
        {
            s.swordTip = swordTipNow(p);
            s.swordBend = glm::length(s.swordTip - glm::vec3(p.lastDrive * glm::vec4(p.restTip, 1.0f)));
        }
    }
    s.swordBendMax = m_bendMax;
    if (!m_people.empty() && m_people[0].arrowUsed) {
        const Arrow& a = m_people[0].arrow;
        s.arrowEntry = a.entrySpeed;
        s.arrowExit = a.exitSpeed;
        s.arrowSpeed = a.speed;
        s.arrowStuck = a.stuck;
        if (a.stuck) {
            if (a.stuckIn < 0) s.arrowStuckIn = a.tip.y <= 1e-3f ? "floor" : "wall";
            else {
                const Part& p = m_parts[static_cast<size_t>(a.stuckIn)];
                s.arrowStuckIn = p.kind == Part::Shield ? "shield" : m_segments[static_cast<size_t>(p.segment)].name;
            }
        }
    }
    return s;
}

std::vector<Lab::ArrowView> Lab::arrows() const {
    std::vector<ArrowView> out;
    for (const Person& person : m_people)
        if (person.arrowUsed) out.push_back({ person.arrow.tip, person.arrow.dir, person.arrow.length });
    return out;
}

std::vector<glm::mat4> Lab::hands() const {
    std::vector<glm::mat4> out;
    for (const Person& person : m_people) {
        const float t = person.swinging ? std::min(person.swingTime, person.swing.duration()) : 0.0f;
        out.push_back(person.swing.gripAt(t));
    }
    return out;
}

} // namespace kke::softlab

#endif // KKE_ENABLE_FEMFX
