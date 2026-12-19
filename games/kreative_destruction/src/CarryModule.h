#pragma once

#include "KdCode.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

struct lua_State;

namespace khy {
class RigidBreakables;
class ScriptModule;
} // namespace khy

namespace starter {
KD_CODE_BEGIN

class CartModule;

// Carrying broken pieces (docs/SPEC.md M4, docs/DECISIONS.md D-46). Lua gets a `carry` table:
//   carry.aim(from, dir, max)  -> the loose piece the ray meets, or nil:
//                                 {body, object, mass, material, size, pos}
//   carry.pickUp(body)          -> true when it is now carried
//   carry.held()                -> the carried piece (same table) or nil
//   carry.drop() / carry.throw(speed)
//   carry.inside(min, max)      -> loose pieces whose centre of mass is in the box (a list of tables)
//   carry.take(body)            -> mass, material: the piece is removed (it went in the skip)
//   carry.materialOf(body)      -> the material most of the piece is made of
//   carry.materialAt(body, pos) -> the material of the piece of that body nearest pos (standing parts too)
// The piece stays a physics body while carried: each frame its velocity pulls it to a point in front
// of the chest, so it still bumps walls and can't go through them. Only loose pieces of breakables
// count (not the parts still standing).
class CarryModule : public khy::Module {
public:
    const char* name() const override { return "Carry"; }
    // KD's hot library (src/hot/KdGameplay.cpp) owns its cart module itself: the one a pushed barrow's capsule ignore is
    // asked from (else the game's, by type).
    void useCarts(const CartModule* carts) { m_cartsGiven = carts; }
    // Before this build's code goes (a hot reload, or the game ends with the hot library): the held piece is let go as
    // carry.drop does, with its guards, the arms and the capsule's ignore put back, and carry.* is handed back to Lua.
    void releaseForReload();
    // G898, a hot reload that keeps the game going: saveState() is what this build holds (the piece and how it is held,
    // a pick-up under way, the tunables a script set) for the next build's loadState(); detachForReload() only hands
    // carry.* back to Lua and leaves the piece in the hands (its guards, debris flag and the arms stay as they are).
    nlohmann::json saveState() const;
    void loadState(const nlohmann::json& state);
    void detachForReload();
    // Runs on the GL tier too: moves bodies and models: no drawing of its own.
    bool drawsOnGlTier() const override { return true; }
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    // carry.grip as the player's arms read it: 0 auto, 1 front, 2 top, 3 under, 4 back; side -1 left, 0, 1 right.
    int grip() const { return m_grip; }
    int gripSideNow() const { return m_side; }

