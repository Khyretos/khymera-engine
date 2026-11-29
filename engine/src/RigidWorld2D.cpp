// Credit: see khy/RigidWorld2D.h.
#include "khy/RigidWorld2D.h"

#include "khy/Hash.h"

#include <box2d/box2d.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>

namespace khy {

namespace {

// Collision categories: rigid bodies, tiles, characters (World2D boxes).
constexpr uint64_t kBodies = 1, kTiles = 2, kCharacters = 4;
// A tile shape's user data: one-way platforms are marked so.
int kOneWayMark = 1;

b2Vec2 v(const glm::vec2& p) { return b2Vec2{ p.x, p.y }; }

// Box2D stops the program on a NaN or infinity it is given: scripts' numbers are checked first.
bool ok(float f) { return std::isfinite(f); }
bool ok(const glm::vec2& p) { return std::isfinite(p.x) && std::isfinite(p.y); }
glm::vec2 g(const b2Vec2& p) { return glm::vec2(p.x, p.y); }

// Our id from a body's user data: n > 0 a rigid body, -n character n, 0 tiles or the ground.
int idOf(b2BodyId body) { return int(reinterpret_cast<intptr_t>(b2Body_GetUserData(body))); }
int idOfShape(b2ShapeId shape) { return idOf(b2Shape_GetBody(shape)); }

// One-way tiles: only things coming down onto them from above touch them.
bool oneWayTouches(b2ShapeId a, b2ShapeId b, b2Vec2 normal) {
    const bool aOneWay = b2Shape_GetUserData(a) == &kOneWayMark, bOneWay = b2Shape_GetUserData(b) == &kOneWayMark;
    if (!aOneWay && !bOneWay) return true;
    // Box2D's normal points from A to B: make it point from the platform up to the other.
    const b2Vec2 n = aOneWay ? normal : b2Vec2{ -normal.x, -normal.y };
    if (n.y < 0.7f) return false;
    const b2BodyId other = b2Shape_GetBody(aOneWay ? b : a);
    return b2Body_GetLinearVelocity(other).y <= 0.5f; // still rising through it: not yet
}
// Box2D asks twice since v3.2: for the contact it is about to solve (no points = no contact
// this step), and for a fast body it would otherwise stop at the first thing in its way.
void preSolve(b2ShapeId a, b2ShapeId b, b2Manifold* manifold, void*) {
    if (!oneWayTouches(a, b, manifold->normal)) manifold->pointCount = 0;
}
bool preContinuous(b2ShapeId a, b2ShapeId b, b2Pos, b2Vec2 normal, void*) { return oneWayTouches(a, b, normal); }

// Joints since Box2D v3.2: each body carries a frame (a point and a direction) and the joint
// works between the two frames. Ours are given in the world: the same world point and the same
// world direction on both bodies, so every joint reads zero as it was made.
b2Transform frameOn(b2BodyId body, const b2Vec2& worldPoint, const b2Rot& worldDirection) {
    return b2Transform{ b2Body_GetLocalPoint(body, worldPoint), b2InvMulRot(b2Body_GetRotation(body), worldDirection) };
}

std::vector<glm::vec2> roundOutline(const glm::vec2& c1, const glm::vec2& c2, float r) {
    // A circle (c1 == c2) or a capsule as a convex polygon of 16 points.
    std::vector<glm::vec2> out;
    const glm::vec2 axis = c2 - c1;
    const float base = glm::length(axis) > 1e-6f ? std::atan2(axis.y, axis.x) : 0.0f;
    const float pi = 3.14159265358979f;
    for (int i = 0; i < 16; ++i) {
        const bool second = i < 8;
        const float a = base - pi * 0.5f + pi * float(second ? i : i - 8) / 7.0f + (second ? 0.0f : pi);
        out.push_back((second ? c2 : c1) + r * glm::vec2(std::cos(a), std::sin(a)));
    }
    if (glm::length(axis) <= 1e-6f) { // a circle: evenly spaced
        out.clear();
        for (int i = 0; i < 16; ++i) out.push_back(c1 + r * glm::vec2(std::cos(2.0f * pi * float(i) / 16.0f), std::sin(2.0f * pi * float(i) / 16.0f)));
    }
    return out;
}

std::vector<glm::vec2> shapeOutline(b2ShapeId s) {
    const b2BodyId body = b2Shape_GetBody(s);
    const b2Transform xf = b2Body_GetTransform(body);
    std::vector<glm::vec2> out;
    switch (b2Shape_GetType(s)) {
    case b2_polygonShape: {
        const b2Polygon p = b2Shape_GetPolygon(s);
        for (int i = 0; i < p.count; ++i) out.push_back(g(b2TransformPoint(xf, p.vertices[i])));
        break;
    }
    case b2_circleShape: {
        const b2Circle c = b2Shape_GetCircle(s);
        const glm::vec2 centre = g(b2TransformPoint(xf, c.center));
        out = roundOutline(centre, centre, c.radius);
        break;
    }
    case b2_capsuleShape: {
        const b2Capsule c = b2Shape_GetCapsule(s);
        out = roundOutline(g(b2TransformPoint(xf, c.center1)), g(b2TransformPoint(xf, c.center2)), c.radius);
        break;
    }
    default:
        break;
    }
    return out;
}

} // namespace

struct RigidWorld2D::Impl {
    b2WorldId world = b2_nullWorldId;
    b2BodyId ground = b2_nullBodyId; // joints to "the world"
    struct Body {
        int id = 0;
        b2BodyId body = b2_nullBodyId;
    };
    std::vector<Body> bodies; // in the order they were made
    int next = 1;
    struct Joint {
        int id = 0;
        b2JointId joint = b2_nullJointId;
        JointType type = JointType::Hinge;
    };
    std::vector<Joint> joints;
    int nextJoint = 1;
    b2BodyId tiles = b2_nullBodyId;
    std::vector<std::pair<const Tilemap*, uint32_t>> tileState;
    struct Character {
        int id = 0;
        b2BodyId body = b2_nullBodyId;
        glm::vec2 half{0.0f};
    };
    std::vector<Character> characters;

