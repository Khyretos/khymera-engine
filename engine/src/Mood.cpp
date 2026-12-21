#include "khy/Mood.h"
#include "khy/CookedFile.h"
#include "khy/Isolation.h"

#include "khy/Application.h"
#include "khy/Concat.h"
#include "khy/DataFile.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <system_error>

namespace khy {

namespace fs = std::filesystem;

namespace {

float srgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

// "#rrggbb" (sRGB) or [r, g, b] (linear).
bool readColor(const nlohmann::json& v, const std::string& field, glm::vec3& out, std::string* error) {
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        if (s.size() == 7 && s[0] == '#' && std::all_of(s.begin() + 1, s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; })) {
            for (int i = 0; i < 3; ++i) out[i] = srgbToLinear(static_cast<float>(std::stoi(s.substr(toIndex(1 + i * 2), 2), nullptr, 16)) / 255.0f);
            return true;
        }
    } else if (v.is_array() && v.size() == 3 && std::all_of(v.begin(), v.end(), [](const nlohmann::json& x) { return datafile::isNumber(x); })) {
        out = glm::vec3(datafile::as<float>(v[0]), datafile::as<float>(v[1]), datafile::as<float>(v[2]));
        if (out.x >= 0.0f && out.y >= 0.0f && out.z >= 0.0f) return true;
    }
    if (error) *error = field + ": a colour is \"#rrggbb\" or [r, g, b] (0 or more)";
    return false;
}

bool readNumber(const nlohmann::json& obj, const char* key, const std::string& prefix, float& out, std::string* error,
                float lo = -1e9f, float hi = 1e9f) {
    auto it = obj.find(key);
    if (it == obj.end()) return true;
    // Any spelling: YAML keeps "0.900000", "9e-1" and "-.5" as text (khy/DataFile.h, task 160).
    const std::optional<double> n = datafile::numberOf(*it);
    if (!n || *n < double(lo) || *n > double(hi)) {
        if (error) {
            std::ostringstream msg;
            msg << prefix << key << ": a number";
            if (lo > -1e9f) msg << " from " << lo << " to " << hi;
            *error = msg.str();
        }
        return false;
    }
    out = static_cast<float>(*n);
    return true;
}

bool readVec3Or1(const nlohmann::json& obj, const char* key, const std::string& prefix, glm::vec3& out, std::string* error) {
    auto it = obj.find(key);
    if (it == obj.end()) return true;
    if (const std::optional<double> n = datafile::numberOf(*it)) {
        out = glm::vec3(static_cast<float>(*n));
        return true;
    }
    if (it->is_array() && it->size() == 3 && std::all_of(it->begin(), it->end(), [](const nlohmann::json& x) { return datafile::isNumber(x); })) {
        out = glm::vec3(datafile::as<float>((*it)[0]), datafile::as<float>((*it)[1]), datafile::as<float>((*it)[2]));
        return true;
    }
    if (error) *error = prefix + key + ": a number, or [r, g, b]";
    return false;
}

// Where a sky image name points: the name as a file next to the mood,
// then in a skies/ folder beside the mood's folder, then assets/skies/.
std::string resolveSkyImage(const std::string& name, const fs::path& baseDir) {
    std::vector<fs::path> candidates;
    const bool hasExt = fs::path(name).has_extension();
    const std::string file = hasExt ? name : name + ".hdr";
    candidates.push_back(baseDir / file);
    candidates.push_back(baseDir.parent_path() / "skies" / file);
    candidates.push_back(fs::path("assets") / "skies" / file);
    candidates.push_back(fs::path(file));
    std::error_code ec;
    for (const fs::path& c : candidates)
        if (fs::is_regular_file(c, ec)) return c.generic_string();
    return (fs::path("assets") / "skies" / file).generic_string(); // SkyResolver reports it missing
}

fs::path& gameMoods() {
    static fs::path dir;
    return dir;
}

// Where moods are looked up by name: the game's own (its folder's moods,
// then moods/ next to the executable), then the engine's.
std::vector<fs::path> moodFolders() {
    std::vector<fs::path> dirs;
    if (!gameMoods().empty()) dirs.push_back(gameMoods());
    dirs.push_back(fs::path("moods"));
    dirs.push_back(fs::path("assets") / "moods");
    return dirs;
}