    float ahead = 0.28f;   // m from the body's middle to the piece's near side: by the belly, within the arms' reach (G155; 0.33 left the palms 12-17 cm short)
    float chestUp = 1.12f; // m above the feet: the piece's middle, between the hips and the chest
    // One hand (carry.hands(1)): the piece hangs at the right side from the hand on its top edge (carry.tune
    // oneSide, oneHandY, oneAhead: m out from the body's middle, the palm's height over the feet, ahead of the hips).
    float oneSide = 0.30f, oneHandY = 0.80f, oneAhead = 0.05f;
    // BUILD 2026-11-30 (the vanishing plank): a held piece bumping the hut at a walk took 12 N·s, over the hut's 1 N·s,
    // and split out of the hands. Held, light bumps (under `guard` N·s, carry.tune) break neither it nor what it hits.
    float guard = 60.0f;
    // PC check 2026-11-30 (kd2-pc-hands-on-top.png): a flat piece held from under (PlayerBody: two hands, flat and wider
    // than 0.28 m) at chestUp had the elbows above it, so the forearms rose through it from the palms under its near
    // edge. Held from under it sits `underUp` m higher (carry.tune), its underside over the elbows.
    float underUp = 0.15f;
    // The grips (carry.grip, carry.tune): top: its underside gripTopY m up (over a 1.8 m head), gripTopAhead m ahead;
    // back: its underside gripBackY m up, gripBackBehind m behind; under the arm: its top edge gripArmY m up, gripArmOut m
    // out from the body's middle, gripArmAhead m ahead; gripSide: m to the side LB / RB moves the other grips.
    float gripTopY = 1.92f, gripTopAhead = 0.05f;
    float gripBackY = 1.5f, gripBackBehind = 0.12f;
    float gripArmY = 1.32f, gripArmOut = 0.2f, gripArmAhead = 0.12f;
    float gripSide = 0.25f;
    float chestFollow = 1.0f; // 0..1: how much of the chest's bob and sway the piece goes with (1: all, the arms keep still)
    float maxSpeed = 9.0f; // m/s the pull may reach
    float followMax = 5.0f; // m/s its place may carry it along (walking, turning); a faster move of the place is a jump (a grip change), not a speed for the piece
    // G876 (were constexpr in CarryModule.cpp; carry.tune, B.carry in data/balance.json): the pick-up's clocks and reach.
    float pickTurnFor = 0.3f;      // s a quarter turn takes where it lies before it comes up (G240 r5)
    float pickHandsOn = 0.06f;     // m: up only while both palms are this near their slots (G240 r6) ...
    float pickHandsWait = 0.8f;    // s ... held low at most this long
    float pickStandOff = 0.6f;     // m beside a low piece's middle the player steps to (G240 r7)
    float pickSpotNear = 0.15f;    // m from that spot is there
    float pickApproachFor = 2.5f;  // s the step in takes at most (before the quick pick-up)
    float quickApproach = 0.1f;    // s: the quick pick-up's step in (Kees 15-16 Dec: about 0.45 s in all) ...
    float quickBend = 0.12f;       // s ... its bend
    float quickTurn = 0.08f;       // s ... its turn
    float quickRise = 0.15f;       // s ... and its rise
    float pickFaceWeigh = 1.0f;    // per radian of extra turn: the face the palms go under turns toward the player (G240 r8)
    float heldFaceCos = 0.6f;      // a drawn face within about 53 degrees of the held face counts as it
    float oneHandClear = 0.2f;     // m between the ground and a piece held in one hand, crouched (about knee high)
    float teleportJump = 1.0f; // m the carrier moves in one frame that is a teleport, not a walk
    float letGoAt = 2.5f;  // m: stuck further than this behind a wall -> dropped
    // G163 (Kees 2026-11-28: "the hands should always touch the object"): the piece is put where the palms are, its grip
    // slots on them (PlayerBody::carryContact), eased in over pinIn s after the pick-up; pushed this far off where it was put
    // (a wall in the way), it is dropped.
    float pinIn = 0.15f;
    float caughtAt = 0.3f;
    float maxTilt = 8.0f;   // degrees the piece tips onto the palms' line at most (more: the hands come to its faces)
    float turnRate = 7.0f;  // rad/s: the piece swings round the body this fast when you turn
    float turnTime = 0.15f; // s: the piece turns into the arms (long side across, flat side down) this fast
    // Kees 2026-11-30 ("the arms start flailing around ... keep the piece static in front, like the sledgehammer"):
    // held, the piece sits at its own place in front of the body and the hands come to it; it no longer follows the
    // palms (palms that swung with the walk took the piece with them, and pushed it out of the arms). 1/s it settles
    // onto that place after the pick-up.
    float holdStiff = 20.0f;
    // The pick-up (BUILD 2026-11-29: "bend down to pick up, no jump into the hands"): a piece whose middle is under pickLow m
    // over the feet is reached for where it lies: he crouches, the hands go onto it for pickBend s (it stays where it is),
    // then it comes up with them to the carry over pickRise s. Higher pieces are taken where they are and brought in.
    float pickLow = 0.8f;
    float pickBend = 0.45f;
    float pickRise = 0.5f;
    float lift = 0.0f;     // m over chestUp, set from Lua (carry.lift): skip.lua raises the piece over the skip's rim

private:
    struct Piece {
        khy::RigidWorld::BodyId body = khy::RigidWorld::kNoBody;
        uint32_t object = 0;
        float mass = 0.0f;  // kg, as the physics has it (at least minPieceMass)
        float solid = 0.0f; // kg its stuff weighs (volume x density), under minPieceMass for a crumb
        float volume = 0.0f; // m^3 (job.lua weighs what is left of the hut by volume, as breakable.standing does)
        std::string material;
        glm::vec3 size{0.0f};
        glm::vec3 pos{0.0f};
        glm::vec3 mid{0.0f}; // the middle of its bounds (world)
        glm::vec3 localMid{0.0f};  // its own box (in the body's frame): middle and half size
        glm::vec3 localHalf{0.0f};
    };
    khy::RigidBreakables* breakables();
    bool describe(khy::RigidWorld::BodyId body, Piece& out);
    void pieceFaces(khy::RigidWorld::BodyId body, std::vector<glm::vec3>& tris);
    void push(lua_State* L, const Piece& p);
    void registerLua();

