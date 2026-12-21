#pragma once
// Learned from (idea only, nothing copied): Godot's Theme (https://docs.godotengine.org/en/stable/classes/class_theme.html)
// and Unity's USS (https://docs.unity3d.com/Manual/UIE-USS.html): a game restyles an engine page with its own sheet.

#include "khy/ControllerNotice.h"
#include "khy/Branding.h"
#include "khy/EngineSettings.h"
#include "khy/InputEvent.h"
#include "khy/InputMap.h"
#include "khy/Module.h"
#include "khy/ui/Element.h"
#include "khy/SettingsCatalog.h"
#include "khy/UiProfile.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>


namespace khy {

class InputModule;
class LobbyModule;
class DemoPanelModule;
class SettingsModule;
class UiModule;

// The menus every game shares, so a player finds the same things in the
// same places in every KHY game (Kees, 2026-09-28):
//
//   Title     the game's name over the game: Play (or the game's modes),
//             Settings, Controls, Quit. A game with a LobbyModule goes on
//             to its lobby after Play: that is where players pick the
//             game type and every controller is claimed before a match.
//             A game with a NetModule also lists friends hosting it, on
//             the LAN or the same VPN, as "Join Kees (2/8)" under Play:
//             one press joins (docs/NETWORKING.md "Finding games").
//   Pause     Start or Select on a controller, Esc on the keyboard:
//             Resume, the game's own rows, Settings, Controls, Main menu,
//             Quit. Local play freezes the game for everyone; online the
//             game keeps running (Application::setPaused only offline).
//   Settings  display (full screen, VSync, frame cap, UI size), sound
//             volumes, look sensitivity, invert look, and the game's own
//             rows. Saved in settings.json next to the games, shared by
//             all of them.
//   Controls  simple remapping: every button action of the game, for the
//             keyboard and mouse or for a controller; press the row, then
//             the new key or button. Saved in the game's input file. The
//             advanced editor (any number of bindings, triggers, chords)
//             is khy::InputScreenModule (setAdvancedControls; add the module and the row is there).
//
// It looks like khy_demo's pause menu (a column of rows on the left over
// a dimmed game) and works the same with a controller (d-pad or left
// stick, A, B), the keyboard (arrows, Enter, Esc) and the mouse.
//
//   // main.cpp, after InputModule and UiModule:
//   app.addModule<khy::GameShellModule>("Racing");
//   // the game's init(), all optional:
//   auto* shell = app.getModule<khy::GameShellModule>();
//   shell->addMode({ "race", "Race", "Three laps against the CPU" });
//   shell->onPlay = [this](const std::string& mode) { start(mode); };
//   shell->onMainMenu = [this] { backToStart(); };
//   shell->addPauseItem("Restart", [this] { restart(); });
//   shell->settings("Gameplay").toggle("Damage numbers", &m_numbers);
//
// With a DemoPanelModule in the game the panel's Select button and Esc go
// to this menu instead; its rows are one item away ("Demo settings").
//
// Developer switches: KHY_MAIN_MENU=0 starts in the game (headless runs,
// benchmarks: a benchmark run never shows it), KHY_MAIN_MENU=pause opens
// the pause menu 1.5 s in, KHY_MAIN_MENU=settings / controls open those
// pages (screenshots). See docs/GAME_SHELL.md.
class GameShellModule : public Module {
    struct Row;

// The pages of the menu: none (closed), title, modes, pause, settings, controls, mods and play online (row 83: the
// server list and the games on this network, for any game with a NetModule).
public:
    enum class Page : uint8_t { None, Title, Modes, Pause, Settings, Controls, Mods, Online };

    // A list of rows the game adds to a page (settings(), pauseRows()).
    class Rows {
    public:
        // A section heading row.
        Rows& heading(std::string title);
        // A text row whose words `live` gives each time it is drawn.
        Rows& text(std::function<std::string()> live);
        // A button row that calls `onPress` when pressed.
        Rows& button(std::string label, std::function<void()> onPress);
        Rows& toggle(std::string label, bool* value, std::function<void()> onChange = {});
        Rows& choice(std::string label, int* value, std::vector<std::string> options, std::function<void()> onChange = {});
        Rows& slider(std::string label, float* value, float min, float max, std::string format = "%.2f",
                     std::function<void()> onChange = {}, float step = 0.0f);
        Rows& slider(std::string label, int* value, int min, int max, std::function<void()> onChange = {});
        // The row added last shows only while `visible` says so.
        Rows& showIf(std::function<bool()> visible);
        // The line under the menu while the row added last has the focus: what it does (Kees: a
        // tooltip on everything). English; the menu shows it in the player's language when the
        // locale files have it.
        Rows& hint(std::string text);

