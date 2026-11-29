#include "khy/Mannequin.h"

#include "khy/AnimRig.h"
#include "khy/AssetCatalog.h"
#include "khy/KnownPacks.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"

#include <algorithm>
#include <exception>

namespace khy {

MannequinFiles findMannequinFiles(const std::string& executableDir) {
    MannequinFiles f;
    f.standard = findAnimationFile("UAL1_Standard.fbx", executableDir);
    f.ual2 = findAnimationFile("UAL2.fbx", executableDir);
    if (f.ual2.empty()) f.ual2 = findPackFile("Universal Animation Library 2", "UAL2.fbx", executableDir);
    f.ual1Full = findAnimationFile("UAL1.fbx", executableDir);
    if (f.ual1Full.empty()) f.ual1Full = findPackFile("Universal Animation Library", "UAL1.fbx", executableDir);
    return f;
}

bool appendMissingClips(ModelData& rig, const std::string& file, const std::string& who) {
    if (file.empty()) return false;
    try {
        ModelLoadOptions o;
        o.allowNoMeshes = true;
        ModelData more = loadModel(file, o);
        std::erase_if(more.animations, [&](const ModelAnimation& a) {
            return std::any_of(rig.animations.begin(), rig.animations.end(), [&](const ModelAnimation& have) { return have.name == a.name; });
        });
        appendClipsByBoneName(rig, more);
        return true;
    } catch (const std::exception& e) {
        log::get(who)->warn("{}: {}", file, e.what());
        return false;
    }
}

} // namespace khy
