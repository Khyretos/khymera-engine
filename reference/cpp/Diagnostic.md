# khy/Diagnostic.h

One problem found in a script, a node graph or C++ code: what the editor's Problems panel lists, the code view underlines and the CLI prints (docs/LUA_CHECK.md). Plain data with no Lua or UI in it, so any part of the engine can make or show one. The shape follows the Language Server Protocol's Diagnostic, so a panel written for one fits the other.

- `enum class Severity : uint8_t`: How bad a problem is: an error, a warning or a hint.
- `std::string_view severityName(Severity s)`: "error", "warning", "info", "hint" (the editor and the JSON use these).
- `[[nodiscard]] std::optional<Severity> severityFromName(std::string_view name)`: those names back; nullopt for others
- `struct TextRange`: A range of text: from a line and column to another.
- `struct DiagnosticFix`: A one-click repair: replace `range` with `text` (the lightbulb in a row).
- `struct DiagnosticRelated`: Another place that explains this one ("first defined here").
- `struct Diagnostic`: One problem found: who found it, where, how bad and what to do.
- `std::string toJson(const Diagnostic& d)`: JSON for one diagnostic and for a list ({"diagnostics": [...]}), keys as in docs/LUA_CHECK.md: source, file, line, col, end_line, end_col, severity, code, message, tip, fix?, related?, node_id?, pin?.
- `std::string toJson(const std::vector<Diagnostic>& list)`: {"diagnostics": [...]}
- `std::string toText(const Diagnostic& d)`: "file:line:col: severity: message [code]", the form compilers print and editors (and the Problems panel's log reader) jump to.
- `struct DiagnosticCounts`: How many of each severity, for status bars and exit codes.
- `DiagnosticCounts countDiagnostics(const std::vector<Diagnostic>& list)`: Counts the problems of each kind.
