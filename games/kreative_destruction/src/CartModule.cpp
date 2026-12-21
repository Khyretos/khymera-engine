#include "CartModule.h"
#include "PlayerModule.h"
#include "KdHotState.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/RigidBreakables.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <typeindex>

namespace starter {

using khy::RigidWorld;
using BodyId = RigidWorld::BodyId;

std::vector<khy::ModuleDependency> CartModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "a cart is a physics body" },
             { std::type_index(typeid(khy::ScriptModule)), true, "the cart.* Lua table" },
             { std::type_index(typeid(PlayerModule)), true, "the hands that push it" } };
}

void CartModule::init(khy::Application& app) {
    m_app = &app;
    m_world = &app.getModule<khy::RigidBodyModule>()->world();
    m_scripts = app.getModule<khy::ScriptModule>();
    registerLua();
}

CartModule::Cart* CartModule::find(int id) {
    for (Cart& c : m_carts)
        if (c.id == id) return &c;
    return nullptr;
}

RigidWorld::BodyId CartModule::pushedBody() const {
    for (const Cart& c : m_carts)
        if (c.pushing) return c.body;
    return m_stepOff; // just let go: still passed through until he is clear of it
}

RigidWorld::BodyId CartModule::pushedBodyNow() const {
    for (const Cart& c : m_carts)
        if (c.pushing) return c.body;
    return RigidWorld::kNoBody;
}

namespace {
// KHY_WHEEL_CLIMB=0: the wheel stands on whatever is under it, however high (before G336's barrel stack fix).
bool wheelClimbOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_WHEEL_CLIMB");
        return !(v && v[0] == '0');
    }();
    return on;
}
// Kees 16 Dec 00:22: "the wheelbarrow acts as a vehicle": once taken it holds its spot in front of him and turns with
// him (no lag behind his facing, no catching up), so the hands stay on the handles. KHY_OPTION_BARROW_VEHICLE=0: the
// heading swung after his facing and the barrow chased its spot at m_maxSpeed / m_maxSpin (before).
bool vehicleOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_OPTION_BARROW_VEHICLE");
        return !(v && v[0] == '0');
    }();
    return on;
}
} // namespace

void CartModule::releaseForReload() {
    if (m_world)
        for (Cart& c : m_carts) {
            letGo(c);
            if (m_world->exists(c.body)) m_world->remove(c.body);
        }
    m_carts.clear();
    if (m_scripts && m_scripts->hasVm()) m_scripts->vm().releaseFunctions("cart");
}

void CartModule::handsOnHandles() {
    PlayerModule* player = m_app ? m_app->getModule<PlayerModule>() : nullptr;
    if (!player) return;
    player->handsOn([this](glm::vec3& l, glm::vec3& r) {
        for (const Cart& p : m_carts)
            if (p.pushing && m_world->exists(p.body)) {
                const glm::vec3 at = m_world->position(p.body);
                const glm::quat turn = m_world->rotation(p.body);
                l = at + turn * gripLocal(p.shape, -1);
                r = at + turn * gripLocal(p.shape, 1);
                return true;
            }
        return false;
    });
}

void CartModule::detachForReload() {
    // The hands' grip finder is this build's code: it may not outlive the library (the new build sets its own).
    if (pushedBodyNow() != RigidWorld::kNoBody)
        if (PlayerModule* player = m_app ? m_app->getModule<PlayerModule>() : nullptr) player->handsOn(nullptr);
    if (m_scripts && m_scripts->hasVm()) m_scripts->vm().releaseFunctions("cart");
}

// G898: a cart's fields, its shape's and the module's (not m_near: this step's scratch).
#define KD_CART_FIELDS(F)                                                                                              \
    F(id) F(body) F(pushing) F(guarded) F(tip) F(tipSlick) F(tipGround) F(tipWheel) F(tipWalk) F(heading) F(spin)       \
    F(lastAxle) F(lastAxleSet) F(lastPos) F(speed) F(lift) F(liftFrom)
#define KD_CART_SHAPE(F)                                                                                               \
    F(tray) F(side) F(wall) F(floorY) F(trayAhead) F(wheelR) F(wheelAhead) F(legsX) F(legsAt) F(gripX) F(gripY)         \
    F(gripAt) F(density) F(friction) F(frontLean) F(tipFriction)
#define KD_CART_TUNED(F) F(m_handleUp) F(m_handleAhead) F(m_tipUp) F(m_turn) F(m_tipReach)

nlohmann::json CartModule::saveState() const {
    nlohmann::json s = nlohmann::json::object();
    nlohmann::json carts = nlohmann::json::array();
    for (const Cart& c : m_carts) {
        nlohmann::json one = nlohmann::json::object(), shape = nlohmann::json::object();
#define KD_PUT_CART(f) kdhot::put(one, #f, c.f);
#define KD_PUT_SHAPE(f) kdhot::put(shape, #f, c.shape.f);
        KD_CART_FIELDS(KD_PUT_CART)
        KD_CART_SHAPE(KD_PUT_SHAPE)
#undef KD_PUT_CART
#undef KD_PUT_SHAPE
        one["shape"] = std::move(shape);
        carts.push_back(std::move(one));
    }
    s["carts"] = std::move(carts);
    nlohmann::json riders = nlohmann::json::array();
    for (const Rider& r : m_riders) {
        nlohmann::json one = nlohmann::json::object();
        kdhot::put(one, "body", r.body);
        kdhot::put(one, "at", r.at);
        kdhot::put(one, "turn", r.turn);
        riders.push_back(std::move(one));
    }
    s["riders"] = std::move(riders);
    kdhot::put(s, "stepOff", m_stepOff);
    kdhot::put(s, "stepOffFor", m_stepOffFor);
    kdhot::put(s, "nextId", m_nextId);
    CartModule fresh; // this build's defaults: a tunable equal to its default is left for the next build's own
#define KD_PUT_TUNED(f) kdhot::putTuned(s, #f, f, fresh.f);
    KD_CART_TUNED(KD_PUT_TUNED)
#undef KD_PUT_TUNED
    return s;
}

