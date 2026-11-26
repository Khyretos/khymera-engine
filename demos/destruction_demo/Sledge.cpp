#include "Sledge.h"

#include "DestructionDemoModule.h"
#include "PlayerBody.h"
#include "PlayerModule.h"

#include "kke/Application.h"
#include "kke/Interactions.h"
#include "kke/Log.h"
#include "kke/ParticleEffects.h"
#include "kke/RigidBreakables.h"
#include "kke/ScriptBreakables.h"
#include "kke/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace kke_destruct {

namespace {

// Kreative Destruction's grips for this model (games/kreative_destruction/interactions.json, D-51, set in
// the editor's Assets view): "top" the right hand, "bottom" the left at the handle's end, "face" the
// striking face looking along its +z.
constexpr const char* kGrips = R"({
  "POLYGON_Construction/SM_Tool_Hammer_Sledge": {
    "tags": ["tool", "twoHands"],
    "shapes": [
      { "name": "top", "kind": "grab", "pos": [0, 0, -0.18], "rot": [0, -90, -90], "half": [0.018, 0.05, 0], "hand": "power", "hands": "right" },
      { "name": "bottom", "kind": "grab", "pos": [0, 0, -0.43], "rot": [0, -90, -90], "half": [0.018, 0.05, 0], "hand": "power", "hands": "left" },
      { "name": "face", "kind": "use", "pos": [0, 0.12, 0.4], "rot": [-90, 0, 0], "half": [0.04, 0.05, 0.0] }
    ]
  }
})";

} // namespace

void Sledge::setup() {
    if (m_ready) return;
    std::map<std::string, kke::interact::Entry> entries;
    std::string error;
    if (!kke::interact::fromJson(kGrips, entries, &error) || entries.empty()) {
        kke::log::get("DestructionDemo")->warn("sledgehammer grips: {}", error);
        return;
    }
    const kke::interact::Entry& e = entries.begin()->second;
    const int top = e.find("top"), bottom = e.find("bottom"), face = e.find("face");
    if (top < 0 || bottom < 0 || face < 0) return;
    const kke::interact::Shape& t = e.shapes[size_t(top)];
    const kke::interact::Shape& b = e.shapes[size_t(bottom)];
    const glm::mat4 topFrame = t.local();
    // The lower hand's palm faces the other way round the handle (as a bat is held: KD's holdTwoHands).
    const glm::mat4 flip = glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0));
    m_item = kke::Equippable{};
    m_item.name = "sledgehammer";
    m_item.slots = kke::kBothHands;
    m_item.grips.push_back({ "top", topFrame, std::max(0.005f, t.halfSize.x), 0.05f });
    m_item.grips.push_back({ "bottom", b.local() * flip, std::max(0.005f, b.halfSize.x), 0.05f });
    // The head: the face's look, how far along the handle from the top grip, and how far ahead of its axis.
    const glm::mat4 f = e.shapes[size_t(face)].local();
    const glm::vec3 along = glm::normalize(glm::vec3(topFrame[1]));
    m_face = glm::normalize(glm::vec3(f[2]));
    const glm::vec3 off = glm::vec3(f[3]) - glm::vec3(topFrame[3]);
    m_length = std::max(0.2f, glm::dot(off, along));
    m_faceOffset = std::clamp(glm::dot(off, m_face), 0.0f, 0.3f);
    m_swing.setSide(1.0f);
    m_swing.setStyle(kke::TwoHandSwing::Style::Side);
    m_swing.gripGap = glm::length(glm::vec3(m_item.grips[0].frame[3]) - glm::vec3(m_item.grips[1].frame[3]));
    m_ready = true;
}

