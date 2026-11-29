#pragma once

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

// Recorded sounds for the engine's sound events (task 145, docs/AUDIO.md
// "Sound library"): an impact on metal, a footstep on dirt, a menu click,
// a rifle shot, the night ambience. Each event names a few files from the
// sound packs on this machine; playing the event picks one of them, so
// ten bullets hitting a wall don't all sound the same.
//
// The mapping is a data file, never paths in code:
//
//   # assets/sounds/sound_events.yaml (the files sit next to it)
//   version: 1
//   packs:
//     Shapeforms Audio Free Sound Effects:
//       licence: Shapeforms Audio License Agreement.pdf
//       ship: packed         # packed / check / no: may it go out in a release
//       credit: ...          # the line SOUND_CREDITS.txt carries, when the licence asks
//   events:
//     impact.metal:
//       files: [Shapeforms Audio Free Sound Effects/Hit/metal_01.wav, ...]
//       heavy: [...]         # used instead from `heavyFrom` intensity up
//       gain: 0.8
//     ui.focus: [lolurio Free Cozy Game UI SFX Pack/hover.wav]   # a list alone is fine
//
// Event names are dotted, most general first; asking for one the file
// doesn't have falls back a level ("impact.metal.big" -> "impact.metal"
// -> "impact"). Paths are relative to the mapping file's folder.
//
// The packs themselves are paid or licensed: like the Synty packs they
// stay on the developer's machine (assets/sounds/, ignored by git) and are
// found at run time: KHY_SOUNDS_DIR, then assets/sounds up the folder
// tree (findMappingFile). tools/sounds/map_sounds.py builds the mapping
// from a folder of pack zips and unpacks only the files it chose.
//
// A file from a folder that must never be used (isForbidden: a rip of a
// commercial game's sounds) is refused when the mapping loads, with an
// error in the log; tools/ci/check_sound_events.py fails the build on it.
class SoundLibrary {
public:
    struct Event {
        std::vector<std::string> files;   // relative to root()
        std::vector<std::string> heavy;   // from heavyFrom intensity up, when not empty
        float heavyFrom = 0.6f;
        float gain = 1.0f;
        float pitchJitter = 0.04f;        // each play is up to this much higher or lower (0.04 = 4%)
    };
    // A sound pack: its licence and whether it may go out in a game.
    struct Pack {
        std::string licence;  // the licence file or a short note
        // "packed" (or "yes"): may go out inside a game, cooked, never as
        // loose files; "check": say where it came from before a release;
        // "no": never in a release (khy_cook --sounds leaves it out).
        std::string ship;
        std::string credit;   // the line a release's SOUND_CREDITS.txt carries; empty when none is asked
        std::string note;
    };
    // A sound picked for an event: its file, gain and pitch.
    struct Pick {
        std::string path;     // absolute; empty when the event has no file
        float gain = 1.0f;
        float pitch = 1.0f;
    };

    // From the parsed mapping (khy::datafile reads YAML or JSON into
    // JSON). `root`: what the paths are relative to. False with `error`
    // when the data isn't a mapping; refused files are not an error
    // (refused() lists them).
    // `file`: where `data` came from, so a bad value is named with its line.
    [[nodiscard]] bool load(const nlohmann::json& data, const std::filesystem::path& root, std::string* error = nullptr, const std::filesystem::path& file = {});
    // A mapping file (.yaml, .yml, .json); the root is its folder.
    [[nodiscard]] bool loadFile(const std::filesystem::path& file, std::string* error = nullptr);
    void clear();

    // The mapping on this machine: $KHY_SOUNDS_DIR/sound_events.yaml (or
    // .yml, .json), else the same in the nearest assets/sounds up from the
    // working folder or `executableDir`. Empty when there is none.
    static std::string findMappingFile(const std::string& executableDir = {});
    // True for a path under a folder whose sounds must never be used.
    static bool isForbidden(std::string_view path);

    // The event, or the nearest more general one that has files; null when none.
    const Event* find(std::string_view event) const;
    // One file of `event` for this play. The same seed picks the same
    // file and pitch (replays); seed 0 takes the next of an internal
    // sequence that never repeats the last file of an event with two or more.
    Pick pick(std::string_view event, float intensity = 0.5f, uint32_t seed = 0);

    // True when there are no events.
    bool empty() const { return m_events.empty(); }
    // The events and their sounds.
    const std::map<std::string, Event, std::less<>>& events() const { return m_events; }
    // The packs.
    const std::map<std::string, Pack, std::less<>>& packs() const { return m_packs; }
    // The folder the sounds are in.
    const std::filesystem::path& root() const { return m_root; }
    // The file the library was read from.
    const std::string& file() const { return m_file; }
    // Paths the mapping named but isForbidden refused.
    const std::vector<std::string>& refused() const { return m_refused; }

    // Every file the events name (files and heavy), each once, sorted,
    // relative to root(): what a release cooks (khy_cook --sounds).
    std::vector<std::string> allFiles() const;
    // The pack a file belongs to: its first folder ("lolurio .../WAV/x.wav"
    // -> "lolurio ..."), as tools/sounds/map_sounds.py lays them out.
    static std::string packOf(std::string_view file);
    // The credit lines of the packs the events use, sorted, each once.
    std::vector<std::string> credits() const;

    // "Toggle on" -> "toggle_on", "Default" -> "default": material and
    // earcon names as event parts.
    static std::string eventPart(std::string_view name);

private:
    std::map<std::string, Event, std::less<>> m_events;
    std::map<std::string, Pack, std::less<>> m_packs;
    std::map<std::string, size_t, std::less<>> m_last; // the last file index picked per event, for seed 0
    std::filesystem::path m_root;
    std::string m_file;
    std::vector<std::string> m_refused;
    uint32_t m_sequence = 0x2545F491u;
};

} // namespace khy
