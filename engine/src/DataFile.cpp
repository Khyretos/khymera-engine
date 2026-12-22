#include "khy/DataFile.h"
#include "khy/Isolation.h"
#include "khy/Log.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <locale>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace khy::datafile {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

void fail(std::string* error, const std::string& what) {
    if (error) *error = what;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

constexpr const char* kExtensions[] = { ".json", ".yml", ".yaml" };

// The whole of `s` as a finite double, in the C locale.
bool readDouble(const std::string& s, double& d) {
#if defined(__cpp_lib_to_chars) && !defined(KHY_TEST_NO_FLOAT_FROM_CHARS)
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), d);
    return ec == std::errc() && end == s.data() + s.size() && std::isfinite(d);
#else
    // Android's libc++ (up to NDK r28) has no floating-point from_chars:
    // a classic-locale stream instead, as in TiledMap.cpp and NodeGraph.cpp.
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    in >> d;
    return !in.fail() && in.peek() == std::char_traits<char>::eof() && std::isfinite(d);
#endif
}

// A plain (unquoted) YAML scalar as YAML 1.2's core schema reads it. A
// number only when it survives the round trip, so "1.10" and "007" stay text.
json plainScalar(const std::string& s) {
    if (s.empty() || s == "~" || s == "null" || s == "Null" || s == "NULL") return nullptr;
    if (s == "true" || s == "True" || s == "TRUE") return true;
    if (s == "false" || s == "False" || s == "FALSE") return false;
    static const std::regex integer("-?[0-9]+");
    static const std::regex real("-?(\\.[0-9]+|[0-9]+(\\.[0-9]*)?)([eE][-+]?[0-9]+)?");
    // A number only when it reads back the same (not "007", not too big to
    // hold): otherwise the text stays text.
    const char* first = s.data();
    const char* last = s.data() + s.size();
    if (std::regex_match(s, integer)) {
        long long v = 0;
        const auto [end, ec] = std::from_chars(first, last, v);
        if (ec == std::errc() && end == last && std::to_string(v) == s) return v;
        return s;
    }
    if (std::regex_match(s, real)) {
        double d = 0.0;
        if (readDouble(s, d)) {
            const json v = d;
            if (v.dump() == s) return v;
        }
    }
    return s;
}

constexpr size_t kMaxValues = 1'000'000; // after aliases are expanded
constexpr int kMaxDepth = 256;

// A crafted file may nest JSON far deeper than anything real. The parser is
// iterative, but a later dump(), copy or comparison of the value recurses once
// per level and would overflow the stack (the YAML path is already bounded by
// toJson below). A parse callback that refuses anything past kMaxDepth gives
// JSON the same limit, so every value datafile hands back is safe to walk.
struct TooDeep : std::runtime_error {
    using std::runtime_error::runtime_error;
};
template <class Json = json>
typename Json::parser_callback_t depthGuard() {
    return [](int depth, typename Json::parse_event_t, Json&) {
        if (depth > kMaxDepth)
            throw TooDeep("nested more than " + std::to_string(kMaxDepth) + " levels deep");
        return true;
    };
}

// Aliases share nodes, so a small file can expand into billions of values:
// `budget` counts every value converted.
json toJson(const YAML::Node& node, size_t& budget, int depth = 0) {
    if (++budget > kMaxValues) throw std::runtime_error("too much data (more than a million values once aliases are expanded)");
    if (depth > kMaxDepth) throw std::runtime_error("nested more than " + std::to_string(kMaxDepth) + " levels deep");
    switch (node.Type()) {
    case YAML::NodeType::Null:
    case YAML::NodeType::Undefined:
        return nullptr;
    case YAML::NodeType::Scalar:
        // "!" is how yaml-cpp marks a quoted scalar: always text.
        if (node.Tag() == "!" || node.Tag() == "tag:yaml.org,2002:str") return node.Scalar();
        return plainScalar(node.Scalar());
    case YAML::NodeType::Sequence: {
        json a = json::array();
        for (const YAML::Node& e : node) a.push_back(toJson(e, budget, depth + 1));
        return a;
    }
    case YAML::NodeType::Map: {
        json o = json::object();
        for (const auto& kv : node) {
            if (!kv.first.IsScalar()) throw std::runtime_error("keys must be plain text");
            o[kv.first.Scalar()] = toJson(kv.second, budget, depth + 1);
        }
        return o;
    }
    }
    return nullptr;
}

