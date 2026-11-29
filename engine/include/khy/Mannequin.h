#pragma once
// The Universal Animation Library mannequin (Quaternius, CC0) that games' people start from: where its files are and
// how more clips go onto it. One place for what eleven games each did on their own (the cleanup round, G177-G196).

#include <string>

namespace khy {

struct ModelData;

// The mannequin's files: the skinned UAL1_Standard.fbx, and the clip libraries that add to it (UAL 2's melee, climbs
// and hangs; the whole UAL 1). Looked for in assets/animations (KHY_ANIMATIONS_DIR), then in the packs of the asset
// folder (khy/KnownPacks.h). "" for one that is not there.
struct MannequinFiles {
    std::string standard; // UAL1_Standard.fbx: the mesh, the skeleton and the common clips
    std::string ual2;     // UAL2.fbx
    std::string ual1Full; // UAL1.fbx
};
// Where those files are for a program in `executableDir`; each one "" when it isn't there.
MannequinFiles findMannequinFiles(const std::string& executableDir);

// Adds the clips of `file` that `rig` has no clip of the same name for, onto `rig`'s skeleton by bone name
// (appendClipsByBoneName). False when `file` is "" or can't be read (logged under `who`).
bool appendMissingClips(ModelData& rig, const std::string& file, const std::string& who);

} // namespace khy
