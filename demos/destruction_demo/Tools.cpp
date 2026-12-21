// The destruction demo's tools in the hands (Kees 2026-11-13: "I do not know
// how to set it off ... use the gun models we already have ... I would like
// physical bullets ... use the jackhammer that is in the construction set").
//
// Third person over the shoulder. Each tool is a Synty model in the
// character's hands (Arsenal.h): the guns in the right palm with the left
// hand on the handguard (or cupping a pistol's grip), the arms in
// Quaternius' pistol poses, aimed with the camera's pitch; the grenade and
// the ball thrown from the hand with the throw clip; the C4 stuck where a
// green copy of it shows, set off with the walkie-talkie in the left hand
// after a beep; the breaker standing on the ground in front of the
// character, both hands on its handles, lifting and dropping onto its
// chisel with every blow. Shots: a flash, a sound, a kick, a spent case
// flying out, a streak along the bullet's path (khy::ShotTrails), its head
// a glowing dot; slow motion (the panel) shows the bullet itself.
#include "DestructionDemoModule.h"

#include "khy/MaterialLibrary.h"
#include "khy/Steps.h"
#include "khy/Parse.h"
#include "khy/GameData.h"
#include "khy/modules/ScriptModule.h"
#include "PlayerBody.h"
#include "PlayerModule.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/ParticleEffects.h"
#include "khy/ParticleLibrary.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/ScriptBreakables.h"
#include "khy/SphereImpostors.h"
#include "khy/WeaponSounds.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/ThumbnailModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace khy_destruct {

using starter::PlayerBody;

namespace {

constexpr size_t kMaxCases = 60;
constexpr float kCaseLife = 8.0f;   // s a spent case lies before it goes
constexpr float kC4Reach = 2.4f;    // m from the chest a charge can be stuck on
constexpr float kBreakerLift = 0.06f; // m the breaker jumps off the chisel between blows
const glm::vec3 kUp(0.0f, 1.0f, 0.0f);

// A frame: origin, +Y along `y`, +Z toward `z` (made square to y), +X = y x z.
glm::mat4 frame(const glm::vec3& origin, glm::vec3 y, glm::vec3 z) {
    y = glm::normalize(y);
    z = glm::normalize(z - y * glm::dot(z, y));
    const glm::vec3 x = glm::cross(y, z);
    return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(origin, 1.0f));
}

// The rotation taking unit `a` to unit `b`.
glm::quat turnTo(const glm::vec3& a, const glm::vec3& b) {
    const float c = glm::clamp(glm::dot(a, b), -1.0f, 1.0f);
    if (c > 0.9999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 axis = glm::cross(a, b);
    if (glm::length(axis) < 1e-6f) axis = std::fabs(a.x) < 0.9f ? glm::cross(a, glm::vec3(1, 0, 0)) : glm::cross(a, glm::vec3(0, 1, 0));
    return glm::angleAxis(std::acos(c), glm::normalize(axis));
}

// An angle about +Y that glm::rotate turns +X into `v` by (level vectors).
float yawOf(const glm::vec3& v) { return std::atan2(-v.z, v.x); }

glm::mat3 unscaled(const glm::mat4& m) {
    return glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])));
}

// One step of `value` toward `target` the way a person moves (task 132e,
// Kees: "a muscle or a person cannot move within a certain speed"): its
// speed never past `maxSpeed`, and that speed changes by at most
// `maxAccel` a second, so it neither jumps nor snaps to a stop; it slows
// down in time to stop on the target.
float humanStep(float value, float& speed, float target, float maxSpeed, float maxAccel, float dt) {
    const float gap = target - value;
    const float want = std::copysign(std::min(maxSpeed, std::sqrt(2.0f * maxAccel * std::fabs(gap))), gap);
    speed += std::clamp(want - speed, -maxAccel * dt, maxAccel * dt);
    const float next = value + speed * dt;
    if ((target - value) * (target - next) <= 0.0f) { // there (or it would go past)
        speed = 0.0f;
        return target;
    }
    return next;
}

// KHY_DESTRUCT_SPEED: "speed[@from[-to]]" (frames).
struct SpeedSwitch {
    float speed = 0.0f; // 0 = not set
    int from = 1, to = 0;
};
SpeedSwitch speedSwitch(const char* e) {
    SpeedSwitch s;
    if (!e) return s;
    float speed = 0.0f;
    int from = 1, to = 0;
    // "<speed>[@<from frame>[-<to frame>]]"
    std::string_view fields = e;
    int n = 0;
    if (const std::optional<float> parsedSpeed = khy::takeNumber<float>(fields)) {
        speed = *parsedSpeed;
        n = 1;
        if (khy::takeChar(fields, '@')) {
            if (const std::optional<int> parsedFrom = khy::takeNumber<int>(fields)) {
                from = *parsedFrom;
                n = 2;
                if (khy::takeChar(fields, '-'))
                    if (const std::optional<int> parsedTo = khy::takeNumber<int>(fields)) {
                        to = *parsedTo;
                        n = 3;
                    }
            }
        }
    }
    if (n < 1 || !(speed > 0.0f)) {
        std::printf("[destruct] KHY_DESTRUCT_SPEED='%s' not understood (want e.g. 0.05 or 0.05@240 or 0.05@240-600)\n", e);
        return s;
    }
    s.speed = std::clamp(speed, 0.02f, 1.0f);
    s.from = n >= 2 ? std::max(from, 1) : 1;
    s.to = n >= 3 ? to : 0;
    std::printf("[destruct] game speed x%.2f from frame %d%s\n", double(s.speed), s.from, s.to > s.from ? (" to frame " + std::to_string(s.to)).c_str() : "");
    return s;
}

bool autofireRun() {
    static const bool on = std::getenv("KHY_DESTRUCT_AUTOFIRE") != nullptr;
    return on;
}

} // namespace

