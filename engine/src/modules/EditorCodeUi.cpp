// The Code tab (task 158-19): open the game's text files, edit them, save them. Lua, C++, JSON,
// YAML, RML/RCSS and Markdown. Markdown files also show a rendered preview beside the text,
// because each project keeps its design and idea notes as .md files (Kees, 2026-11-21).
//
// Colours and line numbers (khy/CodeSyntax.h), problems underlined as you type with their list under the
// text and in Problems (khy/CodeCheck.h: the Lua checker, JSON, YAML, RML and RCSS checks), hover tooltips
// from the engine's Lua and C++ API, completion (Ctrl+Space) from the engine's names and, when they are
// installed, clangd and lua-language-server over LSP (EditorLsp.h, task 52).
// Tabs, unsaved marks, Ctrl+S, revert, reload when the file changed on disk.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/Steps.h"
#include "khy/Parse.h"
#include "khy/CodeCheck.h"
#include "khy/CodeSyntax.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include "EditorCode.h"
#include "EditorLsp.h"
#include "../ProjectList.h"

#include "khy/AiTools.h"
#include "khy/Application.h"
#include "khy/DesignDocs.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/UiProbe.h"

#include "khy/Gui.h"
#include "khy/JsonForm.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#if KHY_ENABLE_LUA
#include "khy/LuaCheck.h"
#endif

namespace khy {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

bool editorImageSize(const std::string& path, int& width, int& height); // EditorTwoDTools.cpp

struct CodeFile {
    std::string path;
    std::string text; // what the editor holds (NUL terminated by std::string)
    std::string saved; // what is on disk as of the last read or write
    fs::file_time_type mtime{};
    bool markdown = false;
    bool json = false;     // a .json file: the form beside the text (khy/JsonForm.h, CB TASKS 1.32)
    bool readOnly = false; // the engine's own source (Open source on a built-in shape): looked at, never written
    code::Lang lang = code::Lang::Plain;
    bool preview = true; // Markdown: the rendered side; JSON: the form
    bool mdRead = true;  // Markdown: only the rendered page, as a reader (Kees 2026-12-04: "the readme viewer should just be the viewer")
    // The coloured view's cache: the state each line starts in, and where each line starts in `text`.
    bool viewValid = false;
    std::vector<code::State> lineState;
    std::vector<size_t> lineStart;
    int cursor = 0;      // where the typing cursor is (byte offset), as of the last frame
    int selFrom = 0, selTo = 0; // the selection (byte offsets, from <= to), as of the last frame: Ctrl+I and Ctrl+J use it
    int setCursor = -1;  // put it here next frame (after a completion)
    int setSelFrom = -1; // ... with this much picked before it (the right-click menu's Select All), -1 = nothing
    bool refocus = false;// give the text box the keyboard next frame
    bool diskText = false; // `text` was read from disk again: the text box, if it has the keyboard, takes it over its own copy
    bool changedOnDisk = false;
    bool gone = false; // the file was deleted (or renamed outside the editor): Ctrl+S doesn't bring it back by itself (R49)
    std::string error;
    // Problems: the built-in checks, redone a moment after typing stops (editSeq counts edits).
    std::vector<Diagnostic> problems;
    uint64_t editSeq = 1, checkedSeq = 0;
    double editedAt = 0.0;
    int server = -1;          // which language server has this file (CodeState::servers), -1 none
    uint64_t askedSeq = 0;    // the edit the last completion request was for
    uint64_t seenCompletion = 0; // the server's completion answer already taken in
    std::vector<std::string> serverWords; // the language server's last completion (a member name: "box", not "physics.box")
    int jumpLine = 0;         // scroll to this line next frame
    uint64_t completeHidden = 0; // Escape hid the completion list for this edit
    bool completeHovered = false; // the mouse was over the completion list last frame (it stays while clicked)
    size_t hoverAt = std::string::npos; // the byte the tooltip is about, and the server's answer for it
    uint64_t hoverSeq = 0;
    bool hoverEarly = false; // asked before the server had settled (its answer may be empty): asked again once it has
    bool dirty() const { return text != saved; }
    void touched() {
        ++editSeq;
        editedAt = gui::time();
        viewValid = false;
    }
};

struct CodeState {
    std::vector<CodeFile> files;
    int current = -1;
    int pendingFocus = -1; // tab to select next frame
    int askClose = -1;     // a dirty tab waiting for "discard?"
    std::string status;
    // clangd (C++) and lua-language-server (Lua): started the first time a file of theirs opens.
    lsp::Client servers[2];
    bool tried[2] = { false, false };
    // "Check all scripts": every .lua of the game, checked on disk.
    std::vector<Diagnostic> folderProblems;
    size_t heldHover = std::string::npos; // code.hover=<line>:<col>: the tooltip stays there (pictures)
};

namespace {

glm::vec4 colourVec(ui::Colour c) { return gui::toVec4(ui::colour(c)); }

constexpr size_t kMaxBytes = 4u * 1024u * 1024u;

bool isMarkdown(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return e == ".md" || e == ".markdown";
}

bool isJson(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return e == ".json";
}

// The form beside a JSON file (CB TASKS 1.32, rule R1: a game's numbers are edited in the editor, not only as text):
// numbers, switches and words as fields named by their keys, objects and lists as groups. A "// name" key is that
// field's (i); "// what" explains its group. A change writes only that value's characters into `text` (the file
// keeps its layout); one change a frame, then the form reads the text again. True when `text` changed.
namespace jf = jsonform;
bool jsonField(std::string& text, const jf::Node& node, const std::string& label, const std::string& why, int depth);
bool jsonGroup(std::string& text, const jf::Node& node, int depth) {
    if (node.kind == jf::Node::Kind::Object) {
        if (const std::string what = jf::note(node, "what"); !what.empty()) {
            // its first sentence, the rest under the (i): a long note would push the fields out of sight
            const size_t stop = what.find(". ");
            if (stop > 160) {
                ui::hint(what.substr(0, std::min<size_t>(what.size(), 160)).c_str());
            } else {
                ui::hint(what.substr(0, stop + 1).c_str());
            }
            if (stop != std::string::npos || what.size() > 160) {
                gui::sameLine();
                ui::info(what.c_str());
            }
        }
        int n = 0;
        for (const jf::Node& kid : node.kids) {
            if (jf::isNote(kid.key)) continue;
            gui::pushId(n++);
            const bool changed = jsonField(text, kid, kid.key, jf::note(node, kid.key), depth);
            gui::popId();
            if (changed) return true;
        }
        if (n == 0) gui::textDisabled("(nothing in it)");
    } else {
        for (size_t i = 0; i < node.kids.size(); ++i) {
            gui::pushId(int(i));
            const bool changed = jsonField(text, node.kids[i], std::to_string(i + 1), {}, depth);
            gui::popId();
            if (changed) return true;
        }
        if (node.kids.empty()) gui::textDisabled("(empty list)");
    }
    return false;
}
bool jsonField(std::string& text, const jf::Node& node, const std::string& label, const std::string& why, int depth) {
    using K = jf::Node::Kind;
    if (node.kind == K::Object || node.kind == K::Array) {
        // groups start closed: a file of nine items shows nine names; the one you open shows its fields
        // rows draw their lines in jsonField (a leaf field below)
        const bool open = gui::treeNode(label.c_str(), "%s  %s", label.c_str(),
                                        node.kind == K::Array ? "(list)" : "");
        if (!why.empty()) ui::tip(why.c_str());
        if (!open) return false;
        const bool changed = jsonGroup(text, node, depth + 1);
        gui::treePop();
        return changed;
    }
    const glm::vec2 rowAt = gui::cursorScreenPos();
    ui::fieldLabel(label.c_str());
    const float infoW = why.empty() ? 0.0f : gui::fontSize() * 1.6f;
    gui::setNextItemWidth(-infoW - 1.0f);
    std::string literal;
    switch (node.kind) {
    case K::Number:
        if (node.integer && node.number >= -2.0e9 && node.number <= 2.0e9) {
            int v = int(node.number);
            if (gui::inputInt("##v", &v, 1, 10)) literal = jf::numberLiteral(double(v), true);
        } else {
            double v = node.number;
            if (gui::inputDouble("##v", &v, 0.0, 0.0, "%g")) literal = jf::numberLiteral(v, false);
        }
        break;
    case K::Bool: {
        bool v = node.boolean;
        if (gui::checkbox(v ? "on##v" : "off##v", &v)) literal = v ? "true" : "false";
        break;
    }
    case K::String: {
        std::string v = node.text;
        if (gui::inputText("##v", v)) literal = jf::stringLiteral(v);
        break;
    }
    default: gui::textDisabled("(empty)"); break;
    }
    if (!why.empty()) {
        gui::sameLine();
        ui::info(why.c_str());
    }
    gui::treeLeafLine(glm::vec2(rowAt.x, rowAt.y + gui::frameHeight() * 0.5f)); // its group's guide line reaches the field
    if (literal.empty()) return false;
    jf::replace(text, node, literal);
    return true;
}

bool readFile(const std::string& path, std::string& out, std::string& error) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec) {
        error = "can't read " + path + ": " + ec.message();
        return false;
    }
    if (size > kMaxBytes) {
        error = path + " is " + std::to_string(size / 1024) + " KB: the editor opens text files up to 4 MB";
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    if (out.find('\0') != std::string::npos) {
        error = path + " looks like a binary file, not text";
        return false;
    }
    return true;
}

// The text box's hook: grows the string, tells us where the cursor is, places it after a completion, and
// finishes the word on Ctrl+Space.
int editCallback(gui::TextEdit& data) {
    auto* f = static_cast<CodeFile*>(data.user);
    if (data.event == gui::InputTextFlags::CallbackEdit) {
        f->touched();
    } else if (data.event == gui::InputTextFlags::CallbackAlways) {
        if (f->diskText) { // the file was read again while the text box had the keyboard: its copy becomes the new text
            f->diskText = false;
            const int at = data.cursorPos;
            const std::string text = f->text;
            data.deleteChars(0, data.bufTextLen);
            data.insertChars(0, text.c_str());
            data.cursorPos = data.selectionStart = data.selectionEnd = std::min(at, data.bufTextLen);
            return 0;
        }
        if (f->setCursor >= 0) {
            data.cursorPos = data.selectionStart = data.selectionEnd = std::min(f->setCursor, data.bufTextLen);
            if (f->setSelFrom >= 0) data.selectionStart = std::min(f->setSelFrom, data.bufTextLen);
            f->setCursor = f->setSelFrom = -1;
        }
        if (gui::keyCtrl() && gui::isKeyPressed(khy::Key::Space, false)) {
            size_t start = 0;
            const auto own = code::complete(f->lang, std::string_view(data.buf, size_t(data.bufTextLen)), size_t(data.cursorPos), start, 1);
            std::string word = own.empty() ? std::string() : own[0];
            if (!f->serverWords.empty()) { // the server's word replaces the name being typed only (after the last . or ::)
                word = f->serverWords[0];
                start = size_t(data.cursorPos);
                while (start > 0 && (std::isalnum(static_cast<unsigned char>(data.buf[start - 1])) || data.buf[start - 1] == '_')) --start;
            }
            if (!word.empty()) {
                data.deleteChars(int(start), data.cursorPos - int(start));
                data.insertChars(int(start), word.c_str());
                f->touched();
            }
        }
        f->cursor = data.cursorPos;
        f->selFrom = std::min(data.selectionStart, data.selectionEnd);
        f->selTo = std::max(data.selectionStart, data.selectionEnd);
    }
    return 0;
}

// Bold and code marks are dropped for the preview (the text beside it still has them).
std::string plain(std::string s) {
    s = designdocs::unlinked(s); // [text](page.md): the text
    for (const char* mark : { "**", "__", "`" })
        for (size_t at; (at = s.find(mark)) != std::string::npos;) s.erase(at, std::strlen(mark));
    return s;
}

glm::vec4 tokColour(code::Tok t) {
    using code::Tok;
    switch (t) {
    case Tok::Keyword: return colourVec(ui::Colour::Magenta);
    case Tok::Type: return colourVec(ui::Colour::Teal);
    case Tok::String: return colourVec(ui::Colour::Lime);
    case Tok::Number: return colourVec(ui::Colour::Orange);
    case Tok::Comment: return colourVec(ui::Colour::Muted);
    case Tok::Punct: return colourVec(ui::Colour::Slate);
    case Tok::Tag: return colourVec(ui::Colour::Cyan);
    case Tok::Attribute: return colourVec(ui::Colour::Periwinkle);
    case Tok::Key: return colourVec(ui::Colour::Cyan);
    case Tok::Heading: return colourVec(ui::Colour::Cyan);
    default: return gui::styleColorVec4(gui::StyleColor::Text);
    }
}

std::string tabsToSpaces(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\t') out += "    ";
        else out += c;
    }
    return out;
}