    b2BodyId find(int id) const {
        for (const Body& b : bodies)
            if (b.id == id) return b.body;
        return b2_nullBodyId;
    }
    b2BodyId bodyOrGround(int id) const { return id == 0 ? ground : find(id); }
    const Joint* joint(int id) const {
        for (const Joint& j : joints)
            if (j.id == id) return &j;
        return nullptr;
    }
};

RigidWorld2D::RigidWorld2D() : m(std::make_unique<Impl>()) {
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = b2Vec2{ 0.0f, -30.0f }; // the same as World2D's: platformer gravity, world units
    def.workerCount = 1;                  // one thread: the same steps everywhere
    m->world = b2CreateWorld(&def);
    b2World_SetPreSolveCallback(m->world, preSolve, preContinuous, nullptr);
    b2BodyDef ground = b2DefaultBodyDef();
    m->ground = b2CreateBody(m->world, &ground);
}

void RigidWorld2D::forceNarrowSolver(bool on) { b2World_EnableSSE2Fallback(m->world, on); }

RigidWorld2D::~RigidWorld2D() {
    if (b2World_IsValid(m->world)) b2DestroyWorld(m->world);
}

namespace {

bool makeShape(b2BodyId body, const RigidWorld2D::ShapeDef& s, bool character = false) {
    if (!ok(s.size) || !ok(s.radius) || !ok(s.offset) || !ok(s.angle) || !ok(s.density) || !ok(s.friction) || !ok(s.restitution)) return false;
    for (const glm::vec2& p : s.points)
        if (!ok(p)) return false;
    b2ShapeDef def = b2DefaultShapeDef();
    def.density = std::max(s.density, 0.0f);
    def.material.friction = std::max(s.friction, 0.0f);
    def.material.restitution = std::clamp(s.restitution, 0.0f, 1.0f);
    def.isSensor = s.sensor;
    def.enableSensorEvents = true;
    def.enableContactEvents = !s.sensor;
    def.enableHitEvents = !s.sensor; // how hard things meet (contacts' speed)
    def.enablePreSolveEvents = !s.sensor && b2Body_GetType(body) == b2_dynamicBody; // one-way tiles
    def.filter.categoryBits = character ? kCharacters : kBodies;
    switch (s.type) {
    case RigidWorld2D::ShapeDef::Type::Box: {
        const glm::vec2 half = glm::max(s.size * 0.5f, glm::vec2(0.005f));
        const b2Polygon p = b2MakeOffsetBox(half.x, half.y, v(s.offset), b2MakeRot(s.angle));
        return b2Shape_IsValid(b2CreatePolygonShape(body, &def, &p));
    }
    case RigidWorld2D::ShapeDef::Type::Circle: {
        const b2Circle c{ v(s.offset), std::max(s.radius, 0.005f) };
        return b2Shape_IsValid(b2CreateCircleShape(body, &def, &c));
    }
    case RigidWorld2D::ShapeDef::Type::Capsule: {
        const float r = std::max(s.size.y * 0.5f, 0.005f), half = std::max(s.size.x * 0.5f - r, 0.001f);
        // A capsule no longer than it is thick is a circle. Box2D up to v3.1 made that circle
        // itself; v3.2 makes no shape at all for a capsule under half a centimetre long.
        if (half <= 0.005f) {
            const b2Circle round{ v(s.offset), r };
            return b2Shape_IsValid(b2CreateCircleShape(body, &def, &round));
        }
        const b2Vec2 dir{ std::cos(s.angle), std::sin(s.angle) };
        const b2Capsule c{ b2Vec2{ s.offset.x - dir.x * half, s.offset.y - dir.y * half }, b2Vec2{ s.offset.x + dir.x * half, s.offset.y + dir.y * half }, r };
        return b2Shape_IsValid(b2CreateCapsuleShape(body, &def, &c));
    }
    case RigidWorld2D::ShapeDef::Type::Polygon: {
        if (s.points.size() < 3 || s.points.size() > size_t(B2_MAX_POLYGON_VERTICES)) return false;
        std::vector<b2Vec2> pts;
        pts.reserve(s.points.size());
        for (const glm::vec2& p : s.points) pts.push_back(v(p + s.offset));
        const b2Hull hull = b2ComputeHull(pts.data(), int(pts.size()));
        if (hull.count < 3) return false;
        const b2Polygon p = b2MakePolygon(&hull, 0.0f);
        return b2Shape_IsValid(b2CreatePolygonShape(body, &def, &p));
    }
    }
    return false;
}

std::vector<b2ShapeId> shapesOf(b2BodyId body) {
    std::vector<b2ShapeId> out(size_t(b2Body_GetShapeCount(body)));
    if (!out.empty()) out.resize(size_t(b2Body_GetShapes(body, out.data(), int(out.size()))));
    return out;
}

} // namespace

int RigidWorld2D::add(const BodyDef& body, const ShapeDef& shape) {
    if (!ok(body.position) || !ok(body.angle) || !ok(body.velocity) || !ok(body.spin) || !ok(body.gravityScale) || !ok(body.linearDamping) ||
        !ok(body.angularDamping))
        return 0;
    b2BodyDef def = b2DefaultBodyDef();
    def.type = body.kind == Kind::Static ? b2_staticBody : body.kind == Kind::Kinematic ? b2_kinematicBody : b2_dynamicBody;
    def.position = v(body.position);
    def.rotation = b2MakeRot(body.angle);
    def.linearVelocity = v(body.velocity);
    def.angularVelocity = body.spin;
    def.gravityScale = body.gravityScale;
    def.linearDamping = std::max(body.linearDamping, 0.0f);
    def.angularDamping = std::max(body.angularDamping, 0.0f);
    def.motionLocks.angularZ = body.fixedRotation;
    def.isBullet = body.bullet;
    int id = body.id > 0 ? body.id : m->next;
    if (b2Body_IsValid(m->find(id))) {
        if (body.id > 0) return 0; // taken
        while (b2Body_IsValid(m->find(id))) ++id;
    }
    def.userData = std::bit_cast<void*>(static_cast<intptr_t>(id)); // the id itself, not an address
    // Box2D v3.2 refuses what it cannot simulate (and says so in the log) where it used to stop
    // the program: no body, or no shape, comes back.
    const b2BodyId b = b2CreateBody(m->world, &def);
    if (!b2Body_IsValid(b)) return 0;
    if (!makeShape(b, shape)) {
        b2DestroyBody(b);
        return 0;
    }
    m->next = std::max(m->next, id + 1);
    m->bodies.push_back({ id, b });
    return id;
}

bool RigidWorld2D::addShape(int id, const ShapeDef& shape) {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) && makeShape(b, shape);
}

