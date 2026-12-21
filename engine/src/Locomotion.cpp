// Credit: see khy/Locomotion.h.
#include "khy/Locomotion.h"
#include "khy/DevTools.h"
#include "khy/Steps.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace khy {

namespace {

constexpr float kTeleportLift = 3.0f; // m: feet put this far under the ground come up onto it (teleport)

// Yaw convention shared with CameraRig and the demos: 0 = -Z, 90 = +X.
float yawOf(const glm::vec3& d) { return glm::degrees(std::atan2(d.x, -d.z)); }
glm::vec3 dirOf(float yaw) {
    const float r = glm::radians(yaw);
    return glm::vec3(std::sin(r), 0.0f, -std::cos(r));
}
glm::vec3 flat(const glm::vec3& v) { return glm::vec3(v.x, 0.0f, v.z); }
float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// Turns `from` toward `to` by at most `maxDegrees`.
glm::vec3 turnToward(const glm::vec3& from, const glm::vec3& to, float maxDegrees) {
    const float a = yawOf(from), diff = Locomotion::angleBetween(a, yawOf(to));
    return dirOf(a + std::clamp(diff, -maxDegrees, maxDegrees));
}

} // namespace

float Locomotion::angleBetween(float fromYaw, float toYaw) {
    float d = std::remainder(toYaw - fromYaw, 360.0f);
    if (d <= -180.0f) d += 360.0f;
    return d;
}

glm::vec2 Locomotion::leapParabola(float xl, float yl, float overshoot) {
    // y = a x^2 + b x passes through (0,0). Through (xl, yl):
    //   b = (yl - a xl^2) / xl
    // and the peak -b^2 / 4a sits at yl + h, which gives a quadratic in a:
    //   xl^4 a^2 + xl^2 (4 (yl + h) - 2 yl) a + yl^2 = 0
    // Of its two roots, the one whose peak x = -b / 2a lies between the
    // points (the other peaks outside and only touches (xl, yl) on the way
    // down or up).
    xl = std::max(xl, 1e-4f);
    const float peak = yl + std::max(overshoot, 1e-4f);
    if (peak <= 0.0f) return glm::vec2(0.0f, yl / xl); // no arc possible: straight line
    const float A = xl * xl * xl * xl, B = xl * xl * (4.0f * peak - 2.0f * yl), C = yl * yl;
    const float disc = std::sqrt(std::max(0.0f, B * B - 4.0f * A * C));
    glm::vec2 best(0.0f, yl / xl);
    float bestErr = 1e30f;
    for (float a : { (-B - disc) / (2.0f * A), (-B + disc) / (2.0f * A) }) {
        if (a >= -1e-9f) continue;
        const float b = (yl - a * xl * xl) / xl;
        const float px = -b / (2.0f * a);
        const float err = px < 0.0f ? -px : px > xl ? px - xl : 0.0f;
        if (err < bestErr) { bestErr = err; best = glm::vec2(a, b); }
    }
    return best;
}

Locomotion::Locomotion(RigidWorld& world, RigidWorld::CharacterId id) : Locomotion(world, id, Settings{}) {}

Locomotion::Locomotion(RigidWorld& world, RigidWorld::CharacterId id, const Settings& settings)
    : m_world(world), m_id(id), m_settings(settings) {}

float Locomotion::facingYaw() const { return yawOf(m_facing); }

glm::vec3 Locomotion::facingWanted(const Input& in) const {
    const glm::vec3 f = flat(in.face);
    return glm::length(f) > 1e-4f ? glm::normalize(f) : m_moveDir;
}

void Locomotion::setFacing(const glm::vec3& dir) {
    if (glm::length(flat(dir)) > 1e-4f) m_facing = glm::normalize(flat(dir));
}

float Locomotion::traversalProgress() const {
    if (m_state == State::Climb && m_mantle.active()) return m_mantle.progress();
    if (m_state == State::Leap)
        return std::clamp(m_stateTime / std::max(1e-3f, m_wallClimb ? m_settings.wallClimbTime : m_settings.leapTime), 0.0f, 1.0f);
    if (m_state != State::Vault && m_state != State::Climb) return 0.0f;
    return m_duration > 0.0f ? std::clamp(m_stateTime / m_duration, 0.0f, 1.0f) : 1.0f;
}

float Locomotion::targetSpeed(const Input& in) const {
    const Settings& s = m_settings;
    return in.crouch ? s.crouchSpeed : in.fast ? s.sprintSpeed : in.slow ? s.walkSpeed : s.runSpeed;
}

void Locomotion::enter(State s) {
    if (s != State::Ground && m_sliding) endSlide();
    if (s != State::Ground) m_windup = Windup{}; // task 241: a wind-up happens on the ground only
    m_state = s;
    m_stateTime = 0.0f;
}

// The slide is over: the capsule goes back to its height where there is
// room (else it stays low and the game's posture takes it from there).
void Locomotion::endSlide() {
    m_sliding = false;
    m_slideCooldownLeft = m_settings.slideCooldown;
    if (m_slideStandHeight > 0.0f) m_world.setCharacterHeight(m_id, m_slideStandHeight);
    m_slideStandHeight = 0.0f;
}

// ---------------------------------------------------------------------------
// Area awareness
// ---------------------------------------------------------------------------

