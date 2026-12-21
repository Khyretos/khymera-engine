// Credit: see khy/Random.h.
#include "khy/RigidBreakables.h"
#include "khy/Profiler.h"
#include "khy/DevTools.h"
#include "khy/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace khy {

namespace {
// G610 r4: splits RigidBreakables::step into rolling module timings (profile.modules, the PERF line), one name a
// part, each lap the time since the last. Main thread only, like Profiler::addModuleTime.
struct RigidStepLaps {
    Profiler& p = Profiler::get();
    double at = p.nowUs();
    void lap(uint32_t zone) {
        const double now = p.nowUs();
        p.addModuleTime(zone, (now - at) / 1000.0);
        at = now;
    }
};
} // namespace

RigidBreakables::RigidBreakables(RigidWorld& world) : m_world(world) {}

RigidBreakables::~RigidBreakables() { clear(); }

float RigidBreakables::s_pieceGravity = 1.0f;

namespace {
// Row 28: the breaks waiting for AudioModule (RigidBreakables::collectBreaks).
std::mutex g_breaksMutex;
std::vector<RigidBreakables::Break> g_breaks;
std::atomic<bool> g_collectBreaks{ false };

// G1019: KHY_WEIGHT_FAST=0 turns off the early weight breaks and the collapse burst (RigidBreakables::stressEarlyMargin,
// stressBurst), for an A/B against the settled-only solve.
bool weightFast() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_WEIGHT_FAST");
        return !(v && *v == '0');
    }();
    return on;
}

// G1029: KHY_TRIM_BY_SIZE=0: the live-piece caps take the oldest resting piece whatever its size or place (before G1029).
bool trimBySize() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_TRIM_BY_SIZE");
        return !(v && *v == '0');
    }();
    return on;
}
} // namespace

bool RigidBreakables::TrimKey::before(const TrimKey& o) const {
    if (moving != o.moving) return !moving;
    if (inView != o.inView) return !inView;
    if (sizeClass != o.sizeClass) return sizeClass < o.sizeClass;
    return born < o.born;
}

RigidBreakables::TrimKey RigidBreakables::trimKey(const Object& o, const Piece& p) const {
    TrimKey k;
    k.moving = m_world.isActive(p.body);
    k.born = p.born;
    if (!trimBySize()) return k; // as before: resting first, then oldest
    // Its single chunk's hull in object space (the object's pieces are not scaled), turned into the world for the view.
    glm::vec3 lo(1e30f), hi(-1e30f);
    float volume = 0.0f;
    for (uint32_t c : p.chunks) {
        if (c >= o.fracture.chunks.size()) continue;
        const RigidFracture::Chunk& ch = o.fracture.chunks[c];
        volume += ch.volume;
        for (const glm::vec3& v : ch.hull) {
            lo = glm::min(lo, v);
            hi = glm::max(hi, v);
        }
    }
    const glm::vec3 size = glm::max(hi - lo, glm::vec3(0.0f));
    k.keep = debrisKeepSize > 0.0f && std::max({ size.x, size.y, size.z }) >= debrisKeepSize;
    // Halvings of volume from a 1 cm cube: a brick (1.2 l) and a 1.5 l chunk are one class, so age still orders them.
    k.sizeClass = int(std::floor(std::log2(std::max(volume, 1e-6f) / 1e-6f)));
    if (m_trimViewSet) {
        const glm::mat4 t = m_world.transform(p.body);
        const glm::vec3 local = p.chunks.empty() || p.chunks[0] >= o.fracture.chunks.size() ? glm::vec3(0.0f)
                                                                                           : o.fracture.chunks[p.chunks[0]].centre;
        const glm::vec3 at = glm::vec3(t * glm::vec4(local, 1.0f));
        const glm::vec3 d = at - m_trimEye;
        const float len = glm::length(d);
        // In view: inside the cone, widened by the piece's own size at its distance; a piece the eye stands in counts too.
        const float reach = 0.5f * glm::length(size);
        k.inView = len <= reach || glm::dot(d, m_trimForward) >= m_trimCos * len - reach;
    }
    return k;
}

void RigidBreakables::collectBreaks(bool on) {
    g_collectBreaks = on;
    if (!on) {
        std::lock_guard<std::mutex> lock(g_breaksMutex);
        g_breaks.clear();
    }
}

std::vector<RigidBreakables::Break> RigidBreakables::takeBreaks() {
    std::lock_guard<std::mutex> lock(g_breaksMutex);
    return std::exchange(g_breaks, {});
}

void RigidBreakables::addBreak(Break b) {
    if (!g_collectBreaks) return;
    std::lock_guard<std::mutex> lock(g_breaksMutex);
    if (g_breaks.size() >= 256) g_breaks.erase(g_breaks.begin());
    g_breaks.push_back(std::move(b));
}

uint64_t RigidBreakables::nextHullSerial() {
    static std::atomic<uint64_t> next{ 1 };
    return next.fetch_add(1, std::memory_order_relaxed);
}

namespace {
// G542: loose pieces move as their material says (MaterialInfo::rubble*). KHY_RUBBLE_FEEL=0: as before (every piece
// the breakable's own friction and bounce, spin loss automatic). RigidBreakables::rubbleFeel overrides it.
bool rubbleFeelEnv() {
    static const bool on = [] {
        const char* e = std::getenv("KHY_RUBBLE_FEEL");
        return !(e && e[0] == '0' && e[1] == '\0');
    }();
    return on;
}
// The material most of `chunks` are made of (index into fracture.materials).
size_t mainMaterial(const RigidFracture& f, const std::vector<uint32_t>& chunks) {
    if (f.materials.size() <= 1 || chunks.empty()) return 0;
    if (chunks.size() == 1) return std::min<size_t>(f.chunks[chunks[0]].material, f.materials.size() - 1);
    std::array<uint32_t, 256> count{};
    size_t best = 0;
    for (const uint32_t c : chunks) {
        const size_t m = std::min<size_t>(f.chunks[c].material, f.materials.size() - 1);
        if (++count[m] > count[best]) best = m;
    }
    return best;
}
constexpr float kHullRadius = 0.005f; // every piece's hull's rounded corners (m): one value, so a piece's hull is found again by key
float pointBoxDistance(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi) { return glm::length(glm::max(glm::max(lo - p, p - hi), glm::vec3(0.0f))); }
} // namespace

RigidBreakables::BodyId RigidBreakables::makeBody(const Object& o, const std::vector<uint32_t>& chunks, const glm::vec3& position,
                                                  const glm::quat& rotation, const glm::vec3& velocity, const glm::vec3& spin, bool fixed) {
    KHY_PROFILE_SCOPE("Breakables.makeBody");
    RigidWorld::BodyDesc d;
    d.motion = fixed ? RigidWorld::Motion::Static : RigidWorld::Motion::Dynamic;
    d.position = position;
    d.rotation = rotation;
    d.velocity = velocity;
    d.angularVelocity = spin;
    d.density = o.options.density;
    d.friction = o.options.friction;
    d.restitution = o.options.restitution;
    d.material = o.options.material;
    d.gravity = o.options.gravity * s_pieceGravity;
    if (!o.fracture.materials.empty() && (rubbleFeel < 0 ? rubbleFeelEnv() : rubbleFeel != 0)) {
        // Its material's rubble (G542: concrete thuds down, grips and stops tumbling instead of bouncing like plastic).
        const RigidFracture::Material& m = o.fracture.materials[mainMaterial(o.fracture, chunks)];
        if (m.friction >= 0.0f) d.friction = m.friction;
        if (m.restitution >= 0.0f) d.restitution = m.restitution;
        if (m.spinLoss >= 0.0f) d.spinLoss = m.spinLoss;
        d.gravity *= m.weight;
    }
    d.hullRadius = kHullRadius;
    if (chunks.size() == 1) {
        d.shape = RigidWorld::Shape::ConvexHull;
        // The hull it had in the whole, by its key (G468): a break makes bodies, not hulls (the points by pointer, not copied).
        const std::vector<glm::vec3>& hull = o.fracture.chunks[chunks[0]].hull;
        d.partRefs.push_back(&hull);
        d.hullKey = (o.hullSerial << 24) ^ chunks[0];
        // Falling or flying rubble (characters pass through it), unless it comes loose slowly and is
        // bigger than gravel: then it is solid at once (solidSpeed).
        d.debris = o.options.singlesAreDebris && !fixed;
        if (d.debris && glm::length(velocity) < o.options.solidSpeed && o.options.solidAfter >= 0.0f) {
            glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
            for (const glm::vec3& v : hull) {
                lo = glm::min(lo, v);
                hi = glm::max(hi, v);
            }
            const glm::vec3 size = hi - lo;
            if (std::max({ size.x, size.y, size.z }) >= o.options.solidMinSize) d.debris = false;
        }
    } else {
        d.shape = RigidWorld::Shape::Compound;
        // By pointer and key: a house's hundreds of pieces aren't copied, hashed and compared on every rebuild.
        d.partRefs.reserve(chunks.size());
        d.partKeys.reserve(chunks.size());
        for (uint32_t c : chunks) {
            d.partRefs.push_back(&o.fracture.chunks[c].hull);
            d.partKeys.push_back((o.hullSerial << 24) ^ c); // pieces never change shape: one key each, for good
        }
    }
    // Pieces of several materials (stone on steel): the mass they add up to. And no piece lighter than minPieceMass (Kees
    // 2026-12-03, KD: "no 0 kg pieces", 0.1 kg the least): a crumb read 0.00 kg and flew like dust. A piece of one
    // material above it keeps the mass the physics works out from its shape and density (setting it from the pieces'
    // volumes moved every piece's mass a little and with it the scenes the tests hold); a mass that is set is given to
    // 2 decimals.
    const bool mixed = !o.fracture.materials.empty();
    if (!fixed && (mixed || o.options.minPieceMass > 0.0f)) {
        float mass = 0.0f;
        for (uint32_t c : chunks) {
            const RigidFracture::Chunk& ch = o.fracture.chunks[c];
            mass += ch.volume * (mixed ? o.fracture.materials[std::min<size_t>(ch.material, o.fracture.materials.size() - 1)].density : o.options.density);
        }
        const bool tooLight = o.options.minPieceMass > 0.0f && mass < o.options.minPieceMass;
        if (tooLight) mass = o.options.minPieceMass;
        else if (mixed && o.options.minPieceMass > 0.0f) mass = std::max(std::round(mass * 100.0f) / 100.0f, o.options.minPieceMass);
        if (mixed || tooLight) d.mass = std::max(mass, 1e-3f);
    }
    const BodyId b = m_world.add(d);
    if (fixed && o.options.structural && b != RigidWorld::kNoBody && sustainedLoadsOn()) m_world.watchLoads(b, true); // G697
    return b;
}

void RigidBreakables::prepareHulls(const Object& o, const std::vector<uint32_t>& chunks) {
    KHY_PROFILE_SCOPE("Breakables.prepareHulls");
    std::vector<const std::vector<glm::vec3>*> parts;
    std::vector<uint64_t> keys;
    parts.reserve(chunks.size());
    keys.reserve(chunks.size());
    for (uint32_t c : chunks) {
        parts.push_back(&o.fracture.chunks[c].hull);
        keys.push_back((o.hullSerial << 24) ^ c);
    }
    m_world.prepareHulls(parts, keys, kHullRadius, o.options.density);
}

bool RigidBreakables::isFixed(const Object& o, const std::vector<uint32_t>& chunks) const {
    if (!o.options.structural) return false;
    for (uint32_t c : chunks)
        if (o.fracture.chunks[c].anchor) return true;
    return false;
}

// What a bond between two pieces holds on its own: the weaker material's limits (stone on steel grips by mixedGrip),
// scaled by the structure's sturdiness. A bond to a part that only touches (StructurePart::touching) holds pressing
// but next to nothing pulled or slid: joints do the holding there.
StressLimits RigidBreakables::baseLimits(const Object& o, uint32_t k) const {
    const RigidFracture& f = o.fracture;
    const RigidFracture::Bond& b = f.bonds[k];
    auto material = [&](uint32_t c) -> const RigidFracture::Material* {
        return f.materials.empty() ? nullptr : &f.materials[std::min<size_t>(f.chunks[c].material, f.materials.size() - 1)];
    };
    const RigidFracture::Material *ma = material(b.a), *mb = material(b.b);
    StressLimits lim = o.options.limits;
    if (ma && mb) {
        lim.compression = std::min(ma->limits.compression, mb->limits.compression);
        lim.tension = std::min(ma->limits.tension, mb->limits.tension);
        lim.shear = std::min(ma->limits.shear, mb->limits.shear);
        if (f.chunks[b.a].material != f.chunks[b.b].material) {
            lim.compression *= o.options.mixedGrip;
            lim.tension *= o.options.mixedGrip;
            lim.shear *= o.options.mixedGrip;
        }
    }
    lim.compression *= o.strengthScale;
    lim.tension *= o.strengthScale;
    lim.shear *= o.strengthScale;
    if (!f.partTouching.empty()) {
        const uint32_t pa = f.partOf(b.a), pb = f.partOf(b.b);
        const auto touching = [&](uint32_t p) { return p < f.partTouching.size() && f.partTouching[p]; };
        if (pa != pb && (touching(pa) || touching(pb))) {
            constexpr float kTouchingPa = 10.0f; // a few newtons a face: nothing you could hang a board on
            lim.tension = std::min(lim.tension, kTouchingPa);
            lim.shear = std::min(lim.shear, kTouchingPa);
        }
    }
    return lim;
}

StressLimits RigidBreakables::jointExtra(const Object& o, uint32_t bond) const {
    StressLimits e;
    e.compression = e.tension = e.shear = 0.0f;
    const auto at = o.jointsAtBond.find(bond);
    if (at == o.jointsAtBond.end()) return e;
    for (uint32_t ji : at->second) {
        const Object::Joint& j = o.joints[ji];
        if (j.dead) continue;
        const float area = std::max(o.fracture.bonds[bond].area, 1e-6f);
        if (j.info.surface) { // Pa over the face: the same on every bond it covers
            e.tension += j.info.pull;
            e.shear += j.info.shear;
        } else { // N, shared by the bonds it sits at (one)
            e.tension += j.info.pull / (area * float(j.bonds.size()));
            e.shear += j.info.shear / (area * float(j.bonds.size()));
        }
    }
    return e;
}

void RigidBreakables::refreshBond(Object& o, uint32_t k) {
    if (k >= o.stress.bonds.size()) return;
    StressLimits lim = baseLimits(o, k);
    const StressLimits extra = jointExtra(o, k);
    lim.tension += extra.tension;
    lim.shear += extra.shear;
    o.stress.bonds[k].limits = lim;
    o.stressDirty = true;
}

RigidBreakables::JointId RigidBreakables::addJoint(ObjectId id, const JointDesc& desc) {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || it->second.fracture.partOfChunk.empty() || !it->second.options.structural) return 0;
    Object& o = it->second;
    const JointType* type = jointTypes().find(desc.type);
    if (!type || desc.partA == desc.partB || desc.count <= 0.0f) return 0;
    const RigidFracture& f = o.fracture;
    // The root bonds between the two parts, still holding.
    std::vector<uint32_t> between;
    for (uint32_t k = 0; k < o.rootBonds; ++k) {
        const RigidFracture::Bond& b = f.bonds[k];
        if (b.broken()) continue;
        const uint32_t pa = f.partOf(b.a), pb = f.partOf(b.b);
        if ((pa == desc.partA && pb == desc.partB) || (pa == desc.partB && pb == desc.partA)) between.push_back(k);
    }
    if (between.empty()) return 0;
    Object::Joint j;
    j.info.id = m_nextJoint++;
    j.info.object = id;
    j.info.type = type->name;
    j.info.partA = desc.partA;
    j.info.partB = desc.partB;
    j.info.point = desc.point;
    j.info.count = desc.count;
    j.info.surface = type->kind == JointKind::Surface;
    j.info.pull = type->pull * desc.count;
    j.info.shear = type->shear * desc.count;
    if (j.info.surface) {
        j.bonds = between;
        j.info.pull = type->pull; // Pa: more of it is more coverage, not more strength per m^2
        j.info.shear = type->shear;
    } else {
        // The bond whose middle is nearest the point.
        const glm::mat4 toLocal = glm::inverse(chunkTransform(id, f.bonds[between.front()].a));
        const glm::vec3 local = glm::vec3(toLocal * glm::vec4(desc.point, 1.0f));
        uint32_t best = between.front();
        float bd = std::numeric_limits<float>::max();
        for (uint32_t k : between) {
            const glm::vec3 d = f.bonds[k].centre - local;
            if (glm::dot(d, d) < bd) {
                bd = glm::dot(d, d);
                best = k;
            }
        }
        j.bonds = { best };
        j.placed = true;
        // G822 (Windows 9f0c6592f: the screw sat at z -4.85, on the wall face nearest the camera, while the board it ties
        // is on the far face at z -5.2): the point clicked is on the outside of part a. The joint sits where that spot
        // meets the bond's contact face, along the face's normal (the bond's middle when it has none).
        const RigidFracture::Bond& bb = f.bonds[best];
        glm::vec3 onFace = bb.centre;
        if (glm::dot(bb.normal, bb.normal) > 1e-8f) {
            const glm::vec3 n = glm::normalize(bb.normal);
            onFace = local - n * glm::dot(local - bb.centre, n);
        }
        const glm::vec3 point = glm::vec3(chunkTransform(id, f.bonds[between.front()].a) * glm::vec4(onFace, 1.0f));
        j.info.point = point;
        j.localA = glm::vec3(glm::inverse(chunkTransform(id, bb.a)) * glm::vec4(point, 1.0f)); // jointAnchor reads it on bond a's piece
        j.localB = glm::vec3(glm::inverse(chunkTransform(id, bb.b)) * glm::vec4(point, 1.0f));
    }
    const JointId made = j.info.id;
    o.joints.push_back(std::move(j));
    indexJoint(o, uint32_t(o.joints.size() - 1));
    m_jointObject[made] = id;
    for (uint32_t k : o.joints.back().bonds) refreshBond(o, k);
    return made;
}

