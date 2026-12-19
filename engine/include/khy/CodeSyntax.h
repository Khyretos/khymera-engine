#pragma once

// Syntax colours for the editor's Code tab: which stretch of a line is a keyword, a string, a comment ...
// Lua, C++, JSON, YAML, RML/XML and Markdown. Plain text scanning, no library; fast enough to run on the
// visible lines every frame.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace khy::code {

// The languages the Code tab knows.
enum class Lang : uint8_t { Plain, Lua, Cpp, Json, Yaml, Markup, Markdown, Python, Cmake };

// The language a file's name says (.lua, .cpp/.h/..., .json, .yaml/.yml, .rml/.rcss/.xml/.html, .md, .py, CMakeLists.txt/.cmake).
Lang langForPath(const std::string& path);
const char* langName(Lang lang); // "Lua", "C++"...: for the editor

// What a stretch of code is: a keyword, type, string, number and so on.
enum class Tok : uint8_t { Plain, Keyword, Type, String, Number, Comment, Punct, Tag, Attribute, Key, Heading };

// A stretch of a line and what it is.
struct Span {
    uint32_t begin = 0, end = 0; // byte offsets inside the line, [begin, end)
    Tok tok = Tok::Plain;
};

// What carries from one line to the next: inside a block comment, a long string, a code fence.
struct State {
    bool inBlock = false;
    bool inFence = false;
    int longLevel = -1; // Lua [==[ ... ]==]: the number of '=', -1 when not inside one
};

// Colours one line. `state` comes in as the line before left it and goes out for the next line.
void highlightLine(Lang lang, std::string_view line, State& state, std::vector<Span>& out);

// The words a language reserves (for autocomplete too).
const std::vector<std::string>& keywords(Lang lang);

// The Lua functions the engine gives a script ("physics.box"), from docs/SCRIPTING.md (tools/editor/gen_lua_api.py).
const std::vector<std::string>& luaApiNames();

// What could finish the word before `cursor` (byte offset into `text`): keywords, the engine's Lua functions,
// and words already in the file. The word's start is returned in `wordStart`. Best first, at most `max`.
std::vector<std::string> complete(Lang lang, std::string_view text, size_t cursor, size_t& wordStart, size_t max = 8);

} // namespace khy::code