void emit(YAML::Emitter& out, const json& j) {
    switch (j.type()) {
    case json::value_t::object:
        out << YAML::BeginMap;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out << YAML::Key;
            if (plainScalar(it.key()).is_string()) out << it.key();
            else out << YAML::DoubleQuoted << it.key();
            out << YAML::Value;
            emit(out, it.value());
        }
        out << YAML::EndMap;
        break;
    case json::value_t::array:
        out << YAML::BeginSeq;
        for (const json& e : j) emit(out, e);
        out << YAML::EndSeq;
        break;
    case json::value_t::string: {
        const std::string& s = j.get_ref<const std::string&>();
        // Quote text that would read back as something else ("1.2", "true", "").
        if (plainScalar(s).is_string()) out << s;
        else out << YAML::DoubleQuoted << s;
        break;
    }
    case json::value_t::null: out << YAML::Null; break;
    case json::value_t::boolean: out << j.get<bool>(); break;
    default: out << j.dump(); break; // numbers, in JSON's spelling (reads back as the same number)
    }
}

fs::file_time_type modified(const fs::path& file) {
    std::error_code ec;
    const fs::file_time_type t = fs::last_write_time(file, ec);
    return ec ? fs::file_time_type::min() : t;
}

size_t newestOf(const std::vector<fs::path>& files) {
    // The newest file wins; on a tie, the earlier of .json, .yml, .yaml.
    size_t newest = 0;
    for (size_t i = 1; i < files.size(); ++i)
        if (modified(files[i]) > modified(files[newest])) newest = i;
    return newest;
}

// A conflict is logged once per pair of file versions, however often the
// file is read (settings and input maps are re-read while playing).
void warnOnce(const std::string& key, const std::string& message) {
    static std::mutex mutex;
    static std::set<std::string> warned;
    {
        std::lock_guard lock(mutex);
        if (!warned.insert(key).second) return;
    }
    log::get("Data")->warn("{}", message);
}

std::string versionKey(const std::vector<fs::path>& files) {
    std::string key;
    for (const fs::path& f : files) key += f.string() + "@" + std::to_string(static_cast<long long>(modified(f).time_since_epoch().count())) + "|";
    return key;
}

bool readWhole(const fs::path& file, std::string& text) {
    isolation::ifstream f(file, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    if (f.bad()) return false;
    text = ss.str();
    return true;
}

bool startsLikeJson(const std::string& text) {
    const size_t i = text.find_first_not_of(" \t\r\n");
    return i != std::string::npos && (text[i] == '{' || text[i] == '[');
}

} // namespace

std::optional<Format> formatOf(const fs::path& file) {
    const std::string ext = lower(file.extension().string());
    if (ext == ".json") return Format::Json;
    if (ext == ".yml" || ext == ".yaml") return Format::Yaml;
    return std::nullopt;
}

bool yamlProblem(const std::string& text, int* line, int* col, std::string* message) {
    try {
        (void)YAML::LoadAll(text);
        return false;
    } catch (const YAML::Exception& e) {
        if (line) *line = e.mark.is_null() ? 0 : e.mark.line + 1;
        if (col) *col = e.mark.is_null() ? 0 : e.mark.column + 1;
        if (message) *message = e.msg;
    } catch (const std::exception& e) {
        if (line) *line = 0;
        if (col) *col = 0;
        if (message) *message = e.what();
    }
    return true;
}

bool parse(const std::string& text, Format format, json& out, std::string* error) {
    try {
        size_t budget = 0;
        if (format == Format::Json) out = json::parse(text, depthGuard(), true, /*ignore_comments=*/true);
        else out = toJson(YAML::Load(text), budget);
        return true;
    } catch (const TooDeep& e) {
        fail(error, std::string("invalid JSON: ") + e.what());
    } catch (const json::exception& e) {
        fail(error, std::string("invalid JSON: ") + e.what());
    } catch (const YAML::Exception& e) {
        fail(error, std::string("invalid YAML: ") + e.what());
    } catch (const std::runtime_error& e) {
        fail(error, std::string("invalid YAML: ") + e.what());
    }
    return false;
}

std::string dump(const json& data, Format format) {
    if (format == Format::Json) return data.dump(2) + "\n";
    YAML::Emitter out;
    emit(out, data);
    return std::string(out.c_str()) + "\n";
}

