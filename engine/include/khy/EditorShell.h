#pragma once
// Credit: idea only (no code taken): the editor's look and layout follow Godot Engine's editor (https://godotengine.org, MIT): scene tree, inspector sections, project list.

#include "khy/EditorUi.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The editor's shell (phase 1, docs/EDITOR.md "The shell"): the parts of the
// VS Code-style layout that are plain logic, kept apart from ImGui so tests
// can check them. EditorModule draws them.
namespace khy::editor {

// How well `query` matches `text` the way a command palette matches: every
// character of the query, in order, ignoring case. Matches at the start, at
// the start of a word and in a row score higher. -1: no match. An empty
// query matches everything with 0.
int fuzzyScore(std::string_view query, std::string_view text);

// The Camera settings' limits (G1018): the view distance in metres (the standard one: Kees 21 Dec, "900 or 1000 to make it
// a round number"), the mouse's turn and a wheel notch's share of the distance, and the glide in seconds.
inline constexpr float kMinViewDistance = 50.0f, kMaxViewDistance = 40000.0f, kStandardViewDistance = 1000.0f;
inline constexpr float kMinLookSpeed = 0.1f, kMaxLookSpeed = 5.0f;
inline constexpr float kMinZoomStep = 0.02f, kMaxZoomStep = 0.5f;
inline constexpr float kMaxGlide = 1.0f;
// The editor's own settings, kept in the user's settings folder
// (KreativeKompas/editor/prefs.json), so every game shares them.
struct Prefs {
    enum class TextFace : uint8_t { Inter, FiraCode, NotoSans };
    TextFace textFace = TextFace::Inter; // the panels' text font (applies at the next start); code is always Fira Code
    std::string theme = "khymera"; // the look: a ui::themeId (khy/EditorUi.h); an unknown one shows as Khymera
    // Settings saved before Khymera became the default (2026-11-29) say "kk" because it was the default then, not
    // because it was picked: such a file is read as Khymera once. themeSet marks a theme picked since.
    bool themeSet = false;
    std::string iconTheme = "mono"; // ui::iconThemeId: "mono" (every icon white, the default) or "colour"
    // Icon colours of your own, "#RRGGBB": "mono" is Monochrome's colour, a theme colour's name ("Orange", "Cyan",
    // ui::colourName) recolours those icons in Colourful. {"mono": "#E8E0FF", "Orange": "#FFB000"}
    std::map<std::string, std::string> iconColours;
    // Which panels were open when the editor last closed (their window id, "###Lighting": open or not), so the
    // workspace comes back as it was left. A panel not listed opens as it does by default.
    std::map<std::string, bool> panels;
    float textZoom = 1.0f;            // ui::setTextZoom: text and spacing size, 0.8 to 2
    float codeZoom = 1.0f;            // the Code view's text only, 0.5 to 3 (G546: Ctrl+= there zooms the code, not the editor)
    std::string density = "normal";   // ui::densityId: "normal" or "compact" (docs/editor-ui-guidelines.md rule 9)
    bool strict = false;        // warnings count as errors: the status bar goes red on any problem
    bool pauseOnError = false;  // a new error pauses the game, so it can be looked at
    bool muteGame = false;      // the status bar's Sound off: the game is silent in the editor (G550); F5 play is heard
    float budgetMs = 1000.0f / 60.0f; // the frame time the status bar compares against (16.7 ms: 60 fps)
    bool showSideBar = true, showInspector = true, showPanel = true;
    bool showProject = true; // the Project panel: the game's folder, under the side bar
    bool showAssistant = true; // the AI assistant, at the lower right under the inspector
    std::string assistantModel;     // the model picked in the Assistant panel ("": the config's first)
    bool assistantPing = true;      // a soft ping when the assistant answers or asks (G138)
    int assistantSteps = 0;         // requests one assistant task may make; 0 = no limit
    int assistantSpendCap = 0;      // dollars one task may cost before it stops; 0 = no cap
    std::string assistantMic;       // the microphone the assistant listens with, by name; empty: the system's default (G146)
    std::string assistantOff;       // the pills switched off, comma separated: engine, manual, skills, MCP server names
    bool playRestarts = true;       // Play (F5) after a run starts the game over (scripts reloaded), not where it was paused (Kees 2026-12-09)
    bool playFromTitle = true;      // Play (F5) starts at the game's title menu, as a player starts it; false: straight into the scene as it is now
    bool seeThroughInEditor = false; // the game's see-through walls in the editor's free camera too
    bool sceneView = true;      // the game draws in its own view between the panels (false: the whole window, under them)
    int activity = 0;           // the side bar's view (EditorModule's Activity)
    // The scene view (phase 2): the grid on the ground, snapping while a
    // handle is dragged, and the steps it snaps to.
    bool grid = true, snap = false;
    int colourNotation = 0;     // how colour numbers read in every colour field: 0 = 0-1, 1 = 0-255, 2 = hex (ui::colourEdit3)
    bool showMarkers = true; // effects and sounds drawn as markers in the scene view (task 158)
    bool showOutlines = true; // the picked and hovered things' boxes and the picked copy's collider lines (Kees 2026-11-29: hide them while posing)
    bool showColliders = false; // every physics box near the camera drawn as lines, invisible walls in magenta (G930)
    // The scene view split in four: the game's view and top, front and side plans (task 158-4). For this run only:
    // not kept in prefs.json, so the editor always opens on the plain Scene view (a saved one surprised, 2026-11-22).
    bool blueprint = false;
    float stageToolShare = 0.6f; // the Animation and Assets views' middle: the tool's share of the width, the stage (the game) has the rest
    float labelColumn = 8.0f; // the Inspector's names column, in letter heights (drag the line between names and values)
    bool surfaceSnap = true; // things placed or dropped land on the surface under them (task 158-4)
    bool cornerSnap = false; // a model moved with the handles puts its nearest box corner on another model's (row 16: kit pieces click together)
    float snapMove = 0.5f;   // metres
    float snapAngle = 15.0f; // degrees
    float snapScale = 0.1f;  // a tenth bigger or smaller per step
    float flySpeed = 6.0f;   // the free camera's metres a second
    // G1018 (Kees 21 Dec 13:02Z: the editor's own navigation, set in the scene toolbar's Camera settings, kept per user and
    // the same on any computer; the game's camera keeps its own range):
    float viewDistance = kStandardViewDistance; // how far the free camera draws, metres (FlyCamera::farPlane: what it looks at is always in)
    float lookSpeed = 1.0f;       // how fast the mouse turns the free camera, times the standard
    float zoomStep = 0.15f;       // how far one wheel notch zooms: this share of the distance to what the view looks at
    float glide = 0.0f;           // seconds the free camera takes to get up to speed, stop and finish a zoom (0: snappy)
    // The panels' sizes as shares of the window (task 150), so they grow and
    // shrink with it instead of keeping their pixels: the side bar's and the
    // inspector's of the width, the bottom panel's of the height. Dragging a
    // panel's edge changes them; fitPanels keeps them within limits.
    float panelLeft = 0.2f, panelRight = 0.24f, panelBottom = 0.3f;

