// khy_tests keeps its caches (models, cut structure parts, shape fits) in a folder of its own,
// not the player's: the tests cut hundreds of odd parts (some 10 MB each), and in the player's
// structure-parts.bin they made every game start read 145 MB (213 ms in the cloud), until the
// file passed 160 MB and was dropped, cold again (CB start, G376, 2026-12-08).
#include "TestEnv.h"
#include "khy/ModelCache.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {
struct OwnCache : ::testing::Environment {
    void SetUp() override {
        if (const char* v = std::getenv("KHY_MODEL_CACHE"); v && *v) return; // the runner chose one
        khy_test::setEnv("KHY_MODEL_CACHE", (fs::temp_directory_path() / "khy_tests_cache" / "models").string());
    }
};
[[maybe_unused]] ::testing::Environment* const g_ownCache = ::testing::AddGlobalTestEnvironment(new OwnCache);
} // namespace

TEST(OwnCache, TheTestsCacheOutsideThePlayersCacheFolder) {
    const std::string folder = khy::modelcache::folder();
    if (folder.empty() || folder == "0") GTEST_SKIP() << "model cache off for this run";
    EXPECT_EQ(folder.find("khymera-engine"), std::string::npos) << folder;
}