void DestructionDemoModule::loadTools() {
    m_models = m_app->getModule<khy::ModelModule>();
    m_audio = m_app->getModule<khy::AudioModule>();
    m_fxLib = std::make_unique<khy::ParticleLibrary>(*m_fx);
    m_glowBalls = std::make_unique<khy::SphereImpostorRenderer>(*m_app);
    m_sndPistol = khy::synthShot(0.03f, 110.0f, 0.22f, 0x7654321u);
    m_sndRifle = khy::synthShot(0.05f, 70.0f, 0.35f, 0x1234567u);
    m_sndFifty = khy::synthShot(0.08f, 50.0f, 0.6f, 0x0f1f2f3u);
    m_sndBoom = khy::synthBoom(0x2468aceu);
    m_sndBeep = khy::synthBeep(2600.0f, 0.05f);
    m_sndArm = khy::synthBeep(1500.0f, 0.3f);
    m_sndClick = khy::synthClicks({ 0.0f, 0.07f }, 0x13579bdu);
    m_sndThrow = khy::synthClicks({ 0.0f }, 0x0badf00u);
    for (size_t i = 0; i < m_sndHammer.size(); ++i) m_sndHammer[i] = khy::synthHammerBlow(0x51a3u + uint32_t(i) * 977u);
    // A light of our own for flashes: the last free key slot.
    khy::Lighting& lights = m_app->lighting();
    for (int i = khy::Lighting::kMaxLights - 1; i >= 1 && m_flashSlot < 0; --i)
        if (!lights.lights[size_t(i)].enabled) m_flashSlot = i;
    if (!m_models) return;
    {
        // Row 26: which pack files the tools are is data (data/arsenal.json, the editor's Game data): its "look" (or
        // KHY_DESTRUCT_TOOL_LOOK=<look>), the "fallback" look's files after them. KHY_OPTION_DESTRUCT_TOOL_LOOK=off: the
        // fallback look only (POLYGON_BattleRoyale and POLYGON_Construction, as before).
        nlohmann::json data = nlohmann::json::object();
        std::string why;
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        khy::GameData* files = scripts ? scripts->gameData() : nullptr;
        if (!files || !files->load("arsenal", data, &why)) {
            khy::log::get(name())->warn("tools: data/arsenal.json not read ({}): every tool is blocks", files ? why : std::string("no script module"));
            data = nlohmann::json::object();
        }
        if (khy::GameData::likesOn()) khy::GameData::fillLikes(data);
        std::string look = data.value("look", std::string());
        if (const char* e = std::getenv("KHY_DESTRUCT_TOOL_LOOK"); e && *e) look = e;
        const char* off = std::getenv("KHY_OPTION_DESTRUCT_TOOL_LOOK");
        if (look.empty() || (off && (std::string(off) == "off" || std::string(off) == "0"))) look = data.value("fallback", std::string());
        m_arsenal.load(*m_models, data, look);
    }
    // The tool wheel's pictures and a line on each (Kees 2026-11-25: icons on the ring, not words; the one
    // pointed at large in the middle with what it does). Each is a snapshot of the model held in the hand.
    if (m_controls) {
        static constexpr int kPieceOf[kToolCount] = { -1, Arsenal::Pistol, Arsenal::Rifle, Arsenal::Breaker, Arsenal::Fifty,
                                                      Arsenal::Grenade, Arsenal::C4, Arsenal::Grenade, Arsenal::Sledge };
        m_controls->itemDetails(
            [this](int t) -> std::string {
                auto* thumbs = m_app->getModule<khy::ThumbnailModule>();
                if (!thumbs || !m_models || t < 0 || t >= kToolCount) return {};
                if (kPieceOf[t] < 0) { // the steel ball: a sphere made here
                    static const khy::ModelData ball = [] {
                        khy::ModelData d;
                        d.materials.resize(1);
                        d.materials[0].name = "steel";
                        d.materials[0].baseColor = glm::vec3(0.55f, 0.56f, 0.6f);
                        d.materials[0].metallic = 0.9f;
                        d.materials[0].roughness = 0.35f;
                        d.meshes.resize(1);
                        khy::ModelMesh& m = d.meshes[0];
                        const int rings = 16, segs = 24;
                        for (int r = 0; r <= rings; ++r)
                            for (int k = 0; k <= segs; ++k) {
                                const float th = glm::pi<float>() * float(r) / float(rings), ph = glm::two_pi<float>() * float(k) / float(segs);
                                khy::ModelVertex v;
                                v.normal = glm::vec3(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
                                v.position = v.normal * 0.5f;
                                m.vertices.push_back(v);
                            }
                        for (int r = 0; r < rings; ++r)
                            for (int k = 0; k < segs; ++k) {
                                const uint32_t a = uint32_t(r * (segs + 1) + k), b = a + uint32_t(segs + 1);
                                m.indices.insert(m.indices.end(), { a, a + 1, b, a + 1, b + 1, b });
                            }
                        d.boundsMin = glm::vec3(-0.5f);
                        d.boundsMax = glm::vec3(0.5f);
                        return d;
                    }();
                    return thumbs->pictureFileOf("destruction_demo:ball", ball);
                }
                const Arsenal::Piece& p = m_arsenal.piece(Arsenal::Item(kPieceOf[t]));
                const khy::ModelData* d = m_models->model(p.model);
                return d ? thumbs->pictureFileOf("destruction_demo:" + std::to_string(kPieceOf[t]) + ":" + p.asset, *d) : std::string();
            },
            { "Throw a heavy steel ball: it knocks bricks loose where it lands.",
              "One shot a press: small holes, chips fly.",
              "Faster, harder shots: deeper holes, thin walls go through.",
              "Hold to hammer the ground in front of you: concrete cracks and breaks up.",
              "The big one: punches through walls and plates.",
              "Throw it: it goes off after a few seconds and throws the pieces round it.",
              "Stick it on (close) or throw it; the detonator sets every charge off at once.",
              "Throw it: it goes off where it hits.",
              "Swing it: the same spot cracks deeper each hit, then breaks out." });
    }
    // How each is held (khy::Equippable grips, item space).
    for (int g = Arsenal::Pistol; g <= Arsenal::Fifty; ++g) {
        const khy::GunFit& f = m_arsenal.gun(Arsenal::Item(g));
        khy::Equippable& e = m_items[size_t(g)];
        e.name = "gun";
        // The right palm round the pistol grip: thumb side up the raked
        // grip toward the slide, the palm facing left through it.
        e.grips.push_back({ "main", frame(f.grip, f.up + f.forward * 0.3f, -f.right), 0.016f, 0.05f });
        if (f.longGun) // the left palm up under the handguard
            e.grips.push_back({ "support", frame(f.foregrip, f.forward, f.up + f.right * 0.3f), 0.022f, 0.08f });
        else // the left hand cups the right, from the left
            e.grips.push_back({ "support", frame(f.grip - f.right * 0.022f - f.up * 0.012f, f.up + f.forward * 0.3f, f.right), 0.018f, 0.04f });
    }
    {
        // The sledgehammer: the right hand near the end of the handle, away from the head, the head up and out.
        const Arsenal::Piece& p = m_arsenal.piece(Arsenal::Sledge);
        const glm::vec3 size = p.hi - p.lo;
        const int longest = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
        // The head is the end with the widest cross-section (its points spread most across the handle).
        float spreadLo = 0.0f, spreadHi = 0.0f;
        for (const glm::vec3& v : p.points) {
            const float t = (v[longest] - p.lo[longest]) / std::max(size[longest], 1e-4f);
            glm::vec3 a = v - (p.lo + p.hi) * 0.5f;
            a[longest] = 0.0f;
            if (t < 0.2f) spreadLo = std::max(spreadLo, glm::length(a));
            else if (t > 0.8f) spreadHi = std::max(spreadHi, glm::length(a));
        }
        const bool headHigh = p.points.empty() || spreadHi >= spreadLo;
        glm::vec3 y(0.0f);
        y[longest] = headHigh ? 1.0f : -1.0f;
        glm::vec3 grip = (p.lo + p.hi) * 0.5f;
        grip[longest] = headHigh ? p.lo[longest] + 0.14f * size[longest] : p.hi[longest] - 0.14f * size[longest];
        khy::Equippable& e = m_items[Arsenal::Sledge];
        e.name = "sledgehammer";
        const glm::vec3 z = longest == 1 ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        e.grips.push_back({ "main", frame(grip, y, z), 0.018f, 0.05f });
    }
    for (int i : { int(Arsenal::Grenade), int(Arsenal::C4), int(Arsenal::Detonator), int(Arsenal::Bullet) }) {
        const Arsenal::Piece& p = m_arsenal.piece(Arsenal::Item(i));
        const glm::vec3 size = p.hi - p.lo;
        khy::Equippable& e = m_items[size_t(i)];
        e.name = "thing";
        // Held across its thinnest side, its long side along the palm.
        const int longest = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
        glm::vec3 y(0.0f);
        y[longest] = 1.0f;
        const glm::vec3 z = longest == 1 ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        e.grips.push_back({ "main", frame((p.lo + p.hi) * 0.5f, y, z), 0.5f * std::min({ size.x, size.y, size.z }), 0.5f * size[longest] });
    }
    for (size_t i = 0; i < Arsenal::kCount; ++i) {
        m_held[i] = m_models->spawn(m_arsenal.piece(Arsenal::Item(i)).model);
        m_models->setVisible(m_held[i], false);
        m_models->setOverlayEnabled(m_held[i], false);
    }
    m_ghost = m_models->spawn(m_arsenal.piece(Arsenal::C4).model);
    m_models->setVisible(m_ghost, false);
    m_models->setOverlayEnabled(m_ghost, false);
    m_models->setTint(m_ghost, glm::vec3(0.4f, 1.8f, 0.5f)); // green: it would stick there
    if (PlayerBody* body = m_player ? m_player->body() : nullptr) {
        body->beforeIk = [this](const std::vector<glm::mat4>& bones, const glm::mat4& toWorld) { holdTools(bones, toWorld); };
        body->afterIk = [this](const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld) { closeHands(rig, pose, toWorld); };
    }
}

int DestructionDemoModule::heldItem() const {
    if (m_scene == kCar || m_inCrane) return -1;
    switch (m_tool) {
    case kPistol: return Arsenal::Pistol;
    case kRifle: return Arsenal::Rifle;
    case kFifty: return Arsenal::Fifty;
    case kGrenade:
    case kImpact: return Arsenal::Grenade;
    case kC4: return m_c4.size() + m_flyingC4.size() < 4 ? Arsenal::C4 : -1;
    case kSledge: return Arsenal::Sledge;
    default: return -1;
    }
}

// The top of what is under the chisel's foot at `spot` (khy_destruct::chiselRest:
// the middle and a ring round the foot, the highest wins), or `fallback` over nothing.
float DestructionDemoModule::chiselGround(const glm::vec3& spot, float fallback) {
    const khy_destruct::ChiselRest r = khy_destruct::chiselRest(m_rigid->world(), spot, m_arsenal.breaker().tipRadius, 0.8f, 1.8f, solidOnly());
    if (r.hit) {
        m_chiselMiddleY = r.middleY;
        m_chiselSurfaceY = r.y;
    }
    return r.hit ? r.y : fallback;
}

glm::mat4 DestructionDemoModule::breakerPlace(const glm::vec3& feet, const glm::vec3& facingIn) {
    glm::vec3 facing(facingIn.x, 0.0f, facingIn.z);
    facing = glm::length(facing) > 1e-4f ? glm::normalize(facing) : glm::vec3(0, 0, -1);
    const glm::vec3 right = glm::normalize(glm::cross(facing, kUp));
    const glm::vec3 spot = feet + facing * m_breakerAhead;
    // The chisel stands on what is there: the road, a lump, the bottom of
    // its hole; once held, it drops into a hole at a person's speed
    // (updateBreakerBody), but never sinks below what is under its foot (task 189).
    float ground = chiselGround(spot, feet.y);
    if (m_breakerGroundSet && std::fabs(m_breakerGround - ground) < 0.5f) ground = std::max(m_breakerGround, ground);
    const khy::BreakerFit& f = m_arsenal.breaker();
    const float turn = yawOf(right) - yawOf(f.handleAxis);
    return glm::translate(glm::mat4(1.0f), glm::vec3(spot.x, ground + m_breakerLift, spot.z)) * glm::rotate(glm::mat4(1.0f), turn, kUp) *
           glm::translate(glm::mat4(1.0f), -f.tip);
}

// PlayerBody::beforeIk: the clip has posed the body; put the tool in the
// hands, and the hands on the tool.
void DestructionDemoModule::holdTools(const std::vector<glm::mat4>& bones, const glm::mat4& toWorld) {
    PlayerBody* body = m_player ? m_player->body() : nullptr;
    if (!body || !m_models) return;
    if (!m_equipBuilt) {
        const khy::ModelData* d = body->skinned();
        if (!d) return;
        m_equip = khy::Equipment(*d);
        m_equipBuilt = true;
    }
    for (int side = 0; side < 2; ++side) {
        const khy::HandRig& r = m_equip.hand(side);
        if (r.valid() && size_t(r.hand) < bones.size()) m_palm[side] = glm::vec3(toWorld * bones[size_t(r.hand)] * r.palm[3]);
    }
    const glm::vec3 facing = m_player->facing();
    const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(facing.x, 0.0f, facing.z) + glm::vec3(1e-6f, 0.0f, 0.0f), kUp));
    if (sledgeOut()) { // the sledgehammer in both hands (Sledge.cpp)
        m_sledge.hold(*body, m_equip, toWorld, facing, std::clamp(m_player->groundSpeed() / 1.6f, 0.0f, 1.0f) + std::clamp((m_player->groundSpeed() - 1.6f) / 2.4f, 0.0f, 1.0f), 1.0f, m_sledgeDt);
        return;
    }
    if (m_tool == kJackhammer && m_scene != kCar && !m_inCrane && !m_player->firstPerson()) {
        m_breakerWorld = breakerPlace(m_player->feet(), facing);
        if (m_breakerGrip.grips.size() < 2) buildBreakerGrips();
        // Each hand where its palm lies on top of its grip (the wrist is
        // what the arm IK places: aiming the wrist at the handle put the
        // grip through the hand), turned so the grip lies across the palm,
        // thumbs in. Elbows out and back, the way you lean on a breaker.
        for (int side = 0; side < 2; ++side) {
            const glm::mat4 h = m_equip.handFor(side, m_breakerGrip, side, m_breakerWorld);
            const glm::vec3 wrist = glm::vec3(h[3]);
            const float out = side == 0 ? -1.0f : 1.0f;
            body->hand(side, wrist, wrist + right * (0.35f * out) - facing * 0.25f - kUp * 0.1f, glm::normalize(glm::quat_cast(unscaled(h))));
            m_wristGoal[side] = wrist;
        }
        return;
    }
    const int item = heldItem();
    const khy::HandRig& rh = m_equip.hand(1);
    if (item < 0 || !rh.valid() || size_t(rh.hand) >= bones.size()) return;
    const khy::Equippable& it = m_items[size_t(item)];
    if (it.grips.empty()) return;
    glm::mat4 itemModel = bones[size_t(rh.hand)] * m_equip.inHand(1, it, 0);
    // A gun up (aiming, or a shot asked for): turned about its grip until the
    // barrel is on the crosshair, and the right hand put where that grip is
    // now. The arm clip only brings it roughly forward; the bullet goes from
    // the muzzle to the crosshair, so a gun left as the clip holds it shot
    // off to one side of its own barrel (task 188).
    if (item <= Arsenal::Fifty && m_gunPoint > 0.0f && m_equip.hand(1).valid()) {
        const khy::GunFit& fit = m_arsenal.gun(gunItem());
        const glm::mat4 aimed = khy::pointGunAt(toWorld * itemModel, fit.grip, fit.muzzle, fit.forward, aimPoint(), m_gunPoint);
        itemModel = glm::inverse(toWorld) * aimed;
        const glm::mat4 h = toWorld * m_equip.handFor(1, it, 0, itemModel);
        const glm::vec3 wrist = glm::vec3(h[3]);
        body->hand(1, wrist, wrist + right * 0.3f - kUp * 0.35f, glm::normalize(glm::quat_cast(unscaled(h))));
    }
    // The left hand on a gun's handguard (or round the pistol grip).
    if (item <= Arsenal::Fifty && it.grips.size() > 1 && m_equip.hand(0).valid()) {
        // The IK places the wrist (h's origin), so the palm lands on the grip (task 132e).
        const glm::mat4 h = toWorld * m_equip.handFor(0, it, 1, itemModel);
        const glm::vec3 wrist = glm::vec3(h[3]);
        body->hand(0, wrist, wrist - right * 0.3f - kUp * 0.35f, glm::normalize(glm::quat_cast(unscaled(h))));
    }
}