bool loadFile(const fs::path& file, json& out, std::string* error) {
    const std::optional<Format> format = formatOf(file);
    if (!format) {
        fail(error, file.string() + ": not a .json, .yml or .yaml file");
        return false;
    }
    isolation::ifstream f(file, std::ios::binary);
    if (!f) {
        fail(error, "can't read " + file.string());
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string why;
    if (!parse(ss.str(), *format, out, &why)) {
        fail(error, file.string() + ": " + why);
        return false;
    }
    return true;
}

bool saveFile(const fs::path& file, const json& data, std::string* error) {
    const std::optional<Format> format = formatOf(file);
    if (!format) {
        fail(error, file.string() + ": not a .json, .yml or .yaml file");
        return false;
    }
    return khy::isolation::saveWhole(file, dump(data, *format), error);
}

std::vector<fs::path> variants(const fs::path& folder, const std::string& stem) {
    std::vector<fs::path> out;
    for (const char* ext : kExtensions) {
        const fs::path p = folder / (stem + ext);
        std::error_code ec;
        if (fs::is_regular_file(p, ec)) out.push_back(p);
    }
    return out;
}

bool exists(const fs::path& folder, const std::string& stem) {
    return !variants(folder, stem).empty();
}

bool isVariant(const std::string& fileName, const std::string& stem) {
    for (const char* ext : kExtensions)
        if (fileName == stem + ext) return true;
    return false;
}

bool load(const fs::path& folder, const std::string& stem, Loaded& out, std::string* error) {
    const std::vector<fs::path> files = variants(folder, stem);
    if (files.empty()) {
        fail(error, "no " + stem + ".json or " + stem + ".yml in " + folder.string());
        return false;
    }
    const size_t newest = newestOf(files);
    Loaded result;
    result.file = files[newest];
    if (!loadFile(result.file, result.data, error)) return false;
    std::vector<std::string> differing;
    for (size_t i = 0; i < files.size(); ++i) {
        if (i == newest) continue;
        json other;
        std::string why;
        if (!loadFile(files[i], other, &why) || other != result.data) differing.push_back(files[i].filename().string());
    }
    if (!differing.empty()) {
        std::string names;
        for (const std::string& d : differing) names += (names.empty() ? "" : " and ") + d;
        result.warning = result.file.filename().string() + " and " + names + " in " + folder.string() + " differ: using " +
                         result.file.filename().string() + ", the most recently changed. Delete the other one to silence this.";
        warnOnce(versionKey(files), result.warning);
    }
    out = std::move(result);
    return true;
}

fs::path saveTarget(const fs::path& folder, const std::string& stem) {
    const std::vector<fs::path> files = variants(folder, stem);
    if (files.empty()) return folder / (stem + ".json");
    return files[newestOf(files)];
}

std::string text(const json& object, const char* key, const std::string& fallback) {
    if (!object.contains(key) || object[key].is_null()) return fallback;
    const json& v = object[key];
    if (v.is_number()) return v.dump();
    return v.get<std::string>(); // throws json::type_error for anything else, as value() would
}

// ---- Numbers

std::optional<double> numberOf(const json& v) {
    if (v.is_number()) return v.get<double>();
    if (!v.is_string()) return std::nullopt;
    const std::string& raw = v.get_ref<const std::string&>();
    // yaml-cpp trims plain scalars; a quoted " 2 " in JSON is still 2.
    const size_t b = raw.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return std::nullopt;
    std::string s = raw.substr(b, raw.find_last_not_of(" \t\r\n") - b + 1);
    bool negative = false;
    std::string body = s;
    if (body[0] == '+' || body[0] == '-') {
        negative = body[0] == '-';
        body.erase(0, 1);
    }
    // YAML 1.2 core: 0x1F and 0o17 (no sign there, but a sign is harmless).
    if (body.size() > 2 && body[0] == '0' && (body[1] == 'x' || body[1] == 'o')) {
        const int base = body[1] == 'x' ? 16 : 8;
        unsigned long long u = 0;
        const char* first = body.data() + 2;
        const char* last = body.data() + body.size();
        const auto [end, ec] = std::from_chars(first, last, u, base);
        if (ec != std::errc() || end != last) return std::nullopt;
        const double d = static_cast<double>(u);
        return negative ? -d : d;
    }
    static const std::regex real("(\\.[0-9]+|[0-9]+(\\.[0-9]*)?)([eE][-+]?[0-9]+)?");
    if (!std::regex_match(body, real)) return std::nullopt; // also refuses .inf, .nan, 1,5
    double d = 0.0;
    if (!readDouble(body, d)) return std::nullopt; // too big for a double
    return negative ? -d : d;
}

bool isNumber(const json& v) { return numberOf(v).has_value(); }

double numberAs(const json& v, bool whole, double lo, double hi) {
    const std::optional<double> d = numberOf(v);
    const std::string shown = v.is_string() ? "'" + v.get<std::string>() + "'" : v.dump();
    if (!d) {
        const char* what = v.is_string() ? "is not a number" : v.is_boolean() ? "is true/false, not a number" : v.is_null() ? "is empty, not a number" : "is not a number";
        throw BadValue(&v, shown + " " + what + (v.is_array() || v.is_object() ? " (a list or map where one number goes)" : ""));
    }
    if (whole && *d != std::floor(*d)) throw BadValue(&v, shown + " must be a whole number");
    if (*d < lo || *d > hi) throw BadValue(&v, shown + " is out of range");
    return *d;
}

namespace {

// Depth first, by address: `node` came from the reader walking `root`.
// `tokens` is filled leaf first.
bool findPath(const json& at, const json* node, std::vector<std::string>& tokens) {
    if (&at == node) return true;
    if (at.is_object()) {
        for (auto it = at.begin(); it != at.end(); ++it)
            if (findPath(it.value(), node, tokens)) {
                tokens.push_back(it.key());
                return true;
            }
    } else if (at.is_array()) {
        for (size_t i = 0; i < at.size(); ++i)
            if (findPath(at[i], node, tokens)) {
                tokens.push_back(std::to_string(i));
                return true;
            }
    }
    return false;
}

std::string escapeToken(const std::string& t) {
    std::string out;
    for (char c : t) {
        if (c == '~') out += "~0";
        else if (c == '/') out += "~1";
        else out += c;
    }
    return out;
}

// JSON with // and /* */ comments, as YAML (JSON is YAML 1.2 flow style):
// comments become spaces so the lines stay where they were.
std::string withoutComments(const std::string& text) {
    std::string out = text;
    bool inString = false;
    for (size_t i = 0; i < out.size(); ++i) {
        const char c = out[i];
        if (inString) {
            if (c == '\\') ++i;
            else if (c == '"') inString = false;
        } else if (c == '"') {
            inString = true;
        } else if (c == '/' && i + 1 < out.size() && out[i + 1] == '/') {
            for (; i < out.size() && out[i] != '\n'; ++i) out[i] = ' ';
        } else if (c == '/' && i + 1 < out.size() && out[i + 1] == '*') {
            const size_t end = out.find("*/", i + 2);
            const size_t stop = end == std::string::npos ? out.size() : end + 2;
            for (; i < stop; ++i)
                if (out[i] != '\n') out[i] = ' ';
            --i;
        }
    }
    return out;
}

} // namespace

std::string pathOf(const json& root, const json* node) {
    std::vector<std::string> tokens;
    if (!node || !findPath(root, node, tokens)) return {};
    std::string path;
    for (auto it = tokens.rbegin(); it != tokens.rend(); ++it) path += "/" + escapeToken(*it);
    return path.empty() ? "/" : path;
}

int lineOf(const std::string& text, const std::string& pointer) {
    try {
        YAML::Node at = YAML::Load(startsLikeJson(text) ? withoutComments(text) : text);
        size_t pos = pointer.empty() || pointer == "/" ? std::string::npos : 1;
        while (pos != std::string::npos) {
            const size_t next = pointer.find('/', pos);
            std::string token = pointer.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
            for (size_t i = 0; (i = token.find('~', i)) != std::string::npos; ++i) token.replace(i, 2, token[i + 1] == '1' ? "/" : "~");
            pos = next == std::string::npos ? std::string::npos : next + 1;
            const YAML::Node here = at;
            bool found = false;
            if (here.IsMap()) {
                for (const auto& kv : here)
                    if (kv.first.IsScalar() && kv.first.Scalar() == token) { // the last one, as the data keeps
                        at.reset(kv.second);
                        found = true;
                    }
            } else if (here.IsSequence()) {
                size_t index = 0;
                const auto [end, ec] = std::from_chars(token.data(), token.data() + token.size(), index);
                if (ec != std::errc() || end != token.data() + token.size() || index >= here.size()) return 0;
                at.reset(here[index]);
                found = true;
            }
            if (!found) return 0;
        }
        return at.Mark().line >= 0 ? at.Mark().line + 1 : 0;
    } catch (const std::exception&) {
        return 0;
    }
}

std::string describe(const BadValue& bad, const json& root, const fs::path& file, const std::string& text) {
    const std::string path = pathOf(root, bad.node);
    std::string read;
    if (text.empty() && !file.empty() && !path.empty()) readWhole(file, read); // only on the error path
    const int line = path.empty() ? 0 : lineOf(text.empty() ? read : text, path);
    std::string out;
    if (!file.empty()) out = file.string() + (line > 0 ? ":" + std::to_string(line) : std::string()) + ": ";
    else if (line > 0) out = "line " + std::to_string(line) + ": ";
    if (!path.empty()) out += path + ": ";
    return out + bad.what();
}

// ---- By path

bool parseAny(const std::string& text, json& out, std::string* error) {
    std::string jsonError, yamlError;
    if (parse(text, Format::Json, out, &jsonError)) return true;
    if (parse(text, Format::Yaml, out, &yamlError)) return true;
    fail(error, startsLikeJson(text) ? jsonError : yamlError);
    return false;
}

json parseJsonSafe(const char* first, const char* last, bool comments) {
    try {
        return json::parse(first, last, depthGuard(), /*allow_exceptions=*/true, /*ignore_comments=*/comments);
    } catch (const std::exception&) {
        // A parse error or a document nested past kMaxDepth: hand back a
        // discarded value so the caller's is_discarded() check rejects it.
        return json(json::value_t::discarded);
    }
}

nlohmann::ordered_json parseOrderedJsonSafe(const std::string& text) {
    using ordered = nlohmann::ordered_json;
    try {
        return ordered::parse(text, depthGuard<ordered>());
    } catch (const std::exception&) {
        return ordered(ordered::value_t::discarded);
    }
}

json parseJsonSafe(const std::string& text, bool comments) {
    return parseJsonSafe(text.data(), text.data() + text.size(), comments);
}

fs::path resolve(const fs::path& file) {
    if (!formatOf(file)) return file;
    const std::vector<fs::path> files = variants(file.parent_path(), file.stem().string());
    if (files.empty()) return file;
    const size_t newest = newestOf(files);
    if (files.size() > 1) {
        // Same check as load(): twins are fine when they say the same.
        std::string text;
        json chosen, other;
        const bool chosenOk = readWhole(files[newest], text) && parseAny(text, chosen);
        std::string differing;
        for (size_t i = 0; i < files.size(); ++i) {
            if (i == newest) continue;
            if (!chosenOk || !readWhole(files[i], text) || !parseAny(text, other) || other != chosen)
                differing += (differing.empty() ? "" : " and ") + files[i].filename().string();
        }
        if (!differing.empty())
            warnOnce(versionKey(files), files[newest].filename().string() + " and " + differing + " in " + file.parent_path().string() +
                                            " differ: using " + files[newest].filename().string() +
                                            ", the most recently changed. Delete the other one to silence this.");
    }
    return files[newest];
}

bool readText(const fs::path& file, std::string& text, bool* exists, fs::path* used) {
    const fs::path p = resolve(file);
    if (used) *used = p;
    std::error_code ec;
    const bool there = fs::is_regular_file(p, ec);
    if (exists) *exists = there;
    return there && readWhole(p, text);
}

bool loadPath(const fs::path& file, json& out, std::string* error, bool* exists, fs::path* used) {
    std::string text;
    fs::path p;
    bool there = false;
    const bool ok = readText(file, text, &there, &p);
    if (exists) *exists = there;
    if (used) *used = p;
    if (!ok) {
        fail(error, there ? "can't read " + p.string() : std::string());
        return false;
    }
    std::string why;
    if (!parseAny(text, out, &why)) {
        fail(error, p.string() + ": " + why);
        return false;
    }
    return true;
}

fs::path saveTarget(const fs::path& file) { return resolve(file); }

std::string forFile(const std::string& jsonText, const fs::path& target) {
    if (formatOf(target) != Format::Yaml) return jsonText;
    json v;
    return parse(jsonText, Format::Json, v) ? dump(v, Format::Yaml) : jsonText;
}

std::string nameOf(const fs::path& file, const std::string& kind) {
    if (!formatOf(file)) return {};
    const std::string stem = file.stem().string();
    if (stem.size() <= kind.size() || stem.compare(stem.size() - kind.size(), kind.size(), kind) != 0) return {};
    return stem.substr(0, stem.size() - kind.size());
}

} // namespace khy::datafile
