#pragma once
// Learned from, written anew (nothing copied):
// - Catmull, Rom 1974, "A Class of Local Interpolating Splines" (Computer Aided Geometric Design, Academic Press): the
//   Catmull-Rom spline for camera paths and hair curves.

#include "khy/Application.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace khy {

// Gameplay cameras, the way the big engines structure them:
//   FirstPerson  - eyes at the character's head.
//   ThirdPerson  - Unreal's SpringArm: a boom from a pivot above the
//                  character, over-the-shoulder offset, position lag; when
//                  something is between the pivot and the camera the arm
//                  shortens instantly (never see through walls) and grows
//                  back smoothly.
//   Orbit        - around a point, for inspecting and editors.
//   Cinematic    - a smooth path through keyframes (Catmull-Rom), like a
//                  Cinemachine dolly track.
// Pure CPU; collision comes in as a function (RigidWorld::raycast in the
// engine, a lambda in tests). One rig per viewport/player.
class CameraRig {
public:
    // From the eyes, over the shoulder, round a point, or along a keyed path.
    enum class Mode : uint8_t { FirstPerson, ThirdPerson, Orbit, Cinematic };

    // How the camera behaves: eye height, distances and speeds.
    struct Settings {
        float eyeHeight = 1.65f;        // first person, above the feet
        float pivotHeight = 1.5f;       // third person boom origin, above the feet
        float armLength = 3.5f;         // third person distance
        float shoulderOffset = 0.45f;   // to the right (negative: left)
        // Kees 2026-11-25 23:21: "it should never move on its own ... if it hits a wall just make the wall invisible
        // or draw a circle around the player": off by default, the arm is always armLength and only the mouse or the
        // right stick turns it; what is in the way is cut away round you instead (cutout(), khy::Lighting::cutouts).
        // On: the old behaviour (the arm pulled in at walls, lifted and swung round them; a ray must be given).
        bool avoidWalls = false;
        // See-through (Kees 2026-11-26): walls, roofs and heaps between the camera and you are hidden in a circle round
        // you on the screen, cutoutScreenShare of it (80%: the rest of the wall at the edges says the camera is in a
        // wall). Only world geometry between the camera and you, from your shins up; never a character or what one holds.
        // Off by default: each game turns it on (Chaos Buddies does; Lua player.seeThrough(true) in a game on the starter player).
        bool seeThrough = false;
        float cutoutScreenShare = 0.8f; // the share of the screen the circle round you clears (0..1)
        float cutoutOutside = 0.5f;     // the rest of the wall in the way, outside it: 0 solid .. 1 gone (Kees: "50% transparent")
        float cutoutRadius = 0.9f;      // m round your middle: the circle at least this wide at you (a narrow view)
        // Only things on these collision layers are hidden (physics.layer("Walls"); game.json "collisionLayers").
        // 0: nothing. Characters never, whatever layer they are on.
        uint32_t seeThroughLayers = 0;
        // The camera fade (Kees 2026-12-06, G117; Lua player.cameraFade): what is in the way is blended, never cut in a
        // pattern (Lighting::seeThroughBlend), cutoutInner see-through inside the circle (0 solid .. 1 gone).
        bool seeThroughBlend = false;
        float cutoutInner = 1.0f;
        float cutoutEdge = -1.0f; // at the circle's rim (Lighting::CameraCutout::edge); below 0: cutoutInner all across
        // Kees 2026-12-06: "the only thing the camera can hit is the ground ... we don't want people to look under or
        // through the ground". With avoidWalls off, the camera still stays groundClearance m above the ground under it
        // (the first thing a ray straight down meets, starting a little above your feet, so roofs and walls overhead
        // never count). Off: it may go under the ground. Needs a ray.
        bool groundOnly = true;
        float groundClearance = 0.3f;
        float probeRadius = 0.2f;       // avoidWalls: how far to stay off walls
        int probeRays = 6;              // rays round the arm besides its middle one (thin poles, cracks); 0 = one ray
        float armReturnSpeed = 4.0f;    // m/s the arm grows back after a hit
        // Boxed in from behind (a wall or a heap of pieces right at your back): when the arm gets
        // shorter than liftBelow of armLength, it swings up over the obstacle, up to liftMaxDegrees,
        // so you still see yourself from above instead of a close-up shoulder (CB PC MVP42). 0 = off.
        float liftBelow = 0.5f;
        float liftMaxDegrees = 50.0f;  // past it the camera looks down on you too steeply; it swings round instead (PC MVP47)
        float liftSpeed = 120.0f;       // degrees per second the arm swings up or back down
        // Kees 2026-11-25 22:57: "the camera should not be physical, you want to see the player at all times". When
        // no lift gives the arm liftBelow of its length (a wall at your back and rubble beside you), it also swings
        // round you, up to swingMaxDegrees either way, to the side that has room; 0 turns that off.
        float swingMaxDegrees = 70.0f;
        float positionLag = 14.0f;      // 1/s; 0 = rigid
        // Height on its own, like a camera gimbal (Kees 2026-11-30: "smooth out the camera following the character" on
        // stairs): the capsule climbs a flight in bursts (a step-up is 5-8 cm in one frame), which the across lag shows
        // as a bob a step. The height follows a critically damped spring instead (no overshoot, no jerk at the start)
        // taking about verticalSmoothing seconds, and never trails more than verticalMaxTrail metres (a fall or a jump
        // keeps the body in view). 0 = with the across lag. Third person only; positionLag 0 keeps it rigid too.
        float verticalSmoothing = 0.25f;
        float verticalMaxTrail = 0.6f;
        float orbitDistance = 6.0f;
        float pitchMin = -80.0f, pitchMax = 80.0f;
        float fovDegrees = 60.0f;
        // Aiming over the shoulder (CameraRig::aiming, CB SPEC 3 #12, TASKS 1.41): the third person arm comes in
        // to aimArmLength (never longer than armLength) and the view narrows by aimFovLess degrees, eased in and
        // out at aimRate a second. It is the player's own input (a held button), not the camera moving by itself.
        float aimArmLength = 2.0f;
        float aimFovLess = 12.0f;
        float aimRate = 8.0f;
        // First person only: extra field of view (degrees, 0 = off) when looking down, so the legs and feet that sit under the chest show
        // before the pitch limit: 0 at lookDownFovFrom (pitch, degrees, negative) rising smoothly to all of it at pitchMin. At -60 with 60
        // degrees only a foot tip shows (looked at in task 'FP legs', 2026-11-25); how much it should widen is for the player's eye to say.
        float lookDownFov = 0.0f;
        float lookDownFovFrom = -40.0f;
    };