// The breaker's two grips as khy::Equipment grips (breaker model space).
// ItemGrip: origin on the grip's axis; +Y along the grip toward the
// thumb (inward: thumbs toward the middle, as on a T-bar); +Z the way the
// palm faces through the grip: down onto it, tipped back a little toward
// the body (the arms come down to it from behind). The palm's skin sits
// `radius` from the axis: the grip's radius less the squeeze.
void DestructionDemoModule::buildBreakerGrips() {
    const khy::BreakerFit& f = m_arsenal.breaker();
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 toward = glm::cross(up, f.handleAxis); // the body's forward, in the breaker's space
    const float squeeze = std::clamp(m_gripSqueezeMm * 0.001f, 0.0f, 0.5f * f.gripRadius);
    m_breakerGrip = khy::Equippable{};
    m_breakerGrip.name = "breaker";
    for (int side = 0; side < 2; ++side) {
        const glm::vec3 centre = side == 0 ? f.handleLeft : f.handleRight;
        const glm::vec3 outward = side == 0 ? f.gripLeftDir : f.gripRightDir;
        m_breakerGrip.grips.push_back({ side == 0 ? "left" : "right", frame(centre, -outward, -up - toward * 0.35f), f.gripRadius - squeeze, f.gripHalfLength });
        m_breakerGrip.shape.push_back({ centre - outward * f.gripHalfLength, centre + outward * f.gripHalfLength, f.gripRadius });
    }
}

// PlayerBody::afterIk: the fingers closed round the grips until they touch
// them (khy::wrapFingers stops each finger at the surface), and how far
// each palm ended up from its grip, for the log and the checks.
void DestructionDemoModule::closeHands(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld) {
    if (m_gripClose <= 0.0f || m_breakerGrip.shape.size() < 2 || !m_equipBuilt) return;
    const glm::mat4 toModel = glm::inverse(toWorld);
    std::vector<glm::mat4> world = khy::poseToModel(rig, pose);
    const glm::mat4 breakerModel = toModel * m_breakerWorld;
    const khy::BreakerFit& f = m_arsenal.breaker();
    for (int side = 0; side < 2; ++side) {
        const khy::HandRig& hr = m_equip.hand(side);
        if (!hr.valid() || size_t(hr.hand) >= world.size()) continue;
        const khy::Capsule& c = m_breakerGrip.shape[size_t(side)];
        khy::GripSurface grip;
        grip.capsules.push_back({ glm::vec3(breakerModel * glm::vec4(c.a, 1.0f)), glm::vec3(breakerModel * glm::vec4(c.b, 1.0f)), c.radius });
        khy::wrapFingers(rig, pose, hr, grip, m_gripClose, 1.0f, world);
        // Where the palm is now against the grip (world): off its surface (+) or pressed in (-).
        const glm::vec3 palm = glm::vec3(toWorld * world[size_t(hr.hand)] * hr.palm[3]);
        const glm::vec3 a = glm::vec3(m_breakerWorld * glm::vec4(c.a, 1.0f)), b = glm::vec3(m_breakerWorld * glm::vec4(c.b, 1.0f));
        const glm::vec3 axis = glm::normalize(b - a), mid = (a + b) * 0.5f;
        const float along = glm::dot(palm - mid, axis);
        const glm::vec3 off = palm - mid - axis * along;
        m_gripGapMm[side] = (glm::length(off) - f.gripRadius) * 1000.0f;
        m_gripAlongMm[side] = along * 1000.0f;
    }
    if (std::getenv("KHY_DESTRUCT_DEBUG") && ++m_gripLogFrame % 60 == 1)
        std::printf("[destruct] grip: left palm %+.1f mm off its grip (%+.0f mm along), right %+.1f mm (%+.0f mm along), lean %.1f deg, fingers %.2f\n",
                    double(m_gripGapMm[0]), double(m_gripAlongMm[0]), double(m_gripGapMm[1]), double(m_gripAlongMm[1]), double(m_lean), double(m_gripClose));
}

// Each frame (after the hands were placed): the chisel's ground followed
// at a person's speed (a lump rolling under it lifts it in a moment, not
// in one frame), the fingers closing or opening, and the lean over the
// breaker: the least bend from the waist that brings both wrists within
// the arms' reach, moved toward at human speed.
void DestructionDemoModule::updateBreakerBody(float dt) {
    PlayerBody* body = m_player ? m_player->body() : nullptr;
    const bool holding = body && m_tool == kJackhammer && m_scene != kCar && !m_inCrane && !m_player->firstPerson();
    glm::vec3 facing = m_player ? m_player->facing() : glm::vec3(0, 0, -1);
    facing.y = 0.0f;
    facing = glm::length(facing) > 1e-4f ? glm::normalize(facing) : glm::vec3(0, 0, -1);
    const glm::vec3 right = glm::normalize(glm::cross(facing, kUp));
    // The ground under the chisel.
    if (holding) {
        const glm::vec3 spot = m_player->feet() + facing * m_breakerAhead;
        const float ground = chiselGround(spot, m_player->feet().y);
        if (!m_breakerGroundSet || std::fabs(ground - m_breakerGround) >= 0.5f) { // picked up, or somewhere new: no easing
            m_breakerGround = ground;
            m_breakerGroundSpeed = 0.0f;
            m_breakerGroundSet = true;
        } else if (ground > m_breakerGround) {
            // Up onto a lump: at once. Eased (2 m/s, as before task 189) the
            // chisel stood up to a few cm inside the lump for a tenth of a second.
            m_breakerGround = ground;
            m_breakerGroundSpeed = 0.0f;
        } else { // down into its hole: it drops, no faster than falling
            m_breakerGround = humanStep(m_breakerGround, m_breakerGroundSpeed, ground, 3.0f, 9.81f, dt);
        }
    } else {
        m_breakerGroundSet = false;
    }
    // The fingers: closed in a fifth of a second, opened as fast.
    m_gripClose = std::clamp(m_gripClose + (holding ? dt : -dt) * 5.0f, 0.0f, 1.0f);
    if (!body) return;
    // The lean: the least bend that brings both wrists within reach.
    float want = 0.0f;
    if (holding && m_breakerGrip.grips.size() >= 2) {
        const glm::vec3 pivot = body->bendPivot();
        const glm::quat undo = glm::angleAxis(glm::radians(body->bendNow()), right); // the shoulders as if upright
        glm::vec3 upright[2];
        for (int side = 0; side < 2; ++side) upright[side] = pivot + undo * (body->shoulder(side) - pivot);
        want = m_maxLean;
        for (const float deg : khy::steps<float>(0.0f, m_maxLean, 1.0f)) {
            const glm::quat bend = glm::angleAxis(-glm::radians(deg), right);
            bool reach = true;
            for (int side = 0; side < 2 && reach; ++side)
                reach = glm::length(pivot + bend * (upright[side] - pivot) - m_wristGoal[side]) <= 0.96f * body->armLength(side);
            if (reach) {
                want = deg;
                break;
            }
        }
    }
    m_lean = humanStep(m_lean, m_leanSpeed, want, 60.0f, 300.0f, dt);
    body->bend(m_lean, right);
}

