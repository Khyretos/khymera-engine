// The Lua script checker (khy/LuaCheck.h, docs/LUA_CHECK.md).

#include "TestEnv.h"
#include "khy/LuaCheck.h"
#include "khy/NodeGraph.h"
#include "khy/PlayBlocks.h"
#include "khy/PlayScript.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "TestOptional.h"

using namespace khy;

namespace {

std::vector<Diagnostic> check(const std::string& code, const LuaCheckOptions& o = {}) {
    return luaCheck(code, "test.lua", o);
}

const Diagnostic* find(const std::vector<Diagnostic>& ds, const std::string& code, int line = 0) {
    for (const Diagnostic& d : ds)
        if (d.code == code && (line == 0 || d.range.line == line)) return &d;
    return nullptr;
}

std::string dump(const std::vector<Diagnostic>& ds) {
    std::string s;
    for (const Diagnostic& d : ds) s += toText(d) + "\n";
    return s;
}

std::string readFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

TEST(LuaCheck, LoadsWithTheBuiltInIndex) {
    EXPECT_TRUE(defaultLuaChecker().loadError().empty()) << defaultLuaChecker().loadError();
    EXPECT_TRUE(check("local x = Vec(1, 2, 3)\nprint(x:length())\n").empty());
}

TEST(LuaCheck, CleanScriptHasNothing) {
    const auto ds = check(R"(
local speed = 4
hook.Add("Think", "mover", function(dt)
  local p = Vec(0, 1, 0) * speed * dt
  print(p.x, math.floor(p.y))
end)
timer.Simple(1, function() shared.ready = true end)
)");
    EXPECT_TRUE(ds.empty()) << dump(ds);
}

TEST(LuaCheck, SyntaxErrorUsesLuasMessageAndPointsAtTheSpot) {
    const auto ds = check("local x = 1\nif x then\n  print(x)\n");
    ASSERT_EQ(ds.size(), 1u) << dump(ds);
    EXPECT_EQ(ds[0].code, "K001");
    EXPECT_EQ(ds[0].severity, Severity::Error);
    EXPECT_NE(ds[0].message.find("'end' expected"), std::string::npos) << ds[0].message;
    // The block that isn't closed is named as a related place.
    ASSERT_FALSE(ds[0].related.empty());
    EXPECT_EQ(ds[0].related[0].line, 2);
}

TEST(LuaCheck, UnknownEngineFunctionGetsAFix) {
    const auto ds = check("physics.boxx(Vec(0, 1, 0))\n");
    const Diagnostic* d = find(ds, "K101");
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_NE(d->message.find("physics.box"), std::string::npos) << d->message;
    // Underlines the field, not the table, and the fix replaces just it.
    EXPECT_EQ(d->range.col, 9);
    EXPECT_EQ(d->range.endCol, 12);
    ASSERT_TRUE(d->fix.has_value());
    EXPECT_EQ(khy::test::must(d->fix).text, "box");
    EXPECT_EQ(khy::test::must(d->fix).range.col, 9);
    EXPECT_EQ(khy::test::must(d->fix).range.endCol, 12);
}

TEST(LuaCheck, TypoedGlobalsAndSandbox) {
    const auto ds = check("prnt('hi')\nlocal f = load('return 1')\nlocal t = os.time()\nlocal u = unpack({1})\nlocal s = string.dump(print)\n");
    const Diagnostic* typo = find(ds, "L113", 1);
    ASSERT_NE(typo, nullptr) << dump(ds);
    EXPECT_NE(typo->message.find("'print'"), std::string::npos);
    ASSERT_TRUE(typo->fix.has_value());
    EXPECT_EQ(khy::test::must(typo->fix).text, "print");
    for (int line : {2, 3, 4, 5}) {
        const Diagnostic* d = find(ds, "K105", line);
        ASSERT_NE(d, nullptr) << "line " << line << "\n" << dump(ds);
        EXPECT_EQ(d->severity, Severity::Error);
    }
    EXPECT_NE(find(ds, "K105", 4)->message.find("table.unpack"), std::string::npos);
}

TEST(LuaCheck, EngineTablesAreReadOnly) {
    const auto ds = check("physics.gravity = 3\n");
    const Diagnostic* d = find(ds, "K108");
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_EQ(d->severity, Severity::Error);
}

TEST(LuaCheck, ColonOnAnEngineTable) {
    const auto ds = check("physics:box(Vec(0, 0, 0))\n");
    const Diagnostic* d = find(ds, "K109");
    ASSERT_NE(d, nullptr) << dump(ds);
    ASSERT_TRUE(d->fix.has_value());
    EXPECT_EQ(khy::test::must(d->fix).text, ".");
    EXPECT_EQ(khy::test::must(d->fix).range.col, 8);
}

TEST(LuaCheck, ArgumentCounts) {
    const auto ds = check("local v = Vec(1, 2, 3, 4)\nlocal w = Vec(table.unpack({1, 2, 3}))\n");
    const Diagnostic* d = find(ds, "K103", 1);
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_NE(d->message.find("at most 3"), std::string::npos) << d->message;
    EXPECT_EQ(d->range.col, 24); // the first argument too many
    EXPECT_EQ(find(ds, "K103", 2), nullptr) << "a call as the last argument can give any number";
}

// An optional argument between required ones may be left out:
// timeline.bind(tl, target, property?, fn) takes 3 or 4.
TEST(LuaCheck, AnOptionalArgumentInTheMiddleCanBeLeftOut) {
    const auto ds = check("local tl = timeline.create{ duration = 1 }\n"
                          "timeline.bind(tl, \"door\", function(property, value) end)\n"
                          "timeline.bind(tl, \"door\", \"height\", function(property, value) end)\n"
                          "timeline.bind(tl, \"door\")\n");
    EXPECT_EQ(find(ds, "K102", 2), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K102", 3), nullptr) << dump(ds);
    const Diagnostic* few = find(ds, "K102", 4);
    ASSERT_NE(few, nullptr) << "two are still too few: " << dump(ds);
    EXPECT_NE(few->message.find("needs 3 arguments"), std::string::npos) << few->message;
}

TEST(LuaCheck, HookNames) {
    const auto ds = check(R"(
hook.Add("Thnik", "a", function() end)
hook.Add("think", "b", function() end)
hook.Add("MyGameScored", "c", function() end)
hook.Run("MyGameScored")
hook.Add("RainStart", "d", function() end)
physics.boks{}
x = ball
hook.Add("CbPlayerJoined", "e", function() end)
hook.Add("PPlayerJoined", "f", function() end)
)");
    const Diagnostic* typo = find(ds, "K104", 2);
    ASSERT_NE(typo, nullptr) << dump(ds);
    ASSERT_TRUE(typo->fix.has_value());
    EXPECT_EQ(khy::test::must(typo->fix).text, "\"Think\"");
    ASSERT_NE(find(ds, "K104", 3), nullptr) << dump(ds);
    // A script's own event (no engine hook looks like it) is fine.
    EXPECT_EQ(find(ds, "K104", 4), nullptr) << dump(ds);
    // Hooks whose name the engine keeps in a variable first (weather, music, world) are known too.
    const Diagnostic* rain = find(ds, "K104", 6);
    ASSERT_NE(rain, nullptr) << dump(ds);
    ASSERT_TRUE(rain->fix.has_value());
    EXPECT_EQ(khy::test::must(rain->fix).text, "\"RainStarted\"");
    // Short names: a guess two letters off only when it starts the same.
    const Diagnostic* boks = find(ds, "K101", 7);
    ASSERT_NE(boks, nullptr) << dump(ds);
    EXPECT_NE(boks->message.find("physics.box"), std::string::npos) << boks->message;
    // A game's own event named after an engine hook with its prefix in front (G517: CB's CbPlayerJoined) is fine;
    // a doubled letter still reads as a slip.
    EXPECT_EQ(find(ds, "K104", 9), nullptr) << dump(ds);
    EXPECT_NE(find(ds, "K104", 10), nullptr) << dump(ds);
    const Diagnostic* ball = find(ds, "L113", 8);
    ASSERT_NE(ball, nullptr) << dump(ds);
    EXPECT_EQ(ball->message.find("pcall"), std::string::npos) << ball->message;
}

TEST(LuaCheck, EndlessLoops) {
    const auto ds = check(R"(
hook.Add("Think", "spin", function()
  while true do
    print("forever")
  end
end)
local co = coroutine.wrap(function()
  while true do coroutine.yield() end
end)
local function ok()
  while true do
    if math.random() < 0.5 then break end
  end
  repeat print("x") until false
end
local i = 0
while i < 10 do
  print(i)
end
local j = 0
while j < 10 do
  j = j + 1
end
local stack = {1}
while #stack > 0 do table.remove(stack) end
for k = 1, 10, 0 do print(k) end
local function helper() coroutine.yield() end
local co2 = coroutine.wrap(function() while true do helper() end end)
)");
    const Diagnostic* spin = find(ds, "K110", 3);
    ASSERT_NE(spin, nullptr) << dump(ds);
    EXPECT_EQ(spin->severity, Severity::Error);
    EXPECT_EQ(find(ds, "K110", 8), nullptr) << "yields: fine\n" << dump(ds);
    EXPECT_EQ(find(ds, "K110", 11), nullptr) << "breaks: fine\n" << dump(ds);
    EXPECT_NE(find(ds, "K110", 14), nullptr) << "repeat until false\n" << dump(ds);
    EXPECT_NE(find(ds, "K111", 17), nullptr) << "i never changes\n" << dump(ds);
    EXPECT_EQ(find(ds, "K111", 21), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K111", 25), nullptr) << "#stack changes through table.remove\n" << dump(ds);
    EXPECT_NE(find(ds, "K112", 26), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K110", 28), nullptr) << "calls a helper that may yield\n" << dump(ds);
}

TEST(LuaCheck, FunctionsThatAlwaysCallThemselves) {
    const auto ds = check(R"(
local function down(n) print(n) return down(n - 1) end
function Again() Again() end
local function fine(n) if n <= 0 then return 0 end return fine(n - 1) end
local function alsoFine(n) return n > 0 and alsoFine(n - 1) end
print(down, fine, alsoFine)
)");
    EXPECT_NE(find(ds, "K113", 2), nullptr) << dump(ds);
    EXPECT_NE(find(ds, "K113", 3), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K113", 4), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K113", 5), nullptr) << dump(ds);
}

// G689 (Known mistakes #26): a script's environment inherits the engine tables, so
// rawget(_G, "console") is nil and `if console then` never ran (no kd_/cb_ commands, G660).
TEST(LuaCheck, RawgetOfAnEngineTableIsAnError) {
    const auto ds = check(R"(
local con = rawget(_G, "console")
local p = rawget(_ENV, "physics")
local mine = rawget(_G, "myOwnGlobal")
local field = rawget({}, "console")
local byName = console
print(con, p, mine, field, byName)
)");
    const Diagnostic* d = find(ds, "K114", 2);
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_EQ(d->severity, Severity::Error);
    EXPECT_NE(d->message.find("write console"), std::string::npos) << d->message;
    EXPECT_NE(find(ds, "K114", 3), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K114", 4), nullptr) << "not an engine table\n" << dump(ds);
    EXPECT_EQ(find(ds, "K114", 5), nullptr) << "not _G\n" << dump(ds);
    EXPECT_EQ(find(ds, "K114", 6), nullptr) << dump(ds);
}

// K115: an and/or gives one value, so `local a, b = f and f(x)` leaves b nil (KD, 14 Dec).
TEST(LuaCheck, AndOrBeforeACallKeepsOnlyOneValue) {
    const auto ds = check(R"(
local load = models and models.load
local id, why = load and load("a.glb")
local t = {}
t.a, t.b = t.old or physics.raycast({0, 0, 0}, {0, -1, 0})
local one = load and load("b.glb")
local x, y = load("c.glb")
local p, q = load and load("d.glb"), 2
print(id, why, one, x, y, p, q)
)");
    const Diagnostic* d = find(ds, "K115", 3);
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_EQ(d->severity, Severity::Error);
    EXPECT_NE(d->message.find("why is always nil"), std::string::npos) << d->message;
    EXPECT_NE(d->message.find("local id, why; if load then id, why = load(\"a.glb\") end"), std::string::npos)
        << d->message;
    const Diagnostic* o = find(ds, "K115", 5);
    ASSERT_NE(o, nullptr) << dump(ds);
    EXPECT_NE(o->message.find("t.a, t.b = t.old; if not t.a then"), std::string::npos) << o->message;
    EXPECT_EQ(find(ds, "K115", 6), nullptr) << "one name\n" << dump(ds);
    EXPECT_EQ(find(ds, "K115", 7), nullptr) << "a plain call keeps both\n" << dump(ds);
    EXPECT_EQ(find(ds, "K115", 8), nullptr) << "two values given\n" << dump(ds);
}

TEST(LuaCheck, OptionsStrictHintsIgnoreGlobals) {
    const std::string code = "local unused = 1\nprint(zork)\n";
    LuaCheckOptions o;
    auto ds = check(code, o);
    ASSERT_NE(find(ds, "L211"), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "L211")->severity, Severity::Hint);
    ASSERT_NE(find(ds, "L113"), nullptr);
    EXPECT_EQ(find(ds, "L113")->severity, Severity::Warning);

    o.strict = true;
    ds = check(code, o);
    EXPECT_EQ(find(ds, "L113")->severity, Severity::Error);
    EXPECT_EQ(find(ds, "L211")->severity, Severity::Hint) << "strict makes warnings errors, not hints";

    o = {};
    o.hints = false;
    o.globals = {"zork"};
    ds = check(code, o);
    EXPECT_TRUE(ds.empty()) << dump(ds);

    o = {};
    o.ignore = {"L2", "L113"};
    ds = check(code, o);
    EXPECT_TRUE(ds.empty()) << dump(ds);
}

TEST(LuaCheck, PositionsAreBytes) {
    // é is two bytes: columns after it count bytes, as editors do.
    const auto ds = check("local s = \"héllo\" ; prnt(s)\n");
    const Diagnostic* d = find(ds, "L113");
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_EQ(d->range.col, 22);
    EXPECT_EQ(d->range.endCol, 25);
}

TEST(LuaCheck, Tokens) {
    const std::string code = "local p = physics.box(Vec(0, 1, 0)) -- a box\nhook.Add(\"Think\", \"t\", function() prnt(p) end)\nlocal s = [[two\nlines]]\n";
    const auto toks = luaTokens(code);
    auto at = [&](int line, int col) -> LuaToken {
        for (const LuaToken& t : toks)
            if (t.line == line && t.col == col) return t;
        ADD_FAILURE() << "no token at " << line << ":" << col;
        return {};
    };
    EXPECT_EQ(at(1, 1).kind, LuaTokenKind::Keyword);
    EXPECT_EQ(at(1, 7).kind, LuaTokenKind::Local);
    EXPECT_EQ(at(1, 11).kind, LuaTokenKind::ApiTable);
    EXPECT_EQ(at(1, 19).kind, LuaTokenKind::ApiFunction);
    EXPECT_EQ(at(1, 19).id, "lua:physics.box");
    EXPECT_EQ(at(1, 19).len, 3);
    EXPECT_EQ(at(1, 23).kind, LuaTokenKind::ApiFunction); // Vec
    EXPECT_EQ(at(1, 27).kind, LuaTokenKind::Number);
    EXPECT_EQ(at(1, 37).kind, LuaTokenKind::Comment);
    EXPECT_EQ(at(1, 37).len, 8);
    EXPECT_EQ(at(2, 10).kind, LuaTokenKind::HookName);
    EXPECT_EQ(at(2, 10).id, "lua-hook:Think");
    EXPECT_EQ(at(2, 19).kind, LuaTokenKind::String);
    EXPECT_EQ(at(2, 35).kind, LuaTokenKind::Unknown); // prnt
    EXPECT_EQ(at(2, 40).kind, LuaTokenKind::Local);   // p, an upvalue
    // A long string gives one token per line.
    EXPECT_EQ(at(3, 11).kind, LuaTokenKind::String);
    EXPECT_EQ(at(4, 1).kind, LuaTokenKind::String);
    EXPECT_EQ(at(4, 1).len, 7);
    EXPECT_EQ(tokenKindName(LuaTokenKind::ApiFunction), "api_function");
    // An unfinished string ends with an error token, the rest still coloured.
    const auto bad = luaTokens("local s = \"open\n");
    ASSERT_FALSE(bad.empty());
    EXPECT_EQ(bad.back().kind, LuaTokenKind::Error);
    EXPECT_EQ(bad.front().kind, LuaTokenKind::Keyword);
}

TEST(LuaCheck, ReadsLua55Syntax) {
    // What Lua 5.5 added: global declarations, an attribute in front of the
    // names, a named vararg. The checker reads them as Lua does (no K000, the
    // "checker can't read this" note, and no K001).
    const char* code = "global score <const>, lives = 0, 3\n"
                       "global <const> print, select\n"
                       "global function total(...parts)\n"
                       "    local <const> a, b = parts[1], select('#', ...)\n"
                       "    return a + b + score + lives\n"
                       "end\n"
                       "print(total(1, 2))\n";
    auto ds = check(code);
    EXPECT_EQ(find(ds, "K000"), nullptr) << dump(ds);
    EXPECT_EQ(find(ds, "K001"), nullptr) << dump(ds);
    for (const Diagnostic& d : ds) EXPECT_NE(d.severity, Severity::Error) << dump(ds);
    // The named vararg is a local like any argument: unused, it is reported.
    ds = check("local function f(...rest) return 1 end\nprint(f())\n");
    ASSERT_EQ(ds.size(), 1u) << dump(ds);
    EXPECT_EQ(ds[0].code, "L212");
    EXPECT_NE(ds[0].message.find("rest"), std::string::npos) << dump(ds);
    ds = check("local function f(...rest) return rest.n, ... end\nprint(f())\n");
    EXPECT_TRUE(ds.empty()) << dump(ds);
    // A typo is still caught after a declaration.
    ds = check("global lives = 3\nprnt(lives)\n");
    EXPECT_NE(find(ds, "L113", 2), nullptr) << dump(ds);
    // `global` stays usable as a name in old scripts (Lua's default build).
    ds = check("local global = 1\nlocal t = {global = global}\nprint(t.global, global)\n");
    EXPECT_TRUE(ds.empty()) << dump(ds);
}

TEST(LuaCheck, Lua55RejectsAssigningToALoopVariable) {
    // New in Lua 5.5: the loop variable is read-only. Lua's own message, on the line.
    const auto ds = check("for i = 1, 3 do\n    i = i + 1\n    print(i)\nend\n");
    const Diagnostic* d = find(ds, "K001");
    ASSERT_NE(d, nullptr) << dump(ds);
    EXPECT_EQ(d->range.line, 2);
    EXPECT_NE(d->message.find("const variable 'i'"), std::string::npos) << d->message;
}

TEST(LuaCheck, GlobalIsAKeywordOnlyInADeclaration) {
    const auto toks = luaTokens("global score = 0\nlocal global = score\nprint(global)\n");
    auto at = [&](int line, int col) -> LuaToken {
        for (const LuaToken& t : toks)
            if (t.line == line && t.col == col) return t;
        ADD_FAILURE() << "no token at " << line << ":" << col;
        return {};
    };
    EXPECT_EQ(at(1, 1).kind, LuaTokenKind::Keyword);
    EXPECT_EQ(at(1, 8).kind, LuaTokenKind::Global);
    EXPECT_EQ(at(2, 7).kind, LuaTokenKind::Local);
    EXPECT_EQ(at(3, 7).kind, LuaTokenKind::Local);
}

TEST(LuaCheck, HoverTextAndCodes) {
    const std::string h = defaultLuaChecker().hoverText("lua:Vec");
    EXPECT_NE(h.find("Vec("), std::string::npos) << h;
    EXPECT_FALSE(defaultLuaChecker().hoverText("lua-hook:Think").empty());
    EXPECT_TRUE(defaultLuaChecker().hoverText("lua:nope.nothing").empty());
    // Every code is documented in docs/LUA_CHECK.md, with a tip under 90 characters.
    const std::string doc = readFile(std::filesystem::path(KHY_SOURCE_DIR) / "docs" / "LUA_CHECK.md");
    ASSERT_FALSE(doc.empty());
    const auto codes = defaultLuaChecker().codes();
    EXPECT_GT(codes.size(), 40u);
    for (const auto& c : codes) {
        EXPECT_NE(doc.find("`" + c.code + "`"), std::string::npos) << c.code << " is not in docs/LUA_CHECK.md";
        EXPECT_FALSE(c.tip.empty()) << c.code;
        EXPECT_LT(c.tip.size(), 90u) << c.code;
    }
}

TEST(LuaCheck, FilesAndStamps) {
    const auto dir = khy_test::tempRoot() / "khy_lua_check_test";
    std::filesystem::create_directories(dir);
    const auto file = dir / "a.lua";
    EXPECT_FALSE(fileStamp(file).exists);
    { std::ofstream(file) << "prnt(1)\n"; }
    const FileStamp s1 = fileStamp(file);
    EXPECT_TRUE(s1.exists);
    auto ds = luaCheckFile(file);
    ASSERT_EQ(ds.size(), 1u) << dump(ds);
    EXPECT_EQ(ds[0].file, file.generic_string());
    { std::ofstream(file) << "print(1)  \n"; }
    EXPECT_FALSE(fileStamp(file) == s1);
    EXPECT_TRUE(luaCheckFile(file).empty());
    ds = luaCheckFile(dir / "missing.lua");
    ASSERT_EQ(ds.size(), 1u);
    EXPECT_EQ(ds[0].code, "K002");
    std::filesystem::remove_all(dir);
}

TEST(LuaCheck, JsonAndText) {
    auto ds = check("prnt(1)\n");
    ASSERT_EQ(ds.size(), 1u);
    const std::string j = toJson(ds);
    for (const char* key : {"\"source\": \"lua-check\"", "\"line\": 1", "\"col\": 1", "\"end_col\": 4", "\"severity\": \"warning\"",
                            "\"code\": \"L113\"", "\"fix\"", "\"tip\""})
        EXPECT_NE(j.find(key), std::string::npos) << key << " in\n" << j;
    EXPECT_EQ(toText(ds[0]).rfind("test.lua:1:1: warning: ", 0), 0u) << toText(ds[0]);
    EXPECT_EQ(countDiagnostics(ds).warnings, 1);
}

TEST(LuaCheck, KnowsAGamesOwnTables) {
    ScriptVM vm;
    vm.registerFunction("zork", "mode", [](lua_State*) { return 0; });
    const auto extra = defaultLuaChecker().extraGlobals(vm.state());
    EXPECT_NE(std::find(extra.begin(), extra.end(), "zork"), extra.end());
    EXPECT_EQ(std::find(extra.begin(), extra.end(), "physics"), extra.end());
    EXPECT_EQ(std::find(extra.begin(), extra.end(), "print"), extra.end());
}

// Every script in the repository checks without errors or warnings (the
// cookbook's game adds `view` and `player`, now in docs/api/lua; recipes may leave a knob global unset).
TEST(LuaCheck, RepositoryScriptsAreClean) {
    LuaCheckOptions o;
    o.hints = false;
    o.globals = {"view", "player", "VOLUME"};
    int files = 0;
    std::string problems;
    const auto t0 = std::chrono::steady_clock::now();
    size_t bytes = 0;
    for (const char* top : {"games", "docs/cookbook"}) {
        for (const auto& e : std::filesystem::recursive_directory_iterator(std::filesystem::path(KHY_SOURCE_DIR) / top)) {
            if (!e.is_regular_file() || e.path().extension() != ".lua") continue;
            ++files;
            bytes += e.file_size();
            for (const Diagnostic& d : luaCheckFile(e.path(), o))
                if (d.severity == Severity::Error || d.severity == Severity::Warning) problems += toText(d) + "\n";
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_GT(files, 20);
    EXPECT_TRUE(problems.empty()) << problems;
    RecordProperty("files", files);
    RecordProperty("ms", static_cast<int>(ms));
    std::printf("[ checker  ] %d files, %zu KB in %.0f ms\n", files, bytes / 1024, ms);
}

// Every example in the API docs (docs/api/lua/*.yaml, shown in the editor's
// hover and completion) has to be Lua that reads and uses the engine right.
// Snippets use names they don't define (a body, a document), so only syntax
// and the engine rules (K) count here, not luacheck's.
TEST(LuaCheck, ApiDocExamplesUseTheApiRight) {
    std::ifstream in(std::filesystem::path(KHY_SOURCE_DIR) / "engine" / "api" / "khy_lua_api.json");
    ASSERT_TRUE(in);
    const nlohmann::json api = nlohmann::json::parse(in);
    LuaCheckOptions o;
    o.hints = false;
    int examples = 0;
    std::string problems;
    for (const auto& t : api["tables"])
        for (const auto& f : t["functions"]) {
            if (!f.contains("example") || !f["example"].is_string() || f["example"].get<std::string>().empty()) continue;
            ++examples;
            const std::string name = f.value("qualified", f.value("name", std::string()));
            for (const Diagnostic& d : luaCheck(f["example"].get<std::string>(), name, o))
                if (d.code.rfind('K', 0) == 0 && d.code != "K107" && d.severity != Severity::Info) problems += toText(d) + "\n";
        }
    EXPECT_GT(examples, 50);
    EXPECT_TRUE(problems.empty()) << problems;
}

// Node graphs (khy/NodeGraph.h): the graph's own problems and the checker's
// findings in the Lua it compiles to, both on the node they're about.
TEST(LuaCheck, NodeGraphProblemsLandOnTheirNodes) {
    const NodeLibrary lib = NodeLibrary::fromApi(playApiFunctions(), playApiEvents());
    NodeGraph g;
    const int start = g.add("flow:start", {0, 0});
    const int knock = g.add("call:play.ragdoll", {300, 0}); // who? nothing connected
    const int lonely = g.add("call:play.say", {300, 300});  // never reached
    ASSERT_TRUE(g.connect(lib, {start, ">", knock, ">"}));
    CompileOptions o;
    o.source = "level";
    const CompiledGraph c = compileGraph(g, lib, o);
    const auto ds = checkCompiledGraph(c, "level.graph");
    const Diagnostic* who = nullptr;
    const Diagnostic* never = nullptr;
    for (const Diagnostic& d : ds) {
        EXPECT_EQ(d.source, "node-graph");
        EXPECT_EQ(d.file, "level.graph");
        EXPECT_FALSE(d.tip.empty()) << d.code;
        if (d.code == "G005" && d.nodeId == knock) who = &d;
        if (d.code == "G003" && d.nodeId == lonely) never = &d;
    }
    ASSERT_NE(who, nullptr) << dump(ds);
    EXPECT_EQ(who->severity, Severity::Error);
    EXPECT_FALSE(who->pin.empty());
    ASSERT_NE(never, nullptr) << dump(ds);
    EXPECT_EQ(never->severity, Severity::Hint);
    const std::string j = toJson(*who);
    EXPECT_NE(j.find("\"node_id\""), std::string::npos) << j;
    EXPECT_NE(j.find("\"pin\""), std::string::npos) << j;
}

TEST(LuaCheck, GraphLuaChecksClean) {
    // What the built-in recipes compile to, with and without the editor's tracing.
    const NodeLibrary lib = NodeLibrary::fromApi(playApiFunctions(), playApiEvents());
    for (bool trace : {false, true}) {
        CompileOptions o;
        o.source = "graph:bat";
        o.block = "bat";
        o.toolBlock = true;
        if (trace) {
            o.trace = "graph.ran";
            o.watch = "graph.saw";
        }
        const CompiledGraph c = compileGraph(playBlockRecipe("bat"), lib, o);
        ASSERT_TRUE(c.ok());
        LuaCheckOptions lo;
        if (trace) lo.globals = {"graph"};
        const auto ds = checkCompiledGraph(c, "bat", lo);
        EXPECT_TRUE(ds.empty()) << dump(ds) << c.lua;
    }
    // A loop that never waits, made in Lua and mapped back to the node that line came from.
    CompiledGraph fake;
    fake.lua = "local x = 1\nwhile true do\n  print(x)\nend\n";
    fake.lineNode = {1, 5, 5, 5};
    const auto ds = checkCompiledGraph(fake, "spin");
    ASSERT_EQ(ds.size(), 1u) << dump(ds);
    EXPECT_EQ(ds[0].code, "K110");
    EXPECT_EQ(ds[0].nodeId, 5);
    EXPECT_EQ(ds[0].range.line, 0);
    ASSERT_FALSE(ds[0].related.empty());
    EXPECT_EQ(ds[0].related[0].line, 2);
}
