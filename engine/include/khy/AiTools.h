#pragma once
// The AI tools' back end (task 236): what an assistant can ask the editor to show, with no drawing in here.
// The live link (LiveLinkModule) and the MCP tools fill these lists; the editor's panels read them every frame
// and draw (code highlights, the pulse on a control, a diff with Accept and Reject). Nothing here needs ImGui.
//
//   open at a line   -> EditorModule::openCode(path) + codeGoTo(...)      (live: open_at)
//   highlight code   -> aitools::highlightCode(...), read with highlights() (live: highlight, clear_highlights)
//   pulse a control  -> aitools::pulse(...), read with pulses()             (live: pulse; "point" keeps its bubble)
//   suggest an edit  -> aitools::suggest(...), read with suggestions()      (live: suggest, accept, reject)
//
// Times are seconds on one steady clock (aitools::now()); an entry is live while now() < until.
#include <string>
#include <vector>

namespace khy::aitools {

// Seconds on a steady clock: what Highlight::until and Pulse::until are measured in.
double now();

// ---- Code highlights: a range the assistant wants the person to look at.
struct Highlight {
    int id = 0;
    std::string path;       // as the Code tab names the file
    int line = 1, col = 1;  // 1-based start
    int endLine = 1, endCol = 0; // 1-based end; endCol 0 = to the end of endLine
    std::string note;       // a short remark shown beside the range ("" none)
    double until = 0;       // now() when it fades; 0 = stays until cleared
    double made = 0;        // now() when it was made: it pulses for its first kPulseSeconds, then stays a steady band
};
inline constexpr double kPulseSeconds = 2.5; // how long a new highlight pulses so the eye finds it
// Marks a range of a file for the person to look at; `seconds` 0 keeps it until cleared. Returns its id.
int highlightCode(const std::string& path, int line, int col, int endLine, int endCol, const std::string& note, double seconds = 0);
std::vector<Highlight> highlights(const std::string& path = {}); // the live ones (all files when path is empty)
void clearHighlights(const std::string& path = {});
void clearHighlight(int id); // one highlight, by the id highlightCode gave (the person clicked it: seen)

// ---- A pulse on one control: it flashes for 1 to 3 seconds and the person can click it as usual.
struct Pulse {
    int id = 0;
    unsigned itemId = 0;    // the ImGui id (uiprobe::Item::id) when known, else 0
    std::string label;      // the control's label or its words (uiprobe::Item::label / shown), when no id
    std::string note;
    double until = 0;
};
// Seconds are clamped to 1..3. Returns the pulse id.
int pulse(unsigned itemId, const std::string& label, const std::string& note, double seconds = 2.0);
std::vector<Pulse> pulses(); // the pulses still running (finished ones are dropped)

// ---- A suggested edit (a diff the AI proposes): the lines [line, endLine] of `path` become `newText`.
// endLine == line - 1 inserts before `line`. The old text is read when it is suggested, so a stale one is refused.
struct Suggestion {
    // Waiting for the player, taken, or turned down.
    enum class State { Pending, Accepted, Rejected };
    int id = 0;
    std::string path;
    std::string title;      // "Fix the typo in spawn"
    int line = 1, endLine = 1;
    std::string oldText;    // the lines now (with their newlines)
    std::string newText;    // what they become (with its newline)
    State state = State::Pending;
};
// Reads the file (or `text` when the editor holds an unsaved version: pass it, else leave null). 0 and *error on a bad range.
int suggest(const std::string& path, int line, int endLine, const std::string& newText, const std::string& title,
            const std::string* text = nullptr, std::string* error = nullptr);
std::vector<Suggestion> suggestions(bool pendingOnly = true); // copies, oldest first
const Suggestion* findSuggestion(int id); // null when unknown; valid until the next suggest() (copy what you need)
// The file's text with the suggestion applied; false (and *error) when the old lines changed since or the id is not pending.
[[nodiscard]] bool applySuggestion(int id, const std::string& currentText, std::string* result, std::string* error);
void markSuggestion(int id, Suggestion::State state); // accepted or rejected (the editor's buttons)

// One row of the diff to draw: ' ' same, '-' removed, '+' added (line by line, longest common lines kept).
struct DiffRow { char mark = ' '; std::string text; };
std::vector<DiffRow> diffRows(const std::string& oldText, const std::string& newText); // the rows, top to bottom

// The 1-based lines [line, endLine] of text, newlines kept. false when the range is outside (endLine == line-1 is empty).
bool sliceLines(const std::string& text, int line, int endLine, size_t* from, size_t* to);

} // namespace khy::aitools
