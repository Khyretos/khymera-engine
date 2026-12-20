#pragma once

#include "khy/UiProfile.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class InputMap;
struct InputSource;

// On-screen controls for phones, tablets and touch screens: a stick to
// move, a drag anywhere else to look, round buttons for the game's
// actions and a pause button, so every game plays with fingers alone.
// Players move, resize and rebind them in an edit mode (the Controls
// page of the game shell, "Touch controls"); the layout is saved with
// the bindings in the game's input file.
//
// The sticks are a controller's sticks: they feed the left and right
// stick of "any controller" into player 1's map, so every action a pad
// moves (walking, steering, menus) follows the thumb with the game's own
// deadzones and inverts. Buttons hold an *action* (a Button action, or an
// Axis1D one such as "throttle" held at 1), and the look drag turns an
// axis action ("look.rate") as fast as the finger moves.
//
// Pure logic, in pixels of the frame; InputModule feeds it fingers and
// applies it, UiModule draws it (khy/TouchOverlay). Tested in
// tests/test_touch_controls.cpp. See docs/TOUCH.md.
struct TouchControl {
    // What a control is.
    enum class Kind : uint8_t {
        Stick,  // a thumbstick: moves a controller stick's axes
        Button, // presses an action while held
        Look,   // a drag anywhere no other control is: turns the view as fast as the finger moves
        Pause,  // the pause button
    };
    Kind kind = Kind::Button;
    int stick = 0;            // Stick: 0 = a controller's left stick, 1 = its right stick
    std::string action;       // Button: the action it holds; Look: the axis action it turns
    std::string label;        // Button: the words on it (empty: the action's label)
    glm::vec2 anchor{ 1.0f }; // the corner or edge it keeps to: 0, 0.5 or 1 of the safe area each way
    glm::vec2 offset{ 0.0f }; // its centre from the anchor, in short sides of the screen
    float size = 0.14f;       // diameter, in short sides of the screen
    bool latch = false;       // Button: a tap turns it on, the next tap off (crouch, sprint)
    bool operator==(const TouchControl&) const = default;
};

// How to lay the controls out: how the player looks around and more.
struct TouchLayoutOptions {
    // How the player looks around: a drag anywhere free (third and first
    // person), a right stick (games where a tap on the world matters,
    // like pointing at a spot), or not at all.
    enum class Look : uint8_t { Area, Stick, None };
    Look look = Look::Area;
    int maxButtons = 6;
    // These actions, in this order, instead of the guess.
    std::vector<std::string> buttons;
    // Small buttons in a row along the top edge, left of the pause button (Kees 2026-11-26: the item before and
    // after, the scene before and after, the camera view and the demo's menu without opening the whole menu).
    std::vector<std::string> small;
    // Portrait screens: the sticks and the buttons anchored to the bottom stand this far higher (a fraction of the short side),
    // for a game with its own bar along the bottom that the wide screen leaves free (G267: Platoon's command bar).
    float portraitLift = 0.0f;
    // The sticks' bottom edge this far over the screen's bottom edge (a fraction of the short side), level with the
    // lowest buttons; below 0: where autoLayout puts them (their middle 0.19 up, bottom edge 0.055 up). CB's phone HUD
    // (Kees 2026-12-14: "the joysticks and the buttons aligned to the bottom"): 0.02.
    float stickBottomGap = -1.0f;
    // The sticks' size, x the guessed 0.27 of the short side; they grow away from their corner (the gap to the side and
    // bottom edges stays). CB's phone HUD (Kees 2026-12-15: "give it ... 25% bigger"): 1.25.
    float stickScale = 1.0f;
    // How far from a stick's middle a finger going down is the stick's, in its radii (a button whose middle is nearer
    // for that finger still wins). CB's phone HUD (Kees 2026-12-15: the menu buttons right on top of the stick): 1.35.
    float stickReach = 1.6f;
    // G267: the gap (dp) the bottom sticks and buttons keep above a bar the game puts along the bottom (InputModule::
    // setTouchKeepClear gives the bar's real top edge), so they clear it on any screen and bar height. KHY_TOUCH_CLEAR_MARGIN=<dp> overrides.
    float keepClearMarginDp = 8.0f;
    // At 0 or more: the controls stand in the whole screen less this many dp on every side, not in the safe area (the
    // system's insets and the profile's margin), so the sticks' gaps and the pause button's corner count from that edge;
    // the pause button and the small top buttons then touch it. CB's phone HUD (Kees 2026-12-15 10:53: "DP10 as the
    // margin of where things can be aligned to the border of the screen"): 10. Below 0: the safe area.
    float edgeDp = -1.0f;
    // The left stick's left edge (the right one's right edge) this far in from the side, a fraction of the short side;
    // below 0: where autoLayout puts it. CB's phone HUD (Kees 2026-12-15 10:53, the stick against the edge margin): 0.
    float stickSideGap = -1.0f;
};

