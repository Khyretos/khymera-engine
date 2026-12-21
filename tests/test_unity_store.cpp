// The Unity import demo's view of an unpacked Unity pack library
// (plugins/unity_import/src/UnityStore.h): models and clip files, textures
// from the packs' material files, animals that can roam, clip roles by
// name, and the converted particle effects.

#include "TestEnv.h"
#include "UnityStore.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <map>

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
    const fs::path root = khy_test::tempRoot() / "khy_unity_store";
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
    touch(pp / "Fox" / "SKM_Fox.fbx.khy-clips.json", "{}");  // one file, cut by its clip list
    touch(root / "Low Poly Animated Animals" / "Assets" / "polyperfect" / "Textures" / "Wolf.png");
    touch(root / "Low Poly Animated Animals" / "khy-materials.json",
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
    // A 4x4 file of another variant is no twin of the plain one.
    touch(fox / "Models" / "FoxCorgi 4x4.fbx");
    const fs::path tiger = root / "Poly Art Animal Forest Set" / "Assets" / "Malbers Animations" / "Forest Pack" / "Tiger";
    touch(tiger / "Models" / "Tiger.FBX");
    touch(tiger / "Models" / "Tiger4x4.fbx");
    touch(tiger / "Anims" / "Feline_Walk.FBX");
    const fs::path wolf = root / "Poly Art Animal Forest Set" / "Assets" / "Malbers Animations" / "Forest Pack" / "Wolf";
    touch(wolf / "Models" / "Wolf Magic.FBX");
    touch(wolf / "Models" / "Wolf Pa v2.FBX");
    touch(wolf / "Animations v2" / "Locomotion" / "Wolf_Walk.fbx");
    touch(wolf / "Anims" / "Canine_Walk.FBX");

    touch(root / "Human Basic Motions FREE" / "Assets" / "Kevin Iglesias" / "Male" / "HumanM@Walk01_Forward.fbx");
    touch(root / "Human Basic Motions FREE" / "Assets" / "Kevin Iglesias" / "Models" / "HumanM_Model.fbx");
    touch(root / "Procedural fire" / "khy-effects.json", "{}");
    touch(root / "Procedural fire" / "khy-effects-report.json", "{}");
    touch(root / "Save Game Free" / "Assets" / "Readme.txt"); // nothing to show: left out
    touch(root / "_nested" / "Something" / "Model.fbx");      // tool folders: left out
    return root;
}

const khy_unity::StorePack* pack(const std::vector<khy_unity::StorePack>& packs, const std::string& name) {
    for (const khy_unity::StorePack& p : packs)
        if (p.name == name) return &p;
    return nullptr;
}

} // namespace

TEST(UnityStore, ScansPacksModelsAndClipFiles) {
    const fs::path root = makeLibrary();
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 4u); // not "Save Game Free" (no models or effects), not "_nested"
    EXPECT_EQ(packs[0].name, "Human Basic Motions FREE"); // sorted by name
    const khy_unity::StorePack* human = pack(packs, "Human Basic Motions FREE");
    ASSERT_NE(human, nullptr);
    EXPECT_EQ(human->models.size(), 2u);
    ASSERT_EQ(human->animations.size(), 1u);
    EXPECT_EQ(human->animations[0], "Assets/Kevin Iglesias/Male/HumanM@Walk01_Forward.fbx");
    const khy_unity::StorePack* fire = pack(packs, "Procedural fire");
    ASSERT_NE(fire, nullptr);
    EXPECT_TRUE(fire->models.empty());
    EXPECT_EQ(fire->effects.filename(), "khy-effects.json");
    EXPECT_EQ(fire->report.filename(), "khy-effects-report.json");
    EXPECT_TRUE(khy_unity::scanStore(root / "missing").empty());
}

TEST(UnityStore, TexturesComeFromThePacksMaterials) {
    const fs::path root = makeLibrary();
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    const khy_unity::StorePack* animals = pack(packs, "Low Poly Animated Animals");
    ASSERT_NE(animals, nullptr);
    const fs::path wolf = root / "Low Poly Animated Animals" / "Assets" / "polyperfect" / "Textures" / "Wolf.png";
    // By material name anywhere in the pack.
    EXPECT_EQ(khy_unity::textureFor(*animals, "any.fbx", "Wolf_Mat"), wolf.string());
    // The model's own remap of its FBX material name.
    EXPECT_EQ(khy_unity::textureFor(*animals, "Assets/polyperfect/Meshes/Animals/Wolf/SKM_Wolf_Rig.fbx", "lambert1"), wolf.string());
    EXPECT_EQ(khy_unity::textureFor(*animals, "Assets/other.fbx", "lambert1"), "");
    // A prefab dresses the whole model: any material name of that file.
    EXPECT_EQ(khy_unity::textureFor(*animals, "Assets/polyperfect/Meshes/Animals/Wolf/SKM_Wolf_Animations.fbx", "Wolf-new"), wolf.string());
    // A texture the material names that isn't there, or no such material: none.
    EXPECT_EQ(khy_unity::textureFor(*animals, "any.fbx", "Gone"), "");
    EXPECT_EQ(khy_unity::textureFor(*animals, "any.fbx", "Nope"), "");
}

TEST(UnityStore, AnAnimalNoPrefabNamesWearsTheTextureCalledLikeIt) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_camel";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    touch(pack / "Assets" / "Meshes" / "Camel" / "SKM_Camel_Dromedary_Animations.fbx");
    touch(pack / "Assets" / "Textures" / "Camel_Dromedary_COL_2k.png");
    touch(pack / "Assets" / "Textures" / "Legacy" / "Camel_Dromedary_Legacy_COL_1k.png");
    touch(pack / "Assets" / "Art" / "Steve_Pants.psd");
    touch(pack / "khy-materials.json",
          json{ { "byName", { { "Camel_Dromedary", "Assets/Textures/Camel_Dromedary_COL_2k.png" },
                              { "Camel_Old", "Assets/Textures/Legacy/Camel_Dromedary_Legacy_COL_1k.png" } } } }.dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    EXPECT_EQ(khy_unity::textureFor(packs[0], "Assets/Meshes/Camel/SKM_Camel_Dromedary_Animations.fbx", "lambert2"),
              (pack / "Assets" / "Textures" / "Camel_Dromedary_COL_2k.png").string());
    EXPECT_EQ(khy_unity::textureFor(packs[0], "Assets/Meshes/Camel/Camel_Dromedary.fbx", "lambert2"), ""); // not a polyperfect skinned mesh
    // Every image folder, for a texture an FBX remembers by a path that isn't there.
    EXPECT_EQ(packs[0].textureDirs.size(), 3u);
    fs::remove_all(root);
}

