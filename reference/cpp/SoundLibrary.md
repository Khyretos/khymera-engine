# khy/SoundLibrary.h

Recorded sounds for the engine's sound events (task 145, docs/AUDIO.md "Sound library"): an impact on metal, a footstep on dirt, a menu click, a rifle shot, the night ambience. Each event names a few files from the sound packs on this machine; playing the event picks one of them, so ten bullets hitting a wall don't all sound the same.

- `class SoundLibrary`: A file from a folder that must never be used (isForbidden: a rip of a commercial game's sounds) is refused when the mapping loads, with an error in the log; tools/ci/check_sound_events.py fails the build on it.
- `struct Event`: 
- `struct Pack`: A sound pack: its licence and whether it may go out in a game.
- `struct Pick`: A sound picked for an event: its file, gain and pitch.
- `[[nodiscard]] bool load(const nlohmann::json& data, const std::filesystem::path& root, std::string* error = nullptr, const std::filesystem::path& file = {})`: From the parsed mapping (khy::datafile reads YAML or JSON into JSON). `root`: what the paths are relative to. False with `error` when the data isn't a mapping; refused files are not an error (refused() lists them). `file`: where `data` came from, so a bad value is named with its line.
- `[[nodiscard]] bool loadFile(const std::filesystem::path& file, std::string* error = nullptr)`: A mapping file (.yaml, .yml, .json); the root is its folder.
- `void clear()`: 
- `static std::string findMappingFile(const std::string& executableDir = {})`: The mapping on this machine: $KHY_SOUNDS_DIR/sound_events.yaml (or .yml, .json), else the same in the nearest assets/sounds up from the working folder or `executableDir`. Empty when there is none.
- `static bool isForbidden(std::string_view path)`: True for a path under a folder whose sounds must never be used.
- `const Event* find(std::string_view event) const`: The event, or the nearest more general one that has files; null when none.
- `Pick pick(std::string_view event, float intensity = 0.5f, uint32_t seed = 0)`: One file of `event` for this play. The same seed picks the same file and pitch (replays); seed 0 takes the next of an internal sequence that never repeats the last file of an event with two or more.
- `bool empty() const`: True when there are no events.
- `const std::map<std::string, Event, std::less<>>& events() const`: The events and their sounds.
- `const std::map<std::string, Pack, std::less<>>& packs() const`: The packs.
- `const std::filesystem::path& root() const`: The folder the sounds are in.
- `const std::string& file() const`: The file the library was read from.
- `const std::vector<std::string>& refused() const`: Paths the mapping named but isForbidden refused.
- `std::vector<std::string> allFiles() const`: Every file the events name (files and heavy), each once, sorted, relative to root(): what a release cooks (khy_cook --sounds).
- `static std::string packOf(std::string_view file)`: The pack a file belongs to: its first folder ("lolurio .../WAV/x.wav" -> "lolurio ..."), as tools/sounds/map_sounds.py lays them out.
- `std::vector<std::string> credits() const`: The credit lines of the packs the events use, sorted, each once.
- `static std::string eventPart(std::string_view name)`: "Toggle on" -> "toggle_on", "Default" -> "default": material and earcon names as event parts.
