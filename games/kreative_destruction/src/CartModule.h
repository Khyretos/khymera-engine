#pragma once

#include "KdCode.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json_fwd.hpp>

#include <vector>

namespace khy {
class ScriptModule;
} // namespace khy

namespace starter {
KD_CODE_BEGIN

// Carts you push: KD's wheelbarrow (Kees 2026-12-01, "the wheelbarrow, with a ramp, and place things into it").
// One body (a compound: the tray's floor and four sides, two legs and the wheel), lying on its legs and wheel as a
// dynamic body; pushed, it is kinematic and placed each step from the hands and the ground under its wheel, as
// engines move a pushed cart or a lift (Godot AnimatableBody3D, Unity's kinematic Rigidbody.MovePosition): what comes
// to rest in it rides along, held where it lies, and slides out when it tips (holdLoad). Its wheel stops at an edge; the
// player turns no faster than it; his capsule passes through the cart he pushes. Lua:
//   cart.spawn(pos, yaw [, shape]) -> id      pos: the ground under its origin; shape: CartModule::Shape's fields by
//                                             name (tray = Vec(w, t, l), side, wall, floorY, wheelR, gripAt, ...)
//   cart.push(id, on)                         take the handles (true) or let go (false)
//   cart.tip(id, k)                           0 the handles at the waist .. 1 up high: it tips over its wheel
//   cart.tune{handleUp, handleAhead, tipUp, turn}   how it is held (m, degrees a second)
//   cart.state(id) -> {pos, forward, up, right, wheel, spin, pushing, grips = {left, right}, speed}
//   cart.remove(id) / cart.clear()
// pos: the floor's middle; wheel: the axle; spin: the wheel's turn (radians) for its model.
class CartModule : public khy::Module {
public:
    const char* name() const override { return "Cart"; }
    bool drawsOnGlTier() const override { return true; }
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    // The body the player is pushing, or just let go and is still inside (kNoBody: none): CarryModule leaves the capsule's
    // ignore to it then.
    khy::RigidWorld::BodyId pushedBody() const;
    // Before this build's code goes (a hot reload, or the game ends with the hot library): every cart is let go and taken
    // out of the world, as cart.clear does, and cart.* is handed back to Lua.
    void releaseForReload();
    // G898, a hot reload that keeps the game going: saveState() is every cart (its body, shape, push and tip, the load
    // riding in it) and the tunables cart.tune set, for the next build's loadState(), which puts the hands back on the
    // pushed one's handles; detachForReload() only takes this build's code out of Lua and the player (cart.*, the hands'
    // grip finder) and leaves the carts in the world as they are.
    nlohmann::json saveState() const;
    void loadState(const nlohmann::json& state);
    void detachForReload();

    struct Shape {
        glm::vec3 tray{0.66f, 0.03f, 0.90f}; // the floor: width, thickness, length
        float side = 0.34f, wall = 0.025f;   // the sides' height and thickness
        float floorY = 0.52f;                // the floor's middle over the ground, standing on its legs
        float trayAhead = 0.0f;              // the floor's middle ahead of the cart's origin
        float wheelR = 0.19f, wheelAhead = 0.62f;
        float legsX = 0.22f, legsAt = -0.30f;
        float gripX = 0.27f, gripY = 0.55f, gripAt = -0.96f; // the handles' ends (where the hands go)
        float density = 700.0f, friction = 0.8f;
        float frontLean = 0.0f;   // how far the front side's top stands out ahead of its foot (a barrow's sloped lip)
        float tipFriction = 0.8f; // its friction while tipped past kLetSlide (the shake that empties it)
    };

private:
    struct Cart {
        int id = 0;
        khy::RigidWorld::BodyId body = khy::RigidWorld::kNoBody;
        Shape shape;
        bool pushing = false;
        bool guarded = false; // its knocks don't break what it carries (RigidBreakables::guardBody)
        float tip = 0.0f;
        bool tipSlick = false; // its friction is tipFriction now
        float tipGround = 0.0f; // the ground's height under the wheel as the tip began (m)
        glm::vec3 tipWheel{0.0f}; // where the wheel stood as the tip began
        bool tipWalk = false;     // he steps up behind it as it tips (steer) // how much higher than the feet the wheel stood when the tip began (m)
        glm::vec3 heading{0.0f, 0.0f, 1.0f};
        float spin = 0.0f;
        glm::vec3 lastAxle{0.0f};
        bool lastAxleSet = false;
        glm::vec3 lastPos{0.0f};
        float speed = 0.0f;
        float lift = 1.0f, liftFrom = 0.0f; // taking the handles: 0..1, and the grips' height over the feet then
    };
    Cart* find(int id);
    void registerLua();
    // The player's hands go to the pushed cart's handles (PlayerModule::handsOn), as cart.push does.
    void handsOnHandles();
    void placePushed(Cart& c, float dt);
    void letGo(Cart& c);
    void stepOff(khy::RigidWorld::BodyId body);
    khy::RigidWorld::BodyId pushedBodyNow() const;
    void releaseLoad(const glm::vec3& from, const glm::vec3& vel, const glm::vec3& spin);
    // from, vel, spin: where the body was and how it moves this step; rot, pos: where it goes.
    void holdLoad(const Cart& c, const glm::vec3& from, const glm::vec3& vel, const glm::vec3& spin, const glm::quat& rot,
                  const glm::vec3& pos, float dt);
    // In the cart's own space (the floor's middle is its origin): the axle, the grips' middle.
    static glm::vec3 axleLocal(const Shape& s);
    static glm::vec3 gripLocal(const Shape& s, int side);