TEST(UnityStore, AnimationFilesByName) {
    EXPECT_TRUE(khy_unity::looksLikeAnimation("Assets/K/HumanM@Walk01_Forward.fbx"));
    EXPECT_TRUE(khy_unity::looksLikeAnimation("Assets/Malbers/Fox/Anims/Fox_Walk.FBX"));
    EXPECT_TRUE(khy_unity::looksLikeAnimation("Assets/Huge Mocap Library/143_18.fbx"));
    EXPECT_TRUE(khy_unity::looksLikeAnimation("Assets/Everyday Motion Pack/Sit.fbx"));
    EXPECT_FALSE(khy_unity::looksLikeAnimation("Assets/Polytope/Meshes/Trees/PT_Pine_Tree_03_green.fbx"));
}

TEST(UnityStore, FindsAnimalsThatCanRoam) {
    const fs::path root = makeLibrary();
    const std::vector<khy_unity::AnimalSpec> animals = khy_unity::findAnimals(khy_unity::scanStore(root));
    std::vector<std::string> labels;
    labels.reserve(animals.size());
    for (const khy_unity::AnimalSpec& a : animals) labels.push_back(a.label);
    auto has = [&](const std::string& l) { return std::find(labels.begin(), labels.end(), l) != labels.end(); };
    EXPECT_TRUE(has("Wolf (polyperfect)"));
    EXPECT_TRUE(has("Lion Male (polyperfect)"));
    EXPECT_TRUE(has("Lion Female (polyperfect)"));
    EXPECT_TRUE(has("Fox (polyperfect)"));
    EXPECT_TRUE(has("Fox (MalberS)"));
    EXPECT_TRUE(has("Wolf (MalberS)"));
    EXPECT_TRUE(has("Tiger (MalberS)"));
    EXPECT_FALSE(has("Crocodile (polyperfect)")); // a rig with no clips
    EXPECT_FALSE(has("Dolphin (polyperfect)"));   // the meadow has no water
    EXPECT_EQ(animals.size(), 7u);
    for (const khy_unity::AnimalSpec& a : animals) {
        if (a.label == "Wolf (polyperfect)") {
            EXPECT_EQ(a.model.filename(), "SKM_Wolf_Animations.fbx");
            ASSERT_EQ(a.moreClips.size(), 1u);
            EXPECT_EQ(a.moreClips[0].filename(), "SKM_Wolf_Animations_Howl.fbx");
        }
        if (a.label == "Lion Male (polyperfect)") {
            EXPECT_TRUE(a.moreClips.empty()); // the female is another animal
        }
        if (a.label == "Fox (MalberS)") {
            // The plain fox's 4x4 twin (the UVs the pack's palettes and prefab use, row 37), not the corgi.
            EXPECT_EQ(a.model.filename(), "Fox4x4.fbx");
            std::vector<std::string> clips;
            clips.reserve(a.clipFiles.size());
            for (const fs::path& f : a.clipFiles) clips.push_back(f.filename().string());
            EXPECT_EQ(clips, (std::vector<std::string>{ "Fox4x4.fbx", "Fox_Idles.FBX", "Fox_Run.FBX", "Fox_Walk.FBX" }));
            EXPECT_EQ(a.moreClips.size(), 2u); // attacks, walking back: when it is picked
        }
        if (a.label == "Tiger (MalberS)") { EXPECT_EQ(a.model.filename(), "Tiger4x4.fbx"); } // row 37: the palette's UVs
        if (a.label == "Wolf (MalberS)") {
            EXPECT_EQ(a.model.filename(), "Wolf Pa v2.FBX"); // the v2 model for the v2 clips (no 4x4 twin)
            ASSERT_GE(a.clipFiles.size(), 2u);
            EXPECT_EQ(a.clipFiles[1].filename(), "Wolf_Walk.fbx");
        }
    }
}

TEST(UnityStore, APersonsClipPackIsNoAnimal) {
    // Kevin Iglesias' pack has <...>/Human Animations/Models beside
    // .../Animations, like a MalberS animal.
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_people";
    fs::remove_all(root);
    const fs::path human = root / "Human Basic Motions FREE" / "Assets" / "Kevin Iglesias" / "Human Animations";
    touch(human / "Models" / "HumanM_Model.fbx");
    touch(human / "Animations" / "HumanM@Idle01.fbx");
    EXPECT_TRUE(khy_unity::findAnimals(khy_unity::scanStore(root)).empty());
    EXPECT_TRUE(khy_unity::isPeople("Human Animations"));
    EXPECT_FALSE(khy_unity::isPeople("Wolf"));
    fs::remove_all(root);
}

TEST(UnityStore, PicksClipsForWhatAnAnimalDoes) {
    const khy_unity::ClipRoles fox = khy_unity::pickClipRoles(
        { "Fox_Walk Right", "Fox_Walk", "Fox_WalkBack", "Fox_Idle02", "Fox_Idle01", "Fox_Run_Left", "Fox_Run", "Fox_Jump_Run", "Fox_Turn180 Left" });
    EXPECT_EQ(fox.walk, 1);
    EXPECT_EQ(fox.idle, 3); // the shortest name wins; equal lengths keep the first
    EXPECT_EQ(fox.run, 6);
    EXPECT_EQ(fox.fly, -1);
    const khy_unity::ClipRoles deer = khy_unity::pickClipRoles({ "Deer_Idle", "Deer_Walk", "Deer_Trot", "Deer_Death" });
    EXPECT_EQ(deer.run, 2); // a trot when there is no run
    const khy_unity::ClipRoles eagle = khy_unity::pickClipRoles({ "Eagle_Idle", "Eagle_Fly_Start", "Eagle_Fly", "Eagle_Glide" });
    EXPECT_EQ(eagle.fly, 2);
    EXPECT_EQ(eagle.walk, -1);
    EXPECT_EQ(khy_unity::pickClipRoles({}).idle, -1);
}

