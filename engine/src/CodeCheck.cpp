// The Code tab's problems and tooltips (kke/CodeCheck.h).
#include "kke/CodeCheck.h"

#if KKE_ENABLE_LUA
#include "kke/LuaCheck.h"
#endif

#include "kke/DataFile.h"
#include "kke/storage/SqliteStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <system_error>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_set>
#include <utility>

namespace kke::code {

namespace {

bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

Diagnostic problem(std::string_view source, std::string_view file, std::string_view text, size_t at, size_t len, Severity sev,
                   std::string code, std::string message) {
    Diagnostic d;
    d.source = std::string(source);
    d.file = std::string(file);
    d.severity = sev;
    d.code = std::move(code);
    d.message = std::move(message);
    lineColOf(text, std::min(at, text.size()), d.range.line, d.range.col);
    lineColOf(text, std::min(at + std::max<size_t>(len, 1) - 1, text.size()), d.range.endLine, d.range.endCol);
    if (d.range.endLine != d.range.line) { // keep an underline on one line
        d.range.endLine = d.range.line;
        d.range.endCol = d.range.col;
    }
    return d;
}

void checkJson(std::string_view text, std::string_view file, std::vector<Diagnostic>& out) {
    try {
        const nlohmann::json parsed = nlohmann::json::parse(text.begin(), text.end(), nullptr, true, true); // comments allowed, as the engine reads them
        (void)parsed;
    } catch (const nlohmann::json::parse_error& e) {
        // byte is 1-based and points just past where the parser stopped.
        size_t at = e.byte > 0 ? size_t(e.byte) - 1 : 0;
        std::string msg = e.what();
        if (const size_t p = msg.find("parse error"); p != std::string::npos) msg = msg.substr(p);
        if (const size_t p = msg.find(": syntax error while parsing"); p != std::string::npos) msg = msg.substr(p + 2);
        out.push_back(problem("json", file, text, at, 1, Severity::Error, "J001", "JSON: " + msg));
    }
}

void checkYaml(std::string_view text, std::string_view file, std::vector<Diagnostic>& out) {
    size_t lineStart = 0;
    while (lineStart <= text.size()) {
        size_t end = text.find('\n', lineStart);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = text.substr(lineStart, end - lineStart);
        size_t i = 0;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
            if (line[i] == '\t') {
                out.push_back(problem("yaml", file, text, lineStart + i, 1, Severity::Error, "Y001", "YAML: a tab in the indent (YAML indents with spaces only)"));
                break;
            }
            ++i;
        }
        if (end == text.size()) break;
        lineStart = end + 1;
    }
    // Then the real parser (yaml-cpp, the one the engine reads data files with): the first thing it cannot read.
    // A tab is already said above, and the parser would only say it again.
    if (!out.empty()) return;
    int line = 0, col = 0;
    std::string why;
    if (!datafile::yamlProblem(std::string(text), &line, &col, &why)) return;
    Diagnostic d;
    d.source = "yaml";
    d.file = std::string(file);
    d.severity = Severity::Error;
    d.code = "Y002";
    d.message = "YAML: " + why;
    d.range.line = d.range.endLine = line;
    d.range.col = d.range.endCol = col;
    out.push_back(std::move(d));
}

bool voidTag(std::string_view tag) {
    static const std::unordered_set<std::string_view> tags = { "br", "img", "input", "hr", "meta", "link", "col", "area", "base", "source", "wbr", "embed", "param" };
    return tags.count(tag) != 0;
}

void checkMarkup(std::string_view text, std::string_view file, bool html, std::vector<Diagnostic>& out) {
    struct Open {
        std::string name;
        size_t at;
    };
    std::vector<Open> stack;
    size_t i = 0;
    while ((i = text.find('<', i)) != std::string_view::npos) {
        if (text.substr(i, 4) == "<!--") {
            const size_t e = text.find("-->", i + 4);
            if (e == std::string_view::npos) {
                out.push_back(problem("markup", file, text, i, 4, Severity::Error, "M003", "A comment that never ends (no -->)"));
                return;
            }
            i = e + 3;
            continue;
        }
        if (i + 1 < text.size() && (text[i + 1] == '?' || text[i + 1] == '!')) {
            i = text.find('>', i);
            if (i == std::string_view::npos) return;
            continue;
        }
        const bool closing = i + 1 < text.size() && text[i + 1] == '/';
        size_t n = i + (closing ? 2 : 1);
        const size_t nameStart = n;
        while (n < text.size() && (identChar(text[n]) || text[n] == '-' || text[n] == ':')) ++n;
        std::string name(text.substr(nameStart, n - nameStart));
        if (name.empty()) {
            ++i;
            continue;
        }
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        // Find the tag's '>' outside quotes.
        char quote = 0;
        size_t e = n;
        for (; e < text.size(); ++e) {
            if (quote) {
                if (text[e] == quote) quote = 0;
            } else if (text[e] == '"' || text[e] == '\'') {
                quote = text[e];
            } else if (text[e] == '>') {
                break;
            }
        }
        if (e >= text.size()) {
            out.push_back(problem("markup", file, text, i, n - i, Severity::Error, "M004", "<" + name + " is never closed with '>'"));
            return;
        }
        const bool selfClosing = text[e - 1] == '/';
        if (closing) {
            if (stack.empty()) {
                out.push_back(problem("markup", file, text, i, e + 1 - i, Severity::Error, "M002", "</" + name + "> closes a tag that was never opened"));
            } else if (stack.back().name != name) {
                out.push_back(problem("markup", file, text, i, e + 1 - i, Severity::Error, "M001",
                                      "</" + name + "> closes <" + stack.back().name + ">: close <" + stack.back().name + "> first"));
                // Recover: drop back to the matching open tag if there is one.
                auto it = std::find_if(stack.rbegin(), stack.rend(), [&](const Open& o) { return o.name == name; });
                if (it != stack.rend()) stack.erase(it.base() - 1, stack.end());
            } else {
                stack.pop_back();
            }
        } else if (!selfClosing && !(html && voidTag(name))) {
            stack.push_back({ name, i });
            // Script and style bodies are not markup.
            if (name == "script" || name == "style") {
                const size_t c = text.find("</" + name, e);
                if (c != std::string_view::npos) {
                    i = c;
                    continue;
                }
            }
        }
        i = e + 1;
    }
    for (const Open& o : stack)
        out.push_back(problem("markup", file, text, o.at, o.name.size() + 1, Severity::Error, "M005", "<" + o.name + "> is never closed (add </" + o.name + ">)"));
}

void checkBraces(std::string_view text, std::string_view file, std::vector<Diagnostic>& out) {
    std::vector<size_t> open;
    bool comment = false;
    char quote = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (comment) {
            if (c == '*' && i + 1 < text.size() && text[i + 1] == '/') {
                comment = false;
                ++i;
            }
            continue;
        }
        if (quote) {
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '*') {
            comment = true;
            ++i;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '{') {
            open.push_back(i);
        } else if (c == '}') {
            if (open.empty()) out.push_back(problem("rcss", file, text, i, 1, Severity::Error, "C002", "A '}' with no '{' before it"));
            else open.pop_back();
        }
    }
    if (comment) out.push_back(problem("rcss", file, text, text.size(), 1, Severity::Error, "C003", "A comment that never ends (no */)"));
    for (size_t at : open) out.push_back(problem("rcss", file, text, at, 1, Severity::Error, "C001", "This '{' is never closed (add '}')"));
}