// "  key: value   # comment" -> its indent, key and comment; false when not a key line.
bool splitYamlLine(const std::string& line, size_t& indent, std::string& key, std::string& comment) {
    indent = line.find_first_not_of(' ');
    if (indent == std::string::npos || line[indent] == '#' || line[indent] == '-') return false;
    const size_t colon = line.find(':', indent);
    if (colon == std::string::npos) return false;
    key = line.substr(indent, colon - indent);
    if (key.find_first_of(" \"'") != std::string::npos) return false;
    size_t hash = line.find(" #", colon);
    if (hash != std::string::npos)
        while (hash > colon + 1 && line[hash - 1] == ' ') --hash; // the comment keeps its spacing
    comment = hash == std::string::npos ? std::string() : line.substr(hash);
    return true;
}

std::string number(float v) {
    std::ostringstream o;
    o << std::round(double(v) * 10000.0) / 10000.0;
    return o.str();
}

float linearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

// A colour as the mood files write it: "#rrggbb" (sRGB) when it fits in
// 0..1, else [r, g, b] (linear, brighter than white).
std::string colourText(const glm::vec3& c) {
    if (c.r >= 0.0f && c.g >= 0.0f && c.b >= 0.0f && c.r <= 1.0f && c.g <= 1.0f && c.b <= 1.0f) {
        char hex[16];
        auto byte = [](float v) { return static_cast<int>(std::lround(std::clamp(linearToSrgb(v), 0.0f, 1.0f) * 255.0f)); };
        std::snprintf(hex, sizeof hex, "\"#%02x%02x%02x\"", byte(c.r), byte(c.g), byte(c.b));
        return hex;
    }
    return "[" + number(c.r) + ", " + number(c.g) + ", " + number(c.b) + "]";
}

// Sets `section.key` (or a top-level `key` when section is empty) in YAML lines, keeping comments.
void setYaml(std::vector<std::string>& lines, const std::string& section, const std::string& key, const std::string& value) {
    size_t indent = 0;
    std::string k, comment;
    if (section.empty()) {
        for (std::string& line : lines)
            if (splitYamlLine(line, indent, k, comment) && indent == 0 && k == key) {
                line = concat(key, ": ", value, comment);
                return;
            }
        lines.push_back(key + ": " + value);
        return;
    }
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!splitYamlLine(lines[i], indent, k, comment) || indent != 0 || k != section) continue;
        size_t end = i + 1, childIndent = 2;
        for (; end < lines.size(); ++end) {
            size_t in = 0;
            std::string ck, cc;
            const bool keyLine = splitYamlLine(lines[end], in, ck, cc);
            if (lines[end].find_first_not_of(' ') == std::string::npos) continue;
            if (keyLine && in == 0) break;
            if (!keyLine) {
                if (lines[end].find_first_not_of(' ') == 0 && lines[end][0] != '#') break;
                continue;
            }
            childIndent = in;
            if (ck == key) {
                lines[end] = concat(std::string(in, ' '), key, ": ", value, cc);
                return;
            }
        }
        lines.insert(lines.begin() + std::ptrdiff_t(i + 1), concat(std::string(childIndent, ' '), key, ": ", value));
        return;
    }
    lines.push_back(section + ":");
    lines.push_back("  " + key + ": " + value);
}

// Where top-level `key`'s block is: its line up to the next line that starts in column 0. {npos, npos} when absent.
std::pair<size_t, size_t> topBlock(const std::vector<std::string>& lines, const std::string& key) {
    size_t indent = 0;
    std::string k, comment;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!splitYamlLine(lines[i], indent, k, comment) || indent != 0 || k != key) continue;
        size_t end = i + 1;
        while (end < lines.size() && (lines[end].empty() || lines[end][0] == ' ')) ++end;
        while (end > i + 1 && lines[end - 1].find_first_not_of(' ') == std::string::npos) --end; // a blank line before the next stays
        return { i, end };
    }
    return { std::string::npos, std::string::npos };
}

// Puts `block` where top-level `key` was (its whole block), or at the end.
void replaceTop(std::vector<std::string>& lines, const std::string& key, const std::vector<std::string>& block) {
    const auto [a, b] = topBlock(lines, key);
    if (a == std::string::npos) {
        lines.insert(lines.end(), block.begin(), block.end());
        return;
    }
    lines.erase(lines.begin() + std::ptrdiff_t(a), lines.begin() + std::ptrdiff_t(b));
    lines.insert(lines.begin() + std::ptrdiff_t(a), block.begin(), block.end());
}