// After the player's pose: the held models where the hands are now.
void DestructionDemoModule::placeHeld() {
    if (!m_models) return;
    PlayerBody* body = m_player ? m_player->body() : nullptr;
    const bool shown = body && !m_player->firstPerson();
    std::array<bool, Arsenal::kCount> visible{};
    m_holding = m_holdingLeft = false;
    if (shown && m_equipBuilt) {
        const std::vector<glm::mat4>& bones = body->bones();
        const glm::mat4& toWorld = body->toWorld();
        const int item = heldItem();
        const khy::HandRig& rh = m_equip.hand(1);
        const bool throwingOut = m_throwIn < 0.0f && m_cooldown > 0.3f && (grenadeTool() || (m_tool == kC4 && m_throwTool == kC4)); // just thrown: the hand is empty a moment
        if (item >= 0 && !throwingOut && rh.valid() && size_t(rh.hand) < bones.size() && !m_items[size_t(item)].grips.empty()) {
            m_rightItem = toWorld * bones[size_t(rh.hand)] * m_equip.inHand(1, m_items[size_t(item)], 0);
            m_models->setTransform(m_held[size_t(item)], m_rightItem);
            visible[size_t(item)] = true;
            m_holding = true;
        }
        // The detonator in the left hand once a charge is on.
        const khy::HandRig& lh = m_equip.hand(0);
        if (m_tool == kC4 && !m_c4.empty() && lh.valid() && size_t(lh.hand) < bones.size()) {
            m_leftItem = toWorld * bones[size_t(lh.hand)] * m_equip.inHand(0, m_items[Arsenal::Detonator], 0);
            m_models->setTransform(m_held[Arsenal::Detonator], m_leftItem);
            visible[Arsenal::Detonator] = true;
            m_holdingLeft = true;
        }
        if (sledgeOut() && m_sledge.raised() > 0.0f) {
            m_models->setTransform(m_held[Arsenal::Sledge], m_sledge.itemWorld());
            visible[Arsenal::Sledge] = true;
        }
        if (m_tool == kJackhammer && m_scene != kCar && !m_inCrane) {
            m_models->setTransform(m_held[Arsenal::Breaker], m_breakerWorld);
            // The chisel in its socket (a pack's bit can have a pivot of its own: BreakerFit::bitOffset).
            m_models->setTransform(m_held[Arsenal::BreakerBit], glm::translate(m_breakerWorld, m_arsenal.breaker().bitOffset));
            visible[Arsenal::Breaker] = visible[Arsenal::BreakerBit] = true;
            // Task 189's check: the drawn tip against the top of what is under its foot.
            if (m_breakerGroundSet && std::getenv("KHY_DESTRUCT_DEBUG")) {
                const float tipY = (m_breakerWorld * glm::vec4(m_arsenal.breaker().tip, 1.0f)).y;
                const float sunkMm = (m_chiselSurfaceY - tipY) * 1000.0f;
                ++m_chiselFrames;
                if (sunkMm > 5.0f) ++m_chiselSunkFrames;
                if (m_chiselFrames % 60 == 1 || sunkMm > 5.0f)
                    std::printf("[destruct] chisel: tip %.3f m, under its foot %.3f m (middle ray %.3f), %+.1f mm into it; %d of %d frames more than 5 mm in\n",
                                double(tipY), double(m_chiselSurfaceY), double(m_chiselMiddleY), double(sunkMm), m_chiselSunkFrames, m_chiselFrames);
            }
        }
    }
    // Slow motion: the bullets themselves, along their flight.
    size_t bullets = 0;
    if (m_app->timeScale() < 0.35f && m_shots) {
        const Arsenal::Piece& b = m_arsenal.piece(Arsenal::Bullet);
        const glm::vec3 size = b.hi - b.lo;
        glm::vec3 nose(0.0f);
        nose[size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2] = 1.0f;
        for (const khy::Projectiles::Shot& s : m_shots->shots()) {
            if (bullets >= 32 || glm::length(s.velocity) < 1.0f) break;
            if (bullets >= m_bulletModels.size()) {
                const khy::ModelModule::InstanceId id = m_models->spawn(b.model);
                m_models->setOverlayEnabled(id, false);
                m_bulletModels.push_back(id);
            }
            const glm::quat q = turnTo(nose, glm::normalize(s.velocity));
            m_models->setTransform(m_bulletModels[bullets], glm::translate(glm::mat4(1.0f), s.position) * glm::mat4_cast(q) *
                                                                 glm::translate(glm::mat4(1.0f), -(b.lo + b.hi) * 0.5f));
            m_models->setVisible(m_bulletModels[bullets], true);
            ++bullets;
        }
    }
    for (size_t i = bullets; i < m_bulletModels.size(); ++i) m_models->setVisible(m_bulletModels[i], false);
    for (size_t i = 0; i < Arsenal::kCount; ++i) m_models->setVisible(m_held[i], visible[i]);
    // The grenades in flight.
    khy::RigidWorld& w = m_rigid->world();
    const Arsenal::Piece& gp = m_arsenal.piece(Arsenal::Grenade);
    while (m_grenadeModels.size() < m_grenades.size()) {
        m_grenadeModels.push_back(m_models->spawn(gp.model));
        m_models->setOverlayEnabled(m_grenadeModels.back(), false);
    }
    for (size_t i = 0; i < m_grenadeModels.size(); ++i) {
        const bool on = i < m_grenades.size();
        m_models->setVisible(m_grenadeModels[i], on);
        if (on) m_models->setTransform(m_grenadeModels[i], w.transform(m_grenades[i].body) * glm::translate(glm::mat4(1.0f), -(gp.lo + gp.hi) * 0.5f));
    }
    // The charges on the walls: flat side on the wall, going with the piece they're on.
    const Arsenal::Piece& cp = m_arsenal.piece(Arsenal::C4);
    const glm::vec3 csize = cp.hi - cp.lo;
    const int thin = csize.x <= csize.y && csize.x <= csize.z ? 0 : csize.y <= csize.z ? 1 : 2;
    auto onWall = [&](const glm::vec3& at, const glm::vec3& n) {
        const glm::vec3 side = std::fabs(n.y) < 0.9f ? glm::normalize(glm::cross(kUp, n)) : glm::vec3(1.0f, 0.0f, 0.0f);
        glm::vec3 thinAxis(0.0f);
        thinAxis[thin] = 1.0f;
        const glm::quat q = turnTo(thinAxis, n);
        // Then turn it about the normal so its long side lies level (along `side`).
        glm::vec3 longAxis(0.0f);
        longAxis[thin == 2 ? 0 : 2] = 1.0f;
        const glm::vec3 nowLong = q * longAxis;
        const float a = std::atan2(glm::dot(glm::cross(nowLong, side), n), glm::dot(nowLong, side));
        const glm::quat q2 = glm::angleAxis(a, n) * q;
        const glm::vec3 base = (cp.lo + cp.hi) * 0.5f - thinAxis * (csize[thin] * 0.5f); // the middle of its back
        return glm::translate(glm::mat4(1.0f), at) * glm::mat4_cast(q2) * glm::translate(glm::mat4(1.0f), -base);
    };
    while (m_c4Models.size() < m_c4.size()) {
        m_c4Models.push_back(m_models->spawn(cp.model));
        m_models->setOverlayEnabled(m_c4Models.back(), false);
    }
    khy::RigidBreakables& rb = m_breakables->rigid();
    for (size_t i = 0; i < m_c4Models.size(); ++i) {
        bool on = i < m_c4.size();
        if (on) {
            const C4& c = m_c4[i];
            glm::vec3 at = c.at, n = c.normal;
            if (c.object) {
                if (rb.chunkPresent(c.object, c.chunk)) {
                    const glm::mat4 t = rb.chunkTransform(c.object, c.chunk);
                    at = glm::vec3(t * glm::vec4(c.local, 1.0f));
                    n = glm::normalize(glm::mat3(t) * c.localNormal);
                } else {
                    on = false;
                }
            }
            if (on) m_models->setTransform(m_c4Models[i], onWall(at, n));
        }
        m_models->setVisible(m_c4Models[i], on);
    }
    // Charges in the air.
    while (m_c4FlyModels.size() < m_flyingC4.size()) {
        m_c4FlyModels.push_back(m_models->spawn(cp.model));
        m_models->setOverlayEnabled(m_c4FlyModels.back(), false);
    }
    for (size_t i = 0; i < m_c4FlyModels.size(); ++i) {
        const bool on = i < m_flyingC4.size();
        m_models->setVisible(m_c4FlyModels[i], on);
        if (on) m_models->setTransform(m_c4FlyModels[i], w.transform(m_flyingC4[i].body) * glm::translate(glm::mat4(1.0f), -(cp.lo + cp.hi) * 0.5f));
    }
    // Where the next charge would go: a green copy there.
    glm::vec3 at, n;
    const bool ghost = shown && m_tool == kC4 && m_c4.size() + m_flyingC4.size() < 4 && m_scene != kCar && !m_inCrane && c4Spot(at, n);
    if (ghost) m_models->setTransform(m_ghost, onWall(at, n));
    m_models->setVisible(m_ghost, ghost);
}

bool DestructionDemoModule::cosmetic(khy::RigidWorld::BodyId b) const {
    for (const Chip& c : m_chips)
        if (c.body == b) return true;
    for (const Case& c : m_cases)
        if (c.body == b) return true;
    return false;
}

// Rays that see rubble but not the flying chips and spent cases (those are
// only for show: aiming at one, or a bullet stopping in one, is wrong).
std::function<bool(khy::RigidWorld::BodyId, khy::RigidWorld::Motion)> DestructionDemoModule::solidOnly() const {
    return [this](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return !cosmetic(b); };
}

std::string DestructionDemoModule::lookingAt() const {
    const khy::Camera& cam = m_app->camera();
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    const khy::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(cam.position, dir, 60.0f, solidOnly());
    if (!h.hit) return "Aim at something to see what it is made of.";
    const khy::MaterialInfo* m = khy::MaterialLibrary::shared().find(materialAt(h.body, h.point, nullptr, nullptr));
    return m ? "Aiming at " + m->sign() : "Aiming at the ground.";
}

glm::vec3 DestructionDemoModule::aimPoint() const {
    const khy::Camera& cam = m_app->camera();
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    const khy::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(cam.position, dir, 400.0f, solidOnly());
    return h.hit ? h.point : cam.position + dir * 400.0f;
}

glm::vec3 DestructionDemoModule::handPoint(int side) const {
    const PlayerBody* body = m_player ? m_player->body() : nullptr;
    if (body && m_equipBuilt && !m_player->firstPerson()) return m_palm[side & 1];
    const khy::Camera& cam = m_app->camera();
    return cam.position + glm::normalize(cam.target - cam.position) * 0.5f;
}