uint32_t severityColour(Severity s) {
    switch (s) {
    case Severity::Error: return ui::colour(ui::Colour::Bad);
    case Severity::Warning: return ui::colour(ui::Colour::Warn);
    case Severity::Info: return ui::colour(ui::Colour::Info);
    default: return ui::colour(ui::Colour::Muted, 0.8f);
    }
}

const char* severityWord(Severity s) {
    switch (s) {
    case Severity::Error: return "error";
    case Severity::Warning: return "warning";
    case Severity::Info: return "info";
    default: return "hint";
    }
}

// The wavy underline under a problem (hints get a faint straight one, as VS Code does).
void squiggle(gui::DrawList dl, float x0, float x1, float y, Severity sev) {
    const uint32_t col = severityColour(sev);
    if (sev == Severity::Hint) {
        dl.addLine(glm::vec2(x0, y), glm::vec2(std::max(x1, x0 + 4.0f), y), col, 1.0f);
        return;
    }
    x1 = std::max(x1, x0 + 6.0f);
    const float step = 2.5f;
    glm::vec2 pts[256];
    int n = 0;
    for (const float x : khy::stepsBelow<float>(x0, x1, step)) {
        if (n >= 256) break;
        pts[n] = glm::vec2(x, y + ((n & 1) ? -1.5f : 1.0f));
        ++n;
    }
    dl.addPolyline(pts, n, col, 1.2f);
}

// Where byte `col0` (0-based) of `line` is drawn, from the line's left edge. Tabs: the read view turns them
// into four spaces; the text box draws ImGui's tab glyph. Both measure through CalcTextSize, as they draw.
float xOf(std::string_view line, size_t col0, bool tabsAsSpaces) {
    col0 = std::min(col0, line.size());
    if (tabsAsSpaces) {
        const std::string seg = tabsToSpaces(line.substr(0, col0));
        return gui::calcTextSize(seg.c_str(), seg.c_str() + seg.size()).x;
    }
    const std::string head(line.substr(0, col0));
    return gui::calcTextSize(head.c_str(), head.c_str() + head.size()).x;
}

// The byte under x (from the line's left edge), the inverse of xOf.
size_t colAt(std::string_view line, float x, bool tabsAsSpaces) {
    float at = 0.0f;
    for (size_t i = 0; i < line.size(); ++i) {
        const float w = tabsAsSpaces && line[i] == '\t' ? gui::calcTextSize("    ").x : gui::calcTextSize(line.data() + i, line.data() + i + 1).x;
        if (x < at + w) return i;
        at += w;
    }
    return line.size();
}

// The problems' underlines for one drawn line (1-based `lineNo`) whose text starts at `origin`.
void underline(gui::DrawList dl, const std::vector<Diagnostic>& problems, int lineNo, std::string_view line, glm::vec2 origin, float lineH, bool tabsAsSpaces) {
    for (const Diagnostic& d : problems) {
        if (lineNo < d.range.line || lineNo > std::max(d.range.line, d.range.endLine)) continue;
        const size_t b = lineNo == d.range.line ? size_t(std::max(d.range.col, 1) - 1) : 0;
        size_t e = lineNo == d.range.endLine || d.range.endLine < d.range.line ? size_t(std::max(d.range.endCol, d.range.col)) : line.size();
        if (d.range.line == 0) e = line.size(); // a whole-file problem
        if (e <= b) e = std::min(line.size(), b + 1);
        float x0 = origin.x + xOf(line, b, tabsAsSpaces), x1 = origin.x + xOf(line, e, tabsAsSpaces);
        if (b >= line.size()) x1 = x0 + gui::calcTextSize("M").x; // past the end: under the line's end
        squiggle(dl, x0, x1, origin.y + lineH - 1.5f, d.severity);
    }
}

// The tooltip for a byte of a file: its problems, then what the API index (or the language server) says about the word.
void codeTooltip(CodeState& c, CodeFile& f, const std::vector<Diagnostic>& problems, size_t at, const glm::vec2* below = nullptr) {
    int line = 0, col = 0;
    code::lineColOf(f.text, at, line, col);
    std::string api = code::hover(f.lang, f.text, at);
    // Ask the language server too (C++ especially: clangd knows the game's own code), once per spot.
    lsp::Client* server = f.server >= 0 && c.servers[f.server].running() ? &c.servers[f.server] : nullptr;
    if (server && (f.hoverAt != at || (f.hoverEarly && server->settled() && server->hover().empty()))) {
        f.hoverAt = at;
        f.hoverSeq = server->hoverSeq();
        f.hoverEarly = !server->settled();
        server->requestHover(f.path, line - 1, col - 1);
    }
    if (server && server->hoverSeq() > f.hoverSeq && !server->hover().empty() && api.empty()) api = server->hover();
    bool any = false;
    for (const Diagnostic& d : problems)
        if (line >= d.range.line && line <= std::max(d.range.line, d.range.endLine) &&
            (line != d.range.line || col >= d.range.col) && (line != d.range.endLine || col <= std::max(d.range.endCol, d.range.col) + 1))
            any = true;
    if (!any && api.empty()) return;
    if (below) gui::setNextWindowPos(*below); // a held tooltip (code.hover) sits under its word, not at the mouse
    gui::pushStyleColor(gui::StyleColor::PopupBg, ui::colour(ui::Colour::Panel)); // solid: the code under it must not show through
    gui::beginTooltip();
    gui::popStyleColor();
    gui::pushTextWrapPos(gui::fontSize() * 36.0f);
    for (const Diagnostic& d : problems) {
        if (!(line >= d.range.line && line <= std::max(d.range.line, d.range.endLine) && (line != d.range.line || col >= d.range.col) &&
              (line != d.range.endLine || col <= std::max(d.range.endCol, d.range.col) + 1)))
            continue;
        gui::textColored(gui::toVec4(severityColour(d.severity)), "%s %s", severityWord(d.severity), d.code.c_str());
        gui::sameLine();
        gui::textUnformatted(d.message.c_str());
        if (!d.tip.empty()) gui::textDisabled("%s", d.tip.c_str());
        if (d.fix) gui::textColored(colourVec(ui::Colour::Good), "Fix: %s (the lightbulb, or Ctrl+.)", d.fix->title.c_str());
    }
    if (any && !api.empty()) gui::separator();
    if (!api.empty()) {
        ui::pushFont(ui::font(ui::Font::Code));
        gui::textUnformatted(api.c_str());
        gui::popFont();
    }
    gui::popTextWrapPos();
    gui::endTooltip();
}

// Where each line starts and the highlighter's state at its start, redone after an edit: then the visible lines
// can be coloured alone, each frame.
void ensureLines(CodeFile& f) {
    if (f.viewValid) return;
    f.lineStart.assign(1, 0);
    for (size_t i = 0; i < f.text.size(); ++i)
        if (f.text[i] == '\n') f.lineStart.push_back(i + 1);
    f.lineState.assign(f.lineStart.size(), code::State{});
    code::State st;
    std::vector<code::Span> spans;
    for (size_t l = 0; l < f.lineStart.size(); ++l) {
        f.lineState[l] = st;
        const size_t b = f.lineStart[l];
        const size_t e = l + 1 < f.lineStart.size() ? f.lineStart[l + 1] - 1 : f.text.size();
        code::highlightLine(f.lang, std::string_view(f.text).substr(b, e - b), st, spans);
    }
    f.viewValid = true;
}

// "| a | b |" rows as a grid: the "|---|---|" row only marks the header.
void drawTable(const std::vector<std::string>& rows) {
    auto cells = [](const std::string& row) {
        std::vector<std::string> out;
        size_t i = row.find('|');
        while (i != std::string::npos) {
            const size_t j = row.find('|', i + 1);
            if (j == std::string::npos) break;
            std::string c = row.substr(i + 1, j - i - 1);
            const size_t a = c.find_first_not_of(" \t"), b = c.find_last_not_of(" \t");
            out.push_back(a == std::string::npos ? "" : c.substr(a, b - a + 1));
            i = j;
        }
        return out;
    };
    const auto isRule = [&](const std::vector<std::string>& c) {
        for (const auto& x : c)
            if (x.find_first_not_of("-: ") != std::string::npos) return false;
        return !c.empty();
    };
    const size_t columns = cells(rows[0]).size();
    if (columns == 0) return;
    static int tableId = 0;
    // Columns share the width evenly: sized by their text (StretchProp), wrapped text measured itself narrower each
    // frame until each column was one letter wide (the manual's "I want to..." table, b41 check).
    if (!gui::beginTable(("##mdtable" + std::to_string(tableId++ % 64)).c_str(), int(columns),
                           gui::TableFlags::Borders | gui::TableFlags::RowBg | gui::TableFlags::SizingStretchSame))
        return;
    for (size_t r = 0; r < rows.size(); ++r) {
        const auto c = cells(rows[r]);
        if (isRule(c)) continue;
        gui::tableNextRow(r == 0 ? gui::TableRowFlags::Headers : 0);
        for (size_t k = 0; k < columns; ++k) {
            gui::tableSetColumnIndex(int(k));
            gui::textUnformatted(plain(k < c.size() ? c[k] : "").c_str());
        }
    }
    gui::endTable();
}