TEST(UnityStore, EffectsKeepTheirPackAndSubEffects) {
    const json effects = { { "explosion", { { "layers", json::array({ { { "kind", "spark" }, { "onDeath", "explosion__debris" } } }) } } },
                           { "explosion__debris", { { "layers", json::array({ { { "kind", "flake" } } }) } } } };
    const json named = khy_unity::prefixEffects(effects, "Procedural fire: ");
    ASSERT_TRUE(named.contains("Procedural fire: explosion"));
    ASSERT_TRUE(named.contains("Procedural fire: explosion__debris"));
    EXPECT_EQ(named["Procedural fire: explosion"]["layers"][0]["onDeath"], "Procedural fire: explosion__debris");
    EXPECT_TRUE(khy_unity::isSubEffect("Procedural fire: explosion__debris"));
    EXPECT_FALSE(khy_unity::isSubEffect("Procedural fire: explosion"));
    EXPECT_TRUE(khy_unity::prefixEffects(json::array(), "x").empty());
    // A system the converter could not rebuild leaves an effect with no layers: gone, and so is the onDeath to it.
    const json hollow = { { "fireball", { { "layers", json::array({ { { "kind", "glow" }, { "onDeath", "fireball__core" } } }) } } },
                          { "fireball__core", { { "layers", json::array() } } } };
    const json kept = khy_unity::prefixEffects(hollow, "P: ");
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
    const std::vector<std::string> lines = khy_unity::translationLines(entry);
    ASSERT_EQ(lines.size(), 6u);
    EXPECT_EQ(lines[0], "Prefab: Explosion.prefab");
    EXPECT_EQ(lines[1], "Smoke -> smoke (smoke/dust texture), its texture Smoke26.png not drawn");
    EXPECT_EQ(lines[2], "Distortion -> left out (a screen distortion shader)");
    EXPECT_EQ(lines[3], "Debris -> flake (mesh particles), plays when a particle dies");
    EXPECT_EQ(lines[4], "Core -> glow, its texture Fireball.tif not drawn, its colour kept");
    EXPECT_EQ(lines[5], "Explosion: velocity over life added to its speed");
    EXPECT_TRUE(khy_unity::translationLines(json()).empty());
}

namespace {

// A static box part named `name` from `lo` to `hi` (8 corners, no triangles needed).
khy::ModelMesh boxPart(const std::string& name, glm::vec3 lo, glm::vec3 hi) {
    khy::ModelMesh m;
    m.name = name;
    for (int i = 0; i < 8; ++i) {
        khy::ModelVertex v;
        v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
        m.vertices.push_back(v);
    }
    m.indices = { 0, 1, 2 };
    return m;
}

} // namespace

TEST(UnityStore, OneOfEachLookOfAnAnimal) {
    khy::ModelData boar;
    boar.meshes.push_back(boxPart("Fangs 002", { 0.4f, 0.4f, 0.9f }, { 0.6f, 0.5f, 1.1f }));
    boar.meshes.push_back(boxPart("Fangs 001", { 0.41f, 0.4f, 0.9f }, { 0.6f, 0.52f, 1.1f }));
    boar.meshes.push_back(boxPart("Poly Art Boar", { 0, 0, 0 }, { 1, 1, 1.2f }));
    boar.meshes.push_back(boxPart("Poly Art Boar", { 0, 0, 0 }, { 1, 1, 1.2f })); // its second material: the same part
    boar.meshes.push_back(boxPart("Eye_L", { 0.7f, 0.7f, 1.0f }, { 0.75f, 0.75f, 1.05f }));
    boar.meshes.push_back(boxPart("Eye_R", { 0.25f, 0.7f, 1.0f }, { 0.3f, 0.75f, 1.05f }));
    boar.meshes.push_back(boxPart("Horns_Seperated", { 0.2f, 0.9f, 0.9f }, { 0.8f, 1.0f, 1.1f }));
    boar.meshes.push_back(boxPart("cow-cattle-horns", { 0, 0, 0 }, { 1, 1.05f, 1.2f }));
    boar.boundsMax = glm::vec3(1, 1.05f, 1.2f);
    const std::vector<std::string> gone = khy_unity::dropAlternativeParts(boar);
    // Fangs 001 is Fangs 002's other look; the horns are a word of the
    // bigger part they sit in. Static bodies of a size stay (only skinned
    // bodies are each other's looks), and so do both eyes and the boar's
    // two-material body.
    EXPECT_EQ(gone, (std::vector<std::string>{ "Fangs 001", "Horns_Seperated" }));
    EXPECT_EQ(boar.meshes.size(), 6u);
    // Skinned bodies of about one size in one place: the first stays.
    khy::ModelData bear;
    bear.meshes.push_back(boxPart("BearGrizzly", { 0, 0, 0 }, { 1, 1, 2 }));
    bear.meshes.push_back(boxPart("BearWild", { -0.05f, 0, 0 }, { 1.05f, 1.1f, 2 }));
    bear.meshes.push_back(boxPart("Spider_Leg_1", { 3, 0, 0 }, { 4, 1, 1 }));
    bear.meshes.push_back(boxPart("Spider_Leg_2", { 5, 0, 0 }, { 6, 1, 1 })); // alike, but somewhere else
    for (khy::ModelMesh& m : bear.meshes) {
        m.skinned = true;
        for (khy::ModelVertex& v : m.vertices) v.weights = glm::vec4(1, 0, 0, 0);
    }
    bear.bones.push_back(khy::ModelBone{ "root", -1, glm::mat4(1.0f), glm::mat4(1.0f) });
    bear.boundsMax = glm::vec3(6, 1.1f, 2);
    EXPECT_EQ(khy_unity::dropAlternativeParts(bear), (std::vector<std::string>{ "BearWild" }));
}