glm::vec3 DestructionDemoModule::throwVelocity(const glm::vec3& from) const {
    const glm::vec3 to = aimPoint();
    glm::vec3 dir = to - from;
    if (glm::length(dir) < 1e-3f) dir = m_app->camera().target - m_app->camera().position;
    dir = glm::normalize(dir);
    if (m_throwTool == kBall) return dir * m_ballSpeed;
    if (m_throwTool == kC4) return glm::normalize(dir + kUp * 0.15f) * 11.0f; // a charge: flatter and softer
    return glm::normalize(dir + kUp * 0.25f) * 14.0f; // a grenade is lobbed
}

bool DestructionDemoModule::c4Spot(glm::vec3& at, glm::vec3& normal) const {
    const khy::Camera& cam = m_app->camera();
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    const khy::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(cam.position, dir, autofireRun() ? 14.0f : 8.0f, solidOnly());
    if (!h.hit) return false;
    // Within reach of the hands (the camera is a few metres behind them).
    const PlayerBody* body = m_player ? m_player->body() : nullptr;
    const glm::vec3 chest = body && !m_player->firstPerson() ? m_player->feet() + kUp * 1.2f : cam.position;
    if (!autofireRun() && glm::length(h.point - chest) > kC4Reach) return false;
    at = h.point;
    normal = h.normal;
    return true;
}

void DestructionDemoModule::fire() {
    PlayerBody* body = m_player ? m_player->body() : nullptr;
    if (m_tool == kSledge) {
        // Third person: KD's two-handed swing (Sledge.cpp), level on fire, overhead on alt fire; headless
        // autofire runs take turns. First person: the one-handed blow, the head landing a beat later.
        if (sledgeOut()) {
            static int swings = 0;
            sledgeSwing(autofireRun() && ++swings % 2 == 0);
            m_cooldown = 0.85f;
            return;
        }
        // The swing, then the head lands a beat later (sledgeHit).
        if (m_sledgeIn >= 0.0f) return;
        m_sledgeIn = body && !m_player->firstPerson() ? 0.3f : 0.12f;
        if (body) body->playOnce(PlayerBody::Once::Throw); // overhand: the head comes over and down
        m_aimHold = std::max(m_aimHold, 0.6f);             // the body turns to the crosshair
        m_cooldown = 0.85f;
        return;
    }
    if (m_tool == kC4) {
        // Within reach of a wall: stuck on by hand where the green one
        // shows. Further: thrown, and it sticks where it first lands.
        glm::vec3 at, n;
        if (m_c4.size() + m_flyingC4.size() >= 4) return;
        if (c4Spot(at, n)) {
            placeC4();
            return;
        }
    }
    if (thrownTool()) {
        if (m_throwIn >= 0.0f) return;
        m_throwTool = m_tool;
        // The throw clip swings the arm; the thing leaves the hand as it comes over.
        m_throwIn = body && !m_player->firstPerson() ? 0.22f : 0.0f;
        if (body) body->playOnce(PlayerBody::Once::Throw);
        if (grenadeTool()) playSound(m_sndThrow, handPoint(1), 0.5f, 15.0f, 0.7f); // the pin
        m_cooldown = m_tool == kBall ? 0.45f : 0.8f;
        return;
    }
    // A gun from the hip: the shot waits (khy::ShotGate) until the arms have
    // the barrel on the crosshair, so it leaves along the gun, not at an
    // angle to it (updateTools lets it go). Headless autofire runs don't wait.
    if (gunTool() && !autofireRun() && !m_gateOpen) {
        m_aimHold = std::max(m_aimHold, 0.8f); // the gun comes up, the body turns to the aim
        m_shotGate.request();
        return;
    }
    // A gun: a round out of its magazine (empty: a click, and it reloads by
    // itself; headless autofire runs never run dry).
    if (khy::Magazine* mag = gunMag(); mag && !autofireRun()) {
        const khy::Magazine::Shot shot = mag->fire();
        if (shot != khy::Magazine::Shot::Fired) {
            if (shot == khy::Magazine::Shot::Empty) playEvent("gun.dry_fire", m_sndClick, handPoint(1), 0.5f, 20.0f);
            m_cooldown = 0.3f;
            return;
        }
    }
    // A gun: from its muzzle to what the crosshair is on.
    const khy::Camera& cam = m_app->camera();
    glm::vec3 target = aimPoint();
    // Headless runs (KHY_DESTRUCT_AUTOFIRE) at the range go round the
    // targets, a little off the last spot each time, as a player would:
    // fired at one spot every shot, they only go through the hole the
    // first ones made and on over the yard.
    if (autofireRun() && m_scene == kRange) {
        static const glm::vec3 targets[] = { { -5.0f, 1.0f, -1.0f }, { -2.5f, 0.8f, -1.0f }, { 0.0f, 1.0f, -1.0f },
                                             { 2.2f, 1.2f, -1.0f },  { 4.2f, 1.3f, -1.0f },  { 5.6f, 1.0f, -4.0f } };
        const glm::vec3& t = targets[m_shots->fired() % (sizeof(targets) / sizeof(targets[0]))];
        target = t + glm::vec3(m_rng.range(-0.5f, 0.5f), m_rng.range(-0.5f, 0.5f), 0.0f) * (t.z < -2.0f ? 0.4f : 1.0f);
    }
    const khy::GunFit& fit = m_arsenal.gun(gunItem());
    glm::vec3 muzzle = cam.position + glm::normalize(cam.target - cam.position) * 0.6f;
    if (m_holding && heldItem() == int(gunItem())) muzzle = glm::vec3(m_rightItem * glm::vec4(fit.muzzle, 1.0f));
    // 29c step 2 round 2: a headless film on a wake thing (KHY_DESTRUCT_WAKE_VIEW) shoots from the camera, as it throws: from the
    // player's hand, wherever he stands, the round can meet the street first on its way to a thing lying low.
    static const bool wakeView = autofireRun() && std::getenv("KHY_DESTRUCT_WAKE_VIEW");
    if (wakeView) muzzle = cam.position + glm::normalize(cam.target - cam.position) * 0.6f;
    glm::vec3 aim = target - muzzle;
    if (glm::length(aim) < 0.8f) aim = cam.target - cam.position; // right up against something: along the view
    aim = glm::normalize(aim);
    if (std::getenv("KHY_DESTRUCT_DEBUG"))
        std::printf("[destruct] fire from %.2f %.2f %.2f aim %.2f %.2f %.2f\n", double(muzzle.x), double(muzzle.y), double(muzzle.z), double(aim.x), double(aim.y),
                    double(aim.z));
    float kick = 1.2f, caseSize = 0.019f;
    const khy::SoundHandle* sound = &m_sndPistol;
    const char* event = "gun.pistol"; // Kees's recordings; the .50 is the rifle's at full weight
    float loud = 0.5f;
    // Hitscan (the panel's option): the same bullet, hitting at once along the aim.
    auto shoot = [&](float speed, const khy::Projectiles::Type& t) {
        if (m_hitscan) hitscan(muzzle, aim, speed, t.mass);
        else m_shots->fire(muzzle, aim * speed, t);
    };
    if (m_tool == kFifty) {
        // A .50 BMG: 42 g at ~890 m/s, ~17 kJ (a 9 mm has ~0.5 kJ).
        shoot(890.0f, khy::Projectiles::Type{ 0.042f, 0.0006f, 60.0f, 4.0f, 10 });
        m_cooldown = 0.6f;
        kick = 4.0f;
        caseSize = 0.1f;
        sound = &m_sndFifty;
        event = "gun.rifle";
        loud = 1.0f;
    } else if (m_tool == kRifle) {
        shoot(850.0f, khy::Projectiles::rifle());
        m_cooldown = 0.25f;
        kick = 1.6f;
        caseSize = 0.05f;
        sound = &m_sndRifle;
        event = "gun.rifle";
    } else {
        shoot(380.0f, khy::Projectiles::pistol());
        m_cooldown = 0.12f;
    }
    playEvent(event, *sound, muzzle, 1.0f, 120.0f, 1.0f, loud);
    khy::ParticleLibrary::Spot spot;
    spot.position = muzzle;
    spot.normal = aim;
    spot.scale = m_tool == kFifty ? 1.0f : 0.6f;
    m_fxLib->play("muzzle_flash", spot);
    flash(muzzle + aim * 0.1f, glm::vec3(1.0f, 0.75f, 0.4f), m_tool == kFifty ? 60.0f : 25.0f, 6.0f, 0.06f);
    if (m_player && !autofireRun()) m_player->kick(kick);
    m_aimHold = 0.8f;
    if (body) body->playOnce(PlayerBody::Once::Shoot);
    ejectCase(caseSize);
}

void DestructionDemoModule::spawnThrown(int tool) {
    khy::RigidWorld& w = m_rigid->world();
    glm::vec3 from = handPoint(1);
    // A headless run with a fixed camera (KHY_DESTRUCT_VIEW, G257's film) throws from that camera, as its bullets fly from it:
    // from the player's hand a lob (14 m/s, ~10 m) fell 20 m short of the material site's wall.
    if (autofireRun() && (std::getenv("KHY_DESTRUCT_VIEW") || std::getenv("KHY_DESTRUCT_WAKE_VIEW"))) {
        const khy::Camera& cam = m_app->camera();
        from = cam.position + glm::normalize(cam.target - cam.position) * 0.6f;
    }
    const int keep = m_throwTool;
    m_throwTool = tool;
    const glm::vec3 v = throwVelocity(from);
    m_throwTool = keep;
    if (tool == kBall) {
        if (m_balls.size() >= kMaxBalls) {
            w.remove(m_balls.front().body);
            m_balls.erase(m_balls.begin());
        }
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Sphere;
        d.radius = 0.15f;
        d.mass = m_ballMass;
        d.position = from + glm::normalize(v) * 0.2f;
        d.velocity = v;
        d.friction = 0.5f;
        d.restitution = 0.15f;
        m_balls.push_back({ w.add(d), 0.0f, -1.0f });
        return;
    }
    if (tool == kC4) {
        const Arsenal::Piece& cp = m_arsenal.piece(Arsenal::C4);
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.halfExtents = glm::max((cp.hi - cp.lo) * 0.5f, glm::vec3(0.01f));
        d.mass = 0.6f;
        d.position = from + glm::normalize(v) * 0.15f;
        d.velocity = v;
        d.angularVelocity = glm::vec3(m_rng.range(-4.0f, 4.0f), m_rng.range(-4.0f, 4.0f), m_rng.range(-4.0f, 4.0f));
        d.friction = 0.9f;
        d.restitution = 0.0f;
        const auto b = w.add(d);
        if (b != khy::RigidWorld::kNoBody) m_flyingC4.push_back({ b, 0.0f });
        return;
    }
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Sphere;
    d.radius = 0.045f;
    d.mass = 0.4f;
    d.position = from + glm::normalize(v) * 0.1f;
    d.velocity = v;
    d.angularVelocity = glm::vec3(m_rng.range(-8.0f, 8.0f), m_rng.range(-8.0f, 8.0f), m_rng.range(-8.0f, 8.0f));
    d.friction = 0.6f;
    d.restitution = 0.3f;
    d.material = khy::AudioMaterialTable::Metal;
    const auto b = w.add(d);
    if (b != khy::RigidWorld::kNoBody) {
        Grenade g;
        g.body = b;
        g.fuse = tool == kImpact ? 8.0f : m_fuse; // an impact grenade: its fuse is only a fallback
        g.impact = tool == kImpact;
        m_grenades.push_back(g);
    }
}

