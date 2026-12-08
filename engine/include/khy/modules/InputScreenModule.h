#pragma once

#include "khy/InputMap.h"
#include "khy/Module.h"
#include "khy/ui/Page.h"

#include <memory>
#include <string>
#include <vector>

namespace khy {

class InputModule;

// The advanced input screen: a live tester for every connected peripheral
// (buttons light up, axes move, hats, gyro/accel, touchpads; identical
// twins numbered and nameable, identify/rumble, swap) and the bindings
// editor (any number of bindings per action, each with its own trigger:
// press/hold/tap/double tap/toggle/...; chords; capture by pressing the
// combination). Add it to a game and the pause menu's Controls page gets an
// "Advanced" row that opens it (GameShellModule::setAdvancedControls); Back
// or the pause key returns to the menu. The page is engine/ui/input_screen.rml
// (G261: it was the RmlUi demo's Input screen).
class InputScreenModule : public Module {
public:
    // The module's name.
    const char* name() const override { return "InputScreen"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    void frameStart(const UpdateContext& ctx) override;
    // Shows the screen (the game pauses behind it).
    void open();
    // Hides it, and opens the pause menu again when the game has one.
    void close();
    // Whether the screen is showing.
    bool isOpen() const { return m_open; }
    // Whether it is waiting for a key, button or axis to bind.
    bool capturing() const { return m_capturing; }
    // The screen; null when it could not load.
    ui::Page* page() const { return m_page.get(); }

    // A device row of the list.
    struct DeviceView { std::string ref, label, type, info, twin; bool active = false, selected = false, connected = true, rumble = false; };
    // A button, key or hat shown lit or dark.
    struct Cell { std::string name; bool on = false; };
    // An axis bar.
    struct AxisView { std::string name, value, left, width; };
    // One binding of an action.
    struct BindView { int index = -1; std::string text, trigger; bool conflict = false; };
    // An action row with its bindings.
    struct ActionView { std::string id, label, category, value, type; bool held = false, flash = false, first = false; std::vector<BindView> bindings; };

private:
    // Lists the input devices again.
    void refreshDevices();
    // Updates the live values shown.
    void refreshLive();
    // Lists the actions and their bindings again.
    void refreshActions();
    void startCapture(const std::string& action);
    // Ends waiting for a key or button.
    void finishCapture();
    void sync(); // pushes everything to the page

    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    std::unique_ptr<ui::Page> m_page;
    bool m_open = false;

    std::vector<DeviceView> m_devices;
    std::string m_selected;          // device ref (decimal) shown in the live view
    std::string m_selectedName, m_selectedKey, m_alias;
    std::vector<Cell> m_buttons, m_padButtons, m_hats;
    std::vector<AxisView> m_axes;
    std::string m_sensors, m_touch;
    std::vector<ActionView> m_actions;
    std::vector<float> m_flash;      // per action: seconds of "just fired" highlight left
    bool m_capturing = false;
    std::string m_captureAction, m_captureHint, m_lastInput, m_status;
};

} // namespace khy
