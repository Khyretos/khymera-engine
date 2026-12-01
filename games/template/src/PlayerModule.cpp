#include "PlayerModule.h"
#include "khy/Mesh.h"
#include "khy/CameraCutout.h"

#include "PlayerBody.h"

#include "khy/LiveWatch.h"
#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/Footsteps.h"
#include "khy/GameManifest.h"
#include "khy/modules/AudioModule.h"
#include "khy/Log.h"
#include "khy/LowGap.h"
#include "khy/ModelShape.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include "khy/LuaAux.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <typeindex>

namespace starter {

namespace {
// Task 122i: speeds on stairs (m/s): a walk takes one 0.4 m tread a step at about two steps a
// second, a run two treads (StairGait::Settings::cadence), a sprint a little faster still.
// Down, slower: one tread a step at every pace (a person running down stairs does not skip treads).
constexpr float kStairWalk = 1.2f, kStairRun = 1.9f, kStairSprint = 2.4f;
constexpr float kStairWalkDown = 1.1f, kStairRunDown = 1.3f, kStairSprintDown = 1.8f;
// Task 158-6: the first grab point the editor gave this model (interactions.json) sets where the
// hand holds it and how thick the handle is, when the script did not say (player.hold without grip).
// Task 202b: `frame` gets the grab point itself (model space, +Y toward the working end), so a
// sword lying or standing on its point in its file is held where the editor put the hand.
bool gripFromInteractions(khy::Application* app, khy::ModelModule::ModelId model, float& grip, float& radius,
                          std::optional<glm::mat4>* frame = nullptr) {
    auto* scripts = app ? app->getModule<khy::ScriptModule>() : nullptr;
    auto* models = app ? app->getModule<khy::ModelModule>() : nullptr;
    const khy::ModelData* d = models ? models->model(model) : nullptr;
    const khy::interact::Entry* e = scripts && d ? scripts->interactionsOfModel(model) : nullptr;
    const khy::interact::Shape* g = e ? e->firstOf(khy::interact::ShapeKind::Grab) : nullptr;
    const float height = d ? d->boundsMax.y - d->boundsMin.y : 0.0f;
    if (!g || height <= 1e-4f) return false;
    grip = std::clamp((g->position.y - d->boundsMin.y) / height, 0.0f, 1.0f);
    if (g->halfSize.x > 0.0f) radius = g->halfSize.x;
    if (frame) *frame = g->local();
    return true;
}

} // namespace

// A character drawn instead of the mannequin, copying its pose (skin()).
struct PlayerModule::Steps {
    khy::CharacterFootsteps feet; // a step of the ground's own sound each time a foot comes down (task 122)
    bool bound = false;
};

struct PlayerModule::Skin {
    khy::ModelModule::ModelId model = 0;
    khy::ModelModule::InstanceId instance = 0;
    khy::PoseRetarget retarget;
    khy::RetargetPins pins; // task 122b: its hands and feet where the mannequin's are
    const khy::ModelData* rig = nullptr;
};

PlayerModule::PlayerModule() = default;
PlayerModule::~PlayerModule() = default;

std::vector<khy::ModuleDependency> PlayerModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the character controller and collision" },
             { std::type_index(typeid(khy::InputModule)), true, "move, look and jump actions" },
             { std::type_index(typeid(khy::ModelModule)), false, "the animated mannequin (else a block)" },
             // Optional: when scripts exist, they get the `player` table.
             { std::type_index(typeid(khy::ScriptModule)), false, "the player.* Lua bindings" } };
}

void PlayerModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_input = app.getModule<khy::InputModule>();

    // The standard character controls: WASD, mouse, Space, Shift, C, V
    // and the same on a controller. Players can rebind them.
    // A game that already set them up (a demo with the shared demo
    // controls, khy/DemoControls.h) keeps its own: defining them twice
    // would bind every key twice.
    // Task 179: a second player copies player 1's actions when the InputModule player is made
    // (InputModule::setPlayers); only player 1 sets them up.
    if (inputPlayer == 0) {
        khy::InputMap& in = m_input->map(0);
        if (in.bindingsFor("move").empty()) khy::InputModule::defineCharacterActions(in);
        if (!in.action("panels")) {
            in.defineAction({ "panels", "Developer panels", "Game", "game" });
            in.addBinding(khy::InputModule::bind("panels", khy::InputModule::key(khy::Key::F1)));
        }
        m_input->commitDefaults();
    }
    if (deferStart) return; // start() later: a player who joins during the game
    // A project run by this program that has no player (Kees 2026-11-24: a Blank or 2D starter kit starts empty; its
    // game.json "modules" leaves "Player" out): no character, no camera rig, nothing 3D of ours running.
    if (!khy::currentProjectManifest({}).wants("Player")) {
        khy::log::get("Player")->info("the project's game.json lists no Player module: no character");
        return;
    }
    start(spawn);
    if (inputPlayer == 0) {
        app.window().setQuitOnEscape(false); // Esc releases the mouse instead
        registerLua();
    }
}

void PlayerModule::start(const glm::vec3& at, float yaw) {
    if (m_loco && m_parked) { // back in (task 181: a friend who left joins again)
        m_parked = false;
        m_loco->teleport(at);
        m_rig.yaw = yaw;
        return;
    }
    if (m_loco || !m_app) return;
    khy::Application& app = *m_app;
    m_ownCamera = app.camera();
    khy::RigidWorld::CharacterDesc cd;
    cd.position = at;
    cd.solidToCharacters = solidToCharacters;
    m_player = m_rigid->world().addCharacter(cd);
    m_loco = std::make_unique<khy::Locomotion>(m_rigid->world(), m_player);
    // The shared interaction system (task 208): what is in reach is measured
    // from these feet, and what you face counts. Player 1's only: a second player or a
    // friend's body drawn here (task 181b) would take the reach over from you.
    if (auto* inter = inputPlayer == 0 ? app.getModule<khy::InteractionModule>() : nullptr)
        inter->setPlayerSource([this](khy::Interactables::Player& p) {
            p.feet = m_rigid->world().characterPosition(m_player);
            p.facing = m_loco->facing();
            return true;
        });
    m_rig.mode = khy::CameraRig::Mode::ThirdPerson;
    m_rig.pitch = -12.0f;
    m_rig.yaw = yaw;

    // The body: the animated mannequin. Without it, a torso and a darker
    // "visor" on the front, so you can see which way the character faces.
    m_mannequin = std::make_unique<PlayerBody>();
    auto* models = app.getModule<khy::ModelModule>();
    if (!models || !m_mannequin->load(*models)) {
        m_mannequin.reset();
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        khy::appendBox(v, idx, { 0.0f, 0.9f, 0.0f }, { 0.28f, 0.9f, 0.2f }, { 0.2f, 0.45f, 0.9f });
        khy::appendBox(v, idx, { 0.0f, 1.55f, -0.2f }, { 0.2f, 0.08f, 0.03f }, { 0.1f, 0.1f, 0.15f });
        m_body = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_body->upload(v, idx);
    }
    // Climbs onto ledges ALS-style (khy/Mantle.h): the body follows the
    // mantle clip it plays. The mannequin baked its clips' curves; without
    // it the hand-made ones are used.
    khy::Locomotion::Settings& ls = m_loco->settings();
    ls.traversal = khy::Locomotion::TraversalStyle::Als;
    ls.windup = true; // task 241: a tap skips, a hold squats (standing) or braces (running) before the jump
    // Kees 2026-11-29 (web demo: "goes down a little bit and up as if it's floating, and it's not very responsive"):
    // on the move a jump leaves the ground the frame it is pressed (at a sprint as the long jump), and it falls
    // faster than it rises. Standing still, a jump still squats first.
    ls.quickJumpSpeed = 0.5f;
    ls.fallGravity = 1.7f;
    ls.jumpSpeed = 4.6f; // the top 1.08 m over the ground (was 1.38 at 5.2): still up to the hang walls' edges (0.95 m)
    if (m_mannequin) {
        ls.mantles = m_mannequin->mantles();
        ls.vaultWarp = m_mannequin->vaultWarp(); // the vault follows SafetyVault, warped onto each fence
        m_warpEditsSeen = khy::watch::animEditsGeneration();
    }
}

void PlayerModule::park() {
    if (!m_loco || m_parked) return;
    m_parked = true;
    hold(0);
    endStrike();
    // Far under the level, where nothing meets it; update() leaves it there.
    m_loco->teleport(glm::vec3(0.0f, -500.0f, 0.0f));
    if (auto* models = m_app->getModule<khy::ModelModule>(); models && m_mannequin && m_mannequin->instance())
        models->setVisible(m_mannequin->instance(), false);
}

