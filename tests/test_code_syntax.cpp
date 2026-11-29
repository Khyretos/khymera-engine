#include "khy/CodeSyntax.h"

#include <gtest/gtest.h>

using namespace khy::code;

namespace {
std::vector<Span> run(Lang l, const char* line, State& st) {
    std::vector<Span> out;
    highlightLine(l, line, st, out);
    return out;
}
bool has(const std::vector<Span>& s, Tok t, uint32_t b, uint32_t e) {
    for (const Span& x : s)
        if (x.tok == t && x.begin == b && x.end == e) return true;
    return false;
}
} // namespace

TEST(CodeSyntax, LanguageFromPath) {
    EXPECT_EQ(langForPath("a/b/level.lua"), Lang::Lua);
    EXPECT_EQ(langForPath("Player.CPP"), Lang::Cpp);
    EXPECT_EQ(langForPath("game.json"), Lang::Json);
    EXPECT_EQ(langForPath("x.yml"), Lang::Yaml);
    EXPECT_EQ(langForPath("hud.rml"), Lang::Markup);
    EXPECT_EQ(langForPath("README.md"), Lang::Markdown);
    EXPECT_EQ(langForPath("notes.txt"), Lang::Plain);
}

TEST(CodeSyntax, LuaKeywordStringNumberComment) {
    State st;
    const auto s = run(Lang::Lua, "local x = 42 -- count", st);
    EXPECT_TRUE(has(s, Tok::Keyword, 0, 5));
    EXPECT_TRUE(has(s, Tok::Number, 10, 12));
    EXPECT_TRUE(has(s, Tok::Comment, 13, 21));
    const auto t = run(Lang::Lua, "print(\"hi -- not a comment\")", st);
    EXPECT_TRUE(has(t, Tok::String, 6, 27));
}

TEST(CodeSyntax, LuaBlockCommentSpansLines) {
    State st;
    run(Lang::Lua, "--[[ start", st);
    EXPECT_TRUE(st.inBlock);
    const auto mid = run(Lang::Lua, "still inside", st);
    EXPECT_TRUE(has(mid, Tok::Comment, 0, 12));
    const auto end = run(Lang::Lua, "done ]] local", st);
    EXPECT_FALSE(st.inBlock);
    EXPECT_TRUE(has(end, Tok::Comment, 0, 7));
    EXPECT_TRUE(has(end, Tok::Keyword, 8, 13));
}

TEST(CodeSyntax, CppPreprocessorAndBlockComment) {
    State st;
    const auto s = run(Lang::Cpp, "#include \"khy/Module.h\" // x", st);
    EXPECT_TRUE(has(s, Tok::Keyword, 0, 8));
    EXPECT_TRUE(has(s, Tok::String, 9, 23));
    EXPECT_TRUE(has(s, Tok::Comment, 24, 28));
    run(Lang::Cpp, "int a; /* open", st);
    EXPECT_TRUE(st.inBlock);
    run(Lang::Cpp, "close */ int b;", st);
    EXPECT_FALSE(st.inBlock);
}

TEST(CodeSyntax, JsonKeysAndValues) {
    State st;
    const auto s = run(Lang::Json, "  \"name\": \"Pip\", \"n\": -3.5, \"ok\": true", st);
    EXPECT_TRUE(has(s, Tok::Key, 2, 8));
    EXPECT_TRUE(has(s, Tok::String, 10, 15));
    EXPECT_TRUE(has(s, Tok::Number, 22, 26));
}

TEST(CodeSyntax, YamlKeyValueComment) {
    State st;
    const auto s = run(Lang::Yaml, "  volume: 80 # percent", st);
    EXPECT_TRUE(has(s, Tok::Key, 2, 8));
    EXPECT_TRUE(has(s, Tok::Number, 10, 12));
    EXPECT_TRUE(has(s, Tok::Comment, 13, 22));
}

TEST(CodeSyntax, MarkupTagsAndAttributes) {
    State st;
    const auto s = run(Lang::Markup, "<div class=\"hud\">{{score}}</div>", st);
    EXPECT_TRUE(has(s, Tok::Tag, 0, 4));
    EXPECT_TRUE(has(s, Tok::Attribute, 5, 10));
    EXPECT_TRUE(has(s, Tok::String, 11, 16));
    EXPECT_TRUE(has(s, Tok::Keyword, 17, 26));
}

TEST(CodeSyntax, MarkdownHeadingFenceAndCode) {
    State st;
    EXPECT_TRUE(has(run(Lang::Markdown, "## Title", st), Tok::Heading, 0, 8));
    run(Lang::Markdown, "```lua", st);
    EXPECT_TRUE(st.inFence);
    EXPECT_TRUE(has(run(Lang::Markdown, "local x", st), Tok::String, 0, 7));
    run(Lang::Markdown, "```", st);
    EXPECT_FALSE(st.inFence);
}

TEST(CodeSyntax, CompletesKeywordsFileWordsAndApi) {
    const std::string text = "local playerSpeed = 3\nlocal x = playerS";
    size_t start = 0;
    auto c = complete(Lang::Lua, text, text.size(), start);
    ASSERT_FALSE(c.empty());
    EXPECT_EQ(c[0], "playerSpeed");
    EXPECT_EQ(start, text.size() - 7);
    const std::string t2 = "fun";
    c = complete(Lang::Lua, t2, t2.size(), start);
    ASSERT_FALSE(c.empty());
    EXPECT_EQ(c[0], "function");
    EXPECT_TRUE(complete(Lang::Lua, "a", 1, start).empty()); // one letter: no list
    const std::string t3 = "physics.b";
    c = complete(Lang::Lua, t3, t3.size(), start);
    ASSERT_FALSE(c.empty());
    EXPECT_EQ(c[0].rfind("physics.b", 0), 0u);
    EXPECT_EQ(start, 0u);
}

TEST(CodeSyntax, TiledFilesGetTheirLanguage) {
    EXPECT_EQ(khy::code::langForPath("map.tmj"), khy::code::Lang::Json);
    EXPECT_EQ(khy::code::langForPath("tiles.tsj"), khy::code::Lang::Json);
    EXPECT_EQ(khy::code::langForPath("map.tmx"), khy::code::Lang::Markup);
    EXPECT_EQ(khy::code::langForPath("tiles.tsx"), khy::code::Lang::Markup);
}

TEST(CodeSyntax, PythonAndCmakeGetColour) {
    EXPECT_EQ(langForPath("tools/x.py"), Lang::Python);
    EXPECT_EQ(langForPath("games/a/CMakeLists.txt"), Lang::Cmake);
    EXPECT_EQ(langForPath("kit.cmake"), Lang::Cmake);
    State st;
    const auto p = run(Lang::Python, "def f(x): return 'a#b' # note", st);
    EXPECT_TRUE(has(p, Tok::Keyword, 0, 3));
    EXPECT_TRUE(has(p, Tok::String, 17, 22));
    EXPECT_TRUE(has(p, Tok::Comment, 23, 29));
    const auto c = run(Lang::Cmake, "ADD_EXECUTABLE(game ${SRC}) # x", st);
    EXPECT_TRUE(has(c, Tok::Keyword, 0, 14)) << "commands match in any case";
    EXPECT_TRUE(has(c, Tok::Type, 20, 26));
    EXPECT_TRUE(has(c, Tok::Comment, 28, 31));
}