Locomotion::Obstacle Locomotion::probe(const glm::vec3& direction, const Sensor& sensor) const {
    Obstacle o;
    const Settings& s = m_settings;
    glm::vec3 dir = flat(direction);
    if (glm::length(dir) < 1e-4f) { o.why = "no direction"; return o; }
    dir = glm::normalize(dir);
    const glm::vec3 feet = m_world.characterPosition(m_id);

    // Faces are anything steeper than the walkable slope (Jolt's default
    // 50 degrees): normal.y below cos(50).
    const float maxFaceNormalY = 0.64f;
    // 1. The front face: rays forward from the body at knee, hip and chest
    //    height (anything lower is a step the controller climbs by itself),
    //    from the middle and both shoulders: a single centre ray slips
    //    through the seam between two fence panels the capsule can't.
    RigidWorld::RayHit face;
    const glm::vec3 side(-dir.z, 0.0f, dir.x);
    for (float y : { s.stepHeight + 0.05f, 0.9f, 1.4f }) {
        for (float x : { 0.0f, -0.6f * s.radius, 0.6f * s.radius }) {
            RigidWorld::RayHit h = m_world.raycast(feet + glm::vec3(0.0f, y, 0.0f) + side * x, dir, s.radius + sensor.reach);
            // Floors, ceilings and walkable slopes aren't faces; anything
            // steeper than the controller can walk up is.
            if (!h.hit || std::abs(h.normal.y) > maxFaceNormalY) continue;
            if (!face.hit || h.distance < face.distance) face = h;
        }
    }
    if (!face.hit) { o.why = "nothing ahead"; return o; }
    glm::vec3 n = flat(face.normal);
    if (glm::length(n) < 1e-3f) { o.why = "no face"; return o; }
    n = glm::normalize(n);
    // Approach square to the face, whatever angle the ray came in at.
    const glm::vec3 in = -n;
    o.face = face.point;
    o.normal = n;

    // 2. The top: a ray down, just past the face, from above the highest
    //    top this sensor can reach. Starting inside something = too tall.
    const float probeTop = feet.y + sensor.maxHeight + 0.3f;
    //    A rounded or bevelled rim (rocks) gets a second look further in.
    RigidWorld::RayHit top;
    for (float inset : { 0.08f, 0.25f }) {
        const glm::vec3 overFace(face.point.x + in.x * inset, probeTop, face.point.z + in.z * inset);
        top = m_world.raycast(overFace, glm::vec3(0, -1, 0), sensor.maxHeight + 0.3f);
        if (!top.hit || top.distance < 0.02f || top.normal.y >= 0.7f) break;
    }
    if (!top.hit || top.distance < 0.02f) { o.why = "too tall"; return o; }
    if (top.normal.y < 0.7f) { o.why = "top not flat"; return o; }
    const float topY = top.point.y;
    o.height = topY - feet.y;
    if (o.height < s.stepHeight) { o.why = "a step"; return o; }
    if (o.height > sensor.maxHeight) { o.why = "too tall"; return o; }
    // Room above the top edge for hands and a tucked body.
    if (m_world.raycast(top.point + glm::vec3(0, 0.02f, 0), glm::vec3(0, 1, 0), 0.9f).hit) { o.why = "no room above"; return o; }

    // 3. Depth: walk across the top until it drops away.
    o.depth = 1e9f;
    const float stepLen = 0.1f;
    for (const float d : khy::steps<float>(stepLen, s.vaultMaxDepth + 0.5f, stepLen)) {
        glm::vec3 p = face.point + in * (0.08f + d);
        RigidWorld::RayHit h = m_world.raycast(glm::vec3(p.x, topY + 0.3f, p.z), glm::vec3(0, -1, 0), 0.45f);
        if (!h.hit) { o.depth = d; break; }
    }

    // 4. Classify, cheapest first. A thin, low obstacle with a floor
    //    behind it is a vault; anything with room on top is a climb.
    if (o.height <= s.vaultMaxHeight && o.depth <= s.vaultMaxDepth) {
        glm::vec3 land = face.point + in * (0.08f + o.depth + s.radius + 0.35f);
        RigidWorld::RayHit floor = m_world.raycast(glm::vec3(land.x, topY + 0.2f, land.z), glm::vec3(0, -1, 0), o.height + 1.7f);
        if (floor.hit && floor.normal.y > 0.7f) {
            glm::vec3 feetThere(land.x, floor.point.y + 0.01f, land.z);
            // Tucked body over the top, standing body at the landing.
            glm::vec3 over = face.point + in * (0.08f + o.depth * 0.5f);
            if (m_world.capsuleFits(glm::vec3(over.x, topY + 0.05f, over.z), 0.9f, s.radius) &&
                m_world.capsuleFits(feetThere + glm::vec3(0, 0.02f, 0), s.height, s.radius)) {
                o.kind = Obstacle::Kind::Vault;
                o.target = feetThere;
                o.base = floor.body;
                return o;
            }
        }
    }
    if (o.depth >= 2.0f * s.radius + 0.1f) {
        // Rock and terrain tops aren't flat: stand on whatever is under the
        // target spot (up to a step above the edge), a little higher if
        // the ground rises under the capsule's rim.
        glm::vec3 onTop = face.point + in * (0.08f + s.radius + 0.2f);
        RigidWorld::RayHit ground = m_world.raycast(glm::vec3(onTop.x, topY + s.stepHeight + 0.3f, onTop.z), glm::vec3(0, -1, 0), s.stepHeight + 0.6f);
        if (!ground.hit || ground.distance < 0.02f || ground.normal.y < 0.7f) { o.why = "no floor on top"; return o; }
        for (float lift : { 0.02f, 0.1f, 0.2f }) {
            glm::vec3 feetThere(onTop.x, ground.point.y + lift, onTop.z);
            if (m_world.capsuleFits(feetThere, s.height, s.radius)) {
                o.kind = Obstacle::Kind::Climb;
                o.target = feetThere;
                o.base = ground.body;
                return o;
            }
        }
        o.why = "no room on top";
        return o;
    }
    o.why = o.height <= s.vaultMaxHeight && o.depth <= s.vaultMaxDepth ? "no room to land" : "too thin to stand on";
    return o;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void Locomotion::update(const Input& in, float dt) {
    if (dt <= 0.0f) return;
    m_jumped = m_landed = false;
    m_slideStarted = m_slideJumped = false;
    const bool crouchPressed = in.crouch && !m_prevCrouch;
    m_prevCrouch = in.crouch;
    m_slideCooldownLeft = std::max(0.0f, m_slideCooldownLeft - dt);
    m_stateTime += dt;
    m_push *= std::max(0.0f, 1.0f - kPushDecay * dt); // a shove fades
    if (glm::dot(m_push, m_push) < 1e-4f) m_push = glm::vec3(0.0f);
    // Speed from how far the feet really moved: running into a wall is
    // standing still (the controller's velocity still says "running").
    // Physics moves the feet on its own fixed tick, not once per frame, so
    // the distance is over the time simulated since the last frame; a frame
    // with no physics step keeps the last reading instead of reading 0
    // (which flashed the animation between idle and walk). Vaults and
    // climbs move the feet here every frame, so they use the frame time.
    const glm::vec3 feetNow = m_world.characterPosition(m_id);
    const double simNow = m_world.characterTime(m_id);
    const float moved = float(simNow - m_lastSimTime);
    const bool scripted = m_state == State::Vault || m_state == State::Climb || m_state == State::Hang || m_state == State::Leap ||
                          m_state == State::WallRun || m_state == State::Ladder;
    const float over = scripted ? dt : moved;
    if (scripted) m_inJump = false; // a jump that became a vault, a hang or a wall run is over
    if (m_haveLastFeet && over > 0.0f) m_measuredSpeed = glm::length(glm::vec2(feetNow.x - m_lastFeet.x, feetNow.z - m_lastFeet.z)) / over;
    // A step up stalls the feet for a frame or two while the capsule climbs it: that is not a wall.
    if (m_haveLastFeet && m_state == State::Ground && feetNow.y - m_lastFeet.y > 0.004f) m_climbedFor = 0.0f;
    else m_climbedFor += dt;
    m_lastFeet = feetNow;
    m_lastSimTime = simNow;
    m_haveLastFeet = true;
    // Queued input: "go up" pressed a moment too early still counts.
    m_buffer = in.goUp ? m_settings.jumpBuffer : std::max(0.0f, m_buffer - dt);

    m_sinceLanded += dt;
    m_regrab = std::max(0.0f, m_regrab - dt);
    m_wallCooldown = std::max(0.0f, m_wallCooldown - dt);
    if (m_state == State::Vault || m_state == State::Climb) {
        updateTraversal(dt);
        return;
    }
    if (m_state == State::Leap) {
        updateLeap();
        return;
    }
    if (m_state == State::WallRun) {
        updateWallRun(in, dt);
        return;
    }
    if (m_state == State::Hang) {
        updateHang(in, dt);
        return;
    }
    if (m_state == State::Ladder) {
        updateLadder(in, dt);
        return;
    }
    const bool grounded = m_world.characterOnGround(m_id);
    if (m_state == State::Ground && updateSlide(in, dt, grounded, crouchPressed)) return;
    if (m_state == State::Ground) updateGround(in, dt, grounded);
    else updateAir(in, dt, grounded);
}

void Locomotion::teleport(const glm::vec3& feet) {
    m_push = glm::vec3(0.0f);
    m_world.setCharacterKinematic(m_id, false);
    // Feet put under the ground (a script's teleport to a fixed height over a
    // hill, task 166b: the player sat in the ground, legs in the terrain):
    // up onto it. A ray up from the feet that meets a surface from behind
    // (its top faces up, the way the ray goes) is ground the feet are under;
    // one that starts inside a solid (a box of ground) finds its top from
    // above. A table or a ceiling over the feet is met from in front and left
    // alone.
    glm::vec3 at = feet;
    const auto fixedOnly = [](RigidWorld::BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; };
    const glm::vec3 kUp(0.0f, 1.0f, 0.0f);
    const RigidWorld::RayHit up = m_world.raycast(feet + kUp * 0.005f, kUp, kTeleportLift, fixedOnly);
    if (up.hit && up.backFace && up.distance > 1e-3f) {
        at.y = up.point.y + 0.02f;
    } else if (up.hit && up.distance <= 1e-3f) {
        const RigidWorld::RayHit down = m_world.raycast(feet + kUp * kTeleportLift, -kUp, kTeleportLift, fixedOnly);
        if (down.hit && down.distance > 1e-3f) at.y = down.point.y + 0.02f;
    }
    m_world.teleportCharacter(m_id, at);
    m_world.setCharacterInput(m_id, RigidWorld::CharacterInput{});
    m_haveLastFeet = false;
    m_measuredSpeed = 0.0f;
    m_speed = 0.0f;
    m_buffer = 0.0f;
    m_sinceGrounded = 0.0f;
    m_shimmy = 0.0f;
    m_mantle.stop();
    m_vaultWarp.stop();
    if (m_sliding) endSlide();
    m_slideCooldownLeft = 0.0f;
    m_windup = Windup{};
    enter(State::Ground);
}

void Locomotion::show(const Shown& s) {
    m_state = s.state;
    m_stateTime = s.stateTime;
    m_measuredSpeed = s.groundSpeed;
    // Row 82 round 3 (BUILD, 5ccd5a8e0: the remote copy walked while its sender ran): the animation caps the measured speed at
    // what the controller asks for (commandedSpeed, PlayerBody's "never above the controller"), and a shown body's controller
    // never ran here, so it asked for what it had in the line-up: nothing. Shown, it asks for the speed it goes.
    m_speed = s.groundSpeed;
    m_fallHeight = s.fallHeight;
    m_jumped = s.jumped;
    m_landed = s.landed;
    if (glm::length(glm::vec2(s.facing.x, s.facing.z)) > 1e-4f) setFacing(s.facing);
}

void Locomotion::restore(const Locomotion& saved) {
    if (&saved == this || &saved.m_world != &m_world || saved.m_id != m_id) return;
    // All plain data but the world reference: rebuilt in place as a copy.
    std::destroy_at(this);
    std::construct_at(this, saved);
}

bool Locomotion::updateWindup(const Input& in, float dt) {
    const Settings& s = m_settings;
    Windup& w = m_windup;
    if (!w.active()) return false;
    w.time += dt;
    // A tap becomes a hold: standing still (or slow), a squat; running fast, the brace step of a long jump.
    if (w.kind == JumpKind::Skip && in.upHeld && w.time >= s.holdAfter) {
        const bool running = m_speed >= s.longJumpMinSpeed;
        if (!running && s.squatMaxSpeed > 0.0f && m_speed >= s.squatMaxSpeed) { // moving, under a leap: the run's jump
            const float load = w.load;
            w = Windup{};
            jump(in, JumpKind::Skip, load);
            return true;
        }
        w.kind = running ? JumpKind::Long : JumpKind::Standing;
        w.time = 0.0f;
        w.length = running ? (s.longCharge ? s.longChargeTime : s.braceTime) : s.squatTime;
    }
    JumpKind takeOff = JumpKind::None;
    switch (w.kind) {
    case JumpKind::Skip:
        w.load = std::clamp(w.time / std::max(1e-3f, s.skipWindup), 0.0f, 1.0f);
        if (w.time >= s.skipWindup && (!in.upHeld || s.holdAfter <= s.skipWindup)) takeOff = JumpKind::Skip;
        // (tapOnRelease: let go before it is a hold, off at once; PC check 10 Dec: let go at frame 3, off the ground at 6)
        if (s.tapOnRelease && !in.upHeld) takeOff = JumpKind::Skip;
        break;
    case JumpKind::Standing:
        w.load = std::clamp(w.time / std::max(1e-3f, s.squatTime), 0.0f, 1.0f);
        if (!in.upHeld || w.time >= s.squatHold) takeOff = JumpKind::Standing;
        break;
    case JumpKind::Long:
        if (s.longCharge) { // the charged leap: loads while held, off on the let-go
            w.load = std::clamp(w.time / std::max(1e-3f, s.longChargeTime), 0.0f, 1.0f);
            // (G587, Kees 10 Dec 22:48: holding jump kept the run going with the stick let go.) The run follows the stick while
            // it loads; slowed below a walk it is a standing squat with the same load (the jump goes by the charge and how fast
            // you move at the let-go, never keeps you running).
            {
                const glm::vec3 stick = flat(in.move);
                const float amount = std::min(1.0f, glm::length(stick));
                const float target = amount > 0.05f ? targetSpeed(in) * amount : 0.0f;
                const float rate = (target > m_speed ? s.acceleration : s.deceleration) * dt;
                m_speed += std::clamp(target - m_speed, -rate, rate);
                if (m_speed < s.walkSpeed * 0.5f && in.upHeld) {
                    w.kind = JumpKind::Standing;
                    w.time = w.load * s.squatTime;
                    w.length = s.squatTime;
                    break;
                }
            }
            if (!in.upHeld || w.time >= s.squatHold) takeOff = JumpKind::Long;
            break;
        }
        w.load = std::clamp(w.time / std::max(1e-3f, s.braceTime), 0.0f, 1.0f);
        if (w.time >= s.braceTime) takeOff = JumpKind::Long;
        break;
    case JumpKind::None: break;
    }
    if (takeOff != JumpKind::None) {
        const float load = w.load;
        w = Windup{};
        jump(in, takeOff, load);
        return true;
    }
    // On the ground meanwhile: a skip and a brace keep the run going (a brace step is a stride), a squat stops the feet.
    if (w.kind == JumpKind::Standing) m_speed = std::max(0.0f, m_speed - s.standingSlow * dt);
    const glm::vec3 wish = flat(in.move);
    if (w.kind != JumpKind::Long && glm::length(wish) > 0.1f && m_speed < 0.2f) m_moveDir = glm::normalize(wish);
    if (w.kind == JumpKind::Long && s.longCharge && glm::length(wish) > 0.1f) m_moveDir = glm::normalize(wish); // (steers while charging)
    RigidWorld::CharacterInput ci;
    ci.move = m_moveDir * m_speed;
    m_world.setCharacterInput(m_id, ci);
    if (m_speed > 0.2f || glm::length(flat(in.face)) > 1e-4f) m_facing = turnToward(m_facing, facingWanted(in), 900.0f * dt);
    return true;
}

void Locomotion::jump(const Input& in, JumpKind kind, float load) {
    const Settings& s = m_settings;
    m_windup = Windup{};
    m_lastJump = kind;
    // The take-off is the last moment on the ground: it may re-aim the
    // run at the input direction (PointDown's "glue" window), so a jump
    // right after a turn goes where you asked, not where you were going.
    glm::vec3 wish = flat(in.move);
    if (glm::length(wish) > 0.1f) m_moveDir = glm::normalize(wish);
    // Straight back up after landing a jump: a smaller hop each time.
    // (A charged jump is never a repeat: its height is the charge's. BUILD 9 Dec offscreen: 0.4 s holds gave 1.37 m, then
    // 0.84, 0.84 as each one counted as a bounce off the last landing.)
    const bool charged = kind == JumpKind::Standing || (kind == JumpKind::Long && s.longCharge);
    m_repeatJumps = !charged && m_landedFromJump && m_state == State::Ground && m_sinceLanded <= s.repeatJumpWindow ? m_repeatJumps + 1 : 0;
    const float share = std::max(s.repeatJumpMin, std::pow(s.repeatJumpFactor, static_cast<float>(m_repeatJumps)));
    RigidWorld::CharacterInput ci;
    ci.move = m_moveDir * m_speed;
    ci.jump = true;
    ci.jumpSpeed = s.jumpSpeed * share;
    // Task 241: a loaded squat springs higher; a long jump goes lower, flatter and further (the run carried on).
    if (kind == JumpKind::Standing) ci.jumpSpeed *= 1.0f + s.squatBoost * std::clamp(load, 0.0f, 1.0f);
    if (kind == JumpKind::Long) {
        ci.jumpSpeed = s.jumpSpeed * s.longJumpUp;
        m_speed = std::min(m_speed * s.longJumpForward, s.sprintSpeed * s.longJumpForward);
        if (s.longCharge) { // the charged leap: further and a little higher the longer it was held
            const float k = std::clamp(load, 0.0f, 1.0f);
            ci.jumpSpeed *= 1.0f + s.longChargeUp * k;
            m_speed *= 1.0f + s.longChargeForward * k;
        }
        ci.move = m_moveDir * m_speed;
    }
    // Ours to decide (coyote time, the kerb tier): the controller jumps
    // even if this step it isn't touching the ground.
    ci.jumpInAir = true;
    ci.airSteer = 1e6f;
    m_world.setCharacterInput(m_id, ci);
    m_airEntrySpeed = m_speed;
    m_airPeak = m_world.characterPosition(m_id).y;
    m_jumped = true;
    m_jumpedFromGround = true;
    m_inJump = true;
    // (Kees 9 Dec 19:34) a charged jump goes off on the let-go, so the button is already up while it rises: it keeps
    // the full rise (the charge sets the height). Only a skip (a tap) rises as a short hop once let go.
    m_chargedJump = charged;
    m_buffer = 0.0f;
    enter(State::Air);
}

bool Locomotion::tryTraversal(const Input& in, const Sensor& sensor, bool inAir) {
    if (!m_settings.traverse) return false; // hands full (Settings::traverse)
    // Look where the player is steering, or straight ahead when standing.
    glm::vec3 wish = flat(in.move);
    glm::vec3 look = glm::length(wish) > 0.1f ? glm::normalize(wish) : m_facing;
    Obstacle o = probe(look, sensor);
    if (o.kind == Obstacle::Kind::None) return false;
    // Only when heading into it, not glancing along it.
    if (glm::dot(look, -o.normal) < 0.55f) return false;
    if (inAir) {
        // A mid-air grab: hands must reach the top, and it can't be far below.
        if (m_regrab > 0.0f) return false;
        if (o.height < 0.6f || o.kind == Obstacle::Kind::Vault) o.kind = Obstacle::Kind::Climb;
        if (o.height < 0.6f) return false;
        // High and "go up" not pressed: hang from it.
        if (o.height >= m_settings.hangMinHeight && m_buffer <= 0.0f) {
            glm::vec3 feet, edge, n;
            if (findEdge(m_world.characterPosition(m_id), o.normal, o.target.y, feet, edge, n)) {
                startHang(o);
                return true;
            }
        }
        const glm::vec3 feetThere = o.target;
        if (!m_world.capsuleFits(feetThere + glm::vec3(0, 0.02f, 0), m_settings.height, m_settings.radius)) return false;
    }
    startTraversal(o.kind == Obstacle::Kind::Vault ? State::Vault : State::Climb, o);
    return true;
}

// Auto vault (Settings::autoVaultHeight): walking into a low obstacle and
// held up by it for autoVaultDelay vaults over or climbs onto it, as if "go
// up" were pressed. Only low ones: anything taller still needs the press.
bool Locomotion::tryAutoVault(const Input& in, float dt) {
    const Settings& s = m_settings;
    const glm::vec3 wish = flat(in.move);
    // Crouched too: a game may crouch the player under a low ceiling by itself (a lintel over a blast hole), and
    // the vault still checks for room over the top.
    const bool pushing = s.autoVaultHeight > 0.0f && !m_sliding && glm::length(wish) > 0.3f;
    if (!pushing || m_measuredSpeed > std::max(0.3f, targetSpeed(in) * 0.35f)) {
        m_blockedFor = 0.0f;
        return false;
    }
    m_blockedFor += dt;
    if (m_blockedFor < s.autoVaultDelay) return false;
    m_blockedFor = 0.0f; // looked: the next look after another delay
    const Obstacle o = probe(wish, s.walkSensor);
    if (o.kind == Obstacle::Kind::None || o.height > s.autoVaultHeight) return false;
    return tryTraversal(in, s.walkSensor, false);
}

// Slide: true when it handled this frame. Starts on the crouch press at
// sprint speed on the ground, slows by friction, ends on letting go of the
// crouch, too slow, too long, a wall in the way or leaving the ground.
bool Locomotion::updateSlide(const Input& in, float dt, bool grounded, bool crouchPressed) {
    const Settings& s = m_settings;
    if (!m_sliding) {
        if (!crouchPressed || s.slideMinSpeed <= 0.0f || m_slideCooldownLeft > 0.0f || !grounded || m_buffer > 0.0f) return false;
        if (m_speed < s.slideMinSpeed || m_measuredSpeed < s.slideMinSpeed * 0.8f) return false;
        m_sliding = true;
        m_slideStarted = true;
        m_slideTime = 0.0f;
        m_speed += s.slideBoost;
        m_slideStandHeight = m_world.characterHeight(m_id);
        if (s.slideHeight > 0.0f && s.slideHeight < m_slideStandHeight) m_world.setCharacterHeight(m_id, s.slideHeight);
        else m_slideStandHeight = 0.0f;
    }
    // A slide jump: the slide's speed carries into the air.
    if (m_buffer > 0.0f) {
        endSlide();
        jump(in);
        m_slideJumped = true;
        return true;
    }
    m_slideTime += dt;
    m_speed = std::max(0.0f, m_speed - s.slideFriction * dt);
    const bool blocked = m_slideTime > 0.15f && m_measuredSpeed < s.slideEndSpeed * 0.5f;
    // Off the ground: a kerb's few centimetres keep it going, a drop ends it.
    bool offGround = false;
    if (!grounded) {
        const glm::vec3 feet = m_world.characterPosition(m_id);
        const RigidWorld::RayHit below = m_world.raycast(feet + glm::vec3(0, 0.05f, 0), glm::vec3(0, -1, 0), s.groundSnap + 0.05f);
        offGround = !below.hit || below.normal.y <= 0.7f;
    }
    if (!in.crouch || offGround || m_speed < s.slideEndSpeed || m_slideTime >= s.slideMaxTime || blocked) {
        endSlide();
        if (blocked) m_speed = m_measuredSpeed;
        return false; // the ground state takes over this frame (a crouch walk, or the fall)
    }
    // Steering bends the line a little.
    const glm::vec3 wish = flat(in.move);
    if (glm::length(wish) > 0.3f) m_moveDir = turnToward(m_moveDir, glm::normalize(wish), s.slideTurnRate * dt);
    RigidWorld::CharacterInput ci;
    ci.move = m_moveDir * m_speed;
    send(ci);
    m_facing = turnToward(m_facing, facingWanted(in), 900.0f * dt);
    return true;
}

void Locomotion::updateGround(const Input& in, float dt, bool grounded) {
    const Settings& s = m_settings;
    const glm::vec3 feet = m_world.characterPosition(m_id);
    if (grounded) {
        m_sinceGrounded = 0.0f;
        m_jumpedFromGround = false;
    } else {
        m_sinceGrounded += dt;
        // Floor tier two: a few cm above the floor (a kerb, a stair edge
        // going down) is still walking. Snap down instead of falling.
        const glm::vec3 vel = m_world.characterVelocity(m_id);
        RigidWorld::RayHit below = m_world.raycast(feet + glm::vec3(0, 0.05f, 0), glm::vec3(0, -1, 0), s.groundSnap + 0.05f);
        if (below.hit && below.normal.y > 0.7f && vel.y <= 0.5f) {
            m_world.moveCharacter(m_id, glm::vec3(feet.x, below.point.y + 0.005f, feet.z));
            m_sinceGrounded = 0.0f;
        } else if (m_windup.active()) {
            // Task 241: walked off the edge while winding up: it jumps from there (the push was already on).
            const Windup w = m_windup;
            jump(in, w.kind == JumpKind::Long ? JumpKind::Long : JumpKind::Skip, w.load);
            return;
        } else if (m_sinceGrounded > s.coyoteTime || vel.y > 0.5f) {
            // Tier three: really in the air.
            m_airEntrySpeed = m_speed;
            m_airPeak = feet.y;
            enter(State::Air);
            updateAir(in, dt, false);
            return;
        }
    }

    // Translate "go up" for this state: vault or climb if the world offers
    // one ahead, otherwise jump.
    if (updateWindup(in, dt)) return; // task 241: winding up a jump
    if (m_buffer > 0.0f && !in.crouch) {
        const bool sprinting = in.fast && m_speed > s.runSpeed * 0.9f;
        if (tryTraversal(in, sprinting ? s.sprintSensor : s.walkSensor, false)) return;
        if (tryWallClimb(in)) return;
        if (s.windup && s.quickJumpSpeed > 0.0f && m_speed >= s.quickJumpSpeed) {
            // On the move: off the ground this frame (no wind-up wait); at a sprint, the long jump.
            m_buffer = 0.0f;
            jump(in, m_speed >= s.longJumpMinSpeed ? JumpKind::Long : JumpKind::Skip, 1.0f);
            return;
        }
        if (s.windup) {
            // Task 241: wind up first (a tap: the skip; held: a squat or a long jump's brace, decided in updateWindup).
            m_windup = Windup{ JumpKind::Skip, 0.0f, 0.0f, s.skipWindup };
            m_buffer = 0.0f;
            updateWindup(in, 0.0f);
            return;
        }
        jump(in);
        return;
    }
    if (tryAutoVault(in, dt)) return;

    // Speed and direction, separately (PointDown MM1).
    glm::vec3 wish = flat(in.move);
    const float amount = std::min(1.0f, glm::length(wish));
    float target = 0.0f;
    if (amount > 0.05f) {
        wish = glm::normalize(wish);
        target = targetSpeed(in) * amount;
        if (m_speed < 0.2f) {
            m_moveDir = wish; // from standing: just face it
            // (turned on the spot first when it is far round: the body walked off backwards while still facing the old way,
            // the walk's legs crossed, the balance proof 2026-12-02)
            if (s.turnOnSpotAngle > 0.0f && std::abs(angleBetween(yawOf(m_facing), yawOf(wish))) > s.turnOnSpotAngle) {
                target = 0.0f;
                m_facing = turnToward(m_facing, wish, s.turnOnSpotRate * dt);
            }
        } else {
            float diff = angleBetween(yawOf(m_moveDir), yawOf(wish));
            // A near-180 reversal keeps turning the way it started instead
            // of flipping sides every frame on float noise.
            if (std::abs(diff) > 180.0f - s.reverseHysteresis && (diff > 0.0f) != (m_lastTurnSign > 0.0f))
                diff = diff > 0.0f ? diff - 360.0f : diff + 360.0f;
            if (std::abs(diff) > 0.5f) m_lastTurnSign = diff > 0.0f ? 1.0f : -1.0f;
            const float rate = (in.fast ? s.sprintTurnRate : s.turnRate) * dt;
            m_moveDir = dirOf(yawOf(m_moveDir) + std::clamp(diff, -rate, rate));
            // Creatures that value their lives slow down in sharp turns.
            if (std::abs(diff) > s.turnSlowAngle) target *= s.turnSpeedFactor;
        }
    }
    const float rate = (target > m_speed ? s.acceleration : s.deceleration) * dt;
    m_speed += std::clamp(target - m_speed, -rate, rate);
    // Pushing into a wall doesn't build up speed that isn't there; climbing a step (the feet went up
    // in the last 0.15 s) isn't a wall, or every stair would cut a run's speed for a third of a second.
    static const bool noFloorSpeed = [] { const char* e = dev::env("KHY_NO_FLOOR_SPEED"); return e && *e && *e != '0'; }(); // the old run
    if (m_climbedFor > 0.15f || noFloorSpeed) m_speed = std::min(m_speed, std::max(m_measuredSpeed + s.acceleration * dt * 2.0f, target * 0.25f));

    RigidWorld::CharacterInput ci;
    ci.move = m_moveDir * m_speed;
    send(ci);
    if (m_speed > 0.2f || glm::length(flat(in.face)) > 1e-4f) m_facing = turnToward(m_facing, facingWanted(in), 900.0f * dt);
}

void Locomotion::updateAir(const Input& in, float dt, bool grounded) {
    const Settings& s = m_settings;
    const glm::vec3 feet = m_world.characterPosition(m_id);
    m_airPeak = std::max(m_airPeak, feet.y);
    if (grounded && m_stateTime > 0.05f) {
        m_landed = true;
        m_landedFromJump = m_inJump;
        m_inJump = false;
        m_sinceLanded = 0.0f;
        m_fallHeight = m_airPeak - feet.y;
        m_sinceGrounded = 0.0f;
        m_jumpedFromGround = false;
        m_speed = m_measuredSpeed;
        const glm::vec3 vel = m_world.characterVelocity(m_id);
        // Landing on a slope: the feet slid sideways while the velocity is
        // (nearly) straight down, so there may be no direction to keep.
        if (m_measuredSpeed > 0.1f && glm::length(flat(vel)) > 1e-3f) m_moveDir = glm::normalize(flat(vel));
        enter(State::Ground);
        // Queued "go up" fires on landing (bunny hop / vault chain).
        if (m_buffer > 0.0f) updateGround(in, 0.0f, true);
        return;
    }
    m_sinceGrounded += dt;
    // Coyote time: just ran off an edge, a jump still works.
    if (m_buffer > 0.0f && !m_jumpedFromGround && m_sinceGrounded <= s.coyoteTime) {
        jump(in);
        return;
    }
    const glm::vec3 vel = m_world.characterVelocity(m_id);
    // Grab a ledge in front while rising slowly or falling.
    if (vel.y < 1.5f && (m_buffer > 0.0f || glm::length(flat(in.move)) > 0.5f) && tryTraversal(in, s.airSensor, true)) return;
    if (vel.y < 1.5f && m_buffer <= 0.0f && glm::length(flat(in.move)) > 0.5f && tryHang(in)) return;
    if (tryWallRun(in)) return;

    // Air control is a small acceleration added to the flight, capped at
    // the take-off speed (PointDown MM2): it corrects a jump, it doesn't
    // fly the character around.
    glm::vec3 h = flat(vel);
    glm::vec3 wish = flat(in.move);
    const float amount = std::min(1.0f, glm::length(wish));
    if (amount > 0.05f) {
        wish = glm::normalize(wish);
        h += wish * (s.airAcceleration * amount * dt);
        const float cap = std::max(m_airEntrySpeed, s.airSpeedMin);
        if (glm::length(h) > cap) h = glm::normalize(h) * cap;
        // The body faces where we meant to go; a wall that deflects the
        // velocity doesn't turn the head.
        m_facing = turnToward(m_facing, wish, s.airTurnRate * dt);
    }
    RigidWorld::CharacterInput ci;
    ci.move = h;
    ci.airSteer = 1e6f;
    // Falling: heavier; still rising from a jump whose button is let go: a lower hop.
    ci.gravityScale = vel.y < 0.0f ? s.fallGravity : (m_inJump ? (in.upHeld || m_chargedJump ? s.riseGravity : s.shortHopGravity) : 1.0f);
    m_world.setCharacterInput(m_id, ci);
}

// ---------------------------------------------------------------------------
// Vault / climb: scripted, kinematic, along a checked path
// ---------------------------------------------------------------------------

void Locomotion::startTraversal(State st, const Obstacle& o) {
    const Settings& s = m_settings;
    if (st == State::Climb && s.traversal == TraversalStyle::Als && startMantle(o, m_state == State::Air, m_state == State::Hang)) return;
    m_mantle.stop();
    m_obstacle = o;
    m_start = m_world.characterPosition(m_id);
    m_startFacing = m_facing;
    // Where the body is when the hands are on the top edge.
    m_wallPoint = glm::vec3(o.face.x, m_start.y, o.face.z) + o.normal * (s.radius + 0.05f);
    const float entry = std::max(m_measuredSpeed, m_speed);
    if (st == State::Vault) {
        const glm::vec3 d = flat(o.target - m_start);
        const float dist = glm::length(d);
        // Fast approach = quick vault that keeps the momentum (speed vault).
        m_duration = std::clamp(dist / std::max(entry, 2.5f), s.vaultMinTime, s.vaultMaxTime);
        m_exitSpeed = std::max(entry * 0.9f, s.runSpeed * 0.5f);
        // Arc over the top: raise the peak until the feet clear both
        // edges (hands on top, legs tucked: a little under the top is fine).
        const float yl = o.target.y - m_start.y;
        const float topRel = o.height;
        const float frontX = std::max(0.05f, glm::dot(flat(o.face - m_start), glm::normalize(d)));
        const float backX = std::min(dist - 0.05f, frontX + o.depth);
        float overshoot = std::max(0.05f, topRel + s.vaultClearance - yl);
        for (int i = 0; i < 16; ++i) {
            m_arc = leapParabola(dist, yl, overshoot);
            auto y = [&](float x) { return m_arc.x * x * x + m_arc.y * x; };
            if (y(frontX) >= topRel - 0.1f && y(backX) >= topRel - 0.1f) break;
            overshoot += 0.08f;
        }
        m_vaultWarp.stop();
        if (s.traversal == TraversalStyle::Als && s.vaultWarp && s.vaultWarp->path.size() > 1 && dist > 1e-3f) {
            // Motion warping: the clip's own rise and fall (scaled to this
            // fence), bent so the body is at the near edge when the hands
            // land, past the far edge when they leave, on the floor beyond
            // when the feet land. The clip plays in the time the run-up
            // speed gives, like the arc.
            const WarpTrack& t = *s.vaultWarp;
            const glm::vec3 dir = d / dist;
            const WarpWindow* floor = t.window("backFloor");
            m_vaultWarpLength = floor ? floor->end : t.duration();
            const float made = t.obstacleHeight > 0.05f ? t.obstacleHeight : std::max(0.1f, t.peak());
            const float scale = std::clamp(topRel / made, 0.3f, 2.0f);
            const float front = std::max(0.05f, frontX - (s.radius + 0.05f));
            const float back = std::clamp(frontX + o.depth + s.radius + 0.05f, front + 0.05f, std::max(front + 0.05f, dist - 0.05f));
            m_vaultWarp.start(s.vaultWarp, m_start, yawOf(dir),
                              { { "frontLedge", m_start + dir * front, WarpRight | WarpForward },
                                { "backLedge", m_start + dir * back, WarpRight | WarpForward },
                                { "backFloor", o.target, WarpAll } },
                              scale);
        }
    } else {
        m_duration = s.climbTime * (0.6f + 0.4f * std::clamp(o.height / s.sprintSensor.maxHeight, 0.0f, 1.0f));
        m_exitSpeed = 0.0f;
    }
    m_hangVault = false;
    m_world.setCharacterKinematic(m_id, true);
    m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
    enter(st);
}

void Locomotion::updateTraversal(float dt) {
    const Settings& s = m_settings;
    if (m_state == State::Climb && m_mantle.active()) {
        updateMantle(dt);
        return;
    }
    const float t = traversalProgress();
    const glm::vec3 in = -m_obstacle.normal;
    // Correction window: square up to the obstacle.
    const float c = smooth(m_stateTime / std::max(1e-3f, s.correctionTime));
    m_facing = dirOf(yawOf(m_startFacing) + angleBetween(yawOf(m_startFacing), yawOf(in)) * c);

    glm::vec3 p;
    if (m_state == State::Vault && m_hangVault) {
        // Pull up at the wall until the feet are level with the top, then
        // over (tucked, never below the top until past its far side) and
        // down to the floor beyond, falling faster as it goes.
        const float topY = m_obstacle.face.y + 0.03f;
        const float split = hangVaultSplit;
        if (t < split) {
            const float u = smooth(t / split);
            p = m_start;
            p.y = glm::mix(m_start.y, topY, u);
        } else {
            const float u = (t - split) / (1.0f - split);
            const glm::vec3 d = flat(m_obstacle.target - m_start);
            const float across = glm::dot(flat(m_obstacle.face - m_start), glm::normalize(d)) + m_obstacle.depth + 0.05f;
            const float uBack = std::clamp(across / std::max(glm::length(d), 1e-3f), 0.1f, 0.9f);
            p = m_start + d * u;
            p.y = u < uBack ? topY + 0.15f * std::sin(glm::pi<float>() * u / uBack)
                            : topY + (m_obstacle.target.y - topY) * ((u - uBack) / (1.0f - uBack)) * ((u - uBack) / (1.0f - uBack));
        }
    } else if (m_state == State::Vault && m_vaultWarp.active()) {
        p = m_vaultWarp.at(vaultClipTime());
    } else if (m_state == State::Vault) {
        // Constant horizontal speed (momentum), parabolic height.
        const glm::vec3 d = flat(m_obstacle.target - m_start);
        const float x = glm::length(d) * t;
        p = m_start + d * t;
        p.y = m_start.y + m_arc.x * x * x + m_arc.y * x;
    } else {
        // Up to the edge (hands on top, feet walking the wall), then over.
        const float topY = m_obstacle.target.y;
        const float split = 0.6f;
        if (t < split) {
            const float u = smooth(t / split);
            p = glm::mix(m_start, m_wallPoint, std::min(1.0f, u * 2.0f));
            p.y = glm::mix(m_start.y, topY + 0.03f, u);
        } else {
            const float u = smooth((t - split) / (1.0f - split));
            p = glm::mix(glm::vec3(m_wallPoint.x, topY + 0.03f, m_wallPoint.z), m_obstacle.target, u);
        }
    }
    m_world.moveCharacter(m_id, p);

    if (t >= 1.0f) {
        m_vaultWarp.stop();
        m_world.moveCharacter(m_id, m_obstacle.target);
        m_world.setCharacterKinematic(m_id, false);
        m_moveDir = in;
        m_speed = m_exitSpeed;
        m_world.setCharacterVelocity(m_id, in * m_exitSpeed);
        RigidWorld::CharacterInput ci;
        ci.move = in * m_exitSpeed;
        m_world.setCharacterInput(m_id, ci);
        m_landed = true;
        m_fallHeight = 0.0f;
        m_sinceGrounded = 0.0f;
        enter(State::Ground);
    }
}

// ---------------------------------------------------------------------------
// ALS mantle (TraversalStyle::Als): ALS-Community's MantleStart and
// MantleUpdate (MIT; khy/Mantle.h) on our checked climb. The probe found
// the top and checked the room; the mantle decides how the body gets there.
// ---------------------------------------------------------------------------

bool Locomotion::startMantle(const Obstacle& o, bool inAir, bool fromHang) {
    const Settings& s = m_settings;
    // A ledge moving fast isn't mantled ALS's way: the fixed path climbs it.
    if (o.base != RigidWorld::kNoBody && glm::length(m_world.velocity(o.base)) > s.mantleMaxBaseSpeed) return false;
    const glm::vec3 in = -o.normal;
    m_obstacle = o;
    m_start = m_world.characterPosition(m_id);
    m_startFacing = m_facing;
    m_wallPoint = glm::vec3(o.face.x, m_start.y, o.face.z) + o.normal * (s.radius + 0.05f);
    // ALS step 2: the target relative to what it stands on, so a moving
    // ledge carries it.
    m_mantleBase = o.base;
    if (m_mantleBase != RigidWorld::kNoBody) {
        const glm::mat4 toLocal = glm::inverse(m_world.transform(m_mantleBase));
        m_mantleLocal = glm::vec3(toLocal * glm::vec4(o.target, 1.0f));
        m_mantleLocalIn = glm::mat3(toLocal) * in;
    } else {
        m_mantleLocal = o.target;
        m_mantleLocalIn = in;
    }
    const MantleSet& set = s.mantles ? *s.mantles : defaultMantles();
    const MantleType type = chooseMantle(set, o.height, inAir, fromHang);
    const float wall = std::max(0.0f, glm::dot(flat(o.target - m_wallPoint), in)); // target feet in from the body at the wall
    m_mantle.start(s.mantles, type, o.height, m_start, yawOf(m_facing), o.target, yawOf(in), wall);
    m_duration = m_mantle.duration();
    m_exitSpeed = 0.0f;
    m_hangVault = false;
    m_world.setCharacterKinematic(m_id, true);
    m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
    enter(State::Climb);
    return true;
}

void Locomotion::mantleTarget(glm::vec3& feet, float& yaw) const {
    glm::vec3 in = m_mantleLocalIn;
    feet = m_mantleLocal;
    if (m_mantleBase != RigidWorld::kNoBody) {
        const glm::mat4 m = m_world.transform(m_mantleBase);
        feet = glm::vec3(m * glm::vec4(m_mantleLocal, 1.0f));
        in = glm::mat3(m) * m_mantleLocalIn;
    }
    in = flat(in);
    yaw = glm::length(in) > 1e-4f ? yawOf(in) : yawOf(m_facing);
}

void Locomotion::updateMantle(float dt) {
    glm::vec3 target;
    float yaw = 0.0f;
    mantleTarget(target, yaw);
    const MantleMotion::Pose p = m_mantle.update(dt, target, yaw);
    m_facing = dirOf(p.yaw);
    m_world.moveCharacter(m_id, p.feet);
    if (!m_mantle.finished()) return;
    // ALS MantleEnd: walking again, on the top (riding it if it moves).
    // Warped, the clip's travel decides where on the top the feet are.
    const bool warped = m_mantle.warping();
    m_mantle.stop();
    if (warped && m_world.capsuleFits(p.feet + glm::vec3(0, 0.02f, 0), m_settings.height, m_settings.radius)) target = p.feet;
    m_obstacle.target = target;
    m_world.moveCharacter(m_id, target);
    m_world.setCharacterKinematic(m_id, false);
    const glm::vec3 carry = m_mantleBase != RigidWorld::kNoBody ? m_world.velocity(m_mantleBase) : glm::vec3(0.0f);
    m_world.setCharacterVelocity(m_id, carry);
    m_world.setCharacterInput(m_id, RigidWorld::CharacterInput{});
    m_moveDir = dirOf(yaw);
    m_facing = m_moveDir;
    m_speed = 0.0f;
    m_landed = true;
    m_fallHeight = 0.0f;
    m_sinceGrounded = 0.0f;
    enter(State::Ground);
}

// ---------------------------------------------------------------------------
// Ledge hang and shimmy (*Ledge actions*)
// ---------------------------------------------------------------------------

bool Locomotion::findEdge(const glm::vec3& feet, const glm::vec3& normal, float topY, glm::vec3& outFeet, glm::vec3& outEdge,
                          glm::vec3& outNormal) const {
    const Settings& s = m_settings;
    // The wall, at chest height below the top.
    const glm::vec3 in = -normal;
    const glm::vec3 chest(feet.x, topY - 0.3f, feet.z);
    RigidWorld::RayHit wall = m_world.raycast(chest + normal * 0.2f, in, s.radius + 1.2f); // a grab starts up to a sensor reach away
    if (!wall.hit || std::abs(wall.normal.y) > 0.64f) return false;
    glm::vec3 n = flat(wall.normal);
    if (glm::length(n) < 1e-3f) return false;
    n = glm::normalize(n);
    if (glm::dot(n, normal) < 0.7f) return false; // a corner, not the same wall
    // The top, just in from the face.
    const glm::vec3 over = wall.point - n * 0.12f;
    RigidWorld::RayHit top = m_world.raycast(glm::vec3(over.x, topY + 0.5f, over.z), glm::vec3(0, -1, 0), 0.5f + s.hangTopTolerance + 0.3f);
    if (!top.hit || top.normal.y < 0.64f || std::abs(top.point.y - topY) > s.hangTopTolerance) return false;
    outNormal = n;
    outEdge = glm::vec3(wall.point.x, top.point.y, wall.point.z);
    outFeet = glm::vec3(wall.point.x, top.point.y - s.hangReach, wall.point.z) + n * (s.radius + 0.05f);
    return true;
}

bool Locomotion::tryHang(const Input& in) {
    const Settings& s = m_settings;
    if (!s.traverse) return false;
    if (m_regrab > 0.0f) return false;
    const glm::vec3 look = glm::normalize(flat(in.move));
    const glm::vec3 feet = m_world.characterPosition(m_id);
    // The wall below where a hangable top would be, then its top.
    const glm::vec3 low = feet + glm::vec3(0.0f, s.hangMinHeight - 0.2f, 0.0f);
    RigidWorld::RayHit wall = m_world.raycast(low, look, s.radius + s.airSensor.reach);
    if (!wall.hit || std::abs(wall.normal.y) > 0.64f) return false;
    glm::vec3 n = flat(wall.normal);
    if (glm::length(n) < 1e-3f) return false;
    n = glm::normalize(n);
    if (glm::dot(look, -n) < 0.55f) return false; // heading into it, not along it
    const float highest = s.hangReach + 0.3f;
    const glm::vec3 over = wall.point - n * 0.12f;
    RigidWorld::RayHit top = m_world.raycast(glm::vec3(over.x, feet.y + highest + 0.05f, over.z), glm::vec3(0, -1, 0),
                                             highest + 0.05f - (s.hangMinHeight - 0.2f));
    if (!top.hit || top.normal.y < 0.64f) return false;
    const float h = top.point.y - feet.y;
    if (h < s.hangMinHeight || h > highest) return false;
    Obstacle o;
    o.kind = Obstacle::Kind::Climb;
    o.face = wall.point;
    o.normal = n;
    o.height = h;
    o.target = glm::vec3(over.x, top.point.y, over.z);
    glm::vec3 f, e, nn;
    if (!findEdge(feet, n, top.point.y, f, e, nn)) return false;
    startHang(o);
    return true;
}

void Locomotion::startHang(const Obstacle& o) {
    glm::vec3 feet, edge, n;
    if (!findEdge(m_world.characterPosition(m_id), o.normal, o.target.y, feet, edge, n)) return;
    m_obstacle = o;
    m_obstacle.normal = n;
    m_start = m_world.characterPosition(m_id);
    m_startFacing = m_facing;
    m_hangFeet = feet;
    m_hangEdge = edge;
    m_shimmy = 0.0f;
    m_holdSign = 0.0f;
    m_enterTime = 0.0f;
    m_speed = 0.0f;
    m_world.setCharacterKinematic(m_id, true);
    m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
    enter(State::Hang);
}

float Locomotion::ladderLength() const { return glm::length(m_ladder.top - m_ladder.base); }

glm::vec3 Locomotion::ladderFeet(float s) const {
    const float len = std::max(1e-3f, ladderLength());
    const glm::vec3 axis = (m_ladder.top - m_ladder.base) / len;
    glm::vec3 perp = m_ladder.out - axis * glm::dot(m_ladder.out, axis); // off the ladder's plane, the climber's side
    perp = glm::dot(perp, perp) > 1e-8f ? glm::normalize(perp) : m_ladder.out;
    // The feet on the rung at s, the capsule standing off it; its bottom under the rung by the sole's own depth.
    return m_ladder.base + axis * s + perp * m_settings.ladderStandOff;
}

bool Locomotion::mountLadder(const Ladder& ladder, float mountReach) {
    Ladder l = ladder;
    l.out.y = 0.0f;
    if (glm::dot(l.out, l.out) < 1e-8f) return false;
    l.out = glm::normalize(l.out);
    const float len = glm::length(l.top - l.base);
    if (len < l.rungSpacing * 3.0f) return false;
    const glm::vec3 feet = m_world.characterPosition(m_id);
    const glm::vec3 d = feet - l.base;
    if (glm::length(glm::vec2(d.x, d.z)) > mountReach + l.halfWidth) return false;
    if (m_sliding) endSlide();
    m_ladder = l;
    const glm::vec3 axis = (l.top - l.base) / len;
    const float sMax = len - std::max(l.stepOffAt, 1.2f);
    m_ladderS = std::clamp(glm::dot(d, axis), 0.0f, std::max(0.0f, sMax));
    m_ladderV = 0.0f;
    m_ladderExit = -1.0f;
    m_ladderIn = 0.0f;
    m_start = feet;
    m_startFacing = m_facing;
    m_speed = 0.0f;
    m_world.setCharacterKinematic(m_id, true);
    m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
    m_mantle.stop();
    m_obstacle = Obstacle{};
    m_obstacle.normal = l.out; // loseGrip() pushes off it this way
    enter(State::Ladder);
    return true;
}

void Locomotion::updateLadder(const Input& in, float dt) {
    const Settings& s = m_settings;
    const float len = ladderLength();
    const glm::vec3 axis = (m_ladder.top - m_ladder.base) / std::max(1e-3f, len);
    glm::vec3 toward = -m_ladder.out; // facing the ladder
    auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    // Stepping off the top: up over the rails' top to where it leans, then forward onto it.
    if (m_ladderExit >= 0.0f) {
        m_ladderExit = std::min(1.0f, m_ladderExit + dt / std::max(0.1f, s.ladderStepOffTime));
        const float u = m_ladderExit;
        glm::vec3 at = m_start;
        at.y = glm::mix(m_start.y, std::max(m_start.y, m_ladderLand.y), smooth(u * 1.7f)) + 0.12f * std::sin(glm::pi<float>() * u);
        const float h = smooth((u - 0.25f) / 0.75f);
        at.x = glm::mix(m_start.x, m_ladderLand.x, h);
        at.z = glm::mix(m_start.z, m_ladderLand.z, h);
        m_world.moveCharacter(m_id, at);
        if (u >= 1.0f) {
            m_world.setCharacterKinematic(m_id, false);
            m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
            m_ladderExit = -1.0f;
            m_landed = true;
            m_fallHeight = 0.0f;
            enter(State::Ground);
        }
        return;
    }
    // "Go up" on the ladder: jumps back off it.
    if (in.goUp && m_ladderIn >= 1.0f) {
        m_world.setCharacterKinematic(m_id, false);
        m_world.setCharacterVelocity(m_id, m_ladder.out * s.jumpBackSpeed * 0.6f + glm::vec3(0.0f, s.jumpSpeed * 0.4f, 0.0f));
        m_facing = m_ladder.out;
        m_moveDir = m_ladder.out;
        m_jumpedFromGround = true;
        m_sinceGrounded = s.coyoteTime + 1.0f;
        m_regrab = s.regrabDelay;
        m_jumped = true;
        enter(State::Air);
        return;
    }
    // The stick toward the ladder climbs, away goes down.
    const glm::vec3 mv(in.move.x, 0.0f, in.move.z);
    const float climb = std::clamp(glm::dot(mv, toward), -1.0f, 1.0f);
    const float want = std::abs(climb) > 0.2f ? climb * s.ladderClimbSpeed : 0.0f;
    m_ladderV += (want - m_ladderV) * (1.0f - std::exp(-dt * 10.0f));
    const float sMax = len - std::max(m_ladder.stepOffAt, 1.2f);
    m_ladderS += m_ladderV * dt;
    m_facing = toward;
    m_moveDir = toward;
    if (m_ladderS <= 0.0f && climb < -0.5f && m_ladderIn >= 1.0f) { // down at the foot: off onto the ground
        m_ladderS = 0.0f;
        m_world.moveCharacter(m_id, ladderFeet(0.0f));
        m_world.setCharacterKinematic(m_id, false);
        m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
        m_ladderV = 0.0f;
        enter(State::Ground);
        return;
    }
    m_ladderS = std::clamp(m_ladderS, 0.0f, std::max(0.0f, sMax));
    if (m_ladderS >= sMax - 1e-3f && climb > 0.5f && m_ladder.stepOffAt > 0.0f && m_ladderIn >= 1.0f) {
        // Over the top: the surface it leans on, a step in past the rails, with room for the capsule.
        const glm::vec3 lean = m_ladder.top - axis * m_ladder.stepOffAt;
        glm::vec3 land = lean + toward * (s.radius + 0.25f);
        const RigidWorld::RayHit down = m_world.raycast(land + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 2.0f);
        if (down.hit && down.normal.y > 0.6f && m_world.capsuleFits(down.point + glm::vec3(0.0f, 0.02f, 0.0f), s.height, s.radius)) {
            m_ladderLand = down.point + glm::vec3(0.0f, 0.02f, 0.0f);
            m_start = m_world.characterPosition(m_id);
            m_ladderExit = 0.0f;
            m_ladderV = 0.0f;
            return;
        }
        m_ladderV = 0.0f;
    }
    glm::vec3 at = ladderFeet(m_ladderS);
    if (m_ladderIn < 1.0f) { // onto the ladder from where it was mounted
        m_ladderIn = std::min(1.0f, m_ladderIn + dt / std::max(0.05f, s.ladderMountTime));
        at = glm::mix(m_start, at, smooth(m_ladderIn));
    }
    m_world.moveCharacter(m_id, at);
}

bool Locomotion::loseGrip() {
    if (m_state == State::Ground || m_state == State::Air) return false;
    letGo();
    return true;
}

void Locomotion::letGo() {
    const glm::vec3 feet = m_world.characterPosition(m_id);
    m_world.setCharacterKinematic(m_id, false);
    m_world.setCharacterVelocity(m_id, m_obstacle.normal * m_settings.dropPush);
    m_airEntrySpeed = 0.0f;
    m_airPeak = feet.y;
    m_jumpedFromGround = true; // no coyote jump off a ledge you let go of
    m_sinceGrounded = m_settings.coyoteTime + 1.0f;
    m_regrab = m_settings.regrabDelay;
    m_shimmy = 0.0f;
    enter(State::Air);
}

void Locomotion::jumpBack() {
    const Settings& s = m_settings;
    const glm::vec3 n = m_obstacle.normal;
    const glm::vec3 feet = m_world.characterPosition(m_id);
    m_world.setCharacterKinematic(m_id, false);
    m_world.setCharacterVelocity(m_id, n * s.jumpBackSpeed + glm::vec3(0.0f, s.jumpSpeed * 0.8f, 0.0f));
    m_facing = n;
    m_moveDir = n;
    m_speed = s.jumpBackSpeed;
    m_airEntrySpeed = s.jumpBackSpeed;
    m_airPeak = feet.y;
    m_jumped = true;
    m_jumpedFromGround = true;
    m_sinceGrounded = s.coyoteTime + 1.0f;
    m_regrab = s.regrabDelay;
    m_buffer = 0.0f;
    m_shimmy = 0.0f;
    enter(State::Air);
}

bool Locomotion::turnCorner(const glm::vec3& side, glm::vec3& outFeet, glm::vec3& outEdge, glm::vec3& outNormal) const {
    const Settings& s = m_settings;
    const glm::vec3 n = m_obstacle.normal;
    const float topY = m_hangEdge.y;
    const glm::vec3 feet = m_hangFeet;
    auto fits = [&](const glm::vec3& f) { return m_world.capsuleFits(f + glm::vec3(0, 0.02f, 0), s.height, s.radius); };
    // Inside corner: a wall straight ahead along the edge.
    const glm::vec3 chest(feet.x, topY - 0.3f, feet.z);
    RigidWorld::RayHit ahead = m_world.raycast(chest, side, s.radius + 0.35f);
    if (ahead.hit && std::abs(ahead.normal.y) < 0.64f) {
        glm::vec3 hn = flat(ahead.normal);
        if (glm::length(hn) > 1e-3f && glm::dot(glm::normalize(hn), -side) > 0.7f) {
            hn = glm::normalize(hn);
            if (findEdge(feet, hn, topY, outFeet, outEdge, outNormal) && fits(outFeet)) return true;
        }
        return false; // blocked by something that isn't a ledge
    }
    // Outside corner: past the end, the wall's side face.
    const glm::vec3 around = feet + side * (s.radius + 0.1f) - n * (s.radius + 0.35f);
    if (findEdge(around, side, topY, outFeet, outEdge, outNormal) && fits(outFeet)) return true;
    return false;
}

void Locomotion::updateHang(const Input& in, float dt) {
    const Settings& s = m_settings;
    const glm::vec3 n = m_obstacle.normal;
    m_facing = -n;
    // Pull in to the hang position first (after a grab or a corner).
    const float pull = m_enterTime > 0.0f ? m_enterTime : s.hangEnterTime;
    if (m_stateTime < pull) {
        const float u = smooth(m_stateTime / pull);
        m_world.moveCharacter(m_id, glm::mix(m_start, m_hangFeet, u));
        return;
    }
    if (in.crouch) {
        letGo();
        return;
    }
    if (m_buffer > 0.0f) {
        // Pushing away from the wall: jump back off it.
        if (glm::dot(flat(in.move), n) > 0.5f) {
            jumpBack();
            return;
        }
        // Pushing sideways: leap across to the next edge that way.
        const glm::vec3 alongWall = glm::normalize(glm::cross(-n, glm::vec3(0, 1, 0)));
        const float sideways = glm::dot(flat(in.move), alongWall);
        if (std::abs(sideways) > 0.5f && tryLeap(alongWall * (sideways > 0.0f ? 1.0f : -1.0f))) return;
        // Climb up from here: the same checked climb as from the ground.
        Sensor reach{ s.radius + 0.5f, s.hangReach + 0.3f };
        Obstacle o = probe(-n, reach);
        if (o.kind != Obstacle::Kind::None && m_world.capsuleFits(o.target + glm::vec3(0, 0.02f, 0), s.height, s.radius)) {
            m_buffer = 0.0f;
            startTraversal(State::Climb, o);
            return;
        }
        // Nothing to stand on up there: an edge above to leap up to, or
        // (a wall too thin to stand on) over it, down the far side.
        if (tryLeap(glm::vec3(0.0f))) return;
        if (o.kind == Obstacle::Kind::None && tryHangVault()) return;
    }
    // Shimmy: the sideways part of the input, one checked step at a time.
    // Around a corner the same held input keeps going the same way along
    // the ledge, though it no longer points along the new wall.
    const glm::vec3 right = glm::normalize(glm::cross(-n, glm::vec3(0, 1, 0)));
    const float amount = glm::length(flat(in.move));
    float side = glm::dot(flat(in.move), right);
    if (amount < 0.2f) m_holdSign = 0.0f;
    else if (std::abs(side) > 0.2f) m_holdSign = side > 0.0f ? 1.0f : -1.0f;
    else if (m_holdSign != 0.0f && amount > 0.5f) side = m_holdSign * amount;
    m_shimmy = 0.0f;
    glm::vec3 feet = m_hangFeet;
    if (std::abs(side) > 0.2f) {
        const float v = s.shimmySpeed * std::clamp(side, -1.0f, 1.0f);
        const glm::vec3 next = m_hangFeet + right * (v * dt);
        glm::vec3 f, e, nn;
        if (findEdge(next, n, m_hangEdge.y, f, e, nn) && m_world.capsuleFits(f + glm::vec3(0, 0.02f, 0), s.height, s.radius)) {
            m_hangFeet = f;
            m_hangEdge = e;
            m_obstacle.normal = nn;
            m_shimmy = v;
            feet = f;
        } else if (turnCorner(right * (v > 0.0f ? 1.0f : -1.0f), f, e, nn)) {
            m_start = m_world.characterPosition(m_id);
            m_hangFeet = f;
            m_hangEdge = e;
            m_obstacle.normal = nn;
            m_shimmy = v;
            m_enterTime = s.cornerTime;
            enter(State::Hang);
            return;
        }
    }
    m_world.moveCharacter(m_id, feet);
}

// ---------------------------------------------------------------------------
// Ledge leaps
// ---------------------------------------------------------------------------

bool Locomotion::findLeap(const glm::vec3& side, glm::vec3& outFeet, glm::vec3& outEdge, glm::vec3& outNormal) const {
    const Settings& s = m_settings;
    const glm::vec3 n = m_obstacle.normal;
    const float topY = m_hangEdge.y;
    auto fits = [&](const glm::vec3& f) { return m_world.capsuleFits(f + glm::vec3(0, 0.02f, 0), s.height, s.radius); };
    // The top under a point on the wall's line, from above the highest
    // edge in reach down to the lowest.
    auto topAt = [&](const glm::vec3& edgePoint, float& y) {
        const glm::vec3 over = edgePoint - n * 0.12f;
        const float from = topY + s.leapUp + 0.3f;
        RigidWorld::RayHit h = m_world.raycast(glm::vec3(over.x, from, over.z), glm::vec3(0, -1, 0), s.leapUp + s.leapDown + 0.6f);
        if (!h.hit || h.distance < 0.02f || h.normal.y < 0.64f) return false;
        y = h.point.y;
        return y >= topY - s.leapDown && y <= topY + s.leapUp;
    };
    if (glm::length(side) < 0.5f) {
        // Straight up: an edge above this one, on the same wall.
        float y = 0.0f;
        if (!topAt(m_hangEdge, y) || y < topY + 0.4f) return false;
        const glm::vec3 feet = m_hangFeet + glm::vec3(0.0f, y - topY, 0.0f);
        return findEdge(feet, n, y, outFeet, outEdge, outNormal) && fits(outFeet);
    }
    // Sideways: past the end of this edge (shimmying covers the rest),
    // the nearest edge within reach.
    const float step = 0.15f;
    bool gap = false;
    for (const float d : khy::steps<float>(step, s.leapReach + 1e-3f, step)) {
        glm::vec3 f, e, nn;
        const glm::vec3 feet = m_hangFeet + side * d;
        if (!gap) {
            if (findEdge(feet, n, topY, f, e, nn)) continue; // still this ledge
            gap = true;
        }
        float y = 0.0f;
        if (!topAt(m_hangEdge + side * d, y)) continue;
        if (d < 0.4f && std::abs(y - topY) < s.hangTopTolerance) continue; // a crack, not a gap
        if (findEdge(feet + glm::vec3(0.0f, y - topY, 0.0f), n, y, f, e, nn) && fits(f)) {
            // Nudge in a little so the hands land on the edge, not its end.
            glm::vec3 f2, e2, n2;
            const glm::vec3 inward = f + side * (s.radius + 0.1f);
            if (findEdge(inward, nn, e.y, f2, e2, n2) && fits(f2)) { f = f2; e = e2; nn = n2; }
            outFeet = f;
            outEdge = e;
            outNormal = nn;
            return true;
        }
    }
    return false;
}

bool Locomotion::tryLeap(const glm::vec3& side) {
    glm::vec3 feet, edge, n;
    if (!findLeap(side, feet, edge, n)) return false;
    // Room along the way: the body at the middle of the arc.
    const Settings& s = m_settings;
    const glm::vec3 from = m_world.characterPosition(m_id);
    const glm::vec3 mid = glm::mix(from, feet, 0.5f) + glm::vec3(0.0f, s.leapOvershoot * 0.5f, 0.0f);
    if (!m_world.capsuleFits(mid, s.height, s.radius)) return false;
    m_start = from;
    m_hangFeet = feet;
    m_hangEdge = edge;
    m_leapNormal = n;
    m_buffer = 0.0f;
    m_shimmy = 0.0f;
    m_jumped = true;
    m_wallClimb = false;
    enter(State::Leap);
    return true;
}

// Wall climb: running into a wall whose top is too high to climb straight
// but within wallClimbMaxHeight, "go up" runs up it to hang from the top.
bool Locomotion::tryWallClimb(const Input& in) {
    const Settings& s = m_settings;
    const glm::vec3 wish = flat(in.move);
    if (glm::length(wish) < 0.5f || m_measuredSpeed < s.wallClimbMinSpeed) return false;
    const glm::vec3 look = glm::normalize(wish);
    const glm::vec3 feet = m_world.characterPosition(m_id);
    RigidWorld::RayHit wall = m_world.raycast(feet + glm::vec3(0.0f, 1.2f, 0.0f), look, s.radius + s.wallClimbReach);
    if (!wall.hit || std::abs(wall.normal.y) > 0.64f) return false;
    glm::vec3 n = flat(wall.normal);
    if (glm::length(n) < 1e-3f) return false;
    n = glm::normalize(n);
    if (glm::dot(look, -n) < 0.7f) return false; // at it, not along it
    // Its top: above what a climb reaches, within what a run-up does.
    const glm::vec3 over = wall.point - n * 0.12f;
    RigidWorld::RayHit top = m_world.raycast(glm::vec3(over.x, feet.y + s.wallClimbMaxHeight + 0.05f, over.z), glm::vec3(0, -1, 0),
                                             s.wallClimbMaxHeight + 0.05f - s.sprintSensor.maxHeight);
    if (!top.hit || top.distance < 0.02f || top.normal.y < 0.64f) return false;
    const float h = top.point.y - feet.y;
    if (h <= s.sprintSensor.maxHeight || h > s.wallClimbMaxHeight) return false;
    // One wall all the way up (feet on it the whole climb): no gap
    // between a low wall and a beam above it.
    for (const float y : khy::stepsBelow<float>(1.7f, h - 0.3f, 0.5f)) {
        RigidWorld::RayHit up = m_world.raycast(glm::vec3(feet.x, feet.y + y, feet.z), look, s.radius + s.wallClimbReach + 0.3f);
        if (!up.hit || std::abs(up.distance - wall.distance) > 0.3f) return false;
    }
    glm::vec3 hangFeet, edge, nn;
    if (!findEdge(feet, n, top.point.y, hangFeet, edge, nn)) return false;
    // Room for the body all the way up the wall.
    for (float k : { 0.35f, 0.7f })
        if (!m_world.capsuleFits(glm::mix(feet, hangFeet, k) + glm::vec3(0.0f, 0.02f, 0.0f), s.height, s.radius)) return false;
    if (!m_world.capsuleFits(hangFeet + glm::vec3(0.0f, 0.02f, 0.0f), s.height, s.radius)) return false;
    m_obstacle = Obstacle{};
    m_obstacle.kind = Obstacle::Kind::Climb;
    m_obstacle.face = wall.point;
    m_obstacle.normal = nn;
    m_obstacle.height = h;
    m_obstacle.target = glm::vec3(over.x, top.point.y, over.z);
    m_start = feet;
    m_hangFeet = hangFeet;
    m_hangEdge = edge;
    m_leapNormal = nn;
    m_buffer = 0.0f;
    m_shimmy = 0.0f;
    m_speed = 0.0f;
    m_jumped = true;
    m_wallClimb = true;
    m_world.setCharacterKinematic(m_id, true);
    m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
    enter(State::Leap);
    return true;
}

// Hang vault: hanging from a wall too thin to stand on, with a floor on
// the far side and room over the top: pull up and over, down to it.
bool Locomotion::tryHangVault() {
    const Settings& s = m_settings;
    const glm::vec3 n = m_obstacle.normal, in = -n;
    const glm::vec3 edge = m_hangEdge;
    const float topY = edge.y;
    // Across the top until it drops away (a thin wall, not a platform).
    float depth = -1.0f;
    for (const float d : khy::steps<float>(0.1f, s.vaultMaxDepth + 0.1f, 0.1f)) {
        const glm::vec3 p = edge + in * (0.05f + d);
        if (!m_world.raycast(glm::vec3(p.x, topY + 0.3f, p.z), glm::vec3(0, -1, 0), 0.45f).hit) {
            depth = d;
            break;
        }
    }
    if (depth < 0.0f) return false;
    const glm::vec3 land = edge + in * (0.05f + depth + s.radius + 0.35f);
    RigidWorld::RayHit floor = m_world.raycast(glm::vec3(land.x, topY + 0.2f, land.z), glm::vec3(0, -1, 0), s.hangVaultMaxDrop + 0.2f);
    if (!floor.hit || floor.normal.y < 0.7f) return false;
    const glm::vec3 feetThere(land.x, floor.point.y + 0.01f, land.z);
    const glm::vec3 overTop = edge + in * (0.05f + depth * 0.5f);
    if (!m_world.capsuleFits(glm::vec3(overTop.x, topY + 0.05f, overTop.z), 0.9f, s.radius) ||
        !m_world.capsuleFits(feetThere + glm::vec3(0, 0.02f, 0), s.height, s.radius))
        return false;
    const glm::vec3 feet = m_world.characterPosition(m_id);
    m_obstacle.kind = Obstacle::Kind::Vault;
    m_obstacle.face = edge;
    m_obstacle.height = topY - feet.y;
    m_obstacle.depth = depth;
    m_obstacle.target = feetThere;
    m_start = feet;
    m_startFacing = in;
    m_wallPoint = feet;
    m_duration = s.hangVaultTime;
    m_exitSpeed = s.runSpeed * 0.4f;
    m_buffer = 0.0f;
    m_shimmy = 0.0f;
    m_hangVault = true;
    m_vaultWarp.stop();
    enter(State::Vault);
    return true;
}

void Locomotion::updateLeap() {
    const Settings& s = m_settings;
    const float t = traversalProgress();
    // Horizontal at a steady pace; height a parabola in t through both
    // ends that rises about leapOvershoot above the higher one (in time,
    // not distance, so a leap straight up works the same way).
    const float dy = m_hangFeet.y - m_start.y;
    const float lift = s.leapOvershoot + std::max(dy, 0.0f) * 0.5f;
    glm::vec3 p = glm::mix(m_start, m_hangFeet, t);
    p.y = m_start.y + dy * t + 4.0f * lift * t * (1.0f - t);
    if (m_wallClimb) {
        // Up the wall: to its foot first, then rising, slowing as the
        // hands reach the top (the run-up's momentum running out).
        p = glm::mix(m_start, m_hangFeet, smooth(std::min(1.0f, t / 0.35f)));
        p.y = m_start.y + dy * (1.0f - (1.0f - t) * (1.0f - t));
    }
    m_facing = -m_leapNormal;
    m_world.moveCharacter(m_id, p);
    if (t >= 1.0f) {
        m_obstacle.normal = m_leapNormal;
        m_obstacle.target = m_hangEdge;
        m_start = m_hangFeet;
        m_enterTime = 1e-3f; // already there
        m_holdSign = 0.0f;
        m_world.moveCharacter(m_id, m_hangFeet);
        enter(State::Hang);
    }
}

// ---------------------------------------------------------------------------
// Wall run
// ---------------------------------------------------------------------------

bool Locomotion::tryWallRun(const Input& in) {
    const Settings& s = m_settings;
    const glm::vec3 vel = m_world.characterVelocity(m_id);
    const glm::vec3 h = flat(vel);
    const float speed = glm::length(h);
    if (speed < s.wallRunMinSpeed || vel.y < -3.0f || m_stateTime < 0.08f) return false;
    const glm::vec3 wish = flat(in.move);
    if (glm::length(wish) < 0.5f) return false;
    const glm::vec3 dir = h / speed;
    if (glm::dot(glm::normalize(wish), dir) < 0.5f) return false; // still asking to run that way
    const glm::vec3 feet = m_world.characterPosition(m_id);
    // Off the ground a little: not a wall beside a kerb.
    if (m_world.raycast(feet + glm::vec3(0, 0.05f, 0), glm::vec3(0, -1, 0), 0.35f).hit) return false;
    const glm::vec3 right(-dir.z, 0.0f, dir.x);
    for (float sideSign : { 1.0f, -1.0f }) {
        const glm::vec3 look = right * sideSign;
        // A wall beside the body, at the hips and the head both.
        RigidWorld::RayHit hip = m_world.raycast(feet + glm::vec3(0, 0.9f, 0), look, s.radius + s.wallRunReach);
        if (!hip.hit || std::abs(hip.normal.y) > 0.3f) continue;
        RigidWorld::RayHit head = m_world.raycast(feet + glm::vec3(0, 1.6f, 0), look, s.radius + s.wallRunReach + 0.2f);
        if (!head.hit || std::abs(head.normal.y) > 0.3f) continue;
        glm::vec3 n = glm::normalize(flat(hip.normal));
        if (std::abs(glm::dot(dir, n)) > 0.5f) continue; // running into it, not along it
        if (m_wallCooldown > 0.0f && glm::dot(n, m_lastWall) > 0.9f) continue; // the wall just left
        m_wallNormal = n;
        m_wallAlong = glm::normalize(dir - n * glm::dot(dir, n));
        m_wallSpeed = std::max(speed, s.wallRunMinSpeed);
        m_wallVy = std::max(s.wallRunLift, vel.y * 0.7f); // carries most of the take-off up the wall
        m_wallSide = sideSign;
        m_facing = m_wallAlong;
        m_moveDir = m_wallAlong;
        m_world.setCharacterKinematic(m_id, true);
        m_world.setCharacterVelocity(m_id, glm::vec3(0.0f));
        enter(State::WallRun);
        return true;
    }
    return false;
}

void Locomotion::leaveWall(const glm::vec3& velocity, bool jumped) {
    const glm::vec3 feet = m_world.characterPosition(m_id);
    m_world.setCharacterKinematic(m_id, false);
    m_world.setCharacterVelocity(m_id, velocity);
    RigidWorld::CharacterInput ci;
    ci.move = flat(velocity);
    ci.airSteer = 1e6f;
    m_world.setCharacterInput(m_id, ci);
    m_speed = glm::length(flat(velocity));
    if (m_speed > 0.1f) m_moveDir = flat(velocity) / m_speed;
    m_airEntrySpeed = m_speed;
    m_airPeak = feet.y;
    m_jumped = jumped;
    m_jumpedFromGround = true;
    m_sinceGrounded = m_settings.coyoteTime + 1.0f;
    m_lastWall = m_wallNormal;
    m_wallCooldown = m_settings.wallRunCooldown;
    m_buffer = 0.0f;
    enter(State::Air);
}

void Locomotion::updateWallRun(const Input& in, float dt) {
    const Settings& s = m_settings;
    const glm::vec3 n = m_wallNormal;
    const glm::vec3 along = m_wallAlong;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // Wall jump: off the wall, up, keeping most of the run.
    if (m_buffer > 0.0f) {
        const glm::vec3 v = n * s.wallJumpSpeed + along * (m_wallSpeed * 0.8f) + up * (s.jumpSpeed * 0.85f);
        m_facing = glm::normalize(flat(v));
        leaveWall(v, true);
        return;
    }
    // Let go of the stick, or crouch: drop off.
    if (in.crouch || glm::length(flat(in.move)) < 0.3f) {
        leaveWall(along * m_wallSpeed + n * s.dropPush + up * std::min(m_wallVy, 0.0f), false);
        return;
    }
    // Too long on the wall: gravity wins.
    if (m_stateTime > s.wallRunTime) {
        leaveWall(along * m_wallSpeed * 0.8f + n * s.dropPush + up * std::min(m_wallVy, 0.0f), false);
        return;
    }
    m_wallVy -= s.wallRunGravity * dt;
    const glm::vec3 feet = m_world.characterPosition(m_id);
    glm::vec3 next = feet + along * (m_wallSpeed * dt) + up * (m_wallVy * dt);
    // Landing: the floor comes up under the feet.
    if (m_wallVy <= 0.0f) {
        RigidWorld::RayHit floor = m_world.raycast(feet + glm::vec3(0, 0.05f, 0), up * -1.0f, 0.1f - m_wallVy * dt);
        if (floor.hit && floor.normal.y > 0.7f) {
            m_world.moveCharacter(m_id, glm::vec3(next.x, floor.point.y + 0.005f, next.z));
            m_world.setCharacterKinematic(m_id, false);
            m_world.setCharacterVelocity(m_id, along * m_wallSpeed);
            m_speed = m_wallSpeed;
            m_moveDir = along;
            m_landed = true;
            m_fallHeight = 0.0f;
            m_sinceGrounded = 0.0f;
            m_lastWall = n;
            m_wallCooldown = s.wallRunCooldown;
            enter(State::Ground);
            return;
        }
    }
    // The wall still there beside the next spot? Then keep the body its
    // radius off it (the wall may bend a little).
    RigidWorld::RayHit wall = m_world.raycast(next + glm::vec3(0, 0.9f, 0), -n, s.radius + s.wallRunReach + 0.1f);
    if (!wall.hit || std::abs(wall.normal.y) > 0.3f || glm::dot(glm::normalize(flat(wall.normal)), n) < 0.8f) {
        leaveWall(along * m_wallSpeed + up * m_wallVy, false); // the wall ended: fly on
        return;
    }
    const glm::vec3 onWall = wall.point + n * (s.radius + 0.05f);
    next += n * glm::dot(onWall - next, n);
    if (!m_world.capsuleFits(next + glm::vec3(0, 0.02f, 0), s.height, s.radius)) {
        leaveWall(n * s.dropPush + up * std::min(m_wallVy, 0.0f), false); // something in the way
        return;
    }
    m_facing = along;
    m_world.moveCharacter(m_id, next);
}

void Locomotion::push(const glm::vec3& velocity) { m_push += glm::vec3(velocity.x, 0.0f, velocity.z); }

void Locomotion::stopRise() {
    const glm::vec3 v = m_world.characterVelocity(m_id);
    if (v.y > 0.0f) m_world.setCharacterVelocity(m_id, glm::vec3(v.x, 0.0f, v.z));
}

void Locomotion::send(RigidWorld::CharacterInput ci) {
    if (glm::dot(m_push, m_push) > 1e-4f) ci.move += m_push;
    m_world.setCharacterInput(m_id, ci);
}

std::vector<SettingRef> Locomotion::settingRefs(Settings& s, const std::string& prefix) {
    std::vector<SettingRef> refs;
    const auto add = [&](const char* name, auto* value) {
        SettingRef r;
        r.key = prefix + name;
        if constexpr (std::is_same_v<std::remove_pointer_t<decltype(value)>, bool>) r.flag = value;
        else r.number = value;
        refs.push_back(std::move(r));
    };
        add("walkSpeed", &s.walkSpeed);
        add("runSpeed", &s.runSpeed);
        add("sprintSpeed", &s.sprintSpeed);
        add("crouchSpeed", &s.crouchSpeed);
        add("acceleration", &s.acceleration);
        add("deceleration", &s.deceleration);
        add("turnRate", &s.turnRate);
        add("sprintTurnRate", &s.sprintTurnRate);
        add("turnSlowAngle", &s.turnSlowAngle);
        add("turnSpeedFactor", &s.turnSpeedFactor);
        add("reverseHysteresis", &s.reverseHysteresis);
        add("turnOnSpotAngle", &s.turnOnSpotAngle);
        add("turnOnSpotRate", &s.turnOnSpotRate);
        add("jumpSpeed", &s.jumpSpeed);
        add("airAcceleration", &s.airAcceleration);
        add("airSpeedMin", &s.airSpeedMin);
        add("airTurnRate", &s.airTurnRate);
        add("coyoteTime", &s.coyoteTime);
        add("jumpBuffer", &s.jumpBuffer);
        add("repeatJumpWindow", &s.repeatJumpWindow);
        add("repeatJumpFactor", &s.repeatJumpFactor);
        add("repeatJumpMin", &s.repeatJumpMin);
        add("fallGravity", &s.fallGravity);
        add("shortHopGravity", &s.shortHopGravity);
        add("riseGravity", &s.riseGravity);
        add("windup", &s.windup);
        add("skipWindup", &s.skipWindup);
        add("holdAfter", &s.holdAfter);
        add("tapOnRelease", &s.tapOnRelease);
        add("quickJumpSpeed", &s.quickJumpSpeed);
        add("squatTime", &s.squatTime);
        add("squatHold", &s.squatHold);
        add("squatBoost", &s.squatBoost);
        add("standingSlow", &s.standingSlow);
        add("longJumpMinSpeed", &s.longJumpMinSpeed);
        add("squatMaxSpeed", &s.squatMaxSpeed);
        add("braceTime", &s.braceTime);
        add("longJumpUp", &s.longJumpUp);
        add("longJumpForward", &s.longJumpForward);
        add("longCharge", &s.longCharge);
        add("longChargeTime", &s.longChargeTime);
        add("longChargeForward", &s.longChargeForward);
        add("longChargeUp", &s.longChargeUp);
        add("groundSnap", &s.groundSnap);
        add("radius", &s.radius);
        add("height", &s.height);
        add("stepHeight", &s.stepHeight);
        add("vaultMaxHeight", &s.vaultMaxHeight);
        add("vaultMaxDepth", &s.vaultMaxDepth);
        add("vaultClearance", &s.vaultClearance);
        add("traverse", &s.traverse);
        add("vaultMinTime", &s.vaultMinTime);
        add("vaultMaxTime", &s.vaultMaxTime);
        add("climbTime", &s.climbTime);
        add("correctionTime", &s.correctionTime);
        add("hangMinHeight", &s.hangMinHeight);
        add("hangReach", &s.hangReach);
        add("hangEnterTime", &s.hangEnterTime);
        add("shimmySpeed", &s.shimmySpeed);
        add("hangTopTolerance", &s.hangTopTolerance);
        add("dropPush", &s.dropPush);
        add("ladderClimbSpeed", &s.ladderClimbSpeed);
        add("ladderStandOff", &s.ladderStandOff);
        add("ladderStepOffTime", &s.ladderStepOffTime);
        add("ladderMountTime", &s.ladderMountTime);
        add("regrabDelay", &s.regrabDelay);
        add("cornerTime", &s.cornerTime);
        add("jumpBackSpeed", &s.jumpBackSpeed);
        add("leapReach", &s.leapReach);
        add("leapUp", &s.leapUp);
        add("leapDown", &s.leapDown);
        add("leapOvershoot", &s.leapOvershoot);
        add("leapTime", &s.leapTime);
        add("wallClimbMinSpeed", &s.wallClimbMinSpeed);
        add("wallClimbMaxHeight", &s.wallClimbMaxHeight);
        add("wallClimbReach", &s.wallClimbReach);
        add("wallClimbTime", &s.wallClimbTime);
        add("hangVaultTime", &s.hangVaultTime);
        add("hangVaultMaxDrop", &s.hangVaultMaxDrop);
        add("wallRunMinSpeed", &s.wallRunMinSpeed);
        add("wallRunReach", &s.wallRunReach);
        add("wallRunTime", &s.wallRunTime);
        add("wallRunGravity", &s.wallRunGravity);
        add("wallRunLift", &s.wallRunLift);
        add("wallJumpSpeed", &s.wallJumpSpeed);
        add("wallRunCooldown", &s.wallRunCooldown);
        add("slideMinSpeed", &s.slideMinSpeed);
        add("slideBoost", &s.slideBoost);
        add("slideFriction", &s.slideFriction);
        add("slideEndSpeed", &s.slideEndSpeed);
        add("slideMaxTime", &s.slideMaxTime);
        add("slideTurnRate", &s.slideTurnRate);
        add("slideHeight", &s.slideHeight);
        add("slideCooldown", &s.slideCooldown);
        add("autoVaultHeight", &s.autoVaultHeight);
        add("autoVaultDelay", &s.autoVaultDelay);
        add("mantleMaxBaseSpeed", &s.mantleMaxBaseSpeed);
    return refs;
}

} // namespace khy

