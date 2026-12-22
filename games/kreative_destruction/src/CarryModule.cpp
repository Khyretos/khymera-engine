#include "CarryModule.h"
#include "PlayerModule.h"
#include "PlayerBody.h"
#include "CartModule.h"
#include "KdHotState.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <limits>
#include <map>
#include <typeindex>

namespace starter {

using khy::RigidWorld;
using BodyId = RigidWorld::BodyId;

namespace {
// G240 r4 (5d4b9a34d: the left thumb 35 mm in the plank for 10 frames at the pick-up): the hands went for the piece
// already turned square to the body while it lay turned (66 deg), then it swung round through the still hands in pinIn.
// Now the hands take it as it lies, and its turn comes round with them over the rise. KHY_CARRY_PICK_TURN=0: before.
bool pickTurnOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_CARRY_PICK_TURN");
        return !(v && v[0] == '0');
    }();
    return on;
}
// G240 r5 (9f0c6592f: palms 42-44 mm in for 9 frames): a plank picked up 1.4 m off, lying tilted 64 deg, came in to the
// hands still tilted (its turn eased with its middle) and its face swept through the palms waiting at full reach. Now it
// turns square where it lies first (pickTurnFor s for a quarter turn, out of reach or on the hands alike), then comes
// up level. KHY_CARRY_TURN_FIRST=0: r4 (turn and rise together).
bool turnFirstOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_CARRY_TURN_FIRST");
        return !(v && v[0] == '0');
    }();
    return on;
}
// G240 r6 (1b71ea8cb: fingers 35 mm in for 9 frames with turn-first on and off alike): the plank, picked up 1.4 m off,
// came up on a clock while the palms were still 0.3-0.6 m from their slots (out of reach: they caught up as it rose), so
// they met it at its edge and swung in under it through it. Now it comes in level (along the ground) on the clock, and up
// only while both palms are within pickHandsOn of their slots (at most pickHandsWait s held low).
// KHY_CARRY_HANDS_FIRST=0: r5 (up on the clock).
bool handsFirstOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_CARRY_HANDS_FIRST");
        return !(v && v[0] == '0');
    }();
    return on;
}
// G240 r7 (coordinator 14 Dec: a plank sliding 1.4 m along the ground to the player is magic to the eye): a low piece
// out of reach is walked to first (PlayerModule::autoWalk, at most pickApproachFor s): to pickStandOff beside its middle,
// facing it, then bent down to; it never travels to the player. KHY_CARRY_STEP_IN=0: r6.
// Kees 2026-12-15/16 ("it shouldn't take more than half a second to pick up a piece ... the animation of picking up and
// placing it in front should be almost instant, the hands resolve in between"; OK'd on his card 16 Dec 00:23): the whole
// pick-up within about 0.45 s: a step in of at most quickApproach s, bend, turn and rise on short clocks, up on the
// clock (no waiting for the palms; they settle while it is carried). KHY_OPTION_QUICK_PICK=0: the pick-up before
// (up to 2.5 s walk-to + 0.45 bend + 0.3 turn + 0.5 rise + 0.8 palm wait).
// Kees 16 Dec 00:22: "carrying with two hands the arms don't swing at all, walking or running; they stay locked to the
// piece": a piece in both hands turns with the body at once and sits on the chest's place each frame (no easing after
// it), so the arms, on its faces, keep still against the chest. One hand keeps the walk's own swing.
// KHY_OPTION_CARRY_LOCK=0: eased onto its place (holdStiff) and swung round at turnRate (before).
// KHY_OPTION_THROW_PASS=0: a thrown piece bumps its thrower again as soon as it leaves the hands (before).
bool throwPassOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_OPTION_THROW_PASS");
        return !(v && v[0] == '0');
    }();
    return on;
}
bool carryLock() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_OPTION_CARRY_LOCK");
        return !(v && v[0] == '0');
    }();
    return on;
}
bool quickPick() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_OPTION_QUICK_PICK");
        return !(v && v[0] == '0');
    }();
    return on;
}
bool stepInOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_CARRY_STEP_IN");
        return !(v && v[0] == '0');
    }();
    return on;
}
// G240 r8 (BUILD a8252948f: 300 lines of fingers 10-36 mm in the plank at the pick-up, r6 + r7 in): the plank stood on
// its 0.4 m edge. The hands' slots were chosen on it as it stood ("flat and wide: from under"), so under its bottom edge in
// the ground: the palms stopped 15-65 cm short ("up anyway") and the plank then turned flat through the fingers. Now
// (1) the slots are chosen on the piece turned as it will be held and ride it as it lies (PlayerBody::carryHoldTurn), and
// (2) of the two ways round its length to lie flat, it turns the one that brings the face the palms go under toward the
// player first (a person tips a standing plank toward them onto their palms): pickFaceWeigh per radian of extra turn.
// KHY_CARRY_PICK_FACE=0: r7.
bool pickFaceOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_CARRY_PICK_FACE");
        return !(v && v[0] == '0');
    }();
    return on;
}
// The shortest turn taking unit vector a onto unit vector b.
glm::quat turnBetween(const glm::vec3& a, const glm::vec3& b) {
    const float d = glm::dot(a, b);
    if (d < -0.9999f) { // opposite: half a turn about any axis across a
        glm::vec3 axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), a);
        if (glm::dot(axis, axis) < 1e-6f) axis = glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), a);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    }
    const glm::vec3 c = glm::cross(a, b);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}
// The nearest point of triangle abc to p (Ericson, Real-Time Collision Detection, 5.1.5).
glm::vec3 nearestOnTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return a + ab * (d1 / (d1 - d3));
    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float den = 1.0f / (va + vb + vc);
    return a + ab * (vb * den) + ac * (vc * den);
}
} // namespace

// G163: the piece's drawn faces (its pieces' outside and broken faces, world): what a palm must touch. The physics keeps
// its hulls; the hands measure against what is drawn.
void CarryModule::pieceFaces(BodyId body, std::vector<glm::vec3>& tris) {
    tris.clear();
    m_chunkStart.clear();
    khy::RigidBreakables* rb = breakables();
    if (!rb) return;
    const uint32_t object = rb->ownerOf(body);
    const khy::RigidFracture* f = object ? rb->fracture(object) : nullptr;
    if (!f) return;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (rb->bodyOf(object, c) != body) continue;
        const glm::mat4 m = rb->chunkTransform(object, c);
        m_chunkStart.push_back(tris.size());
        for (const auto* list : { &f->chunks[c].outerFaces, &f->chunks[c].crackFaces })
            for (const glm::vec3& v : *list) tris.push_back(glm::vec3(m * glm::vec4(v, 1.0f)));
    }
}

std::vector<khy::ModuleDependency> CarryModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the pieces are physics bodies" },
             { std::type_index(typeid(khy::ScriptModule)), true, "the carry.* Lua table and the breakables" },
             { std::type_index(typeid(PlayerModule)), true, "where the chest is" } };
}

void CarryModule::init(khy::Application& app) {
    m_app = &app;
    m_world = &app.getModule<khy::RigidBodyModule>()->world();
    m_scripts = app.getModule<khy::ScriptModule>();
    registerLua();
}

void CarryModule::releaseForReload() {
    if (!m_app || !m_world) return;
    m_held = RigidWorld::kNoBody;
    update(khy::UpdateContext{ 0.0f, 0.0f }); // the let-go path: debris flag, guards, arms, crouch and the capsule's ignore back
    if (m_scripts && m_scripts->hasVm()) m_scripts->vm().releaseFunctions("carry");
}

void CarryModule::detachForReload() {
    if (m_scripts && m_scripts->hasVm()) m_scripts->vm().releaseFunctions("carry");
}

// G898: every field that says what the hands hold and how (not this frame's scratch: the drawn faces, the log clock).
#define KD_CARRY_HELD(F)                                                                                               \
    F(m_held) F(m_guarded) F(m_heldObject) F(m_heldChunks) F(m_dir) F(m_dirSet) F(m_lastMidAt) F(m_lastMidSet)         \
    F(m_carrierAt) F(m_carrierSet) F(m_hands) F(m_chestSet) F(m_chestMean) F(m_autoGrip) F(m_gripChosen)               \
    F(m_chestStand) F(m_chestStandSet) F(m_along) F(m_grip) F(m_side) F(m_armsOn) F(m_pin) F(m_thrown) F(m_thrownFor) \
    F(m_pickT) F(m_pickFrom) F(m_pickRot) F(m_pickTurn) F(m_pickUp) F(m_pickHeld) F(m_pickWaitLogged) F(m_pickFlip)   \
    F(m_pickApproach) F(m_pickLow) F(m_pickSpot) F(m_pickFace) F(m_pickBend) F(m_pickBent) F(m_placedSet)            \
    F(m_placedMid) F(m_placedVel) F(m_ghost) F(m_ghostWas) F(m_worstGap) F(m_lastGap) F(m_gapFrames) F(m_gapOver)     \
    F(m_lastDrawnGap) F(m_worstDrawnGap)
