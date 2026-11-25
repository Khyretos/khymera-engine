#pragma once
// The in-game code editor (task 230, first version): edit a running game's Lua scripts from inside the game, with a keyboard,
// the mouse, a finger or a controller. A script list, a text editor with colours and line numbers, the on-screen keyboard
// (kke::VirtualInputModule) for typing without one, save to the project's own file (the scripts reload as they do for any edit
// on disk) and the problems of the open file shown on the lines they belong to. Nodes are not in this version.
//
//   app.addModule<kke::UiModule>();
//   app.addModule<kke::VirtualInputModule>();            // optional: the keyboard for a controller or a finger
//   auto& code = app.addModule<kke::InGameCodeModule>();
//   code.show(true);                                       // or Lua: codeedit.show(true), codeedit.open("player.lua")
//
// Controller: D-pad moves (list or text), A opens a script / shows or hides the keyboard, B goes back, X saves, Y undoes,
// shoulders page up and down, Back closes. Keyboard: arrows, Home/End, PgUp/PgDn, Ctrl+S, Ctrl+Z, Ctrl+Y, Esc.
// While it is open the game's own controls are off (the "game" context). Developer builds and shipped games alike: it only
// reads and writes the game's scripts folder. See docs/IN_GAME_CODE.md.
#include "kke/CodeBuffer.h"
#include "kke/Diagnostic.h"
#include "kke/Module.h"
#include "kke/ui/Element.h"

#include <map>
#include <string>
#include <vector>

namespace kke {

class Application;

// The in-game Lua editor (see the top of this file).
class InGameCodeModule : public Module {
public:
    const char* name() const override { return "InGameCode"; }
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void onInput(const InputEvent& event) override;
    void shutdown() override;

    // Opens or closes the editor over the game.
    void show(bool on);
    bool shown() const { return m_shown; }
    // Opens a script of the game (its file name in the scripts folder, "player.lua"); false when there is none.
    bool open(const std::string& file);
    // Saves the open script to its file; false (and status() says why) when it can't.
    bool save();
    // The scripts the list shows (paths), and the open one ("" none).
    const std::vector<std::string>& files() const { return m_files; }
    const std::string& openFile() const { return m_open; }
    // The buffer being edited (tests and tools type into it).
    CodeBuffer& buffer() { return m_buffer; }
    // The problems of the open script now: the checker's, then the runtime errors since the last save.
    std::vector<Diagnostic> problems() const;
    // One line about what just happened ("Saved player.lua", "3 problems").
    const std::string& status() const { return m_status; }

private:
    enum class Move : uint8_t { Up, Down, Left, Right };
    void refreshFiles();
    void build();
    void redraw();
    void step(Move m);
    void pressKey(Key key, uint16_t mods);
    void pressPad(PadButton button);
    void checkNow();
    void collectRuntime();
    void bindLua();
    size_t visibleRows() const;
    void setGameInput(bool on);

    Application* m_app = nullptr;
    ui::Document m_doc;
    bool m_shown = false, m_luaBound = false, m_listFocus = true, m_gameWasOn = true;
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
    Move m_held = Move::Up;
    double m_heldFor = 0.0, m_nextRepeat = 0.0;
};

} // namespace kke