TEST(UnityStore, ScalesAModelAsUnityImportsIt) {
    const fs::path dir = khy_test::tempRoot() / "khy_unity_store_scale";
    fs::remove_all(dir);
    touch(dir / "SKM_Pig.fbx.meta", "fileFormatVersion: 2\nModelImporter:\n  meshes:\n    globalScale: 10\n    useFileScale: 1\n");
    touch(dir / "Plain.fbx.meta", "fileFormatVersion: 2\n");
    EXPECT_FLOAT_EQ(khy_unity::unityImportScale(dir / "SKM_Pig.fbx"), 10.0f);
    EXPECT_FLOAT_EQ(khy_unity::unityImportScale(dir / "Plain.fbx"), 1.0f);
    EXPECT_FLOAT_EQ(khy_unity::unityImportScale(dir / "Missing.fbx"), 1.0f);
    fs::remove_all(dir);

    // A skinned part, one bone 0.1 up, a clip that lifts it 0.05: ten
    // times as big, it stands 1 m up and lifts 0.5 m, turns unchanged.
    khy::ModelData pig;
    khy::ModelMesh body = boxPart("Pig", { -0.05f, 0, -0.05f }, { 0.05f, 0.08f, 0.05f });
    body.skinned = true;
    for (khy::ModelVertex& v : body.vertices) {
        v.joints = glm::uvec4(0);
        v.weights = glm::vec4(1, 0, 0, 0);
    }
    pig.meshes.push_back(body);
    const glm::mat4 restAt = glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.1f, 0)) * glm::mat4_cast(glm::angleAxis(0.5f, glm::vec3(0, 1, 0)));
    pig.bones.push_back(khy::ModelBone{ "hips", -1, restAt, glm::inverse(restAt) });
    khy::ModelAnimation lift;
    lift.frames = { { restAt }, { glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.05f, 0)) * restAt } };
    pig.animations.push_back(lift);
    pig.boundsMax = glm::vec3(0.05f, 0.08f, 0.05f);
    khy_unity::scaleModel(pig, 10.0f);
    EXPECT_NEAR(pig.boundsMax.y, 0.8f, 1e-5f);
    EXPECT_NEAR(pig.bones[0].localRest[3].y, 1.0f, 1e-5f);
    EXPECT_NEAR(pig.animations[0].frames[1][0][3].y, 1.5f, 1e-5f);
    EXPECT_NEAR(pig.bones[0].localRest[0].x, restAt[0].x, 1e-6f); // the turn stays
    // Skinned at rest, the top of the body is 10x as high.
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(pig, { pig.bones[0].localRest });
    float top = 0.0f;
    for (const khy::ModelVertex& v : pig.meshes[0].vertices) {
        glm::vec3 p, n;
        khy::skinVertex(v, skin, p, n);
        top = std::max(top, p.y);
    }
    EXPECT_NEAR(top, 0.8f, 1e-4f);
}

TEST(UnityStore, APrefabDressesEachPart) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_parts";
    fs::remove_all(root);
    const fs::path pack = root / "Poly Art Animal Forest Set";
    touch(pack / "Boar" / "Boar.FBX");
    touch(pack / "khy-baked" / "Tusk White.png");
    touch(pack / "khy-materials.json",
          json{ { "parts", { { "Boar/Boar.FBX", { { "Fangs 001", "khy-baked/Tusk White.png" }, { "Magic", "khy-baked/Gone.png" } } } } } }.dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    EXPECT_EQ(khy_unity::partTextureFor(packs[0], "Boar/Boar.FBX", "Fangs 001"), (pack / "khy-baked" / "Tusk White.png").string());
    EXPECT_EQ(khy_unity::partTextureFor(packs[0], "Boar/Boar.FBX", "Magic"), ""); // not there
    EXPECT_EQ(khy_unity::partTextureFor(packs[0], "Boar/Boar.FBX", "Body"), "");
    EXPECT_EQ(khy_unity::partTextureFor(packs[0], "Other.fbx", "Fangs 001"), "");
    fs::remove_all(root);
}

// MalberS lists the "Magic" glow shell before the body (fox, wolf, moose):
// the body stays, the glow is an optional set, off. Spots over a body
// (cougar, giraffe) are never another look of it.
TEST(UnityStore, TheBodyStaysTheGlowGoesTheSpotsStay) {
    auto skinnedPart = [](const std::string& name, glm::vec3 lo, glm::vec3 hi) {
        khy::ModelMesh m = boxPart(name, lo, hi);
        m.skinned = true;
        for (khy::ModelVertex& v : m.vertices) v.weights = glm::vec4(1, 0, 0, 0);
        return m;
    };
    khy::ModelData fox;
    fox.bones.push_back(khy::ModelBone{ "CG", -1, glm::mat4(1.0f), glm::mat4(1.0f) });
    fox.meshes.push_back(skinnedPart("Magic", { 0, 0, 0 }, { 1, 1, 2 }));
    fox.meshes.push_back(skinnedPart("Fox", { 0, 0, 0 }, { 1, 1, 2 }));
    fox.meshes.push_back(skinnedPart("Spots", { 0.05f, 0.05f, 0.05f }, { 0.95f, 0.95f, 1.9f }));
    fox.boundsMax = glm::vec3(1, 1, 2);
    const std::vector<khy_unity::PartGroup> groups = khy_unity::alternativeParts(fox);
    ASSERT_EQ(groups.size(), 1u);
    EXPECT_TRUE(groups[0].optional);
    EXPECT_EQ(groups[0].parts, (std::vector<std::string>{ "Magic" }));
    EXPECT_EQ(khy_unity::dropAlternativeParts(fox), (std::vector<std::string>{ "Magic" }));
    ASSERT_EQ(fox.meshes.size(), 2u);
    EXPECT_EQ(fox.meshes[0].name, "Fox");
    EXPECT_EQ(fox.meshes[1].name, "Spots");

    // Two bear bodies: one set, the first shown; showParts picks the other.
    khy::ModelData bear;
    bear.bones = fox.bones;
    bear.meshes.push_back(skinnedPart("BearGrizzly", { 0, 0, 0 }, { 1, 1, 2 }));
    bear.meshes.push_back(skinnedPart("BearWild", { -0.05f, 0, 0 }, { 1.05f, 1.1f, 2 }));
    bear.meshes.push_back(skinnedPart("Magic", { 0, 0, 0 }, { 1, 1, 2 }));
    bear.boundsMax = glm::vec3(1.05f, 1.1f, 2);
    const std::vector<khy_unity::PartGroup> bg = khy_unity::alternativeParts(bear);
    ASSERT_EQ(bg.size(), 2u);
    EXPECT_EQ(bg[0].parts, (std::vector<std::string>{ "BearGrizzly", "BearWild" }));
    khy::ModelData wild = bear;
    khy_unity::showParts(wild, bg, { 1, 1 }); // the wild body, glow on
    ASSERT_EQ(wild.meshes.size(), 2u);
    EXPECT_EQ(wild.meshes[0].name, "BearWild");
    EXPECT_EQ(wild.meshes[1].name, "Magic");
}