// The tunables carry.tune and carry.lift set (the public fields).
#define KD_CARRY_TUNED(F)                                                                                              \
    F(ahead) F(chestUp) F(oneSide) F(oneHandY) F(oneAhead) F(guard) F(underUp) F(gripTopY) F(gripTopAhead) F(gripBackY) \
    F(gripBackBehind) F(gripArmY) F(gripArmOut) F(gripArmAhead) F(gripSide) F(chestFollow) F(maxSpeed) F(followMax)    \
    F(teleportJump) F(letGoAt) F(pinIn) F(caughtAt) F(maxTilt) F(turnRate) F(turnTime) F(holdStiff) F(pickLow)         \
    F(pickBend) F(pickRise) F(lift)

nlohmann::json CarryModule::saveState() const {
    nlohmann::json s = nlohmann::json::object();
    CarryModule fresh; // this build's defaults: a tunable equal to its default is left for the next build's own
#define KD_PUT_HELD(f) kdhot::put(s, #f, f);
#define KD_PUT_TUNED(f) kdhot::putTuned(s, #f, f, fresh.f);
    KD_CARRY_HELD(KD_PUT_HELD)
    KD_CARRY_TUNED(KD_PUT_TUNED)
#undef KD_PUT_HELD
#undef KD_PUT_TUNED
    return s;
}

void CarryModule::loadState(const nlohmann::json& s) {
    if (!s.is_object()) return;
#define KD_TAKE(f) kdhot::take(s, #f, f);
    KD_CARRY_HELD(KD_TAKE)
    KD_CARRY_TUNED(KD_TAKE)
#undef KD_TAKE
    // A piece that went from the world in between is let go at the first update, as one taken by a script is.
    if (m_held != RigidWorld::kNoBody)
        khy::log::get("Carry")->info("carry: the new build has the held piece {} in the hands (hot reload)", m_held);
}
#undef KD_CARRY_HELD
#undef KD_CARRY_TUNED

khy::RigidBreakables* CarryModule::breakables() {
    khy::ScriptBreakables* sb = m_scripts ? m_scripts->rigidBreakables() : nullptr;
    return sb ? &sb->rigid() : nullptr;
}

// A loose piece: a moving (or lying still) body of a breakable, none of it held by the world.
bool CarryModule::describe(BodyId body, Piece& out) {
    khy::RigidBreakables* rb = breakables();
    if (!rb || body == RigidWorld::kNoBody) return false;
    const uint32_t object = rb->ownerOf(body);
    if (!object) return false;
    const khy::RigidFracture* f = rb->fracture(object);
    if (!f) return false;
    float mass = 0.0f, volume = 0.0f;
    std::map<uint8_t, float> byMaterial; // volume per material
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    glm::vec3 llo = lo, lhi = hi; // in the body's own frame
    const glm::mat4 toBody = glm::inverse(m_world->transform(body));
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (rb->bodyOf(object, c) != body) continue;
        if (rb->chunkHeld(object, c) || rb->anchored(object, c)) return false; // still part of the building
        const khy::RigidFracture::Chunk& ch = f->chunks[c];
        const float density = ch.material < f->materials.size() ? f->materials[ch.material].density : 1000.0f;
        mass += ch.volume * density;
        volume += ch.volume;
        byMaterial[ch.material] += ch.volume;
        const glm::mat4 m = rb->chunkTransform(object, c);
        for (const glm::vec3& p : ch.hull) {
            const glm::vec3 w = glm::vec3(m * glm::vec4(p, 1.0f));
            lo = glm::min(lo, w);
            hi = glm::max(hi, w);
            const glm::vec3 l = glm::vec3(toBody * glm::vec4(w, 1.0f));
            llo = glm::min(llo, l);
            lhi = glm::max(lhi, l);
        }
    }
    if (mass <= 0.0f) return false;
    uint8_t most = 0;
    float best = -1.0f;
    for (const auto& [mat, vol] : byMaterial)
        if (vol > best) { best = vol; most = mat; }
    out.body = body;
    out.object = object;
    // What it weighs is what the physics gives it: no loose piece is lighter than RigidBreakables' minPieceMass (0.1 kg,
    // Kees 2026-12-03), so a crumb reads 0.10 kg, not the 0.07 kg its wood would weigh (BUILD n76 5 Dec: no test showed
    // the masses). `solid` keeps that: what its stuff weighs, for the hands' minimum (carry.lua, K7).
    out.solid = mass;
    const float weighs = m_world->mass(body);
    out.mass = weighs > 0.0f ? weighs : mass;
    out.volume = volume;
    out.material = most < f->materials.size() ? f->materials[most].name : std::string("stone");
    out.size = hi - lo;
    out.pos = m_world->centerOfMass(body);
    out.mid = 0.5f * (lo + hi);
    out.localMid = 0.5f * (llo + lhi);
    out.localHalf = 0.5f * (lhi - llo);
    return true;
}

void CarryModule::push(lua_State* L, const Piece& p) {
    lua_createtable(L, 0, 9);
    lua_pushinteger(L, static_cast<lua_Integer>(p.body));
    lua_setfield(L, -2, "body");
    lua_pushinteger(L, static_cast<lua_Integer>(p.object));
    lua_setfield(L, -2, "object");
    lua_pushnumber(L, double(p.mass));
    lua_setfield(L, -2, "mass");
    lua_pushnumber(L, double(p.solid));
    lua_setfield(L, -2, "solid");
    lua_pushnumber(L, double(p.volume));
    lua_setfield(L, -2, "volume");
    lua_pushstring(L, p.material.c_str());
    lua_setfield(L, -2, "material");
    khy::ScriptVM::pushVec3(L, p.size);
    lua_setfield(L, -2, "size");
    khy::ScriptVM::pushVec3(L, p.localHalf * 2.0f); // its own sides, however it lies (size is the world box round it)
    lua_setfield(L, -2, "sides");
    khy::ScriptVM::pushVec3(L, p.pos);
    lua_setfield(L, -2, "pos");
}


// Split by a hard hit (or a script): the hands keep the heaviest part that is still a loose piece. Run each frame and
// by carry.held, so Lua never sees the hands empty for the frame of the split.
void CarryModule::keepBiggestPart() {
    PlayerModule* player = m_app->getModule<PlayerModule>();
    if (m_held != RigidWorld::kNoBody && player && !m_world->exists(m_held) && m_heldObject) {
        khy::RigidBreakables* rb = breakables();
        const khy::RigidFracture* f = rb ? rb->fracture(m_heldObject) : nullptr;
        BodyId best = RigidWorld::kNoBody;
        float bestMass = 0.0f;
        for (uint32_t c : m_heldChunks) {
            if (!f || c >= f->chunks.size()) continue;
            const BodyId b = rb->bodyOf(m_heldObject, c);
            Piece part;
            if (b != RigidWorld::kNoBody && b != best && describe(b, part) && part.mass > bestMass) {
                best = b;
                bestMass = part.mass;
            }
        }
        if (best != RigidWorld::kNoBody) {
            khy::log::get("Carry")->info("carry: the held piece {} split; the hands keep its biggest part {} ({:.1f} kg)", m_held, best,
                                         bestMass);
            m_held = best;
            m_world->setMotion(best, RigidWorld::Motion::Dynamic);
            player->carryRegrip();
        }
    }
}

