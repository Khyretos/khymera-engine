// Credit: see khy/FellingWorld.h.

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
    if (!t) return {};
    if (t->fallen) {
        // Step 2: bucking. A chop on one of its logs (in that log's own model space: the tree's, moved with its body).
        if (!t->landed) return {};
        for (size_t i = 0; i < t->pieces.size(); ++i) {
            Tree::Piece& p = t->pieces[i];
            if (!p.log || p.body == RigidWorld::kNoBody || !m_world.exists(p.body)) continue;
            const glm::mat4 toPiece = glm::inverse(m_world.transform(p.body));
            const glm::vec3 local = glm::vec3(toPiece * glm::vec4(point, 1.0f));
            const ChopResult r = chopLog(p.kerf, t->felling.trunk(), p.from, p.to, local, glm::mat3(toPiece) * blade, energy, pieces.felling);
            if (!r.cut) continue;
            if (r.bucked) buck(*t, i, p.kerf.at);
            return r;
        }
        return {};
    }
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
    // Step 2: its crown taken apart now, so its landing can be watched branch by branch.
    if (const ModelData* top = m_models.model(t.topModel)) {
        t.split = splitBranches(*top, trunk, pieces);
        t.branchWas.assign(t.split.centres.size(), glm::vec3(0.0f));
        t.branchSpeed.assign(t.split.centres.size(), -1.0f);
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
        else
            for (const Tree::Piece& p : t.pieces)
                if (p.instance == instance) return t.id;
    return 0;
}

void FellingWorld::update(float dt) {
    for (Tree& t : m_trees) {
        // Step 2: its pieces drawn where their bodies are; debris fades and goes.
        for (Tree::Piece& p : t.pieces) {
            p.age += dt;
            if (p.instance && p.body != RigidWorld::kNoBody && m_world.exists(p.body)) m_models.setTransform(p.instance, m_world.transform(p.body));
            const float fade = pieces.felling.debrisFade;
            if (p.fades && p.age > fade) {
                const float alpha = std::clamp((fade + 1.5f - p.age) / 1.5f, 0.0f, 1.0f);
                if (p.instance) m_models.setMaterialAlpha(p.instance, -1, alpha);
                if (alpha <= 0.0f) removePiece(p);
            }
        }
        std::erase_if(t.pieces, [](const Tree::Piece& p) { return p.instance == 0 && p.body == RigidWorld::kNoBody; });
        if (!t.fallen || t.landed || t.topBody == RigidWorld::kNoBody || !m_world.exists(t.topBody)) continue;
        if (t.topInstance) m_models.setTransform(t.topInstance, m_world.transform(t.topBody));
        const glm::vec3 up = m_world.rotation(t.topBody) * glm::vec3(0.0f, 1.0f, 0.0f);
        t.tipped = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(up), t.upright), -1.0f, 1.0f)));
        if (t.hinge && t.tipped > pieces.felling.hingeSnap) {
            m_world.removeJoint(t.hinge);
            t.hinge = 0;
            log::get("felling")->info("felling: tree {}'s hinge tore at {:.0f} degrees: the top falls free", t.id, t.tipped);
        }
        // Landing: each branch's middle watched; a branch whose speed drops by branchSnap in a step hit the ground hard.
        if (dt <= 0.0f) continue;
        const glm::mat4 at = m_world.transform(t.topBody);
        std::vector<uint8_t> snapped(t.split.centres.size(), 0);
        bool hard = false, still = !t.split.centres.empty();
        for (size_t b = 0; b < t.split.centres.size(); ++b) {
            const glm::vec3 now = glm::vec3(at * glm::vec4(t.split.centres[b], 1.0f));
            const float speed = t.branchSpeed[b] < 0.0f && glm::length(t.branchWas[b]) == 0.0f ? -1.0f : glm::length(now - t.branchWas[b]) / dt;
            if (speed >= 0.0f && t.branchSpeed[b] >= 0.0f) {
                const float drop = t.branchSpeed[b] - speed;
                if (drop >= pieces.felling.branchSnap) hard = true;
                if (drop >= 0.5f * pieces.felling.branchSnap) snapped[b] = 1;
            }
            if (speed < 0.0f || speed > 0.3f) still = false;
            t.branchWas[b] = now;
            t.branchSpeed[b] = speed;
        }
        // Down hard (past 45 degrees): the branches that stopped hardest snap off. Down and still (laid down gently, or a
        // tree with no crown): in one piece, so its log can be bucked.
        if (t.tipped > 45.0f && hard) land(t, snapped);
        else if (t.tipped > 75.0f && (still || t.split.centres.empty()) && glm::length(m_world.velocity(t.topBody)) < 0.3f)
            land(t, std::vector<uint8_t>(t.split.centres.size(), 0));
    }
    std::vector<TreeId> lands;
    lands.swap(m_lands);
    for (TreeId id : lands)
        if (const Tree* t = tree(id); t && onLand) onLand(id, *t);
    std::vector<TreeId> falls;
    falls.swap(m_falls);
    for (TreeId id : falls)
        if (const Tree* t = tree(id); t && onFall) onFall(id, *t);
    // Cut pieces' models no copy draws any more.
    std::erase_if(m_unload, [this](uint32_t model) { return m_models.unload(model); });
}