// The on-screen controls: a stick, buttons and a drag to look.
class TouchControls {
// Guesses a layout from the actions of a map.
public:
    // ---- layout
    // A layout guessed from the actions: the left stick when something is
    // bound to a pad's left stick, the look drag (or the right stick) when
    // an axis action is on its right stick, and a button for each action a
    // controller player presses, A first (buttonActions(), most used pad
    // buttons first, up to maxButtons). Plus a pause button.
    static std::vector<TouchControl> autoLayout(const InputMap& map, const TouchLayoutOptions& options = {});
    // Actions a button may hold, in the map's order: Button actions and
    // Axis1D actions on a trigger, outside the menus and developer keys.
    static std::vector<std::string> buttonActions(const InputMap& map);
    // The axis action a look drag turns: "look.rate", else one on the
    // right stick (not the orbit camera's, which has its own drag). Empty: none.
    static std::string lookAction(const InputMap& map);

    // The game's layout; the shown one until the player edits theirs.
    void setDefaults(std::vector<TouchControl> controls);
    // The game's layout as setDefaults gave it.
    const std::vector<TouchControl>& defaults() const { return m_defaults; }
    // The layout shown now (the player's, or the defaults).
    const std::vector<TouchControl>& layout() const { return m_layout; }
    // Shows this layout; every finger lets go first.
    void setLayout(std::vector<TouchControl> controls);
    // Back to the game's layout, opacity and look speed (Reset in the editing bar).
    void resetToDefaults();
    // True once setDefaults gave a layout.
    bool hasDefaults() const { return m_haveDefaults; }
    // The words on the buttons, by action, as the game says them right now
    // ("light the torch" on interact; task 131c): every button of the
    // defaults and of the shown layout gets its action's label here, or
    // none (the action's own label) when the list leaves it out. Changes
    // the words only: a finger on a button or a stick keeps holding it.
    // Kept for later layouts (a new guess, the player's saved one).
    void setButtonLabels(std::vector<std::pair<std::string, std::string>> labels);
    // The words setButtonLabels gave, by action.
    const std::vector<std::pair<std::string, std::string>>& buttonLabels() const { return m_buttonLabels; }

    float opacity = 0.6f;  // of the drawn controls, 0.15..1
    // A drag across the screen's short side moves the look axis as a full
    // stick held for one second (about half a turn in the demos) at 1.
    float lookSpeed = 1.0f;

    // ---- the screen, in pixels: the whole frame and its safe area
    void setScreen(const glm::vec2& size, const ScreenRect& safe);
    const glm::vec2& screenSize() const { return m_size; } // what setScreen gave, pixels (0 before)
    // How far the bottom sticks and buttons stand higher on a portrait screen (TouchLayoutOptions::portraitLift).
    void setPortraitLift(float lift) { m_portraitLift = lift; }
    // How far a stick takes a finger going down, in its radii (TouchLayoutOptions::stickReach).
    void setStickReach(float radii) { m_stickReach = radii > 0.0f ? radii : 1.6f; }
    // How far from its middle a control takes a finger going down, pixels (a stick's stickReach radii, a button's 1.1).
    float reach(const TouchControl& c) const;
    // The top edge (y, screen pixels) of a bar along the bottom, and the gap (pixels) to keep above it: the bottom sticks and
    // buttons all stand higher together until the lowest one is `marginPx` clear. topPx <= 0: no bar.
    void setKeepClear(float topPx, float marginPx) { m_clearTop = topPx; m_clearMargin = marginPx; }
    // How far (pixels) the bottom controls are moved up for the bar now, 0 when none or already clear.
    float keepClearShift() const;
    // The bar's top and the lowest bottom control's bottom edge, pixels, and whether the gap is at least the margin.
    struct KeepClearReport { float barTop = 0.0f, controlsBottom = 0.0f, margin = 0.0f; bool pass = true; };
    // The report for the bar set with setKeepClear (G267's log line and test).
    KeepClearReport keepClearReport() const;
    // Where a control's centre is on screen, pixels (kept whole on screen).
    glm::vec2 centre(const TouchControl& c) const;
    // A control's radius in pixels (its size is in short sides of the screen).
    float radius(const TouchControl& c) const;
    // The safe area's shorter side, pixels: the unit control sizes are in.
    float shortSide() const;
    // How far down the screen (0..1) the buttons in a top corner reach, 0 with none there: a panel in that
    // corner starts below it. rightSide: the top right corner, else the top left one.
    float topCornerBottom(bool rightSide) const;
    // The control under a point (sticks reach a little further than they
    // are drawn, so a thumb need not be exact), or -1. Never the look drag.
    int controlAt(const glm::vec2& px) const;
    // A game takes an action's button off the screen while it means nothing (CB: "Set off your C4" with no C4 held,
    // phone n108): not drawn, takes no finger. While editing the layout every button shows, so it can still be moved.
    // A button let go of while held lets its action go too.
    void setOffered(const std::string& action, bool offered);
    // False when the game took that action's button off (setOffered).
    bool offered(const std::string& action) const;
    // True when the control is drawn now (offered and shown on this page).
    bool shows(const TouchControl& c) const;
    // Whether a finger landing here would be the controls' (a control, or
    // the look drag when there is one). Editing: only controls.
    bool wouldTake(const glm::vec2& px) const;