// A face wound against all three of its normals is turned round; a right
// face across a crease (one corner's smoothed normal against it) is left.
TEST(UnityStore, FacesTheWrongWayAreTurnedRound) {
    khy::ModelData m;
    khy::ModelMesh mesh;
    mesh.name = "elephant";
    for (int i = 0; i < 4; ++i) {
        // Four triangles in the ground plane, normals up.
        for (glm::vec3 p : { glm::vec3(i, 0, 0), glm::vec3(i, 0, 1), glm::vec3(i + 1, 0, 0) }) {
            khy::ModelVertex v;
            v.position = p;
            v.normal = glm::vec3(0, 1, 0);
            mesh.vertices.push_back(v);
        }
        const uint32_t b = static_cast<uint32_t>(i * 3);
        if (i == 2) mesh.indices.insert(mesh.indices.end(), { b, b + 2, b + 1 }); // the slip
        else mesh.indices.insert(mesh.indices.end(), { b, b + 1, b + 2 });
    }
    // A right face across a sharp crease: smoothed normals, one corner's
    // pointing against it. Turning it would cut a hole (task 137).
    for (glm::vec3 p : { glm::vec3(10, 0, 0), glm::vec3(10, 0, 1), glm::vec3(11, 0, 0) }) {
        khy::ModelVertex v;
        v.position = p;
        v.normal = p.x > 10.5f ? glm::normalize(glm::vec3(1, -0.2f, 0)) : glm::vec3(0, 1, 0);
        mesh.vertices.push_back(v);
    }
    mesh.indices.insert(mesh.indices.end(), { 12u, 13u, 14u });
    m.meshes.push_back(mesh);
    EXPECT_EQ(khy_unity::turnFacesOut(m), 1u);
    EXPECT_EQ(khy_unity::turnFacesOut(m), 0u); // all out now
    const glm::vec3 a = m.meshes[0].vertices[6].position;
    const uint32_t* t = &m.meshes[0].indices[6];
    const glm::vec3 n = glm::cross(m.meshes[0].vertices[t[1]].position - a, m.meshes[0].vertices[t[2]].position - a);
    EXPECT_GT(n.y, 0.0f);
}

TEST(UnityStore, ReadsTheMocapIndexAndSkipsEmptyPacks) {
    const fs::path dir = khy_test::tempRoot() / "khy_unity_store_index";
    fs::remove_all(dir);
    touch(dir / "cmu-mocap-index-text.rtf",
          "{\\rtf1\\ansi{\\fonttbl\\f0\\fswiss Helvetica;}\\f0\\pard\n01_01\\tab playground - forward jumps, turn around\\par\n"
          "06_13 \\tab basketball - dribble\\par\nSubject #1 (climb)\\par\n}");
    const std::map<std::string, std::string> titles = khy_unity::readClipIndex(dir / "cmu-mocap-index-text.rtf");
    ASSERT_EQ(titles.size(), 2u);
    EXPECT_EQ(titles.at("01_01"), "playground - forward jumps, turn around");
    EXPECT_EQ(titles.at("06_13"), "basketball - dribble");
    fs::remove_all(dir);
    EXPECT_TRUE(khy_unity::skippedPack("Status Effects FREE"));
    EXPECT_TRUE(khy_unity::skippedPack("Particle Pack Starter Assets"));
    EXPECT_FALSE(khy_unity::skippedPack("Unity Particle Pack"));
}

TEST(UnityStore, APrefabLookDressesTheModel) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_looks";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    touch(pack / "Bear" / "SKM_Bear_Rig.fbx");
    touch(pack / "T" / "Polar.png");
    touch(pack / "T" / "Tusk.png");
    touch(pack / "khy-materials.json",
          json{ { "looks", { { "Bear/SKM_Bear_Rig.fbx", { { "Bear_Polar", { { "*", "T/Polar.png" }, { "Teeth", "T/Tusk.png" } } } } } } } }.dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    EXPECT_EQ(khy_unity::lookTexture(packs[0], "Bear/SKM_Bear_Rig.fbx", "Bear_Polar", "Body"), (pack / "T" / "Polar.png").string());
    EXPECT_EQ(khy_unity::lookTexture(packs[0], "Bear/SKM_Bear_Rig.fbx", "Bear_Polar", "Teeth"), (pack / "T" / "Tusk.png").string());
    EXPECT_EQ(khy_unity::lookTexture(packs[0], "Bear/SKM_Bear_Rig.fbx", "Other", "Body"), "");
    fs::remove_all(root);
}

