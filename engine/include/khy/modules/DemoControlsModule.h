#pragma once

#include "khy/DemoControls.h"
#include "khy/Module.h"
#include "khy/ToolWheel.h"
#include "khy/ui/Element.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>


namespace khy {

class InputModule;

// The controls every demo shares (khy/DemoControls.h has the layout), and
// a bar at the bottom of the screen that always says what the buttons do
// right now, with the picture of each button for the device in the
// player's hands. A button lights up while it is pressed, so the player
// sees that the game heard it (Kees 2026-11-13: "I have no visual
// feedback of what I'm doing or what I'm pressing").
//
//   app.addModule<khy::InputModule>("my_demo_input.json");
//   app.addModule<khy::UiModule>();
//   auto& controls = app.addModule<khy::DemoControlsModule>();
//   // in the demo module's init():
//   controls.items("Tool", { "Steel ball", "Pistol", "Grenade" },
//                  [this] { return m_tool; }, [this](int t) { m_tool = t; });
//   controls.prompt("fire", "throw", [this] { return m_tool == 0; });
//   controls.prompt("use", "set it off", [this] { return m_tool == 2; });
//   // in update(): if (controls.pressed("fire")) fire();
//
// The demo reads the shared actions ("fire", "use", "interact", "jump",
// "reset"...) and never picks keys of its own for them; pressed() and
// held() also leave out a click that landed on a menu or the settings
// panel. Items (tools, effects, characters) follow the d-pad and the
// number keys, scenes LB/RB and Tab, through items() and scenes(). Holding
// LB or T opens the tool wheel over the items: point with the right stick or
// the mouse, let go to take one (khy/ToolWheel.h).
//
// With a khy::OrbitCameraModule (the viewer demos) it turns on the
// camera's walk controls: WASD and the left stick move the view, the
// right stick and a right-drag turn it, Shift or a left-stick click
// hurries, the d-pad up/down and the wheel zoom.
//
// KHY_CONTROLS_REPORT=<file> writes every binding and the audit's
// findings (demo_controls::audit) there once the demo has started;
// tools/ci/check_demo_controls.sh runs every demo with it.
//
// A vehicle demo (a plane, a ship) keeps its own layout, the way flight
// and sailing games do (the left stick steers, the triggers are the
// throttle): DemoControlsModule(Layout::Own) then adds no actions and
// only audits clashes, so the controls report and the check still cover
// it; the bar shows the demo's own prompts (or setBar(Bar::Hidden) when
// its HUD already does).
class DemoControlsModule : public Module {
public:
    // Shared: the demo uses the shared actions (the default). Own: a vehicle demo keeps its own layout; only the bar key is added and clashes audited.
    enum class Layout : uint8_t { Shared, Own };
    // With `layout`; the actions are defined in init().
    explicit DemoControlsModule(Layout layout = Layout::Shared);
    // Closes the bar if shutdown() never ran.
    ~DemoControlsModule() override;
    // "DemoControls".
    const char* name() const override { return "DemoControls"; }
    bool drawsOnGlTier() const override { return true; } // the bar is RmlUi
    // The bar is part of the game's own screen.
    bool playerUi() const override { return true; }
    // Input (required: the actions and button pictures), UI (the bar) and scripts (controls.* in Lua).
    std::vector<ModuleDependency> dependencies() const override;
    // Defines the shared actions (or only the bar key with Layout::Own) for every player and registers the Lua functions.
    void init(Application& app) override;
    // Applies relabels and touch buttons, stores the defaults, turns on an orbit camera's walk controls, logs the audit, builds the bar.
    void afterInit(Application& app) override;
    // Notes where a click started, H switches the bar, lights pressed prompts, updates the touch buttons, writes the report once, draws the bar.
    void frameStart(const UpdateContext& ctx) override;
    // Closes the bar.
    void shutdown() override;