    // Distance along `dir` (unit) from `from` to the first hit, or
    // `maxDistance` if nothing.
    using RayFn = std::function<float(const glm::vec3& from, const glm::vec3& dir, float maxDistance)>;

    // One camera key: a position, a target and a time.
    struct Keyframe { glm::vec3 position, target; float time; };

    Mode mode = Mode::ThirdPerson;
    Settings settings;
    // First person: where the eyes are this frame, when a drawn body gives
    // them (khy::FirstPersonBody::eye). Unset: the feet plus eyeHeight.
    std::optional<glm::vec3> eyePoint;
    // First person: how near the camera draws, in metres. Small, so a body
    // seen from its own eyes (looking down at the chest) isn't cut open.
    float firstPersonNear = 0.03f;
    float yaw = 0.0f, pitch = -10.0f; // degrees; yaw 0 looks along -Z

    // Turns the camera by these degrees.
    void addLook(float yawDegrees, float pitchDegrees);
    // Horizontal directions for movement input relative to the view.
    glm::vec3 forward() const;
    glm::vec3 right() const;          // (horizontal, as forward)
    glm::vec3 viewDirection() const;  // where the camera looks, pitch included

    // Plays a camera path from keys, once or on a loop.
    void setCinematic(std::vector<Keyframe> keys, bool loop);
    // Moves the camera; `focus` = the character's feet (or the orbit point).
    void update(float dt, const glm::vec3& focus, const RayFn& ray, Camera& out);
    float currentArmLength() const { return m_arm; } // the boom now (m), shortened where a wall is in the way
    // Set while the player holds aim (Settings::aimArmLength, aimFovLess); aimAmount() is how far in it is, 0 to 1.
    bool aiming = false;
    float aimAmount() const { return m_aim; } // how far in the aim is: 0 not aiming .. 1 fully
    // Where the see-through circle goes this frame (third person with Settings::seeThrough on: your middle; else
    // none): a game puts it in khy::Lighting::cutouts for this player, e.g. app.lighting().cutouts[player] = rig.cutout().
    // The same type as khy::Lighting::CameraCutout (point and radius), so it goes into Lighting::cutouts as it is.
    using Cutout = Lighting::CameraCutout;
    Cutout cutout() const { return m_cutout; } // this frame's circle (see above)
    // How far along `back` (unit) from `pivot` a camera can sit, up to `length`, staying `radius` off
    // anything `ray` hits: one ray down the middle and `rays` more round it (thin poles, cracks between
    // loose pieces). The third person arm uses it; so does Lua camera.clear for held shots.
    static float clearArm(const glm::vec3& pivot, const glm::vec3& back, float length, float radius, int rays, const RayFn& ray);

private:
    float m_arm = -1.0f;
    float m_aim = 0.0f; // 0 the normal camera .. 1 aiming (eased)
    Cutout m_cutout;
    float m_lift = 0.0f; // degrees the third person arm is swung up (Settings::liftBelow)
    float m_swing = 0.0f; // degrees it is swung round you (Settings::swingMaxDegrees), + to the right
    float m_normalNear = -1.0f; // the camera's own near plane while firstPersonNear stands in
    glm::vec3 m_lagged{0.0f};
    bool m_hasLagged = false;
    float m_heightSpeed = 0.0f; // m/s, the height spring's (Settings::verticalSmoothing)
    std::vector<Keyframe> m_keys;
    bool m_loop = false;
    float m_cinematicTime = 0.0f;
};

} // namespace khy