// Task 137: the polyperfect tiger's clip file wore another texture. Its
// material ("tiger") is found the way Unity's importer finds it.
TEST(UnityStore, AMaterialIsFoundTheWayUnityFindsIt) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_search";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    const std::string animals = "Assets/polyperfect/Meshes/Animals/";
    touch(pack / animals / "Tiger" / "SKM_Tiger_Rig.fbx");
    touch(pack / animals / "Tiger" / "SKM_Tiger_Animations.fbx");
    touch(pack / animals / "Zebra" / "SKM_Zebra_Animations.fbx");
    touch(pack / animals / "Lion" / "SKM_Lion_Animations.fbx");
    touch(pack / animals / "Lion" / "Legacy" / "SKM_Lion_Legacy.fbx");
    touch(pack / animals / "Giraffe" / "SKM_Giraffe_Animations.fbx");
    touch(pack / animals / "Elephant" / "SKM_Elephant_Animations.fbx");
    for (const char* t : { "Tiger_COL.png", "Legacy_Atlas.png", "Zebra_COL.png", "Zebra_Prefab.png", "Lion_COL.png", "Lion_Old.png", "Lion_Far.png",
                           "Giraffe_COL.png", "Giraffe_Spots.png", "Elephant_COL.png" })
        touch(pack / "Assets" / "polyperfect" / "Textures" / t);
    auto tex = [](const char* t) { return std::string("Assets/polyperfect/Textures/") + t; };
    touch(pack / "khy-materials.json",
          json{ // The pack-wide name match the tiger's clip file used to fall to: an old atlas.
                { "byName", { { "tiger", tex("Legacy_Atlas.png") } } },
                // Only the rig's .meta remaps "tiger".
                { "byModel", { { animals + "Tiger/SKM_Tiger_Rig.fbx", { { "tiger", tex("Tiger_COL.png") } } },
                               // The rig's prefab skin, handed to the clip file beside it.
                               { animals + "Giraffe/SKM_Giraffe_Animations.fbx", { { "*", tex("Giraffe_COL.png") } } } } },
                { "matFiles",
                  { { animals + "Zebra/Materials/Zebra.mat", tex("Zebra_COL.png") },
                    { "Assets/polyperfect/Prefabs/Materials/Zebra.mat", tex("Zebra_Prefab.png") },
                    { "Assets/polyperfect/Materials/Animals/Lion.mat", tex("Lion_COL.png") },
                    { "Assets/polyperfect/Legacy/Materials/Lion.mat", tex("Lion_Old.png") },
                    { "Assets/Other/Lion.mat", tex("Lion_Far.png") },
                    { animals + "Giraffe/Materials/Giraffe.mat", tex("Giraffe_COL.png") },
                    { animals + "Giraffe/Materials/Giraffe_Spots.mat", tex("Giraffe_Spots.png") },
                    { animals + "Elephant/Materials/Elephant_Skin.mat", tex("Elephant_COL.png") } } } }
              .dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    const fs::path textures = pack / "Assets" / "polyperfect" / "Textures";
    std::string why;
    // The clip file beside the rig: the rig's remap, not the pack-wide name.
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Tiger/SKM_Tiger_Animations.fbx", "tiger", &why), (textures / "Tiger_COL.png").string());
    EXPECT_EQ(why, "the remap of SKM_Tiger_Rig.fbx");
    // A Materials folder next to the model, name in any case (Unity's search).
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Zebra/SKM_Zebra_Animations.fbx", "zebra", &why), (textures / "Zebra_COL.png").string());
    EXPECT_EQ(why, "Unity's search: " + animals + "Zebra/Materials/Zebra.mat");
    // Nowhere above it: the .mat of that name nearest the model, never a Legacy one.
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Lion/SKM_Lion_Animations.fbx", "LION", &why), (textures / "Lion_COL.png").string());
    EXPECT_EQ(why, "the nearest Assets/polyperfect/Materials/Animals/Lion.mat");
    // A Legacy model may wear the Legacy material.
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Lion/Legacy/SKM_Lion_Legacy.fbx", "Lion"), (textures / "Lion_Old.png").string());
    // Each material of a model of two (the giraffe's body and its spots) wears
    // its own, not one texture for both from the prefab of the rig beside it.
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Giraffe/SKM_Giraffe_Animations.fbx", "Giraffe-spots"), (textures / "Giraffe_Spots.png").string());
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Giraffe/SKM_Giraffe_Animations.fbx", "Giraffe"), (textures / "Giraffe_COL.png").string());
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Giraffe/SKM_Giraffe_Animations.fbx", "lambert9"), (textures / "Giraffe_COL.png").string()); // the "*"
    // Maya's "pasted__" prefix and spelling: "pasted__elephant skin" is Elephant_Skin.mat.
    EXPECT_EQ(khy_unity::textureFor(packs[0], animals + "Elephant/SKM_Elephant_Animations.fbx", "pasted__elephant skin"), (textures / "Elephant_COL.png").string());
    // A file with no remap, no .mat of that name: the old pack-wide name still works.
    EXPECT_EQ(khy_unity::textureFor(packs[0], "Assets/Other/Thing.fbx", "tiger"), (textures / "Legacy_Atlas.png").string());
    fs::remove_all(root);
}

