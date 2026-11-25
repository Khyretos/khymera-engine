#pragma once
// Virtual input for games (task 231): an on-screen keyboard and a switch for the on-screen controller, as one module.
//
//   app.addModule<kke::InputModule>("input.json");
//   app.addModule<kke::UiModule>();
//   auto& virt = app.addModule<kke::VirtualInputModule>();
//   virt.showKeyboard(true);     // a keyboard along the bottom; touch, mouse and Lua all press its keys
//   virt.showPad(true);          // the touch controls (stick, buttons, look drag) even with a keyboard and mouse
//
// The keys go out as real key events (Window::injectKey, injectText): a game reading W held, a text field typing, shortcuts with
// Ctrl all work with no change. Lua: vkeyboard.show([on]), toggle(), shown(), layer([name]), tap(key[, text]), type(text);
// vpad.show([on]), vpad.shown(). The logic and what a key does are kke/VirtualKeyboard.h (docs/VIRTUAL_INPUT.md).
#include "kke/Module.h"
#include "kke/VirtualKeyboard.h"
#include "kke/ui/Element.h"

#include <string>
#include <vector>

namespace kke {

class Application;
class InputModule;
class UiModule;

// The on-screen keyboard and the switch for the on-screen controller (see the top of this file).
class VirtualInputModule : public Module {
public:
    const char* name() const override { return "VirtualInput"; }
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void onInput(const InputEvent& event) override;
    void shutdown() override;

    // The keyboard along the bottom of the screen: height as a share of the window (default 0.4), kept 0.2 to 0.7.
    void showKeyboard(bool on);
    bool keyboardShown() const { return m_shown; }
    // Draws the keyboard over the other pages again (a page that opened later covers it).
    void raise();
    void setKeyboardHeight(float share);
    // Opens the keyboard when a text field takes the keyboard and closes it when it lets go (off by default; for touch games).
    void setAutoShow(bool on) { m_auto = on; }
    // The touch controls on a computer with a keyboard and mouse: forces the touch style (on) or lets it follow the device (off).
    void showPad(bool on);
    bool padShown() const { return m_pad; }
    // Takes the switches from the game's game.json: "virtualInput": {"keyboard": false, "pad": false, "autoShow": false,
    // "height": 0.4}. `gameFolder` as for currentProjectManifest (KKE_PROJECT_DIR wins). A game with no such block keeps the
    // defaults. Every game that uses the module calls this one line, so the switches are data, not code.
    void useGameSettings(const std::string& gameFolder = {});
    // The same from the block's JSON text; false (and `why`) when it is not an object. Unknown names are ignored.
    bool applySettings(const std::string& json, std::string* why = nullptr);
    // The keyboard itself, for tap(), type() and tests.
    VirtualKeyboard& keyboard() { return m_kb; }

    // The page the keyboard draws (markup for the layer shown); a pure function of the layout, so a test can read it.
    static std::string markupFor(const VirtualKeyboard& kb, float heightShare);

private:
    int keyAtWindowPoint(float nx, float ny) const; // the key under a point (0..1 of the window), -1 for none
    // Tells the touch controls how much of the screen the keyboard covers, so they leave it alone.
    void shareScreen();
    void build();
    void redraw();
    void bindLua();

    Application* m_app = nullptr;
    VirtualKeyboard m_kb;
    ui::Document m_doc;
    bool m_shown = false, m_auto = false, m_pad = false, m_luaBound = false, m_padSent = false;
    float m_height = 0.4f;
    uint32_t m_drawnSerial = 0;
    size_t m_drawnKeys = 0;
    bool m_wasTextInput = false;
};

} // namespace kke
