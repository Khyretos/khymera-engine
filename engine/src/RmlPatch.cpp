#include "khy/RmlPatch.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>
#include <utility>

namespace khy::rmlpatch {
namespace {

bool nameChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ':'; }

// Where the tag starting at `at` ('<') ends: just past its '>', minding quotes.
size_t tagEnd(const std::string& t, size_t at) {
    char quote = 0;
    for (size_t i = at + 1; i < t.size(); ++i) {
        const char c = t[i];
        if (quote) {
            if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '>') {
            return i + 1;
        }
    }
    return std::string::npos;
}

// An attribute's value in the opening tag t[a, b) ("" and false when absent).
bool attribute(const std::string& t, size_t a, size_t b, const std::string& name, size_t& valueStart, size_t& valueEnd) {
    size_t i = a + 1;
    while (i < b && nameChar(t[i])) ++i; // the tag name
    while (i < b) {
        while (i < b && std::isspace(static_cast<unsigned char>(t[i]))) ++i;
        const size_t ns = i;
        while (i < b && nameChar(t[i])) ++i;
        if (i == ns) {
            ++i;
            continue;
        }
        const std::string n = t.substr(ns, i - ns);
        while (i < b && std::isspace(static_cast<unsigned char>(t[i]))) ++i;
        if (i >= b || t[i] != '=') continue;
        ++i;
        while (i < b && std::isspace(static_cast<unsigned char>(t[i]))) ++i;
        if (i >= b) break;
        const char q = t[i];
        size_t vs = i, ve = i;
        if (q == '"' || q == '\'') {
            vs = i + 1;
            ve = t.find(q, vs);
            if (ve == std::string::npos || ve > b) return false;
            i = ve + 1;
        } else {
            while (ve < b && !std::isspace(static_cast<unsigned char>(t[ve])) && t[ve] != '>' && t[ve] != '/') ++ve;
            i = ve;
        }
        if (n == name) {
            valueStart = vs;
            valueEnd = ve;
            return true;
        }
    }
    return false;
}

std::string tagName(const std::string& t, size_t at) {
    size_t i = at + 1;
    while (i < t.size() && nameChar(t[i])) ++i;
    return t.substr(at + 1, i - at - 1);
}

// Closes `open` (its opening tag at t[a, b)): fills closeStart/closeEnd.
bool closeOf(const std::string& t, Found& f) {
    if (f.selfClosing) {
        f.closeStart = f.closeEnd = f.openEnd;
        return true;
    }
    int depth = 1;
    size_t i = f.openEnd;
    while (i < t.size()) {
        const size_t lt = t.find('<', i);
        if (lt == std::string::npos) return false;
        if (t.compare(lt, 4, "<!--") == 0) {
            const size_t end = t.find("-->", lt + 4);
            if (end == std::string::npos) return false;
            i = end + 3;
            continue;
        }
        const size_t gt = tagEnd(t, lt);
        if (gt == std::string::npos) return false;
        if (lt + 1 < t.size() && t[lt + 1] == '/') {
            if (--depth == 0) {
                f.closeStart = lt;
                f.closeEnd = gt;
                return true;
            }
        } else if (t[gt - 2] != '/' && lt + 1 < t.size() && t[lt + 1] != '!' && t[lt + 1] != '?') {
            ++depth;
        }
        i = gt;
    }
    return false;
}

std::string lineIndent(const std::string& t, size_t at) {
    size_t s = t.rfind('\n', at == 0 ? 0 : at - 1);
    s = s == std::string::npos ? 0 : s + 1;
    size_t e = s;
    while (e < t.size() && (t[e] == ' ' || t[e] == '\t')) ++e;
    return t.substr(s, e - s);
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

} // namespace

bool find(const std::string& t, const std::string& id, Found& out) {
    size_t i = 0;
    while (i < t.size()) {
        const size_t lt = t.find('<', i);
        if (lt == std::string::npos) return false;
        if (t.compare(lt, 4, "<!--") == 0) {
            const size_t end = t.find("-->", lt + 4);
            if (end == std::string::npos) return false;
            i = end + 3;
            continue;
        }
        const size_t gt = tagEnd(t, lt);
        if (gt == std::string::npos) return false;
        if (lt + 1 < t.size() && t[lt + 1] != '/' && t[lt + 1] != '!' && t[lt + 1] != '?') {
            bool hit = false;
            if (id.empty()) {
                hit = tagName(t, lt) == "body";
            } else if (size_t vs = 0, ve = 0; attribute(t, lt, gt, "id", vs, ve)) {
                hit = t.compare(vs, ve - vs, id) == 0 && ve - vs == id.size();
            }
            if (hit) {
                out.openStart = lt;
                out.openEnd = gt;
                out.selfClosing = t[gt - 2] == '/';
                out.line = 1 + int(std::count(t.begin(), t.begin() + std::ptrdiff_t(lt), '\n'));
                return closeOf(t, out);
            }
        }
        i = gt;
    }
    return false;
}

std::string styleValue(const std::string& style, const std::string& prop) {
    size_t at = 0;
    while (at < style.size()) {
        size_t semi = style.find(';', at);
        if (semi == std::string::npos) semi = style.size();
        const std::string decl = style.substr(at, semi - at);
        const size_t colon = decl.find(':');
        if (colon != std::string::npos && trim(decl.substr(0, colon)) == prop) return trim(decl.substr(colon + 1));
        at = semi + 1;
    }
    return {};
}

bool setStyle(std::string& t, const std::string& id, const std::string& prop, const std::string& value) {
    Found f;
    if (!find(t, id, f)) return false;
    size_t vs = 0, ve = 0;
    std::vector<std::pair<std::string, std::string>> decls;
    const bool has = attribute(t, f.openStart, f.openEnd, "style", vs, ve);
    if (has) {
        const std::string style = t.substr(vs, ve - vs);
        size_t at = 0;
        while (at < style.size()) {
            size_t semi = style.find(';', at);
            if (semi == std::string::npos) semi = style.size();
            const std::string decl = style.substr(at, semi - at);
            const size_t colon = decl.find(':');
            if (colon != std::string::npos) decls.emplace_back(trim(decl.substr(0, colon)), trim(decl.substr(colon + 1)));
            at = semi + 1;
        }
    }
    bool replaced = false;
    for (auto it = decls.begin(); it != decls.end();) {
        if (it->first == prop) {
            if (value.empty()) {
                it = decls.erase(it);
                continue;
            }
            it->second = value;
            replaced = true;
        }
        ++it;
    }
    if (!replaced && !value.empty()) decls.emplace_back(prop, value);
    std::string style;
    for (const auto& [k, v] : decls) style += (style.empty() ? "" : " ") + k + ": " + v + ";";
    if (has) {
        t.replace(vs, ve - vs, escapeText(style));
    } else if (!style.empty()) {
        const size_t insert = f.selfClosing ? f.openEnd - 2 : f.openEnd - 1;
        const bool space = insert > 0 && std::isspace(static_cast<unsigned char>(t[insert - 1]));
        t.insert(insert, std::string(space ? "" : " ") + "style=\"" + escapeText(style) + "\"" + (f.selfClosing ? " " : ""));
    }
    return true;
}

bool setInner(std::string& t, const std::string& id, const std::string& rml) {
    Found f;
    if (!find(t, id, f)) return false;
    if (f.selfClosing) {
        // <div id="x"/> -> <div id="x">rml</div>
        size_t slash = f.openEnd - 2;
        while (slash > f.openStart && std::isspace(static_cast<unsigned char>(t[slash - 1]))) --slash;
        const std::string name = tagName(t, f.openStart);
        t.replace(slash, f.openEnd - slash, ">" + rml + "</" + name + ">");
        return true;
    }
    t.replace(f.openEnd, f.closeStart - f.openEnd, rml);
    return true;
}

bool appendChild(std::string& t, const std::string& parentId, const std::string& rml) {
    Found f;
    if (!find(t, parentId, f)) return false;
    if (f.selfClosing && !setInner(t, parentId, "")) return false;
    if (f.selfClosing && !find(t, parentId, f)) return false;
    const std::string parentIndent = lineIndent(t, f.openStart);
    const std::string childIndent = parentIndent + "    ";
    // Insert before the closing tag's line when it starts a line, else just before it.
    size_t at = f.closeStart;
    const size_t lineStart = t.rfind('\n', at == 0 ? 0 : at - 1);
    const bool ownLine = lineStart != std::string::npos && trim(t.substr(lineStart + 1, at - lineStart - 1)).empty();
    if (ownLine) {
        t.insert(lineStart + 1, childIndent + rml + "\n");
    } else {
        t.insert(at, "\n" + childIndent + rml + "\n" + parentIndent);
    }
    return true;
}

std::string escapeText(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out += c;
        }
    }
    return out;
}

bool styleNumber(const std::string& text, float* value, std::string* unit) {
    const char* begin = text.c_str();
    while (*begin == ' ') ++begin;
    char* end = nullptr;
    const float v = std::strtof(begin, &end);
    if (end == begin) return false;
    std::string u(end);
    while (!u.empty() && u.back() == ' ') u.pop_back();
    for (const char c : u)
        if (!std::isalpha(static_cast<unsigned char>(c)) && c != '%') return false;
    if (value) *value = v;
    if (unit) *unit = u;
    return true;
}

} // namespace khy::rmlpatch
