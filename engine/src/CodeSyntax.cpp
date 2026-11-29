#include "khy/CodeSyntax.h"
#include "khy/CodeCheck.h"

#include <algorithm>
#include <cctype>
#include <deque>
#include <unordered_set>
#include <utility>

namespace khy::code {

namespace {

bool endsWith(const std::string& s, const char* suffix) {
    const std::string x(suffix);
    return s.size() >= x.size() && std::equal(x.rbegin(), x.rend(), s.rbegin(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
}

bool identStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool identChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

const std::unordered_set<std::string>& set(const std::vector<std::string>& v) {
    static thread_local std::vector<const std::vector<std::string>*> keys;
    static thread_local std::deque<std::unordered_set<std::string>> sets; // deque: a new set never moves the ones handed out
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i] == &v) return sets[i];
    keys.push_back(&v);
    sets.emplace_back(v.begin(), v.end());
    return sets.back();
}

const std::vector<std::string>& luaTypes() {
    static const std::vector<std::string> t = { "nil", "true", "false", "self" };
    return t;
}
const std::vector<std::string>& cppTypes() {
    static const std::vector<std::string> t = { "int", "float", "double", "bool", "char", "void", "auto", "size_t", "uint8_t", "uint16_t", "uint32_t",
        "uint64_t", "int8_t", "int16_t", "int32_t", "int64_t", "string", "vector", "true", "false", "nullptr", "this", "unsigned", "long", "short", "signed" };
    return t;
}
const std::vector<std::string>& dataTypes() {
    static const std::vector<std::string> t = { "true", "false", "null", "yes", "no", "on", "off" };
    return t;
}

void add(std::vector<Span>& out, size_t b, size_t e, Tok t) {
    if (e > b) out.push_back({ uint32_t(b), uint32_t(e), t });
}

// Python and CMake: '#' comments, quotes, numbers, words from a list (CMake commands and keywords in any case).
void scanHash(Lang lang, std::string_view s, std::vector<Span>& out) {
    static const std::unordered_set<std::string> py = { "and", "as", "assert", "async", "await", "break", "class", "continue", "def", "del", "elif", "else",
        "except", "finally", "for", "from", "global", "if", "import", "in", "is", "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try", "while",
        "with", "yield" };
    static const std::unordered_set<std::string> pyTypes = { "True", "False", "None", "self", "int", "str", "float", "bool", "list", "dict", "set", "tuple" };
    static const std::unordered_set<std::string> cm = { "add_custom_command", "add_custom_target", "add_definitions", "add_executable", "add_library",
        "add_subdirectory", "add_test", "cmake_minimum_required", "else", "elseif", "endforeach", "endfunction", "endif", "endmacro", "endwhile", "file",
        "find_package", "foreach", "function", "if", "include", "install", "list", "macro", "message", "option", "project", "return", "set",
        "set_target_properties", "string", "target_compile_definitions", "target_compile_options", "target_include_directories", "target_link_libraries",
        "target_sources", "while" };
    const bool python = lang == Lang::Python;
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        const char c = s[i];
        if (c == '#') { add(out, i, n, Tok::Comment); return; }
        if (c == '"' || (python && c == '\'')) {
            size_t j = i + 1;
            while (j < n && s[j] != c) j += (s[j] == '\\' && j + 1 < n) ? 2 : 1;
            j = std::min(n, j + 1);
            add(out, i, j, Tok::String);
            i = j;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c))) {
            size_t j = i + 1;
            while (j < n && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '.')) ++j;
            add(out, i, j, Tok::Number);
            i = j;
            continue;
        }
        if (c == '$' && i + 1 < n && s[i + 1] == '{') { // CMake ${VARIABLE}
            const size_t e = s.find('}', i);
            const size_t j = e == std::string_view::npos ? n : e + 1;
            add(out, i, j, Tok::Type);
            i = j;
            continue;
        }
        if (identChar(c)) {
            size_t j = i + 1;
            while (j < n && identChar(s[j])) ++j;
            std::string w(s.substr(i, j - i));
            if (!python) for (char& ch : w) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            if (python ? py.count(w) : cm.count(w)) add(out, i, j, Tok::Keyword);
            else if (python && pyTypes.count(w)) add(out, i, j, Tok::Type);
            i = j;
            continue;
        }
        ++i;
    }
}

