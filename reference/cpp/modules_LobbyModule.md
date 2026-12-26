# khy/modules/LobbyModule.h

Learned from (idea only, nothing copied): Godot's Theme (https://docs.godotengine.org/en/stable/classes/class_theme.html) and Unity's USS (https://docs.unity3d.com/Manual/UIE-USS.html): a game restyles an engine page with its own sheet.

- `class LobbyModule : public Module`: Headless / demo switch (developer builds): KHY_LOBBY_JOIN=<n> joins the first n connected controllers as players 2.. at startup (with KHY_VIRTUAL_INPUT=pad,pad for screenshots of a full lobby).
- `Lobby& lobby()`: The lobby.
- `void setTitle(std::string title, std::string subtitle = {})`: The big line over the menu, and the one under it ({a}, {start}, ...: button prompts, see ButtonPrompts::format).
- `void setStyle(std::string rcss)`: The game's own look for the menu (like a Godot Theme or a Unity USS file): RCSS that is read after the built-in sheet, so its rules win. Rules can hang off a theme class (setTheme) to give one game several looks. The page is rebuilt when it changes.
- `void setTheme(std::string theme)`: The class on the menu's root element (`#lobby`), for rules such as `.site .card { ... }`; "" for none.
- `const std::string& theme() const`: as setTheme left it
- `void open()`: The menu screen: open, or closed for the game (toasts still show, and controllers can still join).
- `void close()`: Closes the menu (see open()).
- `bool isOpen() const`: Whether the menu is open.
- `void setSuspended(bool suspended)`: Hidden and deaf while another menu has the screen (GameShellModule's title and pause menu): no presses reach the lobby, and the press that closes that menu doesn't land here either.
- `bool suspended() const`: Whether another menu has the screen (see setSuspended).
- `void setRoamAllowed(bool allowed)`: Walking about in the lobby (a game with a lobby room turns it on; Kees 2026-11-29 G153 "walk-around lobby room", 2026-12-01 "feel like a fun interaction"). Y on a pad / Tab on the keyboard toggles a seat between its menu and its body: while walking, the left stick / WASD moves (roamMove) and A / F / Space acts (takeRoamAction: a slap, a throw); the d-pad and the arrow keys still drive the menu, Enter still confirms. The game moves the bodies (scripts read these through its own binding).
- `bool roamAllowed() const`: True when players may walk about in the lobby room.
- `bool roaming(int seat) const`: True while that seat's player walks about.
- `void setRoaming(int seat, bool on)`: Lets that seat's player walk about, or back to the card.
- `glm::vec2 roamMove(int seat) const`: The seat's walk stick, -1..1 each way (x right, y forward), dead zone taken out; zero when not walking.
- `bool takeRoamAction(int seat)`: Whether the seat pressed its act button since the last call (each press is taken once).
- `void applyInput()`: One InputModule player per joined seat, in seat order, each on its own devices; kept up to date as controllers come and go. Call it when the game starts (players who join later are added the next time, so a race in progress keeps its split screen).
- `int playerOf(int seat) const`: The InputModule player of a seat since the last applyInput (-1: none).
- `int players() const`: How many InputModule players applyInput() made.
- `void setFlightSticks(bool enabled)`: Flight sticks (and any other joystick SDL doesn't know as a gamepad: a HOTAS, a wheel) join and take a seat like a controller: the trigger (button 1) is A, button 2 is B, the hat or the stick moves through the rows. Off by default (a flight stick has no business in a climbing game); call before the first frame.
- `bool flightSticks() const`: Whether flight sticks take seats.
- `bool seatable(const InputDevices::Device& d) const`: Is this device one the lobby seats (a gamepad; a joystick with setFlightSticks)?
- `bool load()`: Reads the lobby's settings from a file.
- `bool save() const`: Saves them to a file.
