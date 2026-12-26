#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <string>
#include <vector>

namespace khy::datafile {

// Data files that can be JSON or YAML, interchangeably: pack.json or
// pack.yml, mods.json or mods.yaml, game.json or game.yml. Whatever the
// author prefers; the engine reads both into the same JSON value.
//
// When a folder has more than one (pack.json and pack.yml), they're all
// read: identical ones are fine; if they differ, the most recently
// modified file wins and a warning names both, so an edit to either one
// is never silently ignored.
//
// YAML is read as YAML 1.2's core schema: true/false (not yes/no),
// null or ~, numbers, everything else is text. Quoted values are always
// text. A number that wouldn't survive as a number ("1.10", "007") stays
// text, so versions keep their spelling.
//
// JSON may carry // and /* */ comments. YAML anchors and aliases work, but
// a file that would expand past a million values or nest deeper than 256
// levels is refused: mods come from strangers, and a few lines of YAML can
// otherwise expand into billions of values.

// A data file's format: JSON or YAML.
enum class Format : uint8_t { Json, Yaml };

// By extension: .json, .yml, .yaml (any case). Nothing for others.
[[nodiscard]] std::optional<Format> formatOf(const std::filesystem::path& file);

// Reads text in a format into JSON data; false (with a reason) when it is wrong.
[[nodiscard]] bool parse(const std::string& text, Format format, nlohmann::json& out, std::string* error = nullptr);
// Writes data as text in a format.
std::string dump(const nlohmann::json& data, Format format);

// Reads one file, format from its extension.
[[nodiscard]] bool loadFile(const std::filesystem::path& file, nlohmann::json& out, std::string* error = nullptr);
// Writes one file (format from its extension) via a temporary file and a
// rename, so a crash never leaves half a file.
[[nodiscard]] bool saveFile(const std::filesystem::path& file, const nlohmann::json& data, std::string* error = nullptr);

// <folder>/<stem>.json, .yml and .yaml: the ones that exist, in that order.
std::vector<std::filesystem::path> variants(const std::filesystem::path& folder, const std::string& stem);
bool exists(const std::filesystem::path& folder, const std::string& stem); // any of those is there
// Is `fileName` one of `stem`'s names ("pack.yml" for "pack")?
bool isVariant(const std::string& fileName, const std::string& stem);

// What was loaded: the data and the file it came from.
struct Loaded {
    nlohmann::json data;
    std::filesystem::path file;  // the file that was used
    std::string warning;         // set when the variants differed (also logged)
};

// Loads <folder>/<stem> in whichever format is there, as described above.
// False with `error` when there's none, or the one that wins can't be
// read (an older, readable twin is not used behind the author's back).
[[nodiscard]] bool load(const std::filesystem::path& folder, const std::string& stem, Loaded& out, std::string* error = nullptr);

// Where to save <folder>/<stem> so the next load reads it back: the file
// load() would use, or <stem>.json when there's none yet.
std::filesystem::path saveTarget(const std::filesystem::path& folder, const std::string& stem);

// A text field that YAML may have turned into a number (version: 1.2).
std::string text(const nlohmann::json& object, const char* key, const std::string& fallback = {});

// ---- By path: for readers that are handed a full path ("save/access.json",
// "settings.json", "scenes/forest.scene.json") rather than a folder and a
// stem. Asked for foo.json, they use whichever of foo.json, foo.yml and
// foo.yaml load() would (the newest), warning once when they differ. A path
// with another extension is used as it is. See docs/DATA_FILES.md.

// Text whose format isn't known (a reader's fromJson(text)): JSON first,
// with // comments allowed, then YAML. The error is the JSON one when the
// text starts like JSON ('{' or '['), the YAML one otherwise.
[[nodiscard]] bool parseAny(const std::string& text, nlohmann::json& out, std::string* error = nullptr);

// nlohmann::json::parse() for JSON that came from another machine or another
// person (a network datagram, a world save, a verdict). The parser itself is
// iterative, but a later dump(), copy or comparison of the value recurses once
// per level, so a document nested thousands deep would overflow the stack;
// parse()/parseAny()/loadFile() already drop anything deeper, and these are
// for the server and other code that calls the parser directly. The result is
// discarded (is_discarded() true) on a parse error OR when nesting is too
// deep, so an existing is_discarded() check keeps rejecting it. `comments`
// allows // and /* */ like loadFile() does; it is off by default.
[[nodiscard]] nlohmann::json parseJsonSafe(const char* first, const char* last, bool comments = false);
// The same for text already read.
[[nodiscard]] nlohmann::json parseJsonSafe(const std::string& text, bool comments = false);
// The same for a file whose keys stay in the order they were written (nlohmann::json sorts them).
[[nodiscard]] nlohmann::ordered_json parseOrderedJsonSafe(const std::string& text);

// What is wrong with YAML text, where (1-based line and column, 0 when unknown) and why; false when it parses.
// For the built-in file checker (khy/CodeCheck.h): yaml-cpp stays in this one file.
bool yamlProblem(const std::string& text, int* line, int* col, std::string* message);

// The file to read for `file`: the newest existing spelling, or `file`
// itself when none exists. Logs a warning, once per pair of file
// versions, when the one chosen and an older one hold different data.
std::filesystem::path resolve(const std::filesystem::path& file);

// Reads resolve(file) whole. true and `text` when it was there and
// readable; false otherwise (`exists` says which: a missing file is
// usually fine, an unreadable one isn't). `used` gets the path read.
[[nodiscard]] bool readText(const std::filesystem::path& file, std::string& text, bool* exists = nullptr, std::filesystem::path* used = nullptr);

// readText + parseAny. False when the file is missing (`exists` false,
// `error` empty), unreadable or broken (`error` names the file and why).
[[nodiscard]] bool loadPath(const std::filesystem::path& file, nlohmann::json& out, std::string* error = nullptr, bool* exists = nullptr,
              std::filesystem::path* used = nullptr);

// Where a writer should save `file` so the next read gets it back: the
// spelling resolve() picks, or `file` when there's none yet (new files
// stay JSON). saveTarget("save/access.json") is "save/access.yml" when
// that's the file the server admin wrote.
std::filesystem::path saveTarget(const std::filesystem::path& file);

// JSON text a writer produced (toJson() and friends) in `target`'s
// format: unchanged for .json, converted for .yml/.yaml.
std::string forFile(const std::string& jsonText, const std::filesystem::path& target);

// For folder listings: "forest.scene.yml" with kind ".scene" -> "forest"
// (also .json, .yaml); "" when the name isn't a `kind` data file.
std::string nameOf(const std::filesystem::path& file, const std::string& kind);

// ---- Numbers. The YAML rule above keeps a plain scalar that wouldn't
// survive as a number as text: 0.900000, 9e-1, -.5, +2, 0x1F all arrive as
// strings (otherwise "1.10" would lose its spelling). So a reader that
// wants a number must never test is_number() and fall back: that is how
// `opacity: 0.900000` silently became 0 (task 160). Ask here instead.

// `v` as a number: a JSON number, or text in any number spelling (decimals,
// exponents, signs, .5, 5., 0x1F, 0o17). Nothing for anything else, and for
// .inf, .nan and values too big for a double.
[[nodiscard]] std::optional<double> numberOf(const nlohmann::json& v);
// numberOf(v) has a value.
bool isNumber(const nlohmann::json& v);

// A value a reader can't use. Thrown by the readers below; `node` points at
// the bad value inside the parsed data, so whoever holds the whole file can
// say where it is (describe()). Derives from runtime_error, so a reader's
// catch (const std::exception&) still gets a clear message.
class BadValue : public std::runtime_error {
public:
    BadValue(const nlohmann::json* at, const std::string& message) : std::runtime_error(message), node(at) {}
    const nlohmann::json* node; // inside the data being read; may be null
};

// `v` as a T (float, double, int, uint32_t...). Throws BadValue when it isn't
// a number, isn't whole for an integer T, or doesn't fit in T.
double numberAs(const nlohmann::json& v, bool whole, double lo, double hi);
// numberAs for T: an integer T wants a whole number that fits in it.
template <class T> T as(const nlohmann::json& v) {
    static_assert(std::is_arithmetic_v<T> && !std::is_same_v<T, bool>);
    constexpr bool whole = std::is_integral_v<T>;
    constexpr double lo = whole ? static_cast<double>(std::numeric_limits<T>::min()) : -std::numeric_limits<double>::max();
    constexpr double hi = whole ? static_cast<double>(std::numeric_limits<T>::max()) : std::numeric_limits<double>::max();
    return static_cast<T>(numberAs(v, whole, lo, hi));
}
// object[key] as a T: `fallback` when the key is missing or null, the number
// in any spelling, or BadValue for anything else (never the fallback).
template <class T> T number(const nlohmann::json& object, const char* key, T fallback) {
    if (!object.is_object()) return fallback;
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) return fallback;
    return as<T>(*it);
}

// Where `node` sits in `root`: "/effects/fire/layers/0/opacity". Empty when
// it isn't inside `root`.
std::string pathOf(const nlohmann::json& root, const nlohmann::json* node);
// The line (from 1) of the value at `pointer` in the text it was parsed
// from (JSON or YAML, as parseAny reads it); 0 when it can't be found.
int lineOf(const std::string& text, const std::string& pointer);
// A message for a bad value: "file:12: /fire/layers/0/opacity: 'lots' is
// not a number". `text` is what was parsed; when it's empty the file is
// read again for the line. With no `file` the path is still named.
std::string describe(const BadValue& bad, const nlohmann::json& root, const std::filesystem::path& file = {}, const std::string& text = {});

} // namespace khy::datafile
