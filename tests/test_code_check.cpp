// The Code tab's checks, tooltips, C++ names and LSP framing (khy/CodeCheck.h, engine/src/modules/EditorLsp.h).
#include "khy/CodeCheck.h"

#include "../engine/src/modules/EditorLsp.h"
#include "TestEnv.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace khy;
using namespace khy::code;

namespace {
bool hasCode(const std::vector<Diagnostic>& list, const char* code) {
    for (const Diagnostic& d : list)
        if (d.code == code) return true;
    return false;
}
} // namespace

TEST(CodeCheck, OffsetsAndLines) {
    const std::string t = "ab\ncde\n\nf";
    EXPECT_EQ(offsetOf(t, 1, 1), 0u);
    EXPECT_EQ(offsetOf(t, 2, 2), 4u);
    EXPECT_EQ(offsetOf(t, 2, 99), 6u); // clamped to the line's end
    EXPECT_EQ(offsetOf(t, 4, 1), 8u);
    int line = 0, col = 0;
    lineColOf(t, 4, line, col);
    EXPECT_EQ(line, 2);
    EXPECT_EQ(col, 2);
    lineColOf(t, 8, line, col);
    EXPECT_EQ(line, 4);
    EXPECT_EQ(col, 1);
}

TEST(CodeCheck, JsonErrorIsWhereTheParserStopped) {
    EXPECT_TRUE(check(Lang::Json, "{\"a\": 1, // ok\n \"b\": [1, 2]}", "x.json").empty());
    const auto d = check(Lang::Json, "{\n  \"a\": 1,\n  \"b\": ]\n}", "x.json");
    ASSERT_EQ(d.size(), 1u);
    EXPECT_EQ(d[0].code, "J001");
    EXPECT_EQ(d[0].severity, Severity::Error);
    EXPECT_EQ(d[0].range.line, 3);
    EXPECT_EQ(d[0].range.col, 8);
    EXPECT_EQ(d[0].file, "x.json");
}

TEST(CodeCheck, YamlTabsInTheIndent) {
    EXPECT_TRUE(check(Lang::Yaml, "a:\n  b: 1\n", "x.yaml").empty());
    const auto d = check(Lang::Yaml, "a:\n\tb: 1\n", "x.yaml");
    ASSERT_EQ(d.size(), 1u);
    EXPECT_EQ(d[0].code, "Y001");
    EXPECT_EQ(d[0].range.line, 2);
}

TEST(CodeCheck, MarkupTagsMustClose) {
    EXPECT_TRUE(check(Lang::Markup, "<rml><head><title>x</title></head><body><img src=\"a.png\"/><!-- <div> --></body></rml>", "hud.rml").empty());
    const auto wrong = check(Lang::Markup, "<rml>\n<body>\n<div>hi</span>\n</body>\n</rml>", "hud.rml");
    EXPECT_TRUE(hasCode(wrong, "M001"));
    EXPECT_EQ(wrong[0].range.line, 3);
    EXPECT_TRUE(hasCode(check(Lang::Markup, "<rml><body>", "hud.rml"), "M005"));
    EXPECT_TRUE(hasCode(check(Lang::Markup, "</div>", "hud.rml"), "M002"));
    // HTML's void tags need no closing; RML's do.
    EXPECT_TRUE(check(Lang::Markup, "<p>a<br>b</p>", "a.html").empty());
    EXPECT_TRUE(hasCode(check(Lang::Markup, "<p>a<br>b</p>", "a.rml"), "M001"));
    // Quotes may hold '>'.
    EXPECT_TRUE(check(Lang::Markup, "<a title=\"x > y\">t</a>", "a.rml").empty());
}

TEST(CodeCheck, RcssBraces) {
    EXPECT_TRUE(check(Lang::Markup, "body { color: red; } /* { */ div { content: \"}\"; }", "a.rcss").empty());
    EXPECT_TRUE(hasCode(check(Lang::Markup, "body { color: red;\n", "a.rcss"), "C001"));
    EXPECT_TRUE(hasCode(check(Lang::Markup, "}", "a.rcss"), "C002"));
}

