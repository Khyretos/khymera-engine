// A JSON file as a form: a small reader that keeps where each value sits in
// the text, so the editor can change one number without rewriting the file
// (khy/JsonForm.h). Grammar after RFC 8259 (https://www.rfc-editor.org/rfc/rfc8259).
#include "khy/JsonForm.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

namespace khy::jsonform {
namespace {

struct Reader {
    const std::string& s;
    size_t i = 0;
    std::string error;

    void space() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    }
    bool fail(const char* what) {
        if (error.empty()) {
            int line = 1;
            for (size_t k = 0; k < i && k < s.size(); ++k) line += s[k] == '\n';
            error = std::string(what) + " (line " + std::to_string(line) + ")";
        }
        return false;
    }
    static void utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += char(cp);
        else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
        else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    }
    bool hex4(unsigned& v) {
        if (i + 4 > s.size()) return fail("a \\u escape is cut short");
        v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= unsigned(c - '0');
            else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
            else return fail("a \\u escape has a non-hex digit");
        }
        return true;
    }
    bool string(std::string& out) {
        if (i >= s.size() || s[i] != '"') return fail("a string should start with \"");
        ++i;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) break;
            c = s[i++];
            switch (c) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned cp = 0;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    i += 2;
                    unsigned lo = 0;
                    if (!hex4(lo)) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(out, cp);
                break;
            }
            default: return fail("an unknown escape in a string");
            }
        }
        if (i >= s.size()) return fail("a string is not closed");
        ++i;
        return true;
    }
    bool value(Node& n) {
        space();
        if (i >= s.size()) return fail("the text ends where a value should be");
        n.start = i;
        const char c = s[i];
        if (c == '{') {
            n.kind = Node::Kind::Object;
            ++i;
            space();
            if (i < s.size() && s[i] == '}') { ++i; n.end = i; return true; }
            for (;;) {
                space();
                Node kid;
                if (!string(kid.key)) return false;
                space();
                if (i >= s.size() || s[i] != ':') return fail("a ':' should follow the name");
                ++i;
                if (!value(kid)) return false;
                n.kids.push_back(std::move(kid));
                space();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; break; }
                return fail("a ',' or '}' should follow a member");
            }
        } else if (c == '[') {
            n.kind = Node::Kind::Array;
            ++i;
            space();
            if (i < s.size() && s[i] == ']') { ++i; n.end = i; return true; }
            for (;;) {
                Node kid;
                if (!value(kid)) return false;
                n.kids.push_back(std::move(kid));
                space();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; break; }
                return fail("a ',' or ']' should follow an element");
            }
        } else if (c == '"') {
            n.kind = Node::Kind::String;
            if (!string(n.text)) return false;
        } else if (s.compare(i, 4, "true") == 0) {
            n.kind = Node::Kind::Bool; n.boolean = true; i += 4;
        } else if (s.compare(i, 5, "false") == 0) {
            n.kind = Node::Kind::Bool; n.boolean = false; i += 5;
        } else if (s.compare(i, 4, "null") == 0) {
            n.kind = Node::Kind::Null; i += 4;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            n.kind = Node::Kind::Number;
            size_t k = i;
            if (s[k] == '-') ++k;
            bool frac = false;
            while (k < s.size() && (std::isdigit(static_cast<unsigned char>(s[k])) || s[k] == '.' || s[k] == 'e' || s[k] == 'E' ||
                                    ((s[k] == '+' || s[k] == '-') && (s[k - 1] == 'e' || s[k - 1] == 'E')))) {
                if (s[k] == '.' || s[k] == 'e' || s[k] == 'E') frac = true;
                ++k;
            }
            const std::string lit = s.substr(i, k - i);
            char* stop = nullptr;
            n.number = std::strtod(lit.c_str(), &stop);
            if (!stop || *stop != '\0' || lit == "-") return fail("a number is not written right");
            n.integer = !frac;
            i = k;
        } else {
            return fail("an unexpected character where a value should be");
        }
        n.end = i;
        return true;
    }
};

} // namespace

bool parse(const std::string& text, Node& root, std::string* error) {
    Reader r{ text, 0, {} };
    root = Node{};
    bool ok = r.value(root);
    if (ok) {
        r.space();
        if (r.i != text.size()) ok = r.fail("more text after the end of the JSON");
    }
    if (!ok && error) *error = r.error;
    return ok;
}

bool isNote(const std::string& key) { return key.size() >= 2 && key[0] == '/' && key[1] == '/'; }

std::string note(const Node& object, const std::string& key) {
    for (const Node& k : object.kids) {
        if (!isNote(k.key) || k.kind != Node::Kind::String) continue;
        size_t a = 2;
        while (a < k.key.size() && k.key[a] == ' ') ++a;
        if (k.key.compare(a, std::string::npos, key) == 0) return k.text;
    }
    return {};
}

std::string numberLiteral(double value, bool integer) {
    if (!std::isfinite(value)) return "0";
    if (integer && std::fabs(value) < 9.0e15) return std::to_string(static_cast<long long>(std::llround(value)));
    char buf[40];
    for (int digits = 1; digits <= 17; ++digits) { // the shortest that reads back the same
        std::snprintf(buf, sizeof buf, "%.*g", digits, value);
        if (std::strtod(buf, nullptr) == value) break;
    }
    std::string out = buf;
    // JSON has no bare ".5" or "5."; %g never writes those. A whole number stays a number with a point, so the
    // field keeps showing decimals.
    if (out.find_first_of(".eEn") == std::string::npos) out += ".0";
    return out;
}

std::string stringLiteral(const std::string& value) {
    std::string out = "\"";
    for (const char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", unsigned(static_cast<unsigned char>(c)));
                out += buf;
            } else {
                out += c;
            }
        }
    }
    return out + "\"";
}

void replace(std::string& text, const Node& node, const std::string& literal) {
    if (node.start > node.end || node.end > text.size()) return;
    text.replace(node.start, node.end - node.start, literal);
}

} // namespace khy::jsonform
