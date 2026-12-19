#pragma once

// What sv_ scripts spawn, as NetModule spawn descriptions
// (docs/SCRIPTING.md "Multiplayer"): ScriptModule's host side encodes,
// its client side decodes and builds. Pure serialization (no Lua, no
// physics), so tests/test_net.cpp round-trips and fuzzes it.

#include "khy/Material.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace khy::script_net {

// Lua net.send messages ride game events of this kind: name \0 value
// (ScriptVM::encodeValue). NetModule::kScriptEventKind, and khy_server's
// scripts role (khy/server/ServerScripts.h), use the same.
constexpr uint16_t kScriptEvent = 0x4C00;

// NetModule spawn kinds, next to it.
constexpr uint16_t kSpawnBody = 0x4C01;          // physics.box / physics.sphere
constexpr uint16_t kSpawnBreakableBox = 0x4C02;  // breakable.box
constexpr uint16_t kSpawnBall = 0x4C03;          // breakable.ball (transient: a throw)
constexpr uint16_t kSpawnRigidBox = 0x4C06;      // breakable.box without FEMFX (rigid pieces on Jolt)

// Lua net.call (khy/ScriptCalls.h): a call to the server and its answer
// to the one player that made it. Game events, like kScriptEvent.
constexpr uint16_t kScriptCall = 0x4C04;
constexpr uint16_t kScriptReply = 0x4C05;

// A body a script spawns (physics.box, sphere, capsule, wedge, hull): its look and its shape.
struct BodySpawn {
    // How it's drawn; it collides the same whatever it looks like.
    enum Look : uint8_t { Solid = 0, Glass = 1, Hidden = 2 };
    // Its shape (task G42). A wedge is a Hull with six corners (khy/ScriptBodySpawn.h wedgePoints).
    enum class Shape : uint8_t { Box = 0, Sphere = 1, Capsule = 2, Hull = 3 };
    static constexpr size_t kMaxHullPoints = 64;
    Shape shape = Shape::Box;
    bool isStatic = false;
    glm::vec3 position{0.0f}, velocity{0.0f};
    glm::vec3 halfExtents{0.25f};   // Box
    float radius = 0.25f;           // Sphere, Capsule
    float halfHeight = 0.25f;       // Capsule: half its straight part, along the body's up
    std::vector<glm::vec3> points;  // Hull: its corners around the body's centre (4 .. kMaxHullPoints)
    float density = 500.0f, friction = 0.6f, restitution = 0.1f;
    uint32_t material = 0;
    glm::vec3 color{0.8f};
    uint8_t look = Solid;
    float cloudy = 0.0f; // glass: 0 clear .. 1 milky
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // how it is turned (yaw, pitch and roll, or a quaternion from Lua)
    // Collision layers as bit masks (RigidWorld::BodyDesc::layers, collidesWith; game.json "collisionLayers"):
    // sent as bits, so every player's copy touches the same things.
    uint32_t layers = 1u, collidesWith = ~0u;
    // physics.box fadeGroup (G433c): met by the camera fade, the whole group fades. How it is drawn here: not sent.
    uint32_t fadeGroup = 0;
};

// A box that breaks, from a server script.
struct BreakableBoxSpawn {
    glm::ivec3 cells{1};
    glm::vec3 size{1.0f}, position{0.0f}, velocity{0.0f};
    Material material;
    int pattern = 0;       // khy::FracturePattern
    float chunk = 0.3f;
    float armSeconds = 3.0f;
    uint32_t seed = 0;     // the host's fracture seed: the same pieces everywhere
};

// breakable.box in a game without FEMFX (khy::ScriptBreakables): cut the
// same way from the same size, pattern, piece size and seed, so the host's
// broken bonds are the same pieces on the client.
struct RigidBoxSpawn {
    glm::vec3 size{1.0f}, position{0.0f}, velocity{0.0f};
    uint8_t look = 0;      // ScriptBreakables' material: stone, glass, wood, ice, iron
    int pattern = 0;       // khy::FracturePattern
    float chunk = 0.3f;
    float armSeconds = 3.0f;
    float strength = 400.0f;
    uint32_t seed = 1;
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f }; // turned furniture (KD's rooms.fit)
};

// A ball a server script spawns.
struct BallSpawn {
    float radius = 0.15f;
    glm::vec3 position{0.0f}, velocity{0.0f};
    Material material;
};

// Turns a BodySpawn into bytes.
std::vector<uint8_t> encode(const BodySpawn& b);
// Turns a BreakableBoxSpawn into bytes.
std::vector<uint8_t> encode(const BreakableBoxSpawn& b);
// Turns a BallSpawn into bytes.
std::vector<uint8_t> encode(const BallSpawn& b);
// Turns a RigidBoxSpawn into bytes.
std::vector<uint8_t> encode(const RigidBoxSpawn& b);
// nullopt: malformed, out of range or not finite (it came off the network).
[[nodiscard]] std::optional<BodySpawn> decodeBody(const std::vector<uint8_t>& data);
[[nodiscard]] std::optional<BreakableBoxSpawn> decodeBreakableBox(const std::vector<uint8_t>& data); // same checks
[[nodiscard]] std::optional<BallSpawn> decodeBall(const std::vector<uint8_t>& data); // same checks
[[nodiscard]] std::optional<RigidBoxSpawn> decodeRigidBox(const std::vector<uint8_t>& data); // same checks

} // namespace khy::script_net