void Sledge::hold(PlayerBody& body, const kke::Equipment& equip, const glm::mat4& toWorld, const glm::vec3& facing, float pace, float raiseTo, float dt) {
    if (!m_ready) return;
    // Taken up in about 0.4 s; the hold follows the pace on a damped spring (KD B26: a capped rate jolted the hands).
    m_raise = std::clamp(m_raise + (raiseTo > m_raise ? dt : -dt) * 2.5f, 0.0f, 1.0f);
    constexpr float w = 18.0f;
    m_paceVel += (w * w * (pace - m_pace) - 2.0f * w * m_paceVel) * dt;
    m_pace += m_paceVel * dt;
    m_swing.setHold(m_pace, false);
    kke::TwoHandHeld held;
    held.equip = &equip;
    held.item = &m_item;
    held.topSide = 1;
    held.support = 1;
    held.face = m_face;
    held.length = m_length;
    kke::TwoHandFrame frame;
    frame.facing = facing;
    frame.toWorld = toWorld;
    frame.raise = m_raise;
    for (int s = 0; s < 2; ++s) {
        frame.shoulderWorld[s] = body.shoulder(s);
        frame.armReach[s] = body.armLength(s);
    }
    const kke::TwoHandTargets t = kke::twoHandTargets(m_swing, held, frame);
    m_itemWorld = t.itemWorld;
    body.hand(1, t.hand[1], t.elbow[1], t.handTurn[1]); // the top hand
    if (t.raised > 0.6f) body.hand(0, t.hand[0], t.elbow[0], t.handTurn[0]);
}

bool Sledge::start(bool overhead, const glm::vec3& feet, const glm::vec3& facing, const std::optional<glm::vec3>& target, const glm::vec3& face) {
    if (!m_ready || m_swing.active() || m_raise < 1.0f) return false;
    m_swing.setStyle(overhead ? kke::TwoHandSwing::Style::Overhead : kke::TwoHandSwing::Style::Side);
    std::optional<glm::vec3> targetBody;
    glm::vec3 faceBody(0.0f, 0.0f, 1.0f);
    if (target) {
        const kke::TwoHandStance st = kke::twoHandStanceHere(feet, facing, *target, face);
        targetBody = st.targetBody;
        faceBody = st.faceBody;
    }
    // KD's PlayerBody::swingTwoHands: aimed at the target, else at a point ahead at chest height.
    m_swing.aim(targetBody ? *targetBody : glm::vec3(0.35f * m_swing.side, 1.25f, 0.9f), faceBody, m_length, m_faceOffset);
    m_swing.solid = targetBody.has_value();
    if (!targetBody) m_swing.reached = true;
    m_swing.start(seconds, hitAt);
    m_target = target;
    return true;
}

bool Sledge::advance(float dt) {
    if (!m_swing.active()) return false;
    const float before = m_swing.t;
    m_swing.advance(dt);
    const float now = m_swing.active() ? m_swing.t : m_swing.seconds;
    return before < m_swing.hitAt && now >= m_swing.hitAt;
}

} // namespace kke_destruct

// ---- the demo's side: when it is out, a press starts a swing, the head's landing breaks things ----

namespace kke_destruct {

bool DestructionDemoModule::sledgeOut() const {
    return m_tool == kSledge && m_scene != kCar && !m_inCrane && m_player && m_player->body() && !m_player->firstPerson() && m_equipBuilt;
}

// Aimed where the crosshair is (KD D-46: "you always swing toward where you're looking"), when that is within
// reach of the chest; else a swing through the air ahead.
void DestructionDemoModule::sledgeSwing(bool overhead) {
    if (!sledgeOut() || !m_rigid) return;
    m_sledge.setup();
    const kke::Camera& cam = m_app->camera();
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    const kke::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(cam.position, dir, 60.0f, solidOnly());
    const glm::vec3 feet = m_player->feet(), chest = feet + glm::vec3(0.0f, 1.2f, 0.0f);
    std::optional<glm::vec3> target;
    glm::vec3 face(0.0f);
    if (h.hit && glm::length(h.point - chest) <= m_sledge.reach) {
        target = h.point;
        face = -h.normal;
    }
    // The body turns to where the camera looks for the swing (updateTools: face): the stance is worked out for that.
    glm::vec3 facing(dir.x, 0.0f, dir.z);
    facing = glm::length(facing) > 1e-4f ? glm::normalize(facing) : m_player->facing();
    if (m_sledge.start(overhead, feet, facing, target, face) && std::getenv("KKE_DESTRUCT_DEBUG"))
        std::printf("[destruct] sledge: %s swing, %s\n", overhead ? "overhead" : "level", target ? "at the crosshair" : "through the air");
}

void DestructionDemoModule::sledgeUpdate(float dt) {
    m_sledgeDt = dt;
    if (m_sledge.advance(dt)) sledgeLand();
    PlayerBody* body = m_player ? m_player->body() : nullptr;
    if (body && sledgeOut() && m_sledge.swinging()) { // a low blow bows the body (after updateBreakerBody's lean, which is 0 here)
        glm::vec3 f = m_player->facing();
        f.y = 0.0f;
        f = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(0, 0, -1);
        body->bend(m_sledge.bowNow(), glm::normalize(glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f))));
    }
}

