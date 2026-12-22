#include <gtest/gtest.h>
#include "khy/Zones.h"
#include "khy/Wires.h"
#include "khy/AnimEdits.h"
#include "khy/HairEdits.h"
#include "khy/ClothEdits.h"

#include "khy/AssetCatalog.h"
#include "khy/CookedFile.h"
#include "khy/DevTools.h"
#include "khy/Isolation.h"
#include "khy/RuntimeFolder.h"
#include "khy/UiPages.h"
#include "TestEnv.h"
#include "khy/ScriptVM.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>
#include <system_error>

#if defined(__linux__)
#include <csignal>
#include <sys/resource.h>
#endif

namespace fs = std::filesystem;
using namespace khy;

namespace {
struct Folders {
    fs::path root, project, outside;
    Folders() {
        root = khy_test::ownTemp("khy_isolation_test");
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

// An exported game's scripts sit in runtime/games/<game>/, its packs in runtime/assets/synty: the script catalog
// looked only beside the scripts, so exports built their worlds of stand-in blocks ("asset catalog: 0 assets").
TEST(Isolation, AnExportedGamesPacksAreInItsRuntimeFolder) {
    Folders f;
    const fs::path runtime = f.root / "export" / "runtime";
    const fs::path game = runtime / "games" / "dungeon";
    const fs::path shared = f.root / "shared-checkout";
    fs::create_directories(game);
    fs::create_directories(runtime / "assets" / "synty" / "POLYGON_Dungeon");
    fs::create_directories(shared / "assets" / "synty");
    EXPECT_EQ(fs::path(scriptPackFolder(game, true, runtime)), runtime / "assets" / "synty");
    EXPECT_TRUE(scriptPackFolder(game, false, runtime).empty()); // a developer run: only the project's own
    EXPECT_TRUE(scriptPackFolder(f.project, false, shared).empty());
    fs::create_directories(game / "assets" / "synty");
    EXPECT_EQ(fs::path(scriptPackFolder(game, true, runtime)), game / "assets" / "synty"); // its own copies first
    // The export's recording run reads the whole packs, whatever the project already holds; an export never does.
    EXPECT_EQ(fs::path(scriptPackFolder(game, false, runtime, shared / "assets" / "synty")), shared / "assets" / "synty");
    EXPECT_EQ(fs::path(scriptPackFolder(game, true, runtime, shared / "assets" / "synty")), game / "assets" / "synty");
    EXPECT_EQ(fs::path(scriptPackFolder(game, false, runtime, shared / "no-such-folder")), game / "assets" / "synty");
}

// R7: the editor writes only into the open project. The b47 sweep found the Dependencies window saving into the
// program's own samples/dungeon-broken.json; its Save now goes through saveTarget, which refuses every path outside.
TEST(IsolationWrites, SaveTargetRefusesEveryPathOutsideTheProject) {
    const fs::path root = khy_test::ownTemp("khy_iso_writes");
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
    const fs::path root = khy_test::ownTemp("khy_iso_writes");
    const fs::path project = root / "my_game";
    const fs::path sample = root / "bin" / "samples" / "dungeon-broken.json";
    const fs::path copy = isolation::saveCopyIn(project, "dependencies", sample);
    EXPECT_EQ(copy, (project / "dependencies" / "dungeon-broken.json").lexically_normal());
    EXPECT_FALSE(isolation::saveTarget(project, copy.string()).empty()) << "the copy's place is one Save may write";
    // A file already in the project is saved where it is.
    EXPECT_EQ(isolation::saveCopyIn(project, "dependencies", project / "levels" / "a.json"), (project / "levels" / "a.json").lexically_normal());
}

// The write guard (R7): armed, a write lands only in the project or the user's own folders; the program's folder is refused.
TEST(IsolationWrites, TheArmedGuardRefusesTheProgramsFolder) {
    const fs::path root = khy_test::ownTemp("khy_iso_guard");
    fs::remove_all(root);
    const fs::path project = root / "my_game";
    // Like build/bin: not the temp folder. When the tests run from inside the temp folder (a build on a RAM disk under /tmp, as the
    // cloud sessions do), that folder is allowed by design and says nothing, so the stand-in program folder goes to the filesystem's
    // root instead; the guard refuses it before anything is written (a failing guard would show as the extra "exists" failures).
    fs::path program = fs::current_path() / "khy_iso_guard_program";
    {
        std::error_code tec;
        const fs::path tmp = fs::weakly_canonical(fs::temp_directory_path(), tec), here = fs::weakly_canonical(program, tec); // system temp: the engine allows this folder itself
        const std::string t = tmp.generic_string(), h = here.generic_string();
        if (h.compare(0, t.size(), t) == 0) program = fs::current_path().root_path() / "khy_iso_guard_program";
    }
    fs::create_directories(project);
    isolation::unguardWrites();
    EXPECT_TRUE(isolation::checkWrite(program / "samples" / "x.json")) << "not armed: nothing is checked (a game)";
    isolation::guardWrites(project);
    EXPECT_TRUE(isolation::writesGuarded());
    {
        isolation::ofstream in(project / "dependencies.json");
        in << "{}\n";
        EXPECT_TRUE(in.good());
    }
    EXPECT_TRUE(fs::exists(project / "dependencies.json"));
    std::error_code made;
    EXPECT_TRUE(isolation::makeFolders(project / "scenes", made)) << made.message();
    EXPECT_TRUE(isolation::makeFolders(project / "scenes", made)) << "a folder already there is there: " << made.message();
    {
        isolation::ofstream out(program / "samples" / "dungeon-broken.json");
        out << "{}\n";
        EXPECT_FALSE(out.good()) << "a write into the program's folder must fail";
    }
    EXPECT_FALSE(fs::exists(program / "samples" / "dungeon-broken.json"));
    std::error_code ec;
    EXPECT_FALSE(isolation::makeFolders(program / "samples", ec));
    EXPECT_FALSE(fs::exists(program)) << "not even an empty folder";
    std::string why;
    EXPECT_FALSE(isolation::checkWrite(program / "probes" / "a.kkprobes", &why));
    EXPECT_NE(why.find("outside the project"), std::string::npos) << why;
    EXPECT_FALSE(isolation::refusedWrites().empty());
    // The temp folder is the user's own (dumps, renders made by tools); a folder named on the command line is allowed.
    EXPECT_TRUE(isolation::checkWrite(fs::temp_directory_path() / "khy_dump.txt")); // system temp: the engine allows this folder itself
    isolation::allowWritesIn(program / "shots");
    EXPECT_TRUE(isolation::checkWrite(program / "shots" / "a.png"));
    EXPECT_FALSE(isolation::checkWrite(program / "a.png"));
    // No project open: only the user's own folders.
    isolation::guardWrites({});
    EXPECT_FALSE(isolation::checkWrite(program / "my_game" / "b.json"));
    isolation::unguardWrites();
    fs::remove_all(root);
}

// Every editor panel and every file format the editor saves writes through the guard: no raw std::ofstream, fopen for
// writing, rename, copy or create_directories in them. A line that writes into the user's own folders on purpose says
// "R7 allowed". A new raw writer in one of these files fails here.
TEST(IsolationWrites, NoRawWritersInTheEditor) {
    const fs::path src = fs::path(KHY_SOURCE_DIR) / "engine" / "src";
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(src / "modules")) {
        const std::string n = e.path().filename().string();
        if (n.rfind("Editor", 0) == 0 && e.path().extension() == ".cpp" && n != "EditorExportUi.cpp") files.push_back(e.path()); // the export writes where the person exports to
    }
    ASSERT_GT(files.size(), 40u);
    for (const char* saver : { "AnimEdits.cpp", "AssetIds.cpp", "City.cpp", "ClothEdits.cpp", "DataFile.cpp", "EditorEdits.cpp", "EditorShell.cpp",
                               "HairEdits.cpp", "Hlod.cpp", "Impostor.cpp", "Interactions.cpp", "Kit.cpp", "Level.cpp", "LightProbes.cpp", "MachineDoc.cpp",
                               "MaterialGraph.cpp", "Mood.cpp", "Parts.cpp", "Prefab.cpp", "ProcessEdit.cpp", "ProjectHistory.cpp", "SceneFile.cpp",
                               "ScriptTimeline.cpp", "ScriptTwoDProject.cpp", "Terrain.cpp", "WavFile.cpp", "Wires.cpp", "ZoneEdits.cpp" })
        files.push_back(src / saver);
    files.push_back(src / "modules" / "ScriptPrefabBodies.cpp");
    files.push_back(src / "modules" / "LiveLinkModule.cpp"); // any program on this computer can ask it to write (review R62)
    const std::regex raw(R"((std::ofstream|fopen\s*\([^;]*"[wa]|(fs|std::filesystem)::(rename|copy_file|copy|create_directories)\s*\())");
    std::vector<std::string> found;
    for (const fs::path& f : files) {
        std::ifstream in(f);
        ASSERT_TRUE(in) << f;
        std::string line;
        int n = 0;
        while (std::getline(in, line)) {
            ++n;
            const size_t comment = line.find("//");
            const std::string code = comment == std::string::npos ? line : line.substr(0, comment);
            if (line.find("R7 allowed") != std::string::npos) continue;
            if (std::regex_search(code, raw)) found.push_back(f.filename().string() + ":" + std::to_string(n) + ": " + line);
            if (code.find("stbi_write_") != std::string::npos && code.find("checkWrite") == std::string::npos)
                found.push_back(f.filename().string() + ":" + std::to_string(n) + ": a picture written without isolation::checkWrite");
        }
    }
    std::string list;
    for (const std::string& s : found) list += "\n  " + s;
    EXPECT_TRUE(found.empty()) << "write through khy::isolation (ofstream, makeFolders, checkWrite):" << list;
}

// R7, reads: a game or demo that opens a file the guard cannot see leaks without the audit noticing. In games/ and demos/ every
// read goes through khy::isolation::ifstream (or the asset catalog), and no asset-folder setting is read straight from the
// environment unless the program is isolated (khy::isolatedProject). A line that reads the player's own file, a file named
// on the command line or the owner's own Unity packs on purpose says "R7 allowed" and why. A new raw reader fails here.
TEST(Isolation, NoRawReadersOrOpenSettingsInGamesAndDemos) {
    const fs::path root = fs::path(KHY_SOURCE_DIR);
    const std::regex rawRead(R"(std::ifstream|fopen\s*\([^;]*"r)");
    const std::regex setting(R"re(getenv\("KHY_(ASSETS|ANIMATIONS|SYNTY|MIXAMO|UNITY|UNITY_STORE|SPRITES|SOUNDS|KITS|ASSET)_(DIR|ROOT)"\))re");
    size_t looked = 0;
    std::vector<std::string> found;
    for (const char* top : { "games", "demos" })
        for (const auto& e : fs::recursive_directory_iterator(root / top)) {
            const std::string ext = e.path().extension().string();
            if (!e.is_regular_file() || (ext != ".cpp" && ext != ".h")) continue;
            ++looked;
            std::ifstream in(e.path());
            std::string line;
            int n = 0;
            while (std::getline(in, line)) {
                ++n;
                const size_t comment = line.find("//");
                const std::string code = comment == std::string::npos ? line : line.substr(0, comment);
                if (line.find("R7 allowed") != std::string::npos) continue;
                const bool raw = std::regex_search(code, rawRead);
                const bool open = std::regex_search(code, setting) && code.find("isolatedProject") == std::string::npos;
                if (raw || open)
                    found.push_back(fs::relative(e.path(), root).generic_string() + ":" + std::to_string(n) + (raw ? ": a raw read, use khy::isolation::ifstream: " : ": an asset setting read while isolated: ") + line);
            }
        }
    ASSERT_GT(looked, 100u);
    std::string list;
    for (const std::string& s : found) list += "\n  " + s;
    EXPECT_TRUE(found.empty()) << "reads of a game or demo must stay in its own folder (docs/ISOLATION.md):" << list;
}

// The engine's own pages (game_shell, demo_panel) are shown by almost every program. They were read from the source
// checkout (engine/ui/ next to the repository), which is outside the program's own folders: 37 of 41 programs failed
// the audit on those two files alone (the PC's audit of b61). They come from runtime/ui/ now.
TEST(Isolation, TheEnginesOwnPagesAreReadFromTheRuntimeFolderNotTheSourceCheckout) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no developer switches";
    const char* base = runtimeBasePath();
    ASSERT_NE(base, nullptr);
    const std::vector<fs::path> allowed{ fs::path(base) };
    for (const char* page : { "game_shell", "demo_panel" }) {
        const std::string path = uipages::sourcePath(page);
        ASSERT_FALSE(path.empty()) << page << ": the build's runtime/ui/ copy is missing (engine/CMakeLists.txt copies it)";
        EXPECT_TRUE(isolation::inside(path, allowed)) << page << " is read from " << path << ", outside runtime/";
        EXPECT_FALSE(uipages::text(page).empty());
    }
    // And through the guard itself: Audit mode records every read outside the allowed folders.
    isolation::configure(isolation::Mode::Audit, allowed);
    for (const char* page : { "game_shell", "demo_panel" }) uipages::text(page);
    const std::vector<std::string> bad = isolation::offenders();
    isolation::reset();
    EXPECT_TRUE(bad.empty()) << "first offender: " << (bad.empty() ? "" : bad.front());
}

// Phone proof runs need KHY_SCENARIO, which the developer console runs; an export had no console at all. Now a proof export
// (runtime/proof-build, written by build_apk.py for a "proof-..." version name) gets it when the run asks with
// KHY_DEV_CONSOLE=1. A public export never, whatever it is started with; a development build always.
TEST(Isolation, TheDeveloperConsoleRunsInAnExportOnlyWhenAProofBuildAsks) {
    EXPECT_TRUE(devConsoleAllowedFor(false, false, false)) << "a development build always has it";
    EXPECT_TRUE(devConsoleAllowedFor(false, false, true));
    EXPECT_FALSE(devConsoleAllowedFor(true, false, false)) << "a public export never";
    EXPECT_FALSE(devConsoleAllowedFor(true, false, true)) << "KHY_DEV_CONSOLE=1 does nothing in a public export";
    EXPECT_FALSE(devConsoleAllowedFor(true, true, false)) << "a proof export keeps it off unless the run asks";
    EXPECT_TRUE(devConsoleAllowedFor(true, true, true)) << "a proof export that asks gets it";
    // This test program is no export: it has the console, and it is no proof export.
    EXPECT_FALSE(isExportedGame());
    EXPECT_FALSE(isProofExport());
    EXPECT_EQ(devConsoleAllowed(), dev::kEnabled);
}

#if defined(__linux__)
// A save wrote over the file that was there, so a full disk or a crash halfway left half a file and the old one was gone
// (code review R7; the full disk here is this process's file size limit). Now the text goes to a file beside it first, and only a whole one takes its place.
TEST(Isolation, ASaveThatFailsHalfwayLeavesTheOldFileWhole) {
    const Folders f;
    const fs::path file = f.project / "zones.json";
    const auto read = [&] {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    ZoneEdits small;
    small.added.resize(1);
    small.added[0].name = "yard";
    std::string why;
    ASSERT_TRUE(small.save(file.string(), &why)) << why;
    const std::string before = read();
    ASSERT_FALSE(before.empty());
    ZoneEdits large;
    large.added.resize(400);
    for (size_t i = 0; i < large.added.size(); ++i) large.added[i].name = "zone " + std::to_string(i);

    rlimit was{};
    ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &was), 0);
    const auto oldSignal = std::signal(SIGXFSZ, SIG_IGN);
    rlimit full = was;
    full.rlim_cur = 4096;
    ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &full), 0);
    const bool saved = large.save(file.string(), &why);
    setrlimit(RLIMIT_FSIZE, &was);
    std::signal(SIGXFSZ, oldSignal);

    EXPECT_FALSE(saved);
    EXPECT_NE(why.find("zones.json"), std::string::npos) << why;
    EXPECT_EQ(read(), before) << "the file that was there is damaged";
    size_t files = 0;
    for ([[maybe_unused]] const auto& e : fs::directory_iterator(f.project)) ++files;
    EXPECT_EQ(files, 2u) << "a half written file was left behind (assets/ and zones.json belong here)";
    ASSERT_TRUE(large.save(file.string(), &why)) << why; // room again: the save goes through
    ZoneEdits back;
    ASSERT_TRUE(back.load(file.string(), &why)) << why;
    EXPECT_EQ(back.added.size(), 400u);
}
#endif