std::string RigidBreakables::whyNoJoint(ObjectId id, const JointDesc& desc) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || it->second.fracture.partOfChunk.empty()) return "no breakable.structure with that id";
    const Object& o = it->second;
    if (!o.options.structural) return "it is not a structure (breakable.structure makes one; a plain breakable has no parts to tie)";
    if (!jointTypes().find(desc.type)) return "no joint type '" + desc.type + "' (Level > Joint types lists them)";
    const size_t parts = o.fracture.partTouching.size();
    if (desc.partA >= parts || desc.partB >= parts)
        return "the structure has " + std::to_string(parts) + " parts, a and b must be 1.." + std::to_string(parts);
    if (desc.partA == desc.partB) return "a and b are the same part";
    if (desc.count <= 0.0f) return "the count must be more than 0";
    const RigidFracture& f = o.fracture;
    for (uint32_t k = 0; k < o.rootBonds; ++k) {
        const RigidFracture::Bond& b = f.bonds[k];
        if (b.broken()) continue;
        const uint32_t pa = f.partOf(b.a), pb = f.partOf(b.b);
        if ((pa == desc.partA && pb == desc.partB) || (pa == desc.partB && pb == desc.partA)) return {};
    }
    return "parts " + std::to_string(desc.partA + 1) + " and " + std::to_string(desc.partB + 1) +
           " share no face that still holds (they must touch face to face with no gap, and neither may be broken off)";
}

void RigidBreakables::indexJoint(Object& o, uint32_t index) {
    const Object::Joint& j = o.joints[index];
    for (uint32_t k : j.bonds) o.jointsAtBond[k].push_back(index);
    o.jointIndex[j.info.id] = index;
    ++o.liveJoints;
}

// Throws the dead joints out of the list once they are half of it, and builds the indexes again.
void RigidBreakables::compactJoints(Object& o) {
    o.joints.erase(std::remove_if(o.joints.begin(), o.joints.end(), [](const Object::Joint& j) { return j.dead; }), o.joints.end());
    o.jointsAtBond.clear();
    o.jointIndex.clear();
    o.liveJoints = 0;
    for (uint32_t i = 0; i < o.joints.size(); ++i) indexJoint(o, i);
}

void RigidBreakables::dropJoint(Object& o, size_t index, const std::string& reason) {
    Object::Joint& dead = o.joints[index];
    if (dead.dead) return;
    const Object::Joint j = dead; // a copy: the event and the refresh below read it
    dead.dead = true;
    --o.liveJoints;
    o.jointIndex.erase(j.info.id);
    m_jointObject.erase(j.info.id);
    for (uint32_t k : j.bonds) {
        auto at = o.jointsAtBond.find(k);
        if (at == o.jointsAtBond.end()) continue;
        auto& list = at->second;
        list.erase(std::remove(list.begin(), list.end(), uint32_t(index)), list.end());
        if (list.empty()) o.jointsAtBond.erase(at);
    }
    for (uint32_t k : j.bonds) refreshBond(o, k);
    if (reason != "quiet") m_jointEvents.emplace_back(j.info, reason);
}

void RigidBreakables::flushJointEvents() {
    std::vector<std::pair<JointInfo, std::string>> events;
    events.swap(m_jointEvents);
    if (onJointLetGo)
        for (const auto& [info, why] : events) onJointLetGo(info, why);
}

bool RigidBreakables::removeJoint(JointId id, const std::string& reason) {
    const auto where = m_jointObject.find(id);
    if (where == m_jointObject.end()) return false;
    const auto oi = m_objects.find(where->second);
    if (oi == m_objects.end()) {
        m_jointObject.erase(where);
        return false;
    }
    Object& o = oi->second;
    const auto at = o.jointIndex.find(id);
    if (at == o.jointIndex.end()) return false;
    dropJoint(o, at->second, reason);
    if (o.joints.size() > 64 && o.liveJoints * 2 < o.joints.size()) compactJoints(o);
    flushJointEvents();
    return true;
}

bool RigidBreakables::unjoint(JointId id, const std::string& motion, bool force) {
    JointInfo info;
    if (!joint(id, info)) return false;
    const JointType* t = jointTypes().find(info.type);
    if (!force && t && t->undo != motion) return false;
    return removeJoint(id, "undo:" + motion);
}

bool RigidBreakables::joint(JointId id, JointInfo& out) const {
    const auto where = m_jointObject.find(id);
    if (where == m_jointObject.end()) return false;
    const auto oi = m_objects.find(where->second);
    if (oi == m_objects.end()) return false;
    const auto at = oi->second.jointIndex.find(id);
    if (at == oi->second.jointIndex.end()) return false;
    out = oi->second.joints[at->second].info;
    return true;
}

std::vector<RigidBreakables::JointInfo> RigidBreakables::joints(ObjectId id, uint32_t part) const {
    std::vector<JointInfo> out;
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return out;
    for (const Object::Joint& j : it->second.joints)
        if (!j.dead && (part == UINT32_MAX || j.info.partA == part || j.info.partB == part)) out.push_back(j.info);
    return out;
}

bool RigidBreakables::jointAnchor(JointId id, JointAnchor& out) const {
    const auto where = m_jointObject.find(id);
    if (where == m_jointObject.end()) return false;
    const auto oi = m_objects.find(where->second);
    if (oi == m_objects.end()) return false;
    {
        const ObjectId oid = oi->first;
        const Object& o = oi->second;
        const auto at = o.jointIndex.find(id);
        if (at == o.jointIndex.end()) return false;
        const Object::Joint& j = o.joints[at->second];
        {
            glm::vec3 sum(0.0f), normal(0.0f);
            float area = 0.0f;
            size_t n = 0;
            for (uint32_t k : j.bonds) {
                if (j.placed) {
                    const RigidFracture::Bond& pb = o.fracture.bonds[k];
                    if (chunkPresent(oid, pb.a)) sum += glm::vec3(chunkTransform(oid, pb.a) * glm::vec4(j.localA, 1.0f));
                    else if (chunkPresent(oid, pb.b)) sum += glm::vec3(chunkTransform(oid, pb.b) * glm::vec4(j.localB, 1.0f));
                    else continue;
                    const uint32_t pc = chunkPresent(oid, pb.a) ? pb.a : pb.b;
                    glm::vec3 nrm = glm::mat3(chunkTransform(oid, pc)) * pb.normal;
                    normal += glm::dot(nrm, nrm) < 1e-8f ? glm::vec3(0.0f, 1.0f, 0.0f) : nrm;
                    area += pb.area;
                    ++n;
                    continue;
                }
                const RigidFracture::Bond& b = o.fracture.bonds[k];
                // The pose of whichever of its two pieces is still there (a part that fell moves, the other may stand).
                const uint32_t c = chunkPresent(oid, b.a) ? b.a : chunkPresent(oid, b.b) ? b.b : UINT32_MAX;
                if (c == UINT32_MAX) continue;
                const glm::mat4 toWorld = chunkTransform(oid, c);
                sum += glm::vec3(toWorld * glm::vec4(b.centre, 1.0f));
                glm::vec3 nrm = glm::mat3(toWorld) * b.normal;
                if (glm::dot(nrm, nrm) < 1e-8f) nrm = glm::vec3(0.0f, 1.0f, 0.0f);
                normal += nrm;
                area += b.area;
                ++n;
            }
            if (n == 0) return false;
            out.position = sum / float(n);
            out.normal = glm::dot(normal, normal) > 1e-8f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
            out.area = area;
            return true;
        }
    }
}

void RigidBreakables::jointTypesChanged() {
    for (auto& [id, o] : m_objects) {
        for (Object::Joint& j : o.joints) {
            if (j.dead) continue;
            const JointType* t = jointTypes().find(j.info.type);
            if (!t) continue;
            j.info.pull = j.info.surface ? t->pull : t->pull * j.info.count;
            j.info.shear = j.info.surface ? t->shear : t->shear * j.info.count;
        }
        for (uint32_t k = 0; k < o.rootBonds && o.liveJoints > 0; ++k) refreshBond(o, k);
    }
}

void RigidBreakables::buildStress(Object& o, const glm::quat& rotation) {
    KHY_PROFILE_SCOPE("RigidBreakables.buildStress");
    StressSolver& s = o.stress;
    const RigidFracture& f = o.fracture;
    auto material = [&](uint32_t c) -> const RigidFracture::Material* {
        return f.materials.empty() ? nullptr : &f.materials[std::min<size_t>(f.chunks[c].material, f.materials.size() - 1)];
    };
    // The pieces it came with (cut pieces carry for the piece they came from: stepStress).
    s.nodes.resize(o.roots);
    for (size_t c = 0; c < o.roots; ++c) {
        const RigidFracture::Chunk& ch = f.chunks[c];
        const RigidFracture::Material* m = material(uint32_t(c));
        s.nodes[c] = { ch.centre, ch.volume * (m ? m->density : o.options.density), std::cbrt(std::max(ch.volume, 1e-9f)), ch.anchor };
    }
    s.bonds.resize(o.rootBonds);
    o.rootBond.clear();
    for (size_t k = 0; k < o.rootBonds; ++k) {
        const RigidFracture::Bond& b = f.bonds[k];
        o.rootBond[(uint64_t(std::min(b.a, b.b)) << 32) | std::max(b.a, b.b)] = uint32_t(k);
        StressSolver::Bond& sb = s.bonds[k];
        sb.a = b.a;
        sb.b = b.b;
        sb.centre = b.centre;
        sb.area = b.area;
        sb.normal = b.normal;
        if (glm::dot(sb.normal, sb.normal) < 1e-6f) {
            const glm::vec3 d = f.chunks[b.b].centre - f.chunks[b.a].centre;
            sb.normal = glm::dot(d, d) > 1e-12f ? glm::normalize(d) : glm::vec3(0.0f, 1.0f, 0.0f);
        }
        const RigidFracture::Material *ma = material(b.a), *mb = material(b.b);
        sb.limits = baseLimits(o, uint32_t(k));
        const StressLimits extra = jointExtra(o, uint32_t(k));
        sb.limits.tension += extra.tension;
        sb.limits.shear += extra.shear;
        // Two slices of a bending member (steel, Structure.cpp sliceBending) join as stiffly as the member was whole:
        // left as soft as any face that size, the columns gave their load to the brick between them, which broke
        // (Demolition.AnExactBuildingStands..., ~100 bonds).
        sb.stiffness = ma && mb && ma->bend > 0.0f && mb->bend > 0.0f ? 20.0f : 1.0f;
        sb.broken = b.broken();
    }
    // Object space: the fixed part never turns, so gravity is turned into it once.
    const glm::vec3 g = m_world.gravity();
    s.gravity = glm::inverse(rotation) * g;
    o.stressBroken = f.brokenCount();
    o.stressDirty = true;
}

void RigidBreakables::reindex(Object& o) {
    o.bodyOfChunk.assign(o.fracture.chunks.size(), -1);
    for (size_t b = 0; b < o.bodies.size(); ++b)
        for (uint32_t c : o.bodies[b].chunks) o.bodyOfChunk[c] = int(b);
}

RigidBreakables::ObjectId RigidBreakables::add(RigidFracture fracture, const glm::vec3& position, const glm::quat& rotation,
                                               const Options& options, const glm::vec3& velocity) {
    KHY_PROFILE_SCOPE("Breakables.add");
    if (fracture.chunks.empty()) return 0;
    Object o;
    o.fracture = std::move(fracture);
    o.options = options;
    o.rotation = rotation;
    o.placedAt = position;
    o.strengthScale = options.strengthScale;
    o.roots = uint32_t(o.fracture.chunks.size());
    o.rootBonds = uint32_t(o.fracture.bonds.size());
    o.rootOf.resize(o.roots);
    for (uint32_t c = 0; c < o.roots; ++c) o.rootOf[c] = c;
    // A structure brings its own strengths (per material); anything else takes the object's.
    if (o.fracture.materials.empty()) o.fracture.setStrength(options.strength);
    if (options.structural) {
        if (options.anchorBottom >= 0.0f) {
            // Standing on the ground: the pieces at its foot (world up, as placed).
            float lowest = std::numeric_limits<float>::max();
            std::vector<float> low(o.fracture.chunks.size(), std::numeric_limits<float>::max());
            for (size_t c = 0; c < o.fracture.chunks.size(); ++c)
                for (const glm::vec3& p : o.fracture.chunks[c].hull) low[c] = std::min(low[c], (rotation * p).y);
            for (float l : low) lowest = std::min(lowest, l);
            for (size_t c = 0; c < o.fracture.chunks.size(); ++c)
                if (low[c] <= lowest + options.anchorBottom) o.fracture.chunks[c].anchor = true;
        }
        // Two materials meeting (stone on steel) hold on harder.
        if (!o.fracture.materials.empty())
            for (RigidFracture::Bond& b : o.fracture.bonds)
                if (o.fracture.chunks[b.a].material != o.fracture.chunks[b.b].material) b.health *= options.mixedGrip;
        buildStress(o, rotation);
    }
    float vol = 0.0f;
    for (const RigidFracture::Chunk& c : o.fracture.chunks) vol += c.volume;
    const float piece = std::cbrt(std::max(vol / float(o.fracture.chunks.size()), 1e-6f));
    o.radius = options.radius > 0.0f ? options.radius : 3.0f * piece;
    // Groups that hold together from the start (a fracture may come in several).
    std::vector<uint32_t> all(o.fracture.chunks.size());
    for (uint32_t i = 0; i < all.size(); ++i) all[i] = i;
    const ObjectId id = m_next++;
    prepareHulls(o, all); // every piece's hull now, while loading, on workers: a break later only makes bodies
    for (std::vector<uint32_t>& group : o.fracture.islands(all)) {
        const bool fixed = isFixed(o, group);
        const BodyId b = makeBody(o, group, position, rotation, fixed ? glm::vec3(0.0f) : velocity, glm::vec3(0.0f), fixed);
        if (b == RigidWorld::kNoBody) {
            for (const Piece& p : o.bodies) m_world.remove(p.body);
            return 0;
        }
        o.bodies.push_back({ b, std::move(group), m_time, fixed });
        o.bodies.back().asBuilt = !options.debris; // G450: part of what was built, not debris (a shed lost its roof to the cap)
        if (countsAsDebris(o.bodies.back())) ++m_debris;
        o.bodies.back().rubble = m_world.isDebris(b);
        m_owner[b] = id;
    }
    reindex(o);
    if (!o.fracture.chunks.empty()) o.boxOf(0); // every piece's box now, while loading, not on the first hit
    m_objects.emplace(id, std::move(o));
    return id;
}

void RigidBreakables::remove(ObjectId id) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return;
    for (const Piece& p : it->second.bodies) {
        if (countsAsDebris(p) && m_debris) --m_debris;
        m_owner.erase(p.body);
        m_world.remove(p.body);
    }
    for (const Object::Joint& j : it->second.joints)
        if (!j.dead) m_jointObject.erase(j.info.id);
    m_objects.erase(it);
}

void RigidBreakables::clear() {
    while (!m_objects.empty()) remove(m_objects.begin()->first);
}

// Burst materials (tempered glass, RigidFracture::Material::burst, task 220): once one bond between two pieces of it
// in a body breaks, every bond between pieces of it in that body goes too, so it falls apart all at once into its
// small pieces instead of cracking where it was hit.
void RigidBreakables::burst(Object& o, const std::vector<uint32_t>& chunks) {
    KHY_PROFILE_SCOPE("RigidBreakables.burst");
    RigidFracture& f = o.fracture;
    if (f.materials.empty()) return;
    auto bursts = [&](uint32_t c) {
        const uint8_t m = f.chunks[c].material;
        return m < f.materials.size() && f.materials[m].burst;
    };
    bool any = false, broken = false;
    for (uint32_t c : chunks) any = any || bursts(c);
    if (!any) return;
    for (uint32_t c : chunks)
        for (uint32_t k : f.bondsOfChunk[c])
            if (f.bonds[k].broken() && bursts(f.bonds[k].a) && bursts(f.bonds[k].b)) broken = true;
    if (!broken) return;
    for (uint32_t c : chunks)
        for (uint32_t k : f.bondsOfChunk[c])
            if (bursts(f.bonds[k].a) && bursts(f.bonds[k].b)) f.bonds[k].health = 0.0f;
}

// Laminated glass (RigidFracture::Material::laminated, task 220): the plastic film between its two sheets holds the
// broken pieces together. Where a bond between two laminated pieces broke and the pieces now lie in different bodies,
// the bodies are joined there by a ball joint (at most two per pair of bodies, so a piece swings on the film like a
// flap instead of spinning on a point), so the sheet cracks and sags but hangs on to what still holds it. Joints go
// with their bodies: when a body splits again, its new bodies are joined afresh.
void RigidBreakables::hangLaminated(Object& o, size_t firstNew) {
    KHY_PROFILE_SCOPE("RigidBreakables.hangLaminated");
    RigidFracture& f = o.fracture;
    if (f.materials.empty() || firstNew >= o.bodies.size() || !m_world.supports(RigidWorld::Feature::Joints)) return;
    auto laminated = [&](uint32_t c) {
        const uint8_t m = f.chunks[c].material;
        return m < f.materials.size() && f.materials[m].laminated;
    };
    std::map<std::pair<size_t, size_t>, int> joined;
    for (size_t bi = firstNew; bi < o.bodies.size(); ++bi) {
        const glm::mat4 toWorld = m_world.transform(o.bodies[bi].body);
        for (uint32_t c : o.bodies[bi].chunks) {
            if (!laminated(c)) continue;
            for (uint32_t k : f.bondsOfChunk[c]) {
                const RigidFracture::Bond& bond = f.bonds[k];
                const uint32_t other = bond.a == c ? bond.b : bond.a;
                if (!bond.broken() || !laminated(other) || o.bodyOfChunk[other] < 0) continue;
                const size_t bj = size_t(o.bodyOfChunk[other]);
                if (bj == bi || (bj >= firstNew && bj < bi)) continue; // the same body, or that pair was done from the other side
                int& n = joined[{ std::min(bi, bj), std::max(bi, bj) }];
                if (n >= 2) continue;
                if (o.bodies[bi].fixed && o.bodies[bj].fixed) continue;
                RigidWorld::JointDesc d;
                d.type = RigidWorld::JointType::Ball;
                d.a = o.bodies[bi].body;
                d.b = o.bodies[bj].body;
                d.anchor = glm::vec3(toWorld * glm::vec4(bond.centre, 1.0f));
                if (m_world.addJoint(d)) ++n;
            }
        }
    }
}