void DestructionDemoModule::placeC4() {
    if (m_c4.size() >= 4) return;
    glm::vec3 at, n;
    if (!c4Spot(at, n)) return; // the bar says: walk up to a wall
    C4 c;
    c.at = at;
    c.normal = n;
    uint32_t object = 0, chunk = 0;
    const khy::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(at + n * 0.05f, -n, 0.2f);
    if (h.hit) stuffAt(h.body, h.point, &object, &chunk);
    if (object) {
        const glm::mat4 inv = glm::inverse(m_breakables->rigid().chunkTransform(object, chunk));
        c.object = object;
        c.chunk = chunk;
        c.local = glm::vec3(inv * glm::vec4(at, 1.0f));
        c.localNormal = glm::mat3(inv) * n;
    }
    m_c4.push_back(c);
    m_cooldown = 0.3f;
    if (PlayerBody* body = m_player ? m_player->body() : nullptr) body->playOnce(PlayerBody::Once::Place);
    playSound(m_sndClick, at, 0.6f, 15.0f);
}

void DestructionDemoModule::armCharges() {
    if (m_c4.empty() || m_detonateIn >= 0.0f) return;
    // Press, a rising beep, then they go: you know it's coming.
    m_detonateIn = 0.7f;
    playSound(m_sndArm, handPoint(0), 0.7f, 20.0f);
    if (PlayerBody* body = m_player ? m_player->body() : nullptr) body->playOnce(PlayerBody::Once::Place);
}

void DestructionDemoModule::ejectCase(float size) {
    if (!m_holding || heldItem() != int(gunItem())) return;
    const khy::GunFit& fit = m_arsenal.gun(gunItem());
    const glm::vec3 at = glm::vec3(m_rightItem * glm::vec4(fit.ejection, 1.0f));
    const glm::mat3 r = unscaled(m_rightItem);
    const glm::vec3 right = glm::normalize(r * fit.right), up = glm::normalize(r * fit.up), fwd = glm::normalize(r * fit.forward);
    khy::RigidWorld& w = m_rigid->world();
    if (m_cases.size() >= kMaxCases) {
        w.remove(m_cases.front().body);
        m_cases.erase(m_cases.begin());
    }
    Case c;
    c.half = glm::vec3(size * 0.22f, size * 0.22f, size * 0.5f);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.halfExtents = c.half;
    d.density = 8500.0f; // brass
    d.position = at;
    d.rotation = glm::quat_cast(r);
    d.velocity = right * m_rng.range(2.0f, 3.2f) + up * m_rng.range(1.2f, 2.2f) - fwd * m_rng.range(0.0f, 0.6f);
    d.angularVelocity = glm::vec3(m_rng.range(-25.0f, 25.0f), m_rng.range(-25.0f, 25.0f), m_rng.range(-25.0f, 25.0f));
    d.debris = true;
    d.restitution = 0.45f;
    d.friction = 0.4f;
    d.material = khy::AudioMaterialTable::Metal; // it rings when it lands
    c.body = w.add(d);
    if (c.body != khy::RigidWorld::kNoBody) m_cases.push_back(c);
}

void DestructionDemoModule::flash(const glm::vec3& at, const glm::vec3& color, float intensity, float range, float seconds) {
    if (m_flashSlot < 0) return;
    khy::Light& l = m_app->lighting().lights[size_t(m_flashSlot)];
    if (m_flashLeft > 0.0f && l.intensity * (m_flashLeft / std::max(m_flashTime, 1e-4f)) > intensity) return; // a bigger one is still lit
    l.enabled = true;
    l.isDirectional = false;
    l.position = at;
    l.color = color;
    l.intensity = intensity;
    l.range = range;
    l.castsShadows = false;
    m_flashLeft = m_flashTime = seconds;
    m_flashPeak = intensity;
}

void DestructionDemoModule::playSound(const khy::SoundHandle& s, const glm::vec3& at, float gain, float range, float pitch) {
    if (!m_audio || !s) return;
    khy::VoiceDesc d;
    d.sound = s;
    d.position = at;
    d.gain = gain;
    d.minDistance = 3.0f;
    d.maxDistance = range;
    d.pitch = pitch;
    d.category = khy::SoundCategory::Impact;
    m_audio->play(d);
}

void DestructionDemoModule::playEvent(std::string_view event, const khy::SoundHandle& fallback, const glm::vec3& at, float gain, float range, float pitch,
                                      float intensity) {
    if (!m_audio) return;
    khy::VoiceDesc d;
    if (!m_audio->eventVoice(event, intensity, m_soundSeed++, d)) {
        const float volume = m_audio->eventVolume(event); // row 28: its kind's volume (0: off) for the demo's own sound too
        if (volume > 0.0f) playSound(fallback, at, gain * volume, range, pitch);
        return;
    }
    d.position = at;
    d.gain *= gain;
    d.minDistance = 3.0f;
    d.maxDistance = range;
    d.pitch *= pitch;
    d.category = khy::SoundCategory::Impact;
    m_audio->play(d);
}

void DestructionDemoModule::mark(const glm::vec3& at, const glm::vec3& normal, const std::string& texture, float size, khy::RigidWorld::BodyId body) {
    if (!m_marksOn) return;
    Mark k;
    k.look.texture = texture;
    k.look.position = at;
    k.look.normal = normal;
    k.look.size = size;
    k.look.depth = std::max(0.04f, size * 0.25f);
    k.look.angle = m_rng.range(0.0f, 6.2831853f);
    if (m_marks.size() >= kMaxMarks) {
        m_app->removeDecal(m_marks.front().decal);
        m_marks.erase(m_marks.begin());
    }
    k.decal = m_app->placeDecal(k.look);
    if (!k.decal) return;
    uint32_t object = 0, chunk = 0;
    if (body != khy::RigidWorld::kNoBody && khy_destruct::pieceAt(m_breakables->rigid(), body, at, object, chunk)) {
        const glm::mat4 t = m_breakables->rigid().chunkTransform(object, chunk);
        const glm::mat4 inv = glm::inverse(t);
        k.object = object;
        k.chunk = chunk;
        k.local = glm::vec3(inv * glm::vec4(at, 1.0f));
        k.localNormal = glm::mat3(inv) * normal;
        k.placedAt = t;
    }
    m_marks.push_back(k);
}

void DestructionDemoModule::scorch(const glm::vec3& at, float size) {
    // On the ground under it, and on walls round it.
    khy::RigidWorld& w = m_rigid->world();
    const khy::RigidWorld::RayHit down = w.raycastWithDebris(at + kUp * 0.3f, -kUp, 3.0f);
    if (down.hit) mark(down.point, down.normal, "scorch", size, down.body);
    for (int i = 0; i < 6; ++i) {
        const float a = 6.2831853f * float(i) / 6.0f;
        const glm::vec3 dir(std::cos(a), 0.0f, std::sin(a));
        const khy::RigidWorld::RayHit h = w.raycastWithDebris(at + kUp * 0.2f, dir, size * 0.9f);
        if (h.hit) mark(h.point, h.normal, "scorch", size * (1.0f - h.distance / (size * 0.9f)) * 0.8f + 0.3f, h.body);
    }
}

void DestructionDemoModule::jackhammer(float dt) {
    m_hammering = true;
    m_hammerClock -= dt;
    if (m_hammerClock > 0.0f) return;
    const float rate = std::max(m_hammerRate, 1.0f);
    m_hammerClock += 1.0f / rate;
    if (m_hammerClock < 0.0f) m_hammerClock = 0.0f;
    // The same work a second at any rate: fewer blows, each harder.
    const float perBlow = m_hammerPower * 15.0f / rate;
    glm::vec3 from, dir;
    float reach = 0.0f;
    const PlayerBody* body = m_player ? m_player->body() : nullptr;
    if (body && !m_player->firstPerson()) {
        // The breaker in the hands: straight down its chisel.
        // Placed here, not from m_breakerWorld: that is only set once the hands hold it (not on the first frames).
        const glm::vec3 tip = glm::vec3(breakerPlace(m_player->feet(), m_player->facing()) * glm::vec4(m_arsenal.breaker().tip, 1.0f));
        from = tip + kUp * 0.25f;
        dir = -kUp;
        reach = 0.6f;
    } else {
        // First person or no body: at what you look at, within 2.5 m.
        const khy::Camera& cam = m_app->camera();
        from = cam.position;
        dir = glm::normalize(cam.target - cam.position);
        if (autofireRun() && m_scene == kStreet) dir = glm::normalize(glm::vec3(dir.x, 0.0f, dir.z) * 0.64f + glm::vec3(0.0f, -0.77f, 0.0f));
        reach = 2.5f;
    }
    m_wear->scale = m_toughness;
    const Blow b = hammerBlow(m_rigid->world(), *m_breakables, *m_wear, from, dir, reach, perBlow);
    ++m_hammerBlows;
    if (!b.hit) return;
    const Stuff& st = stuff(b.material);
    // Kees's recordings (tool.jackhammer; the library falls back to stone impacts when it has no breaker).
    playEvent("tool.jackhammer", m_sndHammer[size_t(m_hammerSound++ % 3)], b.point, 0.8f, 40.0f, m_rng.range(0.94f, 1.06f));
    m_fx->smoke(b.point + b.normal * 0.03f, b.normal * 0.6f + glm::vec3(m_rng.range(-0.4f, 0.4f), 0.0f, m_rng.range(-0.4f, 0.4f)), st.chip, 0.12f, 1.4f, 0.45f);
    if (std::getenv("KHY_DESTRUCT_DEBUG"))
        std::printf("[destruct] hammer at %.2f %.2f %.2f on %s: %zu pieces broke%s\n", double(b.point.x), double(b.point.y), double(b.point.z), b.material.c_str(),
                    b.broke.size(), b.object ? "" : " (not a breakable)");
    if (!b.object) return;
    if (m_chipsOn && m_rng.chance(0.5f)) spawnChips(b.point, b.normal, dir, st.chip, 1 + int(m_rng.below(2)), 0.03f);
    dustFrom(b.broke, b.normal);
    if (m_hammerBlows % 3 == 0) mark(b.point, b.normal, "crack", 0.16f, b.body);
    if (m_player) m_player->shake(0.003f);
}