bool PlayerModule::strike(const std::vector<std::string>& clips, float rate, bool mirror, float hitAt, const std::vector<std::string>& mask) {
    if (!m_mannequin || !m_mannequin->loaded()) return false;
    for (const std::string& n : clips)
        if (m_mannequin->strike(n, rate, mirror, 0.06f, hitAt, mask)) return true;
    return false;
}

void PlayerModule::endStrike() {
    if (m_mannequin) m_mannequin->endStrike(0.1f);
}

khy::ModelModule::InstanceId PlayerModule::bodyInstance() const { return m_mannequin ? m_mannequin->instance() : 0; }

khy::ModelModule::InstanceId PlayerModule::heldInstance() const { return m_mannequin ? m_mannequin->heldInstance() : 0; }

const khy::Camera& PlayerModule::camera() const { return inputPlayer == 0 ? m_app->camera() : m_ownCamera; }

void PlayerModule::teleport(const glm::vec3& at) {
    if (m_loco) m_loco->teleport(at);
}

// Your own Lua bindings: a table name, a function name and a C++ lambda.
// Arguments come off the Lua stack; push the results and return how many.
void PlayerModule::registerLua() {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    vm.registerFunction("player", "position", [this](lua_State* L) {
        khy::ScriptVM::pushVec3(L, m_rigid->world().characterPosition(m_player));
        return 1;
    });
    // player.teleport(pos [, facing]): `facing` (a Vec, flat) also turns the body that way and puts
    // the camera behind it, level (task 122h: after the walk demo's Reset the camera stayed where it
    // looked from at the vases, 47 m away, and swung back to the camp through a dune).
    // player.motionResets() -> n: how many times the body forgot its motion state (every teleport counts, however short).
    vm.registerFunction("player", "motionResets", [this](lua_State* L) {
        lua_pushinteger(L, m_mannequin ? m_mannequin->motionResets() : 0);
        return 1;
    });
    // player.ride(vehicle [, {drive = true}]) -> true, or false + why: sits on a vehicle.spawn vehicle; player.ride() gets
    // off beside it. While driving, the move keys throttle, reverse and steer it and jump is the handbrake.
    // player.riding() -> the vehicle sat on, or nil
    vm.registerFunction("player", "riding", [this](lua_State* L) {
        if (m_ride.riding()) lua_pushinteger(L, m_ride.vehicle());
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("player", "ride", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            stopRiding();
            lua_pushboolean(L, 1);
            return 1;
        }
        const int vehicle = static_cast<int>(luaL_checkinteger(L, 1));
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        auto* models = m_app->getModule<khy::ModelModule>();
        std::string why = "this game can't seat the player";
        if (!scripts || !models || !m_rigid || !m_player || !m_ride.start(*scripts, *models, vehicle, bodyInstance(), &why)) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        m_ride.drives = true;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "drive");
            if (!lua_isnil(L, -1)) m_ride.drives = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        m_rigid->world().setCharacterKinematic(m_player, true); // carried by the seat
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("player", "teleport", [this](lua_State* L) {
        m_loco->teleport(khy::ScriptVM::toVec3(L, 1, spawn));
        if (m_mannequin) m_mannequin->noteTeleport(); // the body forgets its motion, even for a teleport of 0 m
        const glm::vec3 face = khy::ScriptVM::toVec3(L, 2, glm::vec3(NAN));
        if (std::isfinite(face.x) && std::isfinite(face.z) && face.x * face.x + face.z * face.z > 1e-6f) {
            m_loco->setFacing(face);
            m_rig.yaw = glm::degrees(std::atan2(face.x, -face.z));
            m_rig.pitch = -12.0f;
        }
        return 0;
    });
    // player.hold(model [, {grip = 0.25, radius = 0.02, low = false, hand = "right", grab = false, kg = 1.5}]) -> true, or false + reason;
    // player.hold(nil) puts it away. hand = "left" (task 175b): carried in the left hand (a left-handed fighter's sword).
    // Without grip, the model's first grab point in interactions.json (task 158-6) is where the hand holds it (its
    // place and turn, task 202b) and its radius; grab = true prefers that grab point to a given grip.
    vm.registerFunction("player", "hold", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            lua_pushboolean(L, hold(0));
            return 1;
        }
        const auto model = static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1));
        float grip = 0.25f, radius = 0.02f;
        bool low = false;
        bool gripGiven = false;
        bool grabFirst = false;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "grip");
            gripGiven = !lua_isnil(L, -1);
            lua_pop(L, 1);
            grabFirst = khy::ScriptVM::fieldBool(L, 2, "grab", false);
        }
        std::optional<glm::mat4> grabFrame;
        // grab = true (task 202b): the editor's grab point even with a grip, which is then only the fallback.
        const bool fromGrab = (!gripGiven || grabFirst) && gripFromInteractions(m_app, model, grip, radius, &grabFrame);
        if (lua_istable(L, 2)) {
            if (!fromGrab) {
                grip = khy::ScriptVM::fieldNumber(L, 2, "grip", grip);
                radius = khy::ScriptVM::fieldNumber(L, 2, "radius", radius);
            }
            low = khy::ScriptVM::fieldBool(L, 2, "low", false);
            const float tilt = khy::ScriptVM::fieldNumber(L, 2, "restTilt", 0.0f);
            if (!std::isfinite(tilt)) return luaL_error(L, "player.hold: restTilt must be a number");
            if (m_mannequin) m_mannequin->setRestTilt(tilt);
            if (m_mannequin) m_mannequin->setHeldWeight(khy::ScriptVM::fieldNumber(L, 2, "kg", 1.5f)); // bug 218-34: the body leans against it
            const std::string hand = khy::ScriptVM::fieldString(L, 2, "hand", "right");
            if (hand != "left" && hand != "right") return luaL_error(L, "player.hold: hand must be \"left\" or \"right\"");
            if (m_mannequin) m_mannequin->holdHand(hand == "left" ? 0 : 1);
        } else if (m_mannequin) {
            m_mannequin->holdHand(1);
            m_mannequin->setRestTilt(0.0f);
        }
        if (!std::isfinite(grip) || !std::isfinite(radius)) return luaL_error(L, "player.hold: grip and radius must be numbers");
        m_grabFrame = grabFrame;
        const bool ok = hold(model, grip, radius, std::nullopt, low);
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, m_mannequin ? "not a loaded model (use models.load)" : "the player has no animated body (assets/animations missing)");
        return 2;
    });
    // player.body() -> the mannequin's model instance (models.*, combat.body: its hurt boxes), or nil.
    // player.heldItem() -> the held item's model instance (combat.wield {placed = true}: its blade), or nil. Task 175b.
    vm.registerFunction("player", "body", [this](lua_State* L) {
        if (m_mannequin && m_mannequin->instance()) lua_pushinteger(L, static_cast<lua_Integer>(m_mannequin->instance()));
        else lua_pushnil(L);
        return 1;
    });
    // player.holdAdjust(m | nil): a turn of the held item about its handle, in its own space, as 16 numbers
    // (column major; combat.heldAdjust gives it): the weapon's striking side leads the swing (task 196).
    vm.registerFunction("player", "holdAdjust", [this](lua_State* L) {
        glm::mat4 m(1.0f);
        if (lua_istable(L, 1)) {
            for (int i = 0; i < 16; ++i) {
                lua_rawgeti(L, 1, i + 1);
                const lua_Number v = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(v)) return luaL_error(L, "player.holdAdjust: 16 numbers");
                m[i / 4][i % 4] = static_cast<float>(v);
            }
        }
        if (m_mannequin) m_mannequin->setHeldAdjust(m);
        return 0;
    });
    // player.verifyMotion(on): the motion verifier on or off (khy/MotionVerifier.h; KHY_VERIFY_MOTION=1
    // turns it on at the start). Every frame of the body is checked: joints past a person's range,
    // an arm or the held thing in the body, balance, both feet up without a jump, twitches.
    // player.motionReport([json]) -> what it found so far: text ("PASS: ..." / "FAIL: ..." and a line
    // a problem, with the setting to tune), or JSON with json = true. Bug 218-34, Kees's verifier.
    vm.registerFunction("player", "verifyMotion", [this](lua_State* L) {
        if (m_mannequin) m_mannequin->verifyMotion(lua_toboolean(L, 1) != 0);
        return 0;
    });
    vm.registerFunction("player", "motionReport", [this](lua_State* L) {
        const std::string r = m_mannequin ? m_mannequin->motionReport(lua_toboolean(L, 1) != 0) : std::string("no animated body");
        lua_pushlstring(L, r.data(), r.size());
        return 1;
    });
    vm.registerFunction("player", "heldItem", [this](lua_State* L) {
        if (m_mannequin && m_mannequin->heldInstance()) lua_pushinteger(L, static_cast<lua_Integer>(m_mannequin->heldInstance()));
        else lua_pushnil(L);
        return 1;
    });
    // player.held() -> the held item's top and the middle of its head (where a torch's fire
    // burns) as Vecs, and how far it is raised (0 at the side .. 1 carried up); nil when nothing is
    // held. Read in a script's update it is where the body put it LAST frame: use player.onHeld to
    // move things with it.
    vm.registerFunction("player", "held", [this](lua_State* L) {
        const std::optional<glm::vec3> top = heldTop(), head = heldHead();
        if (!top || !head) {
            lua_pushnil(L);
            return 1;
        }
        khy::ScriptVM::pushVec3(L, *top);
        khy::ScriptVM::pushVec3(L, *head);
        lua_pushnumber(L, static_cast<lua_Number>(m_mannequin ? m_mannequin->heldRaise() : 0.0f));
        return 3;
    });
    // player.onHeld(fn): fn(top, head, raise) every frame something is held, right after the body
    // has put it in the hand (task 133k: a flame moved from the script's update lagged a frame
    // behind the torch). player.onHeld(nil) stops it.
    vm.registerFunction("player", "onHeld", [this](lua_State* L) {
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        if (!scripts) return 0;
        if (m_onHeldRef) scripts->vm().unref(m_onHeldRef);
        m_onHeldRef = 0;
        if (lua_isnoneornil(L, 1)) return 0;
        luaL_checktype(L, 1, LUA_TFUNCTION);
        m_onHeldRef = scripts->vm().ref(L, 1);
        m_onHeldSource = scripts->vm().currentSource();
        return 0;
    });
    // player.steer(dir [, {slow = true} or {fast = true}]): walks (or sprints, fast) him that way while the stick is idle;
    // player.steer(nil) stops.
    vm.registerFunction("player", "steer", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            steer(std::nullopt);
            return 0;
        }
        const glm::vec3 dir = khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f));
        if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z)) return luaL_error(L, "player.steer: dir must be a Vec");
        bool slow = false, fast = false;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "slow");
            slow = lua_toboolean(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "fast");
            fast = lua_toboolean(L, -1);
            lua_pop(L, 1);
        }
        steer(dir, slow, fast);
        return 0;
    });
    // player.push(velocity): a shove on top of the walk (m/s, horizontal; fades in about a quarter second), facing
    // kept: a bounce back off a wall (Chaos Buddies' wall slap), a knock.
    vm.registerFunction("player", "push", [this](lua_State* L) {
        const glm::vec3 v = khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f));
        if (!std::isfinite(v.x) || !std::isfinite(v.z)) return luaL_error(L, "player.push: velocity must be a Vec");
        if (m_loco) m_loco->push(v);
        return 0;
    });
    // player.jump(): jumps (or vaults or climbs, whatever the way ahead offers) as the jump button does (task 122d's tour).
    vm.registerFunction("player", "jump", [this](lua_State* L) {
        // player.jump{hold = seconds} (task 241): the button held that long, for a standing squat jump or a running
        // long jump (the films; a tap otherwise).
        m_jumpQueued = true;
        m_jumpHoldLeft = lua_istable(L, 1) ? std::max(0.0f, khy::ScriptVM::fieldNumber(L, 1, "hold", 0.0f)) : 0.0f;
        return 0;
    });
    // player.crouch(on): crouch (true) or stand where there is room (false), as the crouch button toggles it.
    vm.registerFunction("player", "crouch", [this](lua_State* L) {
        m_crouchToggle = lua_toboolean(L, 1);
        return 0;
    });
    vm.registerFunction("player", "facing", [this](lua_State* L) {
        khy::ScriptVM::pushVec3(L, m_loco->facing());
        return 1;
    });
    registerGesturesLua();
}

