#pragma once

#include "khy/Module.h"
#include "khy/ui/Element.h"
#include "khy/InputEvent.h"

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>


namespace khy {

class InputModule;

// A settings panel for a demo or a tool, in RmlUi, that works the same
// with a controller, the keyboard and the mouse: sliders, choices,
// toggles, buttons and live text lines, in sections. It replaces the
// ImGui windows the demos used to have, so a player on a sofa with a pad
// can change everything a mouse user can.
//
//   auto& panel = app.addModule<khy::DemoPanelModule>("Sea");
//   // in a game module's init():
//   auto& s = app.getModule<khy::DemoPanelModule>()->section("Waves");
//   s.slider("Wind", &m_wind, 0.0f, 14.0f, "%.1f m/s", [this] { applyWind(); });
//   s.choice("Throw", &m_kind, { "Foam", "Wood", "Iron" });
//   s.toggle("Camera follows the boat", &m_follow);
//   s.button("Reset", [this] { reset(); });
//   s.text([this] { return "Boat speed " + fmt(speed) + " m/s"; });
//   s.text("{sea.throw} throw  ·  {sea.drive} drive"); // button prompts
//
// The values live in the game; the panel reads them every frame (so a
// key that changes one shows up here too) and writes them when the
// player changes a row, then calls the row's onChange.
//
// Three states, one button to move between them (panel.toggle: the
// View/Back button on a pad, F3 on the keyboard):
//   Open      shown, the game has the controls; the mouse can use it.
//   Active    shown with a highlighted row: up/down picks a row,
//             left/right changes it (hold to keep changing), A presses.
//             While active the game's "game" input context is off for
//             player 1, so the stick that picks rows doesn't also drive
//             the boat. B, Esc or the toggle again hands control back.
//   Collapsed just the title and how to open it (the last row, "Hide
//             panel", or a click on the title). A phone (the phone UI
//             profile or touch prompts) starts here, so the panel doesn't
//             cover the game; a tap on the title opens it, at most a bit
//             over half the screen high (task 131c).
// Keyboard while active: arrows, Enter, Esc. Clicks work in every state.
//
// The engine's own ImGui windows (Performance, Camera, Physics...) are
// developer tools, not the game's: with a DemoPanelModule they start
// hidden and F1 shows them (setDeveloperPanelsKey(false) for a game that
// handles F1 itself).
//
// Needs InputModule (actions, prompts) and UiModule (drawing). Sections
// can be added before or after this module's init(); the document is
// rebuilt on the next frame. See docs/DEMO_PANEL.md.
class DemoPanelModule : public Module {
    struct Row;

public:
    // How open the panel is: collapsed, open or in use.
    enum class State : uint8_t { Collapsed, Open, Active };
    // Which side of the screen the panel is on.
    enum class Side : uint8_t { Left, Right };

    // A live value: the pointer to read and write this frame, or null to
    // hide the row (a setting that only exists in one scene).
    template <class T> using Ref = std::function<T*()>;