void FellingWorld::drop(Tree& t) {
    for (Tree::Piece& p : t.pieces) removePiece(p);
    t.pieces.clear();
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

void FellingWorld::addPiece(Tree& t, ModelData&& model, const glm::mat4& at, float mass, const glm::vec3& velocity, const glm::vec3& spin,
                            Tree::Piece piece) {
    const std::string key = "felling:" + std::to_string(t.id) + ":piece:" + std::to_string(++t.pieceVersion);
    std::vector<glm::vec3> points = hullPoints(model, 128);
    if (points.size() < 4) return;
    piece.model = m_models.add(std::move(model), key);
    if (!piece.model) return;
    piece.instance = m_models.spawn(piece.model, at);
    RigidWorld::BodyDesc b;
    b.shape = RigidWorld::Shape::ConvexHull;
    b.motion = RigidWorld::Motion::Dynamic;
    b.points = std::move(points);
    b.position = glm::vec3(at[3]);
    b.rotation = glm::quat_cast(glm::mat3(at));
    b.mass = std::max(1.0f, mass);
    b.debris = !piece.log; // a branch: characters walk through it, as through the crown
    piece.body = m_world.add(b);
    if (piece.body != RigidWorld::kNoBody) {
        m_world.setVelocity(piece.body, velocity);
        m_world.setAngularVelocity(piece.body, spin);
    }
    piece.fades = !pieces.classes.empty() && piece.pieceClass == pieces.classes.back().name;
    t.pieces.push_back(std::move(piece));
}

void FellingWorld::removePiece(Tree::Piece& p) {
    if (p.body != RigidWorld::kNoBody && m_world.exists(p.body)) m_world.remove(p.body);
    p.body = RigidWorld::kNoBody;
    if (p.instance) m_models.remove(p.instance);
    p.instance = 0;
    if (p.model) m_unload.push_back(p.model);
    p.model = 0;
}

void FellingWorld::land(Tree& t, const std::vector<uint8_t>& snapped) {
    const ModelData* top = m_models.model(t.topModel);
    if (!top || t.topBody == RigidWorld::kNoBody || !m_world.exists(t.topBody)) return;
    const glm::mat4 at = m_world.transform(t.topBody);
    const glm::vec3 v = m_world.velocity(t.topBody), w = m_world.angularVelocity(t.topBody);
    const float mass = m_world.mass(t.topBody);
    // The log: the trunk and the branches that held.
    ModelData log = t.split.log;
    size_t off = 0;
    for (size_t b = 0; b < t.split.branches.size(); ++b) {
        if (b < snapped.size() && snapped[b]) ++off;
        else log = joinPieces(log, t.split.branches[b]);
    }
    if (log.meshes.empty()) log = *top; // nothing found to be the trunk: the top whole
    const Trunk& trunk = t.felling.trunk();
    const float from = t.felling.cutHeight(), to = trunk.height;
    // The hinge, the top's body and copy go; the pieces take their place, moving as it did.
    if (t.hinge) m_world.removeJoint(t.hinge);
    t.hinge = 0;
    m_world.remove(t.topBody);
    t.topBody = RigidWorld::kNoBody;
    if (t.topInstance) m_models.remove(t.topInstance);
    t.topInstance = 0;
    if (t.topModel) m_unload.push_back(t.topModel);
    t.topModel = 0;
    const float branchMass = t.split.branches.empty() ? 0.0f : trunk.crownMass / float(t.split.branches.size());
    Tree::Piece logPiece;
    logPiece.log = true;
    logPiece.from = from;
    logPiece.to = to;
    logPiece.volume = t.cut.topVolume;
    logPiece.pieceClass = t.cut.topClass;
    addPiece(t, std::move(log), at, std::max(1.0f, mass - branchMass * float(off)), v, w, logPiece);
    for (size_t b = 0; b < t.split.branches.size(); ++b) {
        if (b >= snapped.size() || !snapped[b]) continue;
        Tree::Piece branch;
        branch.volume = t.split.volumes[b];
        branch.pieceClass = t.split.classes[b];
        // It snaps and tumbles: a share of what it was doing, a little up and away from the trunk.
        const glm::vec3 c = glm::vec3(at * glm::vec4(t.split.centres[b], 1.0f));
        const glm::vec3 fromLog = c - glm::vec3(at * glm::vec4(trunk.base + glm::vec3(0.0f, t.split.centres[b].y - trunk.base.y, 0.0f), 1.0f));
        const glm::vec3 away = glm::length(fromLog) > 1e-3f ? glm::normalize(fromLog) : glm::vec3(0.0f);
        addPiece(t, ModelData(t.split.branches[b]), at, std::max(2.0f, branchMass), v * 0.35f + away * 1.2f + glm::vec3(0.0f, 1.0f, 0.0f), w * 0.5f, branch);
    }
    t.landed = true;
    log::get("felling")->info("felling: tree {} landed at {:.0f} degrees: {} of {} branch(es) snapped off; log {:.2f} m^3 ({})", t.id, t.tipped, off,
                              t.split.branches.size(), t.cut.topVolume, t.cut.topClass);
    m_lands.push_back(t.id);
}

void FellingWorld::buck(Tree& t, size_t index, float at) {
    if (index >= t.pieces.size()) return;
    Tree::Piece p = t.pieces[index];
    const ModelData* model = m_models.model(p.model);
    if (!model || p.body == RigidWorld::kNoBody || !m_world.exists(p.body)) return;
    BuckCut c = buckLog(*model, t.felling.trunk(), p.from, p.to, at, pieces);
    if (!c.ok) return;
    const glm::mat4 where = m_world.transform(p.body);
    const glm::vec3 v = m_world.velocity(p.body), w = m_world.angularVelocity(p.body);
    const float mass = m_world.mass(p.body);
    const float whole = std::max(c.lowerVolume + c.upperVolume, 1e-6f);
    removePiece(t.pieces[index]);
    t.pieces.erase(t.pieces.begin() + std::ptrdiff_t(index));
    Tree::Piece lower, upper;
    lower.log = upper.log = true;
    lower.from = p.from;
    lower.to = upper.from = at;
    upper.to = p.to;
    lower.volume = c.lowerVolume;
    upper.volume = c.upperVolume;
    lower.pieceClass = c.lowerClass;
    upper.pieceClass = c.upperClass;
    addPiece(t, std::move(c.lower), where, mass * c.lowerVolume / whole, v, w, lower);
    addPiece(t, std::move(c.upper), where, mass * c.upperVolume / whole, v, w, upper);
    log::get("felling")->info("felling: tree {}'s log bucked {:.2f} m up: {:.3f} m^3 ({}) and {:.3f} m^3 ({})", t.id, at, c.lowerVolume, c.lowerClass,
                              c.upperVolume, c.upperClass);
}

} // namespace khy