// Bending steel (RigidFracture::Material::bend, task 27). Where bonds between two pieces of a bending material are used
// up (a big hit, or more weight than they carry) and the pieces now lie in different bodies, the bodies are joined
// there by one hinge per pair: it resists turning with the moment the beam carries before it yields
// (Options::bendSection), so the beam kinks where it was hit, sags under what it holds and stays one beam. Its axis is
// across the beam and across the push that bent it (the weight's, down, when nothing pushed). A hinge is made afresh
// when one of its bodies splits again, carrying on from how far it was bent; checkHinges lets it give past bendGive.
void RigidBreakables::bendHinges(Object& o, size_t firstNew, const glm::vec3& push) {
    KHY_PROFILE_SCOPE("RigidBreakables.bendHinges");
    RigidFracture& f = o.fracture;
    // Hinges whose body is gone (it split): remember how far their bonds were bent.
    for (auto it = o.hinges.begin(); it != o.hinges.end();) {
        if (m_world.hasJoint(it->joint)) {
            ++it;
            continue;
        }
        for (uint32_t k : it->bonds) o.bentBefore[k] = it->before + std::abs(it->last);
        it = o.hinges.erase(it);
    }
    if (f.materials.empty() || firstNew >= o.bodies.size() || !m_world.supports(RigidWorld::Feature::Joints)) return;
    auto bendOf = [&](uint32_t c) {
        const uint8_t m = f.chunks[c].material;
        return m < f.materials.size() ? f.materials[m].bend : 0.0f;
    };
    struct Pair {
        std::vector<uint32_t> bonds;
        glm::vec3 centre{0.0f}, normal{0.0f};
        float area = 0.0f, tension = 0.0f;
    };
    std::map<std::pair<size_t, size_t>, Pair> pairs;
    for (size_t bi = firstNew; bi < o.bodies.size(); ++bi)
        for (uint32_t c : o.bodies[bi].chunks) {
            if (!(bendOf(c) > 0.0f)) continue;
            for (uint32_t k : f.bondsOfChunk[c]) {
                const RigidFracture::Bond& bond = f.bonds[k];
                const uint32_t other = bond.a == c ? bond.b : bond.a;
                if (!bond.broken() || !(bendOf(other) > 0.0f) || o.bodyOfChunk[other] < 0) continue;
                if (std::find(o.gaveBonds.begin(), o.gaveBonds.end(), k) != o.gaveBonds.end()) continue;
                const size_t bj = size_t(o.bodyOfChunk[other]);
                if (bj == bi || (bj >= firstNew && bj < bi)) continue; // the same body, or that pair was done from the other side
                if (o.bodies[bi].fixed && o.bodies[bj].fixed) continue;
                Pair& p = pairs[{ bi, bj }];
                const float a = std::max(bond.area, 1e-6f);
                glm::vec3 n = bond.normal;
                if (!(glm::dot(n, n) > 1e-12f)) n = f.chunks[other].centre - f.chunks[c].centre;
                if (bond.a != c) n = -n; // from this body's piece towards the other's
                p.bonds.push_back(k);
                p.centre += bond.centre * a;
                p.normal += glm::normalize(n) * a;
                p.area += a;
                p.tension = std::max(p.tension, f.materials[f.chunks[c].material].limits.tension);
            }
        }
    // One hinge between any two parts of the beam, never a ring of them: pieces joined round a loop by hinges about
    // different axes lock against each other and the solver shook the whole beam (cloud test, irregular pieces). The
    // widest joins go first; every fixed piece counts as one (the ground).
    const size_t ground = o.bodies.size();
    std::vector<size_t> root(ground + 1);
    for (size_t i = 0; i <= ground; ++i) root[i] = o.bodies[std::min(i, ground - 1)].fixed && i < ground ? ground : i;
    auto find = [&](size_t i) {
        while (root[i] != i) i = root[i] = root[root[i]];
        return i;
    };
    auto join = [&](size_t i, size_t j) {
        i = find(i);
        j = find(j);
        if (i == j) return false;
        root[i] = j;
        return true;
    };
    auto indexOf = [&](RigidWorld::BodyId b) {
        if (b == RigidWorld::kNoBody) return ground;
        for (size_t i = 0; i < o.bodies.size(); ++i)
            if (o.bodies[i].body == b) return i;
        return ground;
    };
    for (const Object::Hinge& h : o.hinges) join(indexOf(h.a), indexOf(h.b));
    std::vector<std::pair<size_t, size_t>> order;
    order.reserve(pairs.size());
    for (const auto& [ij, p] : pairs) order.push_back(ij);
    std::sort(order.begin(), order.end(), [&](const auto& x, const auto& y) { return pairs[x].area > pairs[y].area; });
    const Options& op = o.options;
    for (const auto& ij : order) {
        Pair& p = pairs[ij];
        const size_t bi = ij.first, bj = ij.second;
        if (!join(bi, bj)) continue;
        float before = 0.0f;
        for (uint32_t k : p.bonds)
            if (auto b = o.bentBefore.find(k); b != o.bentBefore.end()) before = std::max(before, b->second);
        if (before >= op.bendGive) continue; // it gave already
        const glm::mat4 toWorld = m_world.transform(o.bodies[bi].body);
        const glm::vec3 centre = glm::vec3(toWorld * glm::vec4(p.centre / p.area, 1.0f));
        const glm::vec3 along = glm::mat3(toWorld) * (glm::length(p.normal) > 1e-9f ? glm::normalize(p.normal) : glm::vec3(0.0f, 1.0f, 0.0f));
        // Across the beam and across the push; the weight's push is down.
        glm::vec3 axis(0.0f);
        for (const glm::vec3& d : { push, glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f) }) {
            if (!(glm::length(d) > 1e-6f)) continue;
            axis = glm::cross(along, glm::normalize(d));
            if (glm::length(axis) > 0.2f) break;
        }
        if (!(glm::length(axis) > 1e-6f)) continue;
        const float side = std::sqrt(p.area);
        // It turns about the face's edge on the side it is pushed to (a beam pushed down folds about its underside
        // and opens at the top), so the two pieces swing apart instead of into each other.
        const glm::vec3 across = glm::normalize(glm::cross(glm::normalize(axis), along));
        const glm::vec3 pushed = glm::length(push) > 1e-6f ? push : glm::vec3(0.0f, -1.0f, 0.0f);
        const glm::vec3 edge = centre + (glm::dot(across, pushed) >= 0.0f ? across : -across) * (0.5f * side);
        RigidWorld::JointDesc d;
        d.type = RigidWorld::JointType::Hinge;
        // A fixed piece is a static body: joined to it (not to the world), so the two can pass through each other too.
        d.a = o.bodies[bi].body;
        d.b = o.bodies[bj].body;
        d.anchor = edge;
        d.axis = glm::normalize(axis);
        d.limited = true;
        d.collide = false; // their faces meet at the bend: touching there they shook the beam (cloud test)
        // Bent steel stays bent: it turns only the way it was pushed, not back (a beam springing back through its own
        // fold flapped up and down for seconds, cloud test). The angle is a's against b: a's far side goes with the push
        // when a turns about the axis by the sign of (from the hinge to a) x push.
        const glm::vec3 aCentre = glm::vec3(m_world.transform(o.bodies[bi].body) * glm::vec4(o.fracture.centreOf(o.bodies[bi].chunks), 1.0f));
        const float way = glm::dot(glm::cross(aCentre - edge, pushed), d.axis) >= 0.0f ? 1.0f : -1.0f;
        const float room = std::min(179.0f, op.bendGive - before + 10.0f);
        d.min = way > 0.0f ? 0.0f : -room;
        d.max = way > 0.0f ? room : 0.0f;
        d.friction = p.tension * o.strengthScale * op.bendSection * side * side * side * 0.25f;
        if (const RigidWorld::JointId j = m_world.addJoint(d)) o.hinges.push_back({ j, std::move(p.bonds), before, 0.0f, d.a, d.b });
    }
}

void RigidBreakables::checkHinges(Object& o) {
    for (auto it = o.hinges.begin(); it != o.hinges.end();) {
        if (!m_world.hasJoint(it->joint)) {
            // Its body went without a split (removed): what it held is gone too.
            for (uint32_t k : it->bonds) o.bentBefore[k] = it->before + std::abs(it->last);
            it = o.hinges.erase(it);
            continue;
        }
        it->last = m_world.jointValue(it->joint);
        if (it->before + std::abs(it->last) < o.options.bendGive) {
            ++it;
            continue;
        }
        // Bent too far: it gives, and the beam is in two.
        m_world.removeJoint(it->joint);
        o.gaveBonds.insert(o.gaveBonds.end(), it->bonds.begin(), it->bonds.end());
        ++o.gave;
        o.stressDirty = true;
        it = o.hinges.erase(it);
    }
}

RigidBreakables::Bends RigidBreakables::bends(ObjectId object) const {
    Bends out;
    auto it = m_objects.find(object);
    if (it == m_objects.end()) return out;
    const Object& o = it->second;
    out.holding = o.hinges.size();
    out.gave = o.gave;
    for (const Object::Hinge& h : o.hinges) out.most = std::max(out.most, h.before + std::abs(h.last));
    for (const auto& [k, deg] : o.bentBefore) out.most = std::max(out.most, std::min(deg, o.options.bendGive));
    return out;
}

bool RigidBreakables::split(ObjectId id, Object& o, size_t index, const glm::vec3& hitWorld, const glm::vec3& kick, float hitSpeedHere) {
    KHY_PROFILE_SCOPE("Breakables.split");
    const Piece old = o.bodies[index];
    burst(o, old.chunks);
    prepareHulls(o, old.chunks); // pieces cut just now (Options::fracture) have none yet
    std::vector<std::vector<uint32_t>> groups = o.fracture.islands(old.chunks);
    if (groups.size() < 2) return false;
    // Each group starts where its part of the body was, moving as that part moved.
    const glm::vec3 pos = m_world.position(old.body);
    const glm::quat rot = m_world.rotation(old.body);
    const glm::vec3 spin = m_world.angularVelocity(old.body);
    const glm::mat4 toWorld = m_world.transform(old.body);
    std::vector<glm::vec3> vel(groups.size());
    for (size_t g = 0; g < groups.size(); ++g)
        vel[g] = m_world.pointVelocity(old.body, glm::vec3(toWorld * glm::vec4(o.fracture.centreOf(groups[g]), 1.0f)));
    m_owner.erase(old.body);
    m_world.removeWithoutWaking(old.body); // its pieces take its place
    if (countsAsDebris(old) && m_debris) --m_debris;
    o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(index));
    // The group whose centre is nearest the hit took it: give it its share. Steel (Material::bend) held by the world
    // can't move, so the nearest part of it that can takes the push (a beam hit by its post bends away from the post,
    // task 27); other materials keep the old way (what the hit knocked loose round a wall's foot stays put).
    auto bends = [&](const std::vector<uint32_t>& group) {
        const uint8_t mat = o.fracture.chunks[group.front()].material;
        return mat < o.fracture.materials.size() && o.fracture.materials[mat].bend > 0.0f;
    };
    size_t struck = 0;
    float best = 1e30f;
    for (size_t g = 0; g < groups.size(); ++g) {
        const bool stuck = bends(groups[g]) && isFixed(o, groups[g]);
        const float d = glm::length(glm::vec3(toWorld * glm::vec4(o.fracture.centreOf(groups[g]), 1.0f)) - hitWorld) + (stuck ? 1e6f : 0.0f);
        if (d < best) {
            best = d;
            struck = g;
        }
    }
    const size_t firstNew = o.bodies.size();
    for (size_t g = 0; g < groups.size(); ++g) {
        const bool fixed = isFixed(o, groups[g]);
        const BodyId b = makeBody(o, groups[g], pos, rot, fixed ? glm::vec3(0.0f) : vel[g], fixed ? glm::vec3(0.0f) : spin, fixed);
        if (b == RigidWorld::kNoBody) continue; // the world is full: those pieces are gone
        if (g == struck && glm::length(kick) > 0.0f && !fixed) {
            // No faster than what hit it: the pieces are pushed along, not shot off.
            const float most = m_world.mass(b) * hitSpeedHere;
            const float k = glm::length(kick);
            // Steel bending (Material::bend) bends where it was hit, so the hit lands right by the bend: pushed there, the
            // part would only slide on its hinge. The blow goes through the whole member, so it is pushed at its middle.
            const glm::vec3 at = bends(groups[g]) ? glm::vec3(toWorld * glm::vec4(o.fracture.centreOf(groups[g]), 1.0f)) : hitWorld;
            m_world.addImpulse(b, k > most ? kick * (most / k) : kick, at);
        }
        if (groups[g].size() == 1 && !fixed) ++m_debris;
        o.bodies.push_back({ b, std::move(groups[g]), m_time, fixed });
        o.bodies.back().rubble = m_world.isDebris(b);
        m_owner[b] = id;
    }
    reindex(o);
    hangLaminated(o, firstNew);
    bendHinges(o, firstNew, kick);
    // Row 28: what came loose, for its sound (only when something listens: AudioModule's collectBreaks).
    if (g_collectBreaks) {
        Break br;
        br.point = hitWorld;
        br.audioMaterial = o.options.material;
        float biggest = -1.0f;
        for (size_t i = firstNew; i < o.bodies.size(); ++i) {
            const Piece& p = o.bodies[i];
            if (p.fixed || p.chunks.empty() || !m_world.exists(p.body)) continue;
            const float m = m_world.mass(p.body);
            br.mass += m;
            ++br.pieces;
            if (m > biggest) {
                biggest = m;
                const uint8_t mat = o.fracture.chunks[p.chunks.front()].material;
                br.material = mat < o.fracture.materials.size() ? o.fracture.materials[mat].name : std::string();
            }
        }
        if (br.pieces > 0) addBreak(std::move(br));
    }
    ++o.version;
    ++m_splitsLastStep;
    o.stressDirty = true;
    return true;
}

void RigidBreakables::guardBody(BodyId body, float minImpulse) {
    if (minImpulse > 0.0f && body != RigidWorld::kNoBody)
        m_guarded[body] = minImpulse;
    else
        m_guarded.erase(body);
}

void RigidBreakables::protectBody(BodyId body, bool on) {
    if (on && body != RigidWorld::kNoBody)
        m_protected.insert(body);
    else
        m_protected.erase(body);
}

namespace {
// KHY_BLAST_LOG=1: each blast, what it broke, and each step that took from what still stands (replays compared line by line).
bool blastLog() {
    static const bool on = khy::dev::env("KHY_BLAST_LOG") != nullptr;
    return on;
}
// The volume of every chunk still held fixed (what a meter of damage reads).
template <class Objects> double standingVolume(const Objects& objects) {
    double standing = 0.0;
    for (const auto& [id, o] : objects)
        for (uint32_t c = 0; c < o.bodyOfChunk.size() && c < o.fracture.chunks.size(); ++c)
            if (o.bodyOfChunk[c] >= 0 && o.bodies[size_t(o.bodyOfChunk[c])].fixed) standing += double(o.fracture.chunks[c].volume);
    return standing;
}
} // namespace

