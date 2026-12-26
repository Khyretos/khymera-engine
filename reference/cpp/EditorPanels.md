# khy/EditorPanels.h

Panels a project adds to the editor (G497, docs/EDITOR.md "Game panels"). The editor's own panels stay general; a panel that belongs to one kind of game comes from the game itself, so the engine needs no rebuild for it: from the game's C++ (its module, a hot module): a class deriving from EditorPanel, given to registerEditorPanel() in the module's init() and taken back with unregisterEditorPanel() in its shutdown() (a hot module's code goes away); from its Lua: editor.panel{id=, title=, tip=, settings=, notes=, buttons=} (ScriptPanels below), which lists the game settings (tune.*) under one key and buttons that run hook "EditorPanel"(id, button); a few of the editor's own panels that only one kind of game uses (Weapon Styles) show only in a project whose game.json lists them: "editorPanels": ["weaponStyles"] (optInEditorPanels(); the editor's Game settings ticks them). Each game panel is a window in the scene views, opened from View > Game Panels; it is kept open or closed in prefs.

- `class EditorPanel`: A panel from a game's C++. draw() runs inside its window each frame it is open: gui:: and ui:: calls (khy/Gui.h, khy/EditorUi.h). An exception it throws is caught and shown in the window instead.
- `virtual std::string id() const = 0`: unique in the program ("weaponArts"): the window's and prefs' key
- `virtual std::string title() const = 0`: its window's title ("Weapon arts")
- `virtual std::string tip() const`: one line on what it is for (View > Game Panels)
- `virtual void draw(Application& app) = 0`: its rows, each frame its window is open
- `bool registerEditorPanel(std::unique_ptr<EditorPanel> panel)`: Adds a panel (one with the same id is replaced); false for none or an empty id.
- `bool unregisterEditorPanel(const std::string& id)`: Takes it away again; false when there was none with that id.
- `std::vector<EditorPanel*> editorPanels()`: Every registered panel, in the order they came.
- `struct ScriptPanel`: A panel a script declared with editor.panel{...}.
- `struct ScriptPanels`: The panels the game's scripts declared (ScriptModule keeps them).
- `bool declare(ScriptPanel p)`: Adds `p`, or replaces the one with its id; false for an empty id.
- `bool remove(const std::string& id)`: false when there was none
- `const ScriptPanel* find(const std::string& id) const`: the one with that id, or nullptr
- `bool tuneKeyInPanel(const std::string& key, const std::string& prefix)`: Whether the tune setting `key` belongs on a panel whose `settings` is `prefix` (the key itself, or under it with "."). An empty prefix takes none.
- `struct OptInPanel`: The editor's own panels that only one kind of game uses: shown only when game.json "editorPanels" lists `name`.
- `const std::vector<OptInPanel>& optInEditorPanels()`: every one of them, by name
- `bool editorPanelListed(const GameManifest& manifest, const std::string& name)`: Whether `manifest` lists `name` in "editorPanels".
- `void bindEditorPanels(ScriptVM& vm, ScriptPanels& panels)`: Binds editor.panel(t) and editor.removePanel(id) on `vm` over `panels`, which must outlive it.
