#include "kke/AiTools.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <mutex>
#include <sstream>

namespace kke::aitools {

namespace {
std::mutex g_mutex;
std::vector<Highlight> g_highlights;
std::vector<Pulse> g_pulses;
std::vector<Suggestion> g_suggestions;
int g_nextId = 1;

bool readAll(const std::string& path, std::string* out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    *out = ss.str();
    return true;
}
} // namespace

double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

int highlightCode(const std::string& path, int line, int col, int endLine, int endCol, const std::string& note, double seconds) {
    std::lock_guard<std::mutex> lock(g_mutex);
    Highlight h;
    h.id = g_nextId++;
    h.path = path;
    h.line = std::max(line, 1);
    h.col = std::max(col, 1);
    h.endLine = std::max(endLine, h.line);
    h.endCol = std::max(endCol, 0);
    h.note = note;
    h.made = now();
    h.until = seconds > 0 ? h.made + seconds : 0;
    g_highlights.push_back(h);
    return h.id;
}

std::vector<Highlight> highlights(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const double t = now();
    g_highlights.erase(std::remove_if(g_highlights.begin(), g_highlights.end(), [&](const Highlight& h) { return h.until > 0 && h.until <= t; }), g_highlights.end());
    std::vector<Highlight> out;
    for (const Highlight& h : g_highlights)
        if (path.empty() || h.path == path) out.push_back(h);
    return out;
}

void clearHighlight(int id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_highlights.erase(std::remove_if(g_highlights.begin(), g_highlights.end(), [&](const Highlight& h) { return h.id == id; }), g_highlights.end());
}

void clearHighlights(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_highlights.erase(std::remove_if(g_highlights.begin(), g_highlights.end(), [&](const Highlight& h) { return path.empty() || h.path == path; }), g_highlights.end());
}

int pulse(unsigned itemId, const std::string& label, const std::string& note, double seconds) {
    std::lock_guard<std::mutex> lock(g_mutex);
    Pulse p;
    p.id = g_nextId++;
    p.itemId = itemId;
    p.label = label;
    p.note = note;
    p.until = now() + std::clamp(seconds, 1.0, 3.0);
    g_pulses.push_back(p);
    return p.id;
}

std::vector<Pulse> pulses() {
    std::lock_guard<std::mutex> lock(g_mutex);
    const double t = now();
    g_pulses.erase(std::remove_if(g_pulses.begin(), g_pulses.end(), [&](const Pulse& p) { return p.until <= t; }), g_pulses.end());
    return g_pulses;
}

bool sliceLines(const std::string& text, int line, int endLine, size_t* from, size_t* to) {
    if (line < 1 || endLine < line - 1) return false;
    // starts[i] = offset of line i+1; one past the last line is the end of the text.
    std::vector<size_t> starts{ 0 };
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == '\n') starts.push_back(i + 1);
    const int lines = int(starts.size()) - ((!text.empty() && text.back() == '\n') ? 1 : 0); // a final newline does not open a line
    const int count = std::max(lines, text.empty() ? 0 : 1);
    if (line > count + 1 || endLine > count) return false;
    auto at = [&](int l) { return l - 1 < int(starts.size()) ? starts[size_t(l - 1)] : text.size(); };
    *from = at(line);
    *to = endLine >= line ? (endLine < int(starts.size()) ? starts[size_t(endLine)] : text.size()) : *from;
    return true;
}

int suggest(const std::string& path, int line, int endLine, const std::string& newText, const std::string& title, const std::string* text, std::string* error) {
    std::string file;
    if (text) file = *text;
    else if (!readAll(path, &file)) {
        if (error) *error = "cannot read " + path;
        return 0;
    }
    size_t a = 0, b = 0;
    if (!sliceLines(file, line, endLine, &a, &b)) {
        if (error) *error = "lines " + std::to_string(line) + "-" + std::to_string(endLine) + " are outside " + path;
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    Suggestion s;
    s.id = g_nextId++;
    s.path = path;
    s.title = title;
    s.line = line;
    s.endLine = endLine;
    s.oldText = file.substr(a, b - a);
    s.newText = newText;
    // A replacement that ends without a newline where the old lines had one keeps the line ending.
    if (!s.newText.empty() && s.newText.back() != '\n' && !s.oldText.empty() && s.oldText.back() == '\n') s.newText += '\n';
    g_suggestions.push_back(s);
    return s.id;
}

std::vector<Suggestion> suggestions(bool pendingOnly) {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<Suggestion> out;
    for (const Suggestion& s : g_suggestions)
        if (!pendingOnly || s.state == Suggestion::State::Pending) out.push_back(s);
    return out;
}

const Suggestion* findSuggestion(int id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const Suggestion& s : g_suggestions)
        if (s.id == id) return &s; // valid until the next suggest(); callers copy what they need at once
    return nullptr;
}

bool applySuggestion(int id, const std::string& currentText, std::string* result, std::string* error) {
    Suggestion s;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = std::find_if(g_suggestions.begin(), g_suggestions.end(), [&](const Suggestion& x) { return x.id == id; });
        if (it == g_suggestions.end()) {
            if (error) *error = "no suggestion " + std::to_string(id);
            return false;
        }
        if (it->state != Suggestion::State::Pending) {
            if (error) *error = "suggestion " + std::to_string(id) + " was already answered";
            return false;
        }
        s = *it;
    }
    size_t a = 0, b = 0;
    if (!sliceLines(currentText, s.line, s.endLine, &a, &b) || currentText.substr(a, b - a) != s.oldText) {
        if (error) *error = "the file changed since this was suggested (lines " + std::to_string(s.line) + "-" + std::to_string(s.endLine) + "): ask again";
        return false;
    }
    *result = currentText.substr(0, a) + s.newText + currentText.substr(b);
    return true;
}

void markSuggestion(int id, Suggestion::State state) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (Suggestion& s : g_suggestions)
        if (s.id == id) s.state = state;
}

std::vector<DiffRow> diffRows(const std::string& oldText, const std::string& newText) {
    auto split = [](const std::string& t) {
        std::vector<std::string> v;
        size_t p = 0;
        while (p < t.size()) {
            size_t e = t.find('\n', p);
            if (e == std::string::npos) e = t.size();
            v.push_back(t.substr(p, e - p));
            p = e + 1;
        }
        return v;
    };
    const std::vector<std::string> o = split(oldText), n = split(newText);
    std::vector<std::vector<int>> lcs(o.size() + 1, std::vector<int>(n.size() + 1, 0));
    for (size_t i = o.size(); i-- > 0;)
        for (size_t j = n.size(); j-- > 0;)
            lcs[i][j] = o[i] == n[j] ? lcs[i + 1][j + 1] + 1 : std::max(lcs[i + 1][j], lcs[i][j + 1]);
    std::vector<DiffRow> rows;
    size_t i = 0, j = 0;
    while (i < o.size() || j < n.size()) {
        if (i < o.size() && j < n.size() && o[i] == n[j]) rows.push_back({ ' ', o[i++] }), ++j;
        else if (i < o.size() && (j == n.size() || lcs[i + 1][j] >= lcs[i][j + 1])) rows.push_back({ '-', o[i++] }); // removals first
        else rows.push_back({ '+', n[j++] });
    }
    return rows;
}

} // namespace kke::aitools
