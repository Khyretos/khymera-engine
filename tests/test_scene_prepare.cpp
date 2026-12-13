// Background scene loads (ENG-F64): the file and model parsing that khy::prepareScene does off the main thread.
#include "TestEnv.h"
#include "khy/BackgroundJobs.h"
#include "khy/RigidWorld.h"
#include "khy/SceneLoader.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;

namespace {

struct Folder {
    fs::path root;
    Folder() {
        root = khy_test::tempRoot() / ("khy_scene_prepare_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
                                            ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(root);
        fs::create_directories(root / "models");
        for (const char* n : { "crate", "barrel" }) {
            std::ofstream o(root / "models" / (std::string(n) + ".obj"));
            o << "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3\nf 1 3 4\n";
        }
    }
    ~Folder() { fs::remove_all(root); }
    fs::path scene(const std::vector<std::string>& assets, bool meshCollision = false) const {
        khy::SceneFile s;
        s.name = "yard";
        for (const std::string& a : assets) {
            khy::SceneObject o;
            o.asset = a;
            if (meshCollision) o.collision = khy::SceneObject::Collision::Mesh;
            s.objects.push_back(o);
        }
        const fs::path file = root / "yard.scene.json";
        s.save(file.string());
        return file;
    }
};

} // namespace

TEST(ScenePrepare, ReadsTheSceneAndParsesEachModelOnceOffTheMainThread) {
    Folder f;
    khy::AssetCatalog catalog;
    ASSERT_EQ(catalog.addOwnModels((f.root / "models").string()), 2u);
    const fs::path file = f.scene({ "crate", "barrel", "crate", "crate" });
    khy::BackgroundJobs jobs(1);
    const std::thread::id main = std::this_thread::get_id();
    auto t = jobs.submit([&] {
        khy::PreparedScene p = khy::prepareScene(file, catalog, {});
        if (std::this_thread::get_id() == main) p.error = "ran on the main thread";
        return p;
    });
    t->wait();
    khy::PreparedScene p = t->take();
    EXPECT_EQ(p.error, "");
    EXPECT_EQ(p.file.objects.size(), 4u);
    ASSERT_EQ(p.models.size(), 2u); // crate and barrel, once each
    for (const auto& m : p.models) {
        EXPECT_EQ(m.error, "") << m.path;
        ASSERT_EQ(m.data.meshes.size(), 1u) << m.path;
        EXPECT_EQ(m.data.meshes[0].indices.size(), 6u);
    }
}

TEST(ScenePrepare, ModelsAlreadyLoadedAreNotParsedAgain) {
    Folder f;
    khy::AssetCatalog catalog;
    catalog.addOwnModels((f.root / "models").string());
    const fs::path file = f.scene({ "crate", "barrel" });
    const khy::CatalogAsset* crate = catalog.find("crate");
    ASSERT_NE(crate, nullptr);
    const khy::PreparedScene p = khy::prepareScene(file, catalog, { crate->path }, 2);
    ASSERT_EQ(p.models.size(), 1u);
    EXPECT_EQ(fs::path(p.models[0].path).stem(), "barrel");
}

TEST(ScenePrepare, AMissingOrBrokenSceneFileSaysWhy) {
    Folder f;
    khy::AssetCatalog catalog;
    EXPECT_NE(khy::prepareScene(f.root / "nope.scene.json", catalog, {}).error, "");
    std::ofstream(f.root / "bad.scene.json") << "{ not json";
    EXPECT_NE(khy::prepareScene(f.root / "bad.scene.json", catalog, {}).error, "");
}

TEST(ScenePrepare, AnAssetThatIsNotInstalledIsLeftForTheMainThreadToReport) {
    Folder f;
    khy::AssetCatalog catalog;
    catalog.addOwnModels((f.root / "models").string());
    const khy::PreparedScene p = khy::prepareScene(f.scene({ "crate", "SM_Not_Installed" }), catalog, {});
    EXPECT_EQ(p.error, "");
    EXPECT_EQ(p.models.size(), 1u); // finishScene lists the missing one, as loadScene does
}

// ENG-F64: with a shape builder the worker also builds the mesh collisions' triangle trees, once per model, and the world takes them.
TEST(ScenePrepare, TheWorkerBuildsTheMeshCollisionShapesOnceEachAndTheWorldAdoptsThem) {
    Folder f;
    khy::AssetCatalog catalog;
    ASSERT_EQ(catalog.addOwnModels((f.root / "models").string()), 2u);
    const fs::path file = f.scene({ "crate", "barrel", "crate", "crate" }, true);
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld world(settings);
    khy::BackgroundJobs jobs(1);
    auto t = jobs.submit([&] { return khy::prepareScene(file, catalog, {}, 1, &world); });
    t->wait();
    khy::PreparedScene p = t->take();
    EXPECT_EQ(p.error, "");
    ASSERT_EQ(p.shapes.size(), 2u) << "crate and barrel, once each however often they are placed";
    for (const auto& [key, shape] : p.shapes) {
        EXPECT_TRUE(shape != nullptr) << key;
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Mesh;
        d.shareKey = key;
        EXPECT_TRUE(world.adoptShape(d, shape)) << key;
        EXPECT_TRUE(world.hasSharedShape(d)) << key;
    }
    EXPECT_EQ(world.sharedShapeCount(), 2u);
    // Without a builder nothing is prebuilt (the main thread builds on add, as before).
    EXPECT_TRUE(khy::prepareScene(file, catalog, {}).shapes.empty());
}
