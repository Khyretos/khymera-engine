#include <gtest/gtest.h>

#include "kke/CookedFile.h"
#include "kke/Isolation.h"
#include "kke/ScriptVM.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace kke;

namespace {
struct Folders {
    fs::path root, project, outside;
    Folders() {
        root = fs::temp_directory_path() / "kke_isolation_test";
        fs::remove_all(root);
        project = root / "game";
        outside = root / "shared";
        fs::create_directories(project / "assets");
        fs::create_directories(outside);
        std::ofstream(project / "assets" / "own.png", std::ios::binary) << "own";
        std::ofstream(outside / "shared.png", std::ios::binary) << "shared";
    }
    ~Folders() {
        isolation::reset();
        fs::remove_all(root);
    }
};
} // namespace

TEST(Isolation, InsideMeansUnderAnAllowedFolderNotJustSharingAPrefix) {
    const std::vector<fs::path> allowed = { "/p/game" };
    EXPECT_TRUE(isolation::inside("/p/game/assets/a.png", allowed));
    EXPECT_TRUE(isolation::inside("/p/game/../game/x.png", allowed));
    EXPECT_FALSE(isolation::inside("/p/game2/a.png", allowed));
    EXPECT_FALSE(isolation::inside("/p/game/../shared/a.png", allowed));
    EXPECT_FALSE(isolation::inside("/p/a.png", allowed));
}

TEST(Isolation, OffReadsAnythingAndRecordsNothing) {
    Folders f;
    isolation::configure(isolation::Mode::Off, { f.project });
    std::vector<uint8_t> bytes;
    EXPECT_TRUE(cooked::readAssetFile((f.outside / "shared.png").string(), bytes));
    EXPECT_TRUE(isolation::offenders().empty());
}

TEST(Isolation, AuditReadsButListsTheOffenderOnceAndWritesTheReport) {
    Folders f;
    const fs::path report = f.root / "report.txt";
    isolation::configure(isolation::Mode::Audit, { f.project }, report.string());
    std::vector<uint8_t> bytes;
    EXPECT_TRUE(cooked::readAssetFile((f.project / "assets" / "own.png").string(), bytes));
    EXPECT_TRUE(cooked::readAssetFile((f.outside / "shared.png").string(), bytes));
    EXPECT_TRUE(cooked::readAssetFile((f.outside / "shared.png").string(), bytes));
    ASSERT_EQ(isolation::offenders().size(), 1u);
    EXPECT_NE(isolation::offenders()[0].find("shared.png"), std::string::npos);
    std::ifstream in(report);
    std::string line, extra;
    std::getline(in, line);
    EXPECT_FALSE(std::getline(in, extra));
    EXPECT_NE(line.find("shared.png"), std::string::npos);
}

TEST(Isolation, StrictRefusesAFileOutsideTheProjectAndSaysWhy) {
    Folders f;
    isolation::configure(isolation::Mode::Strict, { f.project });
    std::vector<uint8_t> bytes;
    std::string why;
    EXPECT_TRUE(cooked::readAssetFile((f.project / "assets" / "own.png").string(), bytes, &why));
    EXPECT_FALSE(cooked::readAssetFile((f.outside / "shared.png").string(), bytes, &why));
    EXPECT_NE(why.find("outside"), std::string::npos);
    EXPECT_EQ(isolation::offenders().size(), 1u);
}

TEST(Isolation, TheDropInIfstreamOpensInsideAndFailsOutsideInStrictMode) {
    Folders f;
    isolation::configure(isolation::Mode::Strict, { f.project });
    isolation::ifstream own(f.project / "assets" / "own.png", std::ios::binary);
    EXPECT_TRUE(own.is_open());
    isolation::ifstream outside((f.outside / "shared.png").string(), std::ios::binary);
    EXPECT_FALSE(outside.is_open());
    EXPECT_FALSE(outside.good());
    EXPECT_EQ(isolation::offenders().size(), 1u);
}

TEST(Isolation, AuditLetsTheIfstreamReadAndRecordsIt) {
    Folders f;
    isolation::configure(isolation::Mode::Audit, { f.project });
    isolation::ifstream outside((f.outside / "shared.png").string().c_str(), std::ios::binary);
    EXPECT_TRUE(outside.is_open());
    EXPECT_EQ(isolation::offenders().size(), 1u);
}