    khy::Application* m_app = nullptr;
    khy::ScriptModule* m_scripts = nullptr;
    khy::RigidWorld* m_world = nullptr;
    const CartModule* m_cartsGiven = nullptr; // useCarts
    khy::RigidWorld::BodyId m_held = khy::RigidWorld::kNoBody;
    void keepBiggestPart(); // after a split, the heaviest part of what was held (m_heldObject, m_heldChunks)
    khy::RigidWorld::BodyId m_guarded = khy::RigidWorld::kNoBody; // the body RigidBreakables::guardBody spares now
    uint32_t m_heldObject = 0;            // the held piece's breakable and its chunks (last frame): after a split the
    std::vector<uint32_t> m_heldChunks;   // hands keep the biggest part of it
    glm::vec3 m_dir{0.0f, 0.0f, -1.0f}; // which way from the body it is carried (turns toward the facing)
    bool m_dirSet = false;
    glm::vec3 m_lastMidAt{0.0f}; // where its middle was wanted last frame (the pull moves with it)
    bool m_lastMidSet = false;
    glm::vec3 m_carrierAt{0.0f}; // where the carrier stood last frame (a teleport moves the piece with him)
    bool m_carrierSet = false;
    int m_hands = 2; // carry.hands(): one hand (at the side, a brick, a light pole) or two (in front)
    bool m_chestSet = false;
    glm::vec3 m_chestMean{0.0f}; // the chest's eased place in the body (right, up, ahead), for its bob
    int m_autoGrip = 0;     // on auto (m_grip 0): the grip the body chose at the pick-up (1 front .. 4 back; 0 not yet)
    bool m_gripChosen = false;
    float m_chestStand = 0.0f; // the chest (spine_03) over the feet standing, eased: a crouch lowers the piece by its drop
    bool m_chestStandSet = false;
    bool m_along = false; // carry.turn(): its longest side along the facing (end first, to aim a long plank), else across
    // carry.grip() (Kees 2026-12-01: "4 grip types, front, top, underhand, back ... and if a player doesn't like the grip
    // they change it"): 0 auto (the old way: from under when it is wide or flat), 1 front (the sides, in front), 2 top
    // (over the head, the arms up), 3 under (palms under it; with a side: under the arm, along the body), 4 back (across
    // the shoulders behind the head). m_side: -1 left, 0 middle, 1 right.
    int m_grip = 0;
    int m_side = 0;
    float m_logClock = 0.0f; // KHY_CARRY_LOG=1
    bool m_armsOn = false; // the player's arms are on the piece (PlayerModule::carryBox)
    float m_pin = 0.0f;              // 0..1: how far the piece is on the palms (G163)
    khy::RigidWorld::BodyId m_thrown = khy::RigidWorld::kNoBody; // the piece just thrown: it passes through the thrower
    float m_thrownFor = 0.0f;        // s it still does (carry.throw)
    float m_pickT = -1.0f;           // s since the pick-up (-1: done); the hands go from where it lay to the carry
    glm::vec3 m_pickFrom{0.0f};      // its middle where it lay
    glm::quat m_pickRot{1.0f, 0.0f, 0.0f, 0.0f}; // its turn where it lay (G240 r4: the hands take it as it lies)
    float m_pickTurn = -1.0f;        // s it turns square where it lies before it comes up (G240 r5; -1: not set yet)
    float m_pickUp = 0.0f;           // G240 r6: 0..1 how far up it has come (only with the palms on their slots)
    float m_pickHeld = 0.0f;         // s it waited low for the palms (kPickHandsWait at most)
    bool m_pickWaitLogged = false;
    int m_pickFlip = -1;             // G240 r8: turns the other way round its length (1) or the nearer (0); -1: not chosen yet
    float m_pickApproach = -1.0f;    // G240 r7: s walked toward it so far (-1: not walking to it)
    bool m_pickLow = false;          // it lies low: bent down to once walked to
    glm::vec3 m_pickSpot{0.0f}, m_pickFace{0.0f, 0.0f, -1.0f}; // where he stands to take it, facing it (G240 r7)
    float m_pickBend = 0.0f;         // s this pick-up bends down (0: taken where it is)
    bool m_pickBent = false;         // this pick-up crouched him (stood up again after)
    bool m_placedSet = false;        // where the piece was put last frame, and how fast it was going then
    glm::vec3 m_placedMid{0.0f}, m_placedVel{0.0f};
    khy::RigidWorld::BodyId m_ghost = khy::RigidWorld::kNoBody; // the held piece made debris (G163), and whether it was before
    bool m_ghostWas = false;
    float m_worstGap = 0.0f;
    float m_lastGap = 0.0f;
    int m_gapFrames = 0, m_gapOver = 0;
    float m_lastDrawnGap = 0.0f, m_worstDrawnGap = 0.0f; // mm: palm skin to the piece's drawn faces (G163)
    std::vector<glm::vec3> m_tris;
    std::vector<size_t> m_chunkStart; // where each chunk's faces start in m_tris   // the held piece's drawn faces this frame (pieceFaces)         // mm: the worst palm-to-slot gap this carry (KHY_CARRY_LOG)
};

KD_CODE_END
} // namespace starter