// A paragraph with **bold**, `code` and [links](page.md) in it, word by word, wrapped to the panel: bold in the heavier
// face, code in the code face on a dark band (the assistant's answers: Kees's b60 download test showed the raw ** marks),
// a link's words underlined with its target in a tip (Docs > Game showed "[docs/SPEC.md](docs/SPEC.md)" raw). Gives the
// target of a link clicked this frame, else empty.
std::string flowText(const std::string& s) {
    struct Word { std::string text; int style; const std::string* target; }; // style 0 plain, 1 bold, 2 code
    std::vector<Word> words;
    const std::vector<designdocs::Span> parts = designdocs::spans(s);
    int style = 0;
    std::string cur;
    const std::string* target = nullptr;
    auto push = [&] {
        if (!cur.empty()) words.push_back({ cur, style, target });
        cur.clear();
    };
    for (const designdocs::Span& part : parts) {
        target = part.target.empty() ? nullptr : &part.target;
        const std::string& t = part.text;
        for (size_t i = 0; i < t.size(); ++i) {
            if (style != 2 && (t.compare(i, 2, "**") == 0 || t.compare(i, 2, "__") == 0)) {
                push();
                style = style == 1 ? 0 : 1;
                ++i;
            } else if (t[i] == '`') {
                push();
                style = style == 2 ? 0 : 2;
            } else {
                cur += t[i];
                if (t[i] == ' ') push(); // a word keeps its space: it wraps before the next one
            }
        }
        push(); // a link's words end with it
    }
    const float fs = gui::fontSize(), lineH = gui::textLineHeightWithSpacing();
    const glm::vec2 origin = gui::cursorScreenPos();
    const float width = std::max(fs * 4.0f, gui::contentRegionAvail().x);
    gui::DrawList dl = gui::windowDrawList();
    gui::Font* faces[3] = { ui::font(ui::Font::Ui), ui::font(ui::Font::Heading), ui::font(ui::Font::Code) };
    const uint32_t text = gui::colorU32(gui::StyleColor::Text);
    const bool here = gui::isWindowHovered();
    const std::string* hovered = nullptr;
    float x = 0.0f, y = 0.0f;
    for (const Word& w : words) {
        gui::Font* face = faces[w.style];
        std::string shown = w.text;
        const float wide = gui::fontTextSize(face, fs, shown.c_str()).x;
        const size_t end = shown.find_last_not_of(' ');
        const float inked = end == std::string::npos ? 0.0f : gui::fontTextSize(face, fs, shown.substr(0, end + 1).c_str()).x;
        if (x > 0.0f && x + inked > width) {
            x = 0.0f;
            y += lineH;
            if (end == std::string::npos) continue; // no space at the start of a line
        }
        const glm::vec2 at = origin + glm::vec2(x, y);
        const float textH = gui::textLineHeight();
        if (w.style == 2) dl.addRectFilled(at - glm::vec2(1.0f, 0.0f), at + glm::vec2(inked + 1.0f, textH), ui::colour(ui::Colour::Night), 3.0f);
        uint32_t ink = w.style == 2 ? ui::colour(ui::Colour::Lime) : text;
        if (w.target) {
            const bool over = here && gui::isMouseHoveringRect(at, at + glm::vec2(wide, textH));
            if (over) hovered = w.target;
            ink = over ? text : ui::colour(ui::Colour::Cyan);
            if (inked > 0.0f) dl.addLine(at + glm::vec2(0.0f, textH - 1.0f), at + glm::vec2(inked, textH - 1.0f), ink, 1.0f);
        }
        dl.addText(face, fs, at, ink, shown.c_str());
        x += wide;
    }
    gui::dummy(glm::vec2(width, y + lineH));
    if (!hovered) return {};
    gui::setMouseCursor(gui::Cursor::Hand);
    gui::setTooltip("%s\n%s", hovered->c_str(), designdocs::webTarget(*hovered) ? "Click to open it in the browser." : "Click to open it.");
    return gui::isMouseClicked(khy::MouseButton::Left) ? *hovered : std::string();
}

// A picture a page shows on a line of its own (G454: a game's design pages with their pictures): as wide as it is, or as
// the pane when wider; a click shows it big. `page` is the page's file, which a relative path is read from.
void drawMarkdownPicture(const designdocs::Picture& pic, const std::string& page, int index) {
    const float fs = gui::fontSize();
    const fs::path file = page.empty() ? fs::path(pic.ref) : designdocs::resolve(fs::path(page), pic.ref);
    std::error_code ec;
    const gui::TextureId tex = !file.empty() && fs::is_regular_file(file, ec) ? gui::imageFile(file.string()) : gui::TextureId(0);
    int w = 0, h = 0;
    if (!tex || !editorImageSize(file.string(), w, h) || w <= 0 || h <= 0) {
        const std::string why = file.empty() ? "a web picture, not fetched here" : fs::exists(file, ec) ? "a kind of picture the editor can't draw" : "not found";
        gui::textColored(colourVec(ui::Colour::Muted), "[picture: %s] %s (%s)", pic.alt.empty() ? "no description" : pic.alt.c_str(), pic.ref.c_str(), why.c_str());
        return;
    }
    gui::pushId(index);
    const float wide = std::min(float(w), std::max(fs * 6.0f, gui::contentRegionAvail().x));
    gui::image(tex, glm::vec2(wide, wide * float(h) / float(w)));
    ui::tip(((pic.alt.empty() ? pic.ref : pic.alt) + "\nClick to see it big.").c_str());
    if (gui::isItemClicked()) gui::openPopup("##mdPicture");
    if (gui::beginPopup("##mdPicture")) {
        const glm::vec2 room = gui::displaySize() * 0.85f;
        const float k = std::min({ room.x / float(w), room.y / float(h), 2.0f });
        gui::image(tex, glm::vec2(float(w), float(h)) * k);
        if (gui::isItemClicked()) gui::closeCurrentPopup();
        gui::endPopup();
    }
    if (!pic.alt.empty()) gui::textColored(colourVec(ui::Colour::Muted), "%s", pic.alt.c_str());
    gui::popId();
}

// A small Markdown reader for the preview: headings, bullets, numbered lines, quotes, code fences,
// rules, tables (shown as text), links and pictures on a line of their own, read beside `page` (the page's file; empty:
// the path as written). Lines of one paragraph are joined, as Markdown does. A web link clicked opens in the browser;
// any other link clicked is given back (its target as written), for the caller to open.
std::string drawMarkdown(const std::string& text, const std::string& page = {}) {
    const float fs = gui::fontSize();
    std::istringstream in(text);
    std::string line, para;
    std::vector<std::string> table;
    bool fence = false;
    // What `para` is: a bullet or sub-bullet keeps taking the lines wrapped under it, as Markdown does.
    enum class Block { Para, Bullet, Sub } block = Block::Para;
    std::string clicked;
    gui::pushTextWrapPos(0.0f);
    auto flush = [&] {
        if (!para.empty()) {
            if (block == Block::Sub) gui::indent(fs * 1.2f);
            if (block != Block::Para) gui::bullet();
            if (para.find("**") != std::string::npos || para.find('`') != std::string::npos || para.find("__") != std::string::npos ||
                para.find("](") != std::string::npos || para.find("<http") != std::string::npos) {
                if (std::string t = flowText(para); !t.empty()) clicked = t;
            } else {
                gui::textUnformatted(para.c_str());
            }
            if (block == Block::Sub) gui::unindent(fs * 1.2f);
        }
        para.clear();
        block = Block::Para;
    };
    // A code block, with a Copy button at its top right (Kees 2026-12-03: "click the copying button to copy the code").
    std::string code;
    int codeBlocks = 0;
    int pictures = 0;
    auto drawCode = [&] {
        gui::pushId(codeBlocks++);
        const float right = gui::cursorScreenPos().x + gui::contentRegionAvail().x;
        const glm::vec2 top = gui::cursorScreenPos();
        ui::pushFont(ui::font(ui::Font::Code));
        std::istringstream lines(code);
        for (std::string l; std::getline(lines, l);) gui::textColored(colourVec(ui::Colour::Mist), "  %s", l.c_str());
        if (code.empty()) gui::textUnformatted(" ");
        gui::popFont();
        const glm::vec2 after = gui::cursorScreenPos();
        gui::setCursorScreenPos(glm::vec2(right - gui::frameHeight(), top.y));
        if (ui::iconButton(tb::Copy, "copycode", "Copy this code.")) gui::setClipboardText(code.c_str());
        gui::setCursorScreenPos(after);
        gui::dummy(glm::vec2(0.0f, 0.0f));
        gui::popId();
        code.clear();
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!table.empty() && (line.empty() || line[0] != '|')) {
            drawTable(table);
            table.clear();
        }
        if (line.rfind("```", 0) == 0) {
            flush();
            if (fence) drawCode();
            fence = !fence;
            continue;
        }
        if (fence) {
            code += (code.empty() ? "" : "\n") + line;
            continue;
        }
        if (designdocs::Picture pic; designdocs::pictureLine(line, pic)) {
            flush();
            drawMarkdownPicture(pic, page, pictures++);
            continue;
        }
        size_t h = 0;
        while (h < line.size() && line[h] == '#') ++h;
        const bool bullet = line.rfind("- ", 0) == 0 || line.rfind("* ", 0) == 0;
        const bool sub = line.rfind("  - ", 0) == 0 || line.rfind("  * ", 0) == 0;
        if (h > 0 && h <= 6 && h < line.size() && line[h] == ' ') {
            flush();
            gui::dummy(glm::vec2(0, fs * 0.3f));
            ui::pushFont(ui::font(ui::Font::Heading));
            gui::textColored(colourVec(h <= 2 ? ui::Colour::Cyan : ui::Colour::Periwinkle), "%s", plain(line.substr(h + 1)).c_str());
            gui::popFont();
            if (h <= 2) gui::separator();
        } else if (bullet) {
            flush();
            block = Block::Bullet;
            para = line.substr(2);
        } else if (sub) {
            flush();
            block = Block::Sub;
            para = line.substr(4);
        } else if (const size_t d = line.find_first_not_of("0123456789"); d > 0 && d != std::string::npos && d + 1 < line.size() &&
                   line[d] == '.' && line[d + 1] == ' ') {
            flush(); // "1. step": each numbered line its own, number kept
            para = line;
        } else if (line.rfind("> ", 0) == 0) {
            flush();
            gui::indent(fs * 0.8f);
            gui::textColored(colourVec(ui::Colour::Muted), "%s", plain(line.substr(2)).c_str());
            gui::unindent(fs * 0.8f);
        } else if (line == "---" || line == "***") {
            flush();
            gui::separator();
        } else if (!line.empty() && line[0] == '|') {
            flush();
            // A table row: collected until the table ends, then drawn as a grid (drawTable).
            table.push_back(line);
            continue;
        } else if (line.find_first_not_of(" \t") == std::string::npos) { // blank, with or without spaces on it
            flush();
            gui::dummy(glm::vec2(0, fs * 0.4f));
        } else {
            // Joined with one space: the source's own indent and trailing blanks are not part of the text.
            const size_t first = line.find_first_not_of(" \t");
            const size_t last = line.find_last_not_of(" \t");
            if (!para.empty()) para += ' ';
            para += line.substr(first, last - first + 1);
        }
    }
    flush();
    if (fence) drawCode(); // a block still being written (the answer is coming in)
    if (!table.empty()) drawTable(table);
    gui::popTextWrapPos();
    if (!clicked.empty() && designdocs::webTarget(clicked)) {
        std::string why;
        if (!platform::openUrl(clicked, &why)) log::get("Editor")->warn("Could not open {}: {}", clicked, why);
        clicked.clear();
    }
    return clicked;
}

} // namespace

void EditorModule::markdownView(const std::string& text) { drawMarkdown(text); }

// A page link clicked in the Code view's preview (G617): the page or file it names opens beside the others.
void EditorModule::followPageLink(const std::string& page, const std::string& target) {
    if (target.empty()) return;
    const fs::path file = designdocs::linkFile(fs::path(page), target);
    std::string why;
    std::error_code ec;
    if (file.empty()) return; // a #part of the same page: nothing to open
    if (!fs::is_regular_file(file, ec)) why = "no file " + file.generic_string();
    else if (openCode(file.string(), &why)) return;
    code().status = "The link " + target + " goes nowhere: " + why;
}

std::string drawMarkdownPage(const std::string& text, const std::string& page) { return drawMarkdown(text, page); }

