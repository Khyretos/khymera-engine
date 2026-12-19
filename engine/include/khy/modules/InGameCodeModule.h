#pragma once
// The in-game code editor (task 230, first version): edit a running game's Lua scripts from inside the game, with a keyboard,
// the mouse, a finger or a controller. A script list, a text editor with colours and line numbers, the on-screen keyboard
// (khy::VirtualInputModule) for typing without one, save to the project's own file (the scripts reload as they do for any edit
// on disk) and the problems of the open file shown on the lines they belong to. The game's node graphs (graphs/*.graph.json)
// are in the same list: A opens one in the node editor (khy::ui::GraphEditor) to read or change, X saves it and the game
// runs it again.
//
//   app.addModule<khy::UiModule>();
//   app.addModule<khy::VirtualInputModule>();            // optional: the keyboard for a controller or a finger
//   auto& code = app.addModule<khy::InGameCodeModule>();
//   code.show(true);                                       // or Lua: codeedit.show(true), codeedit.open("player.lua")
//
// Controller: D-pad moves (list or text), A opens a script / shows or hides the keyboard, B goes back, X saves, Y undoes,
// shoulders page up and down, Back closes. Keyboard: arrows, Home/End, PgUp/PgDn, Ctrl+S, Ctrl+Z, Ctrl+Y, Esc.
// In a graph the left stick is the pointer (A presses, hold to drag a wire), the right stick moves the view, the triggers
// zoom, Y shows everything, X saves, B goes back to the list.
// While it is open the game's own controls are off (the "game" context). Developer builds and shipped games alike: it only
// reads and writes the game's scripts folder. See docs/IN_GAME_CODE.md.
#include "khy/CodeBuffer.h"
#include "khy/Diagnostic.h"
#include "khy/Module.h"
#include "khy/NodeGraph.h"
#include "khy/PadPointer.h"
#include "khy/ui/Element.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class Application;
namespace ui {
class GraphEditor;
}

// The in-game Lua editor (see the top of this file).
class InGameCodeModule : public Module {
public:
    // "InGameCode".
    const char* name() const override { return "InGameCode"; }
    bool drawsOnGlTier() const override { return true; } // an RmlUi page and ImGui (task 205)
    // Made and ended where the graph editor is known (InGameCodeModule.cpp).
    InGameCodeModule();
    // The graph editor's page closes with it.
    ~InGameCodeModule() override;
    // UI and scripts (required); game shell, input and the on-screen keyboard when there.
    std::vector<ModuleDependency> dependencies() const override;
    // Hides the touch sticks and blocks the title and pause menus' keys while the editor is open.
    void init(Application& app) override;
    // Binds codeedit.* in Lua, repeats a held D-pad, checks the script a moment after typing stops, collects runtime errors, redraws.
    void frameStart(const UpdateContext& ctx) override;
    // While open: keys, typed text and controller buttons go to the editor.
    void onInput(const InputEvent& event) override;
    // Gives the game its controls back and closes the page.
    void shutdown() override;
    // The pad's pointer ring while a graph is open on a controller.
    void renderUi() override;
    // The ring is the players' UI (shipped games draw it too).
    bool playerUi() const override { return true; }