    private:
        friend class GameShellModule;
        // Rows that add to `owner`'s game rows (made by the shell only).
        explicit Rows(GameShellModule& owner) : m_owner(owner) {}
        // Adds `row` to the owner's game rows and remembers it as one of these.
        Rows& add(Row row);
        GameShellModule& m_owner;
        std::vector<size_t> m_rows; // indices into the owner's game rows
    };

    // A game mode: its id, label and description.
    struct Mode {
        std::string id, label, description;
    };

    explicit GameShellModule(std::string title, std::string subtitle = {});
    ~GameShellModule() override;
    // The module's name in logs and the module list.
    const char* name() const override { return "GameShell"; }
    bool drawsOnGlTier() const override { return true; } // menus through UiModule
    // The modules the menus need started before them.
    std::vector<ModuleDependency> dependencies() const override;
    // Loads the settings and builds the menu document.
    void init(Application& app) override;
    // The menus' per-frame work; runs while the game is paused too.
    void frameStart(const UpdateContext& ctx) override;
    // While a menu is open the mouse is the menu's; tells scripts the menu opened or closed (hook Menu).
    void frameEnd() override;
    // The menus' keys, buttons and clicks (and a key being captured for a binding).
    void onInput(const InputEvent& event) override;
    // Closes the menu and saves changed key bindings.
    void shutdown() override;

    // --- What the game tells it (before or after init) ---------------
    // Play lists these (with their descriptions) before starting; with
    // none, Play starts straight away (onPlay gets "").
    void addMode(Mode mode) { m_modes.push_back(std::move(mode)); }
    // The game's own look for the title and pause menu (like a Godot Theme or a Unity USS file): RCSS read
    // after the built-in sheet (engine/ui/game_shell.rml), so its rules win. Rules can hang off a theme
    // class on <body> (setTheme) to give one game several looks.
    void setStyle(std::string rcss);
    // The class on the menu's <body>, for rules such as `.site .item { ... }`; "" for none.
    void setTheme(std::string theme);
    // The "controller connected" card at the bottom right (docs/INPUT.md "Controller connected card"): its look, as RCSS
    // read after the built-in one (ids #ctl-card, #ctl-title, #ctl-name, #ctl-id, #ctl-icon; classes .ctl-<family>,
    // .ctl-gone, .ctl-shape), and its options and pictures. The player turns it off with controls.controllerNotice.
    void setControllerNoticeStyle(std::string rcss);
    // The cards themselves: their options, their pictures and what is showing now.
    ControllerNotice& controllerNotice() { return m_ctlNotice; }
    // Called when the player starts a game from the title (the mode's id).
    std::function<void(const std::string& mode)> onPlay;
    // Called by the pause menu's "Main menu" before the title shows: put
    // the game back to its start. Unset: the game stays as it is and Play
    // carries on from there. A game with a LobbyModule usually opens its
    // lobby here (and the title is skipped: the lobby is the menu).
    std::function<void()> onMainMenu;
    // Called by the menus' "Quit" first: true when it was taken care of (the editor, when it started the game: back to
    // the editor, Kees 2026-12-03). Unset or false: the window closes.
    std::function<bool()> onQuit;
    // True while the game is online: pause no longer freezes the game.
    // Unset: asks NetModule (connected or hosting).
    std::function<bool()> online;
    // True while the game may not be paused right now (a cutscene, a
    // loading screen, its own menu has the screen).
    std::function<bool()> blockPause;
    // True while a tool over the game (the in-game code editor) owns the keyboard and the pad:
    // the menus and the pause key hear nothing then.
    std::function<bool()> blockKeys;
    // True while the game's menu has no place on screen (the editor is open over the game): it is not shown and hears
    // nothing. The title waits and shows when this is false again (Play), as a player sees it; a pause or settings page
    // is closed, so the editor's Play goes on with the game. Set by EditorModule.
    std::function<bool()> hidden;
    // True while Start is the game's own button ("Start: race again" on a
    // results screen): then only Select and Esc open the pause menu.
    std::function<bool()> startIsTheGames;
    // True while Select (View, Back) is the game's own button (khy_demo's
    // bag): then only Start and Esc open the pause menu.
    std::function<bool()> selectIsTheGames;
    // A row in the pause menu between Resume and Settings.
    Rows& pauseRows() { return m_pauseRows; }
    void addPauseItem(std::string label, std::function<void()> onPress, std::function<bool()> visible = {});
    // A section of the game's own settings: on the Game tab, or under one of the engine's tabs
    // (a racing game's "Driving" next to the controller rows: SettingsTab::Controls).
    Rows& settings(const std::string& title, SettingsTab tab = SettingsTab::Game);

