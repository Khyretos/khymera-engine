#pragma once

// What the editor's Code tab knows about a file beyond its colours (khy/CodeSyntax.h): the problems in it
// (Lua from the Lua checker, JSON, YAML, RML/XML and RCSS from small parsers here) and the tooltip for the
// word under the mouse (the Lua API index, the engine's C++ headers). Pure logic, no UI: tests/test_code_check.cpp.
// C++ errors and real C++/Lua completion come from clangd and lua-language-server (the editor's LSP client).

#include "khy/CodeSyntax.h"
#include "khy/Diagnostic.h"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace khy::code {

// One public C++ name of the engine (tools/editor/gen_cpp_api.py writes the list from engine/include/khy).
struct ApiEntry {
    const char* name;      // "AnimPlayer", "play", "Key"
    const char* signature; // "class khy::AnimPlayer", "void play(const std::string& clip)"
    const char* doc;       // the comment above it ("" if none)
    const char* header;    // "khy/AnimPlayer.h"
};
// Every public C++ name of the engine, sorted by name (case-blind); several entries can share a name.
std::span<const ApiEntry> cppApi();

// The problems in a file's text. Lua: the Lua checker (syntax, unknown engine functions, lockups ...).
// JSON: the first parse error. YAML: tabs in the indent. RML/XML/HTML: tags that
// don't close or close the wrong one. RCSS: unbalanced braces. C++: brackets, strings and comments that don't close,
// and a game file that includes one of the engine's libraries (clangd, when installed, adds the compiler's view).
// SQL (a .sql file, any `lang`): what SQLite's parser cannot read. Other languages: none.
// Positions are 1-based (khy/Diagnostic.h). `file` is what each diagnostic names.
std::vector<Diagnostic> check(Lang lang, std::string_view text, std::string_view file);

// The problems in a file, by what kind of file it is (the built-in checker: nothing to install). Lua, JSON, YAML (parsed by
// yaml-cpp, with line and column), RML/XML/RCSS, game.json (the shape the launcher reads), .jsonl (one JSON value a line:
// the project's history log) and SQLite databases (.db .sqlite: integrity, foreign keys; line 0 = the whole file). C++ and
// the other languages are not checked here (clangd does C++ in the editor); the answer is then empty. `khy check FILE`.
std::vector<Diagnostic> checkFile(const std::filesystem::path& path);

// The tooltip for the word at `offset` (a byte in `text`): a Lua engine function's signature and doc,
// a C++ engine name's signature and doc. "" when there is nothing to say.
std::string hover(Lang lang, std::string_view text, size_t offset);

// Byte offset of a 1-based line and column (clamped to the text), and the other way round.
size_t offsetOf(std::string_view text, int line, int col);
void lineColOf(std::string_view text, size_t offset, int& line, int& col); // the other way round

} // namespace khy::code