// Kees 2026-11-25: a sledgehammer that really fractures. Where the crosshair is, within reach of the hands:
// khy::RigidBreakables::crackHit cuts the stone round the hit and opens the crack, deeper and wider on the
// same spot each blow; once it is through, the next blow throws the pieces out along the swing.
void DestructionDemoModule::sledgeHit() {
    if (!m_breakables || !m_rigid) return;
    const khy::Camera& cam = m_app->camera();
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    const khy::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(cam.position, dir, autofireRun() ? 14.0f : 8.0f, solidOnly());
    if (!h.hit) return;
    const PlayerBody* body = m_player ? m_player->body() : nullptr;
    const glm::vec3 chest = body && !m_player->firstPerson() ? m_player->feet() + kUp * 1.2f : cam.position;
    if (!autofireRun() && glm::length(h.point - chest) > 2.4f) return; // out of reach: a swing at the air
    // Into the wall from the hands, not along the camera (the camera is behind and above).
    glm::vec3 into = h.point - chest;
    if (glm::dot(into, -h.normal) <= 0.1f * glm::length(into)) into = -h.normal;
    // Row 29c: a placed thing that bends takes the blow as a dent (5 cm a blow at full power), not as a crack.
    const bool bent = m_wakeOn && wakeHit(h.point, into, std::clamp(0.05f * m_sledgePower, 0.01f, 0.2f), h.body);
    const khy::RigidBreakables::CrackHit hit = bent ? khy::RigidBreakables::CrackHit{} : m_breakables->rigid().crackHit(h.point, into, 5.0e5f * m_sledgePower, 0.3f);
    static const std::string kStone = "stone";
    const Stuff& st = stuff(kStone);
    playEvent("impact.stone", m_sndHammer[size_t(m_hammerSound++ % 3)], h.point, 0.9f, 40.0f, m_rng.range(0.9f, 1.05f));
    m_fx->smoke(h.point + h.normal * 0.05f, h.normal * 0.8f, st.chip, 0.2f + 0.04f * float(hit.hits), 1.6f, 0.5f);
    if (m_chipsOn) spawnChips(h.point, h.normal, dir, st.chip, 3 + hit.hits, 0.03f);
    if (m_player) m_player->shake(hit.flew ? 0.02f : 0.008f);
    if (bent) ++m_sledgeHits;
    if (!hit.object) return;
    ++m_sledgeHits;
    if (std::getenv("KHY_DESTRUCT_DEBUG"))
        std::printf("[destruct] sledge hit %d on the spot: %zu cut, %zu in the crack, %.0f%% through%s, %zu thrown\n", hit.hits, hit.cut, hit.cracked,
                    double(hit.depth) * 100.0, hit.through ? " (through: the next hit breaks it out)" : "", hit.flew);
}

// Headless street runs (KHY_DESTRUCT_AUTOFIRE with the jackhammer): the
// breaker is held the whole run, so walk it over the street the way you
// would by hand: a second on a spot, half a metre on, row by row (task
// 132b: standing still, it only dug one hole: 24, then 85 pieces).
void DestructionDemoModule::streetWalk(float dt) {
    if (!m_player) return;
    constexpr int kCols = 7, kRows = 5;
    constexpr float kStep = 0.5f, kHold = 1.0f;
    const int spot = m_walkSpot % (kCols * kRows);
    const int row = spot / kCols, col = spot % kCols;
    const int c = row % 2 == 0 ? col : kCols - 1 - col; // back and forth
    const glm::vec3 face(0.0f, 0.0f, -1.0f);
    // The chisel's spot on the street, and where the feet go for it (breakerPlace: m_breakerAhead ahead).
    const glm::vec3 chisel = m_streetCentre + glm::vec3((float(c) - float(kCols - 1) * 0.5f) * kStep, 0.0f, 1.1f - float(row) * kStep);
    const glm::vec3 feet = m_player->feet();
    glm::vec3 to = chisel - face * m_breakerAhead - feet;
    to.y = 0.0f;
    const float d = glm::length(to);
    if (d > 0.08f) {
        m_player->autoWalk(to / d * std::clamp(d * 2.0f, 0.3f, 0.7f), face);
        return;
    }
    m_player->autoWalk(glm::vec3(0.0f), face);
    m_walkHold += dt;
    if (m_walkHold < kHold) return;
    m_walkHold = 0.0f;
    ++m_walkSpot;
    if (std::getenv("KHY_DESTRUCT_DEBUG")) std::printf("[destruct] breaker: spot %d done, on to the next\n", spot + 1);
}

khy::Magazine* DestructionDemoModule::gunMag() {
    switch (m_tool) {
    case kPistol: return &m_mags[0];
    case kRifle: return &m_mags[1];
    case kFifty: return &m_mags[2];
    default: return nullptr;
    }
}

// The reload button (the second action with a gun in hand).
void DestructionDemoModule::reloadGun() {
    khy::Magazine* mag = gunMag();
    if (mag && mag->startReload(khy::Magazine::kEndless)) playEvent("gun.reload", m_sndClick, handPoint(1), 0.5f, 20.0f);
}

// The gun in hand's magazine: a reload under way finishes, an empty one starts by itself.
void DestructionDemoModule::updateMags(float dt) {
    khy::Magazine* mag = gunMag();
    if (!mag) return;
    mag->update(dt, khy::Magazine::kEndless);
    if (mag->reloadStarted()) playEvent("gun.reload", m_sndClick, handPoint(1), 0.5f, 20.0f);
}