void CartModule::loadState(const nlohmann::json& s) {
    if (!s.is_object()) return;
    m_carts.clear();
    m_riders.clear();
    if (auto it = s.find("carts"); it != s.end() && it->is_array())
        for (const nlohmann::json& one : *it) {
            if (!one.is_object()) continue;
            Cart c;
#define KD_TAKE_CART(f) kdhot::take(one, #f, c.f);
            KD_CART_FIELDS(KD_TAKE_CART)
#undef KD_TAKE_CART
            if (auto sh = one.find("shape"); sh != one.end() && sh->is_object()) {
#define KD_TAKE_SHAPE(f) kdhot::take(*sh, #f, c.shape.f);
                KD_CART_SHAPE(KD_TAKE_SHAPE)
#undef KD_TAKE_SHAPE
            }
            if (c.id > 0 && m_world && m_world->exists(c.body)) m_carts.push_back(c);
        }
    if (auto it = s.find("riders"); it != s.end() && it->is_array())
        for (const nlohmann::json& one : *it) {
            if (!one.is_object()) continue;
            Rider r;
            kdhot::take(one, "body", r.body);
            kdhot::take(one, "at", r.at);
            kdhot::take(one, "turn", r.turn);
            if (m_world && m_world->exists(r.body)) m_riders.push_back(r);
        }
    kdhot::take(s, "stepOff", m_stepOff);
    kdhot::take(s, "stepOffFor", m_stepOffFor);
    kdhot::take(s, "nextId", m_nextId);
#define KD_TAKE_TUNED(f) kdhot::take(s, #f, f);
    KD_CART_TUNED(KD_TAKE_TUNED)
#undef KD_TAKE_TUNED
    for (const Cart& c : m_carts) m_nextId = std::max(m_nextId, c.id + 1);
    // The pushed one: the hands go back on its handles (the old build's grip finder went with it).
    if (pushedBodyNow() != RigidWorld::kNoBody) handsOnHandles();
    khy::log::get("Cart")->info("cart: the new build has {} cart(s), {} piece(s) riding (hot reload)", m_carts.size(),
                                m_riders.size());
}
#undef KD_CART_FIELDS
#undef KD_CART_SHAPE
#undef KD_CART_TUNED

glm::vec3 CartModule::axleLocal(const Shape& s) { return { 0.0f, s.wheelR - s.floorY, s.wheelAhead - s.trayAhead }; }

// side 1: the right grip, -1 the left. The cart's +x is the pusher's left (its +z is ahead).
glm::vec3 CartModule::gripLocal(const Shape& s, int side) {
    return { -static_cast<float>(side) * s.gripX, s.gripY - s.floorY, s.gripAt - s.trayAhead };
}

namespace {

// A box's 8 corners round `mid` (half sizes h), for a compound part.
std::vector<glm::vec3> boxPart(const glm::vec3& mid, const glm::vec3& h) {
    std::vector<glm::vec3> pts;
    pts.reserve(8);
    for (int i = 0; i < 8; ++i)
        pts.push_back(mid + glm::vec3((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z));
    return pts;
}

// A wheel: a 16-sided disc round `axle`, its faces across x, `halfW` thick.
std::vector<glm::vec3> wheelPart(const glm::vec3& axle, float r, float halfW) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i < 16; ++i) {
        const float a = glm::two_pi<float>() * static_cast<float>(i) / 16.0f;
        for (const float x : { -halfW, halfW }) pts.push_back(axle + glm::vec3(x, r * std::sin(a), r * std::cos(a)));
    }
    return pts;
}

glm::quat yawQuat(const glm::vec3& heading) { return glm::angleAxis(std::atan2(heading.x, heading.z), glm::vec3(0.0f, 1.0f, 0.0f)); }

} // namespace