namespace {

// The problems of one open file: the built-in checks and its language server's.
std::vector<Diagnostic> fileProblems(const CodeState& c, const CodeFile& f) {
    std::vector<Diagnostic> out = f.problems;
    if (f.server >= 0) {
        const auto& more = c.servers[f.server].diagnostics(f.path);
        out.insert(out.end(), more.begin(), more.end());
    }
    std::stable_sort(out.begin(), out.end(), [](const Diagnostic& a, const Diagnostic& b) {
        return a.range.line != b.range.line ? a.range.line < b.range.line : a.range.col < b.range.col;
    });
    return out;
}

// The folder a language server works in: the nearest one up from the file with a compile database
// (C++, compileDbIn) or a .luarc.json / game.json (Lua); else the game's folder, else the file's own.
// C++ with no database up from the file (a file opened from the docs, a game outside the checkout) uses
// the engine checkout's (KHY_BUILD, else its newest build*/ folder), so engine files never open without one.
std::string serverRoot(const std::string& file, int server, const std::string& gameFolder, std::string& compileDir) {
    std::error_code ec;
    const fs::path dir = fs::absolute(file, ec).parent_path();
    const fs::path repo = server == 0 ? projects::findRepo(programsRoot()) : fs::path();
    if (server == 0) {
        if (const char* b = std::getenv("KHY_BUILD"); b && *b && fs::exists(fs::path(b) / "compile_commands.json", ec)) {
            compileDir = b;
            return repo.empty() ? dir.string() : repo.string();
        }
    }
    for (fs::path d = dir; !d.empty(); d = d.parent_path()) {
        if (server == 0) {
            if (std::string db = lsp::compileDatabaseDir(d.string()); !db.empty()) {
                compileDir = db;
                return d.string();
            }
        } else if (fs::exists(d / ".luarc.json", ec) || fs::exists(d / "game.json", ec)) {
            return d.string();
        }
        if (d == d.parent_path()) break;
    }
    if (server == 0 && !repo.empty()) {
        compileDir = lsp::compileDatabaseDir(repo.string());
        if (!compileDir.empty()) return repo.string();
    }
    return gameFolder.empty() ? dir.string() : gameFolder;
}

void attachServer(CodeState& c, CodeFile& f, const std::string& gameFolder) {
    const int which = f.lang == code::Lang::Cpp ? 0 : f.lang == code::Lang::Lua ? 1 : -1;
    if (which < 0) return;
    if (const char* off = std::getenv("KHY_LSP"); off && *off == '0') return;
    lsp::Client& s = c.servers[which];
    if (!s.running() && !c.tried[which]) {
        c.tried[which] = true;
        std::string compileDir;
        const std::string root = serverRoot(f.path, which, gameFolder, compileDir);
        if (which == 0) {
            std::vector<std::string> args = { "--header-insertion=never", "--log=error" };
            if (!compileDir.empty()) args.push_back("--compile-commands-dir=" + compileDir);
            s.start("clangd", lsp::findProgram("clangd", "KHY_CLANGD"), args, root);
        } else {
            // The engine's API as LuaLS annotation files (engine/api/lua/*.lua, ---@meta, made by lua_index.py), so
            // physics, hook, Vec ... are known with their docs instead of "undefined global".
            nlohmann::json lua = { { "runtime", { { "version", "Lua 5.4" } } }, // the engine runs Lua 5.5; LuaLS knows 5.4 as the closest
                                   { "workspace", { { "checkThirdParty", false }, { "library", nlohmann::json::array() } } },
                                   { "telemetry", { { "enable", false } } } };
            // From the source tree when there is one, else the copy the build puts in the program folder (runtime/api/lua:
            // a packaged build has no source tree, and every engine call was an "undefined global", b41 lessons).
            const std::filesystem::path repo = projects::findRepo(programsRoot());
            const char* base = runtimeBasePath();
            const std::filesystem::path shipped = base ? std::filesystem::path(base) / "api" / "lua" : std::filesystem::path();
            std::error_code ec;
            if (!repo.empty() && fs::is_directory(repo / "engine" / "api" / "lua", ec))
                lua["workspace"]["library"].push_back((repo / "engine" / "api" / "lua").string());
            else if (!shipped.empty() && fs::is_directory(shipped, ec))
                lua["workspace"]["library"].push_back(shipped.string());
            s.setSettings(nlohmann::json{ { "Lua", lua } }.dump());
            s.start("lua-language-server", lsp::findProgram("lua-language-server", "KHY_LUA_LS"), {}, root);
        }
        log::get("Editor")->info("Code: {}{}", s.status(), which == 0 && !compileDir.empty() ? " (compile database " + compileDir + ")" : "");
    }
    if (!s.running()) return;
    f.server = which;
    s.open(f.path, which == 0 ? "cpp" : "lua", f.text);
}

} // namespace

void codeTick(CodeState& c, const std::string& gameFolder) {
    const double now = gui::time();
    for (CodeFile& f : c.files) {
        if (f.server < 0 && f.checkedSeq == 0) attachServer(c, f, gameFolder);
        if (f.checkedSeq != f.editSeq && now - f.editedAt > 0.3) {
            f.problems = code::check(f.lang, f.text, f.path);
            if (f.server >= 0 && f.checkedSeq != 0) c.servers[f.server].change(f.path, f.text);
            f.checkedSeq = f.editSeq;
        }
    }
    for (lsp::Client& s : c.servers) s.poll();
}

std::vector<Diagnostic> codeProblems(const CodeState& c) {
    std::vector<Diagnostic> out;
    for (const CodeFile& f : c.files) {
        auto one = fileProblems(c, f);
        out.insert(out.end(), one.begin(), one.end());
    }
    for (const Diagnostic& d : c.folderProblems) {
        const bool open = std::any_of(c.files.begin(), c.files.end(), [&](const CodeFile& f) {
            std::error_code ec;
            return fs::equivalent(f.path, d.file, ec);
        });
        if (!open) out.push_back(d); // an open file's own list is newer
    }
    return out;
}

int codeCheckFolder(CodeState& c, const std::string& gameFolder) {
    c.folderProblems.clear();
    int files = 0;
#if KHY_ENABLE_LUA
    std::error_code ec;
    for (fs::recursive_directory_iterator it(gameFolder, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (it->is_directory(ec) && (it->path().filename() == "build" || it->path().filename().string().rfind('.', 0) == 0)) {
            it.disable_recursion_pending();
            continue;
        }
        if (it->path().extension() != ".lua") continue;
        ++files;
        LuaCheckOptions opts;
        opts.hints = false;
        auto found = luaCheckFile(it->path(), opts);
        c.folderProblems.insert(c.folderProblems.end(), found.begin(), found.end());
    }
#else
    (void)gameFolder;
#endif
    return files;
}

void codeGoTo(CodeState& c, const std::string& path, int line, int col) {
    for (CodeFile& f : c.files) {
        std::error_code ec;
        if (f.path != path && !fs::equivalent(f.path, path, ec)) continue;
        f.setCursor = int(code::offsetOf(f.text, std::max(line, 1), std::max(col, 1)));
        f.jumpLine = std::max(line, 1);
        f.refocus = true;
    }
}


bool codeFileText(const CodeState& c, const std::string& path, std::string* text) {
    for (const CodeFile& f : c.files) {
        std::error_code ec;
        if (f.path != path && !fs::equivalent(f.path, path, ec)) continue;
        *text = f.text;
        return true;
    }
    return false;
}

std::vector<std::pair<std::string, std::string>> codeUnsaved(const CodeState& c) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const CodeFile& f : c.files)
        if (f.dirty() && !f.readOnly) out.emplace_back(f.path, f.text);
    return out;
}

void codeFilesMoved(CodeState& c, const fs::path& from, const fs::path& to) {
    for (CodeFile& f : c.files) {
        const std::string now = editor::movedPath(f.path, from, to);
        if (now == f.path) continue;
        if (f.server >= 0) c.servers[f.server].close(f.path);
        f.server = -1;
        f.checkedSeq = 0; // checked again, and shown to its language server under the new name
        f.path = now;
        f.markdown = isMarkdown(now);
        f.json = isJson(now);
        f.lang = code::langForPath(now);
        f.gone = false;
        f.viewValid = false;
    }
}

bool codeSetFileText(CodeState& c, const std::string& path, const std::string& text) {
    for (CodeFile& f : c.files) {
        std::error_code ec;
        if (f.path != path && !fs::equivalent(f.path, path, ec)) continue;
        gui::releaseTextBox(); // as in "type": the box would otherwise keep showing its old text
        f.text = text;
        f.touched();
        return true;
    }
    return false;
}


std::string codeWordAtCursor(const CodeState& c) {
    if (c.current < 0 || c.current >= int(c.files.size())) return {};
    const CodeFile& f = c.files[size_t(c.current)];
    const auto word = [](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '.'; };
    size_t a = size_t(std::clamp(f.cursor, 0, int(f.text.size()))), b = a;
    while (a > 0 && word(f.text[a - 1])) --a;
    while (b < f.text.size() && word(f.text[b])) ++b;
    std::string w = f.text.substr(a, b - a);
    while (!w.empty() && w.back() == '.') w.pop_back();
    while (!w.empty() && w.front() == '.') w.erase(w.begin());
    return w;
}

// A problem's one-click repair (the checker's "Change to physics.box"): the first fixable problem on `line`, or in the
// file when `line` is 0, applied as one edit. Only while the problems are of this text (not before the check after an
// edit has run): an old fix's place may have moved. The range's end column is the last character replaced.
bool applyFix(const CodeState& c, CodeFile& f, int line, std::string* title) {
    if (f.checkedSeq != f.editSeq) return false;
    for (const Diagnostic& d : fileProblems(c, f)) {
        if (!d.fix || (line > 0 && d.range.line != line)) continue;
        const DiagnosticFix& x = *d.fix;
        const size_t from = code::offsetOf(f.text, x.range.line, x.range.col);
        const size_t to = std::min(f.text.size(), code::offsetOf(f.text, x.range.endLine, x.range.endCol) + 1);
        if (to < from) continue;
        gui::releaseTextBox(); // the text box takes the new text when it is clicked again
        f.text.replace(from, to - from, x.text);
        f.cursor = f.setCursor = int(from + x.text.size());
        f.refocus = true;
        f.touched();
        if (title) *title = x.title;
        return true;
    }
    return false;
}