void RigidBreakables::step(float dt, const std::vector<RigidWorld::Contact>& contacts) {
    KHY_PROFILE_SCOPE("RigidBreakables.step");
    static const uint32_t zHits = Profiler::get().intern("Scripts.breakables.hits");
    static const uint32_t zLanding = Profiler::get().intern("Scripts.breakables.landing");
    static const uint32_t zSettle = Profiler::get().intern("Scripts.breakables.settle");
    static const uint32_t zRest = Profiler::get().intern("Scripts.breakables.rest");
    static const uint32_t zRubble = Profiler::get().intern("Scripts.breakables.rubble");
    static const uint32_t zFallen = Profiler::get().intern("Scripts.breakables.fallen");
    static const uint32_t zStress = Profiler::get().intern("Scripts.breakables.stress");
    static const uint32_t zDebris = Profiler::get().intern("Scripts.breakables.debris");
    RigidStepLaps laps;
    const double standingBefore = blastLog() ? standingVolume(m_objects) : 0.0;
    for (auto g = m_guarded.begin(); g != m_guarded.end();) // a guarded body that went (split, taken) keeps no guard
        g = m_world.exists(g->first) ? std::next(g) : m_guarded.erase(g);
    for (auto p = m_protected.begin(); p != m_protected.end();)
        p = m_world.exists(*p) ? std::next(p) : m_protected.erase(p);
    m_time += double(dt);
    m_splitsLastStep = 0;
    m_fractures = 0;
    m_fractureMs = 0.0;
    for (auto& [id, o] : m_objects) o.age += dt;
    // Hits: each contact damages the bonds near it, on whichever side is ours.
    struct Hit {
        ObjectId object;
        BodyId body;
        glm::vec3 point, push;
        float speed;
    };
    std::vector<Hit> hits;
    // Moving bodies that broke what they hit: through it, not bounced off it.
    struct Through {
        BodyId body;
        glm::vec3 dir;
        float speed;
    };
    std::vector<Through> through;
    for (const RigidWorld::Contact& c : contacts) {
        for (int side = 0; side < 2; ++side) {
            BodyId mine = side == 0 ? c.a : c.b;
            const BodyId other = side == 0 ? c.b : c.a;
            const auto own = m_owner.find(mine);
            if (own == m_owner.end() || (!m_protected.empty() && m_protected.count(mine))) continue;
            const ObjectId ownId = own->second; // m_owner changes when a hit cuts the body (fractureBody)
            Object& o = m_objects.at(ownId);
            if (o.age < o.options.armAfterSeconds || o.frozen()) continue;
            // A piece of its own leaving in a burst (burstHold: a hammer's break-out, a charge's core) rubs the rim
            // of the hole it leaves, kept going: that is not a blow. Counted as one, it broke the rim's bonds and
            // half a wall panel fell out round a 0.6 m hole (2026-11-25, crackHit).
            // The same for the crumbs such a piece broke into in the air (ScriptBreakables::crumble: a new object made
            // from it, passOnBurst): their blows on the rim freed half a concrete panel (PC b39, destruction demo).
            // A part let go whole (releasePart) rubbing what it was bonded to is no blow to either side (releaseQuiet); the
            // rub is noted, so it stays quiet while it goes on (releaseQuietMax).
            if (other != RigidWorld::kNoBody && m_owner.count(other) && m_owner.at(other) == ownId) {
                bool whole = false;
                for (Bursting& u : m_bursting)
                    if (u.whole && (u.body == mine || u.body == other)) {
                        u.touched = m_time;
                        whole = true;
                    }
                if (whole) continue;
            }
            if (other != RigidWorld::kNoBody && m_owner.count(other) &&
                (m_owner.at(other) == ownId || (m_objects.count(m_owner.at(other)) && m_objects.at(m_owner.at(other)).from == ownId)) &&
                std::any_of(m_bursting.begin(), m_bursting.end(), [other](const Bursting& u) { return u.body == other; }))
                continue;
            if (c.speed < o.options.minHitSpeed) continue; // settling, not a hit (Options::minHitSpeed)
            const float m1 = m_world.mass(mine);
            const float m2 = other == RigidWorld::kNoBody ? 0.0f : m_world.mass(other);
            // The impulse it took: approach speed times the reduced mass (static = immovable;
            // a structure standing fixed takes the whole of what hits it).
            const float reduced = m1 > 0.0f && m2 > 0.0f ? m1 * m2 / std::max(m1 + m2, 1e-6f) : std::max(m1, m2);
            const float impulse = c.speed * reduced;
            float least = o.options.minImpulse;
            if (!m_guarded.empty()) { // guardBody: a carried piece and what it bumps
                if (const auto g = m_guarded.find(mine); g != m_guarded.end()) least = std::max(least, g->second);
                if (const auto g = m_guarded.find(other); g != m_guarded.end()) least = std::max(least, g->second);
            }
            if (impulse < least) continue;
            const glm::mat4 inv = glm::inverse(m_world.transform(mine));
            const glm::vec3 local = glm::vec3(inv * glm::vec4(c.point, 1.0f));
            int index = -1;
            for (size_t b = 0; b < o.bodies.size(); ++b)
                if (o.bodies[b].body == mine) index = int(b);
            if (index < 0) continue;
            // Real fracture: a hard hit first cuts the pieces round it (Options::fracture).
            const Options::Fracture& fr = o.options.fracture;
            const bool foreign = m2 > 0.0f && m_owner.find(other) == m_owner.end();
            float reachNow = o.radius, crater = 0.0f;
            if (fr.enabled && m_fractures < fr.perStep && (foreign ? fr.contacts : fr.landing)) {
                Stopwatch fw;
                const glm::vec3 into = side == 0 ? -c.normal : c.normal;
                if (fractureBody(ownId, o, size_t(index), local, glm::mat3(inv) * into, impulse, c.speed, 0.0f, 0.0f,
                                 foreign ? fr.hitterYoung : fr.young, &crater)) {
                    if (size_t(index) >= o.bodies.size()) continue;
                    mine = o.bodies[size_t(index)].body;
                    reachNow = std::min(reachNow, crater * fr.craterDamage);
                }
                m_fractureMs += fw.ms();
            }
            if (o.fracture.damage(local, impulse, reachNow, o.bodies[size_t(index)].chunks) == 0) continue;
            if (blastLog()) {
                const auto hitter = m_owner.find(other);
                double age = -1.0;
                if (hitter != m_owner.end() && m_objects.count(hitter->second))
                    for (const Piece& p : m_objects.at(hitter->second).bodies)
                        if (p.body == other) age = m_time - p.born;
                log::get("Breakables")->info("hit at {:.3f} s: {:.2f} m/s, impulse {:.0f}, on a {} piece of {} kg by a {} of {} kg{}", m_time, c.speed, impulse,
                                             o.bodies[size_t(index)].fixed ? "fixed" : "loose", m1, hitter == m_owner.end() ? "body" : "piece", m2,
                                             age >= 0.0 ? fmt::format(" ({:.1f} s old, {})", age, m_world.isActive(other) ? "awake" : "asleep") : std::string());
            }
            // Jolt's normal points from a to b: b was pushed along it, a against it.
            // Only something moving into it (not the ground it lands on) kicks the pieces it struck.
            const glm::vec3 dir = side == 0 ? -c.normal : c.normal;
            hits.push_back({ ownId, mine, c.point, m2 > 0.0f ? dir * impulse * o.options.kick : glm::vec3(0.0f), c.speed });
            if (m2 > 0.0f && o.options.breakThrough > 0.0f && m_owner.find(other) == m_owner.end()) {
                bool seen = false;
                for (Through& t : through)
                    if (t.body == other) {
                        seen = true;
                        if (c.speed * o.options.breakThrough > t.speed) t = { other, dir, c.speed * o.options.breakThrough };
                    }
                if (!seen) through.push_back({ other, dir, c.speed * o.options.breakThrough });
            }
        }
    }
    for (const Hit& h : hits) {
        auto it = m_objects.find(h.object);
        if (it == m_objects.end()) continue;
        Object& o = it->second;
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == h.body) {
                split(h.object, o, b, h.point, h.push, h.speed);
                break;
            }
    }
    const double standingAfterHits = blastLog() ? standingVolume(m_objects) : 0.0;
    laps.lap(zHits);
    // Burst pieces (blast() with a dir): kept going their way for burstHold s, whatever they rub on.
    for (size_t k = 0; k < m_bursting.size();) {
        Bursting& u = m_bursting[k];
        u.left -= dt;
        u.quiet -= dt;
        // a part let go whole that still rubs its object stays quiet (left counts down from 0: -left is its age)
        // (or, as the rub is seen only when its contact is added, while it is still near where it was let go)
        if (u.whole && u.quiet <= 0.0f && -u.left < releaseQuietMax && m_owner.count(u.body) &&
            (m_time - u.touched < 0.1 || glm::length(glm::vec3(m_world.transform(u.body)[3]) - u.from) < releaseQuietReach))
            u.quiet = 1e-3f;
        if ((u.left <= 0.0f && u.quiet <= 0.0f) || m_owner.find(u.body) == m_owner.end()) {
            m_bursting[k] = m_bursting.back();
            m_bursting.pop_back();
            continue;
        }
        if (u.left <= 0.0f) { // pushed long enough: only kept from hitting its own object
            ++k;
            continue;
        }
        const glm::vec3 v = m_world.velocity(u.body);
        const float along = glm::dot(v, u.dir);
        if (along < u.speed) m_world.setVelocity(u.body, v + u.dir * (u.speed - along));
        ++k;
    }
    for (const Through& t : through) {
        const glm::vec3 v = m_world.velocity(t.body);
        const float along = glm::dot(v, t.dir);
        if (along < t.speed) m_world.setVelocity(t.body, v + t.dir * (t.speed - along));
    }
    // Landing: a heavy falling part stopped hard breaks up where it lands.
    for (auto& [id, o] : m_objects)
        if (o.options.landingCrush > 0.0f && !o.frozen() && o.age >= o.options.armAfterSeconds) crushOnLanding(id, o);
    // Bent steel: a place bent past Options::bendGive gives.
    for (auto& [id, o] : m_objects)
        if (!o.hinges.empty()) checkHinges(o);
    laps.lap(zLanding);
    settle(dt);
    laps.lap(zSettle);
    restPieces(dt);
    laps.lap(zRest);
    solidifyRubble(dt);
    laps.lap(zRubble);
    wakeHanging();
    removeFallen();
    laps.lap(zFallen);
    const double standingBeforeStress = blastLog() ? standingVolume(m_objects) : 0.0;
    // Weight: what still stands carries what is on it.
    m_stressBreaks = 0;
    m_stressIterations = 0;
    Stopwatch sw;
    gatherLoads(dt);
    {
        // Taking turns: start after the object that went first last step, so a big one can't keep the rest waiting.
        size_t work = stressWorkPerStep > 0 ? stressWorkPerStep : std::numeric_limits<size_t>::max();
        // G1019: a structure coming down gets more of a step (stressBurst), only while one is.
        if (work != std::numeric_limits<size_t>::max() && m_burstUntil >= m_time && weightFast())
            work = size_t(double(work) * double(std::clamp(stressBurst, 1.0f, 16.0f)));
        auto first = m_objects.upper_bound(m_stressTurn);
        if (first == m_objects.end()) first = m_objects.begin();
        bool turnTaken = false;
        auto solveFrom = [&](auto from, auto to) {
            for (auto it = from; it != to; ++it) {
                auto& [id, o] = *it;
                if (!o.options.structural || o.frozen() || o.age < o.options.armAfterSeconds) continue;
                const size_t used = stepStress(id, o, work);
                if (used > 0 && !turnTaken) {
                    m_stressTurn = id;
                    turnTaken = true;
                }
                work -= std::min(work, used);
            }
        };
        solveFrom(first, m_objects.end());
        solveFrom(m_objects.begin(), first);
    }
    m_stressMs = sw.ms();
    laps.lap(zStress);
    if (blastLog()) {
        const double standingNow = standingVolume(m_objects);
        if (standingNow < standingBefore - 1e-6)
            log::get("Breakables")->info("step at {:.3f} s took {:.4f} m^3: {} contact hit(s) {:.4f}, settling {:.4f}, {} bond(s) under weight {:.4f}; {:.4f} m^3 standing", m_time,
                                         standingBefore - standingNow, hits.size(), standingBefore - standingAfterHits, standingAfterHits - standingBeforeStress,
                                         m_stressBreaks, standingBeforeStress - standingNow, standingNow);
    }
    flushJointEvents();
    trimDebris();
    findDebrisHits();
    laps.lap(zDebris);
}

bool RigidBreakables::sustainedLoadsOn() const {
    static const bool off = [] {
        const char* v = std::getenv("KHY_CONTACT_LOADS");
        return v && v[0] == '0';
    }();
    return sustainedLoadMass > 0.0f && !off;
}

void RigidBreakables::gatherLoads(float dt) {
    KHY_PROFILE_SCOPE("RigidBreakables.loads");
    m_loadsNow = 0;
    m_loadMost = 0.0f;
    if (!sustainedLoadsOn()) return;
    m_world.setLoadMinMass(sustainedLoadMass);
    // What the world reports now, by object and weight-solve node, turned into the object's space (its fixed pieces
    // never turn, so their frame is the solver's). Each push goes to the piece's chunk nearest where it touches.
    std::map<ObjectId, std::vector<glm::vec3>> target;
    size_t touches = 0;
    for (const RigidWorld::ContactLoad& l : m_world.contactLoads()) {
        const auto own = m_owner.find(l.body);
        if (own == m_owner.end()) continue;
        const auto it = m_objects.find(own->second);
        if (it == m_objects.end()) continue;
        Object& o = it->second;
        if (!o.options.structural || o.frozen() || o.age < o.options.armAfterSeconds) continue;
        const Piece* piece = nullptr;
        for (const Piece& p : o.bodies)
            if (p.body == l.body && p.fixed) piece = &p;
        if (!piece || piece->chunks.empty()) continue;
        const glm::mat4 inv = glm::inverse(m_world.transform(l.body));
        const glm::vec3 local = glm::vec3(inv * glm::vec4(l.point, 1.0f));
        uint32_t nearest = piece->chunks.front();
        float best = std::numeric_limits<float>::max();
        for (uint32_t c : piece->chunks) {
            const glm::vec3 d = o.fracture.chunks[c].centre - local;
            if (glm::dot(d, d) < best) {
                best = glm::dot(d, d);
                nearest = c;
            }
        }
        const bool cut = o.fracture.chunks.size() > o.roots;
        const uint32_t node = cut ? o.rootOf[nearest] : nearest;
        std::vector<glm::vec3>& t = target[own->second];
        if (t.empty()) t.assign(o.stress.nodes.size(), glm::vec3(0.0f));
        if (node < t.size()) t[node] += glm::mat3(inv) * l.force;
        ++touches;
    }
    const float ease = sustainedLoadEase > 0.0f ? std::min(1.0f, dt / sustainedLoadEase) : 1.0f;
    for (auto& [id, o] : m_objects) {
        if (!o.options.structural) continue;
        const auto t = target.find(id);
        if (t == target.end() && o.stress.loads.empty()) continue;
        std::vector<glm::vec3>& now = o.stress.loads;
        const size_t n = o.stress.nodes.size();
        now.resize(n, glm::vec3(0.0f));
        o.loadsSolved.resize(n, glm::vec3(0.0f));
        float changed = 0.0f;
        bool any = false;
        for (size_t i = 0; i < n; ++i) {
            const glm::vec3 want = t != target.end() && i < t->second.size() ? t->second[i] : glm::vec3(0.0f);
            now[i] += (want - now[i]) * ease;
            if (glm::dot(now[i], now[i]) < 1.0f) now[i] = glm::vec3(0.0f); // under 1 N: gone
            const float size = glm::length(now[i]);
            if (size > 0.0f) {
                any = true;
                ++m_loadsNow;
                m_loadMost = std::max(m_loadMost, size);
            }
            changed = std::max(changed, glm::length(now[i] - o.loadsSolved[i]));
        }
        // A solve under way keeps the loads it started with (StressSolver::loadsChanged): the next one takes these.
        if (changed > sustainedLoadStep && !o.stressPending) {
            o.loadsSolved = now;
            o.stress.loadsChanged();
            o.stressPending = true;
            o.stressHeldAt = SIZE_MAX; // asleep (sleep()): a new push wakes it
        }
        if (!any && !o.stressPending) { // nothing on it any more, and the last solve had that too
            now.clear();
            o.loadsSolved.clear();
        }
    }
    if (blastLog() && m_loadsNow > 0 && m_time - m_loadLogAt >= 1.0) {
        m_loadLogAt = m_time;
        log::get("Breakables")->info("steady loads at {:.3f} s: {} piece(s) pushed by {} touch(es), the most {:.1f} kN", m_time, m_loadsNow, touches, m_loadMost / 1000.0f);
    }
}

std::vector<RigidBreakables::Flying> RigidBreakables::flying(float minSpeed, bool resting) const {
    std::vector<Flying> out;
    for (const auto& [id, o] : m_objects)
        for (const Piece& p : o.bodies) {
            if (p.fixed || (p.still && !resting)) continue;
            const glm::vec3 v = m_world.velocity(p.body);
            if (!resting && glm::dot(v, v) <= minSpeed * minSpeed) continue;
            Flying f;
            f.body = p.body;
            f.object = id;
            f.point = glm::vec3(m_world.transform(p.body) * glm::vec4(o.fracture.centreOf(p.chunks), 1.0f));
            f.velocity = v;
            f.mass = m_world.mass(p.body);
            f.radius = std::cbrt(3.0f * o.fracture.volumeOf(p.chunks) / (4.0f * 3.14159265f));
            out.push_back(f);
        }
    return out;
}

void RigidBreakables::findDebrisHits() {
    KHY_PROFILE_SCOPE("RigidBreakables.findDebrisHits");
    if (!(hitSpeed > 0.0f)) return;
    const std::vector<RigidWorld::CharacterId> people = m_world.characterIds();
    if (people.empty()) return;
    // Forget old hits, so the map stays small.
    for (auto it = m_hitAt.begin(); it != m_hitAt.end();)
        it = m_time - it->second > double(hitAgain) ? m_hitAt.erase(it) : std::next(it);
    const std::vector<Flying> fast = flying(hitSpeed);
    if (fast.empty()) return;
    for (const RigidWorld::CharacterId c : people) {
        const glm::vec3 feet = m_world.characterPosition(c);
        const float r = m_world.characterRadius(c), h = m_world.characterHeight(c);
        const glm::vec3 lo = feet + glm::vec3(0.0f, r, 0.0f), hi = feet + glm::vec3(0.0f, std::max(r, h - r), 0.0f);
        const glm::vec3 cv = m_world.characterVelocity(c);
        for (const Flying& f : fast) {
            // Nearest point of the capsule's middle line to the piece.
            const float t = std::clamp((f.point.y - lo.y) / std::max(hi.y - lo.y, 1e-4f), 0.0f, 1.0f);
            const glm::vec3 axis = lo + (hi - lo) * t;
            const glm::vec3 off = axis - f.point;
            if (glm::dot(off, off) > (r + f.radius) * (r + f.radius)) continue;
            const glm::vec3 rel = f.velocity - cv;
            const float speed = glm::length(rel);
            if (speed < hitSpeed || glm::dot(rel, off) <= 0.0f) continue; // too slow, or going away from them
            const float energy = 0.5f * f.mass * speed * speed;
            if (energy < hitEnergy) continue;
            const uint64_t key = (uint64_t(f.body) << 32) | c;
            if (m_hitAt.count(key)) continue;
            m_hitAt[key] = m_time;
            m_debrisHits.push_back({ c, f.body, f.object, f.point, rel, f.mass, energy });
        }
    }
    if (m_debrisHits.size() > 256) m_debrisHits.erase(m_debrisHits.begin(), m_debrisHits.end() - 256); // nobody takes them
}