    // The settings as JSON.
    std::string toJson() const;
    // Unknown keys are ignored and missing ones keep their defaults; false
    // (and the reason in `error`) when the text isn't a JSON object.
    [[nodiscard]] static bool fromJson(const std::string& text, Prefs& out, std::string* error = nullptr);
};
// How wide the side bar and the inspector are, and how tall the bottom panel
// is, in a dock space `width` x `height` pixels big (task 150). The game view
// in the middle keeps at least kGameMinShare of the width: the side panels
// share what is left, in proportion, and never get narrower than
// kPanelMinFonts font sizes (the inspector kInspectorMinFonts). When both can't have that, the inspector goes in
// as a tab next to the scene tree (`tabbed`), which holds until there is room
// for both again with a margin (so a window at the edge doesn't flip back and
// forth). A side that isn't shown (`hasLeft`/`hasRight` false) gets 0.
inline constexpr float kGameMinShare = 0.5f;
inline constexpr float kPanelMaxShare = 0.35f;  // one side panel, of the width
inline constexpr float kPanelMinFonts = 15.0f;  // a side panel's narrowest, in font sizes: its four tabs fit
// The inspector's narrowest (G935, 1080p): its names column (8 font sizes) and a row of three numbers (x, y, z) that read
// whole. An old layout's 5% share made it 255 px at 1920 x 1080, where "-12.34" no longer fits a field.
inline constexpr float kInspectorMinFonts = 21.0f;
inline constexpr float kProjectShare = 0.4f;   // the Project panel's part of the left column, under the scene tree
inline constexpr float kAssistantShare = 0.45f; // the assistant's part of the right column, under the inspector
inline constexpr float kBottomMinFonts = 6.0f;  // the bottom panel's lowest
inline constexpr float kBottomMaxShare = 0.6f;  // of the height
// How the panels fit the window: the sizes of each side.
struct PanelFit {
    float left = 0.0f, right = 0.0f, bottom = 0.0f;
    bool tabbed = false; // the inspector sits in the side bar's place, as a tab
};
// G927 (shadow desktop on c53eef97d): a dock space this small (a window squeezed or minimised for a moment: it read
// 32 x 36) is no window to lay panels out for. The editor neither fits nor tabs the panels for it, nor takes their
// shares from it, nor saves the layout; it fits them again once the window is back.
inline constexpr float kLayoutMinWidthFonts = 30.0f, kLayoutMinHeightFonts = 20.0f;
// Whether a dock space of width x height is smaller than kLayoutMinWidthFonts x kLayoutMinHeightFonts font sizes.
bool tooSmallToLayOut(float width, float height, float fontSize);
// Works out how to fit the panels in the window.
PanelFit fitPanels(float shareLeft, float shareRight, float shareBottom, float width, float height, float fontSize, bool hasLeft, bool hasRight,
                   bool wasTabbed);
// G935 (Kees 19 Dec: a generic 1920 x 1080 monitor must be fully supported): where each panel of the default layout
// (EditorModule::defaultLayout) lands in a dock space `width` x `height`, with the panels fitted as fitPanels fits them
// from the shares in `prefs` (an old layout's shares come in through them too: Prefs keeps them between 5% and 60%).
struct PanelRoom {
    std::string panel;          // "Scene tree", "Project", "Inspector", "Assistant", "Bottom panel", "Scene view"
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
// The default layout's rooms (both side panels shown, the inspector tabbed beside the scene tree when narrow).
std::vector<PanelRoom> defaultLayoutRooms(const Prefs& prefs, float width, float height, float fontSize, bool wasTabbed = false);
// What a panel needs to stay readable, in font sizes (its rows, its fields, its toolbar).
struct PanelNeed {
    const char* panel;
    float widthFonts, heightFonts;
};
// The default layout's panels and what each needs.
std::span<const PanelNeed> panelNeeds();
// The rooms smaller than their panel needs at `fontSize`: "Inspector 255 x 560 px, needs 357 x 306", one line each.
// Empty when every panel reads. tests/test_editor_shell.cpp holds every default layout to it at 1920 x 1080.
std::vector<std::string> unreadablePanels(const std::vector<PanelRoom>& rooms, float fontSize);
// A window that counts as a panel shown this frame for the lost-panels watch (G284): drawn, not hidden, not a dock's own
// host, not in the left column (the side bar and the Project panel stayed when the rest went black), not ImGui's fallback
// "Debug##" window, and bigger than 4 by 2 font sizes.
inline bool panelShown(bool active, bool hidden, bool dockHost, bool leftColumn, bool fallback, float width, float height, float fontSize) {
    return active && !hidden && !dockHost && !leftColumn && !fallback && width > fontSize * 4.0f && height > fontSize * 2.0f;
}
// Frames in a row with no panel shown before the watch logs (two seconds at 60 fps).
inline constexpr int kLostPanelFrames = 120;

// G706 + G908 round 1 (Windows a5bb6ba30: the showcase's panel and the destruction demo's settings still floated over the
// scene tree, and no log said why): what the editor's panel sweep (EditorModule::renderUi) does with one window this
// frame. A panel counts as placed once it has been a tab of the layout, not the first frame it was looked at: one that
// comes out again with no person dragging it (its own code placing it, or ImGui letting it go) is put back.
struct PanelLook {
    bool panel = true;        // a game's, demo's or module's panel (false: a popup, a tooltip, a child, one of the editor's own)
    bool shown = false;       // drawn this frame or the last
    bool inLayout = false;    // a tab in a dock of the editor's layout
    bool inMiddle = false;    // that dock is the game's own place (the Scene view's), where only the middle's tools go
    bool placed = false;      // it has been a tab of the layout this run
    bool personHolds = false; // a mouse button is down: a person may be dragging it (a tab pulled out of its dock)
    bool bottomReady = false; // the bottom panel is up: Problems' (or Output's) dock, a whole dock of the layout
    int putBacks = 0;         // times the sweep docked it this run (the first time too)
};
// What the panel sweep does with one window this frame (panelSweepStep's answer).
enum class PanelStep {
    Ignore,    // not a panel: left alone for the rest of the run
    Wait,      // not shown, no bottom panel yet, or a person is dragging: looked at again next frame
    Home,      // a tab of the layout: noted as placed
    Dock,      // a tab in the bottom panel (it floated, or sat in the game's own place)
    DockAgain, // a placed panel that came out with no person dragging it: back in the bottom panel
    LetGo,     // pulled out by a person, or it kept coming out: left where it is for the rest of the run
};
// How many times the sweep docks one panel in a run: one whose own code (or another part of the editor) keeps moving it
// stops being fought over, so it never flickers between two places.
inline constexpr int kPanelPutBacks = 3;
// The sweep's step for one window from what it looks like this frame (G706 + G908 r1).
inline PanelStep panelSweepStep(const PanelLook& p) {
    if (!p.panel) return PanelStep::Ignore;
    if (p.inLayout && (!p.inMiddle || p.placed)) return PanelStep::Home; // beside the Scene view on purpose once placed
    if (p.putBacks >= kPanelPutBacks) return PanelStep::LetGo;
    if (p.placed && !p.inLayout && p.personHolds) return PanelStep::LetGo;
    if (!p.shown || !p.bottomReady || p.personHolds) return PanelStep::Wait;
    return p.placed ? PanelStep::DockAgain : PanelStep::Dock;
}
// G706 + G908 round 2 (Windows 0520: Problems and Output floated on a clean layout, so every panel waited for a bottom
// panel for good): whether the sweep makes the bottom panel itself this frame. A panel in sight has waited for one
// `waitedFrames` frames in a row (2 are enough), the layout has a middle to put it under, and fewer than kPanelPutBacks
// were made this run (something that keeps removing it is not fought over).
inline bool makeBottomPanelNow(bool panelWaiting, bool hasMiddle, int madeThisRun, int waitedFrames) {
    return panelWaiting && hasMiddle && madeThisRun < kPanelPutBacks && waitedFrames >= 2;
}
// Why the sweep left a panel where it is this frame, for the log (G706 r1: the Windows run had nothing to go on).
inline const char* panelWaitWhy(const PanelLook& p) {
    if (!p.shown) return "not drawn";
    if (!p.bottomReady) return "no bottom panel yet (Problems and Output are not docked in the layout)";
    if (p.personHolds) return "a mouse button is down";
    return "";
}

// The share a panel `pixels` wide (or tall) has of `total`, as kept in Prefs
// (between 0.05 and 0.6; 0 when there is no total).
float panelShare(float pixels, float total);

// The file the preferences live in ("" when SDL has no settings folder).
std::filesystem::path prefsPath();
// Where the panel layout is kept: layout.ini in this user's settings folder `userFolder` (not imgui.ini next to the
// program, which an install may not let anyone write and every user of the PC shared). The first time, a layout the
// program folder has (`programLayout`, an older run's imgui.ini) is copied there to start from. "" with no folder.
std::filesystem::path layoutPath(const std::filesystem::path& userFolder, const std::filesystem::path& programLayout);

// What one F2 press means: true renames the picked thing (the editor is open, the Scene tree or the Inspector has the
// keyboard and something is picked), false shows or hides the editor (Play/Stop). One meaning per press.
bool f2Renames(bool editorOpen, bool panelHasKeyboard, bool somethingPicked);
// A model's name in the Scene tree when nothing named it, from its file or key (G708, row 158 audit: internal keys showed
// as names): the file's name ("UAL1_Standard.fbx"); a generated asset "khy:grass:0.4:..." -> "Grass (generated)"; a
// variant "ual#0.95,0.72,0.25" -> "ual (variant)"; a number only (a mesh made in code) or nothing -> "Model (made in code)".
std::string modelRowName(const std::string& modelPath);
// Reads prefs.json; defaults when it is missing or broken (a broken file is logged).
Prefs loadPrefs();
bool savePrefs(const Prefs& prefs);
// Prefs::iconColours as icon overrides; each entry that isn't a theme colour's name or a "#RRGGBB" colour is
// skipped and named in `problems`.
ui::IconOverrides iconOverridesFrom(const Prefs& prefs, std::vector<std::string>* problems = nullptr);

// One thing the editor can do, for the command palette (Ctrl+Shift+P), the
// menus and the shortcuts. Every command says what it does (tip).
struct Command {
    std::string id;       // "view.problems"
    std::string category; // "View", shown before the title in the palette
    std::string title;    // "Show Problems"
    std::string shortcut; // "Ctrl+Shift+M" (only shown: EditorModule handles the keys)
    ui::Icon icon;
    std::string tip;      // what it does, in a sentence
    // What the command does.
    std::function<void()> run;
    std::function<bool()> enabled; // empty: always
    ui::Colour tint = ui::Colour::Orange; // the icon's colour: its meaning (status, kind) where it has one
};

// The commands the editor can run, and their search.
class Commands {
// Adds or replaces a command.
public:
    // Adds or replaces (same id) a command.
    void add(Command c);
    // A command by id, or null.
    const Command* find(std::string_view id) const;
    // True when the command can run now.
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
    bool folder = false;       // a folder inside a kind's group (TreeRow::folder)
};
// One row of a tree: its group and label.
struct TreeRow {
    std::string group; // "Lights": rows with the same group sit under one node
    std::string label;
    bool groupAlone = false; // a group of one that is shown as the row itself (the camera)
    // A folder inside the group, "" for none: "Trees", or nested with
    // slashes ("Town/Shop 3"). Folders sit where their first row would.
    std::string folder;
    // Another row of the same group this one hangs under (E10, Godot's node nesting), -1 for none. It then sits under
    // that row, at any depth, whatever its folder; a parent that is missing or would make a loop leaves it in its group.
    int parentRow = -1;
};
// Nodes in drawing order (a parent before its children). Node 0 is the root.
std::vector<TreeNode> buildTree(const std::string& rootName, const std::vector<TreeRow>& rows);

// The game folder's files as the Project panel (the Files side bar, beside the Code view) lists them: each folder read
// once, then kept, and read again when it may have changed. Two ways in (G98: a script made with + Add component >
// Script waited for Refresh): the editor wrote files (forget), or a folder's time on disk moved (look: a file made or
// removed in another program, git).
class FolderList {
public:
    struct Row { // one file or folder of the list
        std::string name, path; // "game.lua", and the whole path
        bool folder = false;
        uintmax_t bytes = 0;
    };
    // The folder's rows, folders first, then by name ignoring case; hidden ones (".khy") are left out.
    const std::vector<Row>& rows(const std::string& dir);
    // The editor wrote files: every folder is read again when next shown.
    void forget();
    // Folders whose time on disk or whose names changed since they were read are read again when next shown; true when
    // any was.
    bool look();
    // How many folders are kept in memory.
    size_t kept() const { return m_rows.size(); }

private:
    bool sameNames(const std::string& dir) const; // the folder still holds the names its kept rows show
    std::map<std::string, std::vector<Row>> m_rows;
    std::map<std::string, std::filesystem::file_time_type> m_times;
};

// G100: Delete in the Files list. The file is not destroyed: it moves to <project>/.khy/trash/<stamp>/<its path in the
// project>, so Undo (or the person, by hand) puts it back. A folder goes whole, with everything in it (tester 19 Dec: a
// folder's menu had no Delete). Answers where it went, or "" and why (outside the project, not there, the game's own
// folder, the editor's .khy).
std::filesystem::path moveToTrash(const std::filesystem::path& project, const std::filesystem::path& file, const std::string& stamp,
                                  std::string* why = nullptr);
// Puts a file (or folder) moveToTrash moved back at `file`; false and why when something else is there now or the copy is gone.
bool restoreFromTrash(const std::filesystem::path& trashed, const std::filesystem::path& file, std::string* why = nullptr);
// A name for a new file in `folder` that no file there has: `stem`, or when <stem><ending> is there stem_2, stem_3... ("noon_2"
// counts on to "noon_3"). `another`: never the stem itself, for a copy of it.
std::string freeStem(const std::filesystem::path& folder, const std::string& stem, const std::string& ending, bool another = false);

// Rename in the Files list, and its undo and redo: the file (or folder) with its .meta note. False and why when something
// has the new name already: nothing is ever moved over another file (R49).
bool moveWithNote(const std::filesystem::path& from, const std::filesystem::path& to, std::string* why = nullptr);
// Where `path` is after `from` was renamed to `to`: the same place under `to` when it was `from` or inside it, else `path`.
std::string movedPath(const std::string& path, const std::filesystem::path& from, const std::filesystem::path& to);

} // namespace khy::editor