// The head lands: looked for again from the chest (the wall may have lost pieces since), then the engine's
// sledgehammer blow, kke::RigidBreakables::crackHit (as sledgeHit and Chaos Buddies): it cuts the stone round
// the hit and opens the crack, deeper on the same spot each blow, and about the fifth throws the pieces out
// along the swing. Not a blast: that blew a metre out of the slab each hit, and the player fell through it.
void DestructionDemoModule::sledgeLand() {
    if (!m_player || !m_rigid || !m_breakables) return;
    const std::optional<glm::vec3>& aimed = m_sledge.target();
    if (!aimed) return; // through the air
    const glm::vec3 chest = m_player->feet() + glm::vec3(0.0f, 1.2f, 0.0f);
    const glm::vec3 to = *aimed - chest;
    if (glm::length(to) < 0.05f) return;
    const kke::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(chest, glm::normalize(to), glm::length(to) + 0.25f, solidOnly());
    if (!h.hit) return;
    uint32_t object = 0, chunk = 0;
    const Stuff& st = stuffAt(h.body, h.point, &object, &chunk);
    const char* sound = std::strstr(st.name, "wood") ? "impact.wood" : std::strstr(st.name, "steel") || std::strstr(st.name, "metal") ? "impact.metal"
                       : std::strstr(st.name, "glass") ? "impact.glass" : "impact.stone";
    playEvent(sound, m_sndHammer[0], h.point, 1.0f, 40.0f, m_rng.range(0.9f, 1.0f));
    // Into the surface from the hands, not along the camera (behind and above).
    glm::vec3 into = to;
    if (glm::dot(into, -h.normal) <= 0.1f * glm::length(into)) into = -h.normal;
    const kke::RigidBreakables::CrackHit hit = m_breakables->rigid().crackHit(h.point, glm::normalize(into), m_sledge.impulse * m_sledgePower, 0.3f);
    m_fx->smoke(h.point + h.normal * 0.05f, h.normal * 0.8f, st.chip, 0.2f + 0.04f * float(hit.hits), 1.6f, 0.5f);
    if (m_chipsOn) spawnChips(h.point, h.normal, glm::normalize(to), st.chip, 3 + hit.hits, 0.03f);
    m_player->shake(hit.flew ? 0.02f : 0.008f);
    if (!hit.object) return;
    ++m_sledgeHits;
    if (std::getenv("KKE_DESTRUCT_DEBUG"))
        std::printf("[destruct] sledge hit %d on the spot at %.2f %.2f %.2f on %s: %zu cut, %zu in the crack, %.0f%% through%s, %zu thrown\n", hit.hits,
                    double(h.point.x), double(h.point.y), double(h.point.z), st.name, hit.cut, hit.cracked, double(hit.depth) * 100.0,
                    hit.through ? " (through: the next hit breaks it out)" : "", hit.flew);
}

} // namespace kke_destruct
