#pragma once
// Virtual input for games (task 231): an on-screen keyboard and a switch for the on-screen controller, as one module.
//
//   app.addModule<khy::InputModule>("input.json");
//   app.addModule<khy::UiModule>();
//   auto& virt = app.addModule<khy::VirtualInputModule>();
//   virt.showKeyboard(true);     // a keyboard along the bottom; touch, mouse and Lua all press its keys
//   virt.showPad(true);          // the touch controls (stick, buttons, look drag) even with a keyboard and mouse
//
// The keys go out as real key events (Window::injectKey, injectText): a game reading W held, a text field typing, shortcuts with
// Ctrl all work with no change. Lua: vkeyboard.show([on]), toggle(), shown(), layer([name]), tap(key[, text]), type(text);
// vpad.show([on]), vpad.shown(). The logic and what a key does are khy/VirtualKeyboard.h (docs/VIRTUAL_INPUT.md).
#include "khy/Module.h"
#include "khy/VirtualKeyboard.h"
#include "khy/ui/Element.h"

#include <string>
#include <vector>

namespace khy {

class Application;
class InputModule;
class UiModule;

// The on-screen keyboard and the switch for the on-screen controller (see the top of this file).
class VirtualInputModule : public Module {
public:
    const char* name() const override { return "VirtualInput"; } // in logs and the module list
    bool drawsOnGlTier() const override { return true; } // the keyboard is an RmlUi page (task 205, G872)
    std::vector<ModuleDependency> dependencies() const override; // UiModule, InputModule, ScriptModule (all optional)
    void init(Application& app) override;                 // the keyboard types through Window::inject*
    void frameStart(const UpdateContext& ctx) override;    // Lua bindings, key timing, pad typing, auto show, redraw
    void onInput(const InputEvent& event) override;        // presses on the keys; which device was used last
    void shutdown() override;                              // lets go of held keys, closes the page

    // Shows or hides the keyboard along the bottom of the screen.
    void showKeyboard(bool on);
    bool keyboardShown() const { return m_shown; } // the keyboard is shown
    // Draws the keyboard over the other pages again (a page that opened later covers it).
    void raise();
    // Its height as a share of the window (default 0.4), kept 0.2 to 0.7.
    void setKeyboardHeight(float share);
    // Opens the keyboard when a text field takes the keyboard and closes it when it lets go (off by default; for touch games).
    void setAutoShow(bool on) { m_auto = on; }
    // The touch controls on a computer with a keyboard and mouse: forces the touch style (on) or lets it follow the device (off).
    void showPad(bool on);
    bool padShown() const { return m_pad; } // showPad(true) is in force
    // Takes the switches from the game's game.json: "virtualInput": {"keyboard": false, "pad": false, "autoShow": false,
    // "height": 0.4}. `gameFolder` as for currentProjectManifest (KHY_PROJECT_DIR wins). A game with no such block keeps the
    // defaults. Every game that uses the module calls this one line, so the switches are data, not code.
    void useGameSettings(const std::string& gameFolder = {});
    // The same from the block's JSON text; false (and `why`) when it is not an object. Unknown names are ignored.
    bool applySettings(const std::string& json, std::string* why = nullptr);
    // The keyboard itself, for tap(), type() and tests.
    VirtualKeyboard& keyboard() { return m_kb; }

    // A controller types too (on by default; game.json "virtualInput": {"padTyping": false} turns it off): when a text field
    // takes the keyboard and the player's last press was on a pad, the keyboard opens with a cursor on its keys, and the pads
    // reach no game action until the field lets go (InputModule::setPadsTyping). D-pad or left stick moves the cursor,
    // A (south) presses the key under it, B (east) is Backspace, X (west) a space, Y (north) Shift, Start Enter, Back closes.
    void setPadTyping(bool on) { m_padTyping = on; }
    // True while a pad types on this keyboard.
    bool padTyping() const { return m_padTyping; }
    // Whether the keyboard is open for a pad now (its cursor drawn, the pads its own).
    bool padHasKeyboard() const { return m_padOpen && m_shown; }
    // One pad button while the pad has the keyboard: true when the keyboard used it. Public so a test can drive it.
    bool padButton(PadButton button, bool down);
    // The left stick while the pad has the keyboard: moves the cursor with a key repeat (first after 0.35 s, then every 0.1 s).
    void padStick(float x, float y, double dt);

    // The page the keyboard draws (markup for the layer shown); a pure function of the layout, so a test can read it.
    static std::string markupFor(const VirtualKeyboard& kb, float heightShare);
    // G683 (GL tier, 4e75ff296): the share of the window's bottom the build line must stay above. Only a keyboard that is open
    // AND drawn covers it: where the page system is not running (the GL tier, a program without UiModule) the keyboard can be
    // "open" with nothing on screen, and the line then stays at the bottom instead of floating over nothing.
    static float bottomCoveredShare(bool shown, bool drawn, float heightShare) { return shown && drawn ? heightShare : 0.0f; }
    // The same rule for the touch controls (InputModule::setTouchControlsAbove): the height (0..1 of the window) under which
    // a finger is the keyboard's, -1 for none. A keyboard nobody can see takes no fingers (G683/G872, GL tier).
    static float touchControlsAboveFor(bool shown, bool drawn, float heightShare) { return shown && drawn ? 1.0f - heightShare : -1.0f; }
    // G872 round 2: text the keyboard typed, as the touch trace (KHY_TOUCH_TRACE=1) prints it: in quotes, a control
    // character as its escape (\n, \t, \b, \x1b...), so a log shows exactly what a field got.
    static std::string traceText(const std::string& utf8);

private:
    int keyAtWindowPoint(float nx, float ny) const; // the key under a point (0..1 of the window), -1 for none
    // Tells the touch controls how much of the screen the keyboard covers, so they leave it alone.
    void shareScreen();
    void build();   // the keyboard page again (layout or height changed)
    void redraw();  // the keys' labels and held looks
    void bindLua(); // vkeyboard.* and vpad.* once ScriptModule has a VM

    Application* m_app = nullptr;
    VirtualKeyboard m_kb;
    ui::Document m_doc;
    bool m_shown = false, m_auto = false, m_pad = false, m_luaBound = false, m_padSent = false;
    float m_height = 0.4f;
    uint32_t m_drawnSerial = 0;
    size_t m_drawnKeys = 0;
    bool m_wasTextInput = false;
    // Controller typing (setPadTyping): the last press came from a pad, the keyboard is open for one, the stick and its repeat.
    void updatePadTyping(double dt);
    bool m_padTyping = true, m_lastWasPad = false, m_padOpen = false, m_padDismissed = false; // dismissed: Back closed it
    float m_stickX = 0.0f, m_stickY = 0.0f;
    int m_stickDx = 0, m_stickDy = 0;
    double m_stickWait = 0.0;
};

} // namespace khy