// Takes `section.key` out (a top-level key with its block when section is empty).
void removeYaml(std::vector<std::string>& lines, const std::string& section, const std::string& key) {
    if (section.empty()) {
        replaceTop(lines, key, {});
        return;
    }
    const auto [a, b] = topBlock(lines, section);
    if (a == std::string::npos) return;
    size_t indent = 0;
    std::string k, comment;
    for (size_t i = a + 1; i < b; ++i)
        if (splitYamlLine(lines[i], indent, k, comment) && indent > 0 && k == key) {
            lines.erase(lines.begin() + std::ptrdiff_t(i));
            return;
        }
}

// A YAML string: plain when that reads back the same, else in double quotes.
std::string yamlText(const std::string& s) {
    const bool plain = !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-' || c == '.' || c == ',' || c == '/';
    }) && s.front() != ' ' && s.back() != ' ' && s.front() != '-';
    std::string low = s;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const bool word = low == "true" || low == "false" || low == "yes" || low == "no" || low == "on" || low == "off" || low == "null";
    const bool numeric = !s.empty() && s.find_first_not_of("0123456789.-") == std::string::npos;
    if (plain && !word && !numeric) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string vecText(const glm::vec3& v) { return "[" + number(v.x) + ", " + number(v.y) + ", " + number(v.z) + "]"; }

std::vector<std::string> namesIn(const std::vector<fs::path>& dirs, const char* ext) {
    std::set<std::string> names;
    std::error_code ec;
    for (const fs::path& dir : dirs) {
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            std::string e = entry.path().extension().string();
            for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (entry.is_regular_file(ec) && e == ext) names.insert(entry.path().stem().string());
        }
    }
    return { names.begin(), names.end() };
}

const std::set<std::string>& knownKeys() {
    static const std::set<std::string> k{ "title", "description", "sky", "sun", "fill", "fog", "look", "lut", "exposure", "ambience", "clouds", "cloudWind" };
    return k;
}

} // namespace

bool driftMoodClouds(const Mood& mood, WeatherLook& look, float dt) {
    if (mood.clouds <= 0.0f || look.clouds != mood.clouds) return false;
    // Along the fill light's way (from the sun's side), three times the ground wind up there, as ScriptWeather does.
    const glm::vec3 way = sunDirectionFrom(mood.sunAzimuthDegrees + 90.0f, 0.0f);
    look.cloudOffset -= glm::vec2(way.x, way.z) * (mood.cloudWind * 3.0f * dt);
    // Wrapped only once it is far out: adding 1e5 every frame (a mod round the middle) rounds the offset to 1/128 m each
    // frame, so the drift wobbled and a second's drift was off by more than 1 cm (n78 build test).
    for (int i = 0; i < 2; ++i) {
        if (look.cloudOffset[i] > 1.0e5f) look.cloudOffset[i] -= 2.0e5f;
        else if (look.cloudOffset[i] < -1.0e5f) look.cloudOffset[i] += 2.0e5f;
    }
    look.cloudMorph = std::fmod(look.cloudMorph + dt * (0.015f + 0.004f * mood.cloudWind), 4096.0f);
    look.wind = glm::vec2(way.x, way.z) * mood.cloudWind;
    return true;
}

glm::vec3 sunDirectionFrom(float azimuthDegrees, float elevationDegrees) {
    const float az = glm::radians(azimuthDegrees), el = glm::radians(elevationDegrees);
    return { std::cos(el) * std::sin(az), std::sin(el), -std::cos(el) * std::cos(az) };
}

float azimuthOf(const glm::vec3& d) {
    float a = glm::degrees(std::atan2(d.x, -d.z));
    return a < 0.0f ? a + 360.0f : a;
}