bool codeRun(CodeState& c, const std::string& step, const std::string& arg, const std::function<bool(const std::string&)>& open) {
    if (step == "open") return open(arg);
    if (c.current < 0 || c.current >= int(c.files.size())) return false;
    CodeFile& f = c.files[size_t(c.current)];
    auto lineCol = [&](int& line, int& col) {
        line = khy::toInt(arg.c_str());
        const size_t colon = arg.find(':');
        col = colon == std::string::npos ? 1 : khy::toInt(arg.c_str() + colon + 1);
    };
    if (step == "type") {
        std::string text;
        for (size_t i = 0; i < arg.size(); ++i) {
            if (arg[i] == '\\' && i + 1 < arg.size()) {
                const char e = arg[++i];
                text += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'c' ? ',' : e;
            } else {
                text += arg[i];
            }
        }
        // The text box keeps its own copy of the text while it has the keyboard and writes it back, so a step that
        // changes the text from outside lets it go first: else the old text came back while the line table had the new
        // one, and drawing read past its end (a C++ file typed into after code.goto threw from renderUi).
        gui::releaseTextBox();
        const size_t at = std::min(size_t(std::max(f.cursor, 0)), f.text.size());
        f.text.insert(at, text);
        f.cursor = f.setCursor = int(at + text.size());
        f.refocus = true;
        f.touched();
        return true;
    }
    if (step == "goto") {
        int line = 0, col = 0;
        lineCol(line, col);
        codeGoTo(c, f.path, line, col);
        f.cursor = f.setCursor;
        return true;
    }
    // "code.fix=": the fix of the first fixable problem on the cursor's line, else the first in the file (the lightbulb).
    if (step == "fix") {
        int line = 0, col = 0;
        code::lineColOf(f.text, std::min(size_t(std::max(f.cursor, 0)), f.text.size()), line, col);
        std::string title;
        const bool done = applyFix(c, f, line, &title) || applyFix(c, f, 0, &title);
        c.status = done ? "Fixed: " + title : "No fix here (or the check after the last edit has not run yet).";
        return done;
    }
    if (step == "edit") return true; // the text is always editable and coloured now (kept for older run lists)
    if (step == "hover") {
        int line = 0, col = 0;
        lineCol(line, col);
        c.heldHover = line > 0 ? code::offsetOf(f.text, line, col) : std::string::npos;
        return true;
    }
    if (step == "complete") {
        size_t start = 0;
        const size_t cursor = std::min(size_t(std::max(f.cursor, 0)), f.text.size());
        const auto words = code::complete(f.lang, f.text, cursor, start, 1);
        if (words.empty()) return true;
        gui::releaseTextBox(); // as in "type"
        f.text.replace(start, cursor - start, words[0]);
        f.cursor = f.setCursor = int(start + words[0].size());
        f.touched();
        return true;
    }
    if (step == "save") {
        khy::isolation::ofstream out(f.path, std::ios::binary | std::ios::trunc);
        out << f.text;
        out.close(); // written out before the time is read, or the file looks changed on disk right after
        f.saved = f.text;
        std::error_code ec;
        f.mtime = fs::last_write_time(f.path, ec);
        return !out.fail();
    }
    return false;
}

bool codeServerSettled(const CodeState& c, std::string* busy) {
    if (c.current < 0 || c.current >= int(c.files.size())) return true;
    const CodeFile& f = c.files[size_t(c.current)];
    if (f.server < 0 || !c.servers[f.server].running()) return true; // none for this file (or not installed): nothing to wait for
    const lsp::Client& s = c.servers[f.server];
    if (busy) *busy = s.name() + (s.progress().empty() ? std::string(" starting") : ": " + s.progress());
    return s.settled();
}

std::string codeServersStatus(const CodeState& c) {
    std::string out;
    for (int i = 0; i < 2; ++i) {
        if (!c.tried[i]) continue;
        if (!out.empty()) out += ", ";
        out += c.servers[i].status();
    }
    return out;
}

CodeState& EditorModule::code() const {
    if (!m_code) m_code = std::make_shared<CodeState>();
    return *m_code;
}

void codeBadge(const std::string& path) {
    const code::Lang lang = code::langForPath(path);
    ui::icon(tb::Code, ui::colour(ui::Colour::Cyan));
    gui::sameLine();
    gui::textColored(colourVec(ui::Colour::Cyan), "%s", lang == code::Lang::Plain ? "Text" : code::langName(lang));
    gui::sameLine();
    gui::textDisabled("%s", lang == code::Lang::Plain ? "plain text" : "code");
    ui::tip(lang == code::Lang::Plain ? "Plain text: shown as it is in the file."
                                      : "The file's text in the Code view's colours: names, strings, numbers and comments each their own.");
}

void codeLines(const std::string& path, const std::vector<std::string>& lines, bool diff) {
    const code::Lang lang = code::langForPath(path);
    code::State state;
    std::vector<code::Span> spans;
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(0.0f, gui::style().itemSpacing.y));
    // A line is drawn in pieces side by side, so it must not wrap (G759): inside a tooltip, whose wrap width is capped,
    // every piece past the wrap edge wrapped on its own into a column one letter wide. Long lines run on (fileHead
    // cuts them at 90 letters).
    gui::pushTextWrapPos(-1.0f);
    for (const std::string& raw : lines) {
        std::string_view line = raw;
        if (diff) {
            const char mark = line.empty() ? ' ' : line[0];
            if (line.rfind("@@", 0) == 0) {
                gui::textColored(colourVec(ui::Colour::Info), "%s", raw.c_str());
                continue;
            }
            const glm::vec2 at = gui::cursorScreenPos();
            if (mark == '+' || mark == '-')
                gui::windowDrawList().addRectFilled(at, at + glm::vec2(gui::contentRegionAvail().x, gui::textLineHeight()),
                                                    ui::colour(mark == '+' ? ui::Colour::Good : ui::Colour::Bad, 0.14f));
            gui::textColored(colourVec(mark == '+' ? ui::Colour::Good : mark == '-' ? ui::Colour::Bad : ui::Colour::Muted), "%c ", mark);
            gui::sameLine();
            line.remove_prefix(line.empty() ? 0 : 1);
        }
        const std::string text = tabsToSpaces(line);
        spans.clear();
        code::highlightLine(lang, text, state, spans);
        size_t at = 0;
        bool any = false;
        auto piece = [&](size_t from, size_t to, const glm::vec4& colour) {
            if (to <= from) return;
            if (any) gui::sameLine();
            gui::textColored(colour, "%.*s", int(to - from), text.data() + from);
            any = true;
        };
        for (const code::Span& sp : spans) {
            piece(at, std::min<size_t>(sp.begin, text.size()), tokColour(code::Tok::Plain));
            piece(std::max<size_t>(at, sp.begin), std::min<size_t>(sp.end, text.size()), tokColour(sp.tok));
            at = std::max<size_t>(at, std::min<size_t>(sp.end, text.size()));
        }
        piece(at, text.size(), tokColour(code::Tok::Plain));
        if (!any) gui::textUnformatted(" ");
    }
    gui::popTextWrapPos();
    gui::popStyleVar();
}

std::string EditorModule::currentCodeFile() {
    const CodeState& c = code();
    return c.current >= 0 && c.current < int(c.files.size()) ? c.files[size_t(c.current)].path : std::string();
}

bool EditorModule::openCodeReadOnly(const std::string& path, std::string* error) {
    if (!openCode(path, error)) return false;
    CodeState& c = code();
    if (c.current >= 0 && c.current < int(c.files.size())) c.files[size_t(c.current)].readOnly = true;
    return true;
}

bool EditorModule::openCode(const std::string& path, std::string* error) {
    CodeState& c = code();
    std::string why;
    // The text box is one box for every tab: while it has the keys it keeps its own copy of the text, so a switch to
    // another file must let go of it first, or it shows (and writes) the old file's text in the new one.
    auto release = [&](int to) {
        if (to != c.current) gui::releaseTextBox();
    };
    for (size_t i = 0; i < c.files.size(); ++i)
        if (c.files[i].path == path) {
            release(int(i));
            c.current = c.pendingFocus = int(i);
            m_tab = Tab::Code;
            return true;
        }
    CodeFile f;
    f.path = path;
    if (!readFile(path, f.text, why)) {
        c.status = why;
        if (error) *error = why;
        log::get(name())->warn("Code: {}", why);
        return false;
    }
    f.saved = f.text;
    std::error_code ec;
    f.mtime = fs::last_write_time(path, ec);
    f.markdown = isMarkdown(path);
    f.json = isJson(path);
    f.lang = code::langForPath(path);
    c.files.push_back(std::move(f));
    release(int(c.files.size()) - 1);
    c.current = c.pendingFocus = int(c.files.size()) - 1;
    c.status.clear();
    m_tab = Tab::Code;
    return true;
}

bool EditorModule::showCodeAt(const std::string& path, int line, int col, std::string* error) {
    if (!openCode(path, error)) return false;
    codeGoTo(code(), path, line, col);
    return true;
}

bool EditorModule::showCodeReadOnlyAt(const std::string& path, int line, std::string* error) {
    if (!openCodeReadOnly(path, error)) return false;
    codeGoTo(code(), path, line, 0);
    return true;
}

bool EditorModule::hasCodeFile() const {
    const CodeState& c = code();
    return c.current >= 0 && c.current < int(c.files.size());
}

bool EditorModule::codeText(const std::string& path, std::string* text) const { return codeFileText(code(), path, text); }

bool EditorModule::setCodeText(const std::string& path, const std::string& text) { return codeSetFileText(code(), path, text); }

bool EditorModule::saveCode(std::string* message) {
    if (askOwnCopyFirst(message)) return false;
    CodeState& c = code();
    if (c.current < 0 || c.current >= int(c.files.size())) return false;
    CodeFile& f = c.files[size_t(c.current)];
    if (f.readOnly) {
        c.status = fs::path(f.path).filename().string() + " is the engine's own code: it opens to be read, not changed here";
        if (message) *message = c.status;
        return false;
    }
    if (f.gone) {
        c.status = "Not saved: " + fs::path(f.path).filename().string() + " was deleted. Its tab has a button to write it again.";
        if (message) *message = c.status;
        return false;
    }
    khy::isolation::ofstream out(f.path, std::ios::binary | std::ios::trunc);
    if (!out) {
        c.status = "can't write " + f.path;
        if (message) *message = c.status;
        return false;
    }
    out << f.text;
    out.close();
    f.saved = f.text;
    std::error_code ec;
    f.mtime = fs::last_write_time(f.path, ec);
    f.changedOnDisk = false;
    c.status = "Saved " + fs::path(f.path).filename().string();
    // Task 222: a page or a style sheet the game shows changes at once (a script reloads by itself).
    if (m_app) {
        std::string ext = fs::path(f.path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (ext == ".rcss") {
            if (auto* ui = m_app->getModule<UiModule>()) {
                ui->reloadStyleSheets();
                c.status += ": the game's pages use it now";
            }
        } else if (ext == ".rml") {
            if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && scripts->reloadScriptsShowing(f.path) > 0)
                c.status += ": the game shows it now";
        }
    }
    if (message) *message = c.status;
    return true;
}

bool EditorModule::saveAllCode(std::string* message) {
    if (!m_code) return true;
    const int front = m_code->current;
    bool ok = true;
    for (int i = 0; ok && i < int(m_code->files.size()); ++i)
        if (m_code->files[size_t(i)].dirty()) {
            m_code->current = i;
            ok = saveCode(message);
        }
    m_code->current = front;
    return ok;
}

bool EditorModule::codeDirty() const {
    if (!m_code) return false;
    for (const CodeFile& f : m_code->files)
        if (f.dirty()) return true;
    return false;
}

uint32_t codeBackground() {
    // Darker than the panels in a dark look, so the code reads as its own surface; a light look keeps its ground.
    const glm::vec4 n = gui::toVec4(ui::colour(ui::Colour::Night));
    const float light = 0.2126f * n.x + 0.7152f * n.y + 0.0722f * n.z;
    if (light > 0.5f) return ui::colour(ui::Colour::Night);
    return gui::toU32(glm::vec4(n.x * 0.55f, n.y * 0.55f, n.z * 0.55f, 1.0f));
}