void RigidBreakables::settle(float dt) {
    KHY_PROFILE_SCOPE("RigidBreakables.settle");
    // The loose pieces' mass-weighted speed (sqrt(2 x kinetic energy / mass)):
    // a pile that has come down shakes and creeps on the spot for ever at a
    // few cm a second (that never drops to Jolt's own sleep threshold);
    // something still coming down or flying is far faster. Objects with
    // settling off don't count and aren't touched.
    double energy = 0.0, mass = 0.0;
    float after = 0.0f, below = 0.0f, flying = 0.0f;
    float calmAfter = 0.0f, calmSpeed = 0.0f, damping = 0.0f, most = 0.0f;
    size_t awake = 0;
    for (auto& [id, o] : m_objects) {
        const Options& op = o.options;
        if (op.settleAfter <= 0.0f || o.frozen()) continue;
        after = std::max(after, op.settleAfter);
        below = std::max(below, op.settleSpeed);
        flying = std::max(flying, op.settleFlying);
        if (op.settleCalm > 0.0f) {
            calmAfter = calmAfter > 0.0f ? std::min(calmAfter, op.settleCalm) : op.settleCalm;
            calmSpeed = std::max(calmSpeed, op.settleCalmSpeed);
            damping = std::max(damping, op.settleDamping);
        }
        if (op.settleMax > 0.0f) most = most > 0.0f ? std::min(most, op.settleMax) : op.settleMax;
        for (const Piece& p : o.bodies) {
            if (p.fixed || !m_world.isActive(p.body)) continue;
            ++awake;
            const float m = m_world.mass(p.body), v = glm::length(m_world.velocity(p.body));
            energy += 0.5 * double(m) * double(v) * double(v);
            mass += double(m);
        }
    }
    const float speed = mass > 0.0 ? float(std::sqrt(2.0 * energy / mass)) : 0.0f;
    m_settleSpeedNow = speed;
    // Something just broke (a new piece starts at rest, maybe in mid-air): wait again.
    const bool broke = m_splitsLastStep > 0 || m_stressBreaks > 0;
    m_sinceBreak = broke ? 0.0f : m_sinceBreak + dt;
    if (!awake) { // all at rest: the clocks start when something wakes
        m_settled = m_calming = m_down = 0.0f;
        return;
    }
    // The heap is down once its speed has dropped under settleCalmSpeed;
    // anything that throws it about again (a blast, a ball) starts this again.
    m_down = calmSpeed > 0.0f && speed < calmSpeed ? m_down + dt : 0.0f;
    // Just after a settle, what stayed awake (sliding, falling off) lands
    // and wakes a few neighbours: they were at rest a moment ago, so they
    // get half the waits.
    m_sinceSettle += dt;
    const float again = m_sinceSettle < 5.0f ? 0.5f : 1.0f;
    // Something under it or beside it (2 cm round its box, 3 cm below): a piece with nothing near is in the air, slow
    // only at the top of its flight, and put to sleep there it hung in mid-air for good (a 5 cm bit of gravel at
    // 1.1 m over the street, Demolition.TheJackhammerBreaksEveryStoneItSitsOn in an optimised build).
    auto resting = [&](const Object& o, const Piece& p) {
        if (supportedSleep) return supported(o, p); // G298: under it, not beside it
        const glm::mat4 m = m_world.transform(p.body);
        glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
        for (uint32_t c : p.chunks)
            for (const glm::vec3& q : o.fracture.chunks[c].hull) {
                const glm::vec3 w = glm::vec3(m * glm::vec4(q, 1.0f));
                lo = glm::min(lo, w); hi = glm::max(hi, w);
            }
        if (lo.x > hi.x) return true; // no shape to ask about
        const BodyId body = p.body;
        std::vector<RigidWorld::BodyBox> near;
        m_world.bodiesInBox(lo - glm::vec3(0.02f, 0.03f, 0.02f), hi + glm::vec3(0.02f), near, true);
        for (const RigidWorld::BodyBox& b : near)
            if (b.id != body) return true;
        // A level's triangle mesh is no box to that question: a ray straight down from its middle, past its bottom.
        const glm::vec3 mid = (lo + hi) * 0.5f;
        const RigidWorld::RayHit down = m_world.raycastWithDebris(mid, glm::vec3(0.0f, -1.0f, 0.0f), (hi.y - lo.y) * 0.5f + 0.05f,
                                                                  [body](BodyId other, RigidWorld::Motion) { return other != body; });
        return down.hit;
    };
    auto sleepAll = [&](float slowerThan) {
        // All of it to sleep at once (one awake piece would wake its neighbours),
        // all but what is still sliding or falling off the heap: that lands
        // and wakes only what it hits.
        glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
        std::unordered_set<BodyId> ours;
        for (auto& [id, o] : m_objects) {
            for (const Piece& p : o.bodies) ours.insert(p.body);
            if (o.options.settleAfter <= 0.0f || o.frozen()) continue;
            for (const Piece& p : o.bodies)
                if (!p.fixed && m_world.isActive(p.body) && glm::length(m_world.velocity(p.body)) <= slowerThan && resting(o, p)) {
                    m_world.sleep(p.body);
                    const glm::vec3 at = glm::vec3(m_world.transform(p.body)[3]);
                    lo = glm::min(lo, at); hi = glm::max(hi, at);
                }
        }
        // What lies on the heap and is not ours (a plank, a barrel, a crate) sleeps with it when it is as slow.
        // Left awake it creeps on the spot for ever and wakes every piece it touches on the next step (CB
        // 2026-12-01 on the PC: 2-3 barrels and 4 long planks at 0.005-0.09 m/s kept 115 pieces awake for good).
        // Anything that hits it or the heap wakes it again like any sleeper.
        if (settleWhatLiesOnIt && lo.x <= hi.x) {
            std::vector<RigidWorld::BodyBox> near;
            m_world.bodiesInBox(lo - glm::vec3(1.0f), hi + glm::vec3(1.0f), near, true);
            auto reach = [](const RigidWorld::BodyBox& b, glm::vec3& bLo, glm::vec3& bHi) { // its box in the world, 2 cm wider
                const glm::mat3 r = glm::mat3_cast(b.rotation);
                const glm::vec3 e = glm::abs(r[0]) * b.halfExtents.x + glm::abs(r[1]) * b.halfExtents.y + glm::abs(r[2]) * b.halfExtents.z + glm::vec3(0.02f);
                bLo = b.center - e; bHi = b.center + e;
            };
            // The sleepers so far: our pieces. A thing touching a sleeper joins them, and so does a thing lying on
            // that thing (a barrel on a plank on the heap), until nothing more joins.
            std::vector<size_t> asleep, waiting;
            for (size_t i = 0; i < near.size(); ++i) {
                const RigidWorld::BodyBox& b = near[i];
                if (ours.count(b.id)) {
                    if (!m_world.isActive(b.id)) asleep.push_back(i);
                } else if (b.motion == RigidWorld::Motion::Dynamic && m_world.isActive(b.id) && glm::length(b.velocity) <= slowerThan &&
                           glm::length(b.angularVelocity) <= 1.0f) {
                    waiting.push_back(i);
                }
            }
            for (bool joined = true; joined && !waiting.empty();) {
                joined = false;
                for (size_t w = 0; w < waiting.size();) {
                    glm::vec3 bLo, bHi;
                    reach(near[waiting[w]], bLo, bHi);
                    bool touches = false;
                    for (size_t s : asleep) {
                        glm::vec3 pLo, pHi;
                        reach(near[s], pLo, pHi);
                        if (glm::any(glm::greaterThan(bLo, pHi)) || glm::any(glm::greaterThan(pLo, bHi))) continue;
                        touches = true;
                        break;
                    }
                    if (!touches) {
                        ++w;
                        continue;
                    }
                    m_world.sleep(near[waiting[w]].id);
                    ++m_neighboursSlept;
                    asleep.push_back(waiting[w]);
                    waiting[w] = waiting.back();
                    waiting.pop_back();
                    joined = true;
                }
            }
        }
        m_settled = m_calming = m_down = m_sinceSettle = 0.0f;
        ++m_settles;
    };
    // Rocking or chipping that never stops: settleMax after the heap came
    // down, what is slow sleeps anyway. Not in the half second after a break:
    // a piece that just came loose starts at rest, maybe in mid-air, and by
    // then it is falling faster than settleFlying.
    if (most > 0.0f && m_down >= most * again && m_sinceBreak >= 0.5f) {
        sleepAll(flying);
        ++m_forcedSettles;
        return;
    }
    // Calming: the heap has come down, but it may rock on the spot for ever
    // (heavy slabs on small lumps, each step's contacts putting back what
    // the last took out). Take the spin, the sideways and the upward speed
    // out of its loose pieces, gently at first; falling is left as it is so
    // a piece toppling off the heap still drops.
    if (calmAfter > 0.0f && m_down >= calmAfter * again) {
        m_calming += dt;
        const float k = damping * std::min(m_calming, 1.0f);
        const float keep = std::exp(-k * dt);
        for (auto& [id, o] : m_objects) {
            if (o.options.settleAfter <= 0.0f || o.options.settleCalm <= 0.0f || o.frozen()) continue;
            for (const Piece& p : o.bodies) {
                if (p.fixed || !m_world.isActive(p.body)) continue;
                const glm::vec3 v = m_world.velocity(p.body);
                // A piece really flying (thrown by a blast while the rest of the heap lies still) is not
                // rocking: it keeps its speed (Kees 2026-11-24, C4 pieces "stay static in place").
                if (glm::dot(v, v) > 9.0f * flying * flying) continue;
                m_world.setVelocity(p.body, glm::vec3(v.x * keep, v.y > 0.0f ? v.y * keep : v.y, v.z * keep));
                m_world.setAngularVelocity(p.body, m_world.angularVelocity(p.body) * keep);
            }
        }
    } else {
        m_calming = 0.0f;
    }
    // The heap as a whole slow for long enough: it sleeps (one piece
    // slipping down the side used to start the wait again for everything,
    // so a big heap waited for minutes).
    if (speed > below || broke) {
        m_settled = 0.0f;
        return;
    }
    m_settled += dt;
    if (m_settled < after * again) return;
    sleepAll(flying);
}

void RigidBreakables::restPieces(float dt) {
    KHY_PROFILE_SCOPE("RigidBreakables.restPieces");
    m_restsLastStep = 0;
    if (restAfter <= 0.0f) return;
    for (auto& [id, o] : m_objects) {
        if (o.frozen()) continue;
        for (Piece& p : o.bodies) {
            if (p.fixed || p.still || !m_world.isActive(p.body)) {
                p.slow = 0.0f;
                continue;
            }
            const bool slow = glm::length(m_world.velocity(p.body)) < restSpeed && glm::length(m_world.angularVelocity(p.body)) < 1.0f;
            p.slow = slow ? p.slow + dt : 0.0f;
            if (p.slow < restAfter) continue;
            m_world.setVelocity(p.body, glm::vec3(0.0f));
            m_world.setAngularVelocity(p.body, glm::vec3(0.0f));
            m_world.setMotion(p.body, RigidWorld::Motion::Kinematic);
            m_world.sleep(p.body);
            p.still = true;
            p.slow = 0.0f;
            ++m_restsLastStep;
        }
    }
}

size_t RigidBreakables::thaw(const glm::vec3& worldPoint, float radius) {
    KHY_PROFILE_SCOPE("RigidBreakables.thaw");
    size_t n = 0;
    for (auto& [id, o] : m_objects)
        for (Piece& p : o.bodies) {
            if (!p.still) continue;
            const glm::mat4 m = m_world.transform(p.body);
            bool near = false;
            for (uint32_t c : p.chunks)
                if (glm::length(glm::vec3(m * glm::vec4(o.fracture.chunks[c].centre, 1.0f)) - worldPoint) < radius) {
                    near = true;
                    break;
                }
            if (!near) continue;
            m_world.setMotion(p.body, RigidWorld::Motion::Dynamic);
            p.still = false;
            ++n;
        }
    return n;
}

size_t RigidBreakables::stillPieces() const {
    size_t n = 0;
    for (const auto& [id, o] : m_objects)
        for (const Piece& p : o.bodies) n += p.still ? 1 : 0;
    return n;
}

void RigidBreakables::solidifyRubble(float dt) {
    KHY_PROFILE_SCOPE("RigidBreakables.solidifyRubble");
    // Rubble that settled in a character (it passed through them while it fell) waits until they
    // step out: turning solid inside a capsule makes the character controller push out of it at
    // once and launches the player (Kees 2026-11-28, G148 note). Only pieces near a character are found.
    std::vector<RigidWorld::BodyBox> near;
    if (m_world.supports(RigidWorld::Feature::Characters))
        for (RigidWorld::CharacterId c : m_world.characterIds()) {
            const glm::vec3 feet = m_world.characterPosition(c);
            const float r = m_world.characterRadius(c) + 0.02f;
            m_world.bodiesInBox(feet - glm::vec3(r, 0.02f, r), feet + glm::vec3(r, m_world.characterHeight(c) + 0.02f, r), near, true);
        }
    std::unordered_set<BodyId> inCharacter;
    for (const RigidWorld::BodyBox& b : near) inCharacter.insert(b.id);
    for (auto& [id, o] : m_objects) {
        if (o.options.solidAfter < 0.0f) continue;
        for (Piece& p : o.bodies) {
            if (!p.rubble) continue;
            const bool slow = p.still || (glm::length(m_world.velocity(p.body)) < std::max(restSpeed, o.options.solidSpeed) &&
                                          glm::length(m_world.angularVelocity(p.body)) < 2.0f);
            p.lain = slow ? p.lain + dt : 0.0f;
            if (p.lain < o.options.solidAfter || inCharacter.count(p.body)) continue;
            p.rubble = false;
            // Its longest side: gravel stays walk-through.
            glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
            for (uint32_t c : p.chunks)
                for (const glm::vec3& v : o.fracture.chunks[c].hull) {
                    lo = glm::min(lo, v);
                    hi = glm::max(hi, v);
                }
            const glm::vec3 size = hi - lo;
            if (std::max({ size.x, size.y, size.z }) < o.options.solidMinSize) continue;
            m_world.setDebris(p.body, false);
            ++m_solidified;
        }
    }
}

// G298: something under the piece, not only beside it. A body near it whose top is under the piece's middle (what it
// lies on in a heap, a floor), or a ray straight down from its middle or from near its corners (a level's triangle mesh
// is no box). A wall it is pressed against reaches above its middle and has no ray under the piece: no support.
bool RigidBreakables::supported(const Object& o, const Piece& p) const {
    const glm::mat4 m = m_world.transform(p.body);
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (uint32_t c : p.chunks)
        for (const glm::vec3& q : o.fracture.chunks[c].hull) {
            const glm::vec3 w = glm::vec3(m * glm::vec4(q, 1.0f));
            lo = glm::min(lo, w); hi = glm::max(hi, w);
        }
    if (lo.x > hi.x) return true; // no shape to ask about
    const BodyId body = p.body;
    const float midY = (lo.y + hi.y) * 0.5f;
    std::vector<RigidWorld::BodyBox> near;
    m_world.bodiesInBox(lo - glm::vec3(0.02f, 0.03f, 0.02f), glm::vec3(hi.x + 0.02f, midY, hi.z + 0.02f), near, true);
    for (const RigidWorld::BodyBox& b : near) {
        if (b.id == body) continue;
        const glm::mat3 r = glm::mat3_cast(b.rotation);
        const float top = b.center.y + std::abs(r[0].y) * b.halfExtents.x + std::abs(r[1].y) * b.halfExtents.y + std::abs(r[2].y) * b.halfExtents.z;
        if (top > midY) continue;
        // G298 r3 (KD hanging_pieces, BUILD 4e75014fb: the shed's 60 kg side plate slept 1.4 m up for good, a wall board
        // flush with its outer face; the meteor house's window rail between its frame's sides): a body only beside it
        // (its box within the 2 cm round the piece, under its middle) is no support. Its box must reach under the piece's
        // own footprint, more than kUnder on both flat axes.
        constexpr float kUnder = 0.01f;
        const float ex = std::abs(r[0].x) * b.halfExtents.x + std::abs(r[1].x) * b.halfExtents.y + std::abs(r[2].x) * b.halfExtents.z;
        const float ez = std::abs(r[0].z) * b.halfExtents.x + std::abs(r[1].z) * b.halfExtents.y + std::abs(r[2].z) * b.halfExtents.z;
        const float overX = std::min(hi.x, b.center.x + ex) - std::max(lo.x, b.center.x - ex);
        const float overZ = std::min(hi.z, b.center.z + ez) - std::max(lo.z, b.center.z - ez);
        if (overX > kUnder && overZ > kUnder) return true;
    }
    const glm::vec3 mid = (lo + hi) * 0.5f, in = (hi - lo) * 0.35f;
    const float reach = (hi.y - lo.y) * 0.5f + 0.05f;
    const glm::vec3 from[5] = { mid, mid + glm::vec3(in.x, 0.0f, in.z), mid + glm::vec3(-in.x, 0.0f, in.z), mid + glm::vec3(in.x, 0.0f, -in.z),
                                mid + glm::vec3(-in.x, 0.0f, -in.z) };
    for (const glm::vec3& f : from)
        if (m_world.raycastWithDebris(f, glm::vec3(0.0f, -1.0f, 0.0f), reach, [body](BodyId other, RigidWorld::Motion) { return other != body; }).hit)
            return true;
    return false;
}

void RigidBreakables::wakeHanging() {
    if (!supportedSleep) return;
    KHY_PROFILE_SCOPE("RigidBreakables.wakeHanging");
    constexpr size_t kPerStep = 16; // sleepers looked at each step, round the pieces in turn
    // A piece woken 3 times rests for this long before it is tried again (G298, PC 13 Dec: KD's meteor house re-sleeps its
    // wreck every frame for its first 3 s, which used up every hanging piece's 3 wakes, so 4 stayed in the air for good)
    // (G298 r4, BUILD 3edd1a10e: the meteor house's 1.41 kg window rail was still up 7 s after the hold and down only
    // later: 10 s was too long a wait for a piece the hold had re-slept.)
    constexpr double kRetryAfter = 4.0;
    size_t index = 0, woken = 0;
    for (auto& [id, o] : m_objects) {
        if (o.frozen()) continue;
        for (Piece& p : o.bodies) {
            if (p.hangWakes >= 3 && m_time - p.hangWokeAt >= kRetryAfter) p.hangWakes = 0;
            if (p.fixed || p.still || p.hangWakes >= 3) continue;
            const size_t i = index++;
            if (i < m_hangCursor || i >= m_hangCursor + kPerStep) continue;
            // asleep and moved by gravity (a held or kinematic body weighs 0 here and is left alone)
            if (m_world.isActive(p.body) || m_world.mass(p.body) <= 0.0f || supported(o, p)) continue;
            // wakes it; it falls. Each wake in a row a harder push down (0.05, 0.30, 0.55 m/s): a piece lightly caught
            // by friction where it stands (a rail between its window's sides) went back to sleep at 0.05 (G298 r4)
            m_world.addVelocity(p.body, glm::vec3(0.0f, -(0.05f + 0.25f * float(p.hangWakes)), 0.0f));
            ++p.hangWakes;
            p.hangWokeAt = m_time;
            ++woken;
        }
    }
    m_hangCursor = m_hangCursor + kPerStep >= index ? 0 : m_hangCursor + kPerStep;
    m_hangingWoken += woken;
    m_hangUnlogged += woken;
    if (m_hangUnlogged > 0 && m_time - m_hangLogAt >= 1.0) {
        log::get("Breakables")->info("woke {} piece(s) asleep in the air (nothing under them), {} so far", m_hangUnlogged, m_hangingWoken);
        m_hangUnlogged = 0;
        m_hangLogAt = m_time;
    }
}