#if KHY_ENABLE_LUA
TEST(CodeCheck, LuaUsesTheChecker) {
    EXPECT_TRUE(check(Lang::Lua, "local x = 1\nprint(x)\n", "a.lua").empty() ||
                countDiagnostics(check(Lang::Lua, "local x = 1\nprint(x)\n", "a.lua")).errors == 0);
    const auto bad = check(Lang::Lua, "local x = = 2\n", "a.lua");
    ASSERT_FALSE(bad.empty());
    EXPECT_EQ(bad[0].severity, Severity::Error);
    EXPECT_EQ(bad[0].range.line, 1);
    const auto unknown = check(Lang::Lua, "physics.boxx(1)\n", "a.lua");
    ASSERT_FALSE(unknown.empty());
    EXPECT_NE(unknown[0].message.find("box"), std::string::npos); // "did you mean physics.box"
}

TEST(CodeCheck, LuaHoverShowsTheEngineFunction) {
    const std::string t = "local b = physics.box(1)\n";
    const std::string tip = hover(Lang::Lua, t, t.find("box") + 1);
    EXPECT_NE(tip.find("physics.box"), std::string::npos) << tip;
    EXPECT_TRUE(hover(Lang::Lua, t, 1).empty()); // "local"
}
#endif

TEST(CodeCheck, CppNamesFromThePublicHeaders) {
    bool anim = false, key = false;
    for (const ApiEntry& e : cppApi()) {
        if (std::string_view(e.name) == "AnimPlayer" && std::string_view(e.header) == "khy/AnimPlayer.h") anim = true;
        if (std::string_view(e.signature) == "enum class khy::Key") key = true;
    }
    EXPECT_TRUE(anim);
    EXPECT_TRUE(key);
    size_t start = 0;
    const auto words = complete(Lang::Cpp, "khy::AnimPl", 11, start);
    EXPECT_NE(std::find(words.begin(), words.end(), "AnimPlayer"), words.end());
    EXPECT_EQ(start, 5u); // only the name after "::" is replaced
    const std::string t = "khy::Key k = khy::Key::Escape;";
    const std::string tip = hover(Lang::Cpp, t, t.find("Escape"));
    EXPECT_NE(tip.find("khy::Key::Escape"), std::string::npos) << tip;
    EXPECT_NE(tip.find("khy/InputKeys.h"), std::string::npos);
}

TEST(EditorLsp, FramesRoundTrip) {
    std::string buf = lsp::frame("{\"a\":1}") + lsp::frame("{\"b\":2}");
    buf += "Content-Length: 10\r\n\r\n{\"c\"";
    const auto got = lsp::unframe(buf);
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0], "{\"a\":1}");
    EXPECT_EQ(got[1], "{\"b\":2}");
    buf += ":33}12";
    const auto rest = lsp::unframe(buf);
    ASSERT_EQ(rest.size(), 1u);
    EXPECT_EQ(rest[0], "{\"c\":33}12");
    EXPECT_TRUE(buf.empty());
}

TEST(EditorLsp, UrisAndPaths) {
    EXPECT_EQ(lsp::pathFromUri("file:///home/a%20b/x.lua"), "/home/a b/x.lua");
    EXPECT_EQ(lsp::pathFromUri("file:///C:/x/y.cpp"), "C:/x/y.cpp");
#ifdef _WIN32
    const std::string spaced = "C:/tmp/a b+c.lua"; // a path from the root has a drive on Windows
#else
    const std::string spaced = "/tmp/a b+c.lua";
#endif
    EXPECT_EQ(lsp::pathFromUri(lsp::fileUri(spaced)), spaced);
}

