#pragma once

#include "khy/AnimRig.h"
#include "khy/BodyClipping.h"
#include "khy/BodyShape.h"
#include "khy/Animator.h"
#include "khy/Equipment.h"
#include "khy/Interactions.h"
#include "khy/ModelAsset.h"
#include "khy/Vehicle.h"

#include <glm/glm.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// How a character sits on a vehicle, without a game running: the sitting clip, the hips on the seat, the hands and feet
// reaching their points by two-bone IK. khy::VehicleRider (player.ride) and an editor's ghost rider use the same solve,
// so what the editor shows is what the game draws.
// Learned from: the two-bone limb IK of khy/AnimRig.h (Tolani, Goswami & Badler 2000).

// The points for a vehicle standing at `vehicle` (body space shapes: "seat" (sit), "hand_l"/"hand_r" (grab),
// "foot_l"/"foot_r" and optionally "elbow_l"/"elbow_r"/"knee_l"/"knee_r" (use)). `own` (the vehicle's interactions.json
// entry, may be null) wins over `guesses` (vehicleRiderShapes) name by name. Without a "seat" the hips go to `seat`.
// The entry's bone rotations ("bone:<bone>" shapes, interact::kBoneRotationPrefix: bone set, rotationDegrees the turn)
// turn those bones on top of the sitting clip, any bone; a bone the reach solves is turned after the reach.
VehicleRiderPoints riderPoints(const glm::mat4& vehicle, const interact::Entry* own, const std::vector<interact::Shape>& guesses,
                               const glm::vec3& seat = glm::vec3(0.0f));

// One character's rig, ready to sit: reads the model once. The model must outlive it.
class RiderRig {
public:
    // The clips tried, in order, when the seat names none (or one the body doesn't have): the UAL names.
    static constexpr const char* kDefaultSitClips[] = { "Driving_Loop", "Sitting_Idle_Loop" };
    // Standing (VehicleRiderPoints::standing): the idle tried when the stand names no clip.
    static constexpr const char* kDefaultStandClips[] = { "Idle_Loop", "Idle" };
    // Walking (VehicleRiderPoints::walk): the legs' clip, and the speed (m/s) it walks at played at its own pace.
    static constexpr const char* kDefaultWalkClips[] = { "Walk_Loop", "Walk_Fwd_Loop", "Walk" };
    static constexpr float kWalkClipSpeed = 1.4f;
    // `clip`: the seat's own sitting clip (VehicleRiderPoints::clip); empty or missing: kDefaultSitClips (standing:
    // kDefaultStandClips, else the rest pose).
    explicit RiderRig(const ModelData& model, const std::string& clip = std::string(), bool standing = false);
    // The clip name it was made for (rebuild the rig when the seat's clip changes, or standing does).
    const std::string& clipName() const { return m_clipName; }
    bool standing() const { return m_standing; } // made for a rider who stands (see the constructor)
    // Where the character's model goes in the world (its transform): the hips just over the seat, facing its front.
    glm::mat4 place(const VehicleRiderPoints& points) const;
    // Its bones in model space (as ModelModule::boneWorld) at `time` seconds into the sitting clip, the hands, feet,
    // elbows and knees at the points. With a grip further than an arm reaches, the back leans forward to it (up to 50
    // degrees), the neck keeping the head up.
    std::vector<glm::mat4> bones(const VehicleRiderPoints& points, float time = 0.0f) const;
    // How each hand goes round the body between two key poses (interact::inBetween with HandDetours): for a hand whose
    // straight path would clip the body deeper than the poses themselves do (khy/BodyClipping.h, the check the Studio's
    // clip report makes), eight ways across the path, each pushed out step by step until the move clips no more than the
    // poses (the least way out wins), else the one that clips least. `pointsOf` gives the body's points for a pose part
    // way (the thing's entry with it applied, through riderPoints). Some hundred solves: once per pair of poses.
    interact::HandDetours planBetween(const interact::KeyPose& from, const interact::KeyPose& to,
                                      const std::function<VehicleRiderPoints(const interact::KeyPose&)>& pointsOf, float time = 0.0f) const;
    // The capsules planBetween checks against, for a rig made from a model whose meshes were let go (the Studio keeps
    // only bones and clips: measure them before, with measureBodyCapsules, as its clip report does). Without them and
    // without meshes, planBetween plans nothing.
    void setBodyCapsules(BodyCapsules capsules) { m_capsules = std::move(capsules); }
    // True when body capsules were given (setBodyCapsules), so arms keep out of the body.
    bool hasBodyCapsules() const { return m_capsules.size() > 0; }
    // The sitting clip used: the seat's, else the first of kDefaultSitClips the body has, else -1 (the rest pose).
    int clip() const { return m_clip; }
    // Every clip the body has, by name (for a picker).
    std::vector<std::string> clipNames() const;

private:
    const ModelData& m_model;
    std::unique_ptr<AnimationSet> m_clips;
    int m_clip = -1;
    int m_walkClip = -1; // kDefaultWalkClips: the legs while walking
    std::vector<int> m_legBones; // the pelvis and both legs down to the toes: what the walk clip moves
    std::string m_clipName;
    bool m_standing = false;
    TwoBoneChain m_arm[2], m_leg[2];
    HumanArm m_humanArm[2]; // the arms that reach a turned handle
    BodyShape m_body;       // the body those arms keep out of (an elbow swings out instead of into the chest)
    BodyCapsules m_capsules; // the skin's capsules the clipping check uses (khy/BodyClipping.h): planBetween's hands go round these
    HandRig m_hand[2]; // closed on the hands' handles (VehicleRiderPoints::handRadius)
    // From the skeleton: the bones joining the hips to the shoulders (hips first), leant forward when the grips are out
    // of reach, and the neck above them that keeps the head up.
    std::vector<int> m_spine;
    int m_neck = -1;
    int m_pelvis = -1; // lowered (the knees bending) for a standing body's low grips
    bool m_turn = false;          // the model faces -Z: turned round on the seat
    glm::vec3 m_hips{0.0f, 0.5f, 0.0f}; // the clip's hips from the model's origin
};

} // namespace khy