// Task 137: Unity draws an Opaque material whole; its texture's alpha (often
// smoothness) cut the giraffe's spots and the elephant's face out.
TEST(UnityStore, OpaqueMaterialsCutNoHoles) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_alpha";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    touch(pack / "Giraffe" / "SKM_Giraffe_Animations.fbx");
    for (const char* t : { "Giraffe.png", "Leaves.png", "Glass.png", "Odd.png", "Bark.png" }) touch(pack / "T" / t);
    touch(pack / "khy-materials.json",
          json{ { "alpha", { { "T/Giraffe.png", "opaque" }, { "T/Leaves.png", "cutout" }, { "T/Glass.png", "blend" }, { "T/Bark.tif", "opaque" } } } }.dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    EXPECT_EQ(khy_unity::alphaModeFor(packs[0], (pack / "T" / "Giraffe.png").string()), "opaque");
    EXPECT_EQ(khy_unity::alphaModeFor(packs[0], (pack / "T" / "Leaves.png").string()), "cutout");
    EXPECT_EQ(khy_unity::alphaModeFor(packs[0], (pack / "T" / "Bark.png").string()), "opaque"); // the PNG copy of Bark.tif
    EXPECT_EQ(khy_unity::alphaModeFor(packs[0], (pack / "T" / "Odd.png").string()), "");        // can't tell
    EXPECT_EQ(khy_unity::alphaModeFor(packs[0], (root / "Elsewhere.png").string()), "");
    EXPECT_EQ(khy_unity::alphaModeFor(packs[0], ""), "");

    khy::ModelData m;
    for (const char* t : { "Giraffe.png", "Leaves.png", "Glass.png", "Odd.png", "" }) {
        khy::ModelMaterial mat;
        mat.name = t;
        if (*t) mat.albedoTexture = (pack / "T" / t).string();
        m.materials.push_back(mat);
    }
    khy::ModelMaterial card; // a cut-out card the importer made stays cut out
    card.albedoTexture = (pack / "T" / "Giraffe.png").string();
    card.alphaTest = true;
    m.materials.push_back(card);
    EXPECT_EQ(khy_unity::markOpaqueMaterials(packs[0], m), 1u);
    EXPECT_TRUE(m.materials[0].opaque);
    for (size_t i = 1; i < m.materials.size(); ++i) EXPECT_FALSE(m.materials[i].opaque) << i;
    EXPECT_EQ(khy_unity::markOpaqueMaterials(packs[0], m), 0u); // already marked
    fs::remove_all(root);
}

TEST(UnityStore, MaterialNamesCompareLikeTheirFiles) {
    EXPECT_EQ(khy_unity::materialKey("pasted__elephant skin"), "elephantskin");
    EXPECT_EQ(khy_unity::materialKey("Elephant_Skin"), "elephantskin");
    EXPECT_EQ(khy_unity::materialKey("Giraffe-spots"), khy_unity::materialKey("GiraffeSpots"));
    EXPECT_EQ(khy_unity::materialKey("03 - Default"), "03default");
    EXPECT_EQ(khy_unity::materialKey(""), "");
}

// Task 137b: the elephant's clip file has a mesh of its own whose UVs don't
// fit the texture its prefab gives (faces came out black, read as holes).
// An animal draws the mesh its prefab draws; the clips come from the clip file.
TEST(UnityStore, AnAnimalDrawsTheMeshItsPrefabDraws) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_prefab_mesh";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    const fs::path animals = pack / "Assets" / "polyperfect" / "Meshes" / "Animals";
    touch(animals / "Elephant" / "SKM_Elephant_Animations.fbx");
    touch(animals / "Elephant" / "SKM_Elephant_Rig.fbx");
    touch(animals / "Elephant" / "SKM_Elephant_Female_Animations.fbx");
    touch(animals / "Elephant" / "SKM_Elephant_Female_Rig.fbx");
    touch(animals / "Beaver" / "SKM_Beaver_Animations.fbx"); // its prefab draws the clip file itself
    touch(animals / "Beaver" / "SKM_Beaver_Rig.fbx");
    touch(animals / "Wolf" / "SKM_Wolf_Animations.fbx"); // no prefab dresses either: as before
    touch(animals / "Wolf" / "SKM_Wolf_Rig.fbx");
    const std::string a = "Assets/polyperfect/Meshes/Animals/";
    touch(pack / "khy-materials.json",
          json{ { "looks",
                  { { a + "Elephant/SKM_Elephant_Rig.fbx", { { "Elephant_Male", { { "elephant", "T/Grey.png" } } } } },
                    { a + "Elephant/SKM_Elephant_Female_Rig.fbx", { { "Elephant_Female", { { "*", "T/Female.png" } } } } },
                    { a + "Beaver/SKM_Beaver_Animations.fbx", { { "Beaver", { { "beaver", "T/Beaver.png" } } } } } } } }
              .dump());
    const std::vector<khy_unity::AnimalSpec> found = khy_unity::findAnimals(khy_unity::scanStore(root));
    std::map<std::string, const khy_unity::AnimalSpec*> by;
    for (const khy_unity::AnimalSpec& s : found) by[s.label] = &s;
    ASSERT_EQ(found.size(), 4u);
    const khy_unity::AnimalSpec* male = by["Elephant (polyperfect)"];
    ASSERT_NE(male, nullptr);
    EXPECT_EQ(male->model.filename(), "SKM_Elephant_Rig.fbx");
    EXPECT_EQ(male->clipFileModel.filename(), "SKM_Elephant_Animations.fbx");
    ASSERT_EQ(male->clipFiles.size(), 1u);
    EXPECT_EQ(male->clipFiles[0].filename(), "SKM_Elephant_Animations.fbx");
    const khy_unity::AnimalSpec* female = by["Elephant Female (polyperfect)"];
    ASSERT_NE(female, nullptr);
    EXPECT_EQ(female->model.filename(), "SKM_Elephant_Female_Rig.fbx"); // its own rig, not the male's
    ASSERT_NE(by["Beaver (polyperfect)"], nullptr);
    EXPECT_EQ(by["Beaver (polyperfect)"]->model.filename(), "SKM_Beaver_Animations.fbx");
    EXPECT_TRUE(by["Beaver (polyperfect)"]->clipFileModel.empty());
    ASSERT_NE(by["Wolf (polyperfect)"], nullptr);
    EXPECT_EQ(by["Wolf (polyperfect)"]->model.filename(), "SKM_Wolf_Animations.fbx");
    fs::remove_all(root);
}