    // A setting the game declares by key, saved in settings.json's "custom" section and read back
    // with settingText() (Lua: settings.add / settings.get). Its row is built like the engine's.
    struct GameSetting {
        std::string key;       // "racing.ghost": letters, digits, '.', '_' and '-'
        SettingsTab tab = SettingsTab::Game;
        std::string group;     // the heading ("DRIVING"); "" = the game's name
        std::string label, hint;
        SettingInfo::Kind kind = SettingInfo::Kind::Toggle;
        float min = 0.0f, max = 1.0f, step = 0.0f;
        std::string format;
        std::vector<std::string> options, values; // a choice's words and saved values
        std::string defaultValue;                 // as text: "true", "0.5", one of values
    };
    // False (and `why`) for a bad key or definition; declaring the same key again replaces it.
    bool addGameSetting(GameSetting setting, std::string* why = nullptr);
    // The settings the game declared (addGameSetting).
    const std::vector<GameSetting>& gameSettings() const { return m_gameSettings; }
    // The menu template (G149): every engine setting is on the Settings page unless the game hides it. A game that has
    // no use for a row (a 2D game and shadows, a menu game and field of view) hides it by key ("graphics.shadowRays"), by
    // prefix ("graphics.cloud*"), or a whole heading's worth at once; a tab whose rows are all hidden goes too. The
    // setting keeps working (Lua and C++ still read and change it); only its row is gone. False for a key that names
    // no setting (a typo). showSetting undoes it.
    bool hideSetting(const std::string& keyOrPrefix, std::string* why = nullptr);
    // Shows a setting again that hideSetting took off.
    void showSetting(const std::string& keyOrPrefix);
    // False when the game hid the setting (hideSetting; a trailing * hides a whole group).
    bool settingShown(const std::string& key) const;
    // The settings the game hid.
    const std::vector<std::string>& hiddenSettings() const { return m_hiddenSettings; }
    // Whether the Settings page shows that tab: it has a row the game didn't hide.
    bool settingsTabShown(SettingsTab tab) const { return tabHasRows(tab); }
    // Any setting by key, the engine's (khy/SettingsCatalog.h) or the game's: its value as text,
    // and changing it (applied at once, saved when the menu closes or by saveSettings()).
    bool settingText(const std::string& key, std::string& out);
    // Changes a setting by key; false and `why` for an unknown key or a bad value.
    bool setSetting(const std::string& key, const std::string& value, std::string* why = nullptr);
    // Called after any setting changed, from the menu or from setSetting (with the key).
    std::function<void(const std::string& key)> onSettingChanged;
    // Opens the Settings page on that tab (KHY_MAIN_MENU=settings:graphics does it too).
    void openSettings(SettingsTab tab = SettingsTab::Display);
    // The Settings page's tab now.
    SettingsTab settingsTab() const { return m_settingsTab; }
    // The "Advanced" row of the Controls page (khy::InputScreenModule sets
    // it to open its screen). Without it the row isn't there.
    void setAdvancedControls(std::function<void()> open) { m_advanced = std::move(open); }
    // Start on the title (default). Off: the game starts at once (a game
    // that has its own start screen, or a tool).
    void setStartOnTitle(bool enabled) { m_startOnTitle = enabled; }
    // Row 83: the title's "Play online" page (the game's server directories and the games hosted on this network, one press
    // to join). On by default in a game with a NetModule; off for a game whose online play has its own menu (a lobby).
    void setOnlinePage(bool enabled) { m_onlinePage = enabled; m_dirty = true; }
    // The small line over the title ("KHYMERA ENGINE" unless a game sets its own).
    void setBrand(std::string brand) { m_brand = std::move(brand); m_dirty = true; }
    // How wide the menu's rows are. By default every row is `width` dp and
    // grows when a label and its value don't fit side by side (a long monitor
    // name): then all rows and the menu box widen together to the widest
    // one, up to `maxScreen` of the window. Only past that does a value wrap,
    // and the row grows taller to hold it. grow = false keeps `width` fixed
    // (a long value wraps inside its row instead).
    struct MenuWidth {
        float width = 380.0f;
        bool grow = true;
        float maxScreen = 0.86f;
    };
    // Sets how wide the menus are.
    void setMenuWidth(MenuWidth w) { m_menuWidth = w; m_fitDirty = true; }
    // How wide the menus are.
    const MenuWidth& menuWidth() const { return m_menuWidth; }