// Lua, C++: shared scanner, the comment and string syntax differ.
void scanCode(Lang lang, std::string_view s, State& st, std::vector<Span>& out) {
    const bool lua = lang == Lang::Lua;
    const auto& kw = set(keywords(lang));
    const auto& ty = set(lua ? luaTypes() : cppTypes());
    size_t i = 0;
    const size_t n = s.size();
    if (st.inBlock || st.longLevel >= 0) {
        // Continue a block comment or long string from the line's start.
        const bool isComment = st.inBlock;
        size_t j = 0;
        bool closed = false;
        if (lua) {
            const std::string close = "]" + std::string(size_t(std::max(0, st.longLevel < 0 ? 0 : st.longLevel)), '=') + "]";
            const size_t at = s.find(close);
            if (at != std::string_view::npos) { j = at + close.size(); closed = true; }
        } else {
            const size_t at = s.find("*/");
            if (at != std::string_view::npos) { j = at + 2; closed = true; }
        }
        add(out, 0, closed ? j : n, isComment ? Tok::Comment : Tok::String);
        if (!closed) return;
        st.inBlock = false;
        st.longLevel = -1;
        i = j;
    }
    while (i < n) {
        const char c = s[i];
        if (lua && c == '-' && i + 1 < n && s[i + 1] == '-') {
            // --[[ block ]] or --[==[ ... ]==], else a line comment.
            size_t k = i + 2;
            if (k < n && s[k] == '[') {
                size_t eq = 0;
                size_t m = k + 1;
                while (m < n && s[m] == '=') { ++eq; ++m; }
                if (m < n && s[m] == '[') {
                    const std::string close = "]" + std::string(eq, '=') + "]";
                    const size_t at = s.find(close, m + 1);
                    if (at == std::string_view::npos) {
                        add(out, i, n, Tok::Comment);
                        st.inBlock = true;
                        st.longLevel = int(eq);
                        return;
                    }
                    add(out, i, at + close.size(), Tok::Comment);
                    i = at + close.size();
                    continue;
                }
            }
            add(out, i, n, Tok::Comment);
            return;
        }
        if (!lua && c == '/' && i + 1 < n && s[i + 1] == '/') { add(out, i, n, Tok::Comment); return; }
        if (!lua && c == '/' && i + 1 < n && s[i + 1] == '*') {
            const size_t at = s.find("*/", i + 2);
            if (at == std::string_view::npos) { add(out, i, n, Tok::Comment); st.inBlock = true; return; }
            add(out, i, at + 2, Tok::Comment);
            i = at + 2;
            continue;
        }
        if (!lua && c == '#' ) { // preprocessor line
            size_t k = i + 1;
            while (k < n && std::isspace(static_cast<unsigned char>(s[k]))) ++k;
            size_t e = k;
            while (e < n && identChar(s[e])) ++e;
            add(out, i, e, Tok::Keyword);
            i = e;
            continue;
        }
        if (c == '"' || c == '\'') {
            size_t j = i + 1;
            while (j < n && s[j] != c) j += (s[j] == '\\' && j + 1 < n) ? 2 : 1;
            j = std::min(n, j + 1);
            add(out, i, j, Tok::String);
            i = j;
            continue;
        }
        if (lua && c == '[') { // long string
            size_t eq = 0, m = i + 1;
            while (m < n && s[m] == '=') { ++eq; ++m; }
            if (m < n && s[m] == '[') {
                const std::string close = "]" + std::string(eq, '=') + "]";
                const size_t at = s.find(close, m + 1);
                if (at == std::string_view::npos) { add(out, i, n, Tok::String); st.longLevel = int(eq); return; }
                add(out, i, at + close.size(), Tok::String);
                i = at + close.size();
                continue;
            }
        }
        if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            size_t j = i + 1;
            while (j < n && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '.' || s[j] == '_')) ++j;
            add(out, i, j, Tok::Number);
            i = j;
            continue;
        }
        if (identStart(c)) {
            size_t j = i + 1;
            while (j < n && identChar(s[j])) ++j;
            const std::string w(s.substr(i, j - i));
            if (kw.count(w)) add(out, i, j, Tok::Keyword);
            else if (ty.count(w)) add(out, i, j, Tok::Type);
            i = j;
            continue;
        }
        if (std::ispunct(static_cast<unsigned char>(c)) && c != '_') add(out, i, i + 1, Tok::Punct);
        ++i;
    }
}