void CarryModule::update(const khy::UpdateContext& ctx) {
    PlayerModule* player = m_app->getModule<PlayerModule>();
    Piece p;
    keepBiggestPart();
    if (m_held != RigidWorld::kNoBody && (!describe(m_held, p) || !player)) { // split by a hit, or taken
        // Say why (BUILD 2026-11-30: a plank vanished from the hands 29 frames after the pick-up when another script
        // removed its body): gone from the world, or still there but no longer a loose piece.
        khy::log::get("Carry")->info("carry: the held piece {} is gone from the hands: {}", m_held,
                                     !m_world->exists(m_held) ? "its body was removed from the world (by a script or a break)"
                                                              : "it is no longer a loose piece (fixed, welded or taken)");
        m_held = RigidWorld::kNoBody;
    }
    // G163: the piece on the hands is falling rubble to the carrier (characters pass through it): pinned to the palms it
    // sat under the body and lifted the carrier up with it (the walk test: 23 m up). As it was when let go.
    if (m_ghost != m_held) {
        if (m_ghost != RigidWorld::kNoBody && m_world->exists(m_ghost)) m_world->setDebris(m_ghost, m_ghostWas);
        m_ghost = m_held;
        if (m_held != RigidWorld::kNoBody) {
            m_ghostWas = m_world->isDebris(m_held);
            m_world->setDebris(m_held, true);
        }
    }
    if (m_guarded != m_held) {
        if (khy::RigidBreakables* rb = breakables()) {
            // Kees 2026-12-03 (K3): a held piece is unbreakable (switching grips fast broke one) and breakable again
            // the moment it leaves the hands (let go, placed, thrown); what it bumps keeps the light-bump guard.
            if (m_guarded != RigidWorld::kNoBody) {
                rb->guardBody(m_guarded, 0.0f);
                rb->protectBody(m_guarded, false);
            }
            if (m_held != RigidWorld::kNoBody) {
                rb->guardBody(m_held, guard);
                rb->protectBody(m_held, true);
            }
        }
        m_guarded = m_held;
    }
    m_heldChunks.clear();
    m_heldObject = 0;
    if (m_held != RigidWorld::kNoBody)
        if (khy::RigidBreakables* rb = breakables()) {
            m_heldObject = rb->ownerOf(m_held);
            const khy::RigidFracture* f = m_heldObject ? rb->fracture(m_heldObject) : nullptr;
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (rb->bodyOf(m_heldObject, c) == m_held) m_heldChunks.push_back(c);
        }
    if (m_held == RigidWorld::kNoBody) {
        if (player && m_armsOn) player->carryBox(std::nullopt);
        if (player && m_pickBent) player->setCrouch(false); // let go while still bent down
        m_pickBent = false;
        m_pickT = -1.0f;
        m_pickApproach = -1.0f; // G240 r7: let go while still walking to it
        m_armsOn = false;
        m_dirSet = false;
        m_lastMidSet = false;
        m_carrierSet = false;
        m_along = false;
        m_hands = 2;
        m_grip = 0;
        m_side = 0;
        m_autoGrip = 0;
        m_gripChosen = false;
        if (player) player->crouchKeyBlocked(false);
        m_chestStandSet = false;
        // dropped: it bumps the capsule again (a barrow being pushed keeps the ignore: CartModule)
        if (player && player->character() != 0) {
            const CartModule* carts = (m_cartsGiven ? m_cartsGiven : m_app->getModule<CartModule>());
            RigidWorld::BodyId ignore = carts ? carts->pushedBody() : RigidWorld::kNoBody;
            // Kees 16 Dec 00:22: the piece just thrown flies through its thrower (it started inside his capsule's reach and
            // bumped him or stopped on him); a pushed barrow keeps the ignore first
            m_thrownFor = std::max(0.0f, m_thrownFor - ctx.dt);
            if (ignore == RigidWorld::kNoBody && m_thrownFor > 0.0f && m_world->exists(m_thrown)) ignore = m_thrown;
            m_world->setCharacterIgnore(player->character(), ignore);
        }
        m_chestSet = false;
        m_pin = 0.0f;
        m_placedSet = false;
        return;
    }
    // The breakables lay a slow piece to rest (kinematic, asleep): a piece held still in the arms would freeze
    // in the air and stop following (the build check: hands 17-28 cm off, a plank that would not come along).
    if (!m_world->isActive(m_held)) m_world->setMotion(m_held, RigidWorld::Motion::Dynamic);
    // Teleported (player.teleport: a cutscene, a respawn, a test): the piece goes with him, not left behind and dropped.
    {
        const glm::vec3 me = player->position();
        if (m_carrierSet && glm::length(me - m_carrierAt) > teleportJump) {
            const glm::vec3 jump = me - m_carrierAt;
            m_world->setTransform(m_held, m_world->position(m_held) + jump, m_world->rotation(m_held));
            m_lastMidAt += jump; // the follow and the "pushed off the hands" check measure from the moved place
            m_placedMid += jump;
        }
        m_carrierAt = me;
        m_carrierSet = true;
    }
    // G155: carried in the arms, the way a person carries a board or a box: its longest side across the
    // body, its thinnest up and down, its near side `ahead` in front of the body and its middle at chestUp.
    // The hands go on its own box (PlayerBody::poseCarry), so it is turned square to them first.
    // The way it is carried turns with the body round the body, at most turnRate: turning on the spot, it
    // swings round in front of the chest, never through it (straight to the new front it went through
    // the capsule and over the head, the frames of a turn round).
    glm::vec3 facing = player->facing();
    facing.y = 0.0f;
    facing = glm::length(facing) > 1e-4f ? glm::normalize(facing) : glm::vec3(0.0f, 0.0f, -1.0f);
    if (!m_dirSet) {
        // Picked up: straight ahead. After that it swings round with the body at turnRate, on the hands too: snapped to
        // the new facing, a turn round put the box 180 degrees off the palms in one frame and the hands lagged off it.
        m_dir = facing;
        m_dirSet = true;
    }
    {
        const float now = std::atan2(m_dir.x, m_dir.z), want = std::atan2(facing.x, facing.z);
        float d = want - now;
        while (d > glm::pi<float>()) d -= glm::two_pi<float>();
        while (d < -glm::pi<float>()) d += glm::two_pi<float>();
        const float step = std::clamp(d, -turnRate * ctx.dt, turnRate * ctx.dt);
        m_dir = carryLock() && m_hands == 2 && m_pickT < 0.0f ? facing : glm::vec3(std::sin(now + step), 0.0f, std::cos(now + step));
    }
    const glm::vec3 f = m_dir;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(f, up);
    const glm::mat4 bodyNow = m_world->transform(m_held);
    // The nearer way round to the carry is taken from as it lay while it is picked up (G240 r8: the way chosen at the
    // start, below, stays the same as it turns); after that from as it is.
    const bool pickFace = m_pickT >= 0.0f && pickFaceOn() && pickTurnOn() && turnFirstOn();
    const glm::mat4 wayFrom = pickFace ? glm::mat4(glm::mat3_cast(m_pickRot)) : bodyNow;
    const glm::vec3& h = p.localHalf;
    int longest = 0, thinnest = 0;
    for (int k = 1; k < 3; ++k) {
        if (h[k] > h[longest]) longest = k;
        if (h[k] < h[thinnest]) thinnest = k;
    }
    if (longest == thinnest) thinnest = (longest + 1) % 3; // a cube: any two
    const int middle = 3 - longest - thinnest;
    glm::mat3 want(1.0f);
    const glm::vec3 nowLong = glm::vec3(wayFrom[longest]), nowThin = glm::vec3(wayFrom[thinnest]);
    // Across the body, or end first along the facing (carry.turn: Kees 2026-11-30, "big planks should be thrown in a
    // specific way, a little puzzling and skill to get as much in as possible").
    const bool underArm = m_hands == 2 && m_grip == 3 && m_side != 0; // under the arm: along the body, on edge
    const glm::vec3 longWay = m_along || m_hands == 1 || underArm ? f : right;
    want[longest] = glm::dot(nowLong, longWay) >= 0.0f ? longWay : -longWay; // the nearer way round: no half turn
    // In one hand at the side it stands on edge, its thin side across (the hand on its top edge, Kees 2026-11-30: "one
    // slot if hand-sized, or long but light"); in both arms it lies flat.
    const glm::vec3 thinWay = m_hands == 1 || underArm ? right : up;
    want[thinnest] = glm::dot(nowThin, thinWay) >= 0.0f ? thinWay : -thinWay;
    want[middle] = glm::cross(want[(middle + 1) % 3], want[(middle + 2) % 3]);
    // Where its middle goes: its reach along the facing is its middle side's half once turned.
    // Held from under (the rule PlayerBody::poseCarry uses: two hands, across it wider than 0.60 m, or flat and wider
    // than 0.28 m): higher, so the forearms come up to the palms from below it.
    const float hAcross = m_along ? h[middle] : h[longest], hUp = h[thinnest];
    const bool autoUnder = hAcross > 0.30f || (hAcross > 0.14f && hUp < 0.6f * hAcross);
    const bool fromUnder = m_hands == 2 && (m_grip == 3 || (m_grip == 0 && autoUnder));
    glm::vec3 midAt = player->position() + glm::vec3(0.0f, chestUp + (fromUnder ? underUp : 0.0f) + lift, 0.0f) +
                      f * (ahead + (m_along ? h[longest] : h[middle]));
    // The other grips (carry.grip). gripSide: m out to the side for LB / RB; the heights are from the feet of a 1.8 m body.
    const float side = static_cast<float>(m_side);
    if (m_hands == 2) {
        if (m_grip == 2) // over the head: its underside a hand over the crown
            midAt = player->position() + glm::vec3(0.0f, gripTopY + hUp + lift, 0.0f) + f * gripTopAhead + right * (side * gripSide);
        else if (m_grip == 4) // across the shoulders behind the head
            midAt = player->position() + glm::vec3(0.0f, gripBackY + hUp + lift, 0.0f) - f * (gripBackBehind + h[middle] * (m_along ? 0.0f : 1.0f)) +
                    right * (side * gripSide);
        else if (underArm) // its top edge under the armpit, along the body, its middle a little ahead
            midAt = player->position() + right * (side * (gripArmOut + h[thinnest])) + glm::vec3(0.0f, gripArmY - h[middle] + lift, 0.0f) +
                    f * gripArmAhead;
        else if (m_side != 0)
            midAt += right * (side * gripSide);
    }
    if (m_hands == 1) // hanging from the right hand on its top edge, beside the right leg
        midAt = player->position() + right * (oneSide + h[thinnest]) + glm::vec3(0.0f, oneHandY - h[middle] + lift, 0.0f) + f * oneAhead;
    // The body's own places for the grips (ENGINE's PlayerBody, Kees 2026-12-01): on auto the body tries each grip as it
    // stands and keeps the one that clips least (chooseCarryGrip, once a pick-up); then Top, Under (right arm) and Back,
    // and Front for a flat piece too wide for its sides (cradled on level forearms), come from carryPlace: the piece's
    // middle and the ways its longest, middle and thinnest sides lie. LB / RB move a Top or Back piece along its length;
    // under the left arm stays this module's own place until the body has a left Under. CarryGrip = m_grip - 1.
    if (PlayerBody* body = player->body(); body && m_hands == 2) {
        const glm::vec3 sorted(h[longest], h[middle], h[thinnest]);
        if (m_grip == 0 && !m_gripChosen) {
            glm::mat4 frontBox(want);
            frontBox[3] = glm::vec4(midAt, 1.0f);
            float scores[PlayerBody::kCarryGrips] = {};
            const PlayerBody::CarryGrip g = body->chooseCarryGrip(sorted, frontBox, h, player->position(), f, scores);
            m_autoGrip = static_cast<int>(g) + 1;
            m_gripChosen = true;
            khy::log::get("Carry")->info("carry grip: front {:.0f} mm, top {:.0f} mm, under {:.0f} mm, back {:.0f} mm in the body or past reach: {}",
                                         scores[0], scores[1], scores[2], scores[3], PlayerBody::carryGripName(g));
        }
        const int eg = m_grip != 0 ? m_grip : m_autoGrip;
        const bool leftUnder = eg == 3 && m_side < 0;
        if (eg >= 1 && eg <= 4 && !leftUnder) {
            const auto grip = static_cast<PlayerBody::CarryGrip>(eg - 1);
            body->carryGrip(grip);
            if (const PlayerBody::CarryPlace place = body->carryPlace(grip, sorted, player->position(), f); place.set) {
                const int which[3] = { longest, middle, thinnest };
                for (int n = 0; n < 3; ++n) {
                    const glm::vec3 way = place.way[n];
                    want[which[n]] = glm::dot(glm::vec3(wayFrom[which[n]]), way) >= 0.0f ? way : -way; // the nearer way round
                }
                if (glm::dot(glm::cross(want[0], want[1]), want[2]) < 0.0f) want[thinnest] = -want[thinnest]; // not a mirror
                midAt = place.middle + glm::vec3(0.0f, lift, 0.0f);
                if (m_side != 0 && (eg == 2 || eg == 4)) midAt += place.way[0] * (side * gripSide);
            }
        }
    }
    if (pickFace) {
        // G240 r8: which way round its length it turns, chosen once: the face that goes down (the palms under it) toward
        // the player as it lies, against the extra turn.
        if (m_pickFlip < 0) {
            glm::vec3 toward = (m_pickApproach >= 0.0f ? m_pickSpot : player->position()) - m_pickFrom;
            toward.y = 0.0f;
            toward = glm::length(toward) > 1e-3f ? glm::normalize(toward) : -f;
            const glm::mat3 lay = glm::mat3_cast(m_pickRot);
            const auto score = [&](const glm::mat3& w) {
                int down = 0; // the local axis that goes most up or down
                for (int k = 1; k < 3; ++k)
                    if (std::abs(w[k].y) > std::abs(w[down].y)) down = k;
                const glm::vec3 bottomNow = lay[down] * (w[down].y > 0.0f ? -1.0f : 1.0f); // that face as it lies, outward
                glm::quat q = glm::quat_cast(w) * glm::inverse(m_pickRot);
                if (q.w < 0.0f) q = -q;
                const float turnAng = 2.0f * std::acos(std::clamp(q.w, -1.0f, 1.0f));
                return glm::dot(bottomNow, toward) * pickFaceWeigh - turnAng;
            };
            glm::mat3 other = want;
            other[middle] = -other[middle];
            other[thinnest] = -other[thinnest];
            const float keep = score(want), flip = score(other);
            m_pickFlip = flip > keep + 0.1f ? 1 : 0;
            khy::log::get("Carry")->info("carry pick-up: turns {} way round its length (face under it toward you {:.2f} vs {:.2f})",
                                         m_pickFlip ? "the other" : "the nearer", double(flip), double(keep));
        }
        if (m_pickFlip == 1) {
            want[middle] = -want[middle];
            want[thinnest] = -want[thinnest];
        }
    }
    player->carryHoldTurn(pickFace ? std::optional<glm::quat>(glm::normalize(glm::quat_cast(want))) : std::nullopt);
    glm::quat err = glm::quat_cast(want) * glm::inverse(m_world->rotation(m_held));
    if (err.w < 0.0f) err = -err;
    const float angle = 2.0f * std::acos(std::clamp(err.w, -1.0f, 1.0f));
    const glm::vec3 axis(err.x, err.y, err.z);
    glm::vec3 spin(0.0f);
    if (glm::length(axis) > 1e-5f) spin = glm::normalize(axis) * std::min(angle / std::max(turnTime, ctx.dt), 12.0f);
    // The piece goes up and down and to and fro with the chest (Kees 2026-11-30 11:47, "the arms are still flailing"):
    // held still against the feet, the run's 18 cm bob of the shoulders folded and straightened the arms every step.
    // The chest's way off its own mean (eased over chestMeanTime) moves the piece with it.
    player->crouchKeyBlocked(true); // pad B is a grip while anything is carried (PlayerModule; the keyboard C still crouches)
    if (const std::optional<glm::vec3> chest = player->bonePosition("spine_03")) {
        const glm::vec3 rel = *chest - player->position();
        // Crouched (under something low), the piece comes down with the chest by as much as it dropped since standing: the
        // places above are for a standing body (BUILD 2026-12-01: crouched, a board overhead floated at standing height).
        if (player->posture() == 0) {
            m_chestStand = m_chestStandSet ? m_chestStand + (rel.y - m_chestStand) * std::min(1.0f, ctx.dt / 0.3f) : rel.y;
            m_chestStandSet = true;
        } else if (m_chestStandSet) {
            midAt.y -= std::max(0.0f, m_chestStand - rel.y);
            // In one hand at the side it stays off the ground: the hand lifts it (BUILD 2026-12-01 Round 6c: crouched, a
            // board in one hand hung down to the ground)
            if (m_hands == 1) midAt.y = std::max(midAt.y, player->position().y + h[middle] + oneHandClear);
        }
        const glm::vec3 inBody(glm::dot(rel, right), rel.y, glm::dot(rel, f));
        if (!m_chestSet) m_chestMean = inBody;
        m_chestSet = true;
        m_chestMean += (inBody - m_chestMean) * std::min(1.0f, ctx.dt / 0.6f);
        const glm::vec3 d = inBody - m_chestMean;
        midAt += (right * d.x + glm::vec3(0.0f, d.y, 0.0f) + f * d.z) * chestFollow;
    }
    const glm::vec3 midNow = glm::vec3(bodyNow * glm::vec4(p.localMid, 1.0f));
    // G240 r3: the piece's box where it is drawn (its middle, its turn), for the hands' surface (PlayerBody::carryDrawnBox)
    glm::mat4 drawnBox = glm::translate(glm::mat4(1.0f), midNow) * glm::mat4_cast(m_world->rotation(m_held));
    // The pick-up: the hands to where it lies first, then up with it (no flying up into the arms).
    bool bending = false;
    // While it is picked up: its turn on the way from as it lay to square to the body (G240 r4), the hands' box and the
    // piece both (set: picking with the switch on).
    bool picking = false;
    glm::quat pickRot(1.0f, 0.0f, 0.0f, 0.0f);
    // G240 r7: walked to first (the pick clock waits).
    if (m_pickApproach >= 0.0f) {
        glm::vec3 d = m_pickSpot - player->position();
        d.y = 0.0f;
        const float dist = glm::length(d);
        if (dist > pickSpotNear && m_pickApproach < (quickPick() ? quickApproach : pickApproachFor)) {
            m_pickApproach += ctx.dt;
            player->autoWalk(d / dist * std::clamp(dist / 0.4f + 0.25f, 0.25f, 0.6f), m_pickFace);
        } else {
            glm::vec3 m = m_pickFrom - player->position();
            m.y = 0.0f;
            khy::log::get("Carry")->info("carry pick-up: walked {:.2f} s to it, {:.2f} m off its middle", double(m_pickApproach), double(glm::length(m)));
            m_pickApproach = -1.0f;
            if (pickFaceOn()) player->carryRegrip(); // the hands' places chosen again where he now stands (G240 r8)
            if (m_pickLow) {
                player->setCrouch(true);
                m_pickBent = true;
                m_pickBend = std::max(0.05f, pickBend);
            }
        }
    }
    if (m_pickT >= 0.0f && m_pickApproach >= 0.0f) { // walking to it: it lies where it is, the hands reach for it as it lies
        midAt = m_pickFrom;
        bending = true;
        pickRot = m_pickRot;
        picking = pickTurnOn();
    } else if (m_pickT >= 0.0f) {
        m_pickT += ctx.dt;
        const float bend = quickPick() ? std::min(m_pickBend, quickBend) : m_pickBend;
        const float rise = quickPick() ? quickRise : std::max(0.05f, pickRise);
        const glm::quat squareRot = glm::normalize(glm::quat_cast(want));
        const glm::quat lay = glm::dot(m_pickRot, squareRot) < 0.0f ? -m_pickRot : m_pickRot;
        if (m_pickT >= bend && m_pickTurn < 0.0f) { // how long it turns before it comes up: set once, as the bend ends
            const float ang = 2.0f * std::acos(std::clamp(std::abs(glm::dot(lay, squareRot)), 0.0f, 1.0f));
            m_pickTurn = turnFirstOn() && pickTurnOn() ? (quickPick() ? quickTurn : pickTurnFor) * std::min(1.0f, ang / glm::half_pi<float>()) : 0.0f;
        }
        const float turn = std::max(0.0f, m_pickTurn);
        if (m_pickT < bend) {
            midAt = m_pickFrom;
            bending = true;
            pickRot = lay;
            picking = pickTurnOn();
        } else if (m_pickT < bend + turn) { // G240 r5: turned square where it lies, first
            const float t = (m_pickT - bend) / turn, s = t * t * (3.0f - 2.0f * t);
            midAt = m_pickFrom;
            pickRot = glm::normalize(glm::slerp(lay, squareRot, s));
            picking = true;
        } else if (m_pickT < bend + turn + rise || (handsFirstOn() && m_pickUp < 1.0f)) {
            const float t = std::min(1.0f, (m_pickT - bend - turn) / rise), s = t * t * (3.0f - 2.0f * t);
            if (handsFirstOn()) {
                // G240 r6: up only with the palms on their slots (or after pickHandsWait s held low).
                glm::mat4 posedNow;
                glm::vec3 slotNow[2], palmNow[2];
                float palmsOff = 1e9f;
                if (m_armsOn && player->carryContact(posedNow, slotNow, palmNow))
                    palmsOff = std::max(glm::length(glm::vec3(posedNow * glm::vec4(slotNow[0], 1.0f)) - palmNow[0]),
                                        glm::length(glm::vec3(posedNow * glm::vec4(slotNow[1], 1.0f)) - palmNow[1]));
                const bool on = palmsOff < pickHandsOn;
                if (!on && m_pickUp < 1.0f) m_pickHeld += ctx.dt;
                if (on || quickPick() || m_pickHeld > pickHandsWait) m_pickUp = std::min(1.0f, m_pickUp + ctx.dt / rise);
                if (m_pickHeld > pickHandsWait && !m_pickWaitLogged) {
                    m_pickWaitLogged = true;
                    khy::log::get("Carry")->info("carry pick-up: palms {:.0f} mm off their slots after {:.1f} s low: up anyway", palmsOff * 1000.0f, double(m_pickHeld));
                }
                const float u = m_pickUp * m_pickUp * (3.0f - 2.0f * m_pickUp);
                const glm::vec3 level = glm::mix(m_pickFrom, midAt, s);
                midAt = glm::vec3(level.x, m_pickFrom.y + (midAt.y - m_pickFrom.y) * u, level.z);
            } else {
                midAt = glm::mix(m_pickFrom, midAt, s);
            }
            pickRot = turn > 0.0f ? squareRot : glm::normalize(glm::slerp(lay, squareRot, s));
            picking = pickTurnOn();
        } else {
            m_pickT = -1.0f;
        }
        const bool upEnough = handsFirstOn() ? m_pickUp > 0.3f : m_pickT > bend + turn + rise * 0.3f;
        if (m_pickBent && m_pickT >= 0.0f && upEnough) {
            player->setCrouch(false);
            m_pickBent = false;
        }
    }
    const glm::vec3 to = midAt - midNow; // the body moves with its middle
    // A wall in the way: pushed off where it was put on the palms (and where it was going) further than caughtAt, or
    // still out of the arms further than letGoAt: dropped.
    const bool caught = m_placedSet && m_pin >= 1.0f && glm::length(midNow - (m_placedMid + m_placedVel * ctx.dt)) > caughtAt;
    if (!bending && (glm::length(to) > letGoAt || caught)) {
        if (caught) khy::log::get("Carry")->info("carry: the piece was pushed {:.2f} m off the hands: dropped", glm::length(midNow - m_placedMid));
        m_held = RigidWorld::kNoBody;
        player->carryBox(std::nullopt);
        m_armsOn = false;
        m_pin = 0.0f;
        m_placedSet = false;
        return;
    }
    // G163 (Kees 2026-11-28: "the hands should always touch the object", "slot it to the position you calculated"):
    // the piece is held like equipment: its grip slots (where poseCarry put the palms on it) go onto the palms where the
    // arms really got them this frame. The rigid move that takes the two slots onto the two palms: their middle onto the
    // palms' middle, the line between them turned onto the palms' line. Eased in over pinIn after the pick-up.
    glm::mat4 posed;
    glm::vec3 slot[2], palm[2];
    bool pinned = false;
    bool slides = false;
    glm::vec3 palmOut[2];
    if (!bending && m_armsOn && player->carryContact(posed, slot, palm, &slides, palmOut)) {
        const glm::vec3 a0(posed * glm::vec4(slot[0], 1.0f)), a1(posed * glm::vec4(slot[1], 1.0f));
        const glm::vec3 midA = 0.5f * (a0 + a1), midP = 0.5f * (palm[0] + palm[1]);
        glm::quat q(1.0f, 0.0f, 0.0f, 0.0f);
        const glm::vec3 va = a1 - a0, vp = palm[1] - palm[0];
        // Only turned about the up axis: the piece stays level as the body holds it (turned onto the palms' line it tipped
        // 30 degrees whenever one hand was lower: the close-ups); a lower hand is brought up onto its face instead.
        const glm::vec3 fa(va.x, 0.0f, va.z), fp(vp.x, 0.0f, vp.z);
        if (glm::length(fa) > 0.01f && glm::length(fp) > 0.01f) q = turnBetween(glm::normalize(fa), glm::normalize(fp));
        // A little tip is fine (a person's hands are never level): up to maxTilt degrees onto the palms' line.
        if (glm::length(fp) > 0.01f && glm::length(vp) > 0.01f) {
            const glm::vec3 along = glm::normalize(q * va);
            glm::quat tip = turnBetween(along, glm::normalize(vp));
            const float ang = 2.0f * std::acos(std::clamp(std::abs(tip.w), 0.0f, 1.0f));
            const float lim = glm::radians(maxTilt);
            if (ang > lim) tip = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), tip.w < 0.0f ? -tip : tip, lim / ang);
            q = glm::normalize(tip * q);
        }
        // Its own place in front of the body (square to it, at midAt), reached smoothly and carried along with the
        // body's move; the palms' places only measure how well the hands hold it (the gaps below).
        const glm::quat nowRot0 = m_world->rotation(m_held);
        const glm::quat wantRot = glm::normalize(glm::quat_cast(want));
        const float k = carryLock() && m_hands == 2 && m_pin >= 1.0f ? 1.0f : 1.0f - std::exp(-ctx.dt * holdStiff);
        glm::quat rot = glm::normalize(glm::slerp(glm::dot(nowRot0, wantRot) < 0.0f ? -nowRot0 : nowRot0, wantRot, k));
        // (the body's move this frame, no more than followMax: a grip change moves midAt a metre at once, and taken as a
        // move that set the piece going at 60 m/s, which threw it away when the hands let go: Kees 2026-12-06)
        glm::vec3 follow0 = m_lastMidSet && ctx.dt > 1e-4f ? (midAt - m_lastMidAt) : glm::vec3(0.0f);
        if (const float step = glm::length(follow0), most = followMax * ctx.dt; step > most) follow0 *= most / step;
        glm::vec3 mid = glm::mix(midNow + follow0, midAt, k);
        m_pin = std::min(1.0f, m_pin + ctx.dt / std::max(0.01f, pinIn));
        if (picking) { // G240 r4: on the way up it is exactly where the hands' box is (it starts where it lay)
            mid = midAt;
            rot = pickRot;
        } else if (m_pin < 1.0f) { // from where it is (flying up from the pick-up) onto the hands
            const glm::quat nowRot = m_world->rotation(m_held);
            mid = glm::mix(midNow, mid, m_pin);
            rot = glm::slerp(glm::dot(nowRot, rot) < 0.0f ? -nowRot : nowRot, rot, m_pin);
        }
        // the body's own origin from its middle
        const glm::vec3 origin = mid - rot * p.localMid;
        m_world->setTransform(m_held, origin, rot);
        drawnBox = glm::translate(glm::mat4(1.0f), mid) * glm::mat4_cast(rot);
        // The drawn faces against the palms: the nearest point of the piece's faces to each palm's skin. The piece is moved
        // by the two misses' common part (onto both palms), and each hand is told its own part (its next target moves
        // onto the face). What is left is the gap as drawn: Kees's rule, 1 cm at most.
        pieceFaces(m_held, m_tris);
        if (m_tris.size() >= 3) {
            glm::vec3 miss[2], faceOut[2];
            for (int i = 0; i < 2; ++i) {
                float best = 1e9f;
                miss[i] = glm::vec3(0.0f);
                faceOut[i] = palmOut[i];
                // Only the faces turned the way the hand holds (Kees: "fingertips flush to the surface"; the close-up
                // 2026-11-30: inside a 4 cm board the nearest face was the top for one hand and the bottom for the
                // other, so one palm lay on top and the other hung under it).
                glm::vec3 held = player->carryFace(i);
                const bool heldSet = glm::dot(held, held) > 1e-6f;
                if (heldSet) held = glm::normalize(held);
                for (size_t t = 0; t + 2 < m_tris.size(); t += 3) {
                    if (heldSet) {
                        const glm::vec3 fn = glm::cross(m_tris[t + 1] - m_tris[t], m_tris[t + 2] - m_tris[t]);
                        if (glm::dot(fn, fn) < 1e-12f || glm::dot(glm::normalize(fn), held) < heldFaceCos) continue;
                    }
                    const glm::vec3 n = nearestOnTriangle(palm[i], m_tris[t], m_tris[t + 1], m_tris[t + 2]);
                    const float d = glm::length(n - palm[i]);
                    if (d < best) {
                        best = d;
                        miss[i] = n - palm[i]; // palm -> face
                        const glm::vec3 fn = glm::cross(m_tris[t + 1] - m_tris[t], m_tris[t + 2] - m_tris[t]);
                        if (glm::dot(fn, fn) > 1e-12f) faceOut[i] = glm::normalize(fn);
                    }
                }
            }
            // The piece stays where it is held: each hand is told its whole miss (its next target moves onto the face).
            const glm::vec3 common(0.0f);
            float drawn = 0.0f;
            // The fingers' surface (Kees 2026-11-28: each finger bone bends until it lies on the surface): each chunk a
            // convex hull of its faces' planes, in the piece's box frame (the hands' next box is this box moved).
            const glm::mat4 boxNow = glm::translate(glm::mat4(1.0f), mid) * glm::mat4_cast(rot);
            const glm::mat4 toBox = glm::inverse(boxNow);
            std::vector<khy::GripSurface::Hull> hulls;
            for (size_t kHere = 0; kHere < m_chunkStart.size(); ++kHere) {
                const size_t from = m_chunkStart[kHere], toHere = kHere + 1 < m_chunkStart.size() ? m_chunkStart[kHere + 1] : m_tris.size();
                khy::GripSurface::Hull hull;
                for (size_t t = from; t + 2 < toHere + 0 && t + 2 < m_tris.size(); t += 3) {
                    glm::vec3 nrm = glm::cross(m_tris[t + 1] - m_tris[t], m_tris[t + 2] - m_tris[t]);
                    if (glm::dot(nrm, nrm) < 1e-12f) continue;
                    nrm = glm::normalize(glm::mat3(toBox) * nrm);
                    const glm::vec3 pt(toBox * glm::vec4(m_tris[t], 1.0f));
                    bool same = false; // a face is several triangles: one plane each
                    for (const auto& pl : hull.planes)
                        if (glm::dot(pl.normal, nrm) > 0.999f && std::abs(glm::dot(pt - pl.point, pl.normal)) < 1e-3f) same = true;
                    if (!same) hull.planes.push_back({ pt, nrm });
                }
                if (hull.planes.size() >= 4) hulls.push_back(std::move(hull));
            }
            player->carryHulls(std::move(hulls));
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 own = miss[i] - common;
                player->carrySurfaceMiss(i, own, glm::mat3(toBox) * faceOut[i]);
                drawn = std::max(drawn, glm::length(own));
            }
            m_lastDrawnGap = drawn * 1000.0f;
            if (m_pin >= 1.0f) {
                m_worstDrawnGap = std::max(m_worstDrawnGap, m_lastDrawnGap);
                ++m_gapFrames;
                if (m_lastDrawnGap > 10.0f) ++m_gapOver; // Kees's rule: 1 cm at most
            }
        }
        if (m_pin >= 1.0f) {
            float worst = 0.0f;
            const glm::vec3 line = glm::length(vp) > 0.01f ? glm::normalize(vp) : glm::vec3(0.0f);
            for (int i = 0; i < 2; ++i) {
                glm::vec3 d(q * (glm::vec3(posed * glm::vec4(slot[i], 1.0f)) - midA) + midP - palm[i]);
                if (slides) d -= line * glm::dot(d, line); // held from under: the slot slides along the piece to the palm
                worst = std::max(worst, glm::length(d));
            }
            m_worstGap = std::max(m_worstGap, worst * 1000.0f);
            m_lastGap = worst * 1000.0f;
        }
        m_placedMid = mid;
        pinned = true;
    }
    // What it carries passes through its capsule (under the arm or on the back it sits inside it; the capsule pushed it
    // off the hands as it went there), as engines let a held object pass through its holder (RigidWorld::setCharacterIgnore).
    if (player->character() != 0) m_world->setCharacterIgnore(player->character(), m_held);
    // Where the hands go next frame: the piece's box where it should be (square to the body, at midAt).
    glm::mat4 boxWant(picking ? glm::mat3_cast(pickRot) : want);
    boxWant[3] = glm::vec4(midAt, 1.0f);
    player->carryHands(m_hands);
    player->carryBox(boxWant, h, p.mass);
    player->carryDrawnBox(drawnBox);
    m_armsOn = true;
    if (const char* e = std::getenv("KHY_CARRY_LOG"); e && e[0] == '1') {
        m_logClock += ctx.dt;
        if (m_logClock >= 0.25f) {
            m_logClock = 0.0f;
            khy::log::get("Carry")->info("carry piece: mid ({:.2f}, {:.2f}, {:.2f}) wants ({:.2f}, {:.2f}, {:.2f}), turn left {:.0f} deg, long {} thin {}, half ({:.2f}, {:.2f}, {:.2f}), palm gap {:.1f} mm (worst {:.1f}), drawn faces gap {:.1f} mm (worst {:.1f}, over 1 cm {} of {} frames)",
                                         midNow.x, midNow.y, midNow.z, midAt.x, midAt.y, midAt.z, glm::degrees(angle), longest, thinnest, h.x, h.y, h.z,
                                         m_lastGap, m_worstGap, m_lastDrawnGap, m_worstDrawnGap, m_gapOver, m_gapFrames);
        }
    }
    // Move with where it should be (walking, turning: before, it fell 0.45 m behind into the body), and close
    // the gap in about a tenth of a second, no faster than maxSpeed.
    // How fast its place moves: the body walking and turning. A jump of the place (a grip change, the hands taking it
    // again) is not a speed to give the piece: capped at followMax, so a piece the hands let go then just falls.
    glm::vec3 follow = m_lastMidSet && ctx.dt > 1e-4f ? (midAt - m_lastMidAt) / ctx.dt : glm::vec3(0.0f);
    if (const float fs = glm::length(follow); fs > followMax) follow *= followMax / fs;
    m_lastMidAt = midAt;
    m_lastMidSet = true;
    glm::vec3 v = follow + to / std::max(0.1f, ctx.dt * 6.0f);
    const float speed = glm::length(v);
    if (speed > maxSpeed) v *= maxSpeed / speed;
    if (pinned) {
        // On the hands: it goes on with the body (what it hits is pushed), put back on the palms each frame.
        m_world->setVelocity(m_held, follow);
        m_world->setAngularVelocity(m_held, glm::vec3(0.0f));
        m_placedVel = follow;
        m_placedSet = true;
        return;
    }
    if (bending) { // it lies where it is until the hands are on it
        m_world->setVelocity(m_held, glm::vec3(0.0f));
        m_world->setAngularVelocity(m_held, glm::vec3(0.0f));
        return;
    }
    m_world->setVelocity(m_held, v);
    m_world->setAngularVelocity(m_held, spin);
}