    // --- State ---------------------------------------------------------
    Page page() const { return m_page; }
    // True while any menu page shows.
    bool menuOpen() const { return m_page != Page::None; }
    // What scripts hear as the menu (hook "Menu"): open, but not while the HUD layout editor is up, which shows the
    // game's HUD to move (KD's notes stepped aside and the editor showed empty boxes, n107).
    static bool menuCoversGame(bool open, bool editingHud) { return open && !editingHud; }
    /// Whether a menu covers the game now (open, and not the HUD layout editor, which shows the game's HUD).
    bool coversGame() const { return menuCoversGame(menuOpen(), m_hudEditing); }
    // True while the menu is on screen: open, and not stepped aside (hidden).
    bool menuShown() const { return m_shown; }
    // True on the title, the modes page or the Play online page (all reached from the title, the game frozen behind them).
    bool onTitle() const { return m_page == Page::Title || m_page == Page::Modes || m_page == Page::Online; }
    // Opens the pause menu (as Start would).
    void openPause();
    // Back to the game from any page.
    void closeMenu();
    void quitGame(); // Quit: onQuit first, else the window closes
    // Goes back to the title page (forgetting the pages that led here).
    void showTitle();
    // Into the game, as a player's "Play" would: from the title, Play (straight in, or the modes page when the game has
    // modes); from any other page, back to the game. False when no menu was open. The editor's Ctrl+G and F5 use it.
    bool play();
    // True when connected or hosting (or what the game's `online` says).
    bool isOnline() const;
    // isOnline(), or still joining / waiting to try the join again: a menu never freezes the game then.
    bool netBusy() const;

    // The settings in use (shared with SettingsModule when the game has
    // one) and saving them.
    EngineSettings& engineSettings();
    // Applies the settings in use now (display, sound, controls the player expects).
    void applySettings();
    // Writes the settings file; false (and logged) when it can't.
    bool saveSettings();