void PlayerModule::steer(std::optional<glm::vec3> dir, bool slow, bool fast) {
    if (dir) {
        dir->y = 0.0f;
        const float len = glm::length(*dir);
        if (len > 1.0f) *dir /= len;
    }
    m_steer = dir;
    m_steerSlow = slow;
    m_steerFast = fast && !slow;
}

glm::vec3 PlayerModule::position() const { return m_loco ? m_rigid->world().characterPosition(m_player) : spawn; }

glm::vec3 PlayerModule::facing() const { return m_loco ? m_loco->facing() : glm::vec3(0.0f, 0.0f, -1.0f); }

namespace {
// The grip hold() gives a model: at `grip` of its length (0 bottom .. 1 top), where the handle is at
// that height, from the model's own vertices (khy/ModelShape.h): a torch's box middle can be off its
// stick (task 133h, a flame beside the torch), and a piece lying on its side in its file is held by
// its long side, head up (task 133j: TorchStick_01 showed nothing in the hand).
glm::mat4 gripOf(const khy::ModelData& d, float grip) { return khy::modelHeldShape(d, grip).grip; }
} // namespace

khy::ModelModule::ModelId PlayerModule::carriedModel(khy::ModelModule::ModelId model) {
    // Task 133k: a wall piece is carried without its wall plate and bracket (khy::modelHeldTrim):
    // held whole, the bracket stuck out of the fist as a block in the hand camera's face, and its
    // vertices pulled the grip off the stick.
    auto* models = m_app->getModule<khy::ModelModule>();
    const khy::ModelData* d = models && model ? models->model(model) : nullptr;
    if (!d) return model;
    if (const auto it = m_carried.find(model); it != m_carried.end()) return it->second;
    khy::HeldTrim trim = khy::modelHeldTrim(*d);
    khy::ModelModule::ModelId use = model;
    if (trim.trimmed) {
        const glm::vec3 c = trim.droppedCentre;
        khy::log::get("Player")->info("player.hold: model {} is carried without {} of its {} pieces ({} triangles, around {:.2f}, {:.2f}, "
                                      "{:.2f}): a wall plate or bracket, not the thing held",
                                      model, trim.islandsDropped, trim.islands, trim.trianglesDropped, c.x, c.y, c.z);
        const std::string key = d->sourcePath + "#held";
        if (const khy::ModelModule::ModelId part = models->add(std::move(trim.model), key)) use = part;
    }
    m_carried.emplace(model, use);
    return use;
}

bool PlayerModule::hold(khy::ModelModule::ModelId model, float grip, float radius, const std::optional<glm::vec3>& from, bool low,
                        const std::optional<glm::mat4>& fromFrame) {
    if (!m_mannequin) return false;
    if (!model) {
        m_grabFrame.reset();
        m_heldModel = 0;
        m_mannequin->hold(0, glm::mat4(1.0f), radius);
        return true;
    }
    auto* models = m_app->getModule<khy::ModelModule>();
    const khy::ModelData* d = models ? models->model(model) : nullptr;
    if (!d) return false;
    m_heldModel = model;
    if (const khy::ModelModule::ModelId part = carriedModel(model); part != model) {
        if (const khy::ModelData* pd = models->model(part)) {
            model = part;
            d = pd;
        }
    }
    // The hand closes round the handle, and the head (a torch's fire) is the middle of its top
    // tenth, both from the model's own vertices (task 133h, khy/ModelShape.h).
    const khy::HeldShape shape = khy::modelHeldShape(*d, grip);
    m_heldTop = shape.top;
    m_heldHead = shape.head;
    if (shape.turned && model != m_loggedTurn) {
        m_loggedTurn = model;
        khy::log::get("Player")->info("player.hold: model {} lies on its side in its file (long side {:.2f} m along {:.0f}, {:.0f}, {:.0f}); "
                                      "held by its long side, the wide end up",
                                      model, shape.length, shape.up.x, shape.up.y, shape.up.z);
    }
    // The editor's grab point when the script gave no grip (task 202b), else the handle found from the
    // shape, the palm on a blade's flat side so the edge leads.
    const glm::mat4 gripFrame = m_grabFrame ? *m_grabFrame : khy::bladeFacedGrip(*d, shape.grip);
    m_grabFrame.reset();
    m_mannequin->hold(model, gripFrame, radius, 0.45f, from, low, fromFrame);
    return true;
}

std::optional<glm::vec3> PlayerModule::heldTop() const {
    if (!m_mannequin) return std::nullopt;
    const std::optional<glm::mat4> t = m_mannequin->heldTransform();
    if (!t) return std::nullopt;
    return glm::vec3(*t * glm::vec4(m_heldTop, 1.0f));
}