bool parseMood(const nlohmann::json& data, const fs::path& baseDir, Mood& out, std::string* error) {
    if (!data.is_object()) {
        if (error) *error = "a mood is a set of named values (sky, sun, fog, look, ...)";
        return false;
    }
    for (auto it = data.begin(); it != data.end(); ++it) {
        if (!knownKeys().count(it.key())) {
            if (error) *error = "unknown field '" + it.key() + "' (known: title, description, sky, sun, fill, fog, look, lut, exposure, ambience, clouds, cloudWind)";
            return false;
        }
    }
    Mood m;
    m.name = out.name;
    m.file = out.file;
    if (auto t = data.find("title"); t != data.end() && t->is_string()) m.title = t->get<std::string>();
    if (auto d = data.find("description"); d != data.end() && d->is_string()) m.description = d->get<std::string>();

    if (auto s = data.find("sky"); s != data.end()) {
        if (!s->is_object()) {
            if (error) *error = "sky: a set of values (image, or zenith/horizon/ground)";
            return false;
        }
        Sky& sky = m.sky;
        sky.kind = Sky::Kind::Gradient;
        if (auto img = s->find("image"); img != s->end()) {
            if (!img->is_string() || img->get<std::string>().empty()) {
                if (error) *error = "sky.image: the name of a sky in assets/skies, or a path to a .hdr file";
                return false;
            }
            sky.kind = Sky::Kind::Image;
            sky.image = resolveSkyImage(img->get<std::string>(), baseDir);
        }
        for (const char* key : { "zenith", "horizon", "ground", "sunColor" }) {
            if (auto c = s->find(key); c != s->end()) {
                glm::vec3& dst = std::string(key) == "zenith" ? sky.zenith : std::string(key) == "horizon" ? sky.horizon : std::string(key) == "ground" ? sky.ground : sky.sunColor;
                if (!readColor(*c, std::string("sky.") + key, dst, error)) return false;
            }
        }
        if (!readNumber(*s, "horizonFalloff", "sky.", sky.horizonFalloff, error, 0.1f, 20.0f)) return false;
        if (!readNumber(*s, "sunSize", "sky.", sky.sunSizeDegrees, error, 0.05f, 20.0f)) return false;
        if (!readNumber(*s, "sunDisc", "sky.", sky.sunDiscIntensity, error, 0.0f, 10000.0f)) return false;
        if (!readNumber(*s, "sunGlow", "sky.", sky.sunGlow, error, 0.0f, 100.0f)) return false;
        if (!readNumber(*s, "yaw", "sky.", sky.yawDegrees, error, -360.0f, 360.0f)) return false;
        if (!readNumber(*s, "intensity", "sky.", sky.intensity, error, 0.0f, 100.0f)) return false;
        if (!readNumber(*s, "ambientStrength", "sky.", sky.ambientStrength, error, 0.0f, 10.0f)) return false;
        if (!readNumber(*s, "ambientSaturation", "sky.", sky.ambientSaturation, error, 0.0f, 2.0f)) return false;
        if (auto l = s->find("lightsScene"); l != s->end()) {
            if (!l->is_boolean()) {
                if (error) *error = "sky.lightsScene: true or false";
                return false;
            }
            sky.lightsScene = l->get<bool>();
        }
    }

    if (auto s = data.find("sun"); s != data.end()) {
        if (!s->is_object()) {
            if (error) *error = "sun: a set of values (azimuth, elevation, color, intensity)";
            return false;
        }
        if (!readNumber(*s, "azimuth", "sun.", m.sunAzimuthDegrees, error, -360.0f, 360.0f)) return false;
        float el = 0.0f;
        if (s->contains("elevation")) {
            if (!readNumber(*s, "elevation", "sun.", el, error, -90.0f, 90.0f)) return false;
            m.sunElevationDegrees = el;
        }
        if (auto c = s->find("color"); c != s->end()) {
            glm::vec3 col;
            if (!readColor(*c, "sun.color", col, error)) return false;
            m.sunColor = col;
        }
        if (!readNumber(*s, "intensity", "sun.", m.sunIntensity, error, 0.0f, 100.0f)) return false;
    }

    if (auto f = data.find("fill"); f != data.end()) {
        if (!f->is_object()) {
            if (error) *error = "fill: a set of values (color, intensity)";
            return false;
        }
        if (auto c = f->find("color"); c != f->end() && !readColor(*c, "fill.color", m.fillColor, error)) return false;
        if (!readNumber(*f, "intensity", "fill.", m.fillIntensity, error, 0.0f, 100.0f)) return false;
    }

    if (auto f = data.find("fog"); f != data.end()) {
        if (!f->is_object()) {
            if (error) *error = "fog: a set of values (density, heightFalloff, height, maxOpacity, color, sunScatter, skyDistance)";
            return false;
        }
        Fog& fog = m.fog;
        fog.enabled = true;
        if (!readNumber(*f, "density", "fog.", fog.density, error, 0.0f, 10.0f)) return false;
        if (!readNumber(*f, "heightFalloff", "fog.", fog.heightFalloff, error, 0.0001f, 10.0f)) return false;
        if (!readNumber(*f, "height", "fog.", fog.height, error)) return false;
        if (!readNumber(*f, "maxOpacity", "fog.", fog.maxOpacity, error, 0.0f, 1.0f)) return false;
        if (!readNumber(*f, "sunScatter", "fog.", fog.sunScatter, error, 0.0f, 10.0f)) return false;
        if (!readNumber(*f, "skyDistance", "fog.", fog.skyDistance, error, 0.0f, 100000.0f)) return false;
        if (auto c = f->find("color"); c != f->end()) {
            if (c->is_string() && c->get<std::string>() == "sky") {
                fog.colorFromSky = true;
            } else {
                fog.colorFromSky = false;
                if (!readColor(*c, "fog.color", fog.color, error)) return false;
            }
        }
        fog.enabled = fog.density > 0.0f;
    }

    if (auto l = data.find("look"); l != data.end()) {
        if (l->is_string()) {
            if (!ColorGrade::preset(l->get<std::string>(), m.grade)) {
                if (error) *error = "look: '" + l->get<std::string>() + "' isn't one of none, punchy, golden, cool, faded";
                return false;
            }
        } else if (l->is_object()) {
            ColorGrade& g = m.grade;
            if (auto p = l->find("preset"); p != l->end()) {
                if (!p->is_string() || !ColorGrade::preset(p->get<std::string>(), g)) {
                    if (error) *error = "look.preset: one of none, punchy, golden, cool, faded";
                    return false;
                }
            }
            if (!readVec3Or1(*l, "slope", "look.", g.slope, error)) return false;
            if (!readVec3Or1(*l, "offset", "look.", g.offset, error)) return false;
            if (!readVec3Or1(*l, "power", "look.", g.power, error)) return false;
            if (!readNumber(*l, "saturation", "look.", g.saturation, error, 0.0f, 4.0f)) return false;
        } else {
            if (error) *error = "look: a name (punchy, golden, cool, faded, none) or { slope, offset, power, saturation }";
            return false;
        }
    }

    if (auto l = data.find("lut"); l != data.end()) {
        // A .cube file: next to the mood, in a luts/ folder beside the mood's folder, then assets/luts/.
        if (!l->is_string()) {
            if (error) *error = "lut: the name of a .cube file in assets/luts";
            return false;
        }
        m.lutName = l->get<std::string>();
        m.lut = findMoodLut(m.lutName, baseDir, error);
        if (!m.lut) return false;
    }
    if (!readNumber(data, "exposure", "", m.exposure, error, 0.01f, 64.0f)) return false;
    if (!readNumber(data, "clouds", "", m.clouds, error, 0.0f, 1.0f)) return false;
    if (!readNumber(data, "cloudWind", "", m.cloudWind, error, 0.0f, 60.0f)) return false;
    if (auto a = data.find("ambience"); a != data.end()) {
        if (!a->is_string()) {
            if (error) *error = "ambience: the name of a looping sound in assets/ambience";
            return false;
        }
        m.ambience = a->get<std::string>();
    }
    out = std::move(m);
    return true;
}

