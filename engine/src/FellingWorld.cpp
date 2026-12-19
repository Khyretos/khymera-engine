// Trees that can be felled in a game (khy/FellingWorld.h, task 180 step 1).
#include "khy/FellingWorld.h"

#include "khy/Log.h"
#include "khy/modules/ModelModule.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

// Up to about `most` of a model's points (every k-th), for a convex hull.
std::vector<glm::vec3> hullPoints(const ModelData& m, size_t most) {
    size_t total = 0;
    for (const ModelMesh& mesh : m.meshes) total += mesh.vertices.size();
    const size_t step = std::max<size_t>(1, (total + most - 1) / std::max<size_t>(1, most));
    std::vector<glm::vec3> out;
    size_t i = 0;
    for (const ModelMesh& mesh : m.meshes)
        for (const ModelVertex& v : mesh.vertices)
            if (i++ % step == 0) out.push_back(v.position);
    return out;
}

} // namespace

FellingWorld::FellingWorld(RigidWorld& world, ModelModule& models) : m_world(world), m_models(models) {}

FellingWorld::~FellingWorld() { clear(); }

FellingWorld::TreeId FellingWorld::add(uint32_t instance, const std::string& owner) {
    if (const TreeId known = treeOf(instance)) return known;
    const ModelModule::ModelId model = m_models.instanceModel(instance);
    const ModelData* data = model ? m_models.model(model) : nullptr;
    if (!data || data->meshes.empty()) return 0;
    // Where it stands, its size taken out (each axis's own) and put into its points instead, so the cut is in metres.
    const glm::mat4 placed = m_models.transform(instance);
    glm::vec3 size(0.0f);
    glm::mat4 frame = placed;
    for (int k = 0; k < 3; ++k) {
        size[k] = glm::length(glm::vec3(placed[k]));
        if (size[k] <= 1e-6f) return 0;
        frame[k] = placed[k] / size[k];
    }
    ModelData scaled = *data;
    for (ModelMesh& mesh : scaled.meshes)
        for (ModelVertex& v : mesh.vertices) {
            v.position *= size;
            const glm::vec3 n = v.normal / size;
            const float len = glm::length(n);
            if (len > 1e-6f) v.normal = n / len;
        }
    scaled.boundsMin *= size;
    scaled.boundsMax *= size;
    const Trunk trunk = fitTrunk(scaled, pieces.felling);
    if (trunk.height <= 0.05f) return 0;
    m_trees.emplace_back(m_next++, trunk, pieces.felling);
    Tree& t = m_trees.back();
    t.owner = owner;
    t.instance = instance;
    t.model = model;
    t.frame = frame;
    t.scaled = std::move(scaled);
    log::get("felling")->info("felling: tree {} ({}): {:.1f} m tall, trunk {:.0f} cm across, {:.0f} kg, leaning {:.2f} m", t.id,
                              data->sourcePath.empty() ? std::string("a model") : data->sourcePath, trunk.height, 200.0f * trunk.radius, trunk.mass(),
                              glm::length(trunk.lean));
    return t.id;
}

ChopResult FellingWorld::chop(TreeId id, const glm::vec3& point, const glm::vec3& blade, float energy) {
    Tree* t = nullptr;
    for (Tree& each : m_trees)
        if (each.id == id) t = &each;
    if (!t || t->fallen) return {};
    const glm::mat4 toTree = glm::inverse(t->frame);
    const ChopResult r = t->felling.chop(glm::vec3(toTree * glm::vec4(point, 1.0f)), glm::mat3(toTree) * blade, energy);
    if (!r.cut) return r;
    drawCut(*t);
    if (r.falls) startFall(*t);
    return r;
}

void FellingWorld::drawCut(Tree& t) {
    t.cut = cutTree(t.scaled, t.felling, pieces);
    ++t.version;
    const std::string key = "felling:" + std::to_string(t.id) + ":" + std::to_string(t.version);
    // The stump is cut once: the notch's floor stays where the first chop put it.
    if (!t.stumpModel) {
        t.stumpModel = m_models.add(std::move(t.cut.stump), key + ":stump");
        if (t.stumpModel) t.stumpInstance = m_models.spawn(t.stumpModel, t.frame);
    }
    // The top again, deeper into the notch.
    const uint32_t oldModel = t.topModel, oldInstance = t.topInstance;
    t.topModel = m_models.add(std::move(t.cut.top), key + ":top");
    t.topInstance = t.topModel ? m_models.spawn(t.topModel, t.frame) : 0;
    if (oldInstance) m_models.remove(oldInstance);
    if (oldModel) m_unload.push_back(oldModel);
    m_models.setVisible(t.instance, false);
}