TEST(EditorLsp, DiagnosticsCompletionHover) {
    std::string path;
    const auto d = lsp::diagnosticsFrom(
        R"j({"uri":"file:///g/a.cpp","diagnostics":[{"range":{"start":{"line":2,"character":4},"end":{"line":2,"character":9}},"severity":1,"code":"undeclared_var_use","source":"clang","message":"Use of undeclared identifier 'foo'\nmore"}]})j",
        "clangd", path);
    EXPECT_EQ(path, "/g/a.cpp");
    ASSERT_EQ(d.size(), 1u);
    EXPECT_EQ(d[0].range.line, 3);
    EXPECT_EQ(d[0].range.col, 5);
    EXPECT_EQ(d[0].range.endCol, 9);
    EXPECT_EQ(d[0].severity, Severity::Error);
    EXPECT_EQ(d[0].source, "clang");
    EXPECT_EQ(d[0].message, "Use of undeclared identifier 'foo'");
    const auto w = lsp::completionWords(R"j({"isIncomplete":false,"items":[{"label":" play(clip)","insertText":"play(${1:clip})","sortText":"2"},{"label":"pause","sortText":"1"}]})j", 8);
    ASSERT_EQ(w.size(), 2u);
    EXPECT_EQ(w[0], "pause");
    EXPECT_EQ(w[1], "play");
    EXPECT_EQ(lsp::hoverText(R"j({"contents":{"kind":"markdown","value":"```cpp\nvoid play()\n```\nPlays."}})j"), "void play()\nPlays.");
}