    // --- Pure helpers, public for the tests ---------------------------
    // What a controls row edits: keyboard and mouse, or a controller.
    enum class DeviceClass : uint8_t { KeyboardMouse, Controller };
    // True when `source` belongs to that device class.
    static bool sourceIs(DeviceClass cls, const InputSource& source);
    // Replaces the action's bindings of that device class with one
    // binding of `source` (keeping the first old binding's trigger and
    // modifiers off). Other devices' bindings stay. False when the action
    // doesn't exist or the source is of the other class.
    static bool rebind(InputMap& map, const std::string& action, DeviceClass cls, const InputSource& source);
    // The full-screen bindings table (Kees, after Escape from Tarkov's): two keys per action and
    // a press type. The action's bindings of that device class, in order (slot 0 is the first key).
    static std::vector<size_t> slotsOf(const InputMap& map, const std::string& action, DeviceClass cls);
    // Puts `source` in that slot (0 or 1), in place, keeping the press type; a slot past the end
    // adds a binding. False when the action doesn't exist or the source is of the other class.
    static bool rebindSlot(InputMap& map, const std::string& action, DeviceClass cls, const InputSource& source, int slot);
    // Empties a slot. False when there was nothing in it.
    static bool clearSlot(InputMap& map, const std::string& action, DeviceClass cls, int slot);
    // Press, release, hold, tap, double tap or toggle, for every binding of that device class.
    static bool setPressType(InputMap& map, const std::string& action, DeviceClass cls, Trigger trigger);
    // The press types a player can pick, in the table's order.
    static const std::vector<Trigger>& pressTypes();
    static const char* pressTypeName(Trigger trigger); // "Press", "Double tap", ...
    // Whether an action's words hold what was typed (any case), for the table's search.
    static bool searchMatches(const std::string& label, const std::string& category, const std::string& search);
    // The actions a player can remap simply: Button actions outside the
    // menus (ui.*, panel.*, shell.*) and outside debug categories.
    // developerPanels false leaves out "panels" (a sent game's developer panels
    // stay shut, khy::debugToolsAllowed, so no key of theirs is offered).
    static std::vector<std::string> remappable(const InputMap& map, bool developerPanels = true);
    // Frame cap choices and the index of a cap (0 = off).
    static const std::vector<int>& frameCaps();
    // The index in frameCaps() of a cap (0 = off).
    static int frameCapIndex(float fps);
    // Shows the menu document closed. Show() makes a document visible, so the menu is hidden after it: hidden first, its
    // dimmed backdrop stayed over the game and every other UI while no menu was open.
    static void showClosed(ui::Document doc);
    // Sizes the menu document's rows (.item, .text under #rows) and its box
    // (#menu) to fit their text as MenuWidth says, and returns the row width
    // in dp. A value element with a data-options attribute (options split by
    // '\n', a Choice row) is sized for its widest option, so cycling through
    // them doesn't make the menu jump.
    // G408: moves the menu box down so its top is at `belowPx` (the frame-rate readout's bottom), when the stylesheet's place would be
    // under it, and shortens it to keep its bottom edge. Returns the pixels it was moved to, or -1 when it was already clear.
    static int placeMenuBelow(ui::Document doc, int belowPx);
    // Puts the menu box back where the stylesheet has it.
    static void placeMenuAtRest(ui::Document doc);
    // Sizes the menu box to fit its labels and values (w.grow measures them on one line first); returns the width in use.
    static float fitMenuWidth(ui::Document doc, const MenuWidth& w);
    // Whether the Settings and Controls pages fill the screen (tabs on top, rows on the left,
    // a pane on the right that explains the focused row, shows every choice, a controller map
    // or the touch layout) rather than the side panel. `layout` is graphics.menuLayout
    // ("auto", "side", "full"); automatic is full screen on a landscape screen at least
    // 1100dp wide that isn't a phone. The menu's dp: the safe area over the dp ratio.
    static bool wideMenu(const std::string& layout, UiProfile profile, float widthDp, float heightDp);
    // The menu document's RML (for the tests).
    static const char* menuRml();
    // The line at the bottom of the menu: how to use it with what the player holds.
    // Keyboard and Controller give prompt text ({key:Up}, {ui.accept}: InputModule::promptText
    // turns it into glyphs); Touch gives plain words, because pad chips ("Up choose, Left
    // change") mean nothing to a finger and a touch screen draws {ui.*} as tappable buttons.
    enum class HintDevice : uint8_t { Touch, Keyboard, Controller };
    // The bottom line's text for `device`: on the bindings table or not, a settings page or not, with Back or not.
    static std::string menuHintText(HintDevice device, bool bindings, bool settingsPage, bool canGoBack);

private:
    // One line of a menu page: what kind it is, its words, where its value lives, and its elements on the page.
    struct Row {
        // Heading, text and note rows only show; sliders, choices, toggles, buttons and bindings take the focus.
        enum class Kind : uint8_t { Heading, Text, Note, SliderF, SliderI, Choice, Toggle, Button, Binding } kind = Kind::Button;
        std::string label;
        std::string hint; // shown under the menu while the row has the focus
        // A red line under the hint while the row has the focus (the device profile's "may struggle, at your own risk", khy/DeviceProfile.h).
        std::function<std::string()> warn;
        std::function<std::string()> live;
        std::function<float*()> f;
        std::function<int*()> i;
        std::function<bool*()> b;
        float min = 0.0f, max = 1.0f, step = 0.0f;
        std::string format;
        std::vector<std::string> options;
        std::function<void()> onChange;
        std::function<bool()> visible;
        // Shown greyed out with this instead of a value, and passed over (docs/plans/rhi.md R4:
        // what the GL tier can't do, "Vulkan only").
        std::string locked;
        // A choice's options this machine can't run (G149), beside `options`: "" or why. Passed over by Left / Right,
        // shown greyed out with the reason in the pane's list.
        std::vector<std::string> optionLocked;
        std::string action; // Binding rows
        // What the full-screen layout's right pane shows besides the row's words: a map of the
        // controller's buttons, of the keyboard and mouse, both, or the on-screen touch controls.
        enum class Detail : uint8_t { None, Controller, Keyboard, Both, Touch } detail = Detail::None;
        ui::Element el = nullptr;
        ui::Element value = nullptr;
        ui::Element value2 = nullptr; // full screen, a Binding row: the second key
        ui::Element value3 = nullptr; // and the press type
        ui::Element countEl = nullptr; // a Choice row: where its option is in the list, "2/4"
        std::string shown2, shown3, shownCount;
        std::string category;           // Binding rows: the action's, for the search
        ui::Element fill = nullptr;
        std::string shown;
        float shownFill = -1.0f;
        // True when the row can take the focus: not a heading, text or note, and not locked.
        bool focusable() const { return kind >= Kind::SliderF && locked.empty(); }
    };
    // A settings section the game added: its title, the tab it is on, and its rows.
    struct Section {
        std::string title;
        SettingsTab tab = SettingsTab::Game;
        Rows rows;
    };
    // A catalog or game setting's row: its value through accessors on the settings.
    void addSettingRow(const SettingInfo& info, EngineSettings& s, const MachineCaps* caps);
    // Adds the rows of settings tab `tab`: the catalog's settings, the game's own, then its sections (Vulkan-only ones greyed on GL).
    void addSettingsTab(SettingsTab tab, EngineSettings& s);
    // True when tab `tab` has anything to show (empty tabs are skipped).
    bool tabHasRows(SettingsTab tab) const;
    // The next (+1) or previous (-1) settings tab; on the bindings table, keyboard and mouse or controller.
    void switchTab(int direction);
    // A setting changed: apply it, and for a display change start the 15 s keep-or-go-back question.
    void settingChanged(const std::string& key, bool display);
    // Answers that question: keep the new display settings, or put the old ones back.
    void confirmDisplay(bool keep);
    // The settings-catalog entry for one of the game's own settings.
    SettingInfo gameSettingInfo(const GameSetting& g);
    // The game's own setting with this key, or null.
    const GameSetting* findGameSetting(const std::string& key) const;
    // Reads the game's own settings' values from `s` (their defaults when missing).
    void loadGameValues(const EngineSettings& s);
    // The mouse moved over `target`: its row takes the focus.
    void onHover(ui::Element target);
    // The settings page's tab bar, with the keys or buttons that switch tabs.
    std::string tabsRml() const;
    friend class Rows;