    // What the d-pad left/right, Q and the number keys walk through.
    // `title` is shown before the picked one ("Tool: Grenade 6/7").
    // Only while `when` says so, when given (a list one scene has).
    DemoControlsModule& items(std::string title, std::vector<std::string> names, std::function<int()> get, std::function<void(int)> set,
                              std::function<bool()> when = {});
    // Pictures and a line on each item, for the tool wheel (Kees 2026-11-25: icons on the ring, not words; the
    // one pointed at large in the middle with what it does). `picture(i)`: item i's PNG file (a snapshot on a
    // transparent background, ThumbnailModule::pictureFile / pictureFileOf), "" while it is being made (its
    // name shows meanwhile). Call after items().
    DemoControlsModule& itemDetails(std::function<std::string(int)> picture, std::vector<std::string> abouts);
    // What LB/RB and Tab walk through.
    DemoControlsModule& scenes(std::vector<std::string> names, std::function<int()> get, std::function<void(int)> set);
    // One button on the bar: "{fire} throw". Shown while `when` says so
    // (always without one). Prompts show in the order they were added.
    DemoControlsModule& prompt(std::string action, std::string label, std::function<bool()> when = {});
    // A prompt that also does the thing: while `when` says so, a press of
    // `action` runs `run` (at the start of the frame, before the game's
    // update) and the bar shows "{action} label". The usual way for a demo
    // to hang its own actions on the shared buttons:
    //   controls.onPress("fire", "make a wave", [this] { makeWave(); });
    DemoControlsModule& onPress(std::string action, std::string label, std::function<void()> run, std::function<bool()> when = {});
    // A line of text under the buttons while `when` says so: what the
    // current tool does ("Fuse 3 s: it bounces before it goes off").
    // {action} placeholders become button pictures.
    DemoControlsModule& note(std::string text, std::function<bool()> when = {});
    // The same with text made each frame ("2 of 4 charges on the wall").
    DemoControlsModule& note(std::function<std::string()> text, std::function<bool()> when = {});
    // The label in the Controls table and the bindings screen for a
    // shared action, as this demo uses it ("jump" -> "Drop a crate").
    void relabel(const std::string& action, const std::string& label);
    // Two actions this demo reads from one button on purpose (they are
    // never on at the same time): audit() does not report them.
    void allowShared(const std::string& a, const std::string& b);

    // The on-screen buttons on a touch screen (task 131b). A demo on the
    // shared layout gets the buttons of the prompts it shows right now,
    // then what uses() names, its items and scenes and reset
    // (demo_controls::touchButtons), and they follow its scene and tool:
    // never a jump or crouch button nothing reads. A demo that wants its
    // own list, in its order, says so here (before afterInit); a list
    // given here is kept as it is. A Layout::Own demo keeps
    // InputModule::setTouchLayout.
    void touchButtons(std::vector<std::string> actions);
    // An action another module reads on this demo's behalf, straight from
    // the map (the player's jump): it gets a touch button after the
    // prompts', and the controls report counts that button as used.
    void uses(std::string action);
    // The touch buttons that nothing in this demo reads: no shown prompt,
    // no item or scene list, no pressed()/held() so far, no uses(). The
    // controls report lists them as problems (tools/ci/check_demo_controls.sh).
    std::vector<std::string> idleTouchButtons() const;
    // The touch buttons shown now with their words, (action, label); an
    // empty label shows the action's own (task 131c: a button says what
    // the bar's prompt for it says).
    std::vector<std::pair<std::string, std::string>> touchLabels() const;

    // The action this frame, for the game (player 1). False while a menu
    // or the settings panel has the controls, and for a mouse click that
    // landed on one.
    bool pressed(const std::string& action) const;
    // The same while it is held.
    bool held(const std::string& action) const;

    // The bar: shown (the default), small (only "H controls") or hidden
    // (a cutscene, a capture). H switches big and small. A touch screen
    // starts with none (shownBar()).
    enum class Bar : uint8_t { Full, Small, Hidden };
    // Shows the bar big, small or not at all (also on a touch screen).
    void setBar(Bar b);
    // The bar as set (see shownBar for what is drawn).
    Bar bar() const { return m_bar; }
    // What is drawn: bar(), except none on a touch screen unless setBar()
    // or KHY_CONTROLS_BAR chose one (the touch buttons have labels).
    Bar shownBar() const;
    // The bar's text as it is now, without markup (tests, the report).
    std::string barText() const;
    // demo_controls::audit on player 1's map with this demo's shared pairs.
    std::vector<std::string> audit() const;

