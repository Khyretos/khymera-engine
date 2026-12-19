#pragma once

#include "khy/ColorLut.h"
#include "khy/Sky.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace khy {

struct Lighting;

// A mood: the sky, the sun, the fill light, fog, the colour look and
// exposure of a scene, in one small data file (JSON or YAML, khy::datafile).
// The engine ships a set in assets/moods/ (clear_day, golden_hour,
// sunset, dusk, night, overcast, misty_morning, stormy, ...), each with a
// CC0 sky from Poly Haven (assets/skies/); a game can add its own in a
// moods/ folder next to it. docs/MOODS.md has the whole format.
//
//   sky: { image: qwantani_late_afternoon }   # or zenith/horizon/ground colours
//   sun: { azimuth: 215, intensity: 3.2 }      # elevation and colour from the sky's own sun
//   fill: { color: "#8fa6d8", intensity: 0.3 }
//   fog: { density: 0.004, heightFalloff: 0.05 }
//   look: golden                               # or { slope, offset, power, saturation }
//   exposure: 1.1
//
// Colours are "#rrggbb" (sRGB, as a colour picker gives them) or
// [r, g, b] numbers (linear light, may go above 1).
struct Mood {
    std::string name;
    std::string title;
    std::string description;
    std::filesystem::path file; // where it was read from

    Sky sky;
    // The key light (Lighting::lights[0]). With an image sky that has a
    // sun, elevation (and colour, unless given) come from the picture and
    // the sky turns so its sun sits at `azimuthDegrees`.
    float sunAzimuthDegrees = 215.0f; // around from -z (north) towards +x (east)
    std::optional<float> sunElevationDegrees;
    std::optional<glm::vec3> sunColor;
    float sunIntensity = 2.5f;
    // A soft light from the opposite side (lights[1]); intensity 0 = off.
    glm::vec3 fillColor{0.55f, 0.65f, 0.85f};
    float fillIntensity = 0.0f;
    Fog fog;
    ColorGrade grade;
    // A colour LUT (`lut: name`, khy/ColorLut.h): assets/luts/<name>.cube or
    // next to the mood; null = none.
    std::shared_ptr<const ColorLut> lut;
    std::string lutName; // as the file names it (`lut: teal_orange`); empty = none
    float exposure = 1.0f;
    std::string ambience; // a looping sound's name (assets/ambience); empty = none
    // Clouds over a gradient sky (`clouds: 0.4`, 0 clear .. 1 overcast) drifting at `cloudWind` m/s (`cloudWind: 6`):
    // a sky that lives without a weather script (G264). 0 = none; a sky image keeps its own clouds.
    float clouds = 0.0f;
    float cloudWind = 4.0f;

    // Puts the mood into `lighting`: sky, lights[0] and [1], fog, grade,
    // exposure, the cloud layer. Other lights, shadows and the tone curve are left alone.
    void applyTo(Lighting& lighting) const;
};

// One frame of a mood's own clouds (Mood::clouds): they drift with cloudWind and slowly change shape. Leaves `look`
// alone when the mood has none, or when something else (a weather script) set another cover. True when it moved them.
bool driftMoodClouds(const Mood& mood, WeatherLook& look, float dt);

// Direction towards the sun (y up) from azimuth/elevation in degrees, and back.
glm::vec3 sunDirectionFrom(float azimuthDegrees, float elevationDegrees);
float azimuthOf(const glm::vec3& towardsSun); // 0..360 degrees, 0 = towards -z, 90 = towards +x

// Reads a mood from parsed data. `baseDir` resolves relative sky image
// paths. False with `error` for a bad value (the message names the field).
[[nodiscard]] bool parseMood(const nlohmann::json& data, const std::filesystem::path& baseDir, Mood& out, std::string* error = nullptr);

// Finds a mood by name ("golden_hour") or path ("moods/my_mood.yaml"):
// a path as given, then moods/<name> next to the running game, then
// assets/moods/<name>. Nothing with `error` when it isn't there or
// doesn't parse.
[[nodiscard]] std::optional<Mood> loadMood(const std::string& nameOrPath, std::string* error = nullptr);

// Who asks for a mood (Application::setMood). The game: its C++ setMood or
// Lua mood.set. A tool: the editor's Lighting panel, KHY_EDITOR_LOOK, undo.
enum class MoodAsker : unsigned char { Game, Tool };

// The KHY_MOOD rule (docs/MOODS.md, at the top): KHY_MOOD stands in for
// every mood the game asks for, at start and later; a tool's pick is the
// person's own choice, so it always goes through (KHY_EDITOR_LOOK=dusk with
// KHY_MOOD=night shows dusk). The mood to load for `asked`, or empty to keep
// the one that is loaded. `khyMood` is KHY_MOOD (empty when unset).
std::string moodToLoad(const std::string& asked, MoodAsker from, const std::string& khyMood);

// The names loadMood() can find, sorted.
std::vector<std::string> listMoods();

// The running game's own moods folder (<game>/moods, set by ScriptModule):
// looked in first by name, so a game's edited copy of an engine mood wins.
void setGameMoodFolder(const std::filesystem::path& folder);
const std::filesystem::path& gameMoodFolder(); // empty when no game set one

// Writes `edited` as a mood file at `to`, starting from the file it was
// read from (edited.file: comments, layout and every other field kept) and
// changing only the values the editor edits that differ from that file:
// title and description; exposure; sun azimuth, elevation, colour and
// intensity; fill colour and intensity; the sky (image or gradient colours,
// horizon falloff, sun disc, size and glow, yaw, intensity, how it lights the
// scene); fog (on or off, density, height falloff, height, max opacity, sun
// scatter, colour); the look (a preset's name when it is one, else slope,
// offset, power and saturation) and the LUT. Colours are written "#rrggbb"
// (sRGB) when they fit in 0..1, else [r, g, b] (linear). YAML only. False
// with `error` when it can't.
[[nodiscard]] bool saveMoodChanges(const Mood& edited, const std::filesystem::path& to, std::string* error = nullptr);

// Sky images and colour LUTs a mood in `moodDir` can name, as it would name
// them (no extension), sorted: next to the mood, in skies/ (luts/) beside its
// folder, then assets/skies (assets/luts).
std::vector<std::string> listSkyImages(const std::filesystem::path& moodDir);
std::vector<std::string> listLuts(const std::filesystem::path& moodDir); // the same for .cube looks (luts/)
// The path a mood in `moodDir` gets for sky image `name` (Sky::image), and
// back: the name to write for a path (its name when it resolves the same).
std::string findSkyImage(const std::string& name, const std::filesystem::path& moodDir);
std::string skyImageName(const std::string& path, const std::filesystem::path& moodDir); // the back way
// Reads LUT `name` as a mood in `moodDir` finds it. Null with `error` when it can't.
std::shared_ptr<const ColorLut> findMoodLut(const std::string& name, const std::filesystem::path& moodDir, std::string* error = nullptr);
// The preset ColorGrade::preset() names that `grade` is ("golden"), or "" when it is none of them.
std::string gradePresetName(const ColorGrade& grade);

} // namespace khy