void scanJson(std::string_view s, std::vector<Span>& out) {
    const auto& lit = set(dataTypes());
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        const char c = s[i];
        if (c == '"') {
            size_t j = i + 1;
            while (j < n && s[j] != '"') j += (s[j] == '\\' && j + 1 < n) ? 2 : 1;
            j = std::min(n, j + 1);
            size_t k = j;
            while (k < n && s[k] == ' ') ++k;
            add(out, i, j, k < n && s[k] == ':' ? Tok::Key : Tok::String); // "name": is a key
            i = j;
        } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '-' && i + 1 < n && std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            size_t j = i + 1;
            while (j < n && (std::isdigit(static_cast<unsigned char>(s[j])) || s[j] == '.' || s[j] == 'e' || s[j] == 'E' || s[j] == '+' || s[j] == '-')) ++j;
            add(out, i, j, Tok::Number);
            i = j;
        } else if (identStart(c)) {
            size_t j = i + 1;
            while (j < n && identChar(s[j])) ++j;
            if (lit.count(std::string(s.substr(i, j - i)))) add(out, i, j, Tok::Type);
            i = j;
        } else {
            if (std::ispunct(static_cast<unsigned char>(c))) add(out, i, i + 1, Tok::Punct);
            ++i;
        }
    }
}

void scanYaml(std::string_view s, std::vector<Span>& out) {
    const auto& lit = set(dataTypes());
    const size_t n = s.size();
    size_t i = 0;
    while (i < n && s[i] == ' ') ++i;
    if (i < n && s[i] == '#') { add(out, i, n, Tok::Comment); return; }
    if (i < n && s[i] == '-') { add(out, i, i + 1, Tok::Punct); ++i; while (i < n && s[i] == ' ') ++i; }
    // key: at the start of the line (a word or a quoted word, then a colon)
    size_t j = i;
    if (j < n && (s[j] == '"' || s[j] == '\'')) {
        const char q = s[j++];
        while (j < n && s[j] != q) ++j;
        if (j < n) ++j;
    } else {
        while (j < n && s[j] != ':' && s[j] != '#') ++j;
    }
    if (j < n && s[j] == ':' && (j + 1 == n || s[j + 1] == ' ')) {
        size_t e = j;
        while (e > i && s[e - 1] == ' ') --e;
        add(out, i, e, Tok::Key);
        add(out, j, j + 1, Tok::Punct);
        i = j + 1;
    }
    while (i < n) {
        const char c = s[i];
        if (c == '#' && (i == 0 || s[i - 1] == ' ')) { add(out, i, n, Tok::Comment); return; }
        if (c == '"' || c == '\'') {
            size_t k = i + 1;
            while (k < n && s[k] != c) k += (s[k] == '\\' && c == '"' && k + 1 < n) ? 2 : 1;
            k = std::min(n, k + 1);
            add(out, i, k, Tok::String);
            i = k;
        } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '-' && i + 1 < n && std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            size_t k = i + 1;
            while (k < n && (std::isalnum(static_cast<unsigned char>(s[k])) || s[k] == '.')) ++k;
            add(out, i, k, Tok::Number);
            i = k;
        } else if (identStart(c)) {
            size_t k = i + 1;
            while (k < n && identChar(s[k])) ++k;
            if (lit.count(std::string(s.substr(i, k - i)))) add(out, i, k, Tok::Type);
            i = k;
        } else {
            ++i;
        }
    }
}

