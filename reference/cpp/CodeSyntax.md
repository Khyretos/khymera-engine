# khy/CodeSyntax.h

Syntax colours for the editor's Code tab: which stretch of a line is a keyword, a string, a comment ... Lua, C++, JSON, YAML, RML/XML and Markdown. Plain text scanning, no library; fast enough to run on the visible lines every frame.

- `enum class Lang : uint8_t`: The languages the Code tab knows.
- `Lang langForPath(const std::string& path)`: The language a file's name says (.lua, .cpp/.h/..., .json, .yaml/.yml, .rml/.rcss/.xml/.html, .md, .py, CMakeLists.txt/.cmake).
- `const char* langName(Lang lang)`: "Lua", "C++"...: for the editor
- `enum class Tok : uint8_t`: What a stretch of code is: a keyword, type, string, number and so on.
- `struct Span`: A stretch of a line and what it is.
- `struct State`: What carries from one line to the next: inside a block comment, a long string, a code fence.
- `void highlightLine(Lang lang, std::string_view line, State& state, std::vector<Span>& out)`: Colours one line. `state` comes in as the line before left it and goes out for the next line.
- `const std::vector<std::string>& keywords(Lang lang)`: The words a language reserves (for autocomplete too).
- `const std::vector<std::string>& luaApiNames()`: The Lua functions the engine gives a script ("physics.box"), from docs/SCRIPTING.md (tools/editor/gen_lua_api.py).
- `std::vector<std::string> complete(Lang lang, std::string_view text, size_t cursor, size_t& wordStart, size_t max = 8)`: What could finish the word before `cursor` (byte offset into `text`): keywords, the engine's Lua functions, and words already in the file. The word's start is returned in `wordStart`. Best first, at most `max`.
