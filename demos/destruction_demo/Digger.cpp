// Row 24: the excavator breaker you drive. Synty's mini excavator (POLYGON_Construction SK_Veh_Excavator_02) with its
// hydraulic breaker (SK_Veh_Excavator_02_Breaker_01) where the bucket goes, parked beside the jackhammer street: walk up
// and press interact to get in, the move stick drives it on its tracks (up/down forward and back, left/right turns it on
// the spot), fire held hammers the road under the chisel, aim held lifts the arm off it. The camera goes round the machine
// as round the crane (the mouse turns it, the wheel brings it in). The blows are the hand breaker's (hammerBlow) at
// m_diggerPower times its work, straight down the chisel. The tracks stay on what is under them (rays at the four corners
// of the tracks, the highest wins), so it climbs onto the street and stands on it.
// While you drive, you stand where you got in (as in the crane's cab); getting out puts you beside the machine. It has no
// body in the physics yet: rubble doesn't push it and it doesn't push rubble; a wall stops it (more than 0.4 m up).
// Step 1 of the row: the arm is one piece with the machine (Synty's model has no bones); its boom, stick and slew as
// joints of a vehicle rig (interactions.json, Animation Studio > Object > Vehicle) come once the model's parts are named.
// Without POLYGON_Construction: nothing to drive (logged). Off: KHY_DESTRUCT_DIGGER=0.

#include "DestructionDemoModule.h"
#include "PlayerModule.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/ParticleEffects.h"
#include "khy/ScriptBreakables.h"
#include "khy/ModelAsset.h"
#include "khy/Window.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace khy_destruct {

namespace {

const glm::vec3 kUp(0.0f, 1.0f, 0.0f);
// The tracks' footprint in the model's own space (+X its front, the arm's way): from the vehicle.spawn wheel lines of
// BUILD 4e75014fb (wheels 0.22 m, 0.45 m either side, 0.73 m ahead of and 0.58 m behind its middle).
constexpr float kTrackFront = 0.95f, kTrackBack = -0.80f, kTrackSide = 0.59f;
constexpr float kDriveSpeed = 1.2f; // m/s at full stick (a mini digger crawls)
constexpr float kTurnRate = 35.0f;  // degrees a second on the spot
constexpr float kArmLift = 0.45f;   // m the arm lifts the breaker off the road while aim is held
constexpr float kJab = 0.12f;       // m the chisel goes in and out with each blow
constexpr float kReachDown = 0.8f;  // m under the tracks the arm can still put the chisel

} // namespace

glm::mat4 DestructionDemoModule::diggerPlace() const {
    return glm::rotate(glm::translate(glm::mat4(1.0f), m_digger.pos), glm::radians(m_digger.yaw), kUp);
}

void DestructionDemoModule::removeDigger() {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (models) {
        if (m_digger.bodyInst) models->remove(m_digger.bodyInst);
        if (m_digger.toolInst) models->remove(m_digger.toolInst);
    }
    m_digger.bodyInst = m_digger.toolInst = 0;
    removeDiggerRider();
}

// The machine beside the street (its front toward it), once its models are loaded: on the street scene's load.
void DestructionDemoModule::placeDigger() {
    removeDigger();
    if (!m_diggerOn || m_scene != kStreet) return;
    auto* models = m_app->getModule<khy::ModelModule>();
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!models || !scripts) return;
    if (!m_digger.tried) {
        m_digger.tried = true;
        std::string why;
        m_digger.body = scripts->loadAsset("POLYGON_Construction/SK_Veh_Excavator_02", &why);
        if (!m_digger.body) khy::log::get(name())->info("digger: POLYGON_Construction/SK_Veh_Excavator_02 not loaded ({}): no excavator on the street", why);
        why.clear();
        m_digger.tool = scripts->loadAsset("POLYGON_Construction/SK_Veh_Excavator_02_Breaker_01", &why);
        if (!m_digger.tool) khy::log::get(name())->info("digger: the breaker SK_Veh_Excavator_02_Breaker_01 not loaded ({}): the excavator hammers with no breaker drawn", why);
        // The breaker's mount (the middle of its top) and its chisel's point (its lowest point), from its mesh.
        if (const khy::ModelData* t = m_digger.tool ? models->model(m_digger.tool) : nullptr) {
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const khy::ModelMesh& mesh : t->meshes)
                for (const khy::ModelVertex& v : mesh.vertices) { lo = glm::min(lo, v.position); hi = glm::max(hi, v.position); }
            if (hi.y > lo.y) {
                m_digger.toolTop = glm::vec3(0.5f * (lo.x + hi.x), hi.y, 0.5f * (lo.z + hi.z));
                m_digger.toolLength = hi.y - lo.y;
                khy::log::get(name())->info("digger: the breaker is {:.2f} m long, {:.2f} x {:.2f} m across", double(hi.y - lo.y), double(hi.x - lo.x), double(hi.z - lo.z));
            }
        }
    }
    if (!m_digger.body) return;
    // 4 m to the street's left, facing it (+X along +x).
    m_digger.yaw = 0.0f;
    m_digger.pos = m_streetCentre + glm::vec3(-4.2f, 0.0f, 0.0f);
    m_digger.pos.y = diggerGround(m_digger.pos, m_digger.yaw);
    m_digger.bodyInst = models->spawn(m_digger.body);
    if (m_digger.tool) m_digger.toolInst = models->spawn(m_digger.tool);
    m_digger.blows = m_digger.hits = 0;
    m_digger.broken = 0;
    m_digger.clock = m_digger.jab = m_digger.lift = m_digger.time = 0.0f;
    m_digger.tipY = diggerTipGround();
    m_digger.camYaw = -90.0f;
    placeDiggerModels();
}