    // Opens `page` (None closes the menu), freezing the game and turning game input off while it is open.
    void setPage(Page page);
    // Makes the shown page's rows and document again.
    void buildPage();
    // Updates the shown page: rows that came or went, values, the hint line, the layout when the window changed.
    void refresh();
    // Reads the menu's keys and buttons for this frame (up/down, left/right, accept, back, tabs) with key repeat.
    void input(float dt);
    // Moves the focus to the next (+1) or previous (-1) row that can take it, wrapping round.
    void move(int direction);
    // Steps the focused row's value: a slider by its step, a choice to the next option, a toggle flips.
    void change(int direction);
    // Presses the focused row: flips a toggle, runs a button, starts a binding capture.
    void press();
    // Back: ends a capture, saves changed settings, and goes to the page before (or closes the menu).
    void back();
    // A mouse press (`down`) or click on `target`: rows, tabs, arrows, the display question, slider drags.
    void onClick(ui::Element target, float mouseX, bool down);
    // Sets slider row `row` from where the mouse is along its bar.
    void setSliderFromMouse(size_t row, float mouseX);
    // True when the row shows now (its showIf says so, and a live text row has words).
    bool rowVisible(const Row& r) const;
    // Adds a row to the shown page.
    void addRow(Row row);
    // Adds the game rows at `indices` in `source` to the shown page.
    void addGameRows(const std::vector<Row>& source, const std::vector<size_t>& indices);
    // Waits for the next key or button to bind to `action`.
    void startCapture(const std::string& action);
    // Binds `source` to the waiting action for every player (null: cancelled).
    void finishCapture(const InputSource* source);
    // Hands an input event to the capture: Esc cancels, else a key or button of the shown device binds.
    void captureEvent(const InputEvent& e);
    // Turns the players' "game" input context on or off (off: nothing stays held while the menu is up).
    void setGameInput(bool enabled);
    // Defines the shell.pause action so a game's hints can show its button.
    void definePauseAction();
    // Pauses or resumes the Application for the menu (never undoing someone else's pause).
    void setFrozen(bool frozen);
    // Loads settings.json and applies it (unless SettingsModule already did).
    void loadSettings();
    // What `action` is bound to on the shown device, as prompt text.
    std::string bindingText(const std::string& action) const;
    // The same for device class `cls`.
    std::string bindingText(const std::string& action, DeviceClass cls) const;
    // True when the settings or controls page should be laid out full screen (wideMenu for this window).
    bool wantWide();
    // The full-screen layout's right pane (GameShellDetail.cpp).
    std::string detailRml() const;
    // The right pane's controller picture with `action`'s buttons lit (and the list of what each does).
    std::string controllerMapRml(const std::string& action, bool list = true) const;
    // The right pane's keyboard and mouse picture with `action`'s keys lit (and the list).
    std::string keyboardMapRml(const std::string& action, bool list = true) const;
    // The bindings table's cell: binding `slot` of `action` on `cls`, or a dash.
    std::string slotText(const std::string& action, DeviceClass cls, int slot) const;
    // True on the full-screen controls page: the bindings table.
    [[nodiscard]] bool bindingsView() const { return m_wide && m_page == Page::Controls; }
    // The bindings table's title and its keyboard / controller tabs.
    std::string bindingsHeadRml() const;
    // A picture of the touch controls as laid out on a phone held sideways.
    std::string touchPreviewRml() const;
    // Adds the TOUCH SCREEN rows to the controls page (edit the layout and its settings).
    void addTouchRows();
    // Adds the HUD rows to the Display tab when the game lets players move its HUD (UiModule::hudEditable).
    void addHudRows();
    // Prompt text ({key:Q}, {ui.accept}) turned into glyphs.
    std::string prompts(const std::string& text) const;
    // The device the controls page shows: keyboard and mouse, or controller.
    DeviceClass deviceClass() const;
    // On the title page, offline: looks for friends hosting this game (LAN search) every few seconds.
    void findFriends(float dt);
    // Row 83: asks the game's first server directory and this network again (the Play online page's Refresh, and on opening it).
    void refreshOnline();
    // Hides the menu and opens the touch layout editor over the frozen game.
    void startTouchEdit();
    // Hides the menu and opens the HUD layout editor over the frozen game (UiModule::editHud).
    void startHudEdit();

    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    LobbyModule* m_lobby = nullptr;
    DemoPanelModule* m_panel = nullptr;
    SettingsModule* m_settingsModule = nullptr;
    std::string m_title, m_subtitle, m_brand = branding::kEngineNameCaps;
    std::vector<Mode> m_modes;
    std::vector<Row> m_gameRows; // what Rows add; copied into a page when it's built
    Rows m_pauseRows{ *this };
    std::vector<std::unique_ptr<Section>> m_sections;
    std::function<void()> m_advanced;
    bool m_startOnTitle = true;
    bool m_onlinePage = true;            // the title's Play online (setOnlinePage)
    std::string m_onlineShown;           // what the Play online page shows now (the list's words): drawn again when it changes
    bool m_hidden = false, m_shown = false; // hidden() as of this frame; the document is on screen
    // Shows or hides the menu's document for the page and hidden(), and logs when that changes.
    void showMenu();
    // hidden() changed since the last frame: the menu steps aside or comes back.
    void stepAside();