void FellingWorld::startFall(Tree& t) {
    t.fallen = true;
    const FallStart f = t.felling.fall();
    const glm::mat3 turn(t.frame);
    const glm::vec3 at(t.frame[3]);
    const glm::quat q = glm::quat_cast(turn);
    t.upright = glm::normalize(turn * glm::vec3(0.0f, 1.0f, 0.0f));
    // The stump: a solid hull where it stands.
    if (const ModelData* stump = m_models.model(t.stumpModel)) {
        RigidWorld::BodyDesc b;
        b.shape = RigidWorld::Shape::ConvexHull;
        b.motion = RigidWorld::Motion::Static;
        b.points = hullPoints(*stump, 128);
        b.position = at;
        b.rotation = q;
        if (b.points.size() >= 4) t.stumpBody = m_world.add(b);
    }
    // The top: its own hull, as heavy as the trunk above the cut and the crown, on a hinge at the wood left.
    const Trunk& trunk = t.felling.trunk();
    const float above = trunk.height > 0.0f ? std::clamp(1.0f - f.cutHeight / trunk.height, 0.0f, 1.0f) : 0.0f;
    if (const ModelData* top = m_models.model(t.topModel)) {
        RigidWorld::BodyDesc b;
        b.shape = RigidWorld::Shape::ConvexHull;
        b.motion = RigidWorld::Motion::Dynamic;
        b.points = hullPoints(*top, 256);
        b.position = at;
        b.rotation = q;
        b.mass = std::max(1.0f, trunk.trunkMass * above * above * above + trunk.crownMass);
        if (b.points.size() >= 4) t.topBody = m_world.add(b);
    }
    if (t.topBody != RigidWorld::kNoBody) {
        // A little turn its way to start: the far side's fibres tearing.
        m_world.setAngularVelocity(t.topBody, turn * f.axis * 0.3f);
        RigidWorld::JointDesc j;
        j.type = RigidWorld::JointType::Hinge;
        j.a = t.topBody;
        j.b = t.stumpBody;
        j.anchor = at + turn * f.pivot;
        j.axis = turn * f.axis;
        j.collide = false; // the top's underside lies on the stump's top while it turns on the hinge
        t.hinge = m_world.addJoint(j);
    }
    const glm::vec3 way = turn * f.direction;
    log::get("felling")->info("felling: tree {} falls after {} chops towards ({:.2f}, {:.2f}, {:.2f}), cut {:.2f} m up; stump {:.3f} m^3 ({}), "
                              "top {:.3f} m^3 ({})",
                              t.id, t.felling.chops(), way.x, way.y, way.z, f.cutHeight, t.cut.stumpVolume, t.cut.stumpClass, t.cut.topVolume, t.cut.topClass);
    m_falls.push_back(t.id); // its TreeFall goes out from update(), not from inside the chop that felled it
}

const FellingWorld::Tree* FellingWorld::tree(TreeId id) const {
    for (const Tree& t : m_trees)
        if (t.id == id) return &t;
    return nullptr;
}

FellingWorld::TreeId FellingWorld::treeOf(uint32_t instance) const {
    if (!instance) return 0;
    for (const Tree& t : m_trees)
        if (t.instance == instance || t.stumpInstance == instance || t.topInstance == instance) return t.id;
    return 0;
}

void FellingWorld::update(float dt) {
    (void)dt;
    for (Tree& t : m_trees) {
        if (!t.fallen || t.topBody == RigidWorld::kNoBody || !m_world.exists(t.topBody)) continue;
        if (t.topInstance) m_models.setTransform(t.topInstance, m_world.transform(t.topBody));
        const glm::vec3 up = m_world.rotation(t.topBody) * glm::vec3(0.0f, 1.0f, 0.0f);
        t.tipped = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(up), t.upright), -1.0f, 1.0f)));
        if (t.hinge && t.tipped > pieces.felling.hingeSnap) {
            m_world.removeJoint(t.hinge);
            t.hinge = 0;
            log::get("felling")->info("felling: tree {}'s hinge tore at {:.0f} degrees: the top falls free", t.id, t.tipped);
        }
    }
    std::vector<TreeId> falls;
    falls.swap(m_falls);
    for (TreeId id : falls)
        if (const Tree* t = tree(id); t && onFall) onFall(id, *t);
    // Cut pieces' models no copy draws any more.
    std::erase_if(m_unload, [this](uint32_t model) { return m_models.unload(model); });
}

void FellingWorld::drop(Tree& t) {
    if (t.hinge) m_world.removeJoint(t.hinge);
    if (t.topBody != RigidWorld::kNoBody && m_world.exists(t.topBody)) m_world.remove(t.topBody);
    if (t.stumpBody != RigidWorld::kNoBody && m_world.exists(t.stumpBody)) m_world.remove(t.stumpBody);
    t.hinge = 0;
    t.topBody = t.stumpBody = RigidWorld::kNoBody;
    if (t.topInstance) m_models.remove(t.topInstance);
    if (t.stumpInstance) m_models.remove(t.stumpInstance);
    t.topInstance = t.stumpInstance = 0;
    if (t.topModel) m_unload.push_back(t.topModel);
    if (t.stumpModel) m_unload.push_back(t.stumpModel);
    t.topModel = t.stumpModel = 0;
    if (t.instance && m_models.instanceModel(t.instance) == t.model) m_models.setVisible(t.instance, true);
}

void FellingWorld::release(const std::string& owner) {
    for (Tree& t : m_trees)
        if (t.owner == owner) drop(t);
    std::erase_if(m_trees, [&owner](const Tree& t) { return t.owner == owner; });
}

void FellingWorld::clear() {
    for (Tree& t : m_trees) drop(t);
    m_trees.clear();
    for (uint32_t model : m_unload) m_models.unload(model);
    m_unload.clear();
}

} // namespace khy