// C++ (task 236: checked with nothing to install; a compiler or clangd says more). Brackets that do not match, a string
// or comment that never ends, and a game file that includes one of the engine's libraries instead of its kke/ API
// (AGENTS.md rule 8: a library update would then break the game).
void checkCpp(std::string_view text, std::string_view file, std::vector<Diagnostic>& out) {
    struct Open {
        char c;
        size_t at;
    };
    std::vector<Open> open;
    const std::string path = std::filesystem::path(std::string(file)).generic_string();
    auto under = [&](const char* dir) { return path.rfind(dir, 0) == 0 || path.find(std::string("/") + dir) != std::string::npos; };
    const bool engineFile = under("engine/") || under("tests/") || under("tools/");
    static const std::pair<const char*, const char*> kLibs[] = {
        {"JPH/", "Jolt"}, {"Jolt/", "Jolt"}, {"SDL3/", "SDL"}, {"SDL2/", "SDL"}, {"SDL.h", "SDL"}, {"RmlUi/", "RmlUi"},
        {"imgui", "ImGui"}, {"vulkan/", "Vulkan"}, {"volk.h", "Vulkan"}, {"enet/", "ENet"}, {"miniaudio", "miniaudio"},
        {"box2d/", "Box2D"}, {"sqlite3", "SQLite"},
    };
    auto closer = [](char c) { return c == '(' ? ')' : c == '[' ? ']' : '}'; };
    const size_t n = text.size();
    bool lineStart = true;
    for (size_t i = 0; i < n; ++i) {
        const char c = text[i];
        if (c == '\n') {
            lineStart = true;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') continue;
        const bool first = lineStart;
        lineStart = false;
        if (first && c == '#') { // a preprocessor line (with its \ continuations): only #include is looked at
            size_t e = i;
            while (e < n && !(text[e] == '\n' && (e == 0 || text[e - 1] != '\\'))) ++e;
            const std::string_view line = text.substr(i, e - i);
            const size_t inc = line.find("include");
            const size_t lt = line.find('<');
            if (!engineFile && inc != std::string_view::npos && lt != std::string_view::npos && lt > inc) {
                const std::string_view header = line.substr(lt + 1, line.find('>', lt) == std::string_view::npos ? 0 : line.find('>', lt) - lt - 1);
                for (const auto& [prefix, lib] : kLibs)
                    if (header.rfind(prefix, 0) == 0) {
                        out.push_back(problem("c++", file, text, i + lt, header.size() + 2, Severity::Warning, "CPP005",
                                              std::string("A game uses the engine's kke/ API, not ") + lib +
                                                  " itself: a " + lib + " update would break this file. Include the kke/ header instead."));
                        break;
                    }
            }
            i = e - 1;
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '/') {
            while (i < n && text[i] != '\n') ++i;
            --i;
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '*') {
            const size_t e = text.find("*/", i + 2);
            if (e == std::string_view::npos) {
                out.push_back(problem("c++", file, text, i, 2, Severity::Error, "CPP003", "A comment that never ends (no */)"));
                return;
            }
            i = e + 1;
            continue;
        }
        if (c == '"') {
            // A raw string R"x( ... )x" (also u8R, LR, uR, UR) runs to its own end and may hold new lines.
            if (i > 0 && text[i - 1] == 'R') {
                const size_t paren = text.find('(', i + 1);
                if (paren != std::string_view::npos && paren - i - 1 <= 16) {
                    const std::string endMark = ")" + std::string(text.substr(i + 1, paren - i - 1)) + "\"";
                    const size_t e = text.find(endMark, paren + 1);
                    if (e == std::string_view::npos) {
                        out.push_back(problem("c++", file, text, i, 1, Severity::Error, "CPP004", "A raw string that never ends (no " + endMark + ")"));
                        return;
                    }
                    i = e + endMark.size() - 1;
                    continue;
                }
            }
            size_t e = i + 1;
            while (e < n && text[e] != '"' && text[e] != '\n') e += text[e] == '\\' ? 2 : 1;
            if (e >= n || text[e] == '\n') {
                out.push_back(problem("c++", file, text, i, 1, Severity::Error, "CPP004", "A string that never ends on its line (no closing \")"));
                i = std::min(e, n) - 1;
                continue;
            }
            i = e;
            continue;
        }
        if (c == '\'') {
            // 1'000'000: a digit separator, not a character.
            size_t b = i;
            while (b > 0 && identChar(text[b - 1])) --b;
            if (b < i && std::isdigit(static_cast<unsigned char>(text[b]))) continue;
            size_t e = i + 1;
            while (e < n && text[e] != '\'' && text[e] != '\n') e += text[e] == '\\' ? 2 : 1;
            if (e >= n || text[e] == '\n') {
                out.push_back(problem("c++", file, text, i, 1, Severity::Error, "CPP004", "A character that never ends on its line (no closing ')"));
                i = std::min(e, n) - 1;
                continue;
            }
            i = e;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') {
            open.push_back({c, i});
        } else if (c == ')' || c == ']' || c == '}') {
            if (open.empty()) {
                out.push_back(problem("c++", file, text, i, 1, Severity::Error, "CPP002", std::string("A '") + c + "' with nothing open before it"));
            } else if (closer(open.back().c) != c) {
                int line = 0, col = 0;
                lineColOf(text, open.back().at, line, col);
                out.push_back(problem("c++", file, text, i, 1, Severity::Error, "CPP002",
                                      std::string("This '") + c + "' closes the '" + open.back().c + "' of line " + std::to_string(line) +
                                          ", which wants a '" + closer(open.back().c) + "'"));
                open.pop_back();
            } else {
                open.pop_back();
            }
        }
        if (out.size() >= 50) return;
    }
    for (const Open& o : open)
        out.push_back(problem("c++", file, text, o.at, 1, Severity::Error, "CPP001",
                              std::string("This '") + o.c + "' is never closed (add '" + closer(o.c) + "')"));
}

// SQL (.sql): SQLite's own parser reads it (kke/storage/SqliteStore.h); only what it cannot read is reported.
void checkSql(std::string_view text, std::string_view file, std::vector<Diagnostic>& out) {
    for (const storage::SqlProblem& p : storage::checkSqlText(text))
        out.push_back(problem("sql", file, text, p.at, 1, Severity::Error, "SQL001", p.message));
}

std::string extOf(std::string_view file) {
    std::string e = std::filesystem::path(std::string(file)).extension().string();
    for (char& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}

// The word around `offset`; C++ keeps "::" in it so kke::Key::A finds its own entry.
std::string_view wordAt(Lang lang, std::string_view text, size_t offset) {
    auto part = [&](size_t i) { return identChar(text[i]) || (lang == Lang::Cpp && text[i] == ':'); };
    if (offset >= text.size() || !identChar(text[offset])) return {};
    size_t b = offset, e = offset;
    while (b > 0 && part(b - 1)) --b;
    while (e < text.size() && identChar(text[e])) ++e;
    while (b < e && text[b] == ':') ++b;
    return text.substr(b, e - b);
}

std::string cppHover(std::string_view word) {
    if (word.empty()) return {};
    const size_t colons = word.rfind("::");
    const std::string_view last = colons == std::string_view::npos ? word : word.substr(colons + 2);
    std::string out;
    int shown = 0;
    for (const ApiEntry& e : cppApi()) {
        if (last != e.name) continue;
        // kke::Key::A only matches entries whose signature names that scope.
        if (colons != std::string_view::npos && std::string_view(e.signature).find(word.substr(0, colons)) == std::string_view::npos) continue;
        if (shown == 4) {
            out += "\n...";
            break;
        }
        if (!out.empty()) out += "\n\n";
        out += e.signature;
        if (*e.doc) out += std::string("\n") + e.doc;
        out += std::string("\n#include \"") + e.header + "\"";
        ++shown;
    }
    return out;
}

} // namespace

size_t offsetOf(std::string_view text, int line, int col) {
    size_t at = 0;
    for (int l = 1; l < line && at < text.size(); ++l) {
        const size_t n = text.find('\n', at);
        if (n == std::string_view::npos) return text.size();
        at = n + 1;
    }
    size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    return std::min(at + size_t(std::max(col, 1) - 1), end);
}

void lineColOf(std::string_view text, size_t offset, int& line, int& col) {
    offset = std::min(offset, text.size());
    line = 1;
    size_t start = 0;
    for (size_t i = 0; i < offset; ++i)
        if (text[i] == '\n') {
            ++line;
            start = i + 1;
        }
    col = int(offset - start) + 1;
}

std::vector<Diagnostic> check(Lang lang, std::string_view text, std::string_view file) {
    std::vector<Diagnostic> out;
    switch (lang) {
    case Lang::Lua:
#if KKE_ENABLE_LUA
        out = luaCheck(text, file);
#endif
        break;
    case Lang::Json: checkJson(text, file, out); break;
    case Lang::Yaml: checkYaml(text, file, out); break;
    case Lang::Cpp: checkCpp(text, file, out); break;
    case Lang::Markup: {
        const std::string e = extOf(file);
        if (e == ".rcss" || e == ".css") checkBraces(text, file, out);
        else checkMarkup(text, file, e == ".html" || e == ".htm", out);
        break;
    }
    default:
        if (extOf(file) == ".sql") checkSql(text, file, out);
        break;
    }
    return out;
}

namespace {

Diagnostic whole(std::string_view source, const std::filesystem::path& file, Severity sev, std::string code, std::string message) {
    Diagnostic d;
    d.source = std::string(source);
    d.file = file.generic_string();
    d.severity = sev;
    d.code = std::move(code);
    d.message = std::move(message);
    return d; // line 0: the whole file
}

// game.json: what the launcher and the engine read from it, said plainly when it is the wrong shape.
void checkGameJson(const nlohmann::json& j, std::string_view text, std::string_view file, std::vector<Diagnostic>& out) {
    auto at = [&](const char* key) {
        const std::string quoted = std::string("\"") + key + "\"";
        const size_t p = text.find(quoted);
        return p == std::string_view::npos ? size_t(0) : p;
    };
    if (!j.is_object()) {
        out.push_back(problem("game.json", file, text, 0, 1, Severity::Error, "G001", "game.json must be an object { ... }"));
        return;
    }
    for (const char* key : { "id", "title" })
        if (!j.contains(key)) out.push_back(problem("game.json", file, text, 0, 1, Severity::Warning, "G002", std::string("game.json has no \"") + key + "\" (the launcher shows it)"));
        else if (!j[key].is_string()) out.push_back(problem("game.json", file, text, at(key), strlen(key) + 2, Severity::Error, "G003", std::string("\"") + key + "\" must be text"));
    for (const char* key : { "modules", "packs", "tags" }) {
        if (!j.contains(key)) continue;
        bool ok = j[key].is_array();
        if (ok)
            for (const auto& v : j[key]) ok = ok && v.is_string();
        if (!ok) out.push_back(problem("game.json", file, text, at(key), strlen(key) + 2, Severity::Error, "G004", std::string("\"") + key + "\" must be a list of text: [\"a\", \"b\"]"));
    }
}

} // namespace

std::vector<Diagnostic> checkFile(const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return { whole("file", path, Severity::Error, "F001", "no such file") };
    std::string ext = path.extension().string();
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    // The project's database (a SQLite file: the engine's save store, the project registry).
    if (ext == ".db" || ext == ".sqlite" || ext == ".sqlite3") {
        long long rows = -1;
        std::vector<Diagnostic> out;
        for (const std::string& why : storage::checkDatabaseFile(path.string(), &rows)) out.push_back(whole("database", path, Severity::Error, "D001", "Database: " + why));
        return out;
    }
    std::string text;
    {
        std::ifstream in(path, std::ios::binary);
        if (!in) return { whole("file", path, Severity::Error, "F002", "can't read it") };
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::string name = path.generic_string();
    // JSON lines (the project's history log): one JSON value a line.
    if (ext == ".jsonl") {
        std::vector<Diagnostic> out;
        size_t start = 0;
        while (start < text.size()) {
            size_t end = text.find('\n', start);
            if (end == std::string::npos) end = text.size();
            const std::string_view line = std::string_view(text).substr(start, end - start);
            if (line.find_first_not_of(" \t\r") != std::string_view::npos && !nlohmann::json::accept(line)) {
                Diagnostic d = problem("json", name, text, start, std::max<size_t>(line.size(), 1), Severity::Error, "J002", "JSON lines: this line is not one JSON value");
                out.push_back(std::move(d));
            }
            start = end + 1;
        }
        return out;
    }
    std::vector<Diagnostic> out = check(langForPath(name), text, name);
    if (path.filename() == "game.json" && out.empty()) {
        const nlohmann::json j = nlohmann::json::parse(text.begin(), text.end(), nullptr, false, true);
        if (!j.is_discarded()) checkGameJson(j, text, name, out);
    }
    return out;
}

std::string hover(Lang lang, std::string_view text, size_t offset) {
    if (lang == Lang::Cpp) return cppHover(wordAt(lang, text, offset));
#if KKE_ENABLE_LUA
    if (lang == Lang::Lua) {
        int line = 0, col = 0;
        lineColOf(text, offset, line, col);
        for (const LuaToken& t : luaTokens(text)) {
            if (t.line != line || col < t.col || col >= t.col + t.len) continue;
            if (t.id.empty()) return {};
            return defaultLuaChecker().hoverText(t.id);
        }
    }
#endif
    return {};
}

} // namespace kke::code