    EngineSettings m_settings;
    std::string m_settingsPath = "settings.json";
    std::unique_ptr<bool[]> m_modOn; // the Mods page's toggles, one per pack found (ENG-G14)
    int m_controlsDevice = 0;    // 0 keyboard and mouse, 1 controller
    SettingsTab m_settingsTab = SettingsTab::Display;
    std::vector<std::unique_ptr<int>> m_choiceIndex; // the shown index of each choice row on the page
    std::vector<GameSetting> m_gameSettings;
    std::vector<std::string> m_hiddenSettings; // hideSetting: keys, or prefixes ending in '*'
    // Where a game setting's value lives while the menu edits it (one of b, f or i by its type).
    struct CustomValue { bool b = false; float f = 0.0f; int i = 0; };
    std::map<std::string, std::unique_ptr<CustomValue>> m_customValues;
    float m_confirmLeft = -1.0f;  // seconds until a display change goes back, or < 0
    EngineSettings::Graphics m_confirmBefore;
    bool m_confirmShown = false;
    std::string m_confirmText;
    std::string m_aboutShown;
    bool m_warnedShown = false; // the "warned" class of the page (a device warning showing)
    int m_rescroll = 0;         // frames left to bring the focused row back into view after the menu changed height
    bool m_mouseMoved = false;    // this frame: the hint follows the mouse only when it moves
    // How far the mouse went lately (px, leaking away at kHoverLeak px/s): a pointer that only jitters (a remote-play
    // virtual mouse, CB demo 13 Dec) never takes the highlight; one moved on purpose does at kHoverTravel px
    float m_mouseTravel = 0.0f;
    static constexpr float kHoverTravel = 12.0f;
    static constexpr float kHoverLeak = 40.0f;
    bool m_wide = false;          // the page is laid out full screen (wideMenu)
    std::string m_detailShown;
    bool m_openTouchEdit = false; // KHY_MAIN_MENU=touch: the touch layout editor
    bool m_openOnline = false;    // KHY_MAIN_MENU=online: the Play online page on the first frame
    int m_openFocus = -1;         // KHY_MAIN_MENU=settings:tab:n: the n-th row that does something
    int m_bindCol = 0;            // the bindings table: 0 first key, 1 second key, 2 press type
    int m_captureSlot = -1;       // the slot a capture fills; -1: every binding of the device (side panel)
    std::string m_search;         // typed on the bindings table
    int m_pressDir = 1;           // a click on a press type's left arrow steps it back
    std::string m_bheadShown, m_mapShown;
    // The key or mouse input clicked on the keyboard picture (Kees 2026-12-21: click a key, see what it does): 0 none,
    // 1 a key (m_pickCode = its scancode), 2 the mouse (1..5 buttons, 100 wheel, 101 moving it), 3 a spot on the controller
    // picture (its index there).
    int m_pickKind = 0, m_pickCode = 0;
    // Picks that key: the picture says what it does, and the focus goes to the first of its actions' rows (none: stays).
    void pickKeyboardInput(int kind, int code);
    // The same for spot `spot` on the controller picture (m_pickKind 3; GameShellDetail.cpp).
    void pickPadSpot(int spot);

