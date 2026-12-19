#pragma once

#include <memory>
#include <string>
#include <vector>

namespace khy {

class Application;
class ScriptVM;
struct GameManifest;

// Panels a project adds to the editor (G497, docs/EDITOR.md "Game panels"). The editor's own panels stay general; a
// panel that belongs to one kind of game comes from the game itself, so the engine needs no rebuild for it:
//  - from the game's C++ (its module, a hot module): a class deriving from EditorPanel, given to registerEditorPanel() in
//    the module's init() and taken back with unregisterEditorPanel() in its shutdown() (a hot module's code goes away);
//  - from its Lua: editor.panel{id=, title=, tip=, settings=, notes=, buttons=} (ScriptPanels below), which lists the
//    game settings (tune.*) under one key and buttons that run hook "EditorPanel"(id, button);
//  - a few of the editor's own panels that only one kind of game uses (Weapon Styles) show only in a project whose
//    game.json lists them: "editorPanels": ["weaponStyles"] (optInEditorPanels(); the editor's Game settings ticks them).
// Each game panel is a window in the scene views, opened from View > Game Panels; it is kept open or closed in prefs.

// A panel from a game's C++. draw() runs inside its window each frame it is open: gui:: and ui:: calls (khy/Gui.h,
// khy/EditorUi.h). An exception it throws is caught and shown in the window instead.
class EditorPanel {
public:
    virtual ~EditorPanel() = default;
    virtual std::string id() const = 0;             // unique in the program ("weaponArts"): the window's and prefs' key
    virtual std::string title() const = 0;          // its window's title ("Weapon arts")
    virtual std::string tip() const { return {}; }  // one line on what it is for (View > Game Panels)
    virtual void draw(Application& app) = 0;        // its rows, each frame its window is open
};

// Adds a panel (one with the same id is replaced); false for none or an empty id.
bool registerEditorPanel(std::unique_ptr<EditorPanel> panel);
// Takes it away again; false when there was none with that id.
bool unregisterEditorPanel(const std::string& id);
// Every registered panel, in the order they came.
std::vector<EditorPanel*> editorPanels();

// A panel a script declared with editor.panel{...}.
struct ScriptPanel {
    std::string id;                   // unique among the game's panels
    std::string title;                // its window's title (the id when it has none)
    std::string tip;                  // one line on what it is for
    std::string settings;             // the tune.* settings it shows: keys that are this or start with this and "."
    std::vector<std::string> notes;   // lines of text at its top
    std::vector<std::string> buttons; // each runs hook "EditorPanel"(id, button) when pressed
    std::string source;               // the script that declared it
};

// The panels the game's scripts declared (ScriptModule keeps them).
struct ScriptPanels {
    std::vector<ScriptPanel> list; // in the order declared
    // Adds `p`, or replaces the one with its id; false for an empty id.
    bool declare(ScriptPanel p);
    bool remove(const std::string& id); // false when there was none
    const ScriptPanel* find(const std::string& id) const; // the one with that id, or nullptr
};

// Whether the tune setting `key` belongs on a panel whose `settings` is `prefix` (the key itself, or under it with ".").
// An empty prefix takes none.
bool tuneKeyInPanel(const std::string& key, const std::string& prefix);

// The editor's own panels that only one kind of game uses: shown only when game.json "editorPanels" lists `name`.
struct OptInPanel {
    const char* name;  // what game.json lists ("weaponStyles")
    const char* title; // what the editor calls it ("Weapon Styles")
    const char* what;  // one line on which games want it
};
const std::vector<OptInPanel>& optInEditorPanels(); // every one of them, by name
// Whether `manifest` lists `name` in "editorPanels".
bool editorPanelListed(const GameManifest& manifest, const std::string& name);

#if KHY_ENABLE_LUA
// Binds editor.panel(t) and editor.removePanel(id) on `vm` over `panels`, which must outlive it.
void bindEditorPanels(ScriptVM& vm, ScriptPanels& panels);
#endif

} // namespace khy