    // A section of the panel: text, buttons and sliders.
    class Section {
    public:
        // Text: fixed, or recomputed every frame. {action} and {name}
        // become button prompts (ButtonPrompts::format; "{{" is a brace).
        Section& text(std::string fixed);
        // Adds a line of text worked out every frame.
        Section& text(std::function<std::string()> live);
        Section& note(std::string fixed); // smaller, muted: the "why"
        // Controls help that depends on what the player holds: the first
        // text while they use the keyboard and mouse, the second on a
        // controller (an action only bound to the other shows nothing).
        Section& hint(std::string keyboardMouse, std::string controller);
        Section& heading(std::string title); // a small accent-coloured title over a group of rows
        Section& separator();                // a thin line between rows
        // A number between min and max. printf format for the value
        // ("%.1f m/s"); step 0 = 1/50 of the range.
        Section& slider(std::string label, float* value, float min, float max, std::string format = "%.2f",
                        std::function<void()> onChange = {}, float step = 0.0f);
        // The same, for a value that may come and go (Ref).
        Section& slider(std::string label, Ref<float> value, float min, float max, std::string format = "%.2f",
                        std::function<void()> onChange = {}, float step = 0.0f);
        Section& slider(std::string label, int* value, int min, int max, std::function<void()> onChange = {}); // whole numbers, step 1
        Section& slider(std::string label, Ref<int> value, int min, int max, std::function<void()> onChange = {}); // the same, Ref
        // Left/right (d-pad, arrow keys), a click on the row or on one of its
        // two buttons cycles; wraps around. The row shows where the picked
        // option is in the list ("2/4").
        Section& choice(std::string label, int* value, std::vector<std::string> options, std::function<void()> onChange = {});
        Section& choice(std::string label, Ref<int> value, std::vector<std::string> options, std::function<void()> onChange = {}); // the same, Ref
        // Options that change while the game runs (the bones of whichever
        // character is selected): asked for every frame the row shows.
        Section& choice(std::string label, Ref<int> value, std::function<std::vector<std::string>()> options,
                        std::function<void()> onChange = {});
        // On or off: left/right, A or a click flips it.
        Section& toggle(std::string label, bool* value, std::function<void()> onChange = {});
        Section& toggle(std::string label, Ref<bool> value, std::function<void()> onChange = {}); // the same, Ref
        // A row that calls onPress on A, Enter or a click.
        Section& button(std::string label, std::function<void()> onPress);
        // The row added last shows only while `visible` says so.
        Section& showIf(std::function<bool()> visible);
        // What the row added last does, for its tooltip in the editor (task 158-11). Without one the
        // editor uses the note right under it, or says what kind of control it is.
        Section& tip(std::string text);
        // The row added last is named by `label` every frame instead of
        // its fixed label (a slot whose player changes: "Mute Sam").
        Section& labelLive(std::function<std::string()> label);
        // The whole section shows only while `visible` says so.
        Section& sectionIf(std::function<bool()> visible);

    private:
        friend class DemoPanelModule;
        // Made only by DemoPanelModule::section().
        explicit Section(DemoPanelModule& owner, std::string title) : m_owner(owner), m_title(std::move(title)) {}
        Section& add(Row row);           // stores the row in the owner, remembers its index
        DemoPanelModule& m_owner;        // the panel the rows live in
        std::string m_title;             // shown over the section's rows
        std::function<bool()> m_visible; // sectionIf(), or empty = always
        std::vector<size_t> m_rows; // indices into the owner's rows
    };

    // `title` heads the panel; `side` is the screen edge it sits on.
    explicit DemoPanelModule(std::string title = "Settings", Side side = Side::Left);
    ~DemoPanelModule() override;
    const char* name() const override { return "DemoPanel"; }
    bool drawsOnGlTier() const override { return true; } // rows through UiModule
    std::vector<ModuleDependency> dependencies() const override; // InputModule and UiModule
    void init(Application& app) override;                 // panel.toggle bindings, Quit/Hide rows, the documents
    void frameStart(const UpdateContext& ctx) override;    // actions, row values and layout (runs while paused too)
    void onInput(const InputEvent& event) override;        // slider drags, the key left of 1, Esc
    void shutdown() override;                              // closes the documents; gives back the "game" context

    // A section by title: the same title gives the same section.
    Section& section(const std::string& title);