void RigidWorld2D::remove(int id) {
    for (size_t i = 0; i < m->bodies.size(); ++i)
        if (m->bodies[i].id == id) {
            b2DestroyBody(m->bodies[i].body); // and its joints
            m->bodies.erase(m->bodies.begin() + long(i));
            break;
        }
    m->joints.erase(std::remove_if(m->joints.begin(), m->joints.end(), [](const Impl::Joint& j) { return !b2Joint_IsValid(j.joint); }), m->joints.end());
}

bool RigidWorld2D::exists(int id) const { return b2Body_IsValid(m->find(id)); }
size_t RigidWorld2D::count() const { return m->bodies.size(); }

std::vector<int> RigidWorld2D::ids() const {
    std::vector<int> out;
    for (const Impl::Body& b : m->bodies) out.push_back(b.id);
    return out;
}

glm::vec2 RigidWorld2D::position(int id) const {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) ? g(b2Body_GetPosition(b)) : glm::vec2(0.0f);
}
float RigidWorld2D::angle(int id) const {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) ? b2Rot_GetAngle(b2Body_GetRotation(b)) : 0.0f;
}
glm::vec2 RigidWorld2D::velocity(int id) const {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) ? g(b2Body_GetLinearVelocity(b)) : glm::vec2(0.0f);
}
float RigidWorld2D::spin(int id) const {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) ? b2Body_GetAngularVelocity(b) : 0.0f;
}
float RigidWorld2D::mass(int id) const {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) ? b2Body_GetMass(b) : 0.0f;
}
RigidWorld2D::Kind RigidWorld2D::kind(int id) const {
    const b2BodyId b = m->find(id);
    if (!b2Body_IsValid(b)) return Kind::Static;
    const b2BodyType t = b2Body_GetType(b);
    return t == b2_dynamicBody ? Kind::Dynamic : t == b2_kinematicBody ? Kind::Kinematic : Kind::Static;
}
bool RigidWorld2D::awake(int id) const {
    const b2BodyId b = m->find(id);
    return b2Body_IsValid(b) && b2Body_IsAwake(b);
}
void RigidWorld2D::setTransform(int id, const glm::vec2& position, float angle) {
    if (!ok(position) || !ok(angle)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_SetTransform(b, v(position), b2MakeRot(angle));
}
void RigidWorld2D::setVelocity(int id, const glm::vec2& velocity) {
    if (!ok(velocity)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_SetLinearVelocity(b, v(velocity));
}
void RigidWorld2D::setSpin(int id, float spin) {
    if (!ok(spin)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_SetAngularVelocity(b, spin);
}
void RigidWorld2D::moveTo(int id, const glm::vec2& position, float angle, float dt) {
    if (!ok(position) || !ok(angle)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b) && dt > 0.0f) b2Body_SetTargetTransform(b, b2Transform{ v(position), b2MakeRot(angle) }, dt, true);
}
void RigidWorld2D::impulse(int id, const glm::vec2& impulse) {
    if (!ok(impulse)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_ApplyLinearImpulseToCenter(b, v(impulse), true);
}
void RigidWorld2D::impulseAt(int id, const glm::vec2& impulse, const glm::vec2& point) {
    if (!ok(impulse) || !ok(point)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_ApplyLinearImpulse(b, v(impulse), v(point), true);
}
void RigidWorld2D::force(int id, const glm::vec2& force) {
    if (!ok(force)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_ApplyForceToCenter(b, v(force), true);
}
void RigidWorld2D::forceAt(int id, const glm::vec2& force, const glm::vec2& point) {
    if (!ok(force) || !ok(point)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_ApplyForce(b, v(force), v(point), true);
}
void RigidWorld2D::torque(int id, float torque) {
    if (!ok(torque)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_ApplyTorque(b, torque, true);
}
void RigidWorld2D::angularImpulse(int id, float impulse) {
    if (!ok(impulse)) return;
    const b2BodyId b = m->find(id);
    if (b2Body_IsValid(b)) b2Body_ApplyAngularImpulse(b, impulse, true);
}

// ---- Joints

int RigidWorld2D::joint(const JointDef& in) {
    const b2BodyId a = m->bodyOrGround(in.a), b = m->bodyOrGround(in.b);
    if (!b2Body_IsValid(a) || !b2Body_IsValid(b) || in.a == in.b) return 0;
    if (!ok(in.anchor) || !ok(in.anchorB) || !ok(in.axis) || !ok(in.lower) || !ok(in.upper) || !ok(in.motorSpeed) || !ok(in.maxMotor) ||
        !ok(in.hertz) || !ok(in.damping) || !ok(in.length))
        return 0;
    // What Box2D insists on: limits in order, hinge limits inside a turn either way, no negative springs.
    JointDef d = in;
    if (d.lower > d.upper) std::swap(d.lower, d.upper);
    if (d.type == JointType::Hinge) {
        d.lower = std::clamp(d.lower, -0.99f * 3.14159265f, 0.99f * 3.14159265f);
        d.upper = std::clamp(d.upper, -0.99f * 3.14159265f, 0.99f * 3.14159265f);
    }
    d.hertz = std::max(d.hertz, 0.0f);
    d.damping = std::max(d.damping, 0.0f);
    d.maxMotor = std::max(d.maxMotor, 0.0f);
    const glm::vec2 axis = glm::length(d.axis) > 1e-6f ? glm::normalize(d.axis) : glm::vec2(1.0f, 0.0f);
    // The frames' direction, as a cosine and sine (no trigonometry, so no maths library can
    // round it its own way): slider and wheel, their x axis is the axis; hinge and weld, as
    // body a is turned; the distance joint does not use it.
    const b2Rot alongAxis{ axis.x, axis.y }, asBodyA = b2Body_GetRotation(a);
    b2JointId j = b2_nullJointId;
    auto base = [&](b2JointDef& def, const glm::vec2& pointA, const glm::vec2& pointB, const b2Rot& direction) {
        def.bodyIdA = a;
        def.bodyIdB = b;
        def.localFrameA = frameOn(a, v(pointA), direction);
        def.localFrameB = frameOn(b, v(pointB), direction);
        def.collideConnected = d.collide;
    };
    switch (d.type) {
    case JointType::Hinge: {
        b2RevoluteJointDef def = b2DefaultRevoluteJointDef();
        base(def.base, d.anchor, d.anchor, asBodyA);
        def.enableLimit = d.limit;
        def.lowerAngle = d.lower;
        def.upperAngle = d.upper;
        def.enableMotor = d.motor;
        def.motorSpeed = d.motorSpeed;
        def.maxMotorTorque = d.maxMotor;
        def.enableSpring = d.hertz > 0.0f;
        def.hertz = d.hertz;
        def.dampingRatio = d.damping;
        j = b2CreateRevoluteJoint(m->world, &def);
        break;
    }
    case JointType::Distance: {
        b2DistanceJointDef def = b2DefaultDistanceJointDef();
        base(def.base, d.anchor, d.anchorB, b2Rot_identity);
        def.length = std::max(d.length >= 0.0f ? d.length : glm::length(d.anchorB - d.anchor), 0.01f);
        def.enableSpring = d.hertz > 0.0f;
        def.hertz = d.hertz;
        def.dampingRatio = d.damping;
        def.enableLimit = d.limit;
        def.minLength = std::max(d.lower, 0.0f);
        def.maxLength = d.limit ? std::max(d.upper, def.minLength) : 100000.0f;
        def.enableMotor = d.motor;
        def.motorSpeed = d.motorSpeed;
        def.maxMotorForce = d.maxMotor;
        j = b2CreateDistanceJoint(m->world, &def);
        break;
    }
    case JointType::Weld: {
        b2WeldJointDef def = b2DefaultWeldJointDef();
        base(def.base, d.anchor, d.anchor, asBodyA);
        def.linearHertz = def.angularHertz = d.hertz;
        def.linearDampingRatio = def.angularDampingRatio = d.damping;
        j = b2CreateWeldJoint(m->world, &def);
        break;
    }
    case JointType::Slider: {
        b2PrismaticJointDef def = b2DefaultPrismaticJointDef();
        base(def.base, d.anchor, d.anchor, alongAxis);
        def.enableLimit = d.limit;
        def.lowerTranslation = d.lower;
        def.upperTranslation = d.upper;
        def.enableMotor = d.motor;
        def.motorSpeed = d.motorSpeed;
        def.maxMotorForce = d.maxMotor;
        def.enableSpring = d.hertz > 0.0f;
        def.hertz = d.hertz;
        def.dampingRatio = d.damping;
        j = b2CreatePrismaticJoint(m->world, &def);
        break;
    }
    case JointType::Wheel: {
        b2WheelJointDef def = b2DefaultWheelJointDef();
        base(def.base, d.anchor, d.anchor, alongAxis);
        def.enableSpring = true;
        def.hertz = d.hertz > 0.0f ? d.hertz : 4.0f;
        def.dampingRatio = d.hertz > 0.0f ? d.damping : 0.7f;
        def.enableLimit = d.limit;
        def.lowerTranslation = d.lower;
        def.upperTranslation = d.upper;
        def.enableMotor = d.motor;
        def.motorSpeed = d.motorSpeed;
        def.maxMotorTorque = d.maxMotor;
        j = b2CreateWheelJoint(m->world, &def);
        break;
    }
    }
    if (!b2Joint_IsValid(j)) return 0;
    const int id = m->nextJoint++;
    m->joints.push_back({ id, j, d.type });
    return id;
}

void RigidWorld2D::removeJoint(int id) {
    for (size_t i = 0; i < m->joints.size(); ++i)
        if (m->joints[i].id == id) {
            if (b2Joint_IsValid(m->joints[i].joint)) b2DestroyJoint(m->joints[i].joint);
            m->joints.erase(m->joints.begin() + long(i));
            return;
        }
}

bool RigidWorld2D::jointExists(int id) const {
    const Impl::Joint* j = m->joint(id);
    return j && b2Joint_IsValid(j->joint);
}

void RigidWorld2D::setMotor(int id, float speed, float maxMotor) {
    const Impl::Joint* j = m->joint(id);
    if (!j || !b2Joint_IsValid(j->joint) || !ok(speed) || !ok(maxMotor)) return;
    switch (j->type) {
    case JointType::Hinge:
        b2RevoluteJoint_EnableMotor(j->joint, true);
        b2RevoluteJoint_SetTargetMotorSpeed(j->joint, speed);
        if (maxMotor >= 0.0f) b2RevoluteJoint_SetMaxMotorTorque(j->joint, maxMotor);
        break;
    case JointType::Slider:
        b2PrismaticJoint_EnableMotor(j->joint, true);
        b2PrismaticJoint_SetTargetMotorSpeed(j->joint, speed);
        if (maxMotor >= 0.0f) b2PrismaticJoint_SetMaxMotorForce(j->joint, maxMotor);
        break;
    case JointType::Wheel:
        b2WheelJoint_EnableMotor(j->joint, true);
        b2WheelJoint_SetTargetMotorSpeed(j->joint, speed);
        if (maxMotor >= 0.0f) b2WheelJoint_SetMaxMotorTorque(j->joint, maxMotor);
        break;
    case JointType::Distance:
        b2DistanceJoint_EnableMotor(j->joint, true);
        b2DistanceJoint_SetTargetMotorSpeed(j->joint, speed);
        if (maxMotor >= 0.0f) b2DistanceJoint_SetMaxMotorForce(j->joint, maxMotor);
        break;
    case JointType::Weld:
        break;
    }
    b2Joint_WakeBodies(j->joint);
}

float RigidWorld2D::jointAngle(int id) const {
    const Impl::Joint* j = m->joint(id);
    return j && b2Joint_IsValid(j->joint) && j->type == JointType::Hinge ? b2RevoluteJoint_GetCurrentAngle(j->joint) : 0.0f;
}

float RigidWorld2D::jointSpeed(int id) const {
    const Impl::Joint* j = m->joint(id);
    if (!j || !b2Joint_IsValid(j->joint)) return 0.0f;
    if (j->type == JointType::Slider) return b2PrismaticJoint_GetCurrentSpeed(j->joint);
    if (j->type == JointType::Hinge || j->type == JointType::Wheel)
        return b2Body_GetAngularVelocity(b2Joint_GetBodyB(j->joint)) - b2Body_GetAngularVelocity(b2Joint_GetBodyA(j->joint));
    return 0.0f;
}

// ---- Tiles and characters

void RigidWorld2D::setTiles(std::span<const Tilemap* const> maps) {
    std::vector<std::pair<const Tilemap*, uint32_t>> state;
    for (const Tilemap* t : maps) state.emplace_back(t, t->version());
    if (state == m->tileState && b2Body_IsValid(m->tiles)) return;
    m->tileState = std::move(state);
    if (b2Body_IsValid(m->tiles)) b2DestroyBody(m->tiles);
    b2BodyDef def = b2DefaultBodyDef();
    m->tiles = b2CreateBody(m->world, &def);
    for (const Tilemap* t : maps)
        for (const Tilemap::Shape& sh : t->solidShapes()) {
            std::vector<b2Vec2> pts;
            pts.reserve(sh.points.size());
            for (const glm::vec2& p : sh.points) pts.push_back(v(p));
            const b2Hull hull = b2ComputeHull(pts.data(), int(pts.size()));
            if (hull.count < 3) continue;
            const b2Polygon poly = b2MakePolygon(&hull, 0.0f);
            b2ShapeDef sd = b2DefaultShapeDef();
            sd.filter.categoryBits = kTiles;
            sd.enableSensorEvents = true;
            sd.enableContactEvents = true;
            sd.userData = sh.oneWay ? &kOneWayMark : nullptr;
            b2CreatePolygonShape(m->tiles, &sd, &poly);
        }
}

void RigidWorld2D::syncCharacters(const World2D& characters, float dt) {
    // Every solid body of the World2D, as a kinematic box that moves where it went.
    std::vector<Impl::Character> kept;
    for (const Body2D& c : characters.bodies()) {
        if (!c.solid) continue;
        Impl::Character* found = nullptr;
        for (Impl::Character& k : m->characters)
            if (k.id == c.id && b2Body_IsValid(k.body)) found = &k;
        if (found && found->half != c.half) {
            b2DestroyBody(found->body);
            found = nullptr;
        }
        if (!found) {
            b2BodyDef def = b2DefaultBodyDef();
            def.type = b2_kinematicBody;
            def.position = v(c.position);
            def.userData = std::bit_cast<void*>(static_cast<intptr_t>(-c.id));
            // Box2D v3.2 reuses a touching contact until the pair has moved about 5 cm. Its own
            // advice is to switch that off for characters: a crate must let go of a character the
            // step it walks away, not 5 cm later.
            def.enableContactRecycling = false;
            Impl::Character k{ c.id, b2CreateBody(m->world, &def), c.half };
            ShapeDef box;
            box.size = c.half * 2.0f;
            box.friction = 0.8f;
            makeShape(k.body, box, true);
            kept.push_back(k);
            continue;
        }
        if (dt > 0.0f) b2Body_SetTargetTransform(found->body, b2Transform{ v(c.position), b2Rot_identity }, dt, true);
        else b2Body_SetTransform(found->body, v(c.position), b2Rot_identity);
        kept.push_back(*found);
    }
    for (const Impl::Character& k : m->characters) {
        bool still = false;
        for (const Impl::Character& n : kept) still = still || (n.id == k.id && B2_ID_EQUALS(n.body, k.body));
        if (!still && b2Body_IsValid(k.body)) b2DestroyBody(k.body);
    }
    m->characters = std::move(kept);
}

void RigidWorld2D::applyPushes(const std::vector<World2D::Push>& pushes) {
    for (const World2D::Push& p : pushes) {
        const b2BodyId b = m->find(p.obstacle);
        if (!b2Body_IsValid(b) || b2Body_GetType(b) != b2_dynamicBody) continue;
        if (!p.standing) {
            // Pushing: up to the speed the character wanted, no harder.
            const glm::vec2 dir = glm::normalize(p.force);
            if (glm::dot(g(b2Body_GetWorldPointVelocity(b, v(p.point))), dir) >= p.speed) continue;
        }
        b2Body_ApplyForce(b, v(p.force), v(p.point), true);
    }
}

void RigidWorld2D::obstacles(std::vector<World2D::Obstacle>& out) const {
    out.clear();
    for (const Impl::Body& body : m->bodies) {
        for (b2ShapeId s : shapesOf(body.body)) {
            if (b2Shape_IsSensor(s)) continue;
            World2D::Obstacle o;
            o.points = shapeOutline(s);
            if (o.points.size() < 3) continue;
            o.id = body.id;
            o.centre = g(b2Body_GetWorldCenter(body.body));
            o.velocity = g(b2Body_GetLinearVelocity(body.body));
            o.spin = b2Body_GetAngularVelocity(body.body);
            o.dynamic = b2Body_GetType(body.body) == b2_dynamicBody;
            out.push_back(std::move(o));
        }
    }
}

glm::vec2 RigidWorld2D::gravity() const { return g(b2World_GetGravity(m->world)); }
void RigidWorld2D::setGravity(const glm::vec2& gr) {
    if (ok(gr)) b2World_SetGravity(m->world, v(gr));
}

void RigidWorld2D::step(float dt, int subSteps) {
    m_contacts.clear();
    m_sensorHits.clear();
    if (!(dt > 0.0f)) return;
    b2World_Step(m->world, dt, std::clamp(subSteps, 1, 16));
    const b2ContactEvents ce = b2World_GetContactEvents(m->world);
    for (int i = 0; i < ce.beginCount; ++i) {
        const b2ContactBeginTouchEvent& e = ce.beginEvents[i];
        if (!b2Shape_IsValid(e.shapeIdA) || !b2Shape_IsValid(e.shapeIdB)) continue;
        Contact c;
        c.a = idOfShape(e.shapeIdA);
        c.b = idOfShape(e.shapeIdB);
        // Since Box2D v3.2 the event names the contact; where and which way is read from it. A
        // manifold point is kept relative to body A's centre.
        if (b2Contact_IsValid(e.contactId)) {
            const b2Manifold manifold = b2Contact_GetData(e.contactId).manifold;
            c.normal = g(manifold.normal);
            if (manifold.pointCount > 0) c.point = g(b2Body_GetWorldCenter(b2Shape_GetBody(e.shapeIdA))) + g(manifold.points[0].anchorA);
        }
        const b2Vec2 va = b2Body_GetWorldPointVelocity(b2Shape_GetBody(e.shapeIdA), v(c.point));
        const b2Vec2 vb = b2Body_GetWorldPointVelocity(b2Shape_GetBody(e.shapeIdB), v(c.point));
        c.speed = std::abs(glm::dot(g(vb) - g(va), c.normal));
        m_contacts.push_back(c);
    }
    // Hit events carry the speed they came together at (the begin event comes after the bounce).
    for (int i = 0; i < ce.hitCount; ++i) {
        const b2ContactHitEvent& e = ce.hitEvents[i];
        if (!b2Shape_IsValid(e.shapeIdA) || !b2Shape_IsValid(e.shapeIdB)) continue;
        const int a = idOfShape(e.shapeIdA), b = idOfShape(e.shapeIdB);
        for (Contact& c : m_contacts)
            if ((c.a == a && c.b == b) || (c.a == b && c.b == a)) c.speed = std::max(c.speed, e.approachSpeed);
    }
    const b2SensorEvents se = b2World_GetSensorEvents(m->world);
    for (int i = 0; i < se.beginCount; ++i)
        if (b2Shape_IsValid(se.beginEvents[i].sensorShapeId) && b2Shape_IsValid(se.beginEvents[i].visitorShapeId))
            m_sensorHits.push_back({ idOfShape(se.beginEvents[i].sensorShapeId), idOfShape(se.beginEvents[i].visitorShapeId), true });
    for (int i = 0; i < se.endCount; ++i)
        if (b2Shape_IsValid(se.endEvents[i].sensorShapeId) && b2Shape_IsValid(se.endEvents[i].visitorShapeId))
            m_sensorHits.push_back({ idOfShape(se.endEvents[i].sensorShapeId), idOfShape(se.endEvents[i].visitorShapeId), false });
}

bool RigidWorld2D::raycast(const glm::vec2& from, const glm::vec2& to, RayHit& hit, bool includeCharacters) const {
    b2QueryFilter filter = b2DefaultQueryFilter();
    filter.maskBits = kBodies | kTiles | (includeCharacters ? kCharacters : 0);
    const b2RayResult r = b2World_CastRayClosest(m->world, v(from), v(to - from), filter);
    if (!r.hit) return false;
    hit.point = g(r.point);
    hit.normal = g(r.normal);
    hit.fraction = r.fraction;
    hit.body = idOfShape(r.shapeId);
    return true;
}

std::vector<int> RigidWorld2D::at(const glm::vec2& point) const {
    struct Query {
        b2Vec2 p;
        std::vector<int> ids;
    } q{ v(point), {} };
    b2QueryFilter filter = b2DefaultQueryFilter();
    filter.maskBits = kBodies;
    const b2AABB box{ b2Vec2{ point.x - 1e-4f, point.y - 1e-4f }, b2Vec2{ point.x + 1e-4f, point.y + 1e-4f } };
    b2World_OverlapAABB(
        m->world, b2Pos_zero, box, filter,
        [](b2ShapeId s, void* ctx) {
            Query& qq = *static_cast<Query*>(ctx);
            if (b2Shape_TestPoint(s, qq.p)) {
                const int id = idOfShape(s);
                if (id > 0 && std::find(qq.ids.begin(), qq.ids.end(), id) == qq.ids.end()) qq.ids.push_back(id);
            }
            return true;
        },
        &q);
    std::sort(q.ids.begin(), q.ids.end());
    return q.ids;
}

std::vector<std::vector<glm::vec2>> RigidWorld2D::outlines(int id) const {
    std::vector<std::vector<glm::vec2>> out;
    const b2BodyId b = m->find(id);
    if (!b2Body_IsValid(b)) return out;
    for (b2ShapeId s : shapesOf(b)) out.push_back(shapeOutline(s));
    return out;
}

uint64_t RigidWorld2D::stateHash() const {
    uint64_t h = 0;
    for (const Impl::Body& b : m->bodies) {
        const b2Vec2 p = b2Body_GetPosition(b.body), vel = b2Body_GetLinearVelocity(b.body);
        const b2Rot r = b2Body_GetRotation(b.body);
        const float values[7] = { p.x, p.y, r.c, r.s, vel.x, vel.y, b2Body_GetAngularVelocity(b.body) };
        h = hash64(values, sizeof values, h ^ uint64_t(b.id));
    }
    return h;
}

} // namespace khy