    Page m_page = Page::None;
    std::vector<Page> m_stack;   // pages to go back to
    std::vector<Row> m_rows;     // the shown page's rows
    size_t m_focus = 0;
    bool m_dirty = true;
    bool m_frozen = false;       // we paused the Application
    bool m_gameInputOff = false;
    int m_players = 0;           // InputModule players last seen
    bool m_panelHidden = false;
    bool m_lobbySuspended = false;
    bool m_lobbyRowsAdded = false;
    bool m_touchEditing = false; // the Controls page is hidden while the touch layout is edited
    bool m_hudEditing = false;   // the Settings page is hidden while the HUD layout is edited
    bool m_openHudEdit = false;  // KHY_MAIN_MENU=hud: the HUD layout editor
    bool m_settingsChanged = false;
    bool m_menuWasOpen = false;  // what scripts last heard (hook "Menu")
    // The game's pages the open menu stepped aside (visibility hidden; a page whose <body> has class "over-menu" stays):
    // a scene card under the start menu read through it (G998). Back when the menu closes.
    std::vector<ui::Document> m_steppedAside;
    void stepGamePagesAside(); // hides them (each once, while a menu is open)
    void stepGamePagesBack();  // shows the ones it hid
    bool m_bindingsChanged = false;
    float m_titleAt = -1.0f;     // seconds until the title freezes the game behind it
    float m_openAt = -1.0f;      // KHY_MAIN_MENU=pause/settings/controls
    Page m_openPage = Page::None;
    std::string m_capture;       // the action waiting for a key or button, or empty
    float m_captureCooldown = 0.0f;

    ui::Document m_doc = nullptr;
    // The controller connected card: what it shows, its own document (above the game, under the menu), the game's look.
    ControllerNotice m_ctlNotice;
    ui::Document m_ctlDoc = nullptr;
    std::string m_ctlStyle;
    uint32_t m_ctlShownRef = 0;
    bool m_ctlShownConnected = true;
    // Builds the card's document (at init).
    void initControllerNotice(UiModule* ui);
    // Shows, fills, slides and hides the card (each frameStart).
    void stepControllerNotice();
    // The menu box starts under the frame-rate readout (G408): the pixels it was moved down to, and the page that was for (-1: not moved).
    int m_menuPushed = -1;
    Page m_menuPushedPage = Page::None;
    // Moves the menu box down under the frame-rate readout while the readout would cover it, back when it goes.
    void keepMenuUnderFpsReadout();
    int m_raiseIn = 5; // frames until the start menu goes over the documents the scripts open as they start
    std::string m_style, m_theme; // setStyle, setTheme
    ui::Element m_rowsEl = nullptr;
    long long m_dragRow = -1;
    // A finger on the menu (phone): a drag up or down scrolls the list, a drag along a slider moves it, a tap picks.
    // mode 0 = not decided yet, 1 = scrolling, 2 = sliding. It stays until the next press so the tap that follows a drag is ignored.
    bool m_fingerDown = false;
    int m_fingerMode = 0;
    float m_fingerX = 0.0f, m_fingerY = 0.0f, m_fingerScroll = 0.0f;
    long long m_fingerRow = -1; // the slider row whose knob the finger went down on, or -1
    float m_fingerGrab = 0.0f;  // where on the knob it took hold (UI pixels from the knob's middle)
    bool touchMenu() const; // the menu is for fingers (the prompt style is Touch)
    void keepMenuAboveHelp(); // the menu box ends above the help text (G420): its max height, set again when the page changes
    std::string m_helpKey;
    bool m_helpClamped = false;
    float m_held[2] = {}, m_repeatAt[2] = {}, m_vHeld[2] = {}, m_vRepeatAt[2] = {};
    std::string m_hintShown;
    MenuWidth m_menuWidth;
    bool m_fitDirty = true;
    int m_fitWidthPx = 0;
    float m_fitDp = 0.0f;

    struct HostedGame {          // a friend hosting this game, on the title
        std::string label, address;
        uint16_t port = 0;
        bool operator==(const HostedGame&) const = default;
    };
    std::vector<HostedGame> m_friends;
    [[maybe_unused]] float m_searchIn = 0.0f; // seconds until the title searches again (read only with networking)
};

} // namespace khy