TEST(Isolation, ALuaFileOutsideTheProjectIsNotRunInStrictMode) {
    Folders f;
    std::ofstream(f.outside / "evil.lua") << "ran = true";
    std::ofstream(f.project / "good.lua") << "ran = true";
    isolation::configure(isolation::Mode::Strict, { f.project });
    ScriptVM vm;
    EXPECT_FALSE(vm.runFile((f.outside / "evil.lua").string()));
    EXPECT_TRUE(vm.runFile((f.project / "good.lua").string()));
}

// Lua itself has no way to read a file: dofile, loadfile, load, require, io, os and package are all gone
// (ScriptVM.SandboxHasNoFileOrOsAccess); the only file a script causes to be read is through the engine's
// functions above, which ask the guard.
TEST(Isolation, LuaCannotReachTheFilesystemItself) {
    ScriptVM vm;
    EXPECT_TRUE(vm.runString("ok = (dofile == nil) and (loadfile == nil) and (require == nil) and (load == nil) and (io == nil) and (os == nil) and (package == nil)"));
}

TEST(Isolation, TheEnginesOwnPipelineCacheIsNotAProjectLeak) {
    Folders f;
    const std::vector<fs::path> own = isolation::engineFolders();
    ASSERT_FALSE(own.empty());
    const fs::path pipelines = own.front() / "pipelines" / "gpu.bin";
    EXPECT_TRUE(isolation::inside(pipelines, own)) << "the engine's cache is not the game's file";
    isolation::configure(isolation::Mode::Audit, { f.project });
    EXPECT_TRUE(isolation::check((f.outside / "shared.png").string()));
    EXPECT_EQ(isolation::offenders().size(), 1u) << "anything else outside is still caught";
}

// R7: the editor writes only into the open project. The b47 sweep found the Dependencies window saving into the
// program's own samples/dungeon-broken.json; its Save now goes through saveTarget, which refuses every path outside.
TEST(IsolationWrites, SaveTargetRefusesEveryPathOutsideTheProject) {
    const fs::path root = fs::temp_directory_path() / "kke_iso_writes";
    const fs::path project = root / "my_game";
    const fs::path program = root / "bin";
    std::string why;
    EXPECT_EQ(isolation::saveTarget(project, "dependencies/dungeon-7.json"), (project / "dependencies" / "dungeon-7.json").lexically_normal());
    EXPECT_EQ(isolation::saveTarget(project, (project / "a" / "b.json").string()), (project / "a" / "b.json").lexically_normal());
    for (const std::string& outside : { (program / "samples" / "dungeon-broken.json").string(), std::string("../bin/samples/x.json"),
                                        std::string("dependencies/../../elsewhere.json"), project.string(), (root / "elsewhere.json").string() }) {
        why.clear();
        EXPECT_TRUE(isolation::saveTarget(project, outside, &why).empty()) << outside;
        EXPECT_NE(why.find("outside the project"), std::string::npos) << outside << ": " << why;
    }
    why.clear();
    EXPECT_TRUE(isolation::saveTarget({}, "dependencies/x.json", &why).empty());
    EXPECT_NE(why.find("No project is open"), std::string::npos);
}

TEST(IsolationWrites, ASampleOpenedFromOutsideIsSavedAsACopyInTheProject) {
    const fs::path root = fs::temp_directory_path() / "kke_iso_writes";
    const fs::path project = root / "my_game";
    const fs::path sample = root / "bin" / "samples" / "dungeon-broken.json";
    const fs::path copy = isolation::saveCopyIn(project, "dependencies", sample);
    EXPECT_EQ(copy, (project / "dependencies" / "dungeon-broken.json").lexically_normal());
    EXPECT_FALSE(isolation::saveTarget(project, copy.string()).empty()) << "the copy's place is one Save may write";
    // A file already in the project is saved where it is.
    EXPECT_EQ(isolation::saveCopyIn(project, "dependencies", project / "levels" / "a.json"), (project / "levels" / "a.json").lexically_normal());
}