void CartModule::placePushed(Cart& c, float dt) {
    PlayerModule* player = m_app->getModule<PlayerModule>();
    if (!player) return;
    const Shape& s = c.shape;
    const glm::vec3 feet = player->position();
    // The heading swings toward the way he faces at most m_turn degrees a second: a barrow turns round its wheel, it is
    // not whipped round with the body.
    glm::vec3 f = player->facing();
    f.y = 0.0f;
    if (glm::length(f) > 1e-4f && vehicleOn()) {
        c.heading = glm::normalize(f); // (his turn is already held to m_turn x m_bodyTurn: limitTurn)
    } else if (glm::length(f) > 1e-4f) {
        f = glm::normalize(f);
        const float cross = c.heading.x * f.z - c.heading.z * f.x;
        const float ang = std::acos(std::clamp(glm::dot(c.heading, f), -1.0f, 1.0f));
        const float step = glm::radians(m_turn) * dt;
        if (ang <= step) {
            c.heading = f;
        } else {
            // turned about up by step toward f (the sign from the cross product: + turns +z toward +x)
            const float a = cross >= 0.0f ? -step : step;
            c.heading = glm::normalize(glm::vec3(glm::angleAxis(a, glm::vec3(0.0f, 1.0f, 0.0f)) * c.heading));
        }
    }
    // Tipped past m_letSlide its tray is slick (tipFriction): the shake a real one gets to empty it.
    if ((c.tip > m_letSlide) != c.tipSlick) {
        c.tipSlick = c.tip > m_letSlide;
        RigidWorld::Surface sf = m_world->surface(c.body);
        sf.friction = c.tipSlick ? c.shape.tipFriction : c.shape.friction;
        m_world->setSurface(c.body, sf);
    }
    float up = m_handleUp + (m_tipUp - m_handleUp) * std::clamp(c.tip, 0.0f, 1.0f);
    // Taken: the grips come up from where they lay over m_liftTime s, eased, so what lies in it stays.
    c.lift = std::min(1.0f, c.lift + dt / m_liftTime);
    const float e = c.lift * c.lift * (3.0f - 2.0f * c.lift);
    up = c.liftFrom + (up - c.liftFrom) * e;
    glm::vec3 hands = feet + c.heading * m_handleAhead + glm::vec3(0.0f, up, 0.0f);
    const glm::vec3 grip = (gripLocal(s, -1) + gripLocal(s, 1)) * 0.5f;
    const glm::vec3 d = axleLocal(s) - grip; // grip to axle, in its own space (y up, z ahead)
    const float len = glm::length(d);
    const float tiltLocal = std::atan2(d.y, d.z);
    // The wheel stands on what is under it (the level, a ramp, and a parked trailer's deck: static bodies and heavy
    // dynamic ones, never its own load, which rides kinematic): where it is depends on the tilt, so three rounds. Static
    // only, a trailer's deck was "not there": the wheel went down through it and the kinematic barrow threw the trailer
    // 3.5 m up (G490 trailer_ramp, n130).
    float lh = len;
    float tiltWorld = tiltLocal;
    auto onlyStatic = [](BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; };
    auto standable = [](BodyId, RigidWorld::Motion m) { return m != RigidWorld::Motion::Kinematic; };
    const float rayFrom = std::max(hands.y, feet.y) + 1.0f;
    auto groundAt = [&](const glm::vec3& at) {
        const glm::vec3 from(at.x, rayFrom, at.z), down(0.0f, -1.0f, 0.0f);
        RigidWorld::RayHit hit = m_world->raycast(from, down, 4.0f, standable);
        // a loose piece under the wheel is pushed aside, not climbed (light dynamic bodies don't hold a barrow up)
        if (hit.hit && m_world->mass(hit.body) > 0.0f && m_world->mass(hit.body) < m_standMass) hit = m_world->raycast(from, down, 4.0f, onlyStatic);
        return hit.hit ? hit.point.y : feet.y;
    };
    // An edge ahead (the ramp's deck over the skip, a drop off a wall): the wheel stops on it and the barrow with it,
    // as a real one rolls up to a skip's rim and is tipped over it; how far back from the hands that puts it.
    // (Measured from the ground under the feet, not the feet: just taken, or jumping, they are off it.)
    const float underFeet = groundAt(feet);
    // Tipped on a slope (the ramp up to a pickup's tailgate) the wheel stands higher than the feet: the grips go up by
    // that much more, so a full tip leans it over the wheel as far as on flat ground (else it only levels the tray).
    // The rise is the one under the wheel as the tip begins: tipping rolls the wheel on past the edge it stopped at.
    // (From where he stands now: he steps up the ramp behind it as it tips.)
    if (c.tip <= 0.01f) {
        c.tipGround = c.lastAxleSet ? groundAt(c.lastAxle) : underFeet;
    } else {
        hands.y += std::clamp(c.tip, 0.0f, 1.0f) * std::clamp(c.tipGround - underFeet, 0.0f, m_tipRiseMax);
    }
    // (G334, 18d740028: tipUp 1.75 m plus a wheel up to m_tipRiseMax higher put the grips 2.75 m over the ground, and
    // the hands went with them: arms straight up over the head at the walkway.) The grips go no higher than a
    // person's hands reach, m_gripsTop over the ground under the feet; the barrow stands that much less steep.
    hands.y = std::min(hands.y, underFeet + m_gripsTop);
    // Tipping, a barrow turns over its wheel: the steeper it stands the nearer the wheel comes to the hands, so the hands
    // reach forward (at most m_tipReach m) to keep the wheel where it stood, and past that he steps up behind it; else it
    // rolled 1.4 m back from the tailgate.
    const float toWheel = c.tip > 0.01f ? glm::dot(c.tipWheel - hands, c.heading) : 0.0f;
    // A side ahead of the wheel (a stack of barrels, a wall's foot): the wheel rolls up at most m_wheelClimb over the ground
    // it stood on, and stops at anything higher, as at an edge. (G336, BUILD b302d76a4 f840: pushed into the yard's barrel
    // stack, the ray under the wheel met the barrels' top and the barrow stood on them, 1.16 m up in one step, grips 2 m up.)
    // Not while tipped: tipping rolls the wheel on over the rim it stopped at.
    const bool climbLimit = c.tip <= 0.01f && wheelClimbOn();
    const float wheelTop = (c.lastAxleSet ? c.lastAxle.y - s.wheelR : underFeet) + m_wheelClimb;
    float back = 0.0f, ahead = 0.0f, axleY = 0.0f;
    for (int round = 0; round < 3; ++round) {
        ahead = c.tip > 0.01f ? std::clamp(toWheel - lh, 0.0f, m_tipReach) : 0.0f;
        const glm::vec3 wheelAt = hands + c.heading * (lh + ahead - back);
        float ground = groundAt(wheelAt);
        if (round == 2 && ground < underFeet - m_edgeDrop) {
            float b = 0.0f;
            while (b < lh + ahead && groundAt(wheelAt - c.heading * b) < underFeet - m_edgeDrop) b += 0.02f;
            back += b;
            ground = groundAt(wheelAt - c.heading * b);
        }
        if (climbLimit && ground > wheelTop) {
            if (round < 2) {
                ground = wheelTop - m_wheelClimb; // (the tilt of the rounds before: as on the ground it stood on)
            } else {
                float b = 0.0f;
                while (b < lh + ahead && groundAt(wheelAt - c.heading * b) > wheelTop) b += 0.02f;
                back += b;
                ground = std::min(groundAt(wheelAt - c.heading * b), wheelTop);
            }
        }
        axleY = ground + s.wheelR;
        // (Tipped it may stand almost on end over the wheel: a dump goes as far as the hands lift it.)
        const float most = c.tip > m_letSlide ? 0.995f : 0.95f;
        tiltWorld = std::asin(std::clamp((axleY - hands.y) / len, -most, 0.95f));
        lh = len * std::cos(tiltWorld);
    }
    // Its legs clear what they pass over, as a real one's handles are lifted over a step: rolled up a trailer's ramp the
    // legs met the deck's back edge below the wheel and the kinematic barrow shoved the trailer 0.6 m along (n133).
    // (Not while its wheel is stopped at an edge, ready to tip over it: lifted there it spilled a 17.6 kg piece beside
    // the pickup, pickup_ramp.)
    if (c.tip <= 0.01f && back <= 0.0f) {
        for (int pass = 0; pass < 2; ++pass) {
            const glm::quat q = yawQuat(c.heading) * glm::angleAxis(tiltLocal - tiltWorld, glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 at = hands + c.heading * (ahead - back) - q * grip;
            const glm::vec3 axleNow = at + q * axleLocal(s);
            float lift = 0.0f, reach = 1.0f;
            for (int side = -1; side <= 1; side += 2) {
                const glm::vec3 foot = at + q * glm::vec3(float(side) * s.legsX, -s.floorY, s.legsAt - s.trayAhead);
                // only a step up to the wheel's level (a deck's edge), not a slope it climbs: lifted on the pickup's
                // ramp too, the tip at the tailgate went differently and spilled the 17.6 kg piece (pickup_ramp)
                const float under = groundAt(foot + c.heading * 0.06f); // a little ahead: before the leg reaches the edge
                if (under < axleY - s.wheelR - 0.03f) continue;
                const float short_ = under + m_legClear - foot.y;
                if (short_ > lift) {
                    lift = short_;
                    reach = std::max(0.2f, glm::dot(axleNow - foot, c.heading));
                }
            }
            if (lift <= 0.0f) break;
            // turned about the wheel: the hands go up by the legs' shortfall times how much farther they are from it
            hands.y += std::min(lift * lh / reach, m_legLiftMax);
            tiltWorld = std::asin(std::clamp((axleY - hands.y) / len, -0.95f, 0.95f));
            lh = len * std::cos(tiltWorld);
        }
    }
    hands += c.heading * (ahead - back);
    // ...and while the grips stand past what his arms reach with the body leaned (G335, HARD r2: full-tip grips ~2.03 m
    // from the ankles are at the edge of reach at any lean; BUILD 322e12fe7 hands 13-18 cm off): he steps in behind it.
    const bool walk = c.tip > 0.01f && (toWheel - lh > m_tipReach + 0.05f || player->handsShort() > m_tipShort);
    if (walk != c.tipWalk) {
        c.tipWalk = walk;
        player->steer(walk ? std::optional<glm::vec3>(c.heading) : std::nullopt, true);
    }
    if (c.tip <= 0.01f) c.tipWheel = hands + c.heading * lh;
    player->blockAhead(back > 0.01f ? std::optional<glm::vec3>(c.heading) : std::nullopt);
    // Turned about its own x by tiltLocal - tiltWorld, so grip-to-axle points down to the wheel, then to the heading.
    const glm::quat want = yawQuat(c.heading) * glm::angleAxis(tiltLocal - tiltWorld, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec3 wantPos = hands - want * grip;
    // There at most m_maxSpeed m/s and m_maxSpin rad/s (taking the handles lifts it smoothly; a sudden jump would throw
    // what lies in it out).
    const glm::vec3 nowPos = m_world->position(c.body);
    glm::quat nowRot = m_world->rotation(c.body);
    if (glm::dot(nowRot, want) < 0.0f) nowRot = -nowRot;
    const float step = std::max(dt, 1e-4f);
    glm::vec3 pos = wantPos;
    const glm::vec3 move = wantPos - nowPos;
    // (held in place once lifted: only the lift itself eases in)
    const bool locked = vehicleOn() && c.lift >= 1.0f;
    if (!locked && glm::length(move) > m_maxSpeed * step) pos = nowPos + glm::normalize(move) * (m_maxSpeed * step);
    const float angle = 2.0f * std::acos(std::clamp(glm::dot(nowRot, want), -1.0f, 1.0f));
    const glm::quat rot = !locked && angle > m_maxSpin * step ? glm::slerp(nowRot, want, m_maxSpin * step / angle) : want;
    m_world->moveKinematic(c.body, pos, rot, step);
    // the wheel's turn, from how far its axle went along the heading
    const glm::vec3 axle = pos + rot * axleLocal(s);
    if (c.lastAxleSet) c.spin += glm::dot(axle - c.lastAxle, c.heading) / s.wheelR;
    c.lastAxle = axle;
    c.lastAxleSet = true;
    c.speed = dt > 1e-4f ? glm::length(pos - c.lastPos) / dt : 0.0f;
    c.lastPos = pos;
    // Its motion this step, as moveKinematic gives it (the body's own velocity is last step's): what its load is held to.
    glm::quat dq = rot * glm::inverse(nowRot);
    if (dq.w < 0.0f) dq = -dq;
    const float dAngle = 2.0f * std::acos(std::clamp(dq.w, -1.0f, 1.0f));
    const glm::vec3 dAxis(dq.x, dq.y, dq.z);
    const glm::vec3 spinNow = glm::length(dAxis) > 1e-6f ? glm::normalize(dAxis) * (dAngle / step) : glm::vec3(0.0f);
    holdLoad(c, nowPos, (pos - nowPos) / step, spinNow, rot, pos, dt);
    std::vector<BodyId> notRoof{ c.body };
    for (const Rider& r : m_riders) notRoof.push_back(r.body);
    player->roomIgnore(std::move(notRoof));
}

// What lies in the tray of a pushed cart rides along with it, held where it lies (as games carry what stands on a
// moving platform: Unity parents it to the platform, Godot's AnimatableBody3D carries it; a held piece is made
// kinematic and moved with its holder, Unity's isKinematic while grabbed). Physics alone dropped it: a game's cart turns
// and climbs as fast as the stick, and the boards slid out over its back in the tests (2026-12-01). A piece that comes
// to rest in it is taken along (moving with it within m_catch m/s); one picked up (carry) is let go; tipped past
// m_letSlide, or let go, all of it is loose again with the cart's motion, and slides out over the wheel.
void CartModule::holdLoad(const Cart& c, const glm::vec3& from, const glm::vec3& vel, const glm::vec3& cartSpin, const glm::quat& rot,
                          const glm::vec3& pos, float dt) {
    if (dt <= 0.0f) return;
    if (c.tip > m_letSlide) {
        releaseLoad(from, vel, cartSpin);
        return;
    }
    khy::ScriptBreakables* sb = m_scripts ? m_scripts->rigidBreakables() : nullptr;
    // The riders: moved with it; one someone took (dynamic again: mass above 0) is no longer one.
    for (auto r = m_riders.begin(); r != m_riders.end();) {
        if (!m_world->exists(r->body) || m_world->mass(r->body) > 0.0f) {
            if (sb && m_world->exists(r->body)) sb->rigid().guardBody(r->body, 0.0f);
            r = m_riders.erase(r);
            continue;
        }
        m_world->moveKinematic(r->body, pos + rot * r->at, rot * r->turn, dt);
        ++r;
    }
    const Shape& s = c.shape;
    const glm::vec3 half(s.tray.x * 0.5f - s.wall, (s.side + 0.3f) * 0.5f, s.tray.z * 0.5f - s.wall);
    const glm::vec3 mid(0.0f, s.tray.y * 0.5f + half.y, 0.0f); // the tray's inside, from the floor up past the sides
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 k((i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y, (i & 4) ? half.z : -half.z);
        const glm::vec3 w = from + rot * (mid + k);
        lo = glm::min(lo, w);
        hi = glm::max(hi, w);
    }
    m_near.clear();
    m_world->bodiesInBox(lo, hi, m_near, true);
    const glm::quat inv = glm::inverse(rot);
    for (const RigidWorld::BodyBox& b : m_near) {
        if (b.id == c.body || b.motion != RigidWorld::Motion::Dynamic) continue;
        if (std::any_of(m_riders.begin(), m_riders.end(), [&](const Rider& r) { return r.body == b.id; })) continue;
        const glm::vec3 l = inv * (b.center - from) - mid;
        if (std::abs(l.x) > half.x || std::abs(l.y) > half.y || std::abs(l.z) > half.z) continue;
        const glm::vec3 vCart = vel + glm::cross(cartSpin, b.center - from);
        if (glm::length(b.velocity - vCart) > m_catch) continue; // still falling in, or bouncing
        const glm::vec3 bodyAt = m_world->position(b.id);
        Rider r;
        r.body = b.id;
        r.at = inv * (bodyAt - from);
        r.turn = inv * m_world->rotation(b.id);
        m_world->setMotion(b.id, RigidWorld::Motion::Kinematic);
        m_world->moveKinematic(b.id, pos + rot * r.at, rot * r.turn, dt);
        if (sb) sb->rigid().guardBody(b.id, m_guard); // its knocks while it rides break nothing
        m_riders.push_back(r);
    }
}

// The riders are loose again, moving as the cart did, and can break again (tipped out, let go).
void CartModule::releaseLoad(const glm::vec3& from, const glm::vec3& vel, const glm::vec3& spin) {
    khy::ScriptBreakables* sb = m_scripts ? m_scripts->rigidBreakables() : nullptr;
    for (const Rider& r : m_riders) {
        if (!m_world->exists(r.body)) continue;
        if (m_world->mass(r.body) <= 0.0f) {
            m_world->setMotion(r.body, RigidWorld::Motion::Dynamic);
            m_world->setVelocity(r.body, vel + glm::cross(spin, m_world->position(r.body) - from));
            m_world->setAngularVelocity(r.body, spin);
        }
        if (sb) sb->rigid().guardBody(r.body, 0.0f);
    }
    m_riders.clear();
}

// A cart that goes while pushed (removed, cleared): the player's capsule and turning are his own again.
void CartModule::letGo(Cart& c) {
    if (!c.pushing) return;
    c.pushing = false;
    if (c.tipSlick && m_world->exists(c.body)) { // let go tipped: its own friction again
        RigidWorld::Surface sf = m_world->surface(c.body);
        sf.friction = c.shape.friction;
        m_world->setSurface(c.body, sf);
    }
    c.tipSlick = false;
    if (c.tipWalk) {
        c.tipWalk = false;
        if (PlayerModule* p = m_app->getModule<PlayerModule>()) p->steer(std::nullopt);
    }
    if (m_world->exists(c.body)) releaseLoad(m_world->position(c.body), m_world->velocity(c.body), m_world->angularVelocity(c.body));
    else releaseLoad(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f));
    if (PlayerModule* player = m_app->getModule<PlayerModule>()) {
        stepOff(c.body);
        player->limitTurn(0.0f);
        player->handsOn(nullptr);
        player->blockAhead(std::nullopt);
        player->roomIgnore({});
    }
}

// Let go of (a jump, G, Use): his capsule still passes through the cart until he is clear of it, or he would stand inside
// it (BUILD Round 7: jumping off, he landed on the barrow and sank into it).
void CartModule::stepOff(BodyId body) {
    m_stepOff = body;
    m_stepOffFor = 0.0f;
}

void CartModule::update(const khy::UpdateContext& ctx) {
    if (!m_world) return;
    if (m_stepOff != RigidWorld::kNoBody) {
        m_stepOffFor += ctx.dt;
        PlayerModule* player = m_app->getModule<PlayerModule>();
        bool clear = !m_world->exists(m_stepOff) || !player;
        if (!clear && m_stepOffFor > m_stepOffMin) {
            // clear: his capsule (feet to head, m_stepOffRadius round) is outside the cart's bounds
            m_near.clear();
            const glm::vec3 feet = player->position();
            const glm::vec3 r(m_stepOffRadius, 0.0f, m_stepOffRadius);
            m_world->bodiesInBox(feet - r, feet + r + glm::vec3(0.0f, 1.8f, 0.0f), m_near, true);
            clear = std::none_of(m_near.begin(), m_near.end(), [&](const RigidWorld::BodyBox& b) { return b.id == m_stepOff; });
        }
        if (clear) {
            if (player && player->character() != 0 && pushedBodyNow() == RigidWorld::kNoBody)
                m_world->setCharacterIgnore(player->character(), RigidWorld::kNoBody);
            m_stepOff = RigidWorld::kNoBody;
        }
    }
    for (Cart& c : m_carts) {
        if (!m_world->exists(c.body)) {
            letGo(c);
            continue;
        }
        // A barrow carries breakable pieces: its knocks on them (taking the handles, a turn, the ramp) break nothing, as
        // CarryModule guards a carried piece (RigidBreakables::guardBody); a real crash, over m_guard N s, still does.
        if (!c.guarded)
            if (khy::ScriptBreakables* sb = m_scripts ? m_scripts->rigidBreakables() : nullptr) {
                sb->rigid().guardBody(c.body, m_guard);
                c.guarded = true;
            }
        if (c.pushing) placePushed(c, ctx.dt);
        else c.lastAxleSet = false;
    }
}

void CartModule::registerLua() {
    if (!m_scripts) return;
    khy::ScriptVM& vm = m_scripts->vm();
    vm.registerFunction("cart", "spawn", [this](lua_State* L) {
        const glm::vec3 at = khy::ScriptVM::toVec3(L, 1);
        const float yaw = glm::radians(static_cast<float>(luaL_optnumber(L, 2, 0.0)));
        Shape s;
        if (lua_istable(L, 3)) {
            auto num = [L](const char* k, float& v) { v = khy::ScriptVM::fieldNumber(L, 3, k, v); };
            s.tray = khy::ScriptVM::fieldVec3(L, 3, "tray", s.tray);
            num("side", s.side); num("wall", s.wall); num("floorY", s.floorY); num("trayAhead", s.trayAhead);
            num("wheelR", s.wheelR); num("wheelAhead", s.wheelAhead); num("legsX", s.legsX); num("legsAt", s.legsAt);
            num("gripX", s.gripX); num("gripY", s.gripY); num("gripAt", s.gripAt); num("density", s.density); num("friction", s.friction);
            num("frontLean", s.frontLean); num("tipFriction", s.tipFriction);
        }
        // Its parts in its own space (the floor's middle is the origin), a hair apart.
        RigidWorld::BodyDesc desc;
        desc.shape = RigidWorld::Shape::Compound;
        const glm::vec3 T = s.tray * 0.5f;
        // The floor and sides are solid m_solid thick at least, grown outward (the inside stays the tray's): a thin side
        // moved fast as a kinematic body steps through a thin board instead of pushing it.
        const float fy = std::max(T.y, m_solid * 0.5f);
        desc.parts.push_back(boxPart(glm::vec3(0.0f, T.y - fy, 0.0f), glm::vec3(T.x, fy, T.z)));
        const float sideY = T.y + s.side * 0.5f + 0.002f, w = s.wall * 0.5f, cw = std::max(w, m_solid * 0.5f);
        const float inX = T.x - 2.0f * w, inZ = T.z - 2.0f * w; // the inner faces
        // The front side leans out by frontLean at its top (the sides reach as far up there), as the barrow's lip: tipped,
        // the load slides out over it instead of resting against an upright wall.
        const float lean = std::max(0.0f, s.frontLean);
        auto leaned = [&](std::vector<glm::vec3> pts) {
            for (glm::vec3& p : pts) {
                if (p.z > 0.0f) p.z += lean * std::clamp((p.y - (sideY - s.side * 0.5f)) / s.side, 0.0f, 1.0f);
            }
            return pts;
        };
        desc.parts.push_back(leaned(boxPart(glm::vec3(inX + cw, sideY, 0.0f), glm::vec3(cw, s.side * 0.5f, T.z))));
        desc.parts.push_back(leaned(boxPart(glm::vec3(-(inX + cw), sideY, 0.0f), glm::vec3(cw, s.side * 0.5f, T.z))));
        desc.parts.push_back(leaned(boxPart(glm::vec3(0.0f, sideY, inZ + cw), glm::vec3(inX - 0.003f, s.side * 0.5f, cw))));
        desc.parts.push_back(boxPart(glm::vec3(0.0f, sideY, -(inZ + cw)), glm::vec3(inX - 0.003f, s.side * 0.5f, cw)));
        const float legH = s.floorY - T.y - 0.004f;
        for (const float x : { -s.legsX, s.legsX })
            desc.parts.push_back(boxPart(glm::vec3(x, -T.y - 0.002f - legH * 0.5f, s.legsAt - s.trayAhead), glm::vec3(0.02f, legH * 0.5f, 0.02f)));
        desc.parts.push_back(wheelPart(axleLocal(s), s.wheelR, 0.04f));
        desc.motion = RigidWorld::Motion::Dynamic;
        desc.rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        desc.position = at + desc.rotation * glm::vec3(0.0f, s.floorY + 0.01f, s.trayAhead);
        desc.density = s.density;
        desc.friction = s.friction;
        desc.hullRadius = 0.005f;
        const BodyId body = m_world->add(desc);
        if (body == RigidWorld::kNoBody) return 0;
        Cart c;
        c.id = m_nextId++;
        c.body = body;
        c.shape = s;
        c.heading = desc.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
        m_carts.push_back(c);
        lua_pushinteger(L, c.id);
        return 1;
    });
    vm.registerFunction("cart", "push", [this](lua_State* L) {
        Cart* c = find(static_cast<int>(luaL_checkinteger(L, 1)));
        if (!c || !m_world->exists(c->body)) return 0;
        const bool on = lua_toboolean(L, 2);
        PlayerModule* player = m_app->getModule<PlayerModule>();
        if (on && !c->pushing) {
            glm::vec3 f = m_world->rotation(c->body) * glm::vec3(0.0f, 0.0f, 1.0f);
            f.y = 0.0f;
            c->heading = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, 1.0f);
            c->tip = 0.0f;
            c->lastPos = m_world->position(c->body);
            c->lift = 0.0f;
            if (player) {
                const glm::quat r = m_world->rotation(c->body);
                const glm::vec3 g = (gripLocal(c->shape, -1) + gripLocal(c->shape, 1)) * 0.5f;
                c->liftFrom = (c->lastPos + r * g).y - player->position().y;
            }
            m_world->setMotion(c->body, RigidWorld::Motion::Kinematic);
            if (player && player->character() != 0) m_world->setCharacterIgnore(player->character(), c->body);
            m_stepOff = RigidWorld::kNoBody;
            if (player) {
                player->limitTurn(m_turn * m_bodyTurn);
                handsOnHandles();
            }
        } else if (!on && c->pushing) {
            const glm::vec3 v = m_world->velocity(c->body);
            m_world->setMotion(c->body, RigidWorld::Motion::Dynamic);
            m_world->setVelocity(c->body, v);
            stepOff(c->body);
            if (player) {
                player->limitTurn(0.0f);
                player->handsOn(nullptr);
                player->blockAhead(std::nullopt);
                player->roomIgnore({});
            }
            releaseLoad(m_world->position(c->body), v, m_world->angularVelocity(c->body));
        }
        c->pushing = on;
        lua_pushboolean(L, c->pushing);
        return 1;
    });
    vm.registerFunction("cart", "tip", [this](lua_State* L) {
        if (Cart* c = find(static_cast<int>(luaL_checkinteger(L, 1)))) c->tip = std::clamp(static_cast<float>(luaL_checknumber(L, 2)), 0.0f, 1.0f);
        return 0;
    });
    vm.registerFunction("cart", "tune", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            m_handleUp = std::clamp(khy::ScriptVM::fieldNumber(L, 1, "handleUp", m_handleUp), 0.3f, 1.5f);
            m_handleAhead = std::clamp(khy::ScriptVM::fieldNumber(L, 1, "handleAhead", m_handleAhead), 0.2f, 1.2f);
            m_tipUp = std::clamp(khy::ScriptVM::fieldNumber(L, 1, "tipUp", m_tipUp), 0.5f, 2.2f);
            m_tipReach = std::clamp(khy::ScriptVM::fieldNumber(L, 1, "tipReach", m_tipReach), 0.0f, 1.2f);
            m_turn = std::clamp(khy::ScriptVM::fieldNumber(L, 1, "turn", m_turn), 10.0f, 720.0f);
            // G876: what was fixed in this file (B.cart in data/balance.json, the editor's Game data). KHY_OPTION_KD_CART_TUNE=off:
            // only the five above, the rest as built (the before).
            const char* off = std::getenv("KHY_OPTION_KD_CART_TUNE");
            if (!(off && std::string(off) == "off")) {
                const auto num = [L](const char* key, float& v, float lo, float hi) {
                    v = std::clamp(khy::ScriptVM::fieldNumber(L, 1, key, v), lo, hi);
                };
                num("maxSpeed", m_maxSpeed, 0.5f, 20.0f);
                num("maxSpin", m_maxSpin, 0.5f, 20.0f);
                num("liftTime", m_liftTime, 0.05f, 3.0f);
                num("edgeDrop", m_edgeDrop, 0.05f, 2.0f);
                num("wheelClimb", m_wheelClimb, 0.0f, 1.0f);
                num("solid", m_solid, 0.01f, 0.3f); // (a cart spawned after this)
                num("bodyTurn", m_bodyTurn, 0.1f, 2.0f);
                num("guard", m_guard, 0.0f, 500.0f);
                num("stepOffMin", m_stepOffMin, 0.0f, 3.0f);
                num("stepOffRadius", m_stepOffRadius, 0.1f, 1.0f);
                num("catch", m_catch, 0.0f, 10.0f);
                num("legClear", m_legClear, 0.0f, 0.5f);
                num("legLiftMax", m_legLiftMax, 0.0f, 2.0f);
                num("standMass", m_standMass, 1.0f, 5000.0f);
                num("letSlide", m_letSlide, 0.0f, 1.0f);
                num("tipRiseMax", m_tipRiseMax, 0.0f, 3.0f);
                num("tipShort", m_tipShort, 0.0f, 1.0f);
                num("gripsTop", m_gripsTop, 0.5f, 3.0f);
            }
        }
        return 0;
    });
    vm.registerFunction("cart", "state", [this](lua_State* L) {
        Cart* c = find(static_cast<int>(luaL_checkinteger(L, 1)));
        if (!c || !m_world->exists(c->body)) return 0;
        const glm::vec3 pos = m_world->position(c->body);
        const glm::quat rot = m_world->rotation(c->body);
        lua_newtable(L);
        auto vec = [L](const char* k, const glm::vec3& v) { khy::ScriptVM::pushVec3(L, v); lua_setfield(L, -2, k); };
        vec("pos", pos);
        vec("forward", rot * glm::vec3(0.0f, 0.0f, 1.0f));
        vec("up", rot * glm::vec3(0.0f, 1.0f, 0.0f));
        vec("right", rot * glm::vec3(-1.0f, 0.0f, 0.0f));
        vec("wheel", pos + rot * axleLocal(c->shape));
        lua_pushnumber(L, double(c->spin));
        lua_setfield(L, -2, "spin");
        lua_pushboolean(L, c->pushing);
        lua_setfield(L, -2, "pushing");
        lua_pushnumber(L, double(c->speed));
        lua_setfield(L, -2, "speed");
        lua_pushinteger(L, static_cast<lua_Integer>(c->body));
        lua_setfield(L, -2, "body");
        lua_newtable(L);
        vec("left", pos + rot * gripLocal(c->shape, -1));
        vec("right", pos + rot * gripLocal(c->shape, 1));
        lua_setfield(L, -2, "grips");
        return 1;
    });
    vm.registerFunction("cart", "remove", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        for (auto it = m_carts.begin(); it != m_carts.end(); ++it)
            if (it->id == id) {
                letGo(*it);
                if (m_world->exists(it->body)) m_world->remove(it->body);
                m_carts.erase(it);
                break;
            }
        return 0;
    });
    vm.registerFunction("cart", "clear", [this](lua_State*) {
        for (Cart& c : m_carts) {
            letGo(c);
            if (m_world->exists(c.body)) m_world->remove(c.body);
        }
        m_carts.clear();
        return 0;
    });
}

} // namespace starter