    // A demo written in Lua puts its buttons on the bar the same way
    // (task 133c): controls.prompts{{"use", "light the torch"}, ...}
    // replaces the script's buttons (lit while pressed, like prompt()'s),
    // controls.note("text with {action} pictures") its line (nil: none),
    // controls.pressed(action) is pressed(). The C++ side of the same:
    void setScriptPrompts(std::vector<std::pair<std::string, std::string>> prompts);
    // The script's line on the bar ("": none).
    void setScriptNote(std::string text) { m_scriptNote = std::move(text); }

private:
    // A button on the bar: its action, its words, when it shows and what it runs.
    struct Prompt {
        std::string action, label;
        std::function<bool()> when;
        std::function<void()> run;
    };
    // A line on the bar, fixed or made each frame, shown while `when` says so.
    struct Note {
        std::string text;
        std::function<bool()> when;
        std::function<std::string()> make; // set: the text, made each frame
    };
    // A picker (items or scenes): its names and how to read and set the choice.
    struct List {
        std::string title;
        std::vector<std::string> names;
        std::function<int()> get;
        std::function<void(int)> set;
        std::function<bool()> when;
        std::function<std::string(int)> picture; // itemDetails
        std::vector<std::string> abouts;
        // Whether the picker shows now.
        bool used() const { return !names.empty() && get && set && (!when || when()); }
    };
    // Loads the bar's document (once the UI runs).
    void build();
    // Sets the bar's markup when it changed; at the top on a touch screen.
    void draw();
    // KHY_CONTROLS_REPORT=<file>: every binding and the audit's findings.
    void writeReport() const;
    // Whether the mouse is over a menu or the settings panel.
    bool mouseOnUi() const;
    bool typing() const;                // a text box has the keyboard
    // Whether a mouse button is down (the window's state, so replays match).
    bool mouseButtonDown(int button) const;
    // Whether `action` is held by a mouse button whose click began on a menu.
    bool clickOnUi(const std::string& action) const;
    // The bar as RML: basics, pickers, prompts and notes (small: only the bar key).
    std::string barRml() const;
    // The tool wheel (task 220): opens while item.wheel is held (LB, T) over the item list, points with the mouse or
    // the right stick, takes the pointed item on release; "game" is off while it is open.
    void updateWheel();
    // The wheel as RML ("" when closed).
    std::string wheelRml() const;

    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    std::vector<Prompt> m_prompts;
    std::vector<Note> m_notes;
    std::vector<std::pair<std::string, std::string>> m_scriptPrompts; // setScriptPrompts (action, label)
    std::vector<float> m_scriptLit;
    std::string m_scriptNote;
    // controls.prompts, controls.note and controls.pressed for Lua.
    void registerLua();
    std::vector<std::string> m_shared;
    std::vector<std::pair<std::string, std::string>> m_labels; // relabel(), applied again once the actions exist
    // Puts relabel()'s labels on every player's actions.
    void applyLabels();
    List m_items, m_scenes;
    Layout m_layout = Layout::Shared;
    Bar m_bar = Bar::Full;
    bool m_barChosen = false;
    ui::Document m_doc = nullptr;
    ui::Element m_barEl = nullptr;
    std::string m_shown;
    ToolWheel m_wheel;
    ui::Element m_wheelEl = nullptr;
    std::string m_wheelShown;
    std::vector<float> m_lit; // per prompt: seconds it stays lit after a press
    // The touch buttons for what the demo shows now (its prompts' actions).
    void updateTouchButtons();
    // Hands the touch button list to InputModule.
    void applyTouchButtons();
    bool m_touchOwn = false;                // touchButtons() gave the list
    std::vector<std::string> m_touchShown;  // the list given to InputModule last
    std::vector<std::string> m_touchSmall;  // the small top-row buttons given last (smallTouchButtons)
    std::vector<std::string> smallTouchButtons() const; // the item and scene before and after, the camera view, the demo menu
    std::vector<std::string> m_touchNow;    // this frame's (scratch, no allocation once grown)
    std::vector<std::pair<std::string, std::string>> m_promptsNow; // this frame's shown prompts (scratch)
    std::vector<std::string> m_uses;        // uses()
    mutable std::vector<std::string> m_read; // asked through pressed()/held() before the report
    bool m_mouseWasOnUi = false;
    bool m_reported = false;
    int m_frames = 0;
};

} // namespace khy