void Mood::applyTo(Lighting& lighting) const {
    lighting.sky = sky;
    lighting.fog = fog;
    lighting.grade = grade;
    lighting.lut = lut;
    lighting.exposure = exposure;
    // The cloud layer over a gradient sky (an image sky has its own). A game's weather (khy::ScriptWeather) takes it over
    // while it runs; Application drifts it with cloudWind otherwise.
    lighting.weather.clouds = clouds;

    float elevation = sunElevationDegrees.value_or(35.0f);
    glm::vec3 color = sunColor.value_or(glm::vec3(1.0f, 0.96f, 0.9f));
    if (sky.kind == Sky::Kind::Image) {
        std::string err;
        if (auto img = SkyImage::cached(sky.image, &err)) {
            const SkyImage::Analysis& a = img->analysis();
            if (a.hasSun) {
                // Turn the sky so its sun is where the mood wants it.
                lighting.sky.yawDegrees = sunAzimuthDegrees - azimuthOf(a.sunDirection);
                if (!sunElevationDegrees) elevation = a.sunElevationDegrees;
                if (!sunColor) color = a.sunColor;
            }
        }
        // (A missing image is reported once by SkyResolver when it's drawn.)
    }
    Light& key = lighting.lights[0];
    key.enabled = true;
    key.isDirectional = true;
    key.direction = -sunDirectionFrom(sunAzimuthDegrees, std::max(elevation, 2.0f)); // a sun at the horizon would light nothing
    key.color = color;
    key.intensity = sunIntensity;
    if (sky.kind == Sky::Kind::Gradient) lighting.sky.sunColor = sunColor.value_or(sky.sunColor);

    Light& fill = lighting.lights[1];
    fill.enabled = fillIntensity > 0.0f;
    if (fill.enabled) {
        fill.isDirectional = true;
        fill.direction = -sunDirectionFrom(sunAzimuthDegrees + 180.0f, 25.0f);
        fill.color = fillColor;
        fill.intensity = fillIntensity;
    }
}