// The highest ground under the four corners of the tracks at `at` turned `yaw`: what the machine stands on.
float DestructionDemoModule::diggerGround(const glm::vec3& at, float yaw) const {
    const glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(at.x, 0.0f, at.z)), glm::radians(yaw), kUp);
    float best = -1e9f;
    for (const float x : { kTrackFront, kTrackBack })
        for (const float z : { -kTrackSide, kTrackSide }) {
            const glm::vec3 p = glm::vec3(place * glm::vec4(x, 0.0f, z, 1.0f));
            const khy::RigidWorld::RayHit h = m_rigid->world().raycast(glm::vec3(p.x, at.y + 2.0f, p.z), -kUp, 6.0f, solidOnly());
            if (h.hit) best = std::max(best, h.point.y);
        }
    return best > -1e8f ? best : at.y;
}

// What is under the chisel: the highest solid thing under the arm's end (m_diggerTip, the model's own space), no deeper
// than kReachDown under the tracks (the arm's reach). The chisel rests on it, and follows it down as the road breaks.
float DestructionDemoModule::diggerTipGround() const {
    const glm::vec3 at = glm::vec3(diggerPlace() * glm::vec4(m_diggerTip.x, 0.0f, m_diggerTip.z, 1.0f));
    const khy::RigidWorld::RayHit h = m_rigid->world().raycast(glm::vec3(at.x, m_digger.pos.y + 2.0f, at.z), -kUp, 2.0f + kReachDown, solidOnly());
    return h.hit ? h.point.y : m_digger.pos.y - kReachDown;
}

// The breaker's mount in world space now: over the arm's end, the chisel's point resting on what is under it, lifted
// while aim is held, jabbing down with each blow.
glm::vec3 DestructionDemoModule::diggerMount() const {
    const glm::vec3 at = glm::vec3(diggerPlace() * glm::vec4(m_diggerTip.x, 0.0f, m_diggerTip.z, 1.0f));
    return glm::vec3(at.x, m_digger.tipY + m_digger.toolLength + kArmLift * m_digger.lift - kJab * m_digger.jab, at.z);
}

void DestructionDemoModule::placeDiggerModels() {
    auto* models = m_app->getModule<khy::ModelModule>();
    if (!models || !m_digger.bodyInst) return;
    const glm::mat4 place = diggerPlace();
    models->setTransform(m_digger.bodyInst, place);
    if (m_digger.toolInst) {
        // hanging straight down from the mount, turned with the machine
        glm::mat4 tool = glm::translate(glm::mat4(1.0f), diggerMount());
        tool = glm::rotate(tool, glm::radians(m_digger.yaw), kUp);
        models->setTransform(m_digger.toolInst, glm::translate(tool, -m_digger.toolTop));
    }
}

