#pragma once

#include "CommandInput.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class Application;
}
namespace khy::ui {
class Page;
}

namespace command_kit {

// The HUD every command demo shares (ui/command_hud.rml): a status panel,
// big picture buttons along the bottom (Simple mode: one tap, one order),
// the radial wheel, the controller reticle, the drag-box, a toast for
// what just happened and a line of controls.
class CommandHud {
public:
    struct Line { std::string text, color = "#e8ecf4"; };
    // On a touch screen the buttons show no key (they're tapped), and the
    // document's body gets the class "touch" (with khy-phone and
    // khy-portrait/khy-landscape from UiModule) for its phone layout.
    // `key` and the hint are prompt text: "{pet.come}" shows the button
    // for that action on the device in use (khy/ButtonPrompts.h), "{touch:tap}"
    // a gesture; the rest is plain text.
    struct Button { std::string icon, label, key; bool on = false; };
    struct WheelItem { std::string icon, label; };
    // A bar under the status lines (a pet's food, water, energy): `value` 0..1.
    struct Meter { std::string icon, label; float value = 0.0f; std::string color = "#6fe39a"; };

    explicit CommandHud(khy::Application& app);
    ~CommandHud();
    bool build(const std::string& title);

    std::function<void(int button)> onButton;
    void setButtons(std::vector<Button> buttons);
    void setWheel(std::vector<WheelItem> items);
    void setLines(std::vector<Line> lines);
    void setMeters(const std::vector<Meter>& meters);
    void setHint(const std::string& hint);
    void toast(const std::string& text, float seconds = 2.0f);
    void update(const CommandInput::Frame& in, float dt);
    // Hides the page while the game's menu covers the game and shows it again after; true while covered. update() calls it, and
    // a module whose update() stops when the game pauses calls it from frameStart() too (G850: the pause menu stopped update()).
    bool syncCover();
    // Whether a point (window points) is on one of the buttons.
    bool overButtons(const glm::vec2& points);
    // The top edge of the button bar as laid out, in screen pixels (the frame's, as khy::TouchControls counts them); 0 before
    // the page is loaded or when the bar is not shown. G267: touch sticks stand above it.
    float barTopPixels() const;

    struct Item { std::string icon, label, left = "0px", top = "0px"; bool picked = false; };
    struct ButtonView { std::string icon, label, key; bool on = false; };
    struct LineView { std::string text, color = "#e8ecf4"; };
    struct MeterView { std::string icon, label, width = "0%", color = "#6fe39a"; };

private:
    std::string prompts(const std::string& text) const; // prompt text -> RML
    bool touch() const; // prompts are for a touch screen

    khy::Application& m_app;
    std::unique_ptr<khy::ui::Page> m_page;
    std::string m_title, m_hint, m_toast;
    // Never empty: an empty data-style value is a parse warning.
    std::string m_boxLeft = "0px", m_boxTop = "0px", m_boxWidth = "0px", m_boxHeight = "0px", m_wheelLeft = "0px", m_wheelTop = "0px";
    std::vector<ButtonView> m_buttons;
    std::vector<LineView> m_lines;
    std::vector<MeterView> m_meters;
    std::vector<Item> m_items;
    std::vector<WheelItem> m_wheel;
    bool m_reticle = false, m_box = false, m_wheelOpen = false;
    float m_toastLeft = 0.0f;
};

} // namespace command_kit