namespace {

// Cut, Copy, Paste and Select All by right-click, as in other code editors. The text box keeps its own copy of the text
// while it has the keyboard, so it lets go first and takes the changed text when it gets the keyboard back (code.type).
void codeTextMenu(CodeFile& f) {
    if (!gui::beginPopup("codeMenu")) return;
    ui::pushFont(ui::font(ui::Font::Ui));
    const size_t from = std::min(size_t(std::max(f.selFrom, 0)), f.text.size());
    const size_t to = std::clamp(size_t(std::max(f.selTo, 0)), from, f.text.size());
    const bool picked = to > from;
    auto replace = [&](const std::string& with) {
        gui::releaseTextBox();
        f.text.replace(from, to - from, with);
        f.cursor = f.setCursor = int(from + with.size());
        f.refocus = true;
        f.touched();
    };
    gui::beginDisabled(!picked || f.readOnly);
    if (ui::menuItem(tb::Cut, "Cut", "Ctrl+X", false, "Copies the picked text and takes it out.")) {
        gui::setClipboardText(f.text.substr(from, to - from).c_str());
        replace(std::string());
    }
    gui::endDisabled();
    gui::beginDisabled(!picked);
    if (ui::menuItem(tb::Copy, "Copy", "Ctrl+C", false, "Copies the picked text.")) gui::setClipboardText(f.text.substr(from, to - from).c_str());
    gui::endDisabled();
    const std::string clip = platform::clipboardText();
    gui::beginDisabled(clip.empty() || f.readOnly);
    if (ui::menuItem(tb::Clipboard, "Paste", "Ctrl+V", false, f.readOnly ? "This file is the engine's own code: read here, not changed."
                                                                         : "Puts the copied text at the cursor (over the picked text, if any)."))
        replace(clip);
    gui::endDisabled();
    gui::separator();
    if (ui::menuItem(tb::SelectAll, "Select All", "Ctrl+A", false, "Picks the whole file's text.")) {
        gui::releaseTextBox();
        f.setSelFrom = 0;
        f.cursor = f.setCursor = int(f.text.size());
        f.refocus = true;
    }
    gui::popFont();
    gui::endPopup();
}

} // namespace

void EditorModule::codeTabs() {
    CodeState& c = code();
    if (c.files.empty()) return; // the page under the strip says how to open one
    if (!gui::beginTabBar("##codeTabs", gui::TabBarFlags::AutoSelectNewTabs | gui::TabBarFlags::FittingPolicyScroll | gui::TabBarFlags::Reorderable)) return;
    for (int i = 0; i < int(c.files.size()); ++i) {
        CodeFile& f = c.files[size_t(i)];
        bool open = true;
        // The dot on the tab marks unsaved edits; Ctrl+S saves the tab in front.
        const std::string label = fs::path(f.path).filename().string() + "###code" + f.path;
        int flags = f.dirty() ? gui::TabItemFlags::UnsavedDocument : 0;
        if (c.pendingFocus == i) flags |= gui::TabItemFlags::SetSelected;
        if (gui::beginTabItem(label.c_str(), &open, flags)) {
            c.current = i;
            gui::endTabItem();
        }
        ui::hasTip(); // the file's path, just below
        if (gui::isItemHovered()) gui::setTooltip("%s%s", f.path.c_str(), f.dirty() ? "\nNot saved: Ctrl+S saves it." : "");
        // The tab's right-click menu (b55 sweep: the code editor had none), with an icon on every entry.
        if (gui::beginPopupContextItem("tabMenu")) {
            gui::beginDisabled(f.readOnly);
            if (ui::menuItem(tb::DeviceFloppy, "Save", "Ctrl+S", false, "Write this file's text to the game's folder.")) {
                c.current = i;
                saveCode();
            }
            gui::endDisabled();
            if (ui::menuItem(tb::X, "Close", nullptr, false, "Close this tab. Asks first when it has unsaved changes.")) open = false;
            gui::beginDisabled(c.files.size() < 2);
            if (ui::menuItem(tb::Copy, "Close Others", nullptr, false, "Close every other tab that has no unsaved changes; those with changes stay open.")) {
                const std::string keep = f.path;
                for (size_t k = c.files.size(); k-- > 0;)
                    if (c.files[k].path != keep && !c.files[k].dirty()) {
                        if (c.files[k].server >= 0) c.servers[c.files[k].server].close(c.files[k].path);
                        c.files.erase(c.files.begin() + std::ptrdiff_t(k));
                    }
                c.current = 0;
                for (size_t k = 0; k < c.files.size(); ++k)
                    if (c.files[k].path == keep) c.current = int(k);
                c.pendingFocus = c.current;
                gui::endDisabled();
                gui::endPopup();
                break; // the tabs changed under the loop
            }
            gui::endDisabled();
            gui::separator();
            if (ui::menuItem(tb::Files, "Show in Project Panel", nullptr, false, "Pick this file in the Project panel, its folders opened.")) revealFile(f.path);
            if (ui::menuItem(tb::Clipboard, "Copy Path", nullptr, false, "Copies the file's path inside the game (scripts/...), as scripts name it.")) {
                std::error_code ec;
                const fs::path rel = fs::relative(f.path, fileProjectRoot(), ec);
                gui::setClipboardText((ec || rel.empty() || rel.native()[0] == '.' ? fs::path(f.path) : rel).generic_string().c_str());
            }
            gui::endPopup();
        }
        if (!open) {
            if (f.dirty()) c.askClose = i;
            else {
                if (f.server >= 0) c.servers[f.server].close(f.path);
                c.files.erase(c.files.begin() + i);
                c.current = std::min(c.current, int(c.files.size()) - 1);
                --i;
            }
        }
    }
    if (c.current >= 0 && c.current < int(c.files.size()) && c.files[size_t(c.current)].markdown) {
        // Three views, as Trilium's toolbar has: the page as read, the text with the page beside it, the text alone.
        CodeFile& f = c.files[size_t(c.current)];
        const int mode = f.mdRead ? 0 : f.preview ? 1 : 2;
        auto modeButton = [&](int m, ui::Icon icon, const char* name, const char* tip) {
            const std::string label = std::string(ui::utf8(icon).s) + (mode == m ? "  " + std::string(name) : std::string()) + "##md" + std::to_string(m);
            if (gui::tabItemButton(label.c_str(), gui::TabItemFlags::Trailing)) {
                f.mdRead = m == 0;
                f.preview = m == 1;
            }
            ui::tip(tip);
        };
        modeButton(2, tb::Code, "Text", "The Markdown text alone, to edit.");
        modeButton(1, tb::LayoutColumns, "Split", "The text with the rendered page beside it: edit and see.");
        modeButton(0, tb::Book, "Read", "The page as it reads: headings, lists, tables and code, no marks.");
    } else if (c.current >= 0 && c.current < int(c.files.size()) && c.files[size_t(c.current)].json && !c.files[size_t(c.current)].readOnly) {
        CodeFile& f = c.files[size_t(c.current)];
        if (gui::tabItemButton(f.preview ? "Hide form" : "Show form", gui::TabItemFlags::Trailing)) f.preview = !f.preview;
        ui::tip("Every value of this file as a field beside the text: change a number, a switch or a word there instead of in the "
                "text. Only that value changes in the file; Save (Ctrl+S) writes it.");
    }
    // The code's own zoom (G546, Kees 10 Dec: Ctrl+plus grew the whole editor): A- 100% A+ at the bar's right end. Ctrl+= /
    // Ctrl+- / Ctrl+0 zoom the code too while it has the keys, and Ctrl+wheel over the text.
    if (c.current >= 0 && c.current < int(c.files.size())) {
        char pct[24];
        std::snprintf(pct, sizeof pct, "%d%%##codeZoomReset", int(std::lround(m_prefs.codeZoom * 100.0f)));
        if (gui::tabItemButton((std::string(ui::utf8(tb::ZoomOut).s) + "##codeZoomOut").c_str(), gui::TabItemFlags::Trailing)) codeZoomBy(-0.1f);
        ui::tip("Smaller code text (Ctrl+- or Ctrl+wheel down while the code has the keys).");
        if (gui::tabItemButton(pct, gui::TabItemFlags::Trailing)) codeZoomBy(0.0f);
        ui::tip("The code's text size. Click for 100% (Ctrl+0).");
        if (gui::tabItemButton((std::string(ui::utf8(tb::ZoomIn).s) + "##codeZoomIn").c_str(), gui::TabItemFlags::Trailing)) codeZoomBy(0.1f);
        ui::tip("Bigger code text (Ctrl+= or Ctrl+wheel up while the code has the keys). Only the code: the rest of the editor stays.");
    }
    gui::endTabBar();
    c.pendingFocus = -1;
}

void EditorModule::codeZoomBy(float step) {
    const float next = step == 0.0f ? 1.0f : std::clamp(std::round((m_prefs.codeZoom + step) * 10.0f) / 10.0f, 0.5f, 3.0f);
    if (next == m_prefs.codeZoom) return;
    m_prefs.codeZoom = next;
    keepPrefs();
}

void EditorModule::codeStatus() {
    CodeState& c = code();
    if (c.current < 0 || c.current >= int(c.files.size())) return;
    const CodeFile& f = c.files[size_t(c.current)];
    const DiagnosticCounts n = countDiagnostics(fileProblems(c, f));
    const glm::vec4 hue = gui::toVec4(n.errors     ? severityColour(Severity::Error)
                                                      : n.warnings ? severityColour(Severity::Warning)
                                                                   : ui::colour(ui::Colour::Muted));
    gui::sameLine();
    gui::textColored(hue, "%s: %d error%s, %d warning%s", fs::path(f.path).filename().string().c_str(), n.errors, n.errors == 1 ? "" : "s", n.warnings,
                       n.warnings == 1 ? "" : "s");
    ui::explain("This file's problems", "Underlined in the text; the Problems panel below lists them (click a row to go there).");
    if (gui::isItemClicked()) runCommand("view.problems");
    int line = 0, col = 0;
    code::lineColOf(f.text, std::min(size_t(std::max(f.cursor, 0)), f.text.size()), line, col);
    gui::sameLine(0.0f, gui::fontSize());
    gui::textDisabled("Ln %d, Col %d   %s%s", line, col, code::langName(f.lang), f.dirty() ? "   not saved" : "");
    // The language servers, short ("clangd on", "lua-language-server off"); the tooltip says why.
    for (int i = 0; i < 2; ++i) {
        if (!c.tried[i]) continue;
        const lsp::Client& server = c.servers[i];
        gui::sameLine(0.0f, gui::fontSize());
        gui::textColored(colourVec(server.running() ? ui::Colour::Good : ui::Colour::Muted), "%s %s", i == 0 ? "clangd" : "lua-ls",
                           server.running() ? "on" : "off");
        const std::string why = server.status() + ". clangd (C++) and lua-language-server (Lua) add their own errors and completion; KHY_LSP=0 turns them off.";
        ui::explain("Language server", why.c_str());
    }
    if (!c.status.empty()) {
        gui::sameLine(0.0f, gui::fontSize());
        gui::textColored(colourVec(ui::Colour::Good), "%s", c.status.c_str());
    }
}

