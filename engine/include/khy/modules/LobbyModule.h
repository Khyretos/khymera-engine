#pragma once
// Learned from (idea only, nothing copied): Godot's Theme (https://docs.godotengine.org/en/stable/classes/class_theme.html)
// and Unity's USS (https://docs.unity3d.com/Manual/UIE-USS.html): a game restyles an engine page with its own sheet.

#include "khy/ButtonPrompts.h"
#include "khy/InputEvent.h"
#include "khy/InputDevices.h"
#include "khy/Lobby.h"
#include "khy/Module.h"
#include "khy/ui/Page.h"
#include <array>

#include <map>
#include <memory>
#include <string>
#include <vector>


namespace khy {

class InputModule;

// The start menu and "press A to join" for local multiplayer games: a
// khy::Lobby fed from every connected controller and the keyboard, shown
// with RmlUi (four player cards along the bottom, player 1's with the
// game's settings and Start), plus toasts that also show during the game
// ("Controller connected: press A to join"). The game draws whatever it
// likes behind it (Climb Race lines the climbers up) and reads the result.
// See docs/LOBBY.md.
//
//   auto& lobby = app.addModule<khy::LobbyModule>("my_game_lobby.json");
//   // in the game's init():
//   lobby.lobby().addLookField({ "colour", "Colour", { "Sky", "Ember" }, { ... } });
//   lobby.load();            // last time's looks and settings
//   // every frame while the menu is up:
//   if (lobby.lobby().takeStart()) { lobby.close(); lobby.applyInput(); startGame(); }
//
// Other modules add rows to player 1's settings with lobby().addOption()
// (the network thread's "Host game" / "Join game" go there).
//
// Headless / demo switch (developer builds): KHY_LOBBY_JOIN=<n> joins the
// first n connected controllers as players 2.. at startup (with
// KHY_VIRTUAL_INPUT=pad,pad for screenshots of a full lobby).
class LobbyModule : public Module {
public:
    // Keeps its looks and settings in `path` (load() and save()).
    explicit LobbyModule(std::string path = "lobby.json");
    // Default.
    ~LobbyModule() override;
    // "Lobby".
    const char* name() const override { return "Lobby"; }
    // Runs on the GL tier too: its menu is an RmlUi page, drawn on both.
    bool drawsOnGlTier() const override { return true; }
    // Input (required: joining and picking) and UI (the menu and toasts).
    std::vector<ModuleDependency> dependencies() const override;
    // Hides the touch sticks while the lobby has the screen and builds the menu.
    void init(Application& app) override;
    // Reads the controllers (joins, leaves, presses), runs the lobby, keeps players' devices assigned and redraws the menu when it changed.
    void update(const UpdateContext& ctx) override;
    // A tap or click on a row or key, and typing into a text row.
    void onInput(const InputEvent& event) override;
    // Closes the menu document.
    void shutdown() override;

    // The lobby.
    Lobby& lobby() { return m_lobby; }
    // The big line over the menu, and the one under it ({a}, {start}, ...:
    // button prompts, see ButtonPrompts::format).
    void setTitle(std::string title, std::string subtitle = {});
    // The game's own look for the menu (like a Godot Theme or a Unity USS file): RCSS that is read
    // after the built-in sheet, so its rules win. Rules can hang off a theme class (setTheme) to give
    // one game several looks. The page is rebuilt when it changes.
    void setStyle(std::string rcss);
    // The class on the menu's root element (`#lobby`), for rules such as `.site .card { ... }`; "" for none.
    void setTheme(std::string theme);
    const std::string& theme() const { return m_theme; } // as setTheme left it

    // The menu screen: open, or closed for the game (toasts still show,
    // and controllers can still join).
    void open();
    // Closes the menu (see open()).
    void close();
    // Whether the menu is open.
    bool isOpen() const { return m_lobby.isOpen(); }
    // Hidden and deaf while another menu has the screen (GameShellModule's
    // title and pause menu): no presses reach the lobby, and the press
    // that closes that menu doesn't land here either.
    void setSuspended(bool suspended);
    // Whether another menu has the screen (see setSuspended).
    bool suspended() const { return m_suspended; }

    // Walking about in the lobby (a game with a lobby room turns it on; Kees 2026-11-29 G153 "walk-around
    // lobby room", 2026-12-01 "feel like a fun interaction"). Y on a pad / Tab on the keyboard toggles a seat
    // between its menu and its body: while walking, the left stick / WASD moves (roamMove) and A / F / Space
    // acts (takeRoamAction: a slap, a throw); the d-pad and the arrow keys still drive the menu, Enter still
    // confirms. The game moves the bodies (scripts read these through its own binding).
    void setRoamAllowed(bool allowed);
    // True when players may walk about in the lobby room.
    bool roamAllowed() const { return m_roamAllowed; }
    // True while that seat's player walks about.
    bool roaming(int seat) const;
    // Lets that seat's player walk about, or back to the card.
    void setRoaming(int seat, bool on);
    // The seat's walk stick, -1..1 each way (x right, y forward), dead zone taken out; zero when not walking.
    glm::vec2 roamMove(int seat) const;
    // Whether the seat pressed its act button since the last call (each press is taken once).
    bool takeRoamAction(int seat);

    // One InputModule player per joined seat, in seat order, each on its
    // own devices; kept up to date as controllers come and go. Call it
    // when the game starts (players who join later are added the next
    // time, so a race in progress keeps its split screen).
    void applyInput();
    // The InputModule player of a seat since the last applyInput (-1: none).
    int playerOf(int seat) const;
    // How many InputModule players applyInput() made.
    int players() const { return static_cast<int>(m_applied.size()); }