    khy::Application* m_app = nullptr;
    khy::RigidWorld* m_world = nullptr;
    khy::ScriptModule* m_scripts = nullptr;
    static constexpr float kMaxSpeed = 6.0f; // m/s a pushed cart is moved at most
    static constexpr float kMaxSpin = 5.0f;  // rad/s it is turned at most
    static constexpr float kLiftTime = 0.6f; // s the grips take to come up when taken
    static constexpr float kEdgeDrop = 0.35f; // m: ground this far under the feet ahead of the wheel is an edge it stops at
    static constexpr float kWheelClimb = 0.3f; // m: the most the wheel rolls up in one step (a kerb, a deck's edge); higher is a side it stops at
    static constexpr float kSolid = 0.08f;   // m: the floor and sides are at least this thick, outward
    static constexpr float kBodyTurn = 0.7f; // pushing, the body turns at this share of the cart's turn (it keeps up)
    static constexpr float kGuard = 40.0f;   // N s: lighter knocks by the cart break nothing
    static constexpr float kStepOffMin = 0.3f;    // s his capsule passes through a cart let go, at least
    static constexpr float kStepOffRadius = 0.35f; // m round his feet that must be clear of it then
    static constexpr float kCatch = 1.0f;    // m/s: a piece moving with the tray within this rides along
    static constexpr float kLegClear = 0.04f;   // m: its legs pass this far over what is under them while pushed
    static constexpr float kLegLiftMax = 0.5f;  // m: at most this much higher the hands lift it for that
    static constexpr float kStandMass = 150.0f; // kg: a dynamic body at least this heavy holds the wheel up (a trailer)
    static constexpr float kLetSlide = 0.3f; // tipped past this (cart.tip), the load slides freely
    static constexpr float kTipRiseMax = 1.0f; // most the grips go up for a wheel higher than the feet when tipped (m)
    static constexpr float kTipShort = 0.04f; // m: tipped, grips farther than this past his leaned reach and he steps in (G335)
    static constexpr float kGripsTop = 1.9f; // highest the grips go over the ground under the feet: hands above the shoulders, not overhead (m)
    std::vector<Cart> m_carts;
    std::vector<khy::RigidWorld::BodyBox> m_near;
    struct Rider {
        khy::RigidWorld::BodyId body = khy::RigidWorld::kNoBody;
        glm::vec3 at{0.0f};                   // where it lies in the cart's space
        glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f}; // and how it lies
    };
    khy::RigidWorld::BodyId m_stepOff = khy::RigidWorld::kNoBody; // the cart just let go (stepOff)
    float m_stepOffFor = 0.0f;
    std::vector<Rider> m_riders; // the pieces riding in the pushed cart (kinematic, guarded)
    int m_nextId = 1;
    // cart.tune: the grips handleUp m over the feet and handleAhead m ahead of the body's middle (tipUp when tipped);
    // the heading turns toward the facing at most turn degrees a second.
    float m_handleUp = 0.78f, m_handleAhead = 0.52f, m_tipUp = 1.45f, m_turn = 110.0f;
    float m_tipReach = 0.6f; // how far forward the hands go as it tips over its wheel (m)
};

KD_CODE_END
} // namespace starter
