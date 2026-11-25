#pragma once
// Full-body first person (Kees 2026-11-24): the camera sits at the eyes of the
// drawn body, the way third-person games do their first-person view. Looking
// down shows your own chest, legs and feet, and a held tool, not only floating
// arms. Two tricks make it work:
//   - The head folds away. The head bone and every bone under it (jaw, eyes,
//     hair) are squeezed into the top of the neck before skinning, so the view
//     is not filled by the inside of your own head. Only the drawn copy
//     changes; physics, hitboxes and the animation itself keep the head.
//   - A gimbal for the eyes. The camera follows the head, but its height is
//     smoothed against the bob of each step and its turn comes from the
//     player's look (yaw and pitch), never from the head's own sway, so the
//     view stays steady while the body walks, swings and leans.
// Looking down, the eyes move forward a little (the head leans over the chest
// in real life too), so the camera never ends up inside the chest.
//
// Use (games/template/src/PlayerModule.cpp):
//   fp.attach(skinModelData);                                   // finds the head
//   models->setPoseModifier(skin, [&](auto& bones, float) { fp.modify(bones, firstPerson); });
//   rig.eyePoint = fp.eye(models->transform(skin), feet, rig.yaw, rig.pitch, dt); // first person only
//
// Learned from, written anew: the "true first person" write-ups for games
// that draw the whole body from the eyes (the head hidden or squeezed, the
// camera parented to the head bone and stabilised), as described in the
// Unreal and Unity community docs; nothing copied.

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace kke {

struct ModelData;

// The eyes of a drawn body and its folded head, for a full-body first-person camera.
class FirstPersonBody {
public:
    // Where the eyes sit and how steady they are.
    struct Settings {
        float up = 0.07f;              // eyes above the head joint (the top of the neck), metres
        float forward = 0.10f;         // eyes ahead of it, along the look, metres
        float lookDownForward = 0.06f; // extra forward when looking straight down
        float bobSmoothing = 10.0f;    // 1/s: how slowly the eye height follows the head (the gimbal); 0 = rigid
        float headScale = 0.02f;       // what is left of the head when folded (0 hides it fully)
        // Also fold the neck (the bone the head hangs on, when it is called a neck) into its base, with the
        // head: the collar of a shirt and the neck skin go with it, so the eyes may sit further back (small
        // `forward`) without the camera ending up inside a collar, and a steep look down sees past the chest
        // to the legs and feet. Only the drawn copy changes. Off: the neck stays (older games).
        bool foldNeck = false;
    };
    Settings settings;

    // Finds the head bone: a bone named "head" in any case, also after a prefix
    // ("mixamorig:Head", "DEF-head"), not "headtop" or "head_end". False when
    // the model has none (the camera then stays at the feet plus eye height).
    bool attach(const ModelData& model);
    bool attached() const { return m_head >= 0; }
    int headBone() const { return m_head; }
    // Bones folded with the head: the head and everything under it.
    const std::vector<int>& foldedBones() const { return m_under; }
    // The neck bone found by attach() (-1: none) and, with Settings::foldNeck, the bones folded into its base.
    int neckBone() const { return m_neck; }
    const std::vector<int>& foldedNeckBones() const { return m_neckUnder; }

    // In a ModelModule pose modifier, with the frame's model-space bones:
    // remembers where the head is, then, when `fold` is true, squeezes the
    // head and its children into the head joint.
    void modify(std::vector<glm::mat4>& modelSpaceBones, bool fold);

    // The eyes in the world for this frame: `model` is the drawn copy's
    // transform, `feet` the character's feet where they are drawn, yaw and
    // pitch the camera's (degrees, yaw 0 looks along -Z as kke::CameraRig).
    // The head comes from the last modify(), kept relative to the feet so a
    // frame-old head still moves with the body.
    glm::vec3 eye(const glm::mat4& model, const glm::vec3& feet, float yawDegrees, float pitchDegrees, float dt);

    // Forgets the smoothing (after a teleport).
    void reset() { m_hasHeight = false; }

private:
    int m_head = -1;
    int m_neck = -1;                // the head's parent when it is called a neck (else -1)
    std::vector<int> m_under;
    std::vector<int> m_neckUnder;   // the neck and everything under it (the head included)
    glm::vec3 m_headModel{ 0.0f };
    bool m_seen = false;
    float m_height = 0.0f; // smoothed head height above the feet
    bool m_hasHeight = false;
};

} // namespace kke