size_t RigidBreakables::hangingNow() const {
    size_t n = 0;
    for (const auto& [id, o] : m_objects) {
        if (o.frozen()) continue;
        for (const Piece& p : o.bodies)
            if (!p.fixed && !p.still && !m_world.isActive(p.body) && m_world.mass(p.body) > 0.0f && !supported(o, p)) ++n;
    }
    return n;
}

void RigidBreakables::removeFallen() {
    KHY_PROFILE_SCOPE("RigidBreakables.removeFallen");
    if (!(removeBelow > -std::numeric_limits<float>::infinity())) return;
    for (auto& [id, o] : m_objects) {
        bool gone = false;
        for (size_t b = 0; b < o.bodies.size();) {
            const Piece& p = o.bodies[b];
            if (p.fixed || m_world.transform(p.body)[3].y >= removeBelow) {
                ++b;
                continue;
            }
            if (countsAsDebris(p) && m_debris > 0) --m_debris;
            m_owner.erase(p.body);
            m_world.remove(p.body);
            o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(b));
            ++m_removedBelow;
            gone = true;
        }
        if (gone) {
            reindex(o);
            ++o.version;
        }
    }
}

void RigidBreakables::crushOnLanding(ObjectId id, Object& o) {
    KHY_PROFILE_SCOPE("RigidBreakables.crushOnLanding");
    const float notMoving = std::numeric_limits<float>::quiet_NaN();
    std::vector<glm::vec3> now(o.fracture.chunks.size(), glm::vec3(0.0f, notMoving, 0.0f));
    if (o.lastVelocity.size() != now.size()) o.lastVelocity = now;
    struct Landing {
        size_t index;
        float impulse;
        float was; // m/s it came down at
    };
    std::vector<Landing> landed;
    for (size_t b = 0; b < o.bodies.size(); ++b) {
        const Piece& p = o.bodies[b];
        if (p.fixed || p.chunks.empty()) continue;
        const glm::vec3 v = m_world.velocity(p.body);
        // How fast it came down: the fastest of its pieces last step (a body just split off kept its pieces' speed).
        float was = 0.0f;
        bool known = false;
        for (uint32_t c : p.chunks) {
            now[c] = v;
            if (!std::isnan(o.lastVelocity[c].y)) {
                was = known ? std::min(was, o.lastVelocity[c].y) : o.lastVelocity[c].y;
                known = true;
            }
        }
        if (!known || p.chunks.size() < o.options.crushPieces) continue;
        // Falling speed lost this step (upwards change of a part that was coming down).
        const float lost = std::min(v.y, 0.0f) - was;
        if (was > -o.options.crushSpeed || lost < o.options.crushSpeed) continue;
        landed.push_back({ b, lost * o.options.landingCrush, was });
    }
    o.lastVelocity = std::move(now);
    if (landed.empty()) return;
    // Bodies by their id: split() reorders o.bodies.
    struct Hit {
        BodyId body;
        float impulse, was;
    };
    std::vector<Hit> hits;
    hits.reserve(landed.size());
    for (const Landing& l : landed) hits.push_back({ o.bodies[l.index].body, l.impulse, l.was });
    for (const auto& [body, impulse, was] : hits) {
        int index = -1;
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == body) index = static_cast<int>(b);
        if (index < 0) continue;
        // Every joint of the part passes on the momentum of what stands on it: a joint
        // carries the pieces above it (within a column's reach round it), stopped by
        // `lost` m/s. The lowest floors give first; the part above then drops onto
        // them and lands again.
        const std::vector<uint32_t>& chunks = o.bodies[static_cast<size_t>(index)].chunks;
        const glm::mat4 xf = m_world.transform(body);
        const RigidFracture& f = o.fracture;
        std::vector<glm::vec3> at(f.chunks.size());
        std::vector<float> mass(f.chunks.size(), 0.0f);
        std::vector<uint8_t> in(f.chunks.size(), 0);
        glm::vec3 lowest(0.0f, 1e30f, 0.0f);
        for (uint32_t c : chunks) {
            in[c] = 1;
            at[c] = glm::vec3(xf * glm::vec4(f.chunks[c].centre, 1.0f));
            const float density = f.materials.empty() ? o.options.density : f.materials[std::min<size_t>(f.chunks[c].material, f.materials.size() - 1)].density;
            mass[c] = f.chunks[c].volume * density;
            if (at[c].y < lowest.y) lowest = at[c];
        }
        const float reach = std::max(1.5f, o.radius), lost = impulse; // impulse here: m/s lost x landingCrush
        size_t broke = 0;
        for (RigidFracture::Bond& bond : o.fracture.bonds) {
            if (bond.broken() || !in[bond.a] || !in[bond.b]) continue;
            const glm::vec3 c = glm::vec3(xf * glm::vec4(bond.centre, 1.0f));
            float above = 0.0f;
            for (uint32_t k : chunks)
                if (at[k].y > c.y && glm::length(glm::vec2(at[k].x - c.x, at[k].z - c.z)) < reach) above += mass[k];
            bond.health -= lost * above / std::max({ bond.area, f.minBondArea, 1e-6f });
            if (bond.broken()) ++broke;
        }
        if (!broke) continue;
        split(id, o, static_cast<size_t>(index), lowest, glm::vec3(0.0f), 0.0f);
        // The part only stopped because it was one rigid thing: what broke off keeps coming
        // down (crushKeep of its speed) and a little to the side, so the loose pieces topple
        // into a pile instead of standing stacked where they broke. Each piece its own nudge
        // from its index: the same on every run.
        if (o.options.crushKeep <= 0.0f) continue;
        for (const Piece& p : o.bodies) {
            if (p.fixed || p.chunks.empty() || !in[p.chunks.front()]) continue;
            const uint32_t h = p.chunks.front() * 2654435761u;
            const float jx = static_cast<float>(h & 1023u) / 511.5f - 1.0f, jz = static_cast<float>((h >> 10) & 1023u) / 511.5f - 1.0f;
            const glm::vec3 v = m_world.velocity(p.body);
            m_world.setVelocity(p.body, glm::vec3(v.x + jx * o.options.crushSpread, std::min(v.y, was * o.options.crushKeep), v.z + jz * o.options.crushSpread));
        }
    }
}

size_t RigidBreakables::stepStress(ObjectId id, Object& o, size_t work) {
    KHY_PROFILE_SCOPE("RigidBreakables.stepStress");
    StressSolver& s = o.stress;
    const size_t broken = o.fracture.brokenCount();
    if (o.stressHeldAt != SIZE_MAX) { // put to sleep: held as it lies until a bond breaks again
        if (broken == o.stressHeldAt) return 0; // asleep: not one joint is looked at
        o.stressHeldAt = SIZE_MAX;
    }
    if (o.liveJoints > 0 && broken != o.jointsCheckedAt) { // a joint whose bond broke some other way lets go (only when a bond broke since)
        o.jointsCheckedAt = broken;
        for (size_t i = o.joints.size(); i-- > 0;) {
            const Object::Joint& j = o.joints[i];
            if (!j.dead && std::all_of(j.bonds.begin(), j.bonds.end(), [&](uint32_t k) { return o.fracture.bonds[k].broken(); })) dropJoint(o, i, "broken");
        }
        if (o.joints.size() > 64 && o.liveJoints * 2 < o.joints.size()) compactJoints(o);
    }
    const bool cut = o.fracture.chunks.size() > o.roots;
    if (broken != o.stressBroken) { // G1019: something of it broke (a blast, a hit, its weight): it may be coming down
        if (m_time - o.lastBreakAt > double(stressBurstSeconds)) o.burstFrom = m_time; // a new burst, after a still spell
        o.lastBreakAt = m_time;
        o.burstUntil = std::min(m_time + double(std::max(stressBurstSeconds, 0.0f)), o.burstFrom + double(std::max(stressBurstLongest, 0.0f)));
        m_burstUntil = std::max(m_burstUntil, o.burstUntil);
    }
    if (broken != o.stressBroken || o.stressDirty) {
        KHY_PROFILE_SCOPE("RigidBreakables.stressPrepare");
        std::vector<uint8_t> fixedNow(s.nodes.size(), 0);
        if (!cut) {
            for (size_t k = 0; k < s.bonds.size(); ++k) s.bonds[k].broken = o.fracture.bonds[k].broken();
            for (size_t c = 0; c < s.nodes.size(); ++c) {
                const int b = o.bodyOfChunk[c];
                fixedNow[c] = b >= 0 && o.bodies[size_t(b)].fixed;
            }
        } else {
            // Real fracture cut some: two roots hold together while any of
            // their pieces' bonds across does; a root weighs what is left of it.
            for (StressSolver::Bond& b : s.bonds) b.broken = true;
            for (size_t k = 0; k < o.fracture.bonds.size(); ++k) {
                const RigidFracture::Bond& b = o.fracture.bonds[k];
                if (b.broken()) continue;
                const uint32_t ra = o.rootOf[b.a], rb = o.rootOf[b.b];
                if (ra == rb) continue;
                if (k < o.rootBonds) {
                    s.bonds[k].broken = false;
                    continue;
                }
                const auto it = o.rootBond.find((uint64_t(std::min(ra, rb)) << 32) | std::max(ra, rb));
                if (it != o.rootBond.end()) s.bonds[it->second].broken = false;
            }
            std::vector<float> mass(s.nodes.size(), 0.0f);
            std::vector<glm::vec3> at(s.nodes.size(), glm::vec3(0.0f));
            for (size_t c = 0; c < o.fracture.chunks.size(); ++c) {
                const int b = o.bodyOfChunk[c];
                if (b < 0) continue;
                const uint32_t r = o.rootOf[c];
                const RigidFracture::Chunk& ch = o.fracture.chunks[c];
                const float density = o.fracture.materials.empty() ? o.options.density
                                                                     : o.fracture.materials[std::min<size_t>(ch.material, o.fracture.materials.size() - 1)].density;
                mass[r] += ch.volume * density;
                at[r] += ch.centre * (ch.volume * density);
                fixedNow[r] = fixedNow[r] || o.bodies[size_t(b)].fixed;
            }
            for (size_t r = 0; r < s.nodes.size(); ++r)
                if (mass[r] > 0.0f) {
                    s.nodes[r].mass = mass[r];
                    s.nodes[r].position = at[r] / mass[r];
                }
        }
        // Pieces that fell (not fixed any more) carry nothing here: leave them out.
        for (size_t c = 0; c < s.nodes.size(); ++c)
            if (!fixedNow[c])
                for (uint32_t k : o.fracture.bondsOfChunk[c])
                    if (k < s.bonds.size()) s.bonds[k].broken = true;
        {
            KHY_PROFILE_SCOPE("RigidBreakables.stressSolverPrepare");
            s.prepare();
        }
        o.stressBroken = broken;
        o.stressDirty = false;
        o.stressPending = true;
    }
    if (!o.stressPending) return 0;
    // This step's share of stressWorkPerStep; at least one iteration, so every solve gets somewhere.
    const size_t bonds = std::max<size_t>(s.bonds.size(), 1);
    const bool fast = weightFast();
    const bool bursting = fast && o.burstUntil >= m_time;
    const size_t most = size_t(std::max(o.options.stressIterations, 1)) * size_t(bursting ? std::clamp(stressBurst, 1.0f, 16.0f) : 1.0f);
    const int iterations = int(std::clamp<size_t>(work / bonds, 1, most));
    StressSolver::Result r;
    {
        KHY_PROFILE_SCOPE("RigidBreakables.stressSolve");
        r = s.solve(iterations, stressTolerance);
    }
    m_stressIterations += r.iterations;
    const size_t used = size_t(std::max(r.iterations, 1)) * bonds;
    std::vector<uint32_t> over;
    if (r.converged) {
        o.stressPending = false;
        over = s.overloaded(o.options.maxStressBreaks);
    } else {
        // G1019: not settled yet, but nearly: what is clearly over gives now (worst first, as a settled solve's); the
        // solve carries on next step either way.
        // The less settled, the clearer it must be: stressEarlyMargin once the solve is within stressEarlyResidual, and
        // that x the square root of how many times further off it is still (KD-like house, cloud: the worst joint read 30
        // to 50 x its limit from the first steps of each solve to the settled one, which took 10 to 20 steps).
        if (!fast || stressEarlyMargin <= 0.0f || stressEarlyResidual <= 0.0f) return used;
        const float need = stressEarlyMargin * std::sqrt(std::max(1.0f, r.residual / stressEarlyResidual));
        for (uint32_t k : s.overloaded(o.options.maxStressBreaks))
            if (s.load(k).ratio > need) over.push_back(k);
        if (over.empty()) return used;
        o.stressPending = false; // the breaks below make it dirty: a new solve starts from these moves
    }
    if (over.empty()) return used;
    if (o.liveJoints > 0) {
        // A bond with joints on it lets them go first; it gives only if what is left can't carry the load either.
        bool let = false;
        for (uint32_t k : over) {
            const auto at = o.jointsAtBond.find(k);
            if (at == o.jointsAtBond.end()) continue;
            const std::vector<uint32_t> here = at->second; // a copy: dropping edits the list
            for (size_t n = here.size(); n-- > 0;) {
                dropJoint(o, here[n], "overload");
                let = true;
            }
        }
        if (o.joints.size() > 64 && o.liveJoints * 2 < o.joints.size()) compactJoints(o);
        if (let) {
            // Solve again with the weaker bonds: one with no joint left that is still over its own limit breaks on that
            // next solve, with the load as it is then.
            flushJointEvents();
            o.stressDirty = true;
            return used;
        }
    }
    for (uint32_t k : over) {
        o.fracture.bonds[k].health = 0.0f;
        s.bonds[k].broken = true;
    }
    if (cut) // and every bond across between their pieces
        for (RigidFracture::Bond& b : o.fracture.bonds) {
            if (b.broken()) continue;
            const uint32_t ra = o.rootOf[b.a], rb = o.rootOf[b.b];
            if (ra == rb) continue;
            const auto it = o.rootBond.find((uint64_t(std::min(ra, rb)) << 32) | std::max(ra, rb));
            if (it != o.rootBond.end() && std::find(over.begin(), over.end(), it->second) != over.end()) b.health = 0.0f;
        }
    m_stressBreaks += over.size();
    if (!r.converged) m_earlyStressBreaks += over.size();
    // Every fixed body that came apart splits; whatever lost its anchor falls.
    KHY_PROFILE_SCOPE("RigidBreakables.stressSplit");
    std::vector<BodyId> old;
    for (const Piece& p : o.bodies)
        if (p.fixed) old.push_back(p.body);
    for (BodyId body : old)
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == body) {
                const glm::vec3 at = glm::vec3(m_world.transform(body) * glm::vec4(o.fracture.bonds[over.front()].centre, 1.0f));
                split(id, o, b, at, glm::vec3(0.0f), 0.0f);
                break;
            }
    o.stressDirty = true;
    return used;
}

size_t RigidBreakables::blast(const glm::vec3& worldPoint, float impulse, float radius, float push) {
    return blast(std::vector<Blast>{ Blast{ worldPoint, impulse, radius, push } });
}

