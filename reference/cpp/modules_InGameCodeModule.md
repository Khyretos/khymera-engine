# khy/modules/InGameCodeModule.h

The in-game code editor (task 230, first version): edit a running game's Lua scripts from inside the game, with a keyboard, the mouse, a finger or a controller. A script list, a text editor with colours and line numbers, the on-screen keyboard (khy::VirtualInputModule) for typing without one, save to the project's own file (the scripts reload as they do for any edit on disk) and the problems of the open file shown on the lines they belong to. The game's node graphs (graphs/*.graph.json) are in the same list: A opens one in the node editor (khy::ui::GraphEditor) to read or change, X saves it and the game runs it again.

- `class InGameCodeModule : public Module`: The in-game Lua editor (see the top of this file).
- `void show(bool on)`: Opens or closes the editor over the game.
- `bool shown() const`: Whether the editor is open.
- `bool open(const std::string& file)`: Opens a script of the game (its file name in the scripts folder, "player.lua"); false when there is none.
- `bool openPath(const std::string& path)`: Opens a script by its path, wherever it is (no script folder needed); false when it cannot be read.
- `bool save()`: Saves the open script to its file; false (and status() says why) when it can't.
- `bool openGraphPath(const std::string& path)`: Opens a node graph file (a .graph.json) in the node editor; false (and status() says why) when it can't be read.
- `bool wantsTextInput() const`: True where there is text to type (an open file with the cursor in it, or a graph): the window asks for text input only then, so the file list never opens the on-screen keyboard by itself on a pad press (G638).
- `static bool keyboardTakes(const InputEvent& e, bool keyboardHasPad)`: G682: a pad button is the on-screen keyboard's, not the editor's, while that keyboard has the pad (VirtualInputModule::padHasKeyboard): A typed the key and also toggled the keyboard shut here.
- `bool graphOpen() const`: Whether a graph is open (the list and the text wait behind it).
- `const NodeGraph& graph() const`: The open graph (empty when none).
- `bool saveGraph()`: Writes the open graph to its file (the game runs it again); false (and status() says why) when it can't.
- `void closeGraph()`: Closes the graph and goes back to the list.
- `const std::vector<std::string>& files() const`: The scripts and graphs the list shows (paths), and the open script ("" none).
- `const std::string& openFile() const`: The open script's path ("" none).
- `CodeBuffer& buffer()`: The buffer being edited (tests and tools type into it).
- `std::vector<Diagnostic> problems() const`: The problems of the open script now: the checker's, then the runtime errors since the last save.
- `const std::string& status() const`: One line about what just happened ("Saved player.lua", "3 problems").
