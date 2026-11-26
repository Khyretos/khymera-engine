#include "kke/UiCheck.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <regex>

namespace kke::uicheck {

std::string Finding::message() const { return file + ":" + std::to_string(line) + ": " + text; }

namespace {

struct Attr {
    std::string name, value;
    int line = 1;
};

// Walks a page's tags and text: each attribute of each tag, and each {{ expression }} in text. A small reader, not a parser:
// it is only asked where things are.
struct Scan {
    std::vector<Attr> attrs;                       // every attribute of every tag
    std::vector<std::pair<std::string, int>> text; // every {{ expression }}: the expression and its line
};

Scan scan(const std::string& s) {
    Scan out;
    int line = 1;
    size_t i = 0;
    auto skipTo = [&](const char* end) { // past `end`, counting lines
        const size_t at = s.find(end, i);
        const size_t stop = at == std::string::npos ? s.size() : at + std::char_traits<char>::length(end);
        for (; i < stop; ++i)
            if (s[i] == '\n') ++line;
    };
    while (i < s.size()) {
        if (s.compare(i, 4, "<!--") == 0) {
            skipTo("-->");
        } else if (s[i] == '<' && i + 1 < s.size() && (std::isalpha(static_cast<unsigned char>(s[i + 1])) != 0)) {
            ++i;
            while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) && s[i] != '>' && s[i] != '/') ++i; // the tag name
            while (i < s.size() && s[i] != '>') {
                if (s[i] == '\n') ++line;
                if (std::isspace(static_cast<unsigned char>(s[i])) || s[i] == '/') {
                    ++i;
                    continue;
                }
                Attr a;
                a.line = line;
                while (i < s.size() && s[i] != '=' && s[i] != '>' && s[i] != '/' && !std::isspace(static_cast<unsigned char>(s[i]))) a.name += s[i++];
                while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
                    if (s[i] == '\n') ++line;
                    ++i;
                }
                if (i < s.size() && s[i] == '=') {
                    ++i;
                    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
                        if (s[i] == '\n') ++line;
                        ++i;
                    }
                    if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
                        const char q = s[i++];
                        while (i < s.size() && s[i] != q) {
                            if (s[i] == '\n') ++line;
                            a.value += s[i++];
                        }
                        if (i < s.size()) ++i;
                    } else {
                        while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) && s[i] != '>') a.value += s[i++];
                    }
                }
                if (!a.name.empty()) out.attrs.push_back(std::move(a));
            }
        } else if (s.compare(i, 2, "{{") == 0) {
            const int at = line;
            const size_t end = s.find("}}", i + 2);
            const std::string expr = s.substr(i + 2, end == std::string::npos ? std::string::npos : end - i - 2);
            out.text.emplace_back(expr, at);
            skipTo("}}");
        } else {
            if (s[i] == '\n') ++line;
            ++i;
        }
    }
    return out;
}

bool startsWith(const std::string& s, const char* p) { return s.compare(0, std::char_traits<char>::length(p), p) == 0; }

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// The names an expression reads: identifiers that are not members (after a dot), not inside a string, not a number and not a call.
std::vector<std::string> namesIn(const std::string& e) {
    std::vector<std::string> out;
    static const std::set<std::string> words = { "true", "false", "null", "and", "or", "not" };
    size_t i = 0;
    while (i < e.size()) {
        const char c = e[i];
        if (c == '\'' || c == '"') {
            const size_t end = e.find(c, i + 1);
            i = end == std::string::npos ? e.size() : end + 1;
        } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            size_t j = i;
            while (j < e.size() && (std::isalnum(static_cast<unsigned char>(e[j])) || e[j] == '_')) ++j;
            const std::string name = e.substr(i, j - i);
            size_t before = i;
            while (before > 0 && std::isspace(static_cast<unsigned char>(e[before - 1]))) --before;
            const bool member = before > 0 && e[before - 1] == '.';
            size_t after = j;
            while (after < e.size() && std::isspace(static_cast<unsigned char>(e[after]))) ++after;
            const bool call = after < e.size() && e[after] == '(';
            if (!member && !call && words.count(name) == 0) out.push_back(name);
            i = j;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            while (i < e.size() && (std::isalnum(static_cast<unsigned char>(e[i])) || e[i] == '.')) ++i;
        } else {
            ++i;
        }
    }
    return out;
}

bool isBinding(const std::string& name) {
    return startsWith(name, "data-") && name != "data-model" && !startsWith(name, "data-kke-");
}

} // namespace

std::set<std::string> idsOf(const std::string& markup) {
    std::set<std::string> ids;
    for (const Attr& a : scan(markup).attrs)
        if (a.name == "id" && !a.value.empty()) ids.insert(a.value);
    return ids;
}