std::optional<glm::vec3> PlayerModule::heldHead() const {
    if (!m_mannequin) return std::nullopt;
    const std::optional<glm::mat4> t = m_mannequin->heldTransform();
    if (!t) return std::nullopt;
    return glm::vec3(*t * glm::vec4(m_heldHead, 1.0f));
}

void PlayerModule::setCaptured(bool on) {
    m_captured = on;
    m_app->window().setMouseCaptured(on);
}

// The editor's Play: player 1's mouse turns the camera at once (Esc lets it go).
void PlayerModule::playStarted() {
    if (inputPlayer == 0 && m_loco) setCaptured(true);
}

// Clicking the view grabs the mouse (so it can turn the camera); Esc lets
// it go.
void PlayerModule::onInput(const khy::InputEvent& e) {
    if (inputPlayer != 0) return; // the mouse is player 1's to grab and let go
    if (e.type == khy::EventType::MouseDown && !m_app->window().mouseCaptured() && !m_app->toolsCaptureMouse() && !m_app->uiCapturesMouse() && e.button == khy::MouseButton::Left) {
        setCaptured(true);
        m_grabClick = true;
    }
    if (e.type == khy::EventType::MouseUp && e.button == khy::MouseButton::Left) m_grabClick = false;
    if (e.type == khy::EventType::KeyDown && !e.repeat && e.key == khy::Key::Escape) setCaptured(false);
}

void PlayerModule::update(const khy::UpdateContext& ctx) {
    if (!m_loco || m_parked) return; // not started yet (deferStart), or parked (task 181)
    const float dt = ctx.dt;
    // The editor moved a warp window or contact (task 46b): the next vault and mantle play it.
    if (m_mannequin && khy::watch::animEditsGeneration() != m_warpEditsSeen) {
        m_warpEditsSeen = khy::watch::animEditsGeneration();
        m_loco->settings().mantles = m_mannequin->mantles();
        m_loco->settings().vaultWarp = m_mannequin->vaultWarp();
    }
    // Task 179: a second player reads its own InputModule player; none yet (the map comes with
    // LobbyModule::applyInput): it stands still.
    static khy::InputMap idle;
    khy::InputMap& in = inputPlayer < m_input->players() ? m_input->map(inputPlayer) : idle;
    khy::RigidWorld& world = m_rigid->world();

    // Look: the mouse while it's captured, a stick or gyro any time. The
    // same camera as the khy_demo showcase (ShowcaseModule::readActions):
    // sensitivity, stick speed, and the wheel or pad zooming the arm.
    // Task 179: player 2 (co-op) holds the mouse only when the window has it captured.
    m_sinceLook += dt;
    const bool mouseHeld = inputPlayer == 0 ? m_captured : m_app->window().mouseCaptured();
    if (mouseHeld) {
        const glm::vec2 look = in.axis2("look");
        m_rig.addLook(look.x * m_mouseSensitivity, look.y * m_mouseSensitivity);
        if (glm::length(look) > 0.5f) m_sinceLook = 0.0f;
    }
    const glm::vec2 rate = in.axis2("look.rate");
    m_rig.addLook(rate.x * m_stickSpeed * dt, rate.y * m_stickSpeed * 0.7f * dt);
    if (glm::length(rate) > 0.15f) m_sinceLook = 0.0f;
    if (in.axis("camera.zoom") != 0.0f && m_captured)
        m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - in.axis("camera.zoom") * 0.4f, 1.5f, 10.0f);
    // The d-pad's "camera.closer" (khy/DemoControls.h; the showcase names its own "zoom.pad").
    if (const float z = in.action("camera.closer") ? in.axis("camera.closer") : 0.0f; z != 0.0f) m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - z * 4.0f * dt, 1.5f, 10.0f);
    if (in.pressed("camera.toggle"))
        m_rig.mode = m_rig.mode == khy::CameraRig::Mode::ThirdPerson ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
    if (in.pressed("jump")) m_jumpQueued = true;
    // F1: the engine's developer panels (scripts and their console, stats).
    if (inputPlayer == 0 && in.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());

    // Move relative to where the camera looks. What "jump" turns into
    // (a jump, a vault over a fence, a climb onto a ledge) is Locomotion's
    // call, from what it sees in front of the character.
    const glm::vec2 move = m_controlsTaken ? glm::vec2(0.0f) : in.axis2("move");
    if (m_controlsTaken) m_jumpQueued = false;
    khy::Locomotion::Input li;
    li.move = m_rig.forward() * move.y + m_rig.right() * move.x;
    li.move.y = 0.0f;
    if (glm::length(li.move) > 1e-3f) li.move = glm::normalize(li.move) * std::min(1.0f, glm::length(move));
    li.fast = in.held("sprint");
    li.slow = in.held("walk");
    // A script's walk (steer()) while the stick is idle; the camera eases round behind him,
    // unless the player is turning it (task 122g: the autoplay's camera stays the player's).
    if (m_steer && glm::length(move) < 0.1f && glm::length(*m_steer) > 1e-3f) {
        li.move = *m_steer;
        li.slow = li.slow || m_steerSlow;
        li.fast = li.fast || m_steerFast;
        if (m_sinceLook > m_steerCameraWait) {
            const float want = glm::degrees(std::atan2(m_steer->x, -m_steer->z));
            const float diff = std::remainder(want - m_rig.yaw, 360.0f);
            m_rig.addLook(diff * std::min(1.0f, dt * 2.0f), 0.0f);
        }
    }
    // Task 181: a friend's player on another PC goes where the network says, not where a stick points.
    if (drive) {
        li = khy::Locomotion::Input{};
        drive(li, dt);
    }
    // Task 122: still while picking something up, careful steps on a wall top and between close walls.
    if (m_mannequin) {
        const Gestures::State& g = m_mannequin->gestures().state();
        if (g.locked) li.move = glm::vec3(0.0f);
        if (g.balance > 0.5f || g.squeeze > 0.5f) {
            li.slow = true;
            li.fast = false;
        }
    }
    // Task 122i: up and down stairs at a stair's pace (a person slows down on them: one tread a
    // step at a walk, two at a run), so the stair gait's steps keep a person's cadence. The stick
    // still sets how much of it.
    if (m_mannequin && m_mannequin->onStairs() && m_loco->state() == khy::Locomotion::State::Ground) {
        const khy::Locomotion::Settings& ls = m_loco->settings();
        const float base = li.fast ? ls.sprintSpeed : li.slow ? ls.walkSpeed : ls.runSpeed;
        const bool down = m_mannequin->stairsDown();
        const float pace = li.fast ? (down ? kStairSprintDown : kStairSprint) : li.slow ? (down ? kStairWalkDown : kStairWalk) : (down ? kStairRunDown : kStairRun);
        // Fluidity (Kees 2026-11-24): no speed lost on stairs. The gait skips treads at speed, so the pace is the legs' limit
        // (StairGait::speedLimit: two treads a step up, a tread a step down at a person's quickest cadence), not a fixed slow pace;
        // the fixed paces stay as the fallback when the gait has not said yet.
        const float legs = m_mannequin->stairSpeedLimit();
        const float cap = legs > 0.0f ? legs : pace;
        if (base > cap) li.move *= cap / base;
    }
    li.goUp = m_jumpQueued;
    li.upHeld = (in.held("jump") || m_jumpHoldLeft > 0.0f);
    m_jumpHoldLeft = std::max(0.0f, m_jumpHoldLeft - ctx.dt); // task 241: a hold winds up a higher or a longer jump
    m_jumpQueued = false;
    // Crouch (C, pad B) lets go of a ledge; on the ground it crouches (a toggle). Task 122d: under
    // something low the body crouches or crawls by itself (updatePosture).
    if (m_loco->state() == khy::Locomotion::State::Hang) li.crouch = in.pressed("crouch");
    else {
        // One press crouches, the next stands (Kees 2026-11-24). The engine's crouch binding is a
        // Toggle trigger, whose "pressed" fires only on every other press (when it turns on), so
        // each change of its held state counts as one press.
        if (const bool c = in.held("crouch"); c != m_crouchHeld) {
            m_crouchHeld = c;
            m_crouchToggle = !m_crouchToggle;
        }
        updatePosture(li, dt);
    }
    if (m_rig.mode == khy::CameraRig::Mode::FirstPerson) m_loco->setFacing(m_rig.forward());
    else if (m_faceCamera) {
        const glm::vec3 f(m_rig.forward().x, 0.0f, m_rig.forward().z);
        if (glm::length(f) > 1e-3f) m_loco->setFacing(glm::normalize(f));
    }
    m_faceCamera = false; // the game says so again next frame while it should
    if (m_autoWalk) {
        li.move = glm::vec3(m_autoMove.x, 0.0f, m_autoMove.z);
        li.fast = false;
        li.slow = true;
        li.goUp = false;
    }
    // On a vehicle (player.ride) the walk rests and the capsule goes with the seat.
    if (m_ride.riding()) {
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        auto* models = m_app->getModule<khy::ModelModule>();
        glm::vec3 seatFeet{0.0f};
        m_ride.drive(*scripts, in);
        if (!m_ride.update(*scripts, *models, seatFeet)) stopRiding(); // the vehicle is gone
        else world.teleportCharacter(m_player, seatFeet);
    }
    if (!m_ride.riding()) m_loco->update(li, dt);
    if (m_autoWalk) { // after the update: it would turn to where it walks
        if (glm::length(glm::vec2(m_autoFace.x, m_autoFace.z)) > 1e-3f) m_loco->setFacing(m_autoFace);
        m_autoWalk = false;
    }

    const glm::vec3 feet = world.characterPosition(m_player);
    if (feet.y < -20.0f) m_loco->teleport(spawn); // fell off the world

    // The camera never goes through walls: it asks Jolt what's in the way.
    // It follows the feet where they're drawn (between the last two
    // physics steps): the raw position moves in 60 Hz jumps, which shakes
    // the view on a faster screen, most of all while it turns.
    const glm::vec3 drawFeet = world.characterDrawPosition(m_player, m_app->fixedAlpha());
    firstPersonEyes(drawFeet, dt);
    // Recoil (kick()): most of it comes back over about 0.2 s, so fast shots climb a little.
    if (std::fabs(m_kickBack) > 1e-4f) {
        const float back = m_kickBack * std::min(1.0f, dt * 9.0f);
        m_rig.addLook(0.0f, -back);
        m_kickBack -= back;
    }
    // Aiming (aimZoom): the view narrows and the camera comes closer, for this frame's camera only.
    if (aimZoom) m_aimBlend = std::clamp(m_aimBlend + (in.held("aim") && !m_controlsTaken ? 1.0f : -1.0f) * dt * 8.0f, 0.0f, 1.0f);
    const float fov = m_rig.settings.fovDegrees, arm = m_rig.settings.armLength;
    m_rig.settings.fovDegrees = fov - 22.0f * m_aimBlend;
    m_rig.settings.armLength = arm - 1.6f * m_aimBlend;
    m_rig.update(dt, drawFeet, [&world](const glm::vec3& from, const glm::vec3& dir, float maxDist) {
        const auto hit = world.raycast(from, dir, maxDist);
        return hit.hit ? hit.distance : maxDist;
    }, inputPlayer == 0 ? m_app->camera() : m_ownCamera);
    m_rig.settings.fovDegrees = fov;
    m_rig.settings.armLength = arm;
    sideAndShake(drawFeet, dt);
    // The camera never moves on its own (Kees 2026-11-25 23:21): what is between it and you is cut away round you.
    khy::showThroughWalls(m_app->lighting(), inputPlayer, m_rig);
    // Drawn in first person too: you see your own body when you look down (the head folds away, firstPersonEyes).
    const bool shown = !m_ride.riding() && !(hideBodyInFirstPerson && firstPerson()); // seated: the copy shows
    if (m_mannequin) {
        // Where the player means to go (the stick times the pace asked for): the stair gait's steps lead with it.
        const khy::Locomotion::Settings& ls = m_loco->settings();
        m_mannequin->setIntent(li.move * (li.fast ? ls.sprintSpeed : li.slow ? ls.walkSpeed : ls.runSpeed));
        m_mannequin->update(*m_loco, world, m_player, drawFeet, shown, dt);
    }
    updateSkin();
    playSteps(dt);
    if (onHeldCpp && m_heldModel && m_mannequin) {
        const std::optional<glm::vec3> top = heldTop(), head = heldHead();
        if (top && head) onHeldCpp(*top, *head, m_mannequin->heldRaise());
    }
    // Task 133k: what the script carries with the held item goes where the body put it this frame.
    if (m_onHeldRef && m_heldModel) {
        const std::optional<glm::vec3> top = heldTop(), head = heldHead();
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        if (top && head && scripts) {
            const float raise = m_mannequin->heldRaise();
            scripts->vm().callRef(m_onHeldRef, m_onHeldSource, [&](lua_State* L) {
                khy::ScriptVM::pushVec3(L, *top);
                khy::ScriptVM::pushVec3(L, *head);
                lua_pushnumber(L, static_cast<lua_Number>(raise));
                return 3;
            });
        }
    }
}