void CarryModule::registerLua() {
    if (!m_scripts) return;
    khy::ScriptVM& vm = m_scripts->vm();
    // carry.aim(from, dir [, max = 3]) -> piece, hit point or nil: the loose piece the ray meets first, and where it met it
    vm.registerFunction("carry", "aim", [this](lua_State* L) {
        const glm::vec3 from = khy::ScriptVM::toVec3(L, 1);
        glm::vec3 dir = khy::ScriptVM::toVec3(L, 2, glm::vec3(0.0f, 0.0f, -1.0f));
        const float maxDist = static_cast<float>(luaL_optnumber(L, 3, 3.0));
        if (glm::length(dir) < 1e-6f) return 0;
        dir = glm::normalize(dir);
        const RigidWorld::RayHit hit = m_world->raycastWithDebris(from, dir, maxDist);
        Piece p;
        if (!hit.hit || hit.body == m_held || !describe(hit.body, p)) return 0;
        push(L, p);
        khy::ScriptVM::pushVec3(L, hit.point);
        return 2;
    });
    // carry.piece(body) -> piece or nil: what carry.aim gives for a loose piece you already know (a test, a script)
    vm.registerFunction("carry", "piece", [this](lua_State* L) {
        Piece p;
        if (!describe(static_cast<BodyId>(luaL_checkinteger(L, 1)), p)) return 0;
        push(L, p);
        return 1;
    });
    // carry.pickUp(body) -> true
    vm.registerFunction("carry", "pickUp", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        Piece p;
        const bool ok = describe(body, p);
        if (ok) {
            m_held = body;
            m_world->setMotion(body, RigidWorld::Motion::Dynamic); // a piece lying still (restAfter) moves again
            m_pickT = 0.0f;
            m_pickFrom = p.mid;
            m_pickRot = m_world->rotation(body);
            m_pickTurn = -1.0f;
            m_pickFlip = -1;
            m_pickUp = m_pickHeld = 0.0f;
            m_pickWaitLogged = false;
            m_pickBent = false;
            m_pickBend = 0.0f;
            m_pickApproach = -1.0f;
            m_pickLow = false;
            if (PlayerModule* player = m_app->getModule<PlayerModule>(); player && p.mid.y - player->position().y < pickLow) {
                glm::vec3 d = p.mid - player->position();
                d.y = 0.0f;
                // G240 r7: where to stand: pickStandOff beside its middle, across its long side on the player's side (a
                // long piece is taken at its middle, the hands either side of it); a short one, straight toward it.
                glm::vec3 away = glm::length(d) > 1e-3f ? -d / glm::length(d) : glm::vec3(0.0f, 0.0f, 1.0f);
                const glm::vec3 hl = p.localHalf;
                const int longAxis = hl.x >= hl.y && hl.x >= hl.z ? 0 : (hl.y >= hl.z ? 1 : 2);
                glm::vec3 lengthDir = glm::mat3_cast(m_pickRot)[longAxis];
                lengthDir.y = 0.0f;
                if (hl[longAxis] > 0.4f && glm::length(lengthDir) > 0.3f) {
                    lengthDir = glm::normalize(lengthDir);
                    glm::vec3 across(-lengthDir.z, 0.0f, lengthDir.x);
                    if (glm::dot(across, away) < 0.0f) across = -across;
                    away = across;
                }
                m_pickSpot = glm::vec3(p.mid.x, player->position().y, p.mid.z) + away * pickStandOff;
                m_pickFace = -away;
                glm::vec3 toSpot = m_pickSpot - player->position();
                toSpot.y = 0.0f;
                if (stepInOn() && glm::length(toSpot) > pickSpotNear && glm::length(d) > pickStandOff - 0.05f) {
                    m_pickApproach = 0.0f; // G240 r7: walked to first, then bent down to (update)
                    m_pickLow = true;
                } else {
                    player->setCrouch(true);
                    m_pickBent = true;
                    m_pickBend = std::max(0.05f, pickBend);
                }
            }
        }
        lua_pushboolean(L, ok);
        return 1;
    });
    vm.registerFunction("carry", "held", [this](lua_State* L) {
        keepBiggestPart();
        Piece p;
        if (m_held == RigidWorld::kNoBody || !describe(m_held, p)) return 0;
        push(L, p);
        return 1;
    });
    // carry.lift(m = 0): hold the piece this much higher than the chest (skip.lua: over the skip's rim).
    vm.registerFunction("carry", "lift", [this](lua_State* L) {
        lift = std::clamp(static_cast<float>(luaL_optnumber(L, 1, 0.0)), 0.0f, 1.0f);
        return 0;
    });
    // carry.tune{ahead, chestUp, chestFollow, guard, underUp, holdStiff, turnRate, caughtAt, followMax} -> the values now: how the piece is held in front of the
    // body, live from Lua (00_balance.lua B.carry; Kees 2026-11-30: "show me what parameter you change").
    vm.registerFunction("carry", "tune", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            auto rd = [L](const char* n, float& v, float lo, float hi) { v = std::clamp(khy::ScriptVM::fieldNumber(L, 1, n, v), lo, hi); };
            rd("ahead", ahead, 0.0f, 1.0f);
            rd("chestUp", chestUp, 0.3f, 1.8f);
            rd("chestFollow", chestFollow, 0.0f, 1.0f);
            rd("guard", guard, 0.0f, 1000.0f);
            rd("underUp", underUp, -0.3f, 0.5f);
            rd("gripTopY", gripTopY, 1.0f, 2.6f);
            rd("gripTopAhead", gripTopAhead, -0.5f, 0.5f);
            rd("gripBackY", gripBackY, 0.8f, 2.2f);
            rd("gripBackBehind", gripBackBehind, 0.0f, 0.6f);
            rd("gripArmY", gripArmY, 0.6f, 1.8f);
            rd("gripArmOut", gripArmOut, 0.05f, 0.6f);
            rd("gripArmAhead", gripArmAhead, -0.6f, 0.6f);
            rd("gripSide", gripSide, 0.0f, 0.6f);
            rd("oneSide", oneSide, 0.1f, 0.8f);
            rd("oneHandY", oneHandY, 0.3f, 1.6f);
            rd("oneAhead", oneAhead, -0.5f, 0.5f);
            rd("holdStiff", holdStiff, 1.0f, 100.0f);
            rd("turnRate", turnRate, 0.5f, 30.0f);
            rd("caughtAt", caughtAt, 0.05f, 2.0f);
            rd("followMax", followMax, 0.5f, 20.0f);
            // G876: the pick-up's clocks and reach (were constexpr here). KHY_OPTION_KD_CARRY_TUNE=off: as built (before).
            const char* fixed = std::getenv("KHY_OPTION_KD_CARRY_TUNE");
            if (!(fixed && std::string(fixed) == "off")) {
                rd("pickTurnFor", pickTurnFor, 0.0f, 3.0f);
                rd("pickHandsOn", pickHandsOn, 0.01f, 0.5f);
                rd("pickHandsWait", pickHandsWait, 0.0f, 5.0f);
                rd("pickStandOff", pickStandOff, 0.2f, 2.0f);
                rd("pickSpotNear", pickSpotNear, 0.02f, 1.0f);
                rd("pickApproachFor", pickApproachFor, 0.0f, 10.0f);
                rd("quickApproach", quickApproach, 0.0f, 2.0f);
                rd("quickBend", quickBend, 0.01f, 2.0f);
                rd("quickTurn", quickTurn, 0.0f, 2.0f);
                rd("quickRise", quickRise, 0.01f, 2.0f);
                rd("pickFaceWeigh", pickFaceWeigh, 0.0f, 10.0f);
                rd("heldFaceCos", heldFaceCos, 0.0f, 1.0f);
                rd("oneHandClear", oneHandClear, 0.0f, 1.0f);
            }
        }
        lua_newtable(L);
        auto put = [L](const char* n, float v) { lua_pushnumber(L, double(v)); lua_setfield(L, -2, n); };
        put("ahead", ahead); put("chestUp", chestUp); put("chestFollow", chestFollow); put("guard", guard); put("underUp", underUp); put("gripTopY", gripTopY); put("gripTopAhead", gripTopAhead); put("gripBackY", gripBackY); put("gripBackBehind", gripBackBehind); put("gripArmY", gripArmY); put("gripArmOut", gripArmOut); put("gripArmAhead", gripArmAhead); put("gripSide", gripSide); put("oneSide", oneSide); put("oneHandY", oneHandY); put("oneAhead", oneAhead); put("holdStiff", holdStiff); put("turnRate", turnRate); put("caughtAt", caughtAt); put("followMax", followMax);
        put("pickTurnFor", pickTurnFor); put("pickHandsOn", pickHandsOn); put("pickHandsWait", pickHandsWait); put("pickStandOff", pickStandOff);
        put("pickSpotNear", pickSpotNear); put("pickApproachFor", pickApproachFor); put("quickApproach", quickApproach); put("quickBend", quickBend);
        put("quickTurn", quickTurn); put("quickRise", quickRise); put("pickFaceWeigh", pickFaceWeigh); put("heldFaceCos", heldFaceCos);
        put("oneHandClear", oneHandClear);
        return 1;
    });
    // carry.turn([along]) -> along: the carried piece end first along the facing (true) or across the body (false);
    // without an argument it turns to the other way. The hands take it again where it is.
    vm.registerFunction("carry", "turn", [this](lua_State* L) {
        if (m_held != RigidWorld::kNoBody) {
            const bool want = lua_isnoneornil(L, 1) ? !m_along : lua_toboolean(L, 1) != 0;
            if (want != m_along) {
                m_along = want;
                if (PlayerModule* player = m_app->getModule<PlayerModule>()) player->carryRegrip();
            }
        }
        lua_pushboolean(L, m_along);
        return 1;
    });
    // carry.grip([kind [, side]]) -> kind, side: how the piece is held (Kees 2026-12-01). kind "auto", "front", "top",
    // "under" or "back"; side -1 (left), 0, 1 (right): under with a side is under that arm, along the body. Without
    // arguments it only says the grip. The hands take it again when it changes.
    vm.registerFunction("carry", "grip", [this](lua_State* L) {
        static const char* kNames[] = { "auto", "front", "top", "under", "back" };
        if (!lua_isnoneornil(L, 1)) {
            const std::string want = luaL_checkstring(L, 1);
            int g = -1;
            for (int i = 0; i < 5; ++i)
                if (want == kNames[i]) g = i;
            if (want == "next") g = (m_grip != 0 ? m_grip : std::max(1, m_autoGrip)) % 4 + 1; // front, top, under, back, front...
            if (g < 0) return luaL_error(L, "carry.grip: %s is not a grip (auto, front, top, under, back, next)", want.c_str());
            const int sd = lua_isnoneornil(L, 2) ? m_side : std::clamp(static_cast<int>(luaL_checkinteger(L, 2)), -1, 1);
            if (g != m_grip || sd != m_side) {
                m_grip = g;
                m_side = sd;
                if (PlayerModule* player = m_app->getModule<PlayerModule>()) player->carryRegrip();
            }
        }
        // on auto: the grip the body chose, and true
        lua_pushstring(L, kNames[m_grip != 0 ? m_grip : m_autoGrip]);
        lua_pushinteger(L, m_side);
        lua_pushboolean(L, m_grip == 0);
        return 3;
    });
    // carry.hands([n]) -> n: carried in one hand (1: at the side, by its top edge) or both arms (2, in front). carry.lua
    // chooses from the piece's size and weight and the player's strength (B.carry.grab) as it is picked up.
    vm.registerFunction("carry", "hands", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) {
            const int want = std::clamp(static_cast<int>(luaL_checkinteger(L, 1)), 1, 2);
            if (want != m_hands) {
                m_hands = want;
                if (PlayerModule* player = m_app->getModule<PlayerModule>()) player->carryRegrip();
            }
        }
        lua_pushinteger(L, m_hands);
        return 1;
    });
    vm.registerFunction("carry", "drop", [this](lua_State*) {
        m_held = RigidWorld::kNoBody;
        return 0;
    });
    // carry.place(pos) -> ok: lets go of the held piece with its middle (centre of mass) put straight at pos, turned as it
    // is held, still (Kees 2026-12-01: place, "a green transparent example of where the piece will be placed"). It falls
    // and settles from there; carry.lua puts pos half its height over what is under the spot.
    vm.registerFunction("carry", "place", [this](lua_State* L) {
        const glm::vec3 pos = khy::ScriptVM::toVec3(L, 1);
        if (m_held == RigidWorld::kNoBody || !m_world || !m_world->exists(m_held) || !std::isfinite(pos.x + pos.y + pos.z)) {
            lua_pushboolean(L, 0);
            return 1;
        }
        const glm::vec3 offset = m_world->centerOfMass(m_held) - m_world->position(m_held);
        m_world->setTransform(m_held, pos - offset, m_world->rotation(m_held));
        m_world->setVelocity(m_held, glm::vec3(0.0f));
        m_world->setAngularVelocity(m_held, glm::vec3(0.0f));
        m_held = RigidWorld::kNoBody;
        lua_pushboolean(L, 1);
        return 1;
    });
    // carry.throw(speed = 6 [, velocity]): let go, thrown along the player's facing and a little up; or with exactly
    // `velocity` (m/s, a Vec): the arc carry.lua planned (its skip assist).
    vm.registerFunction("carry", "throw", [this](lua_State* L) {
        const float speed = static_cast<float>(luaL_optnumber(L, 1, 6.0));
        if (m_held != RigidWorld::kNoBody) {
            PlayerModule* player = m_app->getModule<PlayerModule>();
            const glm::vec3 dir = glm::normalize((player ? player->facing() : glm::vec3(0, 0, -1)) + glm::vec3(0.0f, 0.35f, 0.0f));
            glm::vec3 v = dir * speed;
            if (!lua_isnoneornil(L, 2)) {
                v = khy::ScriptVM::toVec3(L, 2);
                const float most = 25.0f; // m/s: no throw from the arms is faster
                if (!(glm::length(v) <= most)) v = glm::length(v) > 1e-4f && std::isfinite(glm::length(v)) ? glm::normalize(v) * most : dir * speed;
            }
            m_world->setVelocity(m_held, v);
            m_thrown = m_held;
            m_thrownFor = throwPassOn() ? 0.6f : 0.0f; // (s: it is well clear by then)
        }
        m_held = RigidWorld::kNoBody;
        return 0;
    });
    // carry.inside(min, max) -> {piece, ...}: loose pieces whose centre of mass is in the box.
    vm.registerFunction("carry", "inside", [this](lua_State* L) {
        const glm::vec3 lo = khy::ScriptVM::toVec3(L, 1), hi = khy::ScriptVM::toVec3(L, 2);
        lua_newtable(L);
        khy::RigidBreakables* rb = breakables();
        if (!rb) return 1;
        std::vector<RigidWorld::BodyBox> boxes;
        m_world->bodiesInBox(lo, hi, boxes, true);
        int n = 0;
        for (const RigidWorld::BodyBox& box : boxes) {
            const BodyId b = box.id;
            Piece p;
            if (b == m_held || !describe(b, p)) continue;
            if (glm::any(glm::lessThan(p.pos, lo)) || glm::any(glm::greaterThan(p.pos, hi))) continue;
            push(L, p);
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // carry.pull(body, velocity) -> true: sets a loose piece's velocity (m/s) - the vacuum's vortex drawing it in
    // (vacuum.lua, K7). False for anything that isn't a loose breakable piece, or the piece in the hands.
    vm.registerFunction("carry", "pull", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        const glm::vec3 v = khy::ScriptVM::toVec3(L, 2);
        Piece p;
        const bool ok = body != m_held && breakables() && describe(body, p);
        if (ok) m_world->setVelocity(body, v);
        lua_pushboolean(L, ok);
        return 1;
    });
    // carry.take(body) -> mass, material (nil when it isn't a loose piece)
    vm.registerFunction("carry", "take", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        Piece p;
        khy::RigidBreakables* rb = breakables();
        if (!rb || !describe(body, p)) return 0;
        std::vector<uint32_t> chunks;
        const khy::RigidFracture* f = rb->fracture(p.object);
        for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
            if (rb->bodyOf(p.object, c) == body) chunks.push_back(c);
        if (body == m_held) m_held = RigidWorld::kNoBody;
        rb->takeChunks(p.object, chunks);
        lua_pushnumber(L, double(p.mass));
        lua_pushstring(L, p.material.c_str());
        return 2;
    });
    // carry.materialAt(body, point) -> the material of the breakable piece nearest `point` in that
    // body (standing parts too: what a hammer hit, D-41), or nil when the body isn't a breakable's.
    vm.registerFunction("carry", "materialAt", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        const glm::vec3 point = khy::ScriptVM::toVec3(L, 2);
        khy::RigidBreakables* rb = breakables();
        const uint32_t object = rb ? rb->ownerOf(body) : 0;
        const khy::RigidFracture* f = object ? rb->fracture(object) : nullptr;
        if (!f) return 0;
        float best = std::numeric_limits<float>::max();
        int material = -1;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (rb->bodyOf(object, c) != body) continue;
            const glm::vec3 centre = glm::vec3(rb->chunkTransform(object, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            const float d = glm::dot(centre - point, centre - point);
            if (d < best) {
                best = d;
                material = f->chunks[c].material;
            }
        }
        if (material < 0 || static_cast<size_t>(material) >= f->materials.size()) return 0;
        lua_pushstring(L, f->materials[static_cast<size_t>(material)].name.c_str());
        return 1;
    });
    vm.registerFunction("carry", "materialOf", [this](lua_State* L) {
        Piece p;
        if (!describe(static_cast<BodyId>(luaL_checkinteger(L, 1)), p)) return 0;
        lua_pushstring(L, p.material.c_str());
        return 1;
    });
}

} // namespace starter