std::string moodToLoad(const std::string& asked, MoodAsker from, const std::string& khyMood) {
    if (from == MoodAsker::Game && !khyMood.empty()) return {};
    return asked;
}

std::optional<Mood> loadMood(const std::string& nameOrPath, std::string* error) {
    std::error_code ec;
    Mood m;
    datafile::Loaded loaded;
    std::string err;
    const fs::path asPath(nameOrPath);
    bool found = false;
    if (datafile::formatOf(asPath) && fs::is_regular_file(asPath, ec)) {
        if (!datafile::loadFile(asPath, loaded.data, &err)) {
            if (error) *error = "mood '" + nameOrPath + "': " + err;
            return std::nullopt;
        }
        loaded.file = asPath;
        found = true;
    } else {
        for (const fs::path& dir : moodFolders()) {
            if (!datafile::exists(dir, nameOrPath)) continue;
            if (!datafile::load(dir, nameOrPath, loaded, &err)) {
                if (error) *error = concat("mood '", nameOrPath, "': ", err);
                return std::nullopt;
            }
            found = true;
            break;
        }
    }
    if (!found) {
        std::string names;
        for (const std::string& n : listMoods()) names += (names.empty() ? "" : ", ") + n;
        // The folders it looked in too: a run whose game folder has no moods/ (a scripts-only copy) shows it (row 178).
        std::string looked;
        for (const fs::path& dir : moodFolders()) looked += (looked.empty() ? "" : ", ") + dir.generic_string();
        if (error)
            *error = "no mood called '" + nameOrPath + "' in " + looked + (names.empty() ? std::string() : " (there are: " + names + ")");
        return std::nullopt;
    }
    m.name = loaded.file.stem().string();
    m.file = loaded.file;
    if (!parseMood(loaded.data, loaded.file.parent_path(), m, &err)) {
        if (error) *error = loaded.file.generic_string() + ": " + err;
        return std::nullopt;
    }
    return m;
}

void setGameMoodFolder(const fs::path& folder) { gameMoods() = folder; }
const fs::path& gameMoodFolder() { return gameMoods(); }