size_t RigidBreakables::blast(const std::vector<Blast>& blasts) {
    KHY_PROFILE_SCOPE("Breakables.blast");
    size_t broke = 0;
    if (blasts.empty()) return 0;
    if (restAfter > 0.0f)
        for (const Blast& b : blasts) thaw(b.point, b.radius); // still pieces in reach move again
    // The heap is thrown about again: settling (calming, sleeping) starts over, not half way through.
    m_settled = m_calming = m_down = m_sinceBreak = 0.0f;
    for (auto& [id, o] : m_objects) {
        if (o.frozen()) continue; // a follower breaks only where its host says; a parked one is out of the world
        // Real fracture: each charge first cuts the pieces round it.
        if (o.options.fracture.enabled && o.options.fracture.blasts) {
            Stopwatch fw;
            for (const Blast& b : blasts)
                for (size_t k = 0; k < o.bodies.size(); ++k) {
                    if (m_fractures >= o.options.fracture.perStep * 4) break;
                    const glm::mat4 inv = glm::inverse(m_world.transform(o.bodies[k].body));
                    const glm::vec3 local = glm::vec3(inv * glm::vec4(b.point, 1.0f));
                    const glm::vec3 into = o.fracture.centreOf(o.bodies[k].chunks) - local;
                    fractureBody(id, o, k, local, into, b.impulse, 0.0f, std::min(0.35f * b.radius, o.options.fracture.maxReach), 0.0f, 0.0f);
                }
            m_fractureMs += fw.ms();
        } else if (chargeCut > 0.0f) {
            Stopwatch fw;
            cutRoundCharges(id, o, blasts);
            m_fractureMs += fw.ms();
        }
        // Each body's bonds, in its own space, for every blast; bodies that
        // broke are split afterwards, once each.
        std::vector<BodyId> toSplit;
        std::vector<glm::vec3> splitAt;
        // A charge against the object or near it (within its reach: Blast::reach, else chargeReach x its radius,
        // of one of its pieces) and throwing (push): it clears every bond within its core and throws that, so the
        // middle goes out as a burst of pieces, not a puncture of the few its impulse broke (PC batch 34: a C4 on
        // a CB panel threw at most 5). Stuck on (blastContact) the core is chargeCore x its radius round the charge;
        // further off (a C4 that landed on the ground by the wall) it is round the nearest piece and shrinks to
        // half at the edge of the reach.
        std::vector<char> contact(blasts.size(), 0);
        std::vector<glm::vec3> coreAt(blasts.size(), glm::vec3(0.0f));
        std::vector<float> coreR(blasts.size(), 0.0f), standOff(blasts.size(), 0.0f);
        if (chargeCore > 0.0f)
            for (size_t i = 0; i < blasts.size(); ++i) {
                const Blast& b = blasts[i];
                if (b.push <= 0.0f || glm::dot(b.dir, b.dir) > 0.0f) continue;
                const float reach = std::max(blastContact, b.reach >= 0.0f ? b.reach : chargeReach * b.radius);
                float nearest = 1e30f;
                glm::vec3 nearestAt(0.0f);
                for (const Piece& p : o.bodies) {
                    const glm::mat4 m = m_world.transform(p.body);
                    for (uint32_t c : p.chunks) {
                        const glm::vec3 at = glm::vec3(m * glm::vec4(o.fracture.chunks[c].centre, 1.0f));
                        const float d = glm::length(at - b.point);
                        if (d < nearest) {
                            nearest = d;
                            nearestAt = at;
                        }
                    }
                }
                if (nearest >= reach) continue;
                contact[i] = 1;
                standOff[i] = std::min(nearest, blastContact);
                const float off = std::clamp((nearest - blastContact) / std::max(reach - blastContact, 1e-3f), 0.0f, 1.0f);
                coreAt[i] = off > 0.0f ? nearestAt : b.point;
                coreR[i] = chargeCore * b.radius * (1.0f - 0.5f * off);
            }
        for (const Piece& p : o.bodies) {
            if (!m_protected.empty() && m_protected.count(p.body)) continue; // protectBody: held, nothing breaks it
            const glm::mat4 inv = glm::inverse(m_world.transform(p.body));
            for (size_t bi = 0; bi < blasts.size(); ++bi) {
                const Blast& b = blasts[bi];
                const glm::vec3 local = glm::vec3(inv * glm::vec4(b.point, 1.0f));
                // A piece out of the blast's reach has nothing to break: damage() would still look at every bond of
                // the object for it (CB soak 2026-11-26: a house's loose pieces made a blast 3-6 ms). Fracture modes
                // break along faults anywhere, so those are always looked at.
                if (o.fracture.modes.empty()) {
                    const float most = std::max({ b.radius, coreR[bi], burstCore > 0.0f ? b.radius * burstCore : 0.0f });
                    const glm::vec3 coreLocal = contact[bi] ? glm::vec3(inv * glm::vec4(coreAt[bi], 1.0f)) : local;
                    const bool reaches = std::any_of(p.chunks.begin(), p.chunks.end(), [&](uint32_t c) {
                        const auto& [lo, hi] = o.boxOf(c);
                        return pointBoxDistance(local, lo, hi) < most || pointBoxDistance(coreLocal, lo, hi) < most;
                    });
                    if (!reaches) continue;
                }
                // A charge against the object breaks it out round its core: bonds within chargeRim x its radius
                // (at least the core) plus how far it stands off the object, not every bond within its whole radius. With the whole radius a CB C4 (2.4 m) freed a
                // 3 m wall from the ground to the beam; the freed pieces below lay where they were, those above
                // fell, and the hole looked centred well above the charge (coordinator 2026-11-25, b36 film).
                const float reachOf = contact[bi] && chargeRim > 0.0f ? std::min(b.radius, std::max(coreR[bi], chargeRim * b.radius) + standOff[bi]) : b.radius;
                size_t n = o.fracture.damage(contact[bi] ? glm::vec3(inv * glm::vec4(coreAt[bi], 1.0f)) : local, b.impulse, reachOf, p.chunks);
                // A directed burst (a hammer's last hit) knocks out the whole middle of the hit: every bond
                // within burstCore x its radius goes, so what breaks off leaves as a hole, not a piece
                // pushed into the rim of its own socket (it stopped in one step there, 2026-11-24).
                if (glm::dot(b.dir, b.dir) > 0.0f && burstCore > 0.0f) n += o.fracture.damage(local, 1e30f, b.radius * burstCore, p.chunks);
                else if (contact[bi]) {
                    const glm::vec3 core = glm::vec3(inv * glm::vec4(coreAt[bi], 1.0f));
                    n += o.fracture.damage(core, 1e30f, coreR[bi], p.chunks);
                    // The ground no longer holds the foot pieces inside the core: a charge at the foot of a wall blows
                    // its foot out too. Held (anchor) they stayed, and the hole opened only above them (CB b36: a C4
                    // at knee height left the bottom row standing and the hole looked high).
                    for (uint32_t c : p.chunks) {
                        RigidFracture::Chunk& ch = o.fracture.chunks[c];
                        if (!ch.anchor || glm::length(ch.centre - core) > coreR[bi]) continue;
                        ch.anchor = false;
                        ++n;
                    }
                }
                if (n && (toSplit.empty() || toSplit.back() != p.body)) {
                    toSplit.push_back(p.body);
                    splitAt.push_back(b.point);
                }
                broke += n;
            }
        }
        for (size_t k = 0; k < toSplit.size(); ++k)
            for (size_t b = 0; b < o.bodies.size(); ++b)
                if (o.bodies[b].body == toSplit[k]) {
                    split(id, o, b, splitAt[k], glm::vec3(0.0f), 0.0f);
                    break;
                }
        for (size_t bi = 0; bi < blasts.size(); ++bi) {
            const Blast& b = blasts[bi];
            if (b.push <= 0.0f) continue;
            // A charge against the object or in it (blastContact): the gas pushes the pieces out of it
            // (blastCone), not straight out round the charge: straight out, a wall's pieces go along
            // the wall into each other, the frame and the ground and stop where they are (Kees
            // 2026-11-24: "the pieces break and they just stay static in place"; PC batch 30: a blast
            // in a wall left it standing, cracked). "Out of it" is the way the pieces round the charge
            // are thinnest: the least spread of their centres (a wall's or a floor's normal). On the
            // charge's side they go out the far face; a charge inside throws each side out its own face.
            glm::vec3 normal(0.0f);
            if (blastContact > 0.0f && glm::dot(b.dir, b.dir) == 0.0f) {
                float nearest = 1e30f, mass = 0.0f;
                glm::vec3 mean(0.0f);
                std::vector<std::pair<glm::vec3, float>> round;
                for (const Piece& p : o.bodies)
                    for (uint32_t c : p.chunks) {
                        const glm::vec3 at = glm::vec3(m_world.transform(p.body) * glm::vec4(o.fracture.chunks[c].centre, 1.0f));
                        const float d = glm::length(at - b.point);
                        if (d > b.radius) continue;
                        nearest = std::min(nearest, d);
                        const float w = o.fracture.chunks[c].volume;
                        round.emplace_back(at, w);
                        mean += at * w;
                        mass += w;
                    }
                if ((nearest < blastContact || contact[bi]) && round.size() >= 3 && mass > 0.0f) {
                    mean /= mass;
                    glm::mat3 cov(0.0f);
                    for (const auto& [at, w] : round) {
                        const glm::vec3 q = at - mean;
                        cov += glm::outerProduct(q, q) * w;
                    }
                    cov /= mass;
                    // The least spread: the largest of (trace - cov), by power iteration.
                    const float tr = cov[0][0] + cov[1][1] + cov[2][2];
                    const glm::mat3 flip = glm::mat3(tr) - cov;
                    glm::vec3 v = glm::normalize(b.point - mean + glm::vec3(1e-3f, 2e-3f, 3e-3f));
                    for (int k = 0; k < 24; ++k) {
                        const glm::vec3 nv = flip * v;
                        if (glm::length(nv) < 1e-12f) break;
                        v = glm::normalize(nv);
                    }
                    // Flat enough to have a face (a wall, a slab), not a ball of rubble.
                    const float least = glm::dot(v, cov * v);
                    if (least < 0.35f * (tr - least) * 0.5f) normal = v;
                }
            }
            const bool swing = glm::dot(b.dir, b.dir) > 0.0f;
            const glm::vec3 swingDir = swing ? glm::normalize(b.dir) : glm::vec3(0.0f);
            uint32_t parity = 0;
            float backDebt = 0.0f;
            for (Piece& p : o.bodies) {
                if (p.fixed) continue;
                const glm::vec3 at = glm::vec3(m_world.transform(p.body) * glm::vec4(o.fracture.centreOf(p.chunks), 1.0f));
                const glm::vec3 d = at - b.point;
                const float dist = glm::length(d);
                if (dist >= b.radius) continue;
                glm::vec3 dir = dist > 1e-4f ? d / dist : glm::vec3(0.0f, 1.0f, 0.0f);
                if (swing) {
                    // Along the swing, spread by where the piece is round the hit (a cone of about 30 degrees).
                    dir = glm::normalize(swingDir * blastCone + (d - swingDir * glm::dot(d, swingDir)));
                } else if (glm::dot(normal, normal) > 0.0f) {
                    float side = glm::dot(d, normal);
                    if (std::abs(side) < 0.02f) side = (parity++ & 1u) ? 1.0f : -1.0f; // in the charge's plane: half each way
                    // A charge stuck on the object throws its core both ways (Kees 2026-11-25, b34: "C4 should throw
                    // pieces everywhere"; they all went out the far face, unseen from where it was thrown):
                    // every chargeBack-th share back out of the charge's own face, and all of it up a little
                    // (chargeLift) so it flies further before it lands.
                    else if (contact[bi] && glm::length(at - coreAt[bi]) <= coreR[bi] && chargeBack > 0.0f) {
                        backDebt += chargeBack;
                        if (backDebt >= 1.0f) {
                            backDebt -= 1.0f;
                            side = -side;
                        }
                    }
                    const glm::vec3 out = normal * (side > 0.0f ? 1.0f : -1.0f);
                    dir = glm::normalize(out * blastCone + (d - normal * glm::dot(d, normal)));
                    if (contact[bi] && chargeLift > 0.0f) dir = glm::normalize(dir + glm::vec3(0.0f, chargeLift, 0.0f));
                }
                // A directed burst, and a charge against the object, throw their whole core at the same speed
                // (faster ones behind ran into slower ones ahead and both stopped); elsewhere less the further
                // from the hit.
                const bool inCore = contact[bi] && glm::length(at - coreAt[bi]) <= coreR[bi];
                const float core = swing ? burstCore * b.radius : 0.0f;
                const float speed = dist <= core || inCore ? b.push : b.push * (1.0f - (dist - core) / std::max(b.radius - core, 1e-3f));
                m_world.addImpulse(p.body, dir * (m_world.mass(p.body) * speed), at);
                // A burst keeps its pieces going for burstHold s: the neighbours they leave (still in the wall,
                // touching on every face) held them by friction where they stood (cloud frames 2026-11-25: of 7
                // pieces round a hammer's last hit, 2 fell back on the hammer's side and 1 never moved).
                if ((swing || inCore) && burstHold > 0.0f) m_bursting.push_back({ p.body, dir, speed, burstHold, std::max(burstHold, burstQuiet) });
                // Thrown fast, a single piece flies as rubble (through the loose pieces round it, which
                // would hold it by friction where it stood: hammer bursts stopped in 0.1 s) and becomes
                // solid again where it lands (solidAfter).
                if (o.options.singlesAreDebris && p.chunks.size() == 1 && speed > 2.0f * o.options.solidSpeed && !p.rubble) {
                    m_world.setDebris(p.body, true);
                    p.rubble = true;
                    p.lain = 0.0f;
                }
            }
        }
    }
    trimDebris();
    // KHY_BLAST_LOG=1: each blast, what it broke and how much of every breakable still stands (replays compared line by line).
    if (blastLog()) {
        size_t pieces = 0;
        for (const auto& [id, o] : m_objects) pieces += o.bodies.size();
        const double standing = standingVolume(m_objects);
        for (const Blast& b : blasts)
            log::get("Breakables")->info("blast at {:.3f} {:.3f} {:.3f} radius {:.2f} impulse {:.0f} push {:.1f}", b.point.x, b.point.y, b.point.z, b.radius, b.impulse, b.push);
        log::get("Breakables")->info("blast: {} bond(s) broke; {} pieces, {:.4f} m^3 standing", broke, pieces, standing);
    }
    return broke;
}

size_t RigidBreakables::strike(ObjectId id, const glm::vec3& worldPoint, const glm::vec3& push, float radius, float speed) {
    KHY_PROFILE_SCOPE("RigidBreakables.strike");
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    if (restAfter > 0.0f) thaw(worldPoint, std::max(radius, 0.2f)); // what lies still next to the hit moves again
    Object& o = it->second;
    float crater = 0.0f;
    if (speed > 0.0f && o.options.fracture.enabled && o.options.fracture.strikes && glm::length(push) > 0.0f &&
        fractureAt(id, worldPoint, glm::normalize(push), glm::length(push), speed, 0.0f, 0.0f, &crater))
        radius = std::min(radius > 0.0f ? radius : o.radius, crater * o.options.fracture.craterDamage);
    // The body whose piece is nearest the point.
    size_t index = 0;
    float best = 1e30f;
    for (size_t b = 0; b < o.bodies.size(); ++b) {
        const glm::mat4 m = m_world.transform(o.bodies[b].body);
        for (uint32_t c : o.bodies[b].chunks) {
            const float d = glm::length(glm::vec3(m * glm::vec4(o.fracture.chunks[c].centre, 1.0f)) - worldPoint);
            if (d < best) {
                best = d;
                index = b;
            }
        }
    }
    if (o.bodies.empty()) return 0;
    const BodyId body = o.bodies[index].body;
    const bool movable = !o.bodies[index].fixed;
    if (o.parked) return 0; // out of the world for now (setParked): nothing to push or break
    if (o.follower) { // pushed, not broken: the host says what breaks
        if (movable) m_world.addImpulse(body, push, worldPoint);
        return 0;
    }
    if (m_protected.count(body)) { // protectBody: pushed, not broken
        if (movable) m_world.addImpulse(body, push, worldPoint);
        return 0;
    }
    const glm::vec3 local = glm::vec3(glm::inverse(m_world.transform(body)) * glm::vec4(worldPoint, 1.0f));
    const size_t broke = o.fracture.damage(local, glm::length(push), radius > 0.0f ? radius : o.radius, o.bodies[index].chunks);
    // Split: the piece it landed on takes the push; cracked or untouched: the whole body does.
    if ((!broke || !split(id, o, index, worldPoint, push, std::numeric_limits<float>::max())) && movable) m_world.addImpulse(body, push, worldPoint);
    trimDebris();
    return broke;
}

size_t RigidBreakables::shatter(ObjectId id, const glm::vec3& dir, float push) {
    KHY_PROFILE_SCOPE("Breakables.shatter");
    auto it = m_objects.find(id);
    if (it == m_objects.end() || it->second.parked) return 0; // parked: out of the world for now, nothing breaks it
    Object& o = it->second;
    for (RigidFracture::Bond& b : o.fracture.bonds) b.health = 0.0f;
    for (RigidFracture::Chunk& c : o.fracture.chunks) c.anchor = false;
    // Every body again, one per piece, moving as its part of the body did.
    const std::vector<Piece> old = o.bodies;
    o.bodies.clear();
    {
        std::vector<uint32_t> all;
        for (const Piece& p : old) all.insert(all.end(), p.chunks.begin(), p.chunks.end());
        prepareHulls(o, all);
    }
    for (const Piece& p : old) {
        const glm::vec3 pos = m_world.position(p.body);
        const glm::quat rot = m_world.rotation(p.body);
        const glm::mat4 toWorld = m_world.transform(p.body);
        std::vector<glm::vec3> vel;
        vel.reserve(p.chunks.size());
        for (uint32_t c : p.chunks) vel.push_back(m_world.pointVelocity(p.body, glm::vec3(toWorld * glm::vec4(o.fracture.chunks[c].centre, 1.0f))));
        const glm::vec3 spin = m_world.angularVelocity(p.body);
        m_owner.erase(p.body);
        m_world.removeWithoutWaking(p.body); // its pieces take its place
        if (countsAsDebris(p) && m_debris) --m_debris;
        for (size_t k = 0; k < p.chunks.size(); ++k) {
            const std::vector<uint32_t> one{ p.chunks[k] };
            const BodyId b = makeBody(o, one, pos, rot, vel[k] + dir * push, p.fixed ? glm::vec3(0.0f) : spin, false);
            if (b == RigidWorld::kNoBody) continue;
            ++m_debris;
            o.bodies.push_back({ b, one, m_time, false });
            o.bodies.back().rubble = m_world.isDebris(b);
            m_owner[b] = id;
        }
    }
    reindex(o);
    ++o.version;
    o.stressDirty = true;
    const size_t n = o.bodies.size();
    trimDebris();
    return n;
}

bool RigidBreakables::takeChunk(ObjectId id, uint32_t chunk) { return takeChunks(id, { chunk }) == 1; }

void RigidBreakables::passOnBurst(RigidWorld::BodyId from, ObjectId parent, ObjectId made) {
    auto it = m_objects.find(made);
    if (it == m_objects.end()) return;
    const auto p = m_objects.find(parent);
    it->second.from = p != m_objects.end() && p->second.from ? p->second.from : parent; // the wall itself, for crumbs of crumbs
    const auto u = std::find_if(m_bursting.begin(), m_bursting.end(), [from](const Bursting& b) { return b.body == from; });
    if (u == m_bursting.end()) return;
    const Bursting was = *u;
    for (const Piece& b : it->second.bodies) m_bursting.push_back({ b.body, was.dir, was.speed, 0.0f, std::max(was.quiet, was.left) });
}

size_t RigidBreakables::takeChunks(ObjectId id, const std::vector<uint32_t>& chunks) {
    KHY_PROFILE_SCOPE("RigidBreakables.takeChunks");
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    Object& o = it->second;
    std::vector<uint32_t> take;
    std::vector<BodyId> bodies;
    for (uint32_t chunk : chunks) {
        if (chunk >= o.fracture.chunks.size() || std::find(take.begin(), take.end(), chunk) != take.end()) continue;
        const BodyId body = bodyOf(id, chunk);
        if (body == RigidWorld::kNoBody) continue;
        take.push_back(chunk);
        if (std::find(bodies.begin(), bodies.end(), body) == bodies.end()) bodies.push_back(body);
        for (uint32_t k : o.fracture.bondsOfChunk[chunk]) o.fracture.breakBond(o.fracture.bonds[k].a, o.fracture.bonds[k].b);
    }
    if (take.empty()) return 0;
    // Each body they were in comes apart once (the pieces alone, the rest as it holds).
    for (BodyId body : bodies)
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == body) {
                split(id, o, b, m_world.position(body), glm::vec3(0.0f), 0.0f);
                break;
            }
    reindex(o);
    for (uint32_t chunk : take) {
        const BodyId alone = bodyOf(id, chunk);
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == alone) {
                if (countsAsDebris(o.bodies[b]) && m_debris) --m_debris;
                m_owner.erase(alone);
                m_world.remove(alone);
                o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(b));
                break;
            }
        reindex(o);
    }
    ++o.version;
    o.stressDirty = true;
    return take.size();
}

