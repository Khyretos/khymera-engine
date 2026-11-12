#pragma once

#include "kke/EditorUi.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// The editor's shell (phase 1, docs/EDITOR.md "The shell"): the parts of the
// VS Code-style layout that are plain logic, kept apart from ImGui so tests
// can check them. EditorModule draws them.
namespace kke::editor {

// How well `query` matches `text` the way a command palette matches: every
// character of the query, in order, ignoring case. Matches at the start, at
// the start of a word and in a row score higher. -1: no match. An empty
// query matches everything with 0.
int fuzzyScore(std::string_view query, std::string_view text);

// The editor's own settings, kept in the user's settings folder
// (KreativeKompas/editor/prefs.json), so every game shares them.
struct Prefs {
    enum class TextFace : uint8_t { Inter, FiraCode, NotoSans };
    TextFace textFace = TextFace::Inter; // the panels' text font (applies at the next start); code is always Fira Code
    std::string theme = "kk"; // the look: a ui::themeId (kke/EditorUi.h); an unknown one shows as Kreative Kompas
    bool strict = false;        // warnings count as errors: the status bar goes red on any problem
    bool pauseOnError = false;  // a new error pauses the game, so it can be looked at
    float budgetMs = 1000.0f / 60.0f; // the frame time the status bar compares against (16.7 ms: 60 fps)
    bool showSideBar = true, showInspector = true, showPanel = true;
    bool sceneView = true;      // the game draws in its own view between the panels (false: the whole window, under them)
    int activity = 0;           // the side bar's view (EditorModule's Activity)
    // The scene view (phase 2): the grid on the ground, snapping while a
    // handle is dragged, and the steps it snaps to.
    bool grid = true, snap = false;
    float snapMove = 0.5f;   // metres
    float snapAngle = 15.0f; // degrees
    float snapScale = 0.1f;  // a tenth bigger or smaller per step
    float flySpeed = 6.0f;   // the free camera's metres a second

    std::string toJson() const;
    // Unknown keys are ignored and missing ones keep their defaults; false
    // (and the reason in `error`) when the text isn't a JSON object.
    static bool fromJson(const std::string& text, Prefs& out, std::string* error = nullptr);
};
// The file the preferences live in ("" when SDL has no settings folder).
std::filesystem::path prefsPath();
// Reads prefs.json; defaults when it is missing or broken (a broken file is logged).
Prefs loadPrefs();
bool savePrefs(const Prefs& prefs);

// One thing the editor can do, for the command palette (Ctrl+Shift+P), the
// menus and the shortcuts. Every command says what it does (tip).
struct Command {
    std::string id;       // "view.problems"
    std::string category; // "View", shown before the title in the palette
    std::string title;    // "Show Problems"
    std::string shortcut; // "Ctrl+Shift+M" (only shown: EditorModule handles the keys)
    ui::Icon icon;
    std::string tip;      // what it does, in a sentence
    std::function<void()> run;
    std::function<bool()> enabled; // empty: always
    ui::Colour tint = ui::Colour::Orange; // the icon's colour: its meaning (status, kind) where it has one
};

class Commands {
public:
    // Adds or replaces (same id) a command.
    void add(Command c);
    const Command* find(std::string_view id) const;
    bool isEnabled(const Command& c) const { return !c.enabled || c.enabled(); }
    // Runs it when it exists and is enabled.
    bool run(std::string_view id) const;
    // The commands whose "Category: Title" (or title) matches, best first,
    // then by name; with no query all of them in the order they were added.
    // Disabled ones are included (the palette shows them greyed).
    std::vector<const Command*> search(std::string_view query) const;
    const std::vector<Command>& all() const { return m_commands; }

private:
    std::vector<Command> m_commands;
};

// The scene tree in the side bar (the Godot look): a root named after the
// game, then one node per kind of thing with its rows under it. `row` is an
// index into the rows the tree was built from (-1 for the root and groups).
struct TreeNode {
    std::string label;
    int row = -1;
    int depth = 0;
    std::vector<int> children; // indices into the tree's nodes
};
struct TreeRow {
    std::string group; // "Lights": rows with the same group sit under one node
    std::string label;
    bool groupAlone = false; // a group of one that is shown as the row itself (the camera)
};
// Nodes in drawing order (a parent before its children). Node 0 is the root.
std::vector<TreeNode> buildTree(const std::string& rootName, const std::vector<TreeRow>& rows);

} // namespace kke::editor
