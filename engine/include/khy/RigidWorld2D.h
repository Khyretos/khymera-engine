#pragma once

#include "khy/TwoD.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace khy {

// 2D rigid bodies for the 2D toolkit (ENG-F19, docs/TWO_D.md "Rigid
// bodies"): crates that tumble, balls that roll, seesaws, ropes, wheels,
// all on Box2D v3.2 (MIT). The world collides with the tilemaps (slopes and
// one-way platforms too) and with the kinematic characters of a
// khy::World2D: characters stand on, ride and push rigid bodies, and rigid
// bodies land on characters. Stepped on the engine's fixed tick, single-
// threaded, so it replays exactly (docs/DETERMINISM.md). Bodies are named by
// ids of our own (never 0), units are world units, angles radians
// counter-clockwise, y up. Without Box2D's types in this header.
class RigidWorld2D {
public:
    RigidWorld2D();
    ~RigidWorld2D();
    RigidWorld2D(const RigidWorld2D&) = delete;
    RigidWorld2D& operator=(const RigidWorld2D&) = delete;

    // How a 2D body moves: pushed by physics, fixed in place, or driven by code.
    enum class Kind : uint8_t { Dynamic, Static, Kinematic };
    // What a 2D body is made of: its kind, position and angle.
    struct BodyDef {
        Kind kind = Kind::Dynamic;
        glm::vec2 position{0.0f};
        float angle = 0.0f;
        glm::vec2 velocity{0.0f};
        float spin = 0.0f; // radians per second
        float gravityScale = 1.0f;
        float linearDamping = 0.0f, angularDamping = 0.0f;
        bool fixedRotation = false;
        bool bullet = false; // small and fast: never passes through other dynamic bodies
        int id = 0;          // the id to give it (unused and > 0), or 0: the next free one
    };
    // One shape of a 2D body: box, circle, capsule or polygon, with its size and material.
    struct ShapeDef {
        // The shapes a 2D body can have.
        enum class Type : uint8_t { Box, Circle, Capsule, Polygon };
        Type type = Type::Box;
        glm::vec2 size{1.0f};           // box: width, height; capsule: width (end to end), height (thickness)
        float radius = 0.5f;            // circle
        std::vector<glm::vec2> points;  // polygon: 3 to 8 points around the body's origin (their convex hull)
        glm::vec2 offset{0.0f};         // from the body's origin
        float angle = 0.0f;             // box: turned on the body
        float density = 1.0f;           // mass per square unit
        float friction = 0.6f, restitution = 0.0f;
        bool sensor = false;            // overlaps reported, nothing collides
    };

    // A body with its first shape; 0 when the shape can't be made (a polygon
    // of fewer than 3 distinct points). More shapes with addShape.
    int add(const BodyDef& body, const ShapeDef& shape);
    bool addShape(int id, const ShapeDef& shape); // one more shape on body `id`; false when the body or the shape can't be made
    void remove(int id);                          // the body and every joint on it
    bool exists(int id) const;                    // the body is still in the world
    size_t count() const;                         // how many bodies there are
    std::vector<int> ids() const; // in the order they were made

    // Where the body is.
    glm::vec2 position(int id) const;
    // The body's angle.
    float angle(int id) const;
    // How fast and which way it moves.
    glm::vec2 velocity(int id) const;
    // How fast it turns.
    float spin(int id) const;
    // Its mass.
    float mass(int id) const;
    // Its kind: dynamic, static or kinematic.
    Kind kind(int id) const;
    // True when the body is awake (not resting).
    bool awake(int id) const;
    // Puts the body somewhere at an angle.
    void setTransform(int id, const glm::vec2& position, float angle);
    // Sets how fast it moves.
    void setVelocity(int id, const glm::vec2& velocity);
    // Sets how fast it turns.
    void setSpin(int id, float spin);
    // A kinematic body (a moving platform, a lift) to reach this place and angle by the next step.
    void moveTo(int id, const glm::vec2& position, float angle, float dt);
    // At its centre of mass, or at a world point (which also turns it).
    void impulse(int id, const glm::vec2& impulse);
    void impulseAt(int id, const glm::vec2& impulse, const glm::vec2& point); // a kick at a world point: it also turns the body
    void force(int id, const glm::vec2& force);                               // a push at the centre of mass for this step
    void forceAt(int id, const glm::vec2& force, const glm::vec2& point);     // a push at a world point for this step
    void torque(int id, float torque);                                        // a turning push for this step
    void angularImpulse(int id, float impulse);                               // a turning kick, at once