    // Opens or closes the editor over the game.
    void show(bool on);
    // Whether the editor is open.
    bool shown() const { return m_shown; }
    // Opens a script of the game (its file name in the scripts folder, "player.lua"); false when there is none.
    bool open(const std::string& file);
    // Opens a script by its path, wherever it is (no script folder needed); false when it cannot be read.
    bool openPath(const std::string& path);
    // Saves the open script to its file; false (and status() says why) when it can't.
    bool save();
    // Opens a node graph file (a .graph.json) in the node editor; false (and status() says why) when it can't be read.
    bool openGraphPath(const std::string& path);
    // True where there is text to type (an open file with the cursor in it, or a graph): the window asks for text input
    // only then, so the file list never opens the on-screen keyboard by itself on a pad press (G638).
    bool wantsTextInput() const;
    // G682: a pad button is the on-screen keyboard's, not the editor's, while that keyboard has the pad
    // (VirtualInputModule::padHasKeyboard): A typed the key and also toggled the keyboard shut here.
    static bool keyboardTakes(const InputEvent& e, bool keyboardHasPad);
    // Whether a graph is open (the list and the text wait behind it).
    bool graphOpen() const { return !m_graphFile.empty(); }
    // The open graph (empty when none).
    const NodeGraph& graph() const { return m_graph; }
    // Writes the open graph to its file (the game runs it again); false (and status() says why) when it can't.
    bool saveGraph();
    // Closes the graph and goes back to the list.
    void closeGraph();
    // The scripts and graphs the list shows (paths), and the open script ("" none).
    const std::vector<std::string>& files() const { return m_files; }
    // The open script's path ("" none).
    const std::string& openFile() const { return m_open; }
    // The buffer being edited (tests and tools type into it).
    CodeBuffer& buffer() { return m_buffer; }
    // The problems of the open script now: the checker's, then the runtime errors since the last save.
    std::vector<Diagnostic> problems() const;
    // One line about what just happened ("Saved player.lua", "3 problems").
    const std::string& status() const { return m_status; }

private:
    // A direction: in the list or the text.
    enum class Move : uint8_t { Up, Down, Left, Right };
    // Lists the .lua files of the scripts folder, sorted.
    void refreshFiles();
    // Loads the editor's page and its click handlers.
    void build();
    // Draws the list, the text and the problems when anything changed.
    void redraw();
    // Moves the list's selection, or the cursor in the text.
    void step(Move m);
    // A key: Ctrl+S/Z/Y, arrows, Home/End, PgUp/PgDn, Enter, Backspace, Esc.
    void pressKey(Key key, uint16_t mods);
    // A controller button (see the top of the file).
    void pressPad(PadButton button);
    // Runs the Lua checker on the buffer.
    void checkNow();
    // Picks up the log's errors for the open script since the last save, by line.
    void collectRuntime();
    // codeedit.show and codeedit.open for Lua (once the scripts' VM exists).
    void bindLua();
    // How many text rows fit on the screen (6..60).
    size_t visibleRows() const;
    // Turns the game's own controls (the "game" context) off, or back to how they were.
    void setGameInput(bool on);
    // A controller button while a graph is open: true when it was the graph's.
    bool graphPad(PadButton button, bool down);
    // Once a frame while a graph is open: the pad's pointer and view, the editor, its changes.
    void updateGraph(float dt);
    // Asks the window for text input only while there is text to type: the open file (not the list) or a graph (G638).
    void syncTextInput();

    Application* m_app = nullptr;
    ui::Document m_doc;
    bool m_shown = false, m_luaBound = false, m_listFocus = true, m_gameWasOn = true;
    bool m_textInput = false; // the window asks for text input now (syncTextInput)
    std::vector<std::string> m_files;
    size_t m_selected = 0;
    std::string m_open;
    CodeBuffer m_buffer;
    size_t m_top = 0;
    std::vector<Diagnostic> m_static;
    std::map<int, std::string> m_runtime; // line -> message, from the log since the save
    uint64_t m_saveSeq = 0;
    double m_watchRuntimeUntil = 0.0, m_clock = 0.0;
    std::string m_status;
    std::string m_pendingOpen; // open() asked before the first frame
    double m_nextRaise = 0.0;  // m_clock when the page is brought to the front again
    bool m_started = false;    // the first frame ran: the scripts and the pages exist
    unsigned m_drawnSerial = 0, m_seenSerial = 0;
    double m_lastChange = 0.0; // when the buffer last changed: the check runs a moment after typing stops
    bool m_statusChanged = true;
    // A D-pad direction held on a controller repeats.
    bool m_heldValid = false;
    // The open node graph: its file, the graph, the blocks it can use, the editor, and the pad's pointer over it.
    std::string m_graphFile;
    NodeGraph m_graph;
    std::shared_ptr<NodeLibrary> m_library;
    std::unique_ptr<ui::GraphEditor> m_graphEditor;
    bool m_graphDirty = false;
    PadPointer m_pointer;
    glm::vec2 m_rightStick{ 0.0f };
    float m_zoomIn = 0.0f, m_zoomOut = 0.0f;
    bool m_pointerDown = false, m_padUsed = false;
    Move m_held = Move::Up;
    double m_heldFor = 0.0, m_nextRepeat = 0.0;
};

} // namespace khy