    // How open the panel is.
    State state() const { return m_state; }
    // Opens or closes the panel.
    void setState(State s);
    // True while the panel has the controller and keyboard (Active).
    bool active() const { return m_state == State::Active; }
    // Hide everything (a cutscene, a screenshot); the state is kept.
    void setVisible(bool visible);
    // Whether the panel has anything to show right now: a row of a section
    // that is shown (or the Quit row of an Esc panel). A panel with none,
    // e.g. only "Voices nearby" while offline, isn't drawn, and the pause
    // menu leaves out its "Demo settings" row: on a phone an empty panel
    // was a box over the game's scoreboard.
    bool hasContent() const;
    void setTitle(std::string title);                          // the text on the title bar
    void setWidth(float dp) { m_width = dp; m_dirty = true; } // panel width in dp (330 by default)
    // How much of the window's width the panel covers from its side (0..1), as
    // last drawn; 0 while it isn't shown. A camera can keep what it frames
    // in the rest (the Unity import demo's close-ups).
    float screenShare() const;
    // The same for any panel element in a view `viewWidth` px wide. It lays
    // the panel's document out first, so a side or width set this frame counts.
    static float screenShareOf(ui::Element panel, int viewWidth, Side side);
    // A small crosshair in the middle of the screen while the player uses
    // a controller: what "click" means without a mouse (the demo acts on
    // the middle of the screen).
    void setPadCrosshair(bool enabled) { m_crosshair = enabled; }
    // F1 shows and hides the ImGui developer panels (on by default; call
    // before init to keep them as they are).
    void setDeveloperPanelsKey(bool enabled) { m_devPanelsKey = enabled; }
    // Esc works like a pause menu (on by default): it opens the panel and
    // goes back out, instead of quitting the game (the window's
    // quit-on-Esc is turned off), and the panel gets a "Quit" row so
    // keyboard and controller players can still leave. Call before init;
    // off keeps Esc and the window as the game set them.
    void setEscapeMenu(bool enabled) { m_escapeMenu = enabled; }

    // The live editor (task 158, docs/EDITOR.md "Demo settings"): while it
    // is open the panel steps aside (it would cover the scene view) and the
    // editor shows the same rows in its own Demo settings window, reading
    // and writing the same values. view() is what shows now, by section.
    void setEditorOpen(bool open) { m_editorOpen = open; }
    // One row as view() gives it: what it is, its text and the value it changes.
    struct ViewRow {
        // What the row is (the same kinds as the panel's own rows).
        enum class Kind : uint8_t { Heading, Text, Note, Separator, SliderF, SliderI, Choice, Toggle, Button } kind = Kind::Text;
        size_t index = 0;   // for changed() and pressed()
        std::string label;  // or the line, for Text and Note
        float* f = nullptr; // the value a slider, choice or toggle changes (null: none now)
        int* i = nullptr;   // a whole-number slider's or a choice's value
        bool* b = nullptr;  // a toggle's value
        float min = 0.0f, max = 1.0f; // a slider's range
        std::string format; // a slider's printf format
        std::vector<std::string> options; // a choice's options, now
        std::string tip;    // Section::tip, or empty
    };
    // A titled group of rows, for tests and tools.
    struct ViewSection {
        std::string title;         // the section's title
        std::vector<ViewRow> rows; // its rows that show now
    };
    // The panel as titled groups of rows.
    std::vector<ViewSection> view() const;
    // The editor wrote a row's value: what the panel does after a change (the row's onChange).
    void changed(size_t index);
    // A button row, as if clicked.
    void pressed(size_t index);
    const std::string& title() const { return m_title; } // the panel's title