// A real clangd, when one is installed: errors arrive for a broken file and completion answers.
TEST(EditorLsp, ClangdLive) {
    const std::string clangd = lsp::findProgram("clangd", "KHY_CLANGD");
    if (clangd.empty()) GTEST_SKIP() << "clangd is not installed";
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / "khy_lsp_test";
    fs::create_directories(dir);
    const fs::path file = dir / "a.cpp";
    const std::string text = "struct Player { void jump(); void jog(); };\nint main() { Player p; p.j; undefinedThing(); }\n";
    std::ofstream(file) << text;
    lsp::Client c;
    ASSERT_TRUE(c.start("clangd", clangd, { "--log=error" }, dir.string())) << c.status();
    c.open(file.string(), "cpp", text);
    c.requestCompletion(file.string(), 1, 26); // after "p.j"
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (std::chrono::steady_clock::now() < until && (c.diagnostics(file.string()).empty() || c.completionSeq() == 0)) {
        c.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const auto& d = c.diagnostics(file.string());
    ASSERT_FALSE(d.empty()) << c.status();
    bool undeclared = false;
    for (const Diagnostic& x : d)
        if (x.message.find("undefinedThing") != std::string::npos) undeclared = true;
    EXPECT_TRUE(undeclared);
    ASSERT_GT(c.completionSeq(), 0u);
    EXPECT_NE(std::find(c.completions().begin(), c.completions().end(), "jump"), c.completions().end());
    c.stop();
    EXPECT_FALSE(c.running());
    fs::remove_all(dir);
}

TEST(Lsp, AnswersTheServersSettingsQuestionBySection) {
    const std::string settings = R"({"Lua":{"workspace":{"library":["/repo/engine/api/lua"]}}})";
    const std::string asked = R"({"items":[{"section":"Lua"},{"section":"files.associations"},{"scopeUri":"file:///x"}]})";
    const std::string reply = khy::lsp::configurationResult(settings, asked);
    EXPECT_EQ(reply, R"([{"workspace":{"library":["/repo/engine/api/lua"]}},null,null])");
    EXPECT_EQ(khy::lsp::configurationResult("{}", R"({"items":[{"section":"Lua"}]})"), "[null]");
}

// A real lua-language-server, when one is installed: with the engine's API as its library (the settings the Code tab
// sends), an unknown name is flagged and the engine's own (physics, Vec) are not.
TEST(EditorLsp, LuaLanguageServerLive) {
    const std::string luals = lsp::findProgram("lua-language-server", "KHY_LUA_LS");
    if (luals.empty()) GTEST_SKIP() << "lua-language-server is not installed";
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / "khy_luals_test";
    fs::create_directories(dir);
    const fs::path file = dir / "a.lua";
    const std::string text = "local crate = physics.box(Vec(0, 2, 0))\nundefinedThing(crate)\n";
    std::ofstream(file) << text;
    lsp::Client c;
    const std::string library = (fs::path(KHY_SOURCE_DIR) / "engine" / "api" / "lua").generic_string(); // forward slashes: no JSON escapes
    c.setSettings(R"({"Lua":{"workspace":{"checkThirdParty":false,"library":[")" + library + R"("]}}})");
    ASSERT_TRUE(c.start("lua-language-server", luals, {}, dir.string())) << c.status();
    c.open(file.string(), "lua", text);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    bool unknown = false;
    while (std::chrono::steady_clock::now() < until && !unknown) {
        c.poll();
        for (const Diagnostic& x : c.diagnostics(file.string()))
            if (x.message.find("undefinedThing") != std::string::npos) unknown = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    EXPECT_TRUE(unknown) << c.status();
    // The first diagnostics can come before the server has read the library (it loads it in the background after the
    // settings): wait for a pass that knows the engine's names, as a person waits for the squiggles to settle.
    const auto engineFlagged = [&] {
        for (const Diagnostic& x : c.diagnostics(file.string()))
            if (x.message.find("`physics`") != std::string::npos || x.message.find("`Vec`") != std::string::npos) return true;
        return false;
    };
    const auto settle = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < settle && engineFlagged()) {
        c.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    for (const Diagnostic& x : c.diagnostics(file.string())) {
        EXPECT_EQ(x.message.find("`physics`"), std::string::npos) << x.message;
        EXPECT_EQ(x.message.find("`Vec`"), std::string::npos) << x.message;
    }
    c.stop();
    fs::remove_all(dir);
}

// clangd's database is found in any build*/ folder, not only build/ (the PC builds in build-release), newest first.
TEST(Lsp, FindsTheCompileDatabaseInAnyBuildFolder) {
    namespace fs = std::filesystem;
    const fs::path root = khy_test::tempRoot() / "khy_lsp_compile_db";
    fs::remove_all(root);
    fs::create_directories(root / "build");
    EXPECT_EQ(khy::lsp::compileDatabaseDir(root.string()), "");
    fs::create_directories(root / "build-release");
    std::ofstream(root / "build-release" / "compile_commands.json") << "[]";
    EXPECT_EQ(khy::lsp::compileDatabaseDir(root.string()), (root / "build-release").string());
    std::ofstream(root / "compile_commands.json") << "[]";
    EXPECT_EQ(khy::lsp::compileDatabaseDir(root.string()), root.string()); // the folder's own comes first
    fs::remove_all(root);
}

// khy check FILE (checkFile): every kind of file the built-in checker knows, with nothing installed.
namespace {
std::filesystem::path scratch(const char* name, const std::string& text) {
    const std::filesystem::path dir = khy_test::ownTemp("khy_check_file_test");
    std::filesystem::create_directories(dir);
    const std::filesystem::path p = dir / name;
    std::ofstream(p, std::ios::binary) << text;
    return p;
}
} // namespace

TEST(CheckFile, YamlSaysWhereItStopsReading) {
    EXPECT_TRUE(checkFile(scratch("ok.yaml", "a: 1\nb:\n  - x\n  - y\n")).empty());
    const auto bad = checkFile(scratch("bad.yaml", "a: 1\nb: [1, 2\nc: 3\n"));
    ASSERT_EQ(bad.size(), 1u);
    EXPECT_EQ(bad[0].code, "Y002");
    EXPECT_GT(bad[0].range.line, 0);
}

TEST(CheckFile, JsonLinesAndGameJson) {
    EXPECT_TRUE(checkFile(scratch("history.jsonl", "{\"a\":1}\n\n{\"b\":2}\n")).empty());
    const auto lines = checkFile(scratch("bad.jsonl", "{\"a\":1}\n{nope\n"));
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].range.line, 2);
    const std::filesystem::path dir = khy_test::ownTemp("khy_check_file_test") / "proj";
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "game.json") << R"({"id":"local.x","title":"X","modules":["Scripts", 3]})";
    EXPECT_TRUE(hasCode(checkFile(dir / "game.json"), "G004"));
    std::ofstream(dir / "game.json") << R"({"id":"local.x","title":"X","modules":["Scripts"]})";
    EXPECT_TRUE(checkFile(dir / "game.json").empty());
}

