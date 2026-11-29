#pragma once

#include "khy/InputMap.h"
#include "khy/Module.h"

#include "khy/ui/Page.h"

#include <memory>

#include <string>
#include <vector>

namespace khy {
class InputModule;
}

namespace khy_demo {

// A document in the demo's ui folder: `ui/<file>` in the runtime folder, or from the folder
// KHY_UI_ROOT names (point it at the source ui/ and F5 shows your edits without a rebuild).
std::string uiPath(const std::string& file);

// The "Input" screen: a live tester for every connected peripheral
// (buttons light up, axes move, hats, gyro/accel, touchpads; identical
// twins numbered and nameable, identify/rumble, swap) and the
// Tarkov-style bindings editor (any number of bindings per action, each
// with its own trigger: press/hold/tap/double tap/toggle/...; chords;
// capture by pressing the combination). Also defines this demo's game
// actions, so there is something to bind and watch.
// The data model must exist before input.rml loads: ShowcaseModule
// depends on this module for that reason.
class InputScreen : public khy::Module {
public:
    const char* name() const override { return "InputScreen"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void frameStart(const khy::UpdateContext& ctx) override;
    bool capturing() const { return m_capturing; }
    // The screen (ui/input.rml); null when it could not load. ShowcaseModule shows and hides it.
    khy::ui::Page* page() const { return m_page.get(); }

    struct DeviceView { std::string ref, label, type, info, twin; bool active = false, selected = false, connected = true, rumble = false; };
    struct Cell { std::string name; bool on = false; };
    struct AxisView { std::string name, value, left, width; };
    struct BindView { int index = -1; std::string text, trigger; bool conflict = false; };
    struct ActionView { std::string id, label, category, value, type; bool held = false, flash = false, first = false; std::vector<BindView> bindings; };

private:
    void defineGameActions();
    void refreshDevices();
    void refreshLive();
    void refreshActions();
    void startCapture(const std::string& action);
    void finishCapture();
    void sync(); // pushes everything to the page

    khy::Application* m_app = nullptr;
    khy::InputModule* m_input = nullptr;
    std::unique_ptr<khy::ui::Page> m_page;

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

} // namespace khy_demo
