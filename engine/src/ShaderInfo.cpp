// Credit: see khy/ShaderInfo.h.
#include "khy/ShaderInfo.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace khy {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '[' || c == ']' || c == '.') cur += c;
        else if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

// The comments taken out (each character a space, so offsets stay), and each line's comment text.
std::string withoutComments(const std::string& src, std::vector<std::string>& lineNotes) {
    std::string out = src;
    lineNotes.assign(size_t(std::count(src.begin(), src.end(), '\n')) + 1, std::string());
    size_t line = 0;
    for (size_t i = 0; i < src.size(); ++i) {
        if (src[i] == '\n') {
            ++line;
            continue;
        }
        if (src.compare(i, 2, "//") == 0) {
            const size_t end = src.find('\n', i);
            const size_t stop = end == std::string::npos ? src.size() : end;
            if (lineNotes[line].empty()) lineNotes[line] = trim(src.substr(i + 2, stop - i - 2));
            std::fill(out.begin() + std::ptrdiff_t(i), out.begin() + std::ptrdiff_t(stop), ' ');
            i = stop - 1;
        } else if (src.compare(i, 2, "/*") == 0) {
            const size_t end = src.find("*/", i + 2);
            const size_t stop = end == std::string::npos ? src.size() : end + 2;
            for (size_t k = i; k < stop; ++k)
                if (out[k] != '\n') out[k] = ' ';
                else ++line;
            i = stop - 1;
        }
    }
    return out;
}

// layout( set = 2, binding = 1, rgba16f ) as key -> value ("rgba16f" -> "").
std::vector<std::pair<std::string, std::string>> layoutOf(const std::string& inside) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t start = 0;
    while (start <= inside.size()) {
        size_t comma = inside.find(',', start);
        if (comma == std::string::npos) comma = inside.size();
        const std::string part = trim(inside.substr(start, comma - start));
        if (!part.empty()) {
            const size_t eq = part.find('=');
            if (eq == std::string::npos) out.emplace_back(part, std::string());
            else out.emplace_back(trim(part.substr(0, eq)), trim(part.substr(eq + 1)));
        }
        start = comma + 1;
    }
    return out;
}

int number(const std::string& s) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 0);
    return end && end != s.c_str() ? int(v) : -1;
}

bool isQualifier(const std::string& w) {
    static const char* const q[] = { "uniform", "buffer",   "in",     "out",       "inout",  "const",   "readonly", "writeonly", "restrict",
                                     "coherent", "volatile", "flat",  "smooth",    "noperspective", "highp", "mediump", "lowp",  "shared",
                                     "centroid", "sample",   "patch", "invariant", "precise", "perprimitiveEXT", "taskPayloadSharedEXT" };
    return std::find_if(std::begin(q), std::end(q), [&w](const char* x) { return w == x; }) != std::end(q);
}

