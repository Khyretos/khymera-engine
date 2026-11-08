// The Unity import demo's view of an unpacked Unity pack library
// (games/unity_import_demo/UnityStore.h): models and clip files, textures
// from the packs' material files, animals that can roam, clip roles by
// name, and the converted particle effects.

#include "UnityStore.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

void touch(const fs::path& p, const std::string& text = "x") {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << text;
}

// A small library laid out like Kees's: a polyperfect-style animal pack,
// a MalberS-style one, a humanoid clip pack and an effects-only pack.
fs::path makeLibrary() {
    const fs::path root = fs::temp_directory_path() / "kke_unity_store";
    fs::remove_all(root);
    const fs::path pp = root / "Low Poly Animated Animals" / "Assets" / "polyperfect" / "Meshes" / "Animals";
    touch(pp / "Wolf" / "SKM_Wolf_Animations.fbx");
    touch(pp / "Wolf" / "SKM_Wolf_Animations_Howl.fbx");
    touch(pp / "Wolf" / "SKM_Wolf_Rig.fbx");
    touch(pp / "Lion" / "SKM_Lion_Male_Animations.fbx");
    touch(pp / "Lion" / "SKM_Lion_Female_Animations.fbx");
    touch(pp / "Crocodile" / "SKM_Crocodile_Rig.fbx");        // no clips: not an animal that can roam
    touch(pp / "Dolphin" / "SKM_Dolphin_Animations.fbx");     // lives in water
    touch(pp / "Fox" / "SKM_Fox.fbx");
    touch(pp / "Fox" / "SKM_Fox.fbx.kke-clips.json", "{}");  // one file, cut by its clip list
    touch(root / "Low Poly Animated Animals" / "Assets" / "polyperfect" / "Textures" / "Wolf.png");
    touch(root / "Low Poly Animated Animals" / "kke-materials.json",
          json{ { "byName", { { "Wolf_Mat", "Assets/polyperfect/Textures/Wolf.png" }, { "Gone", "Assets/nowhere.png" } } },
                { "byModel", { { "Assets/polyperfect/Meshes/Animals/Wolf/SKM_Wolf_Rig.fbx", { { "lambert1", "Assets/polyperfect/Textures/Wolf.png" } } },
                                { "Assets/polyperfect/Meshes/Animals/Wolf/SKM_Wolf_Animations.fbx", { { "*", "Assets/polyperfect/Textures/Wolf.png" } } } } } }
              .dump());

    const fs::path fox = root / "Poly Art Animal Forest Set" / "Assets" / "Malbers Animations" / "Forest Pack" / "Fox";
    touch(fox / "Models" / "Fox.FBX");
    touch(fox / "Models" / "Fox4x4.fbx");
    touch(fox / "Models" / "FoxCorgi.FBX");
    touch(fox / "Anims" / "Fox_Walk.FBX");
    touch(fox / "Anims" / "Fox_Idles.FBX");
    touch(fox / "Anims" / "Fox_Run.FBX");
    touch(fox / "Anims" / "Fox_WalkBack.FBX");
    touch(fox / "Anims" / "Fox_Attacks.FBX");
    const fs::path wolf = root / "Poly Art Animal Forest Set" / "Assets" / "Malbers Animations" / "Forest Pack" / "Wolf";
    touch(wolf / "Models" / "Wolf Magic.FBX");
    touch(wolf / "Models" / "Wolf Pa v2.FBX");
    touch(wolf / "Animations v2" / "Locomotion" / "Wolf_Walk.fbx");
    touch(wolf / "Anims" / "Canine_Walk.FBX");

    touch(root / "Human Basic Motions FREE" / "Assets" / "Kevin Iglesias" / "Male" / "HumanM@Walk01_Forward.fbx");
    touch(root / "Human Basic Motions FREE" / "Assets" / "Kevin Iglesias" / "Models" / "HumanM_Model.fbx");
    touch(root / "Procedural fire" / "kke-effects.json", "{}");
    touch(root / "Procedural fire" / "kke-effects-report.json", "{}");
    touch(root / "Save Game Free" / "Assets" / "Readme.txt"); // nothing to show: left out
    touch(root / "_nested" / "Something" / "Model.fbx");      // tool folders: left out
    return root;
}

const kke_unity::StorePack* pack(const std::vector<kke_unity::StorePack>& packs, const std::string& name) {
    for (const kke_unity::StorePack& p : packs)
        if (p.name == name) return &p;
    return nullptr;
}

} // namespace