bool saveMoodChanges(const Mood& edited, const fs::path& to, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const std::string ext = edited.file.extension().string();
    if (ext != ".yaml" && ext != ".yml") return fail("mood '" + edited.name + "': only YAML moods are saved (" + edited.file.string() + ")");
    std::vector<std::string> lines;
    {
        // Closed before the rename below: `to` is often this same file, and
        // Windows won't replace a file that is still open.
        isolation::ifstream in(edited.file, std::ios::binary);
        if (!in) return fail(edited.file.string() + ": can't read");
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
    }
    std::string err;
    const std::optional<Mood> loaded = loadMood(edited.file.string(), &err);
    if (!loaded) return fail(err);
    const Mood& original = *loaded; // the file as it is now: only what differs from it gets written
    auto differs = [](float a, float b) { return std::abs(a - b) > 1e-4f; };
    if (differs(edited.exposure, original.exposure)) setYaml(lines, "", "exposure", number(edited.exposure));
    if (differs(edited.clouds, original.clouds)) setYaml(lines, "", "clouds", number(edited.clouds));
    if (differs(edited.cloudWind, original.cloudWind)) setYaml(lines, "", "cloudWind", number(edited.cloudWind));
    if (differs(edited.sunAzimuthDegrees, original.sunAzimuthDegrees)) setYaml(lines, "sun", "azimuth", number(edited.sunAzimuthDegrees));
    if (edited.sunElevationDegrees && (!original.sunElevationDegrees || differs(*edited.sunElevationDegrees, *original.sunElevationDegrees)))
        setYaml(lines, "sun", "elevation", number(*edited.sunElevationDegrees));
    if (differs(edited.sunIntensity, original.sunIntensity)) setYaml(lines, "sun", "intensity", number(edited.sunIntensity));
    if (differs(edited.fillIntensity, original.fillIntensity)) setYaml(lines, "fill", "intensity", number(edited.fillIntensity));
    // Colours: 8-bit sRGB in the file, so a change smaller than that is no change.
    auto colourDiffers = [](const glm::vec3& a, const glm::vec3& b) { return glm::any(glm::greaterThan(glm::abs(a - b), glm::vec3(1.0f / 512.0f))); };
    if (edited.sunColor && (!original.sunColor || colourDiffers(*edited.sunColor, *original.sunColor)))
        setYaml(lines, "sun", "color", colourText(*edited.sunColor));
    if (colourDiffers(edited.fillColor, original.fillColor)) setYaml(lines, "fill", "color", colourText(edited.fillColor));
    if (edited.title != original.title) setYaml(lines, "", "title", yamlText(edited.title));
    if (edited.description != original.description) setYaml(lines, "", "description", yamlText(edited.description));
    // The sky: an image or the gradient's colours, and how it lights the scene.
    const Sky& sky = edited.sky;
    const Sky& wasSky = original.sky;
    const fs::path moodDir = edited.file.parent_path();
    if (sky.kind != Sky::Kind::None) {
        const bool kindChanged = sky.kind != wasSky.kind;
        if (sky.kind == Sky::Kind::Image && (kindChanged || sky.image != wasSky.image))
            setYaml(lines, "sky", "image", yamlText(skyImageName(sky.image, moodDir)));
        if (sky.kind == Sky::Kind::Gradient) {
            if (wasSky.kind == Sky::Kind::Image) removeYaml(lines, "sky", "image");
            if (kindChanged || colourDiffers(sky.zenith, wasSky.zenith)) setYaml(lines, "sky", "zenith", colourText(sky.zenith));
            if (kindChanged || colourDiffers(sky.horizon, wasSky.horizon)) setYaml(lines, "sky", "horizon", colourText(sky.horizon));
            if (kindChanged || colourDiffers(sky.ground, wasSky.ground)) setYaml(lines, "sky", "ground", colourText(sky.ground));
            if (colourDiffers(sky.sunColor, wasSky.sunColor)) setYaml(lines, "sky", "sunColor", colourText(sky.sunColor));
        }
        const std::pair<const char*, std::pair<float, float>> numbers[] = {
            { "horizonFalloff", { sky.horizonFalloff, wasSky.horizonFalloff } }, { "sunSize", { sky.sunSizeDegrees, wasSky.sunSizeDegrees } },
            { "sunDisc", { sky.sunDiscIntensity, wasSky.sunDiscIntensity } },  { "sunGlow", { sky.sunGlow, wasSky.sunGlow } },
            { "yaw", { sky.yawDegrees, wasSky.yawDegrees } },                  { "intensity", { sky.intensity, wasSky.intensity } },
            { "ambientStrength", { sky.ambientStrength, wasSky.ambientStrength } },
            { "ambientSaturation", { sky.ambientSaturation, wasSky.ambientSaturation } },
        };
        for (const auto& [key, v] : numbers)
            if (differs(v.first, v.second)) setYaml(lines, "sky", key, number(v.first));
        if (sky.lightsScene != wasSky.lightsScene) setYaml(lines, "sky", "lightsScene", sky.lightsScene ? "true" : "false");
    }
    // Fog off: a mood has fog while its density is above 0.
    if (!edited.fog.enabled && original.fog.enabled) setYaml(lines, "fog", "density", "0");
    if (edited.fog.enabled && (edited.fog.colorFromSky != original.fog.colorFromSky ||
                               (!edited.fog.colorFromSky && colourDiffers(edited.fog.color, original.fog.color))))
        setYaml(lines, "fog", "color", edited.fog.colorFromSky ? std::string("sky") : colourText(edited.fog.color));
    // The look: a preset's name, or its four numbers.
    auto gradeDiffers = [&](const ColorGrade& a, const ColorGrade& b) {
        return glm::any(glm::greaterThan(glm::abs(a.slope - b.slope), glm::vec3(1e-4f))) ||
               glm::any(glm::greaterThan(glm::abs(a.offset - b.offset), glm::vec3(1e-4f))) ||
               glm::any(glm::greaterThan(glm::abs(a.power - b.power), glm::vec3(1e-4f))) || differs(a.saturation, b.saturation);
    };
    if (gradeDiffers(edited.grade, original.grade)) {
        const std::string preset = gradePresetName(edited.grade);
        if (!preset.empty())
            replaceTop(lines, "look", { "look: " + preset });
        else
            replaceTop(lines, "look", { "look:", "  slope: " + vecText(edited.grade.slope), "  offset: " + vecText(edited.grade.offset),
                                        "  power: " + vecText(edited.grade.power), "  saturation: " + number(edited.grade.saturation) });
    }
    if (edited.lutName != original.lutName) {
        if (edited.lutName.empty())
            removeYaml(lines, "", "lut");
        else
            setYaml(lines, "", "lut", yamlText(edited.lutName));
    }
    if (edited.fog.enabled) {
        const Fog& was = original.fog;
        const bool fresh = !was.enabled;
        if (fresh || differs(edited.fog.density, was.density)) setYaml(lines, "fog", "density", number(edited.fog.density));
        if (fresh || differs(edited.fog.heightFalloff, was.heightFalloff)) setYaml(lines, "fog", "heightFalloff", number(edited.fog.heightFalloff));
        if (fresh || differs(edited.fog.height, was.height)) setYaml(lines, "fog", "height", number(edited.fog.height));
        if (fresh || differs(edited.fog.maxOpacity, was.maxOpacity)) setYaml(lines, "fog", "maxOpacity", number(edited.fog.maxOpacity));
        if (fresh || differs(edited.fog.sunScatter, was.sunScatter)) setYaml(lines, "fog", "sunScatter", number(edited.fog.sunScatter));
        if (differs(edited.fog.skyDistance, was.skyDistance)) setYaml(lines, "fog", "skyDistance", number(edited.fog.skyDistance));
    }
    std::error_code ec;
    khy::isolation::makeFolders(to.parent_path(), ec);
    const fs::path temp = to.string() + ".tmp";
    {
        khy::isolation::ofstream out(temp, std::ios::binary | std::ios::trunc);
        for (const std::string& line : lines) out << line << '\n';
        if (!out) return fail(temp.string() + ": can't write");
    }
    khy::isolation::rename(temp, to, ec);
    if (ec) return fail(to.string() + ": " + ec.message());
    return true;
}