// RML, XML, HTML, and RCSS's braces: <tag attr="value">, <!-- comments -->.
void scanMarkup(std::string_view s, State& st, std::vector<Span>& out) {
    const size_t n = s.size();
    size_t i = 0;
    if (st.inBlock) {
        const size_t at = s.find("-->");
        if (at == std::string_view::npos) { add(out, 0, n, Tok::Comment); return; }
        add(out, 0, at + 3, Tok::Comment);
        st.inBlock = false;
        i = at + 3;
    }
    bool inTag = false;
    while (i < n) {
        const char c = s[i];
        if (!inTag && s.compare(i, 4, "<!--") == 0) {
            const size_t at = s.find("-->", i + 4);
            if (at == std::string_view::npos) { add(out, i, n, Tok::Comment); st.inBlock = true; return; }
            add(out, i, at + 3, Tok::Comment);
            i = at + 3;
        } else if (!inTag && c == '<') {
            size_t j = i + 1;
            if (j < n && (s[j] == '/' || s[j] == '?' || s[j] == '!')) ++j;
            while (j < n && (identChar(s[j]) || s[j] == '-' || s[j] == ':')) ++j;
            add(out, i, j, Tok::Tag);
            i = j;
            inTag = true;
        } else if (inTag && c == '>') {
            add(out, i, i + 1, Tok::Tag);
            ++i;
            inTag = false;
        } else if (inTag && (c == '"' || c == '\'')) {
            size_t j = i + 1;
            while (j < n && s[j] != c) ++j;
            j = std::min(n, j + 1);
            add(out, i, j, Tok::String);
            i = j;
        } else if (inTag && identStart(c)) {
            size_t j = i + 1;
            while (j < n && (identChar(s[j]) || s[j] == '-' || s[j] == ':')) ++j;
            add(out, i, j, Tok::Attribute);
            i = j;
        } else if (!inTag && c == '{' && i + 1 < n && s[i + 1] == '{') { // {{ data binding }}
            const size_t at = s.find("}}", i + 2);
            const size_t e = at == std::string_view::npos ? n : at + 2;
            add(out, i, e, Tok::Keyword);
            i = e;
        } else if (!inTag && (c == '/' && i + 1 < n && s[i + 1] == '*')) { // RCSS comment
            const size_t at = s.find("*/", i + 2);
            const size_t e = at == std::string_view::npos ? n : at + 2;
            add(out, i, e, Tok::Comment);
            i = e;
        } else {
            ++i;
        }
    }
}

void scanMarkdown(std::string_view s, State& st, std::vector<Span>& out) {
    if (s.rfind("```", 0) == 0) {
        st.inFence = !st.inFence;
        add(out, 0, s.size(), Tok::Punct);
        return;
    }
    if (st.inFence) { add(out, 0, s.size(), Tok::String); return; }
    size_t h = 0;
    while (h < s.size() && s[h] == '#') ++h;
    if (h > 0 && h <= 6 && h < s.size() && s[h] == ' ') { add(out, 0, s.size(), Tok::Heading); return; }
    if (s.rfind("> ", 0) == 0) { add(out, 0, s.size(), Tok::Comment); return; }
    size_t i = 0;
    while (i < s.size() && s[i] == ' ') ++i;
    if (i + 1 < s.size() && (s[i] == '-' || s[i] == '*') && s[i + 1] == ' ') add(out, i, i + 1, Tok::Punct);
    for (size_t k = i; k < s.size(); ++k)
        if (s[k] == '`') {
            const size_t e = s.find('`', k + 1);
            if (e == std::string_view::npos) break;
            add(out, k, e + 1, Tok::String);
            k = e;
        }
}

} // namespace

Lang langForPath(const std::string& path) {
    if (endsWith(path, ".lua")) return Lang::Lua;
    for (const char* e : { ".cpp", ".cc", ".cxx", ".h", ".hpp", ".hh", ".c", ".glsl", ".comp", ".frag", ".vert" })
        if (endsWith(path, e)) return Lang::Cpp;
    if (endsWith(path, ".json") || endsWith(path, ".jsonc") || endsWith(path, ".tmj") || endsWith(path, ".tsj")) return Lang::Json; // Tiled maps and tilesets too
    if (endsWith(path, ".yaml") || endsWith(path, ".yml")) return Lang::Yaml;
    for (const char* e : { ".rml", ".rcss", ".xml", ".html", ".htm", ".svg", ".tmx", ".tsx" })
        if (endsWith(path, e)) return Lang::Markup;
    if (endsWith(path, ".md") || endsWith(path, ".markdown")) return Lang::Markdown;
    if (endsWith(path, ".py")) return Lang::Python;
    if (endsWith(path, ".cmake") || endsWith(path, "CMakeLists.txt")) return Lang::Cmake;
    return Lang::Plain;
}