// An edits file with a typo is only warned about when the game starts, so the panel is empty. Its next Save then replaced the
// file with only the new edits (code review R6). It says what is wrong and leaves the file alone now.
TEST(Isolation, SavingEditsNeverReplacesAFileThatHasAFault) {
    const Folders f;
    const std::string typo = "{ \"hours of work\": [ 1, 2, }\n";
    const auto check = [&](const auto& edits, const char* name) {
        const fs::path file = f.project / name;
        std::ofstream(file, std::ios::binary) << typo;
        std::string why;
        bool saved = false;
        if constexpr (requires { edits.save(file, &why); }) saved = edits.save(file, &why);
        else saved = edits.save(file.string(), &why);
        EXPECT_FALSE(saved) << name;
        EXPECT_NE(why.find("has a fault"), std::string::npos) << name << ": " << why;
        std::ifstream in(file, std::ios::binary);
        EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), typo) << name << " was written over";
        in.close();
        { const std::ofstream emptied(file, std::ios::binary | std::ios::trunc); } // emptied by hand: nothing to lose, so the save goes through
        if constexpr (requires { edits.save(file, &why); }) saved = edits.save(file, &why);
        else saved = edits.save(file.string(), &why);
        EXPECT_TRUE(saved) << name << ": " << why;
    };
    check(ZoneEdits{}, "zones.json");
    check(WireSet{}, "wires.json");
    check(AnimEdits{}, "editor_animation.json");
    check(ClothEdits{}, "editor_cloth.json");
    check(HairEdits{}, "editor_hair.json");
}