// sideView() and shake(), over the rig's camera.
void PlayerModule::sideAndShake(const glm::vec3& drawFeet, float dt) {
    khy::Camera& cam = inputPlayer == 0 ? m_app->camera() : m_ownCamera;
    const bool want = m_sideWanted && !firstPerson();
    m_sideWanted = false;
    const float before = m_side;
    m_side = std::clamp(m_side + (want ? dt : -dt) * 3.5f, 0.0f, 1.0f);
    if (m_side > 0.0f) {
        const glm::vec3 f = m_loco->facing();
        glm::vec3 face(f.x, 0.0f, f.z);
        face = glm::length(face) > 1e-4f ? glm::normalize(face) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 right = glm::normalize(glm::cross(face, glm::vec3(0.0f, 1.0f, 0.0f)));
        if (before <= 0.0f) m_sideSign = glm::dot(cam.position - drawFeet, right) < 0.0f ? -1.0f : 1.0f;
        const float s = m_side * m_side * (3.0f - 2.0f * m_side); // smoothstep
        const glm::vec3 eye = m_sideFocus + glm::vec3(0.0f, m_sideLift, 0.0f);
        glm::vec3 out = (right * (m_sideSign * 2.4f) + face * 1.0f + glm::vec3(0.0f, 1.2f, 0.0f)) * m_sideDistance;
        const float len = glm::length(out);
        const auto hit = m_rigid->world().raycast(eye, out / len, len);
        if (hit.hit) out *= std::max(0.25f, (hit.distance - 0.2f) / len);
        cam.position = glm::mix(cam.position, eye + out, s);
        cam.target = glm::mix(cam.target, eye, s);
    }
    if (m_shake > 1e-4f) { // a random nudge each frame, dying away in about 0.5 s
        auto r = [this] {
            m_shakeSeed ^= m_shakeSeed << 13;
            m_shakeSeed ^= m_shakeSeed >> 17;
            m_shakeSeed ^= m_shakeSeed << 5;
            return float(m_shakeSeed >> 8) / 16777216.0f * 2.0f - 1.0f;
        };
        const glm::vec3 nudge(r() * m_shake, r() * m_shake, r() * m_shake);
        cam.position += nudge;
        cam.target += nudge * 0.5f;
        m_shake *= std::exp(-dt * 6.0f);
    }
}

glm::vec3 PlayerModule::feet() const { return m_loco ? m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha()) : spawn; }
bool PlayerModule::moving() const { return groundSpeed() > 0.4f; }
float PlayerModule::groundSpeed() const { return m_loco ? m_loco->groundSpeed() : 0.0f; }

void PlayerModule::stopRiding() {
    if (!m_ride.riding()) return;
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    auto* models = m_app->getModule<khy::ModelModule>();
    const glm::vec3 beside = m_ride.stop(*scripts, *models);
    m_rigid->world().setCharacterKinematic(m_player, false);
    m_loco->teleport(beside);
    m_rigid->world().setCharacterVelocity(m_player, glm::vec3(0.0f));
    if (m_mannequin) m_mannequin->noteTeleport();
}