    // ---- fingers, in pixels. Down returns true when the touch is the
    // controls' (then its moves and lift are too).
    bool fingerDown(uint64_t id, const glm::vec2& px);
    // A finger moved; false when it isn't the controls'.
    bool fingerMove(uint64_t id, const glm::vec2& px);
    // A finger lifted; false when it wasn't the controls'.
    bool fingerUp(uint64_t id);
    // True while that finger is the controls'.
    bool owns(uint64_t id) const;
    // How many fingers the controls hold right now (sticks, buttons and look drags).
    size_t fingerCount() const { return m_fingers.size(); }
    // fingerCount() as an int.
    int fingers() const { return static_cast<int>(m_fingers.size()); }
    // Lets go of every finger and latched button (their actions are released).
    void releaseAll();

    // ---- what the fingers do
    // A stick's value as a controller's: x right, y down, length up to 1.
    glm::vec2 stick(int stick) const;
    // A gamepad-axis source's value from the sticks (any device, full
    // range: the caller takes halves); 0 for everything else.
    float sourceValue(const InputSource& source) const;
    // True while control `index` is pressed (a finger on it, or latched on).
    bool held(int index) const;
    // Buttons, axes and the look drag into `map` (call before its update;
    // dt in seconds since the last apply). Editing applies nothing.
    void apply(InputMap& map, float dt);
    // True once after the pause button was tapped.
    bool takePause();

    // ---- editing: drag a control to move it; the rest goes through these
    void setEditing(bool editing);
    // True while the player edits the layout.
    bool editing() const { return m_editing; }
    // The control picked while editing, or -1.
    int selected() const { return m_selected; }
    // Picks a control to edit (-1 or a bad index: none).
    void select(int index);
    // Scales a control's size by `factor`, within the allowed sizes (not the look drag).
    void resize(int index, float factor);
    // Gives a button another action.
    void setAction(int index, const std::string& action);
    // Makes a button latch: a tap turns it on, the next off (crouch, sprint).
    void setLatch(int index, bool latch);
    // A new button in the middle of the screen, selected. Returns its index.
    int addButton(const std::string& action);
    // Takes the control out of the layout.
    void remove(int index);

    // Saved: the layout (only when it differs from the defaults, so a
    // game's new defaults reach players who never edited), opacity and
    // look speed. load() drops buttons whose action the map doesn't have.
    nlohmann::json save() const;
    // Reads what save() wrote; false when `j` is not an object.
    [[nodiscard]] bool load(const nlohmann::json& j, const InputMap& map);

    // The control kind's name.
    static const char* kindName(TouchControl::Kind kind);

private:
    // A finger on the screen and what it holds.
    struct Finger {
        uint64_t id = 0;
        int control = -1;  // -1: the look drag
        glm::vec2 pos{ 0.0f }, grab{ 0.0f }; // where it is; its offset from the control's centre when it took hold
    };
    Finger* finger(uint64_t id); // the finger with this id, or null
    void moveTo(TouchControl& c, const glm::vec2& centrePx) const; // anchors c to the nearest third of the safe area
    void edge(const std::string& action, bool down); // queues a press or release of the action

    std::vector<TouchControl> m_defaults, m_layout;
    bool m_haveDefaults = false;
    std::vector<std::pair<std::string, std::string>> m_buttonLabels; // setButtonLabels
    bool m_labelsGiven = false;
    void labelButtons(std::vector<TouchControl>& controls) const; // the game's button labels, if it gave any
    std::vector<uint8_t> m_latched; // per control
    std::vector<std::string> m_notOffered; // setOffered(action, false)
    glm::vec2 m_size{ 0.0f };
    ScreenRect m_safe;
    float m_portraitLift = 0.0f;
    float m_stickReach = 1.6f;
    float m_clearTop = 0.0f, m_clearMargin = 0.0f;
    // A stick or button anchored to the bottom edge (the ones a bar along the bottom would cover).
    bool lowControl(const TouchControl& c) const;
    float lowestBottom() const; // the lowest bottom control's lower edge, before keepClearShift
    // How far a control stands higher on a portrait screen (portraitLift), as a fraction of the short side.
    float lift(const TouchControl& c) const;
    std::vector<Finger> m_fingers;
    std::vector<std::pair<std::string, bool>> m_edges; // button presses since the last apply, in order
    std::vector<std::string> m_heldAxes;               // Axis1D actions a button set last apply
    glm::vec2 m_lookMoved{ 0.0f };
    bool m_lookWasOn = false;
    std::string m_lookAppliedTo;
    bool m_pause = false;
    bool m_editing = false;
    int m_selected = -1;
};

} // namespace khy