void readStatement(const std::string& text, const std::string& note, ShaderInfo& info) {
    std::string s = trim(text);
    std::vector<std::pair<std::string, std::string>> layout;
    if (s.rfind("layout", 0) == 0) {
        const size_t open = s.find('('), close = s.find(')', open == std::string::npos ? 0 : open);
        if (open == std::string::npos || close == std::string::npos) return;
        layout = layoutOf(s.substr(open + 1, close - open - 1));
        s = trim(s.substr(close + 1));
    }
    const size_t brace = s.find('{');
    const std::string head = brace == std::string::npos ? s : s.substr(0, brace);
    std::vector<std::string> w = words(head);
    std::vector<std::string> quals;
    while (!w.empty() && isQualifier(w.front())) quals.push_back(w.front()), w.erase(w.begin());
    auto has = [&quals](const char* q) { return std::find(quals.begin(), quals.end(), q) != quals.end(); };
    auto lay = [&layout](const char* key) {
        for (const auto& [k, v] : layout)
            if (k == key) return number(v);
        return -1;
    };
    bool pushConstant = false;
    std::string blockLayout, format;
    for (const auto& [k, v] : layout) {
        if (k == "push_constant") pushConstant = true;
        else if (k == "std140" || k == "std430" || k == "scalar" || k == "shared" || k == "packed") blockLayout = k;
        else if (v.empty() && k != "row_major" && k != "column_major") format = k;
    }
    ShaderParam p;
    p.set = lay("set");
    p.binding = lay("binding");
    p.location = lay("location");
    p.constantId = lay("constant_id");
    p.note = note;
    if (brace != std::string::npos) { // a block: uniform Name { fields } instance;
        if (w.empty() || (!has("uniform") && !has("buffer") && !has("in") && !has("out"))) return; // a struct or something else
        const size_t close = s.rfind('}');
        if (close == std::string::npos || close < brace) return;
        p.kind = pushConstant ? "push constants" : has("buffer") ? "storage buffer" : has("uniform") ? "uniform block" : has("in") ? "input" : "output";
        p.type = w.front();
        const std::vector<std::string> after = words(s.substr(close + 1));
        p.name = after.empty() ? p.type : after.front();
        p.format = blockLayout;
        const std::string body = s.substr(brace + 1, close - brace - 1);
        size_t start = 0;
        while (start < body.size()) {
            size_t semi = body.find(';', start);
            if (semi == std::string::npos) semi = body.size();
            std::vector<std::string> fw = words(body.substr(start, semi - start));
            while (!fw.empty() && (isQualifier(fw.front()) || fw.front() == "layout")) fw.erase(fw.begin());
            if (fw.size() >= 2)
                for (size_t k = 1; k < fw.size(); ++k) p.fields.emplace_back(fw.front(), fw[k]); // "float a, b;" is two
            start = semi + 1;
        }
        info.params.push_back(std::move(p));
        return;
    }
    if (w.size() < 2) return;
    if (has("const") && p.constantId >= 0) {
        p.kind = "constant";
        const size_t eq = s.find('=');
        if (eq != std::string::npos) p.value = trim(s.substr(eq + 1));
        const std::vector<std::string> left = words(eq == std::string::npos ? head : head.substr(0, eq));
        std::vector<std::string> lw;
        for (const std::string& x : left)
            if (!isQualifier(x)) lw.push_back(x);
        if (lw.size() < 2) return;
        p.type = lw[0];
        p.name = lw[1];
        info.params.push_back(std::move(p));
        return;
    }
    if (s.find('(') != std::string::npos) return; // a function's declaration
    p.type = w[0];
    p.name = w[1];
    if (has("uniform")) {
        if (p.type.find("sampler") != std::string::npos || p.type.find("texture") != std::string::npos) p.kind = "sampler";
        else if (p.type.find("image") != std::string::npos) { p.kind = "image"; p.format = format; }
        else if (p.type.find("accelerationStructure") != std::string::npos) p.kind = "acceleration structure";
        else p.kind = "uniform";
    } else if (has("in") && p.location >= 0) {
        p.kind = "input";
    } else if (has("out") && p.location >= 0) {
        p.kind = "output";
    } else {
        return; // a plain global, a shared array
    }
    info.params.push_back(std::move(p));
}

} // namespace

std::string shaderStage(const std::string& fileName) {
    const size_t dot = fileName.rfind('.');
    const std::string ext = dot == std::string::npos ? std::string() : fileName.substr(dot + 1);
    if (ext == "vert") return "vertex";
    if (ext == "frag") return "fragment";
    if (ext == "comp") return "compute";
    if (ext == "geom") return "geometry";
    if (ext == "tesc" || ext == "tese") return "tessellation";
    if (ext == "mesh") return "mesh";
    if (ext == "task") return "task";
    if (ext == "rgen" || ext == "rchit" || ext == "rmiss" || ext == "rahit") return "ray tracing";
    return "include";
}

ShaderInfo readShader(const std::string& source, const std::string& fileName) {
    ShaderInfo info;
    info.stage = shaderStage(fileName);
    std::vector<std::string> notes;
    std::string text = withoutComments(source, notes);
    // Preprocessor lines: #version and #include are kept, the rest (#if, #define, #extension) taken out.
    size_t lineStart = 0;
    while (lineStart < text.size()) {
        size_t end = text.find('\n', lineStart);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim(text.substr(lineStart, end - lineStart));
        if (!line.empty() && line[0] == '#') {
            const std::vector<std::string> w = words(line.substr(1));
            if (!w.empty() && w[0] == "version" && w.size() > 1) info.version = w[1];
            if (!w.empty() && w[0] == "include") {
                const size_t a = line.find_first_of("\"<"), b = line.find_last_of("\">");
                if (a != std::string::npos && b != std::string::npos && b > a) info.includes.push_back(line.substr(a + 1, b - a - 1));
            }
            std::fill(text.begin() + std::ptrdiff_t(lineStart), text.begin() + std::ptrdiff_t(end), ' ');
        }
        lineStart = end + 1;
    }
    // Statements at the top level: up to a ';' outside braces; a function's body ends at its closing brace.
    size_t start = 0;
    int depth = 0;
    size_t line = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\n') ++line;
        if (c == '{') ++depth;
        else if (c == '}') {
            if (--depth == 0) {
                const std::string sofar = text.substr(start, i + 1 - start);
                const size_t paren = sofar.find('('), brace = sofar.find('{');
                const bool function = paren != std::string::npos && paren < brace && trim(sofar).rfind("layout", 0) != 0;
                if (function) start = i + 1;
            }
            if (depth < 0) depth = 0;
        } else if (c == ';' && depth == 0) {
            readStatement(text.substr(start, i - start), line < notes.size() ? notes[line] : std::string(), info);
            start = i + 1;
        }
    }
    return info;
}

} // namespace khy