void DestructionDemoModule::updateDigger(float dt) {
    if (!m_digger.bodyInst || m_scene != kStreet) return;
    // KHY_DESTRUCT_DIGGER=drive: headless films: in from the start, forward onto the street for 2.5 s, then hammering,
    // turning a little.
    static const bool autoDrive = [] { const char* e = std::getenv("KHY_DESTRUCT_DIGGER"); return e && std::string(e) == "drive"; }();
    // In and out: interact within 4 m of it.
    if ((pressed("interact") || (autoDrive && !m_digger.in && m_digger.time == 0.0f)) && !m_inCrane) {
        if (m_digger.in) {
            removeDiggerRider();
        } else if (autoDrive || (m_player && glm::length(m_player->feet() - m_digger.pos) < 4.0f)) {
            m_digger.in = true;
            if (m_player) m_player->setControlsTaken(true);
            const glm::vec3 off = m_app->camera().position - m_digger.pos;
            m_digger.camYaw = glm::degrees(std::atan2(off.x, off.z));
            khy::log::get(name())->info("digger: in (move drives, fire hammers, aim lifts the arm)");
        }
    }
    if (!m_digger.in || !m_input) {
        placeDiggerModels();
        return;
    }
    m_digger.time += dt;
    glm::vec2 stick = m_input->map(0).axis2("move");
    bool hammer = held("fire"), lift = held("aim");
    if (autoDrive) {
        stick = m_digger.time < 2.5f ? glm::vec2(0.0f, 1.0f) : glm::vec2(std::sin(m_digger.time * 0.4f) * 0.35f, 0.0f);
        hammer = m_digger.time >= 2.5f;
        lift = false;
    }
    // Drive: forward along its +X, turning on the spot (tracks); it can hammer while it creeps.
    const float ahead = stick.y * kDriveSpeed * dt;
    m_digger.yaw -= stick.x * kTurnRate * dt;
    glm::vec3 next = m_digger.pos + glm::vec3(diggerPlace() * glm::vec4(ahead, 0.0f, 0.0f, 0.0f));
    next.y = m_digger.pos.y;
    const float ground = diggerGround(next, m_digger.yaw);
    if (ground - m_digger.pos.y < 0.4f) { // a step it can climb (the street's 0.33 m edge, a kerb); not a wall
        m_digger.pos = next;
        m_digger.pos.y += (ground - m_digger.pos.y) * std::min(1.0f, dt * 8.0f);
    }
    m_digger.lift += ((lift ? 1.0f : 0.0f) - m_digger.lift) * std::min(1.0f, dt * 4.0f);
    m_digger.jab = std::max(0.0f, m_digger.jab - dt * 12.0f);
    // the chisel settles onto what is under it (down into the hole it makes, up onto a kerb)
    m_digger.tipY += (diggerTipGround() - m_digger.tipY) * std::min(1.0f, dt * 10.0f);
    if (hammer && m_digger.lift < 0.2f) {
        m_digger.clock -= dt;
        if (m_digger.clock <= 0.0f) {
            const float rate = std::max(m_diggerRate, 1.0f);
            m_digger.clock += 1.0f / rate;
            if (m_digger.clock < 0.0f) m_digger.clock = 0.0f;
            m_digger.jab = 1.0f;
            const float perBlow = m_hammerPower * 15.0f / rate * m_diggerPower;
            const glm::vec3 mount = diggerMount();
            const glm::vec3 tip(mount.x, m_digger.tipY, mount.z); // where the chisel rests: the blow goes down from just over it
            m_wear->scale = m_toughness;
            const Blow b = hammerBlow(m_rigid->world(), *m_breakables, *m_wear, tip + kUp * 0.3f, -kUp, 0.7f, perBlow);
            ++m_digger.blows;
            if (b.hit) {
                ++m_digger.hits;
                m_digger.broken += b.broke.size();
                const Stuff& st = stuff(b.material);
                playEvent("tool.jackhammer", m_sndHammer[size_t(m_hammerSound++ % 3)], b.point, 1.0f, 50.0f, m_rng.range(0.82f, 0.92f));
                m_fx->smoke(b.point + b.normal * 0.03f, b.normal * 0.8f, st.chip, 0.16f, 1.6f, 0.5f);
                if (b.object) {
                    if (m_chipsOn && m_rng.chance(0.6f)) spawnChips(b.point, b.normal, -kUp, st.chip, 1 + int(m_rng.below(3)), 0.04f);
                    dustFrom(b.broke, b.normal);
                    if (m_digger.hits % 3 == 0) mark(b.point, b.normal, "crack", 0.22f, b.body);
                }
            }
            if (std::getenv("KHY_DESTRUCT_DEBUG") || (autoDrive && m_digger.blows % 30 == 0))
                std::printf("[destruct] digger: blow %d at %.2f %.2f %.2f, %s, %zu broken so far\n", m_digger.blows, double(tip.x), double(tip.y), double(tip.z),
                            b.hit ? b.material.c_str() : "nothing under the chisel", m_digger.broken);
        }
    } else {
        m_digger.clock = 0.0f;
    }
    placeDiggerModels();
}

void DestructionDemoModule::removeDiggerRider() {
    if (!m_digger.in) return;
    m_digger.in = false;
    if (m_player) {
        m_player->setControlsTaken(false);
        m_player->teleport(m_digger.pos + glm::vec3(diggerPlace() * glm::vec4(0.0f, 0.0f, -1.6f, 0.0f)) + kUp * 0.1f);
    }
}

void DestructionDemoModule::diggerCamera() {
    if (!m_digger.in || !m_input) return;
    const glm::vec2 look = m_input->map(0).axis2("look");
    m_digger.camYaw -= look.x * 0.15f;
    m_digger.camPitch = std::clamp(m_digger.camPitch + look.y * 0.12f, 5.0f, 75.0f);
    m_digger.camDist = std::clamp(m_digger.camDist - m_app->window().mouseState().scrollDelta * 0.8f, 3.5f, 25.0f);
    const glm::vec3 target = m_digger.pos + glm::vec3(diggerPlace() * glm::vec4(1.4f, 0.0f, 0.0f, 0.0f)) + kUp * 1.0f;
    const float yaw = glm::radians(m_digger.camYaw), pitch = glm::radians(m_digger.camPitch);
    glm::vec3 eye = target + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * m_digger.camDist;
    eye.y = std::max(eye.y, m_digger.pos.y + 0.8f);
    m_app->camera().position = eye;
    m_app->camera().target = target;
}

} // namespace khy_destruct