TEST(CheckFile, DatabasesAndMissingFiles) {
    EXPECT_TRUE(hasCode(checkFile("/no/such/file.lua"), "F001"));
    EXPECT_TRUE(hasCode(checkFile(scratch("notdb.db", "this is not a database, it is just some text long enough to be read as a header")), "D001"));
}

// Task 236: C++ and SQL are checked too, with nothing to install.
TEST(CodeCheck, CppBracketsStringsAndLibraries) {
    const char* good = "#include \"khy/Game.h\"\n#define WRAP(x) { x\nint n = 1'000'000; char q = '}';\n"
                       "const char* r = R\"x(a ) } \" (\n)x\"; // a } in a comment\n/* ( */ void f() { if (n) { g(\"}\"); } }\n";
    EXPECT_TRUE(check(Lang::Cpp, good, "games/demo/src/a.cpp").empty());
    const auto wrong = check(Lang::Cpp, "void f() {\n  g(1];\n}\n", "games/demo/src/a.cpp");
    ASSERT_FALSE(wrong.empty());
    EXPECT_EQ(wrong[0].code, "CPP002");
    EXPECT_EQ(wrong[0].range.line, 2);
    EXPECT_TRUE(hasCode(check(Lang::Cpp, "void f() {\n", "a.cpp"), "CPP001"));
    EXPECT_TRUE(hasCode(check(Lang::Cpp, "}\n", "a.cpp"), "CPP002"));
    EXPECT_TRUE(hasCode(check(Lang::Cpp, "/* never\n", "a.cpp"), "CPP003"));
    EXPECT_TRUE(hasCode(check(Lang::Cpp, "auto s = \"open;\nint x;\n", "a.cpp"), "CPP004"));
    // A game reaching past the engine to its libraries is warned; the engine itself may.
    const auto lib = check(Lang::Cpp, "#include <SDL3/SDL.h>\n", "/home/me/khymera-engine/games/demo/src/a.cpp");
    ASSERT_TRUE(hasCode(lib, "CPP005"));
    EXPECT_EQ(lib[0].severity, Severity::Warning);
    EXPECT_TRUE(check(Lang::Cpp, "#include <SDL3/SDL.h>\n", "/home/me/khymera-engine/engine/src/x.cpp").empty());
}

TEST(CodeCheck, SqlSyntaxBySqlite) {
    EXPECT_TRUE(check(Lang::Plain, "CREATE TABLE t(a, b);\nSELECT a FROM t;\nSELECT x FROM not_here;\n", "q.sql").empty());
    const auto d = check(Lang::Plain, "SELECT 1;\nSELEC a FROM t;\nSELECT 2;\n", "q.sql");
    ASSERT_EQ(d.size(), 1u);
    EXPECT_EQ(d[0].code, "SQL001");
    EXPECT_EQ(d[0].range.line, 2);
    EXPECT_NE(d[0].message.find("syntax error"), std::string::npos);
    EXPECT_TRUE(hasCode(check(Lang::Plain, "SELECT (1;\n", "q.sql"), "SQL001"));
    EXPECT_TRUE(check(Lang::Plain, "SELEC nothing", "notes.txt").empty()); // only .sql files
}

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
// R48: one byte that isn't UTF-8 (an old file with a Latin-1 e-acute in a comment) threw out of open(), and the engine
// switched the whole editor off with everything unsaved in it. /bin/cat stands in for the server: it only has to run.
TEST(CodeCheck, AFileWithAByteThatIsNotUtf8GoesToTheServer) {
    if (!std::filesystem::exists("/bin/cat")) GTEST_SKIP() << "no /bin/cat";
    lsp::Client c;
    ASSERT_TRUE(c.start("cat", "/bin/cat", {}, std::string())) << c.status();
    const std::string old = "-- caf\xE9\nreturn 1\n";
    EXPECT_NO_THROW(c.open("/tmp/old.lua", "lua", old));
    EXPECT_NO_THROW(c.change("/tmp/old.lua", old + "-- \xA9\n"));
    for (int i = 0; i < 20; ++i) { // what comes back is no protocol answer either
        EXPECT_NO_THROW(c.poll());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(c.running());
}
#endif