// Task 122d: low spaces. The ceiling over the feet and a little ahead (where it is going, so it
// ducks before its head gets there) picks standing, a crouch (the crouch walk, a shorter capsule)
// or a crawl on hands and knees (PlayerCrawl.h, a capsule about as tall as the crawling body). It
// stands up again only where the taller capsule fits (RigidWorld::setCharacterHeight says).
void PlayerModule::updatePosture(khy::Locomotion::Input& li, float dt) {
    khy::RigidWorld& world = m_rigid->world();
    // Task G120 (Kees 2026-11-26): the room over the way in, from his four forward rays (head, torso,
    // hips, knees) and up rays (khy/LowGap.h), picks standing, a duck (back and neck bent, the capsule
    // cut to the room), a crouch (ducking further for a lower roof) or a crawl on hands and knees.
    khy::LowGapSettings gap;
    const glm::vec3 feet = world.characterPosition(m_player);
    glm::vec3 ahead = glm::length(li.move) > 0.1f ? glm::normalize(glm::vec3(li.move.x, 0.0f, li.move.z)) : m_loco->facing();
    ahead.y = 0.0f;
    // Task 196b (the 196 PC run: the player ended on hands and knees in the spar): a ceiling is the
    // level's (static or kinematic), never a moving body over you, such as a sparring partner's
    // ragdoll leaning in, a thrown crate or a swinging lamp.
    const auto level = [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) { return m != khy::RigidWorld::Motion::Dynamic; };
    const khy::LowGapProbe probe = khy::probeLowGap(world, feet, ahead, gap, level);
    const float ceiling = probe.room;
    m_ceiling = ceiling;
    const bool onGround = m_loco->state() == khy::Locomotion::State::Ground;
    const khy::LowGapPosture p = onGround ? khy::choosePosture(ceiling, gap, m_crouchToggle) : khy::LowGapPosture::Stand;
    const int want = p == khy::LowGapPosture::Crawl ? 2 : p == khy::LowGapPosture::Crouch ? 1 : 0;
    // Lower at once; up only where the taller capsule fits.
    const float height = khy::postureCapsule(p, ceiling, gap);
    if (want != m_posture || std::abs(height - world.characterHeight(m_player)) > 0.01f) {
        const bool fits = world.setCharacterHeight(m_player, height);
        static const bool postureLog = std::getenv("KHY_POSTURE_LOG") != nullptr;
        if (postureLog && want != m_posture)
            khy::log::get("Player")->info("posture {} -> {} (ceiling {:.2f} m, capsule {:.2f} m, rays head {} torso {} hips {} knees {}, crouch toggle {}): {}", m_posture, want,
                                          ceiling, height, probe.hit[0], probe.hit[1], probe.hit[2], probe.hit[3], m_crouchToggle, fits ? "done" : "no room");
        if (fits) m_posture = want;
    }
    // Task 122e: crawling at 0.42 m/s (was 0.6). With three limbs down at a time a swinging hand
    // covers its step in a quarter of the time the body does: at 0.6 m/s it swung at 3.4 m/s,
    // past a person's limits (2.5); at 0.42 it peaks near 2.3. Adults crawl at about 0.4-0.7 m/s.
    // And no faster while still getting up off the hands and knees (the body walked off at
    // 1.4 m/s at once and the crawling knee swung at 6.7 m/s to keep up).
    const float crawlDrawn = m_mannequin ? m_mannequin->crawl().state().weight : 0.0f;
    li.crouch = li.crouch || m_posture > 0 || crawlDrawn > 0.05f;
    m_loco->settings().crouchSpeed = m_posture == 2 ? 0.42f : 1.4f + (0.42f - 1.4f) * std::clamp(crawlDrawn, 0.0f, 1.0f);
    if (m_posture > 0 || crawlDrawn > 0.05f) li.fast = false;
    const float k = 1.0f - std::exp(-8.0f * std::max(0.0f, dt));
    m_crouchW += ((m_posture == 1 ? 1.0f : 0.0f) - m_crouchW) * k;
    m_crawlW += ((m_posture == 2 ? 1.0f : 0.0f) - m_crawlW) * k;
    // The duck: how high over the floor the head bone may be, metres (the head's top is about 0.2 m over
    // the bone). Down at once with the room, back up eased.
    constexpr float kHeadTop = 0.2f, kOpen = 3.0f;
    const float headRoom = m_posture == 2 ? kOpen : std::min(kOpen, ceiling - gap.margin - kHeadTop);
    m_headShare = headRoom < m_headShare ? headRoom : m_headShare + (headRoom - m_headShare) * k;
    if (m_mannequin) {
        m_mannequin->setPosture(m_posture == 1 ? 1.0f : m_crouchW, m_posture == 2 ? 1.0f : 0.0f);
        m_mannequin->setHeadRoom(m_headShare);
    }
}

void PlayerModule::render(const khy::RenderContext& ctx) {
    if (!m_loco || !m_body || m_parked || m_rig.mode == khy::CameraRig::Mode::FirstPerson) return;
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    const glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0));
    m_body->draw(ctx, t, 0.0f, 0.6f);
}

void PlayerModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    if (!m_loco || !m_body || m_parked) return;
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    m_body->drawShadow(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0)));
}

// Full-body first person (Kees 2026-11-24): the camera at the eyes of the body you see, the
// head folded into the neck so it doesn't fill the view, the eye height steadied against the
// step bob (khy/FirstPersonBody.h). The drawn copy is the skin when there is one, else the mannequin.
void PlayerModule::firstPersonEyes(const glm::vec3& drawFeet, float dt) {
    m_rig.eyePoint.reset();
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (!models || !m_mannequin || !m_mannequin->loaded()) return;
    const bool skinned = m_skin && m_skin->instance && m_skin->rig;
    const khy::ModelModule::InstanceId drawn = skinned ? m_skin->instance : m_mannequin->instance();
    if (!drawn) return;
    if (drawn != m_fpOn) {
        if (m_fpOn) models->setPoseModifier(m_fpOn, nullptr);
        m_fpOn = drawn;
        const khy::ModelData& drawnRig = skinned ? *m_skin->rig : m_mannequin->rig();
        const bool found = m_fp.attach(drawnRig);
        khy::log::get("Player")->info("first person: eyes at bone '{}' of the {}", found ? drawnRig.bones[size_t(m_fp.headBone())].name : std::string("(no head bone)"),
                                      skinned ? "skin" : "mannequin");
        if (found)
            models->setPoseModifier(drawn, [this](std::vector<glm::mat4>& bones, float) {
                m_fp.modify(bones, m_rig.mode == khy::CameraRig::Mode::FirstPerson);
            });
    }
    if (m_rig.mode != khy::CameraRig::Mode::FirstPerson || !m_fp.attached()) {
        m_fp.reset();
        return;
    }
    m_rig.eyePoint = m_fp.eye(models->transform(drawn), drawFeet, m_rig.yaw, m_rig.pitch, dt);
}

// ---------------------------------------------------------------- task 122: skin and gestures

bool PlayerModule::skin(khy::ModelModule::ModelId model) {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (!models || !m_mannequin || !m_mannequin->loaded()) return false;
    if (m_skin && m_skin->instance) {
        if (m_fpOn == m_skin->instance) m_fpOn = 0; // firstPersonEyes moves to the new drawn copy
        models->remove(m_skin->instance);
    }
    m_skin.reset();
    if (!model) return true;
    const khy::ModelData* d = models->model(model);
    if (!d || d->bones.empty()) return false;
    auto s = std::make_unique<Skin>();
    s->model = model;
    s->retarget = khy::PoseRetarget(m_mannequin->rig(), *d, khy::matchBones(m_mannequin->rig(), *d), true);
    // A person needs at least the hips, the spine, the arms and the legs to follow.
    if (!s->retarget.valid() || s->retarget.match().matched < 15) {
        khy::log::get("Player")->warn("player.skin: only {} bones match the mannequin's; keeping the mannequin",
                                      s->retarget.valid() ? s->retarget.match().matched : 0);
        return false;
    }
    s->rig = d;
    s->pins = khy::RetargetPins(m_mannequin->rig(), *d, s->retarget.placement());
    // KHY_SKIN_PINS=0: the plain retarget (to compare).
    if (const char* e = std::getenv("KHY_SKIN_PINS"); e && e[0] == '0') s->pins = khy::RetargetPins{};
    s->instance = models->spawn(model, models->transform(m_mannequin->instance()));
    khy::log::get("Player")->info("player.skin: {} of the mannequin's bones drive the character", s->retarget.match().matched);
    m_skin = std::move(s);
    updateSkin();
    return true;
}

// Footsteps from the mannequin's feet: the ground's material picks the sound (footstep.dirt on sand).
void PlayerModule::playSteps(float dt) {
    if (!m_mannequin || !m_mannequin->loaded()) return;
    auto* audio = m_app->getModule<khy::AudioModule>();
    auto* models = m_app->getModule<khy::ModelModule>();
    if (!audio || !models) return;
    if (!m_steps) {
        m_steps = std::make_unique<Steps>();
        m_steps->bound = m_steps->feet.bind(m_mannequin->rig());
    }
    if (!m_steps->bound) return;
    const std::vector<glm::mat4>* locals = models->boneLocals(m_mannequin->instance());
    const khy::ModelData& rig = m_mannequin->rig();
    if (!locals || locals->size() != rig.bones.size()) return;
    m_stepBones.resize(locals->size());
    for (size_t b = 0; b < locals->size(); ++b) { // parents come first in the bone list
        const int parent = rig.bones[b].parent;
        m_stepBones[b] = parent >= 0 ? m_stepBones[static_cast<size_t>(parent)] * (*locals)[b] : (*locals)[b];
    }
    const bool grounded = m_loco->state() == khy::Locomotion::State::Ground;
    m_steps->feet.update(m_stepBones, models->transform(m_mannequin->instance()), m_rigid->world(), audio, m_loco->groundSpeed(), grounded, dt);
}

