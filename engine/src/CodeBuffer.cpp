#include "khy/CodeBuffer.h"

#include <algorithm>
#include <cctype>

namespace khy {

namespace {
bool isCont(unsigned char c) { return (c & 0xC0) == 0x80; }

std::string trimmed(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

bool endsWith(const std::string& s, const std::string& tail) { return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0; }

bool wordEnd(const std::string& s, const std::string& word) {
    if (!endsWith(s, word)) return false;
    return s.size() == word.size() || !(std::isalnum(static_cast<unsigned char>(s[s.size() - word.size() - 1])) || s[s.size() - word.size() - 1] == '_');
}

// Does a block open on this line (so the next one is indented)?
bool opensBlock(const std::string& line) {
    const std::string t = trimmed(line);
    if (t.rfind("--", 0) == 0) return false;
    for (const char* w : { "then", "do", "else", "repeat" })
        if (wordEnd(t, w)) return true;
    if (endsWith(t, "{") || endsWith(t, "(")) return true;
    if (t.find("function") != std::string::npos && endsWith(t, ")")) return true;
    return false;
}
} // namespace

void CodeBuffer::setText(const std::string& text) {
    m_lines.clear();
    size_t p = 0;
    while (true) {
        const size_t e = text.find('\n', p);
        std::string l = text.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        m_lines.push_back(std::move(l));
        if (e == std::string::npos) break;
        p = e + 1;
    }
    m_line = m_col = m_wantCol = 0;
    m_undo.clear();
    m_redo.clear();
    m_dirty = false;
    m_savedText = this->text();
    ++m_serial;
}

std::string CodeBuffer::text() const {
    std::string out;
    for (size_t i = 0; i < m_lines.size(); ++i) {
        if (i) out += '\n';
        out += m_lines[i];
    }
    return out;
}

void CodeBuffer::markSaved() {
    m_savedText = text();
    m_dirty = false;
    ++m_serial;
}

void CodeBuffer::remember() {
    m_undo.push_back({ m_lines, m_line, m_col });
    if (m_undo.size() > 200) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

void CodeBuffer::touched(bool edit) {
    if (edit) m_dirty = text() != m_savedText;
    ++m_serial;
}

void CodeBuffer::clampCol() {
    m_line = std::min(m_line, m_lines.size() - 1);
    m_col = std::min(m_col, m_lines[m_line].size());
    while (m_col > 0 && m_col < m_lines[m_line].size() && isCont(static_cast<unsigned char>(m_lines[m_line][m_col]))) --m_col;
}

void CodeBuffer::moveTo(size_t line, size_t col) {
    m_line = line;
    m_col = col;
    clampCol();
    m_wantCol = m_col;
    touched(false);
}

size_t CodeBuffer::prevChar(const std::string& s, size_t col) const {
    if (col == 0) return 0;
    --col;
    while (col > 0 && isCont(static_cast<unsigned char>(s[col]))) --col;
    return col;
}

size_t CodeBuffer::nextChar(const std::string& s, size_t col) const {
    if (col >= s.size()) return s.size();
    ++col;
    while (col < s.size() && isCont(static_cast<unsigned char>(s[col]))) ++col;
    return col;
}

void CodeBuffer::insert(const std::string& text) {
    if (text.empty()) return;
    remember();
    for (char c : text) {
        if (c == '\n') {
            // no snapshot of its own: the whole insert is one undo step
            const std::string rest = m_lines[m_line].substr(m_col);
            const std::string head = m_lines[m_line].substr(0, m_col);
            std::string indent = head.substr(0, head.find_first_not_of(" \t") == std::string::npos ? head.size() : head.find_first_not_of(" \t"));
            if (opensBlock(head)) indent += std::string(indentWidth, ' ');
            m_lines[m_line] = head;
            m_lines.insert(m_lines.begin() + long(m_line) + 1, indent + rest);
            ++m_line;
            m_col = indent.size();
        } else if (c == '\r') {
            continue;
        } else if (c == '\t') {
            const size_t add = indentWidth - m_col % indentWidth;
            m_lines[m_line].insert(m_col, std::string(add, ' '));
            m_col += add;
        } else {
            m_lines[m_line].insert(m_col, 1, c);
            ++m_col;
        }
    }
    m_wantCol = m_col;
    touched(true);
}

void CodeBuffer::newline() { insert("\n"); }

void CodeBuffer::tab() { insert("\t"); }

void CodeBuffer::backspace() {
    if (m_col == 0 && m_line == 0) return;
    remember();
    if (m_col == 0) {
        m_col = m_lines[m_line - 1].size();
        m_lines[m_line - 1] += m_lines[m_line];
        m_lines.erase(m_lines.begin() + long(m_line));
        --m_line;
    } else {
        // inside leading blanks a backspace takes a whole indent level
        const std::string& l = m_lines[m_line];
        size_t from = prevChar(l, m_col);
        if (l.find_first_not_of(' ') >= m_col && m_col % indentWidth == 0) from = m_col - indentWidth;
        m_lines[m_line].erase(from, m_col - from);
        m_col = from;
    }
    m_wantCol = m_col;
    touched(true);
}

void CodeBuffer::del() {
    if (m_col >= m_lines[m_line].size() && m_line + 1 >= m_lines.size()) return;
    remember();
    if (m_col >= m_lines[m_line].size()) {
        m_lines[m_line] += m_lines[m_line + 1];
        m_lines.erase(m_lines.begin() + long(m_line) + 1);
    } else {
        const size_t to = nextChar(m_lines[m_line], m_col);
        m_lines[m_line].erase(m_col, to - m_col);
    }
    touched(true);
}

void CodeBuffer::deleteLine() {
    remember();
    if (m_lines.size() == 1) m_lines[0].clear();
    else {
        m_lines.erase(m_lines.begin() + long(m_line));
        m_line = std::min(m_line, m_lines.size() - 1);
    }
    m_col = std::min(m_wantCol, m_lines[m_line].size());
    clampCol();
    touched(true);
}

void CodeBuffer::left() {
    if (m_col > 0) m_col = prevChar(m_lines[m_line], m_col);
    else if (m_line > 0) {
        --m_line;
        m_col = m_lines[m_line].size();
    }
    m_wantCol = m_col;
    touched(false);
}

void CodeBuffer::right() {
    if (m_col < m_lines[m_line].size()) m_col = nextChar(m_lines[m_line], m_col);
    else if (m_line + 1 < m_lines.size()) {
        ++m_line;
        m_col = 0;
    }
    m_wantCol = m_col;
    touched(false);
}

void CodeBuffer::up() {
    if (m_line == 0) m_col = 0;
    else --m_line;
    m_col = std::min(m_wantCol, m_lines[m_line].size());
    clampCol();
    touched(false);
}

void CodeBuffer::down() {
    if (m_line + 1 >= m_lines.size()) m_col = m_lines[m_line].size();
    else {
        ++m_line;
        m_col = std::min(m_wantCol, m_lines[m_line].size());
    }
    clampCol();
    touched(false);
}

void CodeBuffer::home() {
    const size_t first = m_lines[m_line].find_first_not_of(" \t");
    const size_t at = first == std::string::npos ? 0 : first;
    m_col = m_col == at ? 0 : at;
    m_wantCol = m_col;
    touched(false);
}

void CodeBuffer::end() {
    m_col = m_lines[m_line].size();
    m_wantCol = m_col;
    touched(false);
}

void CodeBuffer::pageUp(size_t lines) {
    m_line = m_line > lines ? m_line - lines : 0;
    m_col = std::min(m_wantCol, m_lines[m_line].size());
    clampCol();
    touched(false);
}

void CodeBuffer::pageDown(size_t lines) {
    m_line = std::min(m_line + lines, m_lines.size() - 1);
    m_col = std::min(m_wantCol, m_lines[m_line].size());
    clampCol();
    touched(false);
}

void CodeBuffer::undo() {
    if (m_undo.empty()) return;
    m_redo.push_back({ m_lines, m_line, m_col });
    Snapshot s = std::move(m_undo.back());
    m_undo.pop_back();
    m_lines = std::move(s.lines);
    m_line = s.line;
    m_col = s.col;
    m_wantCol = m_col;
    touched(true);
}

void CodeBuffer::redo() {
    if (m_redo.empty()) return;
    m_undo.push_back({ m_lines, m_line, m_col });
    Snapshot s = std::move(m_redo.back());
    m_redo.pop_back();
    m_lines = std::move(s.lines);
    m_line = s.line;
    m_col = s.col;
    m_wantCol = m_col;
    touched(true);
}

} // namespace khy