TEST(UnityStore, ScansPacksModelsAndClipFiles) {
    const fs::path root = makeLibrary();
    const std::vector<kke_unity::StorePack> packs = kke_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 4u); // not "Save Game Free" (no models or effects), not "_nested"
    EXPECT_EQ(packs[0].name, "Human Basic Motions FREE"); // sorted by name
    const kke_unity::StorePack* human = pack(packs, "Human Basic Motions FREE");
    ASSERT_NE(human, nullptr);
    EXPECT_EQ(human->models.size(), 2u);
    ASSERT_EQ(human->animations.size(), 1u);
    EXPECT_EQ(human->animations[0], "Assets/Kevin Iglesias/Male/HumanM@Walk01_Forward.fbx");
    const kke_unity::StorePack* fire = pack(packs, "Procedural fire");
    ASSERT_NE(fire, nullptr);
    EXPECT_TRUE(fire->models.empty());
    EXPECT_EQ(fire->effects.filename(), "kke-effects.json");
    EXPECT_EQ(fire->report.filename(), "kke-effects-report.json");
    EXPECT_TRUE(kke_unity::scanStore(root / "missing").empty());
}

TEST(UnityStore, TexturesComeFromThePacksMaterials) {
    const fs::path root = makeLibrary();
    const std::vector<kke_unity::StorePack> packs = kke_unity::scanStore(root);
    const kke_unity::StorePack* animals = pack(packs, "Low Poly Animated Animals");
    ASSERT_NE(animals, nullptr);
    const fs::path wolf = root / "Low Poly Animated Animals" / "Assets" / "polyperfect" / "Textures" / "Wolf.png";
    // By material name anywhere in the pack.
    EXPECT_EQ(kke_unity::textureFor(*animals, "any.fbx", "Wolf_Mat"), wolf.string());
    // The model's own remap of its FBX material name.
    EXPECT_EQ(kke_unity::textureFor(*animals, "Assets/polyperfect/Meshes/Animals/Wolf/SKM_Wolf_Rig.fbx", "lambert1"), wolf.string());
    EXPECT_EQ(kke_unity::textureFor(*animals, "Assets/other.fbx", "lambert1"), "");
    // A prefab dresses the whole model: any material name of that file.
    EXPECT_EQ(kke_unity::textureFor(*animals, "Assets/polyperfect/Meshes/Animals/Wolf/SKM_Wolf_Animations.fbx", "Wolf-new"), wolf.string());
    // A texture the material names that isn't there, or no such material: none.
    EXPECT_EQ(kke_unity::textureFor(*animals, "any.fbx", "Gone"), "");
    EXPECT_EQ(kke_unity::textureFor(*animals, "any.fbx", "Nope"), "");
}

TEST(UnityStore, AnAnimalNoPrefabNamesWearsTheTextureCalledLikeIt) {
    const fs::path root = fs::temp_directory_path() / "kke_unity_store_camel";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    touch(pack / "Assets" / "Meshes" / "Camel" / "SKM_Camel_Dromedary_Animations.fbx");
    touch(pack / "Assets" / "Textures" / "Camel_Dromedary_COL_2k.png");
    touch(pack / "Assets" / "Textures" / "Legacy" / "Camel_Dromedary_Legacy_COL_1k.png");
    touch(pack / "Assets" / "Art" / "Steve_Pants.psd");
    touch(pack / "kke-materials.json",
          json{ { "byName", { { "Camel_Dromedary", "Assets/Textures/Camel_Dromedary_COL_2k.png" },
                              { "Camel_Old", "Assets/Textures/Legacy/Camel_Dromedary_Legacy_COL_1k.png" } } } }.dump());
    const std::vector<kke_unity::StorePack> packs = kke_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    EXPECT_EQ(kke_unity::textureFor(packs[0], "Assets/Meshes/Camel/SKM_Camel_Dromedary_Animations.fbx", "lambert2"),
              (pack / "Assets" / "Textures" / "Camel_Dromedary_COL_2k.png").string());
    EXPECT_EQ(kke_unity::textureFor(packs[0], "Assets/Meshes/Camel/Camel_Dromedary.fbx", "lambert2"), ""); // not a polyperfect skinned mesh
    // Every image folder, for a texture an FBX remembers by a path that isn't there.
    EXPECT_EQ(packs[0].textureDirs.size(), 3u);
    fs::remove_all(root);
}