void EditorModule::codePage() {
    CodeState& c = code();
    const float fs = gui::fontSize();
    {
        auto* scripts = m_app->getModule<ScriptModule>();
        codeTick(c, scripts ? scripts->projectFolder() : std::string());
    }
    // The first time the Code view opens on a game, its main.lua is open in it (lesson 1 click-through: a beginner found
    // an empty page and a folded scripts folder). Once: after the person closes it, the page stays as they left it.
    if (c.files.empty() && !m_codeFirstOpenDone) {
        m_codeFirstOpenDone = true;
        auto* scripts = m_app->getModule<ScriptModule>();
        std::string folder = scripts ? scripts->projectFolder() : std::string();
        if (const char* project = std::getenv("KHY_PROJECT_DIR"); project && *project) folder = project;
        std::error_code ec;
        if (const std::filesystem::path main = std::filesystem::path(folder) / "scripts" / "main.lua"; !folder.empty() && std::filesystem::is_regular_file(main, ec))
            openCode(main.string());
    }
    if (c.files.empty()) {
        // An empty page says why and offers what fills it (docs/editor-ui-guidelines.md rule 12).
        ui::emptyState(tb::Code, "No file open",
                       "Double-click a script, scene, UI file or note in Files; it opens here in a tab, in colour, ready to type in.");
        if (ui::button(tb::Files, "Show Files", "Opens the game's folder in the side bar: double-click a script there to open it here.")) runCommand("view.files");
        gui::sameLine();
        if (ui::button(tb::ListCheck, "Check scripts", "Check every Lua script of the game and list what it finds in Problems."))
            runCommand("problems.checkScripts");
        if (!c.status.empty()) ui::message(ui::Colour::Bad, c.status.c_str());
        if (ui::section(tb::InfoCircle, "What the Code tab does", false, "Click to open a short list of what the Code tab does while you type: it checks the script, suggests words and shows what a function does.")) {
            ui::hint("Lua, C++, JSON, YAML, RML and Markdown open in colour; Markdown also shows a preview beside the text. Problems are underlined "
                     "as you type (hover one to read it) and listed in Problems: Lua, JSON, YAML, RML, RCSS, C++ and SQL are checked with nothing to install. Ctrl+I asks the AI to change the selected lines (it shows a diff to Accept or Reject); Ctrl+J asks "
                     "about them in the chat. Completion pops up under the cursor (Ctrl+Space takes the first); "
                     "hovering an engine function shows its docs. Ctrl+S saves. With clangd or lua-language-server on PATH they add their own "
                     "errors and completion.");
            ui::endSection();
        }
        return;
    }
    // Files changed outside the editor (VS Code, git): noticed here, never overwritten silently.
    for (CodeFile& f : c.files) {
        std::error_code ec;
        const auto now = fs::last_write_time(f.path, ec);
        std::error_code gone;
        f.gone = ec && !fs::exists(f.path, gone) && !gone;
        if (!ec && now != f.mtime) {
            f.mtime = now;
            // No unsaved edits here: read it again at once, as other editors do (the engine itself rewrites a prefab
            // after Ctrl+S, e.g. its collider following a new shape kind). Edits here: ask, never overwrite.
            std::string text, why;
            if (f.text == f.saved && readFile(f.path, text, why)) {
                if (text != f.text) {
                    // The text box keeps its own copy while it has the keyboard, and would write it back: it takes the
                    // new text in its callback instead (editCallback), the cursor where it was.
                    f.text = text;
                    f.diskText = true;
                    f.touched();
                    f.saved = f.text;
                    c.status = "Read " + fs::path(f.path).filename().string() + " again: it changed on disk.";
                }
            } else {
                f.changedOnDisk = true;
            }
        }
    }
    if (c.current < 0 || c.current >= int(c.files.size())) return;
    CodeFile& f = c.files[size_t(c.current)];
    if (f.gone) {
        ui::message(ui::Colour::Warn, "This file was deleted, or renamed outside the editor. The text is still here.");
        if (ui::button(tb::DeviceFloppy, "Write It Again", "Makes the file again under its old name, with this text.")) {
            f.gone = false;
            saveCode();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Close Tab", "Closes this tab. Its text is then gone too, unless you put the file back with Ctrl+Z.")) {
            if (f.server >= 0) c.servers[f.server].close(f.path);
            c.files.erase(c.files.begin() + c.current);
            c.current = std::min(c.current, int(c.files.size()) - 1);
            return;
        }
    } else if (f.changedOnDisk) {
        ui::message(ui::Colour::Warn, "This file changed on disk (another editor or git). Reload it, or keep the text here and save over it.");
        if (ui::button(tb::Refresh, "Reload", "Read the file from disk again. Unsaved edits here are lost.")) {
            std::string why;
            if (readFile(f.path, f.text, why)) {
                f.touched();
                f.saved = f.text;
            } else {
                c.status = why;
            }
            f.changedOnDisk = false;
        }
        gui::sameLine();
        if (ui::button(tb::X, "Keep mine", "Keep the text here; Ctrl+S writes it over the file.")) f.changedOnDisk = false;
    }

    if (f.markdown && f.mdRead) {
        // The page as read (the Read button in the tab bar): the whole width, no text box.
        gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 1.5f, fs));
        gui::beginChild("##codeReadPane", glm::vec2(0.0f, 0.0f), gui::ChildFlags::AlwaysUseWindowPadding);
        followPageLink(f.path, drawMarkdown(f.text, f.path));
        gui::endChild();
        gui::popStyleVar();
    } else {
    codeAiStrip(f.path, f.text, f.cursor, f.selFrom, f.selTo); // task 236: the AI's suggested edits and Ctrl+I / Ctrl+J
    const std::vector<aitools::Highlight> marks = aitools::highlights(f.path);
    const std::vector<Diagnostic> problems = fileProblems(c, f);
    const glm::vec2 avail = gui::contentRegionAvail();
    const bool both = (f.markdown || (f.json && !f.readOnly)) && f.preview;
    const float editW = both ? std::floor(avail.x * 0.5f) : avail.x;
    ensureLines(f);
    ui::pushFont(ui::font(ui::Font::Code));
    gui::pushFont(nullptr, gui::fontSize() * m_prefs.codeZoom); // the code's own zoom (G546)
    if (gui::isWindowHovered(gui::HoveredFlags::ChildWindows) && gui::keyCtrl() && gui::mouseWheel() != 0.0f)
        codeZoomBy(gui::mouseWheel() > 0.0f ? 0.1f : -0.1f);
    const float charW = gui::calcTextSize("M").x;
    int count = int(f.lineStart.size()); // counted again after the frame's typing (below)
    const float gutter = charW * float(std::to_string(count).size() + 3);
    const glm::vec2 top = gui::cursorScreenPos();
    // One text box that is always editable. ImGui draws its text see-through; the colours are drawn over it
    // from the highlighter, so they stay while typing. The line numbers sit in a gutter to its left.
    gui::setCursorScreenPos(glm::vec2(top.x + gutter, top.y));
    f.text.reserve(f.text.size() + 1);
    if (f.refocus) {
        gui::setKeyboardFocusHere();
        f.refocus = false;
    }
    gui::pushStyleColor(gui::StyleColor::Text, glm::vec4(0, 0, 0, 0));
    gui::pushStyleColor(gui::StyleColor::FrameBg, glm::vec4(0, 0, 0, 0));
    gui::pushStyleColor(gui::StyleColor::InputTextCursor, gui::toVec4(ui::colour(ui::Colour::Mist)));
    gui::pushStyleVar(gui::StyleVar::FrameBorderSize, 0.0f);
    gui::pushStyleVar(gui::StyleVar::FrameRounding, 0.0f);
    gui::pushStyleVar(gui::StyleVar::FramePadding, glm::vec2(fs * 0.3f, fs * 0.3f));
    gui::inputTextMultiline("##codeText", f.text, glm::vec2(editW - gutter, avail.y),
                            gui::InputTextFlags::CallbackAlways | gui::InputTextFlags::CallbackEdit | gui::InputTextFlags::AllowTabInput |
                                (f.readOnly ? gui::InputTextFlags::ReadOnly : 0),
                            editCallback, &f);
    if (!gui::isItemActive()) f.diskText = false; // not typing in it: it reads `text` when it gets the keyboard
    // The text field draws no words of its own (the highlighted lines are drawn over it) and its hover shows the word under
    // the mouse, so it is named for the mouse tests here (readability crawl b33: "a field has no words and no tooltip").
    uiprobe::noteName("The file's text");
    uiprobe::noteTip("The open file's text: click to place the cursor and type to change it. Ctrl+S saves it to the game's "
                     "folder; Ctrl+Space suggests a word; hold the mouse on a word to read what it does.");
    ui::hasTip();
    gui::popStyleVar(3);
    gui::popStyleColor(3);
    const bool textHovered = gui::isItemHovered(gui::HoveredFlags::ForTooltip);
    const bool textActive = gui::isItemActive();
    // The text's and the line numbers' right-click menu (b55 sweep: no Cut, Copy or Paste by right-click).
    const bool overGutter = gui::isMouseHoveringRect(glm::vec2(top.x, top.y), glm::vec2(top.x + gutter, top.y + avail.y)) &&
                            gui::isWindowHovered(gui::HoveredFlags::ChildWindows);
    if ((textHovered || overGutter) && gui::isMouseClicked(khy::MouseButton::Right)) gui::openPopup("codeMenu");
    codeTextMenu(f);
    ensureLines(f); // the frame's typing changed the lines
    // G49 (lessons click-through): Ctrl+A then Delete left `count` at the old line count, and drawing line 2 of an empty
    // text threw out of renderUi, so the editor page and the panels went and the text stayed unsaved.
    count = int(f.lineStart.size());
    size_t hoverAt = std::string::npos;
    glm::vec2 heldPos(-1.0f, -1.0f); // where the held tooltip's word is drawn
    glm::vec2 cursorPos(-1.0f, -1.0f); // under the typing cursor: the completion list goes there
    if (const gui::TextBox box = gui::textBox("##codeText"); box.found) {
        // The text box's child window holds the text, scrolled; ImGui draws its lines FontSize apart.
        const float lineH = gui::fontSize();
        if (f.jumpLine > 0) {
            gui::setTextBoxScrollY("##codeText", std::max(0.0f, float(f.jumpLine - 1) * lineH - box.size.y * 0.33f));
            f.jumpLine = 0;
        }
        const float scrollX = box.scroll.x;
        const glm::vec2 origin(box.pos.x + gui::style().framePadding.x - scrollX, box.pos.y + fs * 0.3f - box.scroll.y);
        const int first = std::clamp(int(box.scroll.y / lineH) - 1, 0, count);
        const int last = std::min(count, first + int(box.size.y / lineH) + 3);
        std::vector<int8_t> worst(size_t(count) + 1, -1); // the worst problem per line, for the gutter
        std::vector<const DiagnosticFix*> fixOn(size_t(count) + 1, nullptr); // a line's first fix: a lightbulb instead of the dot
        const bool fresh = f.checkedSeq == f.editSeq;
        for (const Diagnostic& d : problems) {
            const size_t l = size_t(std::clamp(d.range.line, 1, count));
            if (worst[l] < 0 || int(d.severity) < worst[l]) worst[l] = int8_t(d.severity);
            if (d.fix && fresh && !fixOn[l]) fixOn[l] = &*d.fix;
        }
        int fixLine = 0; // a lightbulb clicked: its line is fixed after the drawing
        int seenMark = 0; // an AI highlight clicked: the person has seen it, so it goes
        const DiagnosticFix* fixTip = nullptr;
        int cursorLine = 0, cursorCol = 0;
        const size_t cursor = std::min(size_t(std::max(f.cursor, 0)), f.text.size());
        code::lineColOf(f.text, cursor, cursorLine, cursorCol);
        gui::DrawList dl = gui::textBoxDrawList("##codeText");
        gui::DrawList page = gui::windowDrawList();
        dl.pushClipRect(box.clipMin, box.clipMax, true);
        page.pushClipRect(glm::vec2(top.x, box.pos.y), glm::vec2(top.x + gutter, box.pos.y + box.size.y), true);
        const glm::vec2 mouse = gui::mousePos();
        const uint32_t plain = ui::colour(ui::Colour::Mist);
        std::vector<code::Span> spans;
        for (int l = first; l < last; ++l) {
            const size_t b = f.lineStart[size_t(l)];
            const size_t e = l + 1 < count ? f.lineStart[size_t(l) + 1] - 1 : f.text.size();
            const std::string_view line = std::string_view(f.text).substr(b, e - b);
            const glm::vec2 at(origin.x, origin.y + float(l) * lineH);
            // Gutter: the number (brighter on the cursor's line) and a dot for the line's worst problem.
            const std::string num = std::to_string(l + 1);
            page.addText(glm::vec2(top.x + gutter - charW * 1.2f - gui::calcTextSize(num.c_str()).x, at.y),
                          ui::colour(l + 1 == cursorLine ? ui::Colour::Mist : ui::Colour::Muted, l + 1 == cursorLine ? 0.9f : 0.6f), num.c_str());
            if (const DiagnosticFix* fx = fixOn[size_t(l) + 1]) {
                const ui::Icon bulb = tb::Bulb;
                const glm::vec2 lo(top.x, at.y), hi(top.x + charW * 1.6f, at.y + lineH);
                const bool over = gui::isMouseHoveringRect(lo, hi) && gui::isWindowHovered(gui::HoveredFlags::ChildWindows);
                page.addText(ui::fontFor(bulb.set), lineH, glm::vec2(top.x + charW * 0.1f, at.y), ui::iconColour(ui::colour(over ? ui::Colour::Good : ui::Colour::Warn)), ui::utf8(bulb).s);
                if (over) {
                    fixTip = fx;
                    if (gui::isMouseClicked(khy::MouseButton::Left)) fixLine = l + 1;
                }
            } else if (worst[size_t(l) + 1] >= 0) {
                page.addCircleFilled(glm::vec2(top.x + charW * 0.7f, at.y + lineH * 0.5f), charW * 0.3f, severityColour(Severity(worst[size_t(l) + 1])));
            }
            // The AI's highlights (task 236): a band behind the lines it points at, pulsing while it is new, and its note.
            for (const aitools::Highlight& h : marks) {
                if (l + 1 < h.line || l + 1 > std::max(h.line, h.endLine)) continue;
                // New ones pulse so the eye finds them (and a timed one until it fades); then a steady band until the person
                // clicks it. A 3 s mark was gone before the assistant's answer could be read (task 236 mouse run).
                const double age = aitools::now() - h.made;
                const float pulse = (age < aitools::kPulseSeconds || h.until > 0.0) ? 0.5f + 0.5f * float(std::sin(aitools::now() * 6.0)) : 0.0f;
                if (textHovered && gui::isMouseClicked(khy::MouseButton::Left) && mouse.y >= at.y && mouse.y < at.y + lineH) seenMark = h.id;
                const float x0 = l + 1 == h.line ? at.x + xOf(line, size_t(std::max(h.col, 1) - 1), false) : at.x;
                const float x1 = l + 1 == h.endLine && h.endCol > 0 ? at.x + xOf(line, size_t(h.endCol), false) : box.clipMax.x;
                dl.addRectFilled(glm::vec2(x0, at.y), glm::vec2(std::max(x1, x0 + charW), at.y + lineH), ui::colour(ui::Colour::Neon, 0.18f + 0.22f * pulse));
                if (l + 1 == h.line && !h.note.empty()) {
                    const float nx = at.x + xOf(line, line.size(), false) + charW * 3.0f;
                    dl.addText(glm::vec2(nx, at.y), ui::colour(ui::Colour::Neon, 0.9f), ("<- " + h.note).c_str());
                }
            }
            // The text in colour, measured as the text box measures it (tabs are ImGui's tab glyph).
            code::State hs = f.lineState[size_t(l)];
            code::highlightLine(f.lang, line, hs, spans);
            float x = at.x;
            size_t pos = 0;
            auto draw = [&](size_t from, size_t to, uint32_t col) {
                if (to <= from) return;
                const char* s0 = line.data() + from;
                const char* s1 = line.data() + to;
                dl.addText(glm::vec2(x, at.y), col, s0, s1);
                x += gui::calcTextSize(s0, s1).x;
            };
            for (const code::Span& sp : spans) {
                draw(pos, sp.begin, plain);
                draw(sp.begin, sp.end, gui::toU32(tokColour(sp.tok)));
                pos = sp.end;
            }
            draw(pos, line.size(), plain);
            underline(dl, problems, l + 1, line, at, lineH + 1.0f, false);
            if (textHovered && mouse.y >= at.y && mouse.y < at.y + lineH && mouse.x >= at.x) hoverAt = b + colAt(line, mouse.x - at.x, false);
            if (c.heldHover >= b && c.heldHover <= e) heldPos = glm::vec2(at.x + xOf(line, c.heldHover - b, false), at.y + lineH + 2.0f);
            if (cursor >= b && cursor <= e) cursorPos = glm::vec2(at.x + xOf(line, cursor - b, false), at.y + lineH + 2.0f);
        }
        page.popClipRect();
        dl.popClipRect();
        if (fixTip) gui::setTooltip("%s (click; Ctrl+. on its line)", fixTip->title.c_str());
        // Ctrl+. fixes the cursor's line, as in VS Code.
        if (!fixLine && textActive && gui::keyCtrl() && gui::isKeyPressed(khy::Key::Period, false) && fixOn[size_t(std::clamp(cursorLine, 1, count))])
            fixLine = cursorLine;
        if (seenMark) aitools::clearHighlight(seenMark);
        if (fixLine) {
            std::string title;
            if (applyFix(c, f, fixLine, &title)) c.status = "Fixed: " + title;
        }
    }
    gui::popFont();
    gui::popFont(); // the zoom
    if (hoverAt != std::string::npos && hoverAt <= f.text.size()) codeTooltip(c, f, problems, hoverAt);
    else if (c.heldHover <= f.text.size()) codeTooltip(c, f, problems, c.heldHover, heldPos.x >= 0.0f ? &heldPos : nullptr);
    if (both) {
        gui::setCursorScreenPos(glm::vec2(top.x + editW, top.y));
        gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Plum));
        gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs, fs * 0.6f));
        gui::beginChild("##codePreviewPane", glm::vec2(avail.x - editW, avail.y), gui::ChildFlags::AlwaysUseWindowPadding);
        if (f.markdown) {
            followPageLink(f.path, drawMarkdown(f.text, f.path));
        } else {
            jf::Node root;
            std::string why;
            if (!jf::parse(f.text, root, &why)) ui::message(ui::Colour::Warn, ("The form waits for the text to be JSON again: " + why).c_str());
            else if (jsonGroup(f.text, root, 0)) f.touched();
        }
        gui::endChild();
        gui::popStyleVar();
        gui::popStyleColor();
    }

    // Completion: the words that could finish the name at the cursor, in a list under it while typing.
    if (f.lang != code::Lang::Plain && !f.markdown) {
        size_t start = 0;
        const size_t cursor = std::min(size_t(std::max(f.cursor, 0)), f.text.size());
        const auto words = code::complete(f.lang, f.text, cursor, start, 8);
        // The language server's words, asked for after each edit; they replace only the name after the last . or ::
        size_t nameStart = cursor;
        while (nameStart > 0 && (std::isalnum(static_cast<unsigned char>(f.text[nameStart - 1])) || f.text[nameStart - 1] == '_')) --nameStart;
        if (f.server >= 0) {
            lsp::Client& server = c.servers[f.server];
            if (f.askedSeq != f.editSeq && cursor > nameStart && gui::time() - f.editedAt > 0.15) {
                f.askedSeq = f.editSeq;
                int line = 0, col = 0;
                code::lineColOf(f.text, cursor, line, col);
                if (f.checkedSeq != f.editSeq) server.change(f.path, f.text); // the server must have this text before it is asked about it
                server.requestCompletion(f.path, line - 1, col - 1);
            }
            if (server.completionSeq() != f.seenCompletion) {
                f.seenCompletion = server.completionSeq();
                const std::string typed = f.text.substr(nameStart, cursor - nameStart);
                f.serverWords.clear();
                for (const std::string& w : server.completions())
                    if (w.size() > typed.size() && w.compare(0, typed.size(), typed) == 0) f.serverWords.push_back(w);
            }
            if (cursor == nameStart) f.serverWords.clear();
        }
        struct Pick {
            std::string word;
            size_t from;
        };
        std::vector<Pick> picks;
        for (size_t i = 0; i < f.serverWords.size() && picks.size() < 6; ++i) picks.push_back({ f.serverWords[i], nameStart });
        for (const std::string& w : words)
            if (picks.size() < 9 && std::find(f.serverWords.begin(), f.serverWords.end(), w) == f.serverWords.end()) picks.push_back({ w, start });
        if (textActive && gui::isKeyPressed(khy::Key::Escape, false)) f.completeHidden = f.editSeq;
        const bool typing = cursor > nameStart && f.editSeq > 1 && f.completeHidden != f.editSeq;
        if (!picks.empty() && typing && cursorPos.x >= 0.0f && (textActive || f.completeHovered)) {
            gui::setCursorScreenPos(cursorPos);
            gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Panel));
            gui::pushStyleColor(gui::StyleColor::Border, ui::colour(ui::Colour::Violet, 0.8f));
            gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 0.4f, fs * 0.3f));
            gui::beginChild("##codeComplete", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders | gui::ChildFlags::AutoResizeX | gui::ChildFlags::AutoResizeY,
                              gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoNav);
            f.completeHovered = gui::isWindowHovered();
            ui::pushFont(ui::font(ui::Font::Code));
            for (size_t i = 0; i < picks.size(); ++i) {
                gui::pushId(int(i));
                if (gui::selectable(picks[i].word.c_str(), i == 0)) {
                    f.text.replace(picks[i].from, cursor - picks[i].from, picks[i].word);
                    f.setCursor = int(picks[i].from + picks[i].word.size());
                    f.refocus = true;
                    f.touched();
                    f.completeHovered = false;
                }
                gui::popId();
            }
            gui::popFont();
            gui::textDisabled("Ctrl+Space: the first   Esc: hide");
            gui::endChild();
            gui::popStyleVar();
            gui::popStyleColor(2);
        } else {
            f.completeHovered = false;
        }
    }
    } // the text view

    if (c.askClose >= 0) {
        gui::openPopup("Unsaved changes##code");
        c.askClose = -2 - c.askClose; // popup is open: remember which tab (as -2 - index)
    }
    if (gui::beginPopupModal("Unsaved changes##code", nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        const int idx = -2 - c.askClose;
        const bool valid = idx >= 0 && idx < int(c.files.size());
        gui::textUnformatted(valid ? (fs::path(c.files[size_t(idx)].path).filename().string() + " has edits that are not saved.").c_str() : "");
        if (ui::button(tb::DeviceFloppy, "Save and close", "Write the file, then close its tab.") && valid) {
            c.current = idx;
            if (saveCode()) { // not saved: the tab stays, with what was typed, and the status line says why (R35)
                if (c.files[size_t(idx)].server >= 0) c.servers[c.files[size_t(idx)].server].close(c.files[size_t(idx)].path);
                c.files.erase(c.files.begin() + idx);
                c.current = std::min(c.current, int(c.files.size()) - 1);
            }
            c.askClose = -1;
            gui::closeCurrentPopup();
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Discard", "Close the tab and throw the edits away.") && valid) {
            if (c.files[size_t(idx)].server >= 0) c.servers[c.files[size_t(idx)].server].close(c.files[size_t(idx)].path);
            c.files.erase(c.files.begin() + idx);
            c.current = std::min(c.current, int(c.files.size()) - 1);
            c.askClose = -1;
            gui::closeCurrentPopup();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Keep editing", "Leave the tab open.")) {
            c.askClose = -1;
            gui::closeCurrentPopup();
        }
        gui::endPopup();
    }
}

} // namespace khy
