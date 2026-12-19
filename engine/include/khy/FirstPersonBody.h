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
// Looking down, the eyes lean out over the chest (the head does in real life
// too): little down to about -55 degrees, so the forward foot stays at the
// view's lower edge, then more, so at -70 to -90 the legs and both feet show
// past the belly. The camera never ends up inside the body (task 229b,
// measured on the mannequin: tests/test_first_person_body.cpp).
//
// Use (games/template/animation/PlayerModule.cpp):
//   fp.attach(skinModelData);                                   // finds the head
//   models->setPoseModifier(skin, [&](auto& bones, float) { fp.modify(bones, firstPerson); });
//   rig.eyePoint = fp.eye(models->transform(skin), feet, rig.yaw, rig.pitch, dt); // first person only
//
// Learned from, written anew: the "true first person" write-ups for games
// that draw the whole body from the eyes (the head hidden or squeezed, the
// camera parented to the head bone and stabilised), as described in the
// Unreal and Unity community docs; nothing copied.

#include "khy/SettingRefs.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy {

struct ModelData;

// The eyes of a drawn body and its folded head, for a full-body first-person camera.
class FirstPersonBody {
public:
    // Where the eyes sit and how steady they are.
    struct Settings {
        float up = 0.07f;              // eyes above the head joint (the top of the neck), metres
        // Eyes ahead of the head joint, along the look, metres: just over the front of the chest. Less and
        // the chest hides the legs; more and at -60 the feet drop behind the view's lower edge.
        float forward = 0.11f;
        // Extra forward when looking down past about -54 degrees (eased in, all of it straight down): the head
        // leans out over the chest, so at -70 to -90 the legs and both feet show past the belly.
        float lookDownForward = 0.19f;
        float bobSmoothing = 10.0f;    // 1/s: how slowly the eye height follows the head (the gimbal); 0 = rigid
        // How much of the head's sideways motion over the feet the eyes follow: 1 = the head as drawn (a lean or the
        // idle's sway shows), 0 = a gimbal: the eyes stay over the feet and only the look turns the view, while the
        // body below still idles (Kees 2026-12-13: "the camera, like kind of like a gimbal, just stays stuck").
        float swayFollow = 1.0f;
        // With the gimbal (swayFollow < 1): how much of the head's lead AHEAD of the feet, along the look, the eyes
        // still follow (eased at bobSmoothing). A run leans the head forward of the feet; eyes left over the feet sat
        // behind the head, inside the chest, and the running body showed in the view (Kees 2026-12-15). 1: all the
        // lead (a head behind the feet still follows only swayFollow); 0: the plain gimbal, as before.
        float leadFollow = 1.0f;
        float headScale = 0.02f;       // what is left of the head when folded (0 hides it fully)
        // Also fold the neck (the bone the head hangs on, when it is called a neck) into its base, with the
        // head: the collar of a shirt and the neck skin go with it, so the eyes sit close to the head joint
        // without the camera ending up inside a collar. Only the drawn copy changes. Off: the neck stays.
        bool foldNeck = true;
    };
    Settings settings;
    // G876: every field of `s` by name with `prefix` in front ("firstPerson." in a game's player_tuning.json; khy/SettingRefs.h).
    static std::vector<SettingRef> settingRefs(Settings& s, const std::string& prefix = "");

    // Finds the head bone: a bone named "head" in any case, also after a prefix
    // ("mixamorig:Head", "DEF-head"), not "headtop" or "head_end". False when
    // the model has none (the camera then stays at the feet plus eye height).
    [[nodiscard]] bool attach(const ModelData& model);
    [[nodiscard]] bool attached() const { return m_head >= 0; } // attach found a head
    int headBone() const { return m_head; }                      // the head bone's index (-1: none)
    // Bones folded with the head: the head and everything under it.
    const std::vector<int>& foldedBones() const { return m_under; }
    // The neck bone found by attach() (-1: none) and, with Settings::foldNeck, the bones folded into its base.
    int neckBone() const { return m_neck; }
    const std::vector<int>& foldedNeckBones() const { return m_neckUnder; } // see neckBone

    // In a ModelModule pose modifier, with the frame's model-space bones:
    // remembers where the head is, then, when `fold` is true, squeezes the
    // head and its children into the head joint.
    void modify(std::vector<glm::mat4>& modelSpaceBones, bool fold);

    // The eyes in the world for this frame: `model` is the drawn copy's
    // transform, `feet` the character's feet where they are drawn, yaw and
    // pitch the camera's (degrees, yaw 0 looks along -Z as khy::CameraRig).
    // The head comes from the last modify(), kept relative to the feet so a
    // frame-old head still moves with the body.
    glm::vec3 eye(const glm::mat4& model, const glm::vec3& feet, float yawDegrees, float pitchDegrees, float dt);

    // Forgets the smoothing (after a teleport).
    void reset() { m_hasHeight = false; m_lead = 0.0f; }

private:
    int m_head = -1;
    int m_neck = -1;                // the head's parent when it is called a neck (else -1)
    std::vector<int> m_under;
    std::vector<int> m_neckUnder;   // the neck and everything under it (the head included)
    glm::vec3 m_headModel{ 0.0f };
    bool m_seen = false;
    float m_height = 0.0f; // smoothed head height above the feet
    float m_lead = 0.0f;   // smoothed head lead ahead of the feet along the look (leadFollow)
    bool m_hasHeight = false;
};

} // namespace khy
