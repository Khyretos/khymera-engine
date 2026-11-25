#pragma once

#include "kke/AnimRig.h"
#include "kke/ModelAsset.h"

#include <glm/glm.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace kke {

// The canonical bone-slot auto-mapper (task 46d-0, part A). Gives each bone of a humanoid skeleton the slot it fills (the names
// canonicalBoneName and isHumanBoneName use: pelvis, spine_01..05, neck_01/02, head, and per side clavicle, upperarm, lowerarm,
// hand, thigh, calf, foot, ball), so any rig can be matched to any other through the shared slot names.
//
// Two steps, learned from the way Mesh2Motion maps a rig it does not know (github.com/Mesh2Motion/mesh2motion-app, MIT; the code
// is written afresh here, not copied):
//  1. By name: canonicalBoneName (with the rig's aliases) places every bone whose name says what it is (Mixamo, UE, UAL, Synty,
//     Rigify, VRM, MakeHuman, 3ds Max Biped, Advanced Skeleton...).
//  2. By shape, for what the names left open: the skeleton's branches say what a bone is. From the pelvis (the bone where the
//     two legs and the spine split), the two legs hang down, the spine climbs to the chest, where the neck climbs on and an
//     arm leaves to each side; which side is left comes from where the rig faces. So a rig named "A1, A2, B7..." is mapped as
//     well as one named "upperarm_l".
//
// A slot is given to one bone only. A bone that fits no slot keeps "" (a twist bone, a prop socket, a finger the names did not say).
// The slot names the shape step hands out, and the core slots a map must fill: the rig profile (assets/rigs/humanoid.json), data a
// user or an AI can edit or copy for another naming without a rebuild. defaultRigProfile() is the same content built in.
struct RigProfile {
    std::string name = "humanoid";
    std::string pelvis = "pelvis";
    std::vector<std::string> spine = { "spine_01", "spine_02", "spine_03", "spine_04", "spine_05" }; // pelvis upward; the last given the chest's bone
    std::vector<std::string> neck = { "neck_01", "neck_02" };
    std::string head = "head";
    // Per limb, from the body outward; the side suffix follows ("thigh" + "_l").
    std::vector<std::string> leg = { "thigh", "calf", "foot", "ball" };
    std::vector<std::string> armWithClavicle = { "clavicle", "upperarm", "lowerarm", "hand" };
    std::vector<std::string> sides = { "_l", "_r" }; // left (the character's left) first
    // The slots a retarget through this map cannot do without; `missing` lists those still empty.
    std::vector<std::string> core = { "pelvis", "spine_01", "head", "thigh_l", "thigh_r", "calf_l", "calf_r", "foot_l", "foot_r",
                                      "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r" };
    // This rig's own bone names that no name table knows: file name -> slot.
    std::unordered_map<std::string, std::string> aliases;
};
// The built-in profile.
RigProfile defaultRigProfile();
// Reads a profile from JSON text ({"name", "pelvis", "spine": [...], "neck": [...], "head", "leg": [...], "arm": [...], "sides": [l, r],
// "core": [...], "aliases": {"Hip_Ctrl": "pelvis"}}); a key left out keeps the built-in value. False with `error` on bad JSON.
bool rigProfileFromJson(const std::string& text, RigProfile& out, std::string* error = nullptr);
// The profile as JSON text.
std::string rigProfileToJson(const RigProfile& profile);

// What autoMapHumanoid is told: which way the rig faces, whether to skip the shape step, and the rig profile.
struct SlotMapOptions {
    // Which way the rig faces in its own model space (its left is then at cross(up, forward)): +Z by default, as most rigs; a rig
    // whose thighs or upper arms are named is turned the right way by modelForward on its own.
    glm::vec3 forward{0.0f, 0.0f, 1.0f};
    // Leave out the step by shape: only what the names say.
    bool namesOnly = false;
    // The slot names and core slots; null: the built-in profile.
    const RigProfile* profile = nullptr;
};

// What autoMapHumanoid found: each bone's slot, how it was placed, and which core slots are still empty.
struct SlotMap {
    std::vector<std::string> slotOf;  // per bone: its slot, "" for none
    std::vector<char> byShape;        // per bone: 1 when the shape, not the name, placed it
    int named = 0;                    // bones placed by name
    int shaped = 0;                   // bones placed by shape
    std::vector<std::string> missing; // core slots no bone fills (pelvis, head, legs, arms): a retarget through this map lacks them
    // True when every core slot has a bone.
    bool complete() const { return missing.empty(); }
    // The bone filling a slot, -1 for none.
    int boneOf(const std::string& slot) const;
};

// Maps a skeleton's bones to the canonical slots. `aliases`: names a rig's own file gives that the names step cannot place.
SlotMap autoMapHumanoid(const ModelData& model, const BoneAliases& aliases = BoneAliases{}, const SlotMapOptions& options = {});

// A copy of the model whose bones carry their slot names (a bone with no slot keeps its own name): the form every name-based
// tool here (matchBones, mirrorBones, rest matching) understands, so a rig that no name table knows works with all of them.
ModelData withSlotNames(const ModelData& model, const SlotMap& map);

// Every clip of `source` as a clip for `target`, whatever the bones are called: both rigs are mapped (names, then shape), renamed to
// the slots and retargeted (retargetAnimations: rest matching, hips scaled by leg length). `report` gets what paired up and what did not.
// `sourceOptions` / `targetOptions`: which way each faces (shape step) and the profile.
std::vector<ModelAnimation> retargetBySlots(const ModelData& source, const ModelData& target, BoneMatch* report = nullptr,
                                            const SlotMapOptions& sourceOptions = {}, const SlotMapOptions& targetOptions = {});

} // namespace kke