    // Pure helpers, public for the tests.
    // One step left (-1) or right (+1) from value, snapped to the step grid and kept in [min, max].
    static float stepValue(float value, float min, float max, float step, int direction);
    // Whether the live text rows are read again this frame: `clock` is the seconds of frames so far (the sum of input's
    // dt), `lastAt` when they were last read (negative: never; set to `clock` when due). Five times a second of frame
    // time, so a 60 fps PC and a slow machine under KHY_FIXED_DT=60 rewrite them on the same frames (PF6c).
    static bool liveTextDue(double clock, double& lastAt, double period = 0.2);
    static int cycle(int value, int count, int direction); // value + direction, wrapping round in [0, count)
    // One number written with a printf-style format, by hand (the format is data, never given to snprintf).
    static std::string formatValue(const std::string& format, float value);
    // Where a choice's option is in its list, as the row shows it: "2/4"
    // (value 1 of 4); "-/4" for none; empty without options.
    static std::string positionText(int value, int count);
    // The panel's document, styles included (tests lay it out).
    static const char* panelRml();
    // The live readouts' small document (demo_panel_live.rml), drawn over the panel (tests lay it out).
    static const char* liveRml();
    // A choice's buttons: back, the picked option (id v<id>), its place in
    // the list (c<id>) and forward. GameShellModule's rows use it too.
    static std::string stepperRml(const std::string& id);

private:
    // One row as the panel keeps it: what it reads and writes, and its built elements.
    struct Row {
        enum class Kind : uint8_t { Heading, Text, Note, Separator, SliderF, SliderI, Choice, Toggle, Button } kind = Kind::Text;
        std::string label;                     // the row's name, or its fixed text
        std::function<std::string()> live;     // a live text row's line
        Ref<float> f;                          // a float slider's value
        Ref<int> i;                            // a whole-number slider's or a choice's value
        Ref<bool> b;                           // a toggle's value
        float min = 0.0f, max = 1.0f, step = 0.0f; // a slider's range and step (0 = 1/50 of it)
        std::string format;                    // a slider's printf format
        std::vector<std::string> options;      // a choice's fixed options
        std::function<std::vector<std::string>()> optionsFn; // or its options asked for every frame
        std::function<void()> onChange;        // after a change (or the press of a button row)
        std::function<bool()> visible;         // showIf(), or empty = always
        std::function<std::string()> liveLabel; // labelLive(), or empty
        std::string tip; // Section::tip
        // Built document: the row, its value text and a slider's fill.
        ui::Element el = nullptr;      // the row
        ui::Element value = nullptr;   // its value text
        ui::Element fill = nullptr;    // a slider's fill bar
        ui::Element labelEl = nullptr; // its label (rewritten by labelLive)
        ui::Element countEl = nullptr; // a choice's "2/4"
        ui::Element liveEl = nullptr;  // a text row's text, drawn in m_live over its hidden copy in the panel (PF6c)
        std::string ghost;             // the text in that hidden copy: rewritten only when the lines it takes change
        glm::vec4 livePlace{ -1.0f };  // where liveEl was put: x, y (in the clip), width, shown (1) or not (0)
        std::string shown, shownLabel, shownCount; // what was last written, so only changes are written
        float measured = 0.0f; // its height (pixels) while it was last drawn in full
        bool wasVisible = true; // shown last frame (a row coming or going moves the rows under it: G633)
        bool culled = false;   // far outside the scrolled view: held at `measured` high with nothing inside (RmlUi lays a whole document out again on any change)
        float shownFill = -1.0f; // the slider fill last written (-1: none yet)
        bool hidden = false;     // its section is hidden (sectionIf)
        bool focusable() const { return kind >= Kind::SliderF; } // sliders, choices, toggles and buttons take the highlight
    };
    friend class Section;

    void build();      // makes the rows' elements again (after rows or sections change)
    void input(float dt); // the toggle, the highlight and held directions; phone folding
    void draw();       // shows or hides the documents, then refresh()
    void refresh();    // writes the hint, the values and the live lines that changed
    void applyState(); // the panel's look for Collapsed / Open / Active
    void move(int direction);          // focus up/down among visible rows
    void change(int direction);        // left/right on the focused row
    void press();                      // accept on the focused row
    void change(size_t row, int direction); // left/right on one row
    void press(size_t row);                 // accept on one row
    void setSliderFromMouse(size_t row, float mouseX); // a click or drag on the slider bar
    void onClick(ui::Element target, float mouseX, bool down); // title, rows and their buttons
    std::vector<size_t> order() const; // every row, section by section
    bool rowVisible(size_t row) const; // rowLive and its section shown
    bool rowLive(size_t row) const;    // its showIf and its value's source say yes
    std::string prompts(const std::string& text) const; // {action} -> button prompt, the rest escaped for RmlUi

