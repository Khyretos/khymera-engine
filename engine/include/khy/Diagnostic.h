#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

// One problem found in a script, a node graph or C++ code: what the
// editor's Problems panel lists, the code view underlines and the CLI
// prints (docs/LUA_CHECK.md). Plain data with no Lua or UI in it, so any
// part of the engine can make or show one. The shape follows the Language
// Server Protocol's Diagnostic, so a panel written for one fits the other.
//
// Positions are 1-based. Columns count bytes of the UTF-8 line, the end
// column is the last byte of the range (inclusive). line 0 means "the
// whole file" (a file that could not be read).

// How bad a problem is: an error, a warning or a hint.
enum class Severity : uint8_t {
    Error,   // stops the script or the build: a syntax error, a runaway loop
    Warning, // almost surely a bug: an unknown function, a typo'd global
    Info,    // worth a look: a shadowed local, an experimental API
    Hint,    // style or tidiness: an unused variable (drawn faded, not underlined)
};

// "error", "warning", "info", "hint" (the editor and the JSON use these).
std::string_view severityName(Severity s);
[[nodiscard]] std::optional<Severity> severityFromName(std::string_view name); // those names back; nullopt for others

// A range of text: from a line and column to another.
struct TextRange {
    int line = 0, col = 0, endLine = 0, endCol = 0;
};

// A one-click repair: replace `range` with `text` (the lightbulb in a row).
struct DiagnosticFix {
    TextRange range;
    std::string text;
    std::string title; // what the button says: "Change to physics.box"
};

// Another place that explains this one ("first defined here").
struct DiagnosticRelated {
    std::string file;
    int line = 0, col = 0;
    std::string message;
};

// One problem found: who found it, where, how bad and what to do.
struct Diagnostic {
    std::string source;  // who found it: "lua-check", "lua-runtime", "node-graph", "cpp", "log"
    std::string file;    // as given to the checker (a path, "console", a graph's name)
    TextRange range;
    Severity severity = Severity::Warning;
    std::string code;    // stable id ("L113", "K110", "R001", "G003"): docs, filters, inline ignores
    std::string message; // one line, says what is wrong and where possible what to do
    std::string tip;     // under 90 characters: the tooltip line for this code
    std::optional<DiagnosticFix> fix;
    std::vector<DiagnosticRelated> related;
    // Node graphs (source "node-graph"): the node and pin it is about.
    std::optional<int> nodeId;
    std::string pin;
};

// JSON for one diagnostic and for a list ({"diagnostics": [...]}), keys as in
// docs/LUA_CHECK.md: source, file, line, col, end_line, end_col, severity,
// code, message, tip, fix?, related?, node_id?, pin?.
std::string toJson(const Diagnostic& d);
std::string toJson(const std::vector<Diagnostic>& list); // {"diagnostics": [...]}
// "file:line:col: severity: message [code]", the form compilers print and
// editors (and the Problems panel's log reader) jump to.
std::string toText(const Diagnostic& d);

// How many of each severity, for status bars and exit codes.
struct DiagnosticCounts {
    int errors = 0, warnings = 0, infos = 0, hints = 0;
};
// Counts the problems of each kind.
DiagnosticCounts countDiagnostics(const std::vector<Diagnostic>& list);

} // namespace khy