    // Joints between two bodies (or a body and the world: 0).
    enum class JointType : uint8_t { Hinge, Distance, Weld, Slider, Wheel };
    // What joint() makes: the type, the two bodies, where they meet, and its limit, motor and spring.
    struct JointDef {
        JointType type = JointType::Hinge;
        int a = 0, b = 0;
        glm::vec2 anchor{0.0f};  // world point (both bodies' for a hinge, weld, slider, wheel; a's end of a distance joint)
        glm::vec2 anchorB{0.0f}; // world point: b's end of a distance joint
        glm::vec2 axis{1.0f, 0.0f}; // slider and wheel: the direction it moves along (wheel: its suspension)
        bool collide = false;    // the two bodies still collide with each other
        bool limit = false;
        float lower = 0.0f, upper = 0.0f; // hinge: angles; slider: distances; distance: min and max length
        bool motor = false;
        float motorSpeed = 0.0f, maxMotor = 0.0f; // radians or units per second; torque or force
        float hertz = 0.0f, damping = 0.0f;       // a spring (distance, weld, wheel); 0 hertz = stiff
        float length = -1.0f;                     // distance: rest length (-1: as placed)
    };
    int joint(const JointDef& def); // 0 when a body is missing
    void removeJoint(int id);         // the joint goes; the bodies stay
    bool jointExists(int id) const;   // the joint is still there (removing a body removes its joints)
    void setMotor(int id, float speed, float maxMotor = -1.0f); // turns the motor on at `speed`; maxMotor < 0 keeps its strength
    float jointAngle(int id) const;  // hinge
    float jointSpeed(int id) const;  // hinge: radians per second; slider: units per second

    // What collides that isn't a rigid body: every solid tilemap (rebuilt
    // when one changes) and the World2D characters (kinematic boxes here).
    void setTiles(std::span<const Tilemap* const> maps);
    void syncCharacters(const World2D& characters, float dt); // the World2D's solid characters as kinematic boxes, moved to where they went
    // Characters blocked by or standing on dynamic bodies push and weigh on
    // them (World2D::pushes after its step). `strength` scales the push.
    void applyPushes(const std::vector<World2D::Push>& pushes);
    // The rigid bodies as World2D obstacles (convex outlines in the world, with
    // their velocity), for characters to collide with; call before stepping World2D.
    void obstacles(std::vector<World2D::Obstacle>& out) const;

    // The gravity.
    glm::vec2 gravity() const;
    // Sets the gravity.
    void setGravity(const glm::vec2& g);
    // Moves the world forward by dt seconds, in sub-steps.
    void step(float dt, int subSteps = 4);

    // Since the last step: bodies that started touching (with how hard, along
    // the contact normal) and bodies entering a sensor. 0 = a tile, -n =
    // World2D character n.
    struct Contact { int a = 0, b = 0; glm::vec2 point{0.0f}, normal{0.0f}; float speed = 0.0f; };
    const std::vector<Contact>& contacts() const { return m_contacts; } // the touches that began in the last step
    // A body that came into (begin) or left a sensor shape's body in the last step.
    struct SensorHit { int sensor = 0, visitor = 0; bool begin = true; };
    const std::vector<SensorHit>& sensorHits() const { return m_sensorHits; } // the last step's sensor entries and exits

    // The first rigid body or tile along a ray; false when nothing.
    struct RayHit { glm::vec2 point{0.0f}, normal{0.0f}; int body = 0; float fraction = 0.0f; };
    bool raycast(const glm::vec2& from, const glm::vec2& to, RayHit& hit, bool includeCharacters = false) const; // includeCharacters: the World2D characters too
    // Every rigid body overlapping a point.
    std::vector<int> at(const glm::vec2& point) const;

    // A body's outlines as drawn or debugged: convex polygons in the world
    // (circles and capsules as 16-sided ones). For tests and the overlay.
    std::vector<std::vector<glm::vec2>> outlines(int id) const;

    // Positions, angles and velocities of every body, bit for bit (replays).
    uint64_t stateHash() const;
    // Box2D solves contacts 8 at a time where the CPU has AVX2 and 4 at a time elsewhere
    // (chosen when the program starts), and promises the same result either way. This makes
    // this world use 4 even with AVX2, so a test can hold it to that promise on one machine.
    void forceNarrowSolver(bool on);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
    std::vector<Contact> m_contacts;
    std::vector<SensorHit> m_sensorHits;
};

} // namespace khy
