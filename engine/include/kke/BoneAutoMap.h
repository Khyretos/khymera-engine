#pragma once

#include "kke/AnimRig.h"
#include "kke/ModelAsset.h"

#include <glm/glm.hpp>

#include <string>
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
struct SlotMapOptions {
    // Which way the rig faces in its own model space (its left is then at cross(up, forward)): +Z by default, as most rigs; a rig
    // whose thighs or upper arms are named is turned the right way by modelForward on its own.
    glm::vec3 forward{0.0f, 0.0f, 1.0f};
    // Leave out the step by shape: only what the names say.
    bool namesOnly = false;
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

} // namespace kke