    // Flight sticks (and any other joystick SDL doesn't know as a gamepad:
    // a HOTAS, a wheel) join and take a seat like a controller: the
    // trigger (button 1) is A, button 2 is B, the hat or the stick moves
    // through the rows. Off by default (a flight stick has no business in
    // a climbing game); call before the first frame.
    void setFlightSticks(bool enabled) { m_flightSticks = enabled; }
    // Whether flight sticks take seats.
    bool flightSticks() const { return m_flightSticks; }
    // Is this device one the lobby seats (a gamepad; a joystick with
    // setFlightSticks)?
    bool seatable(const InputDevices::Device& d) const;

    // Reads the lobby's settings from a file.
    bool load();
    // Saves them to a file.
    bool save() const;

private:
    // A pad's (or the keyboard's) buttons held last frame and the time to the next direction repeat.
    struct Held {
        unsigned bits = 0;
        float repeat = 0.0f;
        bool seen = false; // read once: what a controller holds when it first shows up is not a press (G742)
    };
    // Lists the connected pads and keyboards/mice; controllers that came or went join or leave.
    void readDevices(float dt);
    // The lobby's presses from the buttons down now: new ones and taps, directions repeating while held (after 0.4 s, every 0.14 s).
    Lobby::Press pressFrom(unsigned now, Held& held, unsigned tapped, float dt) const;
    // Gives each applied player its seat's devices.
    void assignDevices();
    // Loads the lobby page (when the UI runs).
    void buildUi();
    // Fills the page from the lobby when it or the prompts changed.
    void refreshUi();
    void updateOnline(); // the other machines' players (NetModule) into the lobby
    // Button prompts (Xelu glyphs, khy/ButtonPrompts.h) as RmlUi markup.
    PromptStyle seatStyle(int seat) const;
    // A named button's picture for `style`, as RmlUi markup.
    std::string glyph(PromptStyle style, const std::string& name) const;
    // `text` with its {action} prompts as pictures for `style`.
    std::string promptText(PromptStyle style, const std::string& text) const;

    std::string m_path;
    Application* m_app = nullptr;
    InputModule* m_input = nullptr;
    Lobby m_lobby;
    std::vector<int> m_applied;              // seat of each InputModule player
    std::vector<uint32_t> m_pads, m_keyboardMice;
    std::map<uint32_t, Held> m_held;         // per pad; 0 = the keyboard
    std::map<uint32_t, unsigned> m_tapped;   // pressed (and maybe let go) since the last frame
    bool m_firstFrame = true;
    uint64_t m_shownRevision = 0;
    uint32_t m_shownPromptSerial = 0;
    PromptStyle m_joinStyle = PromptStyle::Xbox; // the controller last plugged in or pressed
    bool m_flightSticks = false;
    bool m_suspended = false;
    bool m_roamAllowed = false;
    std::array<bool, Lobby::kMaxSeats> m_roam{};       // the seat walks about (setRoaming)
    std::array<glm::vec2, Lobby::kMaxSeats> m_roamMove{};
    std::array<int, Lobby::kMaxSeats> m_roamActs{};    // act presses not taken yet
    std::array<bool, Lobby::kMaxSeats> m_roamActHeld{}, m_roamToggleHeld{};
    void readRoam(int seat, glm::vec2 stick, bool act, bool toggle); // one seat's walk input, this frame
    int m_deafFrames = 0; // after a suspension: buttons still held from the other menu aren't presses
    void noteJoinDevice(const InputDevices::Device& d); // "press A" / "pull the trigger" for this one
    std::string m_title, m_subtitle;
    std::string m_style, m_theme; // setStyle, setTheme

    // One row of a seat's card as the page shows it.
    struct RowView {
        std::string label, value, swatch = "#00000000"; // swatch: always a colour (RmlUi styles hidden rows too)
        bool hasSwatch = false;
        bool focused = false, action = false, start = false, arrows = false;
        bool empty = false; // a text row showing its placeholder
        std::string count;  // where the value is in its list ("2/4", DemoPanelModule::positionText); shown with the buttons
    };
    // One key of the on-screen keyboard.
    struct KeyView {
        std::string label;
        bool focused = false, wide = false;
    };
    // One row of those keys.
    struct KeyRowView {
        std::vector<KeyView> keys;
    };
    // One seat's card: who is there, on what device, and their rows.
    struct SeatView {
        bool joined = false, you = false, unplugged = false, waiting = false;
        std::string name, device, accent, prompt;
        std::vector<RowView> rows;
    };
    // A player on another machine.
    struct OnlineView {
        std::string name, tag, look, accent;
    };
    // Everything the page shows.
    struct View {
        bool open = true;
        std::vector<OnlineView> online;
        std::string title, subtitle, hint;
        std::vector<SeatView> seats;
        std::vector<std::string> toasts;
        bool typing = false; // player 1 is typing into a text row
        std::string typingLabel, typingText, typingHint;
        std::vector<KeyRowView> keys;
    };
    bool m_textInput = false; // SDL text input is on (while typing)
    View m_view;
    std::unique_ptr<ui::Page> m_page; // the menu (khy_lobby): m_view as page values
    ui::Document m_doc;
    bool tapAt(float x, float y); // window points; true when it hit a row or a key
};

} // namespace khy