std::vector<std::string> styleSheetsOf(const std::string& markup) {
    std::vector<std::string> out;
    static const std::regex link(R"(<link\b[^>]*\bhref\s*=\s*["']([^"']+)["'])", std::regex::icase);
    for (std::sregex_iterator it(markup.begin(), markup.end(), link), end; it != end; ++it) out.push_back((*it)[1].str());
    return out;
}

std::vector<Finding> bindings(const std::string& file, const std::string& markup, const std::set<std::string>& published) {
    std::vector<Finding> out;
    const Scan sc = scan(markup);
    // Names a data-for makes inside its rows: "item, i : list" makes item and i; with no names the row is "it" and the index "it_index".
    std::set<std::string> local = { "it", "it_index" };
    for (const Attr& a : sc.attrs) {
        if (a.name != "data-for") continue;
        const size_t colon = a.value.find(':');
        if (colon == std::string::npos) continue;
        std::string names = a.value.substr(0, colon);
        for (char& c : names)
            if (c == ',') c = ' ';
        size_t i = 0;
        while (i < names.size()) {
            while (i < names.size() && std::isspace(static_cast<unsigned char>(names[i]))) ++i;
            size_t j = i;
            while (j < names.size() && !std::isspace(static_cast<unsigned char>(names[j]))) ++j;
            if (j > i) {
                local.insert(names.substr(i, j - i));
                local.insert(names.substr(i, j - i) + "_index");
            }
            i = j;
        }
    }
    auto check = [&](const std::string& what, const std::string& expr, int line) {
        std::set<std::string> said;
        for (const std::string& n : namesIn(expr)) {
            if (local.count(n) || published.count(n) || !said.insert(n).second) continue;
            out.push_back({ file, line, what + " uses '" + n + "', which the game does not publish: nothing fills it" });
        }
    };
    for (const Attr& a : sc.attrs) {
        if (a.name == "data-model") {
            // A model a script cannot make: the page's bindings have nothing to read.
            if (published.empty()) out.push_back({ file, a.line, "data-model=\"" + a.value + "\" names a data model the game does not publish" });
            continue;
        }
        if (!isBinding(a.name)) continue;
        std::string expr = a.value;
        if (a.name == "data-for") {
            const size_t colon = expr.find(':');
            if (colon == std::string::npos) continue;
            expr = expr.substr(colon + 1);
        }
        check(a.name + "=\"" + trim(a.value) + "\"", expr, a.line);
    }
    for (const auto& [expr, line] : sc.text) check("{{" + trim(expr) + "}}", expr, line);
    std::sort(out.begin(), out.end(), [](const Finding& a, const Finding& b) { return a.line < b.line; });
    return out;
}

std::vector<Finding> ids(const std::string& scriptFile, const std::string& script,
                         const std::function<std::optional<std::string>(const std::string&)>& readPage) {
    std::vector<Finding> out;
    static const std::regex load(R"((?:local\s+)?([A-Za-z_]\w*)\s*=\s*ui\.load\(\s*["']([^"']+)["'])");
    static const std::regex call(R"(\bui\.(text|rml|class|property|onClick|draggable|onDrop|animate)\(\s*([A-Za-z_]\w*)\s*,\s*["']([^"']+)["'])");
    std::map<std::string, std::string> pageOf;                 // variable -> page name
    std::map<std::string, std::set<std::string>> idsOfPage;     // page name -> its ids (read once)
    int lineNo = 0;
    size_t at = 0;
    while (at <= script.size()) {
        const size_t nl = script.find('\n', at);
        const std::string line = script.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
        ++lineNo;
        const std::string t = trim(line);
        if (!startsWith(t, "--")) {
            std::smatch m;
            if (std::regex_search(line, m, load)) pageOf[m[1].str()] = m[2].str();
            if (std::regex_search(line, m, call)) {
                const auto var = pageOf.find(m[2].str());
                if (var != pageOf.end()) {
                    auto known = idsOfPage.find(var->second);
                    if (known == idsOfPage.end()) {
                        const std::optional<std::string> markup = readPage(var->second);
                        known = idsOfPage.emplace(var->second, markup ? idsOf(*markup) : std::set<std::string>{ "\x01" }).first; // "\x01": not readable, not judged
                    }
                    if (known->second.count("\x01") == 0 && known->second.count(m[3].str()) == 0)
                        out.push_back({ scriptFile, lineNo, "ui." + m[1].str() + ": " + var->second + " has no element with id '" + m[3].str() + "'" });
                }
            }
        }
        if (nl == std::string::npos) break;
        at = nl + 1;
    }
    return out;
}

} // namespace kke::uicheck
