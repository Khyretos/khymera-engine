#pragma once

// What the Problems panel (EditorShellUi.cpp) needs from the Code tab (EditorCodeUi.cpp).

#include "khy/Diagnostic.h"

#include <cstdint>
#include <functional>
#include <string>
#include <filesystem>
#include <vector>
#include <utility>

namespace khy {

struct CodeState;

// Re-checks edited files, keeps the language servers fed and reads their answers. Once a frame.
void codeTick(CodeState& c, const std::string& gameFolder);
// Every problem the Code tab knows: the open files (checker and language servers) and the last "Check all scripts".
std::vector<Diagnostic> codeProblems(const CodeState& c);
// Checks every .lua under the game's folder with the Lua checker (the Problems panel's "Check scripts").
// Returns how many files it read.
int codeCheckFolder(CodeState& c, const std::string& gameFolder);
// After EditorModule::openCode(path): put the cursor (and the view) on that line and column.
void codeGoTo(CodeState& c, const std::string& path, int line, int col);
// The text an open Code file holds now (unsaved edits included); false when the file is not open.
bool codeFileText(const CodeState& c, const std::string& path, std::string* text);
// Every open file with edits not yet saved: its path and the text it holds (the engine's own source, read-only, never).
std::vector<std::pair<std::string, std::string>> codeUnsaved(const CodeState& c);
// Replaces the text of an open Code file (left unsaved, so the person can undo or save); false when it is not open.
bool codeSetFileText(CodeState& c, const std::string& path, const std::string& text);
// A file or folder was renamed: the open tabs of it follow, with their unsaved edits, so Save writes the new name (R49).
void codeFilesMoved(CodeState& c, const std::filesystem::path& from, const std::filesystem::path& to);
// The name under the typing cursor, dots included ("play.spawn"): what F1 looks up. "" when on nothing.
std::string codeWordAtCursor(const CodeState& c);
// One line for the status: which language servers run ("clangd running, lua-language-server not installed").
std::string codeServersStatus(const CodeState& c);
// The open file's language server has loaded (lsp::Client::settled), or it has none; `busy` says what it is doing.
bool codeServerSettled(const CodeState& c, std::string* busy = nullptr);
// The Code view's ground: darker than the panels in a dark look (the page and the text box share it).
uint32_t codeBackground();

// Code shown outside the Code view (the Inspector's first lines of a file, Source Control's diffs; Kees 2026-12-06:
// "at least show it with the colours ... so that you know you're dealing with code"): codeBadge says what it is (an icon
// and the language: "JSON", "Lua"), codeLines draws lines in the Code view's colours. `diff`: each line starts with
// git's +, - or space, drawn in green, red or dim with the rest coloured as code.
void codeBadge(const std::string& path);
void codeLines(const std::string& path, const std::vector<std::string>& lines, bool diff = false); // see above

// The Markdown reader of the Code view's preview, with the pictures `page` (the page's file) shows read beside it (G454).
// Gives back the target of a page link clicked (as written; web links open in the browser themselves), else empty.
std::string drawMarkdownPage(const std::string& text, const std::string& page);

// Test and screenshot steps for KHY_EDITOR_RUN ("code.type=phys", see docs/EDITOR.md "Code tab"): open=<file>,
// type=<text> (\n newline, \t tab, \c comma), goto=<line>[:<col>], edit=0|1, hover=<line>:<col> (holds the tooltip
// there), complete (what Ctrl+Space does), save. False for an unknown step.
bool codeRun(CodeState& c, const std::string& step, const std::string& arg, const std::function<bool(const std::string&)>& open);

} // namespace khy