// After the mannequin is posed: the skin takes its pose and its place, the mannequin hides.
void PlayerModule::updateSkin() {
    if (!m_skin || !m_skin->instance || !m_mannequin) return;
    auto* models = m_app->getModule<khy::ModelModule>();
    const khy::ModelModule::InstanceId body = m_mannequin->instance();
    std::vector<glm::mat4>* from = models->boneLocals(body);
    std::vector<glm::mat4>* to = models->boneLocals(m_skin->instance);
    if (!from || !to) return;
    m_skin->retarget.apply(*from, *to);
    // Other proportions put the same turns' hands and feet elsewhere: a foot
    // the mannequin holds still slid on the character, a hand on a handle
    // went into the lantern (task 122b). The ends go where the mannequin's are.
    if (m_skin->pins.valid() && m_skin->rig) m_skin->pins.apply(m_mannequin->rig(), *from, *m_skin->rig, *to);
    const bool shown = true; // first person too (firstPersonEyes folds the head away)
    models->setTransform(m_skin->instance, models->transform(body) * m_skin->retarget.placement());
    models->setVisible(m_skin->instance, shown);
    models->setVisible(body, false);
}

// player.reach, player.pickUp, player.look, player.gestures, player.gesture, player.skin.
void PlayerModule::registerGesturesLua() {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    auto noBody = [](lua_State* L) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "the player has no animated body (assets/animations missing)");
        return 2;
    };
    // player.hand("left"|"right") -> Vec: where that hand was drawn last frame (world), or nil (task 122g:
    // a thrown stone sits in the hand and leaves from it).
    vm.registerFunction("player", "hand", [this](lua_State* L) {
        const char* side = luaL_optstring(L, 1, "right");
        const std::optional<glm::vec3> at = m_mannequin ? m_mannequin->gestures().drawnHand(std::string(side) == "left" ? 0 : 1) : std::nullopt;
        if (!at) {
            lua_pushnil(L);
            return 1;
        }
        khy::ScriptVM::pushVec3(L, *at);
        return 1;
    });
    // player.seeThrough([on [, share [, layers [, outside]]]]) -> on, share, layers, outside: the camera's see-through
    // (khy::CameraRig::Settings::seeThrough, off unless the game turns it on): what is on `layers` (physics.layer("Walls"),
    // a mask) between the camera and you is hidden in a circle round you, `share` of the screen (0..1, 0.8 to start
    // with); outside it the rest of the wall in the way is `outside` see-through (0..1, 0.5). Nothing else is, and
    // characters and what they hold never are.
    vm.registerFunction("player", "seeThrough", [this](lua_State* L) {
        if (lua_isboolean(L, 1)) m_rig.settings.seeThrough = lua_toboolean(L, 1) != 0;
        if (lua_isnumber(L, 2)) m_rig.settings.cutoutScreenShare = std::clamp(float(lua_tonumber(L, 2)), 0.0f, 1.0f);
        if (lua_isnumber(L, 3)) m_rig.settings.seeThroughLayers = uint32_t(std::clamp(lua_tonumber(L, 3), 0.0, 4294967295.0));
        if (lua_isnumber(L, 4)) m_rig.settings.cutoutOutside = std::clamp(float(lua_tonumber(L, 4)), 0.0f, 1.0f);
        lua_pushboolean(L, m_rig.settings.seeThrough ? 1 : 0);
        lua_pushnumber(L, static_cast<lua_Number>(m_rig.settings.cutoutScreenShare));
        lua_pushinteger(L, lua_Integer(m_rig.settings.seeThroughLayers));
        lua_pushnumber(L, static_cast<lua_Number>(m_rig.settings.cutoutOutside));
        return 4;
    });
    // player.view([name [, pitch]]) -> "first" | "third": the camera as the V key leaves it.
    // "first" is the full-body first person (khy/FirstPersonBody.h): look down and you see
    // your body. `pitch` (degrees, minus = down) turns the view up or down too.
    vm.registerFunction("player", "view", [this](lua_State* L) {
        if (lua_isstring(L, 1)) {
            const std::string v = lua_tostring(L, 1);
            if (v != "first" && v != "third") return luaL_error(L, "player.view: \"first\" or \"third\", not '%s'", v.c_str());
            m_rig.mode = v == "first" ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
        }
        if (lua_isnumber(L, 2)) m_rig.pitch = std::clamp(float(lua_tonumber(L, 2)), m_rig.settings.pitchMin, m_rig.settings.pitchMax);
        lua_pushstring(L, m_rig.mode == khy::CameraRig::Mode::FirstPerson ? "first" : "third");
        return 1;
    });
    // player.looking() -> seconds since the player last turned the camera (mouse or stick; huge before the first turn).
    vm.registerFunction("player", "looking", [this](lua_State* L) {
        lua_pushnumber(L, static_cast<lua_Number>(std::min(m_sinceLook, 1e6f)));
        return 1;
    });
    // player.reach(pos [, {hand = "left"|"right", hold = 0.6}]) -> true: a hand goes out to pos and back.
    vm.registerFunction("player", "reach", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        const glm::vec3 at = khy::ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return luaL_error(L, "player.reach: pos must be a Vec");
        int hand = -1;
        float holdFor = 0.6f;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "hand");
            if (const char* h = lua_tostring(L, -1)) hand = std::string(h) == "left" ? 0 : (std::string(h) == "right" ? 1 : -1);
            lua_pop(L, 1);
            holdFor = khy::ScriptVM::fieldNumber(L, 2, "hold", holdFor);
        }
        lua_pushboolean(L, m_mannequin->gestures().reach(at, hand, std::isfinite(holdFor) ? holdFor : 0.6f));
        return 1;
    });
    // player.pickUp(pos, {instance = id, model = id, grip = 0.25, radius = 0.02, low = false}) -> true: bends down, the
    // hand takes it (the instance goes from the world; with model he carries it, player.hold), stands up.
    vm.registerFunction("player", "pickUp", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        const glm::vec3 at = khy::ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return luaL_error(L, "player.pickUp: pos must be a Vec");
        khy::ModelModule::InstanceId instance = 0;
        khy::ModelModule::ModelId model = 0;
        float grip = 0.25f, radius = 0.02f;
        bool low = false;
        std::optional<glm::mat4> grabFrame;
        if (lua_istable(L, 2)) {
            low = khy::ScriptVM::fieldBool(L, 2, "low", false);
            m_mannequin->setHeldWeight(khy::ScriptVM::fieldNumber(L, 2, "kg", 1.5f)); // bug 218-34
            instance = static_cast<khy::ModelModule::InstanceId>(khy::ScriptVM::fieldNumber(L, 2, "instance", 0.0f));
            model = static_cast<khy::ModelModule::ModelId>(khy::ScriptVM::fieldNumber(L, 2, "model", 0.0f));
            lua_getfield(L, 2, "grip");
            const bool gripGiven = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (!gripGiven && model) gripFromInteractions(m_app, model, grip, radius, &grabFrame); // the editor's grab point (task 158-6)
            grip = khy::ScriptVM::fieldNumber(L, 2, "grip", grip);
            radius = khy::ScriptVM::fieldNumber(L, 2, "radius", radius);
        }
        // Task 122b: with the instance and its model known, the hand goes to
        // the grip (the handle: `grip` of its height), turned to hold it, and
        // stays out of the rest of it (its bounds below the handle).
        auto* models = m_app->getModule<khy::ModelModule>();
        // The grip on the carried part (a wall torch without its bracket, task 133k): the same
        // handle the hand holds once it has it.
        const khy::ModelData* d = models && model ? models->model(carriedModel(model)) : nullptr;
        std::optional<Gestures::Grab> grab;
        if (d && instance) {
            const glm::mat4 itemWorld = models->transform(instance);
            const glm::mat4 g = grabFrame ? *grabFrame : gripOf(*d, grip);
            if (const std::optional<glm::mat4> hand = m_mannequin->handToTake(g, radius, itemWorld)) {
                Gestures::Grab take;
                take.hand = glm::vec3((*hand)[3]);
                glm::mat3 r(*hand);
                for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
                take.rotation = glm::normalize(glm::quat_cast(r));
                // The body: the bounds up to a hand's width under the grip.
                const glm::vec3 lo = d->boundsMin, hi = d->boundsMax;
                const float top = std::max(lo.y + 0.02f, std::min(hi.y, g[3].y - std::max(0.05f, radius * 3.0f)));
                const glm::vec3 centre((lo.x + hi.x) * 0.5f, (lo.y + top) * 0.5f, (lo.z + hi.z) * 0.5f);
                const glm::vec3 half((hi.x - lo.x) * 0.5f, (top - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f);
                glm::mat4 box = itemWorld * glm::translate(glm::mat4(1.0f), centre);
                glm::vec3 scale(glm::length(glm::vec3(box[0])), glm::length(glm::vec3(box[1])), glm::length(glm::vec3(box[2])));
                for (int k = 0; k < 3; ++k)
                    if (scale[k] > 1e-6f) box[k] /= scale[k];
                take.box = box;
                take.boxHalf = half * scale;
                grab = take;
                m_mannequin->watchPick(box, take.boxHalf);
            }
        }
        auto onGrab = [this, instance, model, grip, radius, low, grabFrame](const glm::vec3& hand) {
            auto* mm = m_app->getModule<khy::ModelModule>();
            std::optional<glm::mat4> frame;
            if (mm && instance) {
                frame = mm->transform(instance); // where it stood: it turns from there in the hand
                mm->remove(instance);
            }
            m_mannequin->watchPick(std::nullopt, glm::vec3(0.0f));
            m_grabFrame = grabFrame;
            if (model) hold(model, grip, radius, hand, low, frame);
        };
        const bool ok = grab ? m_mannequin->gestures().pickUp(at, *grab, onGrab) : m_mannequin->gestures().pickUp(at, onGrab);
        lua_pushboolean(L, ok);
        return 1;
    });
    // player.strike(clip or {clips...}, {rate = 1, mirror = false, hitAt}) -> true: a swing on the arms (task 175,
    // combat.started gives the clip, rate and mirror). The first name that is a clip plays; false if none is.
    // hitAt (seconds, task 175b): the clip's rate is set so the weapon hand is fastest then (pass combat's
    // windup + active / 2 and the blade is in the target while combat tests the hit); rate is the fallback.
    vm.registerFunction("player", "strike", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        std::vector<std::string> names;
        if (lua_istable(L, 1)) {
            const lua_Integer n = luaL_len(L, 1);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 1, i);
                if (const char* c = lua_tostring(L, -1)) names.emplace_back(c);
                lua_pop(L, 1);
            }
        } else {
            names.emplace_back(luaL_checkstring(L, 1));
        }
        float rate = 1.0f;
        bool mirror = false;
        float hitAt = 0.0f;
        std::vector<std::string> mask; // mask = {"clavicle_r"}: only those bones (and under them) take the clip
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "mask");
            if (lua_istable(L, -1))
                for (lua_Integer i = 1; i <= luaL_len(L, -1); ++i) {
                    lua_rawgeti(L, -1, i);
                    if (const char* b = lua_tostring(L, -1)) mask.emplace_back(b);
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
            rate = khy::ScriptVM::fieldNumber(L, 2, "rate", rate);
            mirror = khy::ScriptVM::fieldBool(L, 2, "mirror", false);
            hitAt = khy::ScriptVM::fieldNumber(L, 2, "hitAt", 0.0f);
        }
        if (!std::isfinite(rate) || rate <= 0.0f) return luaL_error(L, "player.strike: rate must be above 0");
        if (!std::isfinite(hitAt) || hitAt < 0.0f) return luaL_error(L, "player.strike: hitAt must be 0 or more seconds");
        lua_pushboolean(L, strike(names, rate, mirror, hitAt, mask) ? 1 : 0);
        return 1;
    });
    // player.endStrike(): the swing stops and the arms go back to the walk (a feint, a hit taken).
    vm.registerFunction("player", "endStrike", [this](lua_State*) {
        if (m_mannequin) m_mannequin->endStrike(0.1f);
        return 0;
    });
    // player.rebound(amount 0..1, seconds ~0.12): a hard hit bounces the swing or strike back that share of its wind-up,
    // easing out, then to rest (PlayerBody::rebound). Call it at the hit, per material (concrete 0.35, steel 0.45).
    vm.registerFunction("player", "rebound", [this](lua_State* L) {
        if (m_mannequin) m_mannequin->rebound(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_optnumber(L, 2, 0.12)));
        return 0;
    });
    // player.superpower(seconds): no human speed limits on the body for that long (a dash, a blink; task 122b).
    vm.registerFunction("player", "superpower", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        const float s = static_cast<float>(luaL_optnumber(L, 1, 0.5));
        if (std::isfinite(s) && s > 0.0f) m_mannequin->limits().unlimited(std::min(s, 60.0f));
        return 0;
    });
    // player.look(pos): the head turns to it; player.look(nil) stops.
    vm.registerFunction("player", "look", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        if (lua_isnoneornil(L, 1)) m_mannequin->gestures().look(std::nullopt);
        else m_mannequin->gestures().look(khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f)));
        return 0;
    });
    // player.gestures{reach = true, squeeze = true, balance = true, slope = true, wallTouch = true, look = true,
    //                 pickUp = true, squeezeTurn = 62, slopeLean = 0.5, balanceArms = 1, balanceSway = 1, wallTouchReach = 0.62}
    vm.registerFunction("player", "gestures", [this](lua_State* L) {
        if (!m_mannequin || !lua_istable(L, 1)) return 0;
        Gestures::Settings& g = m_mannequin->gestures().settings();
        auto flag = [L](const char* name, bool& v) {
            lua_getfield(L, 1, name);
            if (!lua_isnil(L, -1)) v = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        };
        auto number = [L](const char* name, float& v, float lo, float hi) {
            const float n = khy::ScriptVM::fieldNumber(L, 1, name, v);
            if (std::isfinite(n)) v = std::clamp(n, lo, hi);
        };
        flag("reach", g.reach);
        flag("pickUp", g.pickUp);
        flag("squeeze", g.squeeze);
        flag("balance", g.balance);
        flag("slope", g.slope);
        flag("wallTouch", g.wallTouch);
        flag("look", g.look);
        number("squeezeTurn", g.squeezeTurn, 0.0f, 90.0f);
        number("slopeLean", g.slopeLean, 0.0f, 2.0f);
        number("balanceArms", g.balanceArms, 0.0f, 1.0f);
        number("balanceSway", g.balanceSway, 0.0f, 3.0f);
        number("wallTouchReach", g.wallTouchReach, 0.3f, 1.2f);
        number("lookWeight", g.lookWeight, 0.0f, 1.0f);
        return 0;
    });
    // player.gesture() -> {squeeze, balance, slope, lean, reach, crouch, picking, touchLeft, touchRight} (0..1, degrees).
    vm.registerFunction("player", "gesture", [this](lua_State* L) {
        if (!m_mannequin) {
            lua_pushnil(L);
            return 1;
        }
        const Gestures::State& g = m_mannequin->gestures().state();
        lua_createtable(L, 0, 9);
        auto set = [L](const char* k, double v) {
            lua_pushnumber(L, v);
            lua_setfield(L, -2, k);
        };
        set("squeeze", g.squeeze);
        set("balance", g.balance);
        set("slope", g.slope);
        set("lean", g.lean);
        set("reach", g.reach);
        set("crouch", g.crouch);
        set("touchLeft", g.wallTouch[0]);
        set("touchRight", g.wallTouch[1]);
        // Task 122d: 0 standing, 1 crouching, 2 crawling; how much the crawl owns the body; the ceiling over the feet.
        set("posture", m_posture);
        set("crawl", m_mannequin->crawl().state().weight);
        set("ceiling", m_ceiling);
        set("clearance", m_mannequin->crawl().state().clearance);
        // ... and the gaze: how much it owns the head, how far (degrees) the view is off what the action is for.
        set("gaze", m_mannequin->gaze().weight());
        set("gazeOff", m_mannequin->gaze().error());
        lua_pushboolean(L, g.picking);
        lua_setfield(L, -2, "picking");
        return 1;
    });
    // player.skin(model): that character (models.load("SK_Character_...")) instead of the mannequin; nil goes back.
    vm.registerFunction("player", "skin", [this](lua_State* L) {
        const auto model = lua_isnoneornil(L, 1) ? khy::ModelModule::ModelId(0) : static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1));
        lua_pushboolean(L, skin(model));
        return 1;
    });
}

} // namespace starter