TEST(UnityStore, AnimationFilesByName) {
    EXPECT_TRUE(kke_unity::looksLikeAnimation("Assets/K/HumanM@Walk01_Forward.fbx"));
    EXPECT_TRUE(kke_unity::looksLikeAnimation("Assets/Malbers/Fox/Anims/Fox_Walk.FBX"));
    EXPECT_TRUE(kke_unity::looksLikeAnimation("Assets/Huge Mocap Library/143_18.fbx"));
    EXPECT_TRUE(kke_unity::looksLikeAnimation("Assets/Everyday Motion Pack/Sit.fbx"));
    EXPECT_FALSE(kke_unity::looksLikeAnimation("Assets/Polytope/Meshes/Trees/PT_Pine_Tree_03_green.fbx"));
}

TEST(UnityStore, FindsAnimalsThatCanRoam) {
    const fs::path root = makeLibrary();
    const std::vector<kke_unity::AnimalSpec> animals = kke_unity::findAnimals(kke_unity::scanStore(root));
    std::vector<std::string> labels;
    for (const kke_unity::AnimalSpec& a : animals) labels.push_back(a.label);
    auto has = [&](const std::string& l) { return std::find(labels.begin(), labels.end(), l) != labels.end(); };
    EXPECT_TRUE(has("Wolf (polyperfect)"));
    EXPECT_TRUE(has("Lion Male (polyperfect)"));
    EXPECT_TRUE(has("Lion Female (polyperfect)"));
    EXPECT_TRUE(has("Fox (polyperfect)"));
    EXPECT_TRUE(has("Fox (MalberS)"));
    EXPECT_TRUE(has("Wolf (MalberS)"));
    EXPECT_FALSE(has("Crocodile (polyperfect)")); // a rig with no clips
    EXPECT_FALSE(has("Dolphin (polyperfect)"));   // the meadow has no water
    EXPECT_EQ(animals.size(), 6u);
    for (const kke_unity::AnimalSpec& a : animals) {
        if (a.label == "Wolf (polyperfect)") {
            EXPECT_EQ(a.model.filename(), "SKM_Wolf_Animations.fbx");
            ASSERT_EQ(a.moreClips.size(), 1u);
            EXPECT_EQ(a.moreClips[0].filename(), "SKM_Wolf_Animations_Howl.fbx");
        }
        if (a.label == "Lion Male (polyperfect)") {
            EXPECT_TRUE(a.moreClips.empty()); // the female is another animal
        }
        if (a.label == "Fox (MalberS)") {
            EXPECT_EQ(a.model.filename(), "Fox.FBX"); // not the 4x4 or the corgi
            std::vector<std::string> clips;
            for (const fs::path& f : a.clipFiles) clips.push_back(f.filename().string());
            EXPECT_EQ(clips, (std::vector<std::string>{ "Fox.FBX", "Fox_Idles.FBX", "Fox_Run.FBX", "Fox_Walk.FBX" }));
            EXPECT_EQ(a.moreClips.size(), 2u); // attacks, walking back: when it is picked
        }
        if (a.label == "Wolf (MalberS)") {
            EXPECT_EQ(a.model.filename(), "Wolf Pa v2.FBX"); // the v2 model for the v2 clips
            ASSERT_GE(a.clipFiles.size(), 2u);
            EXPECT_EQ(a.clipFiles[1].filename(), "Wolf_Walk.fbx");
        }
    }
}

TEST(UnityStore, APersonsClipPackIsNoAnimal) {
    // Kevin Iglesias' pack has <...>/Human Animations/Models beside
    // .../Animations, like a MalberS animal.
    const fs::path root = fs::temp_directory_path() / "kke_unity_store_people";
    fs::remove_all(root);
    const fs::path human = root / "Human Basic Motions FREE" / "Assets" / "Kevin Iglesias" / "Human Animations";
    touch(human / "Models" / "HumanM_Model.fbx");
    touch(human / "Animations" / "HumanM@Idle01.fbx");
    EXPECT_TRUE(kke_unity::findAnimals(kke_unity::scanStore(root)).empty());
    EXPECT_TRUE(kke_unity::isPeople("Human Animations"));
    EXPECT_FALSE(kke_unity::isPeople("Wolf"));
    fs::remove_all(root);
}

