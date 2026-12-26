# khy/Accessibility.h

What lets more people play (docs/ACCESSIBILITY.md): the switches from the player's settings, in one place every module can read, plus the screen reader hook. Language and captions live in khy/Localization.h and khy/Subtitles.h; remapping in khy/InputModule; UI size in EngineSettings::graphics.uiScale.

- `class Accessibility`: What lets more people play (docs/ACCESSIBILITY.md): the switches from the player's settings, in one place every module can read, plus the screen reader hook. Language and captions live in khy/Localization.h and khy/Subtitles.h; remapping in khy/InputModule; UI size in EngineSettings::graphics.uiScale.
- `struct Options`: What the player chose (from EngineSettings' accessibility settings).
- `static Accessibility& get()`: The process-wide instance. Tests make their own.
- `const Options& options() const`: The options.
- `void set(const Options& options)`: Replaces the options; listeners hear it when something changed.
- `void apply(const EngineSettings& settings)`: from the player's settings
- `bool reduceMotion() const`: no screen shake, motion blur or camera sway
- `bool highContrast() const`: UI white on black, thicker outlines
- `bool screenReader() const`: menus and notices are spoken
- `static glm::mat3 colorMatrix(const std::string& mode, float strength)`: Colour correction for the colour-blind (daltonisation, Machado et al. 2009): the 3x3 matrix, rows = output red, green, blue, applied to linear colour in the tone-map pass. It moves what a person cannot see into what they can; it does not simulate. Grey stays grey. Identity for "off" or strength 0; strength blends the matrix with the identity.
- `static std::vector<glm::vec4> colorMatrixRows(const std::string& mode, float strength)`: The three rows as the shader reads them (w = 1 when it is on).
- `static glm::vec3 correct(const glm::vec3& linear, const std::string& mode, float strength)`: The same correction on one colour, for tests and thumbnails.
- `void setAnnouncer(Announcer announcer)`: Sets what speaks announcements.
- `bool hasAnnouncer() const`: True when something speaks announcements.
- `bool announce(const std::string& text, bool interrupt = false)`: Said aloud when `screenReader` is on and an announcer is set, and kept in recent() either way. `interrupt` cuts off what is being said. Returns true when it went to the announcer.
- `std::vector<std::string> recent() const`: The last announcements, newest last (at most 16).
- `static Announcer systemSpeech()`: The system's speech where there is one: spd-say (speech-dispatcher) on Linux, say on macOS, SAPI (the Windows voices) on Windows. Empty (a null function) where there is none. The game UI (UiModule) installs it when no announcer is set. Looked for once; the probe and the speech run with their output sent to /dev/null, and the result is one line in our own log.
- `static Announcer speechProgram(const std::string& program)`: The same for a given program (spd-say's arguments on Linux, say's on macOS), not cached: what systemSpeech() uses, and what the tests use with a stand-in program.
- `int onChange(std::function<void()> callback)`: Called after set() changes something. Returns an id.
- `void removeOnChange(int id)`: stops onChange's listener `id`
- `void applyTextAndAccessibility(const EngineSettings& settings)`: What the player's settings say about words and access, applied everywhere they are read: the language (khy::Localization; KHY_LANGUAGE wins in a development build), the captions on or off, the accessibility switches. SettingsModule and the game menu call it when settings change.
