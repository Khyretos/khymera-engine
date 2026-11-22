// The Code tab's problems and tooltips (kke/CodeCheck.h).
#include "kke/CodeCheck.h"

#if KKE_ENABLE_LUA
#include "kke/LuaCheck.h"
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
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
    case Lang::Markup: {
        const std::string e = extOf(file);
        if (e == ".rcss" || e == ".css") checkBraces(text, file, out);
        else checkMarkup(text, file, e == ".html" || e == ".htm", out);
        break;
    }
    default: break;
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