TEST(UnityStore, PicksClipsForWhatAnAnimalDoes) {
    const kke_unity::ClipRoles fox = kke_unity::pickClipRoles(
        { "Fox_Walk Right", "Fox_Walk", "Fox_WalkBack", "Fox_Idle02", "Fox_Idle01", "Fox_Run_Left", "Fox_Run", "Fox_Jump_Run", "Fox_Turn180 Left" });
    EXPECT_EQ(fox.walk, 1);
    EXPECT_EQ(fox.idle, 3); // the shortest name wins; equal lengths keep the first
    EXPECT_EQ(fox.run, 6);
    EXPECT_EQ(fox.fly, -1);
    const kke_unity::ClipRoles deer = kke_unity::pickClipRoles({ "Deer_Idle", "Deer_Walk", "Deer_Trot", "Deer_Death" });
    EXPECT_EQ(deer.run, 2); // a trot when there is no run
    const kke_unity::ClipRoles eagle = kke_unity::pickClipRoles({ "Eagle_Idle", "Eagle_Fly_Start", "Eagle_Fly", "Eagle_Glide" });
    EXPECT_EQ(eagle.fly, 2);
    EXPECT_EQ(eagle.walk, -1);
    EXPECT_EQ(kke_unity::pickClipRoles({}).idle, -1);
}

TEST(UnityStore, EffectsKeepTheirPackAndSubEffects) {
    const json effects = { { "explosion", { { "layers", json::array({ { { "kind", "spark" }, { "onDeath", "explosion__debris" } } }) } } },
                           { "explosion__debris", { { "layers", json::array({ { { "kind", "flake" } } }) } } } };
    const json named = kke_unity::prefixEffects(effects, "Procedural fire: ");
    ASSERT_TRUE(named.contains("Procedural fire: explosion"));
    ASSERT_TRUE(named.contains("Procedural fire: explosion__debris"));
    EXPECT_EQ(named["Procedural fire: explosion"]["layers"][0]["onDeath"], "Procedural fire: explosion__debris");
    EXPECT_TRUE(kke_unity::isSubEffect("Procedural fire: explosion__debris"));
    EXPECT_FALSE(kke_unity::isSubEffect("Procedural fire: explosion"));
    EXPECT_TRUE(kke_unity::prefixEffects(json::array(), "x").empty());
    // A system the converter could not rebuild leaves an effect with no layers: gone, and so is the onDeath to it.
    const json hollow = { { "fireball", { { "layers", json::array({ { { "kind", "glow" }, { "onDeath", "fireball__core" } } }) } } },
                          { "fireball__core", { { "layers", json::array() } } } };
    const json kept = kke_unity::prefixEffects(hollow, "P: ");
    EXPECT_EQ(kept.size(), 1u);
    EXPECT_FALSE(kept["P: fireball"]["layers"][0].contains("onDeath"));
}

TEST(UnityStore, SaysHowAnEffectTranslated) {
    const json entry = { { "source", "Assets/Hovl Studio/Procedural fire/Prefabs/Explosion.prefab" },
                         { "systems", json::array({ { { "system", "Smoke" }, { "kind", "smoke" }, { "why", "smoke/dust texture" }, { "texture", "Smoke26.png" }, { "layers", 1 }, { "subEmitter", false } },
                                                   { { "system", "Distortion" }, { "kind", "" }, { "why", "a screen distortion shader" }, { "layers", 0 } },
                                                   { { "system", "Debris" }, { "kind", "flake" }, { "why", "mesh particles" }, { "layers", 1 }, { "subEmitter", true } },
                                                   { { "system", "Core" }, { "kind", "glow" }, { "texture", "Fireball.tif" }, { "textureColour", json::array({ 1.0, 0.5, 0.1 }) }, { "layers", 1 } } }) },
                         { "notes", json::array({ "Explosion: velocity over life added to its speed" }) } };
    const std::vector<std::string> lines = kke_unity::translationLines(entry);
    ASSERT_EQ(lines.size(), 6u);
    EXPECT_EQ(lines[0], "Prefab: Explosion.prefab");
    EXPECT_EQ(lines[1], "Smoke -> smoke (smoke/dust texture), its texture Smoke26.png not drawn");
    EXPECT_EQ(lines[2], "Distortion -> left out (a screen distortion shader)");
    EXPECT_EQ(lines[3], "Debris -> flake (mesh particles), plays when a particle dies");
    EXPECT_EQ(lines[4], "Core -> glow, its texture Fireball.tif not drawn, its colour kept");
    EXPECT_EQ(lines[5], "Explosion: velocity over life added to its speed");
    EXPECT_TRUE(kke_unity::translationLines(json()).empty());
}