std::vector<std::string> listSkyImages(const fs::path& moodDir) {
    return namesIn({ moodDir, moodDir.parent_path() / "skies", fs::path("assets") / "skies" }, ".hdr");
}

std::vector<std::string> listLuts(const fs::path& moodDir) {
    return namesIn({ moodDir, moodDir.parent_path() / "luts", fs::path("assets") / "luts" }, ".cube");
}

std::string findSkyImage(const std::string& name, const fs::path& moodDir) { return resolveSkyImage(name, moodDir); }

std::string skyImageName(const std::string& path, const fs::path& moodDir) {
    const fs::path p(path);
    std::string stem = p.stem().string();
    if (p.extension() == ".hdr" && resolveSkyImage(stem, moodDir) == fs::path(path).generic_string()) return stem;
    return p.generic_string();
}

std::shared_ptr<const ColorLut> findMoodLut(const std::string& name, const fs::path& moodDir, std::string* error) {
    const std::string file = fs::path(name).has_extension() ? name : name + ".cube";
    std::error_code ec;
    fs::path found;
    for (const fs::path& c : { moodDir / file, moodDir.parent_path() / "luts" / file, fs::path("assets") / "luts" / file })
        if (fs::is_regular_file(c, ec)) {
            found = c;
            break;
        }
    std::vector<uint8_t> bytes;
    if (found.empty() || !cooked::readAssetFile(found.string(), bytes)) {
        if (error) *error = "lut: no " + file + " in assets/luts or next to the mood";
        return nullptr;
    }
    const std::string text(bytes.begin(), bytes.end());
    auto lut = std::make_shared<ColorLut>();
    std::string why;
    if (!parseCubeLut(text, *lut, why)) {
        if (error) *error = "lut: " + file + ": " + why;
        return nullptr;
    }
    return lut;
}

std::string gradePresetName(const ColorGrade& grade) {
    for (const char* name : { "none", "punchy", "golden", "cool", "faded" }) {
        ColorGrade p;
        if (!ColorGrade::preset(name, p)) continue;
        auto most = [](const glm::vec3& v) { return std::max({ std::abs(v.x), std::abs(v.y), std::abs(v.z) }); };
        const float d = std::max({ most(p.slope - grade.slope), most(p.offset - grade.offset), most(p.power - grade.power),
                                   std::abs(p.saturation - grade.saturation) });
        if (d < 1e-4f) return name;
    }
    return {};
}

std::vector<std::string> listMoods() {
    std::set<std::string> names;
    std::error_code ec;
    for (const fs::path& dir : moodFolders()) {
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec))
            if (entry.is_regular_file(ec) && datafile::formatOf(entry.path())) names.insert(entry.path().stem().string());
    }
    return { names.begin(), names.end() };
}

} // namespace khy