size_t RigidBreakables::detach(ObjectId id, const std::vector<uint32_t>& chunks) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    Object& o = it->second;
    const RigidFracture& f = o.fracture;
    std::vector<uint8_t> mine(f.chunks.size(), 0);
    for (const uint32_t c : chunks)
        if (c < mine.size()) mine[c] = 1;
    std::vector<std::pair<uint32_t, uint32_t>> borders;
    for (const RigidFracture::Bond& b : f.bonds)
        if (!b.broken() && mine[b.a] != mine[b.b]) borders.emplace_back(b.a, b.b);
    if (borders.empty()) return 0;
    const size_t broke = applyBrokenBorders(id, borders);
    o.stressDirty = true;
    return broke;
}

size_t RigidBreakables::pulverize(const glm::vec3& worldPoint, float radius, size_t upTo, std::vector<glm::vec3>* where, bool evenHeld) {
    KHY_PROFILE_SCOPE("RigidBreakables.pulverize");
    size_t gone = 0;
    for (auto& [id, o] : m_objects) {
        if (o.frozen()) continue;
        bool changed = false;
        for (size_t b = 0; b < o.bodies.size();) {
            const Piece& p = o.bodies[b];
            if ((p.fixed && !evenHeld) || p.chunks.size() > upTo) {
                ++b;
                continue;
            }
            const glm::vec3 at = glm::vec3(m_world.transform(p.body) * glm::vec4(o.fracture.centreOf(p.chunks), 1.0f));
            if (glm::length(at - worldPoint) >= radius) {
                ++b;
                continue;
            }
            if (where) where->push_back(at);
            if (countsAsDebris(p) && m_debris) --m_debris;
            m_owner.erase(p.body);
            m_world.remove(p.body);
            o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(b));
            changed = true;
            ++gone;
        }
        if (changed) {
            reindex(o);
            ++o.version;
        }
    }
    return gone;
}

void RigidBreakables::trimDebris() {
    KHY_PROFILE_SCOPE("Breakables.trimDebris");
    // Trimmed pieces go without waking what lay on them (RigidWorld::removeWithoutWaking): the oldest resting crumbs
    // go first, and waking the pile round each kept a chiselled street awake (Demolition test).
    // One object may not grow past maxBodiesPerObject: its oldest single pieces (resting first) go.
    if (maxBodiesPerObject > 0)
        for (auto& [id, o] : m_objects) {
            if (o.bodies.size() <= maxBodiesPerObject) continue;
            bool removed = false;
            while (o.bodies.size() > maxBodiesPerObject) {
                size_t best = o.bodies.size();
                TrimKey bestKey;
                for (size_t b = 0; b < o.bodies.size(); ++b) {
                    const Piece& p = o.bodies[b];
                    if (!countsAsDebris(p)) continue;
                    const TrimKey k = trimKey(o, p);
                    if (k.keep) { ++m_keptForSize; continue; } // G1029: a big piece (a roof slab) never goes for a budget
                    if (best == o.bodies.size() || k.before(bestKey)) {
                        best = b;
                        bestKey = k;
                    }
                }
                if (best == o.bodies.size()) break; // nothing loose to take: the rest are held parts or too big to take
                m_owner.erase(o.bodies[best].body);
                m_world.removeWithoutWaking(o.bodies[best].body); // a budget, not a break: see trimDebris
                o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(best));
                if (m_debris) --m_debris;
                removed = true;
            }
            if (removed) {
                reindex(o);
                ++o.version;
                // G1029: no new weight solve: only loose pieces go (countsAsDebris), which carry nothing in it, as in the cap
                // across objects below. A new solve each step a collapsing house was over its cap kept its solve from settling.
                if (!trimBySize()) o.stressDirty = true;
            }
        }
    while (m_debris > maxDebris) {
        // G1029: resting before moving, out of view before in view, small before big, old before new; never a big piece.
        ObjectId bestObject = 0;
        size_t bestBody = 0;
        TrimKey bestKey;
        for (auto& [id, o] : m_objects)
            for (size_t b = 0; b < o.bodies.size(); ++b) {
                const Piece& p = o.bodies[b];
                if (!countsAsDebris(p)) continue;
                const TrimKey k = trimKey(o, p);
                if (k.keep) { ++m_keptForSize; continue; }
                if (!bestObject || k.before(bestKey)) {
                    bestObject = id;
                    bestBody = b;
                    bestKey = k;
                }
            }
        if (!bestObject) return; // nothing left that may go: over the cap by big pieces only
        Object& o = m_objects.at(bestObject);
        m_owner.erase(o.bodies[bestBody].body);
        m_world.removeWithoutWaking(o.bodies[bestBody].body);
        o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(bestBody));
        --m_debris;
        reindex(o);
        ++o.version;
    }
}

const RigidFracture* RigidBreakables::fracture(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? nullptr : &it->second.fracture;
}

glm::mat4 RigidBreakables::chunkTransform(ObjectId id, uint32_t chunk) const {
    const BodyId b = bodyOf(id, chunk);
    if (b == RigidWorld::kNoBody) return glm::mat4(1.0f);
    // A piece in a crack (crackHit) is drawn moved in and tipped while it is still in the wall.
    auto it = m_objects.find(id);
    if (it != m_objects.end() && chunk < it->second.cracked.size() && it->second.cracked[chunk] && chunk < it->second.crackMove.size() &&
        it->second.bodies[size_t(it->second.bodyOfChunk[chunk])].fixed)
        return m_world.transform(b) * it->second.crackMove[chunk];
    return m_world.transform(b);
}

bool RigidBreakables::anyAwake(ObjectId id) const {
    const auto it = m_objects.find(id);
    if (it == m_objects.end()) return false;
    // A piece riding in a load (RigidWorld::loadBodies) is asleep in the physics but moves with its carrier (G449).
    const auto moving = [&](RigidWorld::BodyId b) {
        if (m_world.isActive(b)) return true;
        const RigidWorld::BodyId carrier = m_world.loadedIn(b);
        return carrier != RigidWorld::kNoBody && m_world.isActive(carrier);
    };
    return std::any_of(it->second.bodies.begin(), it->second.bodies.end(), [&](const Piece& p) { return moving(p.body); });
}

bool RigidBreakables::chunkPresent(ObjectId id, uint32_t chunk) const { return bodyOf(id, chunk) != RigidWorld::kNoBody; }

bool RigidBreakables::chunkHeld(ObjectId id, uint32_t chunk) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || chunk >= it->second.bodyOfChunk.size()) return false;
    const int b = it->second.bodyOfChunk[chunk];
    return b >= 0 && it->second.bodies[size_t(b)].fixed;
}

RigidBreakables::BodyId RigidBreakables::bodyOf(ObjectId id, uint32_t chunk) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || chunk >= it->second.bodyOfChunk.size()) return RigidWorld::kNoBody;
    const int b = it->second.bodyOfChunk[chunk];
    return b < 0 ? RigidWorld::kNoBody : it->second.bodies[size_t(b)].body;
}

size_t RigidBreakables::bodyCount(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.bodies.size();
}

size_t RigidBreakables::sleep(ObjectId id) {
    KHY_PROFILE_SCOPE("RigidBreakables.sleep");
    size_t stopped = 0;
    for (auto& [oid, o] : m_objects) {
        if (oid != id && o.from != id) continue;
        for (Piece& p : o.bodies) {
            m_world.sleep(p.body);
            // Put to rest on purpose: the wakes it had with nothing under it start again from here (G298, PC 13 Dec, BUILD fu2:
            // KD's meteor house sleeps its wreck every frame of its 3 s hold, which used up the 3 wakes of the 4 pieces left in
            // the air, 323 kg of roofing among them; the retry 10 s later came after the test had looked).
            p.hangWakes = 0;
            ++stopped;
        }
        o.stressHeldAt = o.fracture.brokenCount();
        o.stressPending = false;
    }
    return stopped;
}

uint64_t RigidBreakables::version(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.version;
}

bool RigidBreakables::asleep(ObjectId id) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return true;
    for (const Piece& p : it->second.bodies)
        if (m_world.isActive(p.body)) return false;
    return true;
}

size_t RigidBreakables::awakeBodies(ObjectId id) const {
    size_t awake = 0;
    for (const auto& [oid, o] : m_objects) {
        if (oid != id && o.from != id) continue; // it and its crumbs, as sleep() takes them
        for (const Piece& p : o.bodies)
            if (m_world.isActive(p.body)) ++awake;
    }
    return awake;
}

uint32_t RigidBreakables::breakableSeed(uint32_t id) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    // FNV-1a over the pieces and their bonds as the object came (its roots): the same only for
    // the same cut. Pieces real fracture cuts later (Options::fracture) are left out: a host's
    // blast cuts them there and not on a client, which still follows the roots (brokenBorders).
    const Object& o = it->second;
    const RigidFracture& f = o.fracture;
    uint32_t h = 2166136261u;
    auto mix = [&h](uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            h ^= (v >> (i * 8)) & 0xFFu;
            h *= 16777619u;
        }
    };
    const size_t bonds = std::min<size_t>(o.rootBonds, f.bonds.size());
    mix(o.roots);
    mix(uint32_t(bonds));
    for (size_t k = 0; k < bonds; ++k) {
        mix(f.bonds[k].a);
        mix(f.bonds[k].b);
    }
    return h ? h : 1u;
}

size_t RigidBreakables::brokenBorderCount(uint32_t id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.fracture.brokenCount();
}

std::vector<std::pair<uint32_t, uint32_t>> RigidBreakables::brokenBorders(uint32_t id) const {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return out;
    const Object& o = it->second;
    const RigidFracture& f = o.fracture;
    if (f.chunks.size() <= o.roots) {
        for (const RigidFracture::Bond& b : f.bonds)
            if (b.broken()) out.emplace_back(b.a, b.b);
        return out;
    }
    // Real fracture cut some roots into pieces (here only, not on a client): a root border is
    // broken once no bond across it holds, between the roots or any of their pieces
    // (stepStress counts them the same way).
    std::unordered_set<uint64_t> held;
    for (const RigidFracture::Bond& b : f.bonds) {
        if (b.broken() || b.a >= o.rootOf.size() || b.b >= o.rootOf.size()) continue;
        const uint32_t ra = o.rootOf[b.a], rb = o.rootOf[b.b];
        if (ra != rb) held.insert((uint64_t(std::min(ra, rb)) << 32) | std::max(ra, rb));
    }
    for (size_t k = 0; k < o.rootBonds && k < f.bonds.size(); ++k) {
        const RigidFracture::Bond& b = f.bonds[k];
        if (!held.count((uint64_t(std::min(b.a, b.b)) << 32) | std::max(b.a, b.b))) out.emplace_back(b.a, b.b);
    }
    return out;
}

void RigidBreakables::setBreakableFollower(uint32_t id, bool follow) {
    auto it = m_objects.find(id);
    if (it != m_objects.end()) it->second.follower = follow;
}

bool RigidBreakables::follower(ObjectId id) const {
    auto it = m_objects.find(id);
    return it != m_objects.end() && it->second.follower;
}

void RigidBreakables::setParked(ObjectId id, bool parked) {
    auto it = m_objects.find(id);
    if (it != m_objects.end()) it->second.parked = parked;
}

bool RigidBreakables::parked(ObjectId id) const {
    auto it = m_objects.find(id);
    return it != m_objects.end() && it->second.parked;
}

size_t RigidBreakables::applyBrokenBorders(uint32_t id, const std::vector<std::pair<uint32_t, uint32_t>>& borders) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    Object& o = it->second;
    size_t broke = 0;
    for (const auto& [a, b] : borders) broke += o.fracture.breakBond(a, b);
    if (!broke) return 0;
    // Every body that came apart splits where it is; split() appends the
    // new bodies, so walk the old ones by their body id.
    std::vector<BodyId> old;
    old.reserve(o.bodies.size());
    for (const Piece& p : o.bodies) old.push_back(p.body);
    for (BodyId body : old)
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == body) {
                split(id, o, b, m_world.position(body), glm::vec3(0.0f), 0.0f);
                break;
            }
    trimDebris();
    return broke;
}

std::vector<RigidBreakables::BodyId> RigidBreakables::releasePart(ObjectId id, uint32_t part, const glm::vec3& push) {
    std::vector<BodyId> out;
    auto it = m_objects.find(id);
    if (it == m_objects.end() || it->second.fracture.partOfChunk.empty()) return out;
    Object& o = it->second;
    RigidFracture& f = o.fracture;
    std::vector<uint8_t> mine(f.chunks.size(), 0);
    bool any = false;
    for (uint32_t c = 0; c < f.chunks.size(); ++c)
        if (f.partOf(c) == part) {
            mine[c] = 1;
            any = true;
            f.chunks[c].anchor = false; // no longer held by the world
        }
    if (!any) return out;
    std::vector<std::pair<uint32_t, uint32_t>> borders;
    for (const RigidFracture::Bond& b : f.bonds)
        if (!b.broken() && mine[b.a] != mine[b.b]) borders.emplace_back(b.a, b.b);
    if (!borders.empty()) {
        applyBrokenBorders(id, borders);
        o.stressDirty = true;
    }
    // Its bodies: a part that was held (and had nothing to split from) is let go here.
    for (Piece& p : o.bodies) {
        if (p.chunks.empty() || !mine[p.chunks.front()]) continue;
        if (p.fixed && !isFixed(o, p.chunks)) {
            m_world.setMotion(p.body, RigidWorld::Motion::Dynamic);
            p.fixed = false;
        }
        if (glm::dot(push, push) > 0.0f) m_world.addVelocity(p.body, push);
        // It leaves rubbing the faces it was bonded to: for releaseQuiet s that is no blow to either side (no push kept up).
        if (releaseQuiet > 0.0f)
            m_bursting.push_back({ p.body, glm::vec3(0.0f), 0.0f, 0.0f, releaseQuiet, true, m_time, glm::vec3(m_world.transform(p.body)[3]) });
        out.push_back(p.body);
    }
    return out;
}

uint32_t RigidBreakables::partOfBody(ObjectId id, BodyId body, const glm::vec3& point) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return UINT32_MAX;
    const Object& o = it->second;
    uint32_t best = UINT32_MAX;
    float bd = std::numeric_limits<float>::max();
    for (const Piece& p : o.bodies) {
        if (p.body != body) continue;
        for (uint32_t c : p.chunks) {
            const glm::vec3 at = glm::vec3(chunkTransform(id, c) * glm::vec4(o.fracture.chunks[c].centre, 1.0f));
            const float d = glm::dot(at - point, at - point);
            if (d < bd) {
                bd = d;
                best = c;
            }
        }
    }
    return best == UINT32_MAX ? UINT32_MAX : o.fracture.partOf(best);
}

bool RigidBreakables::bodyHeld(ObjectId id, BodyId body) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return false;
    for (const Piece& p : it->second.bodies)
        if (p.body == body) return p.fixed;
    return false;
}

bool RigidBreakables::anchored(ObjectId id, uint32_t chunk) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || chunk >= it->second.bodyOfChunk.size()) return false;
    const int b = it->second.bodyOfChunk[chunk];
    return b >= 0 && it->second.bodies[size_t(b)].fixed;
}

std::vector<float> RigidBreakables::chunkStress(ObjectId id) const {
    std::vector<float> out;
    auto it = m_objects.find(id);
    if (it == m_objects.end() || !it->second.options.structural) return out;
    const Object& o = it->second;
    out.assign(o.fracture.chunks.size(), 0.0f);
    for (uint32_t k = 0; k < o.stress.bonds.size(); ++k) {
        if (o.stress.bonds[k].broken) continue;
        const float r = o.stress.load(k).ratio;
        out[o.stress.bonds[k].a] = std::max(out[o.stress.bonds[k].a], r);
        out[o.stress.bonds[k].b] = std::max(out[o.stress.bonds[k].b], r);
    }
    // A cut piece shows its root's.
    for (size_t c = o.roots; c < out.size() && c < o.rootOf.size(); ++c) out[c] = out[o.rootOf[c]];
    return out;
}

const StressSolver* RigidBreakables::stress(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() || !it->second.options.structural ? nullptr : &it->second.stress;
}

void RigidBreakables::setMinHitSpeed(ObjectId object, float metresPerSecond) {
    auto it = m_objects.find(object);
    if (it != m_objects.end()) it->second.options.minHitSpeed = std::max(0.0f, metresPerSecond);
}

float RigidBreakables::minHitSpeed(ObjectId object) const {
    auto it = m_objects.find(object);
    return it == m_objects.end() ? 0.0f : it->second.options.minHitSpeed;
}

void RigidBreakables::setStrengthScale(ObjectId id, float scale) {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || !it->second.options.structural) return;
    Object& o = it->second;
    const float k = std::max(scale, 1e-4f) / std::max(o.strengthScale, 1e-4f);
    o.strengthScale = std::max(scale, 1e-4f);
    for (size_t i = 0; i < o.stress.bonds.size(); ++i) {
        StressSolver::Bond& b = o.stress.bonds[i];
        const StressLimits extra = i < o.rootBonds ? jointExtra(o, uint32_t(i)) : StressLimits{ 0.0f, 0.0f, 0.0f }; // joints don't scale with sturdiness
        b.limits.compression *= k;
        b.limits.tension = (b.limits.tension - extra.tension) * k + extra.tension;
        b.limits.shear = (b.limits.shear - extra.shear) * k + extra.shear;
    }
    o.stressDirty = true;
}

RigidBreakables::ObjectId RigidBreakables::ownerOf(BodyId body) const {
    auto it = m_owner.find(body);
    return it == m_owner.end() ? 0 : it->second;
}

} // namespace khy