// A prefab variant dresses a model whole: that is its look, not the skin a
// sidecar handed it from another model in the folder (the female elephant
// wore the male's texture).
TEST(UnityStore, APrefabVariantsLookComesBeforeASiblingsSkin) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_variant";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    touch(pack / "Elephant" / "SKM_Elephant_Female_Rig.fbx");
    for (const char* t : { "Male.png", "Female.png", "Default.png" }) touch(pack / "T" / t);
    touch(pack / "khy-materials.json",
          json{ { "byModel", { { "Elephant/SKM_Elephant_Female_Rig.fbx", { { "*", "T/Male.png" } } } } },
                { "looks",
                  { { "Elephant/SKM_Elephant_Female_Rig.fbx",
                      { { "Elephant_Female", { { "*", "T/Female.png" } } }, { "A_Default", { { "*", "T/Default.png" } } } } } } } }
              .dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    std::string why;
    // No prefab named like the file: the "default" one, as unity_materials.py picks.
    EXPECT_EQ(khy_unity::textureFor(packs[0], "Elephant/SKM_Elephant_Female_Rig.fbx", "Elephant_African_Female", &why),
              (pack / "T" / "Default.png").string());
    EXPECT_EQ(why, "the look of prefab A_Default");
    fs::remove_all(root);
}

// Task 137e: colour variants of one model (polyperfect's Horse_Black,
// Horse_Brown, Horse_Grey all dress SKM_Horse_Rig.fbx), none named like the
// file and none "default": a dark one is not the meadow's pick (the horse
// wore the black one, first by name, and read as a shadow).
TEST(UnityStore, AColourVariantPicksADarkLookLast) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_store_colours";
    fs::remove_all(root);
    const fs::path pack = root / "Low Poly Animated Animals";
    touch(pack / "Horse" / "SKM_Horse_Rig.fbx");
    for (const char* t : { "Black.png", "Brown.png", "Grey.png" }) touch(pack / "T" / t);
    touch(pack / "khy-materials.json",
          json{ { "looks",
                  { { "Horse/SKM_Horse_Rig.fbx",
                      { { "Horse_Black", { { "*", "T/Black.png" } } },
                        { "Horse_Brown", { { "*", "T/Brown.png" } } },
                        { "Horse_Grey", { { "*", "T/Grey.png" } } } } } } } }
              .dump());
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    ASSERT_EQ(packs.size(), 1u);
    std::string why;
    EXPECT_EQ(khy_unity::textureFor(packs[0], "Horse/SKM_Horse_Rig.fbx", "Horse", &why), (pack / "T" / "Brown.png").string());
    EXPECT_EQ(why, "the look of prefab Horse_Brown");
    fs::remove_all(root);
}

namespace {
// Two bones: a root and a head bound 2 m up (`bindY`), saved in the scene
// at `headY`; `weighted` says whether a vertex hangs on the head (one
// always hangs on the root).
khy::ModelData twoBones(const char* head, float headY, bool headWeighted, float bindY = 2.0f) {
    khy::ModelData m;
    khy::ModelBone root;
    root.name = "Root_M";
    khy::ModelBone h;
    h.name = head;
    h.parent = 0;
    h.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, headY, 0.0f));
    h.inverseBind = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -bindY, 0.0f));
    m.bones = { root, h };
    khy::ModelMesh mesh;
    khy::ModelVertex v;
    v.joints = glm::uvec4(0u, 0u, 0u, 0u);
    v.weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
    mesh.vertices = { v };
    if (headWeighted) {
        v.joints = glm::uvec4(1u, 0u, 0u, 0u);
        mesh.vertices.push_back(v);
    }
    m.meshes.push_back(mesh);
    m.boundsMin = glm::vec3(-1.0f, 0.0f, -2.0f);
    m.boundsMax = glm::vec3(1.0f, 4.0f, 4.0f);
    return m;
}
} // namespace

TEST(UnityStore, ClipsFitAMeshWhenEveryHangingBoneCanBeReached) {
    const khy::ModelData mesh = twoBones("Head_M", 2.0f, true);
    std::string why, note;
    EXPECT_TRUE(khy_unity::clipsFitMesh(mesh, twoBones("Head_M", 2.0f, true), &why)) << why;
    EXPECT_TRUE(why.empty());
    // Task 137d: the clip file saved mid-pose (its head 2.5 m up in the
    // scene) still binds the same skeleton: it fits, and the note says so.
    EXPECT_TRUE(khy_unity::clipsFitMesh(mesh, twoBones("Head_M", 2.5f, true), &why, &note)) << why;
    EXPECT_NE(note.find("another pose ('Head_M'"), std::string::npos) << note;
    // Bound elsewhere: Unity draws it all the same; the note says where.
    EXPECT_TRUE(khy_unity::clipsFitMesh(mesh, twoBones("Head_M", 2.5f, true, 2.5f), &why, &note)) << why;
    EXPECT_NE(note.find("the binds differ most at 'Head_M' on 'Root_M': 50.0 cm"), std::string::npos) << note;
    // Within 2% of the mesh's size and 5 degrees: no word about the binds.
    EXPECT_TRUE(khy_unity::clipsFitMesh(mesh, twoBones("Head_M", 2.0f, true, 2.05f), &why, &note)) << why;
    EXPECT_EQ(note.find("binds differ"), std::string::npos) << note;
    // A hanging bone the clip file lacks follows its parent, as in Unity.
    EXPECT_TRUE(khy_unity::clipsFitMesh(mesh, twoBones("Head", 2.0f, true), &why, &note)) << why;
    EXPECT_NE(note.find("1 bone(s) the clips don't move follow their parent (Head_M)"), std::string::npos) << note;
    // ... but not one with no parent the clips move.
    khy::ModelData lone = mesh;
    lone.bones[0].name = "Pelvis";
    EXPECT_FALSE(khy_unity::clipsFitMesh(lone, twoBones("Head", 2.0f, true), &why));
    EXPECT_EQ(why, "bone 'Pelvis' is not in the clip file");
    EXPECT_FALSE(khy_unity::clipsFitMesh(mesh, khy::ModelData{}, &why));
    EXPECT_EQ(why, "no skeleton");
}
