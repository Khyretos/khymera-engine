// The five clips of Universal Animation Library 2 that ship with the engine (assets/animations/starter/, cut out with
// tools/assets/fbx_keep_clips.py): the files load, hold exactly those clips, and, on a PC that has the whole pack, every
// frame is the pack's own.
#include "kke/ModelAsset.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

kke::ModelData load(const fs::path& file) {
    kke::ModelLoadOptions o;
    o.allowNoMeshes = true;
    return kke::loadModel(file.string(), o);
}

std::vector<std::string> names(const kke::ModelData& m) {
    std::vector<std::string> out;
    for (const kke::ModelAnimation& a : m.animations) out.push_back(a.name.substr(a.name.find('|') + 1));
    std::sort(out.begin(), out.end());
    return out;
}

void check(const char* starter, const char* whole, std::vector<std::string> want) {
    const fs::path dir = fs::path(KKE_SOURCE_DIR) / "assets/animations";
    const kke::ModelData cut = load(dir / "starter" / starter);
    std::sort(want.begin(), want.end());
    EXPECT_EQ(names(cut), want) << starter;
    ASSERT_FALSE(cut.bones.empty());
    for (const kke::ModelAnimation& a : cut.animations) EXPECT_GT(a.frames.size(), 5u) << a.name;
    if (!fs::exists(dir / whole)) return; // the whole pack is not in the repository
    const kke::ModelData full = load(dir / whole);
    ASSERT_EQ(cut.bones.size(), full.bones.size());
    for (size_t b = 0; b < cut.bones.size(); ++b) EXPECT_EQ(cut.bones[b].name, full.bones[b].name);
    for (const kke::ModelAnimation& a : cut.animations) {
        const auto same = std::find_if(full.animations.begin(), full.animations.end(), [&](const kke::ModelAnimation& f) { return f.name == a.name; });
        ASSERT_NE(same, full.animations.end()) << a.name;
        EXPECT_EQ(a.duration, same->duration) << a.name;
        EXPECT_EQ(a.frames, same->frames) << a.name << ": every bone of every frame";
    }
}

} // namespace

TEST(StarterClips, TheInPlaceFileHoldsTheWallRuns) {
    check("UAL2_Starter.fbx", "UAL2.fbx", { "WallRun_L_Loop", "WallRun_R_Loop" });
}

TEST(StarterClips, TheRootMotionFileHoldsTheClimbsAndTheVault) {
    check("UAL2_Starter_RM.fbx", "UAL2_RM.fbx", { "ClimbUp_1m", "ClimbUp_2m", "SafetyVault" });
}