const char* langName(Lang lang) {
    switch (lang) {
    case Lang::Lua: return "Lua";
    case Lang::Cpp: return "C++";
    case Lang::Json: return "JSON";
    case Lang::Yaml: return "YAML";
    case Lang::Markup: return "RML / XML";
    case Lang::Markdown: return "Markdown";
    case Lang::Python: return "Python";
    case Lang::Cmake: return "CMake";
    default: return "Text";
    }
}

const std::vector<std::string>& keywords(Lang lang) {
    static const std::vector<std::string> lua = { "and", "break", "do", "else", "elseif", "end", "for", "function", "goto", "if", "in", "local", "not", "or",
        "repeat", "return", "then", "until", "while" };
    static const std::vector<std::string> cpp = { "alignas", "alignof", "break", "case", "catch", "class", "concept", "const", "constexpr", "continue",
        "default", "delete", "do", "else", "enum", "explicit", "extern", "final", "for", "friend", "goto", "if", "inline", "mutable", "namespace", "new",
        "noexcept", "operator", "override", "private", "protected", "public", "requires", "return", "sizeof", "static", "static_assert", "struct", "switch",
        "template", "throw", "try", "typedef", "typename", "union", "using", "virtual", "volatile", "while" };
    static const std::vector<std::string> none;
    return lang == Lang::Lua ? lua : lang == Lang::Cpp ? cpp : none;
}

void highlightLine(Lang lang, std::string_view line, State& state, std::vector<Span>& out) {
    out.clear();
    switch (lang) {
    case Lang::Lua:
    case Lang::Cpp: scanCode(lang, line, state, out); break;
    case Lang::Json: scanJson(line, out); break;
    case Lang::Yaml: scanYaml(line, out); break;
    case Lang::Markup: scanMarkup(line, state, out); break;
    case Lang::Markdown: scanMarkdown(line, state, out); break;
    case Lang::Python:
    case Lang::Cmake: scanHash(lang, line, out); break;
    default: break;
    }
}

std::vector<std::string> complete(Lang lang, std::string_view text, size_t cursor, size_t& wordStart, size_t max) {
    cursor = std::min(cursor, text.size());
    size_t b = cursor;
    while (b > 0 && (identChar(text[b - 1]) || (lang == Lang::Lua && text[b - 1] == '.') || (lang == Lang::Cpp && text[b - 1] == ':'))) --b;
    // C++: "khy::Ke" completes "Key" after the last "::" (the engine's names are listed short).
    if (lang == Lang::Cpp)
        if (const size_t c = text.substr(b, cursor - b).rfind("::"); c != std::string_view::npos) b += c + 2;
    while (b < cursor && text[b] == ':') ++b;
    wordStart = b;
    const std::string prefix(text.substr(b, cursor - b));
    std::vector<std::string> out;
    if (prefix.size() < 2) return out;
    auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string lp = lower(prefix);
    std::unordered_set<std::string> seen;
    std::vector<std::pair<int, std::string>> found; // rank, word
    auto offer = [&](std::string_view w, int rank) {
        if (w.size() <= prefix.size()) return;
        for (size_t i = 0; i < lp.size(); ++i) // case-blind prefix test first: no allocation for the many that miss
            if (char(std::tolower(static_cast<unsigned char>(w[i]))) != lp[i]) return;
        if (seen.insert(std::string(w)).second) found.push_back({ rank + (w.compare(0, prefix.size(), prefix) == 0 ? 0 : 5), std::string(w) });
    };
    for (const std::string& k : keywords(lang)) offer(k, 0);
    if (lang == Lang::Lua)
        for (const std::string& n : luaApiNames()) offer(n, 1);
    if (lang == Lang::Cpp)
        for (const ApiEntry& e : cppApi()) offer(e.name, 1);
    // Words in the file, not the one being typed.
    for (size_t i = 0; i < text.size();) {
        if (!identStart(text[i])) { ++i; continue; }
        size_t j = i + 1;
        while (j < text.size() && identChar(text[j])) ++j;
        if (!(i <= cursor && cursor <= j)) offer(text.substr(i, j - i), 2);
        i = j;
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& c) {
        return a.first != c.first ? a.first < c.first : a.second.size() < c.second.size();
    });
    for (size_t i = 0; i < found.size() && i < max; ++i) out.push_back(found[i].second);
    return out;
}

} // namespace khy::code