    Application* m_app = nullptr;      // set in init()
    InputModule* m_input = nullptr;    // actions and prompts (may be null)
    std::string m_title;               // setTitle()
    Side m_side;                       // the screen edge it sits on
    float m_width = 330.0f;            // setWidth(), dp
    std::deque<Section> m_sections;    // a deque: section() hands out references that must stay put
    std::vector<Row> m_rows;           // every row of every section, plus Quit and Hide panel
    size_t m_hideRow = 0;              // the "Hide panel" row, always last
    size_t m_quitRow = SIZE_MAX;       // "Quit" just above it (setEscapeMenu), or none
    State m_state = State::Open;
    bool m_stateChosen = false; // setState() was called: a phone no longer folds it on its own
    bool m_phoneShown = false;  // the panel has the "phone" class
    bool onPhone() const;       // phone UI profile or touch prompts
    bool m_visible = true;      // setVisible()
    bool m_editorOpen = false; // the live editor shows the rows instead (setEditorOpen)
    bool m_docShown = true;     // the document is visible now (draw)
    bool m_hasContent = true; // hasContent(), once a frame
    bool m_devPanelsKey = true; // setDeveloperPanelsKey()
    bool m_escapeMenu = true;   // setEscapeMenu()
    bool m_crosshair = false, m_crosshairShown = false; // setPadCrosshair(), and whether it shows now
    bool m_dirty = true;        // build() on the next frame
    // The live text rows are read five times a second of the game's frame time (input's dt), not the wall clock: under
    // KHY_FIXED_DT a slow machine (the cloud's software GPU) then refreshes them as often per frame as a 60 fps PC (PF6c).
    double m_liveClock = 0.0; // seconds of frames so far
    double m_liveAt = -1.0;   // m_liveClock when the live text rows were last read (refresh)
    uint64_t m_rowsWritten = 0, m_refreshFrames = 0; // KHY_ALLOC_STATS: rows rewritten since the last log line
    int m_fpsShown = 0; // pixels the panel was moved down for the frame-rate readout (0: not)
    size_t m_focus = SIZE_MAX; // none yet: the first time Active, the first row that does something
    ui::Document m_doc = nullptr;  // the panel (demo_panel.rml)
    ui::Element m_hint = nullptr;  // the line under the title: how to open or use it
    // The live readouts' own small document (demo_panel_live.rml): writing a number there lays out a few lines, not the
    // whole panel (PF6c). Its clip box follows the panel's scrolled view.
    ui::Document m_live = nullptr;
    ui::Element m_liveClip = nullptr;   // the box the live lines are clipped to
    bool m_liveOnTop = true;    // KHY_OPTION_PANEL_LIVE_ON_TOP=off: false, a click leaves the panel over the live text
    bool m_liveToFront = false; // a click in the panel brought it to the front: the live document goes back over it
    glm::vec4 m_liveClipShown{ -1.0f }; // where that box was last put
    size_t m_ghostsWritten = 0; // hidden copies rewritten (each one a panel layout), for the KHY_ALLOC_STATS line
    // Places a row's live text over its row in the live document, or hides it.
    void placeLive(Row& r, bool show, const glm::vec2& clipAt);
    ui::Element m_titleEl = nullptr; // the title bar
    ui::Element m_rowsEl = nullptr;  // the rows' parent
    std::string m_hintShown;         // the hint last written
    long long m_dragRow = -1;          // slider under a held mouse button
    float m_held[2] = {};              // left/right held time (pad), for repeats
    float m_repeatAt[2] = {};          // when the next left/right repeat fires
    float m_vHeld[2] = {}, m_vRepeatAt[2] = {}; // the same for up/down
};

} // namespace khy