void DestructionDemoModule::updateTools(float dt) {
    updateBreakerBody(dt);
    sledgeUpdate(dt);
    updateMags(dt);
    PlayerBody* body = m_player ? m_player->body() : nullptr;
    const bool aiming = held("aim");
    m_aimHold = std::max(0.0f, m_aimHold - dt);
    // The gun onto the crosshair as it comes up (a fifth of a second), and the
    // shot that waits for it (fire() asked).
    const bool gunUp = gunTool() && (aiming || m_aimHold > 0.0f || m_shotGate.waiting());
    m_gunPoint = std::clamp(m_gunPoint + (gunUp ? dt : -dt) / 0.18f, 0.0f, 1.0f);
    if (m_shotGate.waiting()) {
        m_aimHold = std::max(m_aimHold, 0.8f);
        const khy::GunFit& fit = m_arsenal.gun(gunItem());
        // How far off the barrel was as last drawn; no gun drawn (first person): on the line.
        const float off = m_holding && heldItem() == int(gunItem()) ? khy::barrelOffTarget(m_rightItem, fit.muzzle, fit.forward, aimPoint()) : 0.0f;
        if (!gunTool()) m_shotGate.cancel();
        else if (m_shotGate.update(dt, off)) {
            m_gateOpen = true;
            fire();
            m_gateOpen = false;
            if (std::getenv("KHY_DESTRUCT_DEBUG")) std::printf("[destruct] the shot waited %.0f ms for the barrel (%.1f deg off)\n", double(m_shotGate.lastWait() * 1000.0f), double(off));
        }
    }
    // The arms: guns low, or up when aiming or just after a shot; the breaker's handles.
    if (body) {
        PlayerBody::Upper upper = PlayerBody::Upper::None;
        const bool onFoot = m_scene != kCar && !m_inCrane;
        if (onFoot && gunTool()) upper = aiming || m_aimHold > 0.0f ? PlayerBody::Upper::GunAim : PlayerBody::Upper::GunLow;
        else if (onFoot && (m_tool == kJackhammer || m_tool == kSledge)) upper = PlayerBody::Upper::Tool;
        body->setUpper(upper, m_player->lookPitch());
        body->setLean(upper == PlayerBody::Upper::None);
        // Face where you aim while aiming, shooting, throwing or placing.
        const bool face = onFoot && (aiming || m_aimHold > 0.0f || m_throwIn >= 0.0f || (m_tool == kC4 && m_cooldown > 0.0f) || (m_tool == kSledge && m_sledge.swinging()));
        if (face) m_player->faceCamera(true);
        // The breaker from the side (Kees 2026-11-13, through the 132 run:
        // from behind, the body hides it): the camera looks at the chisel.
        static const char* sideEnv = std::getenv("KHY_DESTRUCT_SIDECAM");
        if (sideEnv) m_breakerSideView = khy::toInt(sideEnv) != 0;
        // KHY_DESTRUCT_HANDCAM=1 (or the panel): close on the hands on the grips instead (task 132e).
        static const char* handEnv = std::getenv("KHY_DESTRUCT_HANDCAM");
        if (handEnv) m_breakerHandView = khy::toInt(handEnv) != 0;
        if (onFoot && m_tool == kJackhammer && !m_player->firstPerson()) {
            const glm::mat4 place = breakerPlace(m_player->feet(), m_player->facing());
            const khy::BreakerFit& f = m_arsenal.breaker();
            if (m_breakerHandView)
                m_player->sideView(glm::vec3(place * glm::vec4((f.handleLeft + f.handleRight) * 0.5f, 1.0f)), 0.42f, 0.0f);
            else if (m_breakerSideView)
                m_player->sideView(glm::vec3(place * glm::vec4(f.tip, 1.0f)));
        }
    }
    // The breaker: up off the chisel and down onto it with every blow; lifted to carry it.
    {
        float lift = 0.0f;
        if (m_hammering) {
            const float period = 1.0f / std::max(m_hammerRate, 1.0f);
            const float phase = 1.0f - std::clamp(m_hammerClock / period, 0.0f, 1.0f);
            lift = kBreakerLift * std::sin(3.14159265f * phase);
        } else if (m_player && m_player->moving()) {
            lift = 0.12f;
        }
        const float k = m_hammering ? 1.0f : std::min(1.0f, dt * 10.0f);
        m_breakerLift += (lift - m_breakerLift) * k;
    }
    // The sledgehammer's head on its way down.
    if (m_sledgeIn >= 0.0f) {
        m_sledgeIn -= dt;
        if (m_sledgeIn < 0.0f) sledgeHit();
    }
    // A throw on its way out of the hand.
    if (m_throwIn >= 0.0f) {
        m_throwIn -= dt;
        if (m_throwIn < 0.0f) spawnThrown(m_throwTool);
    }
    // Charges armed: beeping faster, then they go.
    if (m_detonateIn >= 0.0f) {
        const float before = m_detonateIn;
        m_detonateIn -= dt;
        if (std::floor(before / 0.15f) != std::floor(std::max(m_detonateIn, 0.0f) / 0.15f))
            for (const C4& c : m_c4) playSound(m_sndBeep, c.at, 0.5f, 25.0f, 1.2f);
        if (m_detonateIn < 0.0f) breach();
    }
    // Grenades beep as their fuses burn down, faster near the end.
    for (Grenade& g : m_grenades) {
        if (g.impact) continue; // it goes off when it hits: no countdown
        g.beep -= dt;
        if (g.beep <= 0.0f) {
            g.beep = 0.12f + 0.5f * std::clamp(g.fuse / std::max(m_fuse, 0.1f), 0.0f, 1.0f);
            playSound(m_sndBeep, glm::vec3(m_rigid->world().transform(g.body)[3]), 0.45f, 25.0f);
        }
    }
    // Spent cases go after a while.
    khy::RigidWorld& w = m_rigid->world();
    for (size_t i = 0; i < m_cases.size();) {
        m_cases[i].age += dt;
        if (m_cases[i].age > kCaseLife) {
            w.remove(m_cases[i].body);
            m_cases.erase(m_cases.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    // The flash dies away.
    if (m_flashSlot >= 0 && m_flashLeft > 0.0f) {
        m_flashLeft -= dt;
        khy::Light& l = m_app->lighting().lights[size_t(m_flashSlot)];
        if (m_flashLeft <= 0.0f) l.enabled = false;
        else l.intensity = m_flashPeak * (m_flashLeft / std::max(m_flashTime, 1e-4f));
    }
    m_trails.update(dt);
    // KHY_DESTRUCT_SPEED=0.05 (or 0.05@240: from frame 240 on, or
    // 0.05@240-600: back to full speed at frame 600): the panel's game speed
    // for videos (the range's bullets in flight). Frames count drawn frames.
    {
        static const SpeedSwitch env = speedSwitch(std::getenv("KHY_DESTRUCT_SPEED"));
        static int frames = 0;
        ++frames;
        if (env.speed > 0.0f) {
            if (frames == env.from) m_gameSpeed = env.speed;
            if (env.to > env.from && frames == env.to) m_gameSpeed = 1.0f;
        }
    }
    if (std::fabs(m_app->timeScale() - m_gameSpeed) > 1e-4f) m_app->setTimeScale(m_gameSpeed);

    // This frame's lights: the bullets' heads, the grenades' fuse lights,
    // the charges' LEDs, the throw's arc while aiming one.
    m_glows.clear();
    for (const khy::Projectiles::Shot& s : m_shots->shots()) m_glows.push_back({ s.position, 0.012f, glm::vec3(1.0f, 0.85f, 0.55f), 1.0f });
    for (const Grenade& g : m_grenades)
        if (g.beep > 0.08f) m_glows.push_back({ glm::vec3(w.transform(g.body)[3]) + kUp * 0.06f, 0.012f, glm::vec3(1.0f, 0.15f, 0.1f), 1.0f });
    const bool blink = std::fmod(m_time, m_detonateIn >= 0.0f ? 0.15f : 0.8f) < (m_detonateIn >= 0.0f ? 0.075f : 0.12f);
    if (blink)
        for (const C4& c : m_c4) {
            glm::vec3 at = c.at, n = c.normal;
            khy::RigidBreakables& rb = m_breakables->rigid();
            if (c.object) {
                if (!rb.chunkPresent(c.object, c.chunk)) continue;
                const glm::mat4 t = rb.chunkTransform(c.object, c.chunk);
                at = glm::vec3(t * glm::vec4(c.local, 1.0f));
                n = glm::normalize(glm::mat3(t) * c.localNormal);
            }
            m_glows.push_back({ at + n * 0.07f, 0.01f, glm::vec3(1.0f, 0.1f, 0.05f), 1.0f });
        }
    glm::vec3 reachAt, reachN;
    const bool byHand = m_tool == kC4 && c4Spot(reachAt, reachN);
    if (aiming && thrownTool() && !byHand && m_scene != kCar && !m_inCrane && m_throwIn < 0.0f) {
        // Where it would land: its arc, in dots, and a ring where it hits.
        const int keep = m_throwTool;
        m_throwTool = m_tool;
        glm::vec3 p = handPoint(1), v = throwVelocity(p);
        m_throwTool = keep;
        const glm::vec3 g = w.gravity();
        for (int i = 0; i < 90; ++i) {
            const float h = 1.0f / 30.0f;
            const glm::vec3 next = p + v * h + g * (0.5f * h * h);
            const khy::RigidWorld::RayHit hit = w.raycast(p, next - p, glm::length(next - p));
            if (hit.hit) {
                m_glows.push_back({ hit.point + hit.normal * 0.05f, 0.08f, glm::vec3(1.0f, 0.55f, 0.15f), 0.8f });
                break;
            }
            if (i % 2 == 0 && i > 0) m_glows.push_back({ next, 0.018f, glm::vec3(1.0f, 0.7f, 0.3f), 0.7f });
            p = next;
            v += g * h;
        }
    }
}

void DestructionDemoModule::drawGlows(const khy::RenderContext& ctx) {
    if (!m_glowBalls || m_glows.empty()) return;
    static std::vector<khy::SphereImpostorRenderer::Sphere> spheres;
    spheres.clear();
    for (const Glow& g : m_glows) spheres.push_back({ g.at, g.radius, g.color, g.glow, 0.4f });
    m_glowBalls->draw(ctx, spheres);
}

// The instant-hit option: one ray along the aim, the bullet's energy
// handed over where it lands (no flight time, drop, penetration or
// ricochet; the same marks, chips, wear and sound as a flown bullet).
void DestructionDemoModule::hitscan(const glm::vec3& muzzle, const glm::vec3& dir, float speed, float mass) {
    const khy::RigidWorld::RayHit r = m_rigid->world().raycastWithDebris(muzzle, dir, 400.0f, solidOnly());
    if (!r.hit) return;
    khy::Projectiles::Hit h;
    h.body = r.body;
    h.point = r.point;
    h.normal = r.normal;
    h.velocity = dir * speed;
    h.from = muzzle;
    h.mass = mass;
    h.energy = 0.5f * mass * speed * speed;
    h.stopped = true;
    onHit(h);
    if (m_shots->pushScale > 0.0f && m_rigid->world().mass(r.body) > 0.0f)
        m_rigid->world().addImpulse(r.body, dir * (mass * speed * m_shots->pushScale), r.point);
}

// Thrown charges: the first thing one touches (after a moment, so not the
// hand) it sticks to, flat side on.
void DestructionDemoModule::updateFlyingC4(float dt) {
    khy::RigidWorld& w = m_rigid->world();
    for (size_t i = 0; i < m_flyingC4.size();) {
        FlyingC4& f = m_flyingC4[i];
        f.age += dt;
        const khy::RigidWorld::Contact* touch = nullptr;
        if (f.age > 0.06f)
            for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts())
                if ((c.a == f.body || c.b == f.body) && !cosmetic(c.a == f.body ? c.b : c.a)) {
                    touch = &c;
                    break;
                }
        const glm::vec3 at = glm::vec3(w.transform(f.body)[3]);
        // Lying still without a reported touch (it touched early, or the
        // step's contact list was full): it sticks to what it lies on.
        const bool resting = f.age > 0.3f && glm::length(w.velocity(f.body)) < 0.3f;
        if (!touch && !resting && f.age < 6.0f && at.y > -5.0f) {
            ++i;
            continue;
        }
        if (touch || at.y > -5.0f) {
            // Jolt's normal points from a to b: out of the surface it hit, toward the charge.
            const glm::vec3 n = touch ? glm::normalize(touch->a == f.body ? -touch->normal : touch->normal) : kUp;
            const khy::RigidWorld::RayHit h = w.raycastWithDebris(at + n * 0.2f, -n, 0.6f, [&](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return b != f.body && !cosmetic(b); });
            C4 c;
            c.at = h.hit ? h.point : touch ? touch->point : at;
            c.normal = h.hit ? h.normal : n;
            uint32_t object = 0, chunk = 0;
            if (h.hit) stuffAt(h.body, h.point, &object, &chunk);
            if (object) {
                const glm::mat4 inv = glm::inverse(m_breakables->rigid().chunkTransform(object, chunk));
                c.object = object;
                c.chunk = chunk;
                c.local = glm::vec3(inv * glm::vec4(c.at, 1.0f));
                c.localNormal = glm::mat3(inv) * c.normal;
            }
            m_c4.push_back(c);
            playSound(m_sndClick, c.at, 0.7f, 20.0f, 0.8f); // it slaps on
        }
        w.remove(f.body);
        m_flyingC4.erase(m_flyingC4.begin() + std::ptrdiff_t(i));
    }
}

} // namespace khy_destruct
