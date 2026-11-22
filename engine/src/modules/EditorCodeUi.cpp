// The Code tab (task 158-19): open the game's text files, edit them, save them. Lua, C++, JSON,
// YAML, RML/RCSS and Markdown. Markdown files also show a rendered preview beside the text,
// because each project keeps its design and idea notes as .md files (Kees, 2026-11-21).
//
// Colours and line numbers (kke/CodeSyntax.h), problems underlined as you type with their list under the
// text and in Problems (kke/CodeCheck.h: the Lua checker, JSON, YAML, RML and RCSS checks), hover tooltips
// from the engine's Lua and C++ API, completion (Ctrl+Space) from the engine's names and, when they are
// installed, clangd and lua-language-server over LSP (EditorLsp.h, task 52).
// Tabs, unsaved marks, Ctrl+S, revert, reload when the file changed on disk.
#include "kke/modules/EditorModule.h"
#include "kke/CodeCheck.h"
#include "kke/CodeSyntax.h"
#include "kke/modules/ScriptModule.h"

#include "EditorCode.h"
#include "EditorLsp.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#if KKE_ENABLE_LUA
#include "kke/LuaCheck.h"
#endif

namespace kke {

namespace fs = std::filesystem;
namespace nf = ui::icons::nf;

struct CodeFile {
    std::string path;
    std::string text; // what the editor holds (NUL terminated by std::string)
    std::string saved; // what is on disk as of the last read or write
    fs::file_time_type mtime{};
    bool markdown = false;
    code::Lang lang = code::Lang::Plain;
    bool edit = true;    // the plain text box (typing); off: the coloured read view with line numbers
    bool preview = true; // Markdown: the rendered side
    // The coloured view's cache: the state each line starts in, and where each line starts in `text`.
    bool viewValid = false;
    std::vector<code::State> lineState;
    std::vector<size_t> lineStart;
    int cursor = 0;      // where the typing cursor is (byte offset), as of the last frame
    int setCursor = -1;  // put it here next frame (after a completion)
    bool refocus = false;// give the text box the keyboard next frame
    bool changedOnDisk = false;
    std::string error;
    // Problems: the built-in checks, redone a moment after typing stops (editSeq counts edits).
    std::vector<Diagnostic> problems;
    uint64_t editSeq = 1, checkedSeq = 0;
    double editedAt = 0.0;
    int server = -1;          // which language server has this file (CodeState::servers), -1 none
    uint64_t askedSeq = 0;    // the edit the last completion request was for
    uint64_t seenCompletion = 0; // the server's completion answer already taken in
    std::vector<std::string> serverWords; // the language server's last completion (a member name: "box", not "physics.box")
    int jumpLine = 0;         // read view: scroll to this line next frame
    size_t hoverAt = std::string::npos; // the byte the tooltip is about, and the server's answer for it
    uint64_t hoverSeq = 0;
    bool dirty() const { return text != saved; }
    void touched() {
        ++editSeq;
        editedAt = ImGui::GetTime();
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

ImVec4 colourVec(ui::Colour c) { return ImGui::ColorConvertU32ToFloat4(ui::colour(c)); }

constexpr size_t kMaxBytes = 4u * 1024u * 1024u;

bool isMarkdown(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return e == ".md" || e == ".markdown";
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
int editCallback(ImGuiInputTextCallbackData* data) {
    auto* f = static_cast<CodeFile*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        f->text.resize(size_t(data->BufTextLen));
        data->Buf = f->text.data();
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit) {
        f->touched();
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
        if (f->setCursor >= 0) {
            data->CursorPos = data->SelectionStart = data->SelectionEnd = std::min(f->setCursor, data->BufTextLen);
            f->setCursor = -1;
        }
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            size_t start = 0;
            const auto own = code::complete(f->lang, std::string_view(data->Buf, size_t(data->BufTextLen)), size_t(data->CursorPos), start, 1);
            std::string word = own.empty() ? std::string() : own[0];
            if (!f->serverWords.empty()) { // the server's word replaces the name being typed only (after the last . or ::)
                word = f->serverWords[0];
                start = size_t(data->CursorPos);
                while (start > 0 && (std::isalnum(static_cast<unsigned char>(data->Buf[start - 1])) || data->Buf[start - 1] == '_')) --start;
            }
            if (!word.empty()) {
                data->DeleteChars(int(start), data->CursorPos - int(start));
                data->InsertChars(int(start), word.c_str());
                f->touched();
            }
        }
        f->cursor = data->CursorPos;
    }
    return 0;
}

// Bold and code marks are dropped for the preview (the text beside it still has them).
std::string plain(std::string s) {
    for (const char* mark : { "**", "__", "`" })
        for (size_t at; (at = s.find(mark)) != std::string::npos;) s.erase(at, std::strlen(mark));
    return s;
}

ImVec4 tokColour(code::Tok t) {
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
    default: return ImGui::GetStyleColorVec4(ImGuiCol_Text);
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


ImU32 severityColour(Severity s) {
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
void squiggle(ImDrawList* dl, float x0, float x1, float y, Severity sev) {
    const ImU32 col = severityColour(sev);
    if (sev == Severity::Hint) {
        dl->AddLine(ImVec2(x0, y), ImVec2(std::max(x1, x0 + 4.0f), y), col, 1.0f);
        return;
    }
    x1 = std::max(x1, x0 + 6.0f);
    const float step = 2.5f;
    ImVec2 pts[256];
    int n = 0;
    for (float x = x0; x < x1 && n < 256; x += step, ++n) pts[n] = ImVec2(x, y + ((n & 1) ? -1.5f : 1.0f));
    dl->AddPolyline(pts, n, col, 1.2f);
}

// Where byte `col0` (0-based) of `line` is drawn, from the line's left edge. Tabs: the read view turns them
// into four spaces; the text box draws ImGui's tab glyph. Both measure through CalcTextSize, as they draw.
float xOf(std::string_view line, size_t col0, bool tabsAsSpaces) {
    col0 = std::min(col0, line.size());
    if (tabsAsSpaces) {
        const std::string seg = tabsToSpaces(line.substr(0, col0));
        return ImGui::CalcTextSize(seg.c_str(), seg.c_str() + seg.size()).x;
    }
    return ImGui::CalcTextSize(line.data(), line.data() + col0).x;
}

// The byte under x (from the line's left edge), the inverse of xOf.
size_t colAt(std::string_view line, float x, bool tabsAsSpaces) {
    float at = 0.0f;
    for (size_t i = 0; i < line.size(); ++i) {
        const float w = tabsAsSpaces && line[i] == '\t' ? ImGui::CalcTextSize("    ").x : ImGui::CalcTextSize(line.data() + i, line.data() + i + 1).x;
        if (x < at + w) return i;
        at += w;
    }
    return line.size();
}

// The problems' underlines for one drawn line (1-based `lineNo`) whose text starts at `origin`.
void underline(ImDrawList* dl, const std::vector<Diagnostic>& problems, int lineNo, std::string_view line, ImVec2 origin, float lineH, bool tabsAsSpaces) {
    for (const Diagnostic& d : problems) {
        if (lineNo < d.range.line || lineNo > std::max(d.range.line, d.range.endLine)) continue;
        const size_t b = lineNo == d.range.line ? size_t(std::max(d.range.col, 1) - 1) : 0;
        size_t e = lineNo == d.range.endLine || d.range.endLine < d.range.line ? size_t(std::max(d.range.endCol, d.range.col)) : line.size();
        if (d.range.line == 0) e = line.size(); // a whole-file problem
        if (e <= b) e = std::min(line.size(), b + 1);
        float x0 = origin.x + xOf(line, b, tabsAsSpaces), x1 = origin.x + xOf(line, e, tabsAsSpaces);
        if (b >= line.size()) x1 = x0 + ImGui::CalcTextSize("M").x; // past the end: under the line's end
        squiggle(dl, x0, x1, origin.y + lineH - 1.5f, d.severity);
    }
}

// The tooltip for a byte of a file: its problems, then what the API index (or the language server) says about the word.
void codeTooltip(CodeState& c, CodeFile& f, const std::vector<Diagnostic>& problems, size_t at, const ImVec2* below = nullptr) {
    int line = 0, col = 0;
    code::lineColOf(f.text, at, line, col);
    std::string api = code::hover(f.lang, f.text, at);
    // Ask the language server too (C++ especially: clangd knows the game's own code), once per spot.
    lsp::Client* server = f.server >= 0 && c.servers[f.server].running() ? &c.servers[f.server] : nullptr;
    if (server && f.hoverAt != at) {
        f.hoverAt = at;
        f.hoverSeq = server->hoverSeq();
        server->requestHover(f.path, line - 1, col - 1);
    }
    if (server && server->hoverSeq() > f.hoverSeq && !server->hover().empty() && api.empty()) api = server->hover();
    bool any = false;
    for (const Diagnostic& d : problems)
        if (line >= d.range.line && line <= std::max(d.range.line, d.range.endLine) &&
            (line != d.range.line || col >= d.range.col) && (line != d.range.endLine || col <= std::max(d.range.endCol, d.range.col) + 1))
            any = true;
    if (!any && api.empty()) return;
    if (below) ImGui::SetNextWindowPos(*below); // a held tooltip (code.hover) sits under its word, not at the mouse
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36.0f);
    for (const Diagnostic& d : problems) {
        if (!(line >= d.range.line && line <= std::max(d.range.line, d.range.endLine) && (line != d.range.line || col >= d.range.col) &&
              (line != d.range.endLine || col <= std::max(d.range.endCol, d.range.col) + 1)))
            continue;
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(severityColour(d.severity)), "%s %s", severityWord(d.severity), d.code.c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted(d.message.c_str());
        if (!d.tip.empty()) ImGui::TextDisabled("%s", d.tip.c_str());
        if (d.fix) ImGui::TextColored(colourVec(ui::Colour::Good), "Fix: %s", d.fix->title.c_str());
    }
    if (any && !api.empty()) ImGui::Separator();
    if (!api.empty()) {
        ui::pushFont(ui::font(ui::Font::Code));
        ImGui::TextUnformatted(api.c_str());
        ImGui::PopFont();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// The file as coloured text with line numbers: only the visible lines are drawn. `hoverAt` is set to the byte
// under the mouse (npos when it is not over the text).
void drawCodeView(CodeFile& f, const std::vector<Diagnostic>& problems, ImVec2 size, size_t& hoverAt, size_t want, ImVec2& wantPos) {
    hoverAt = std::string::npos;
    if (!f.viewValid) {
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
    ui::pushFont(ui::font(ui::Font::Code));
    ImGui::BeginChild("##codeView", size, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    const float lineH = ImGui::GetTextLineHeight() + 2.0f;
    const float charW = ImGui::CalcTextSize("M").x;
    const int count = int(f.lineStart.size());
    const float gutter = charW * float(std::to_string(count).size() + 2);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (f.jumpLine > 0) {
        ImGui::SetScrollY(std::max(0.0f, float(f.jumpLine - 1) * lineH - ImGui::GetWindowHeight() * 0.33f));
        f.jumpLine = 0;
    }
    // The worst problem per line, for the gutter mark.
    std::vector<int8_t> worst(size_t(count) + 1, -1);
    for (const Diagnostic& d : problems) {
        const size_t l = size_t(std::clamp(d.range.line, 1, count));
        if (worst[l] < 0 || int(d.severity) < worst[l]) worst[l] = int8_t(d.severity);
    }
    const bool hovered = ImGui::IsWindowHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    ImGuiListClipper clip;
    clip.Begin(count, lineH);
    std::vector<code::Span> spans;
    float widest = 0.0f;
    while (clip.Step()) {
        for (int l = clip.DisplayStart; l < clip.DisplayEnd; ++l) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const std::string num = std::to_string(l + 1);
            dl->AddText(ImVec2(at.x + gutter - charW * 1.5f - ImGui::CalcTextSize(num.c_str()).x, at.y), ui::colour(ui::Colour::Muted, 0.7f), num.c_str());
            if (worst[size_t(l) + 1] >= 0) dl->AddCircleFilled(ImVec2(at.x + charW * 0.45f, at.y + lineH * 0.5f), charW * 0.3f, severityColour(Severity(worst[size_t(l) + 1])));
            const size_t b = f.lineStart[size_t(l)];
            const size_t e = l + 1 < count ? f.lineStart[size_t(l) + 1] - 1 : f.text.size();
            const std::string_view line = std::string_view(f.text).substr(b, e - b);
            code::State st = f.lineState[size_t(l)];
            code::highlightLine(f.lang, line, st, spans);
            float x = at.x + gutter;
            size_t pos = 0;
            auto draw = [&](size_t from, size_t to, const ImVec4& col) {
                if (to <= from) return;
                const std::string seg = tabsToSpaces(line.substr(from, to - from));
                dl->AddText(ImVec2(x, at.y), ImGui::ColorConvertFloat4ToU32(col), seg.c_str());
                x += charW * float(seg.size());
            };
            const ImVec4 plain = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            for (const code::Span& sp : spans) {
                draw(pos, sp.begin, plain);
                draw(sp.begin, sp.end, tokColour(sp.tok));
                pos = sp.end;
            }
            draw(pos, line.size(), plain);
            underline(dl, problems, l + 1, line, ImVec2(at.x + gutter, at.y), lineH, true);
            if (hovered && mouse.y >= at.y && mouse.y < at.y + lineH && mouse.x >= at.x + gutter)
                hoverAt = b + colAt(line, mouse.x - at.x - gutter, true);
            if (want >= b && want <= e) wantPos = ImVec2(at.x + gutter + xOf(line, want - b, true), at.y + lineH + 2.0f);
            widest = std::max(widest, x - at.x);
            ImGui::Dummy(ImVec2(0.0f, lineH));
        }
    }
    ImGui::SetCursorPosX(std::max(widest, 0.0f));
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
    ImGui::EndChild();
    ImGui::PopFont();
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
    if (!ImGui::BeginTable(("##mdtable" + std::to_string(tableId++ % 64)).c_str(), int(columns),
                           ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    for (size_t r = 0; r < rows.size(); ++r) {
        const auto c = cells(rows[r]);
        if (isRule(c)) continue;
        ImGui::TableNextRow(r == 0 ? ImGuiTableRowFlags_Headers : 0);
        for (size_t k = 0; k < columns; ++k) {
            ImGui::TableSetColumnIndex(int(k));
            ImGui::TextUnformatted(plain(k < c.size() ? c[k] : "").c_str());
        }
    }
    ImGui::EndTable();
}

// A small Markdown reader for the preview: headings, bullets, numbered lines, quotes, code fences,
// rules and tables (shown as text). Lines of one paragraph are joined, as Markdown does.
void drawMarkdown(const std::string& text) {
    const float fs = ImGui::GetFontSize();
    std::istringstream in(text);
    std::string line, para;
    std::vector<std::string> table;
    bool fence = false;
    // What `para` is: a bullet or sub-bullet keeps taking the lines wrapped under it, as Markdown does.
    enum class Block { Para, Bullet, Sub } block = Block::Para;
    ImGui::PushTextWrapPos(0.0f);
    auto flush = [&] {
        if (!para.empty()) {
            if (block == Block::Sub) ImGui::Indent(fs * 1.2f);
            if (block != Block::Para) ImGui::Bullet();
            ImGui::TextUnformatted(plain(para).c_str());
            if (block == Block::Sub) ImGui::Unindent(fs * 1.2f);
        }
        para.clear();
        block = Block::Para;
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!table.empty() && (line.empty() || line[0] != '|')) {
            drawTable(table);
            table.clear();
        }
        if (line.rfind("```", 0) == 0) {
            flush();
            fence = !fence;
            continue;
        }
        if (fence) {
            ui::pushFont(ui::font(ui::Font::Code));
            ImGui::TextColored(colourVec(ui::Colour::Mist), "  %s", line.c_str());
            ImGui::PopFont();
            continue;
        }
        size_t h = 0;
        while (h < line.size() && line[h] == '#') ++h;
        const bool bullet = line.rfind("- ", 0) == 0 || line.rfind("* ", 0) == 0;
        const bool sub = line.rfind("  - ", 0) == 0 || line.rfind("  * ", 0) == 0;
        if (h > 0 && h <= 6 && h < line.size() && line[h] == ' ') {
            flush();
            ImGui::Dummy(ImVec2(0, fs * 0.3f));
            ui::pushFont(ui::font(ui::Font::Heading));
            ImGui::TextColored(colourVec(h <= 2 ? ui::Colour::Cyan : ui::Colour::Periwinkle), "%s", plain(line.substr(h + 1)).c_str());
            ImGui::PopFont();
            if (h <= 2) ImGui::Separator();
        } else if (bullet) {
            flush();
            block = Block::Bullet;
            para = line.substr(2);
        } else if (sub) {
            flush();
            block = Block::Sub;
            para = line.substr(4);
        } else if (line.rfind("> ", 0) == 0) {
            flush();
            ImGui::Indent(fs * 0.8f);
            ImGui::TextColored(colourVec(ui::Colour::Muted), "%s", plain(line.substr(2)).c_str());
            ImGui::Unindent(fs * 0.8f);
        } else if (line == "---" || line == "***") {
            flush();
            ImGui::Separator();
        } else if (!line.empty() && line[0] == '|') {
            flush();
            // A table row: collected until the table ends, then drawn as a grid (drawTable).
            table.push_back(line);
            continue;
        } else if (line.empty()) {
            flush();
            ImGui::Dummy(ImVec2(0, fs * 0.4f));
        } else {
            // Joined with one space: the source's own indent and trailing blanks are not part of the text.
            const size_t first = line.find_first_not_of(" \t");
            const size_t last = line.find_last_not_of(" \t");
            if (!para.empty()) para += ' ';
            para += line.substr(first, last - first + 1);
        }
    }
    flush();
    if (!table.empty()) drawTable(table);
    ImGui::PopTextWrapPos();
}

} // namespace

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

// The folder a language server works in: the nearest one up from the file with a compile_commands.json
// (C++, also in build/) or a .luarc.json / game.json (Lua); else the game's folder, else the file's own.
std::string serverRoot(const std::string& file, int server, const std::string& gameFolder, std::string& compileDir) {
    std::error_code ec;
    fs::path dir = fs::absolute(file, ec).parent_path();
    for (fs::path d = dir; !d.empty(); d = d.parent_path()) {
        if (server == 0) {
            if (fs::exists(d / "compile_commands.json", ec)) { compileDir = d.string(); return d.string(); }
            if (fs::exists(d / "build" / "compile_commands.json", ec)) { compileDir = (d / "build").string(); return d.string(); }
        } else if (fs::exists(d / ".luarc.json", ec) || fs::exists(d / "game.json", ec)) {
            return d.string();
        }
        if (d == d.parent_path()) break;
    }
    return gameFolder.empty() ? dir.string() : gameFolder;
}

void attachServer(CodeState& c, CodeFile& f, const std::string& gameFolder) {
    const int which = f.lang == code::Lang::Cpp ? 0 : f.lang == code::Lang::Lua ? 1 : -1;
    if (which < 0) return;
    if (const char* off = std::getenv("KKE_LSP"); off && *off == '0') return;
    lsp::Client& s = c.servers[which];
    if (!s.running() && !c.tried[which]) {
        c.tried[which] = true;
        std::string compileDir;
        const std::string root = serverRoot(f.path, which, gameFolder, compileDir);
        if (which == 0) {
            std::vector<std::string> args = { "--header-insertion=never", "--log=error" };
            if (!compileDir.empty()) args.push_back("--compile-commands-dir=" + compileDir);
            s.start("clangd", lsp::findProgram("clangd", "KKE_CLANGD"), args, root);
        } else {
            s.start("lua-language-server", lsp::findProgram("lua-language-server", "KKE_LUA_LS"), {}, root);
        }
        log::get("Editor")->info("Code: {}", s.status());
    }
    if (!s.running()) return;
    f.server = which;
    s.open(f.path, which == 0 ? "cpp" : "lua", f.text);
}

} // namespace

void codeTick(CodeState& c, const std::string& gameFolder) {
    const double now = ImGui::GetTime();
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
#if KKE_ENABLE_LUA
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
        f.refocus = f.edit;
    }
}


bool codeRun(CodeState& c, const std::string& step, const std::string& arg, const std::function<bool(const std::string&)>& open) {
    if (step == "open") return open(arg);
    if (c.current < 0 || c.current >= int(c.files.size())) return false;
    CodeFile& f = c.files[size_t(c.current)];
    auto lineCol = [&](int& line, int& col) {
        line = std::atoi(arg.c_str());
        const size_t colon = arg.find(':');
        col = colon == std::string::npos ? 1 : std::atoi(arg.c_str() + colon + 1);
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
        const size_t at = std::min(size_t(std::max(f.cursor, 0)), f.text.size());
        f.text.insert(at, text);
        f.cursor = f.setCursor = int(at + text.size());
        f.edit = true;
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
    if (step == "edit") {
        f.edit = arg != "0";
        return true;
    }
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
        f.text.replace(start, cursor - start, words[0]);
        f.cursor = f.setCursor = int(start + words[0].size());
        f.touched();
        return true;
    }
    if (step == "save") {
        std::ofstream out(f.path, std::ios::binary | std::ios::trunc);
        out << f.text;
        f.saved = f.text;
        std::error_code ec;
        f.mtime = fs::last_write_time(f.path, ec);
        return bool(out);
    }
    return false;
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

bool EditorModule::openCode(const std::string& path, std::string* error) {
    CodeState& c = code();
    std::string why;
    for (size_t i = 0; i < c.files.size(); ++i)
        if (c.files[i].path == path) {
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
    f.lang = code::langForPath(path);
    f.edit = f.lang == code::Lang::Plain || f.markdown; // code opens as the coloured read view; Edit switches to typing
    c.files.push_back(std::move(f));
    c.current = c.pendingFocus = int(c.files.size()) - 1;
    c.status.clear();
    m_tab = Tab::Code;
    return true;
}

bool EditorModule::saveCode(std::string* message) {
    CodeState& c = code();
    if (c.current < 0 || c.current >= int(c.files.size())) return false;
    CodeFile& f = c.files[size_t(c.current)];
    std::ofstream out(f.path, std::ios::binary | std::ios::trunc);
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
    if (message) *message = c.status;
    return true;
}

bool EditorModule::codeDirty() const {
    if (!m_code) return false;
    for (const CodeFile& f : m_code->files)
        if (f.dirty()) return true;
    return false;
}

void EditorModule::codePage() {
    CodeState& c = code();
    const float fs = ImGui::GetFontSize();
    {
        auto* scripts = m_app->getModule<ScriptModule>();
        codeTick(c, scripts ? scripts->gameFolder() : std::string());
    }
    if (c.files.empty()) {
        ui::heading(nf::CodCode, "Code editor");
        ImGui::PushTextWrapPos(fs * 44.0f);
        ImGui::TextUnformatted("Open a file from the Files view (the folder icon on the left): double-click it. Lua, C++, JSON, YAML, RML and Markdown open here; "
                               "Markdown files also show a preview beside the text.");
        ImGui::Dummy(ImVec2(0, fs * 0.5f));
        ImGui::TextDisabled("Problems are underlined as you type (hover one to read it), Ctrl+Space finishes a word, hovering an engine function shows its docs. "
                            "With clangd or lua-language-server on PATH they add their own errors and completion.");
        ImGui::PopTextWrapPos();
        if (!c.status.empty()) ImGui::TextColored(colourVec(ui::Colour::Bad), "%s", c.status.c_str());
        return;
    }
    // Files changed outside the editor (VS Code, git): noticed here, never overwritten silently.
    for (CodeFile& f : c.files) {
        std::error_code ec;
        const auto now = fs::last_write_time(f.path, ec);
        if (!ec && now != f.mtime) {
            f.changedOnDisk = true;
            f.mtime = now;
        }
    }

    if (ImGui::BeginTabBar("##codeTabs", ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_Reorderable)) {
        for (int i = 0; i < int(c.files.size()); ++i) {
            CodeFile& f = c.files[size_t(i)];
            bool open = true;
            const std::string label = fs::path(f.path).filename().string() + (f.dirty() ? " *" : "") + "###code" + std::to_string(i);
            ImGuiTabItemFlags flags = f.dirty() ? ImGuiTabItemFlags_UnsavedDocument : 0;
            if (c.pendingFocus == i) flags |= ImGuiTabItemFlags_SetSelected;
            if (ImGui::BeginTabItem(label.c_str(), &open, flags)) {
                c.current = i;
                ImGui::EndTabItem();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", f.path.c_str());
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
        ImGui::EndTabBar();
    }
    c.pendingFocus = -1;
    if (c.current < 0 || c.current >= int(c.files.size())) return;
    CodeFile& f = c.files[size_t(c.current)];

    if (ui::iconButton(nf::CodSave, "##codeSave", "Save", "Write the text to its file.", "Ctrl+S")) saveCode();
    ImGui::SameLine();
    ImGui::BeginDisabled(!f.dirty());
    if (ui::iconButton(nf::CodDiscard, "##codeRevert", "Revert", "Throw away the edits and show the file as last saved.")) { f.text = f.saved; f.touched(); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::iconButton(nf::CodRefresh, "##codeReload", "Reload", "Read the file from disk again (after VS Code or git changed it). Unsaved edits are lost.")) {
        std::string why;
        if (readFile(f.path, f.text, why)) {
            f.touched();
            f.saved = f.text;
            f.changedOnDisk = false;
        } else {
            c.status = why;
        }
    }
    if (f.lang != code::Lang::Plain) {
        ImGui::SameLine();
        ui::toggle(nf::CodEdit, "##codeEdit", &f.edit, "Edit", "Type in the file. Off: the file in colour, with line numbers.");
    }
    if (f.markdown) {
        ImGui::SameLine();
        ui::toggle(nf::CodPreview, "##codePreview", &f.preview, "Markdown preview", "Show the rendered Markdown beside the text.");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", f.path.c_str());
    if (f.changedOnDisk)
        ImGui::TextColored(colourVec(ui::Colour::Warn), "This file changed on disk. Reload to see the new text (your edits here stay until you do).");
    if (!c.status.empty()) ImGui::TextColored(colourVec(ui::Colour::Good), "%s", c.status.c_str());

    const std::vector<Diagnostic> problems = fileProblems(c, f);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const bool both = f.markdown && f.preview;
    const float editW = both ? avail.x * 0.5f - 4.0f : avail.x;
    // Room under the text: the completion row, this file's problems (up to 4 rows) and the status line.
    const int problemRows = std::min<int>(int(problems.size()), 4);
    const float below = fs * (f.edit ? 2.8f : 1.4f) + (problems.empty() ? 0.0f : ImGui::GetFrameHeightWithSpacing() * float(problemRows + 1));
    size_t hoverAt = std::string::npos;
    ImVec2 heldPos(-1.0f, -1.0f); // where the held tooltip's word is drawn
    if (f.edit) {
        f.viewValid = false; // the text may change under the cursor
        ui::pushFont(ui::font(ui::Font::Code));
        f.text.reserve(f.text.size() + 1);
        if (f.refocus) {
            ImGui::SetKeyboardFocusHere();
            f.refocus = false;
        }
        const ImGuiID textId = ImGui::GetID("##codeText");
        ImGui::InputTextMultiline("##codeText", f.text.data(), f.text.capacity() + 1, ImVec2(editW, avail.y - below),
                                  ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_CallbackEdit |
                                      ImGuiInputTextFlags_AllowTabInput,
                                  editCallback, &f);
        const bool textHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
        // Underlines over the text box: its child window holds the text, scrolled; ImGui draws lines FontSize apart.
        char childName[256];
        std::snprintf(childName, sizeof childName, "%s/%s_%08X", ImGui::GetCurrentWindow()->Name, "##codeText", textId);
        if (ImGuiWindow* box = ImGui::FindWindowByName(childName); box && (!problems.empty() || textHovered || c.heldHover != std::string::npos)) {
            const ImGuiInputTextState* st = ImGui::GetInputTextState(textId);
            const float scrollX = st ? st->Scroll.x : 0.0f;
            const ImVec2 origin(box->Pos.x + ImGui::GetStyle().FramePadding.x - scrollX, box->Pos.y + ImGui::GetStyle().FramePadding.y - box->Scroll.y);
            const float lineH = ImGui::GetFontSize();
            const int first = std::max(0, int(box->Scroll.y / lineH) - 1);
            const int last = first + int(box->Size.y / lineH) + 2;
            box->DrawList->PushClipRect(box->InnerClipRect.Min, box->InnerClipRect.Max, true);
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            size_t lineBegin = 0;
            for (int l = 0; lineBegin <= f.text.size() && l <= last; ++l) {
                size_t lineEnd = f.text.find('\n', lineBegin);
                if (lineEnd == std::string::npos) lineEnd = f.text.size();
                if (l >= first) {
                    const std::string_view line = std::string_view(f.text).substr(lineBegin, lineEnd - lineBegin);
                    const ImVec2 at(origin.x, origin.y + float(l) * lineH);
                    underline(box->DrawList, problems, l + 1, line, at, lineH + 1.0f, false);
                    if (textHovered && mouse.y >= at.y && mouse.y < at.y + lineH) hoverAt = lineBegin + colAt(line, mouse.x - at.x, false);
                    if (c.heldHover >= lineBegin && c.heldHover <= lineEnd) heldPos = ImVec2(at.x + xOf(line, c.heldHover - lineBegin, false), at.y + lineH + 2.0f);
                }
                lineBegin = lineEnd + 1;
            }
            box->DrawList->PopClipRect();
        }
        ImGui::PopFont();
    } else {
        drawCodeView(f, problems, ImVec2(editW, avail.y - below), hoverAt, c.heldHover, heldPos);
    }
    if (hoverAt != std::string::npos && hoverAt <= f.text.size()) codeTooltip(c, f, problems, hoverAt);
    else if (c.heldHover <= f.text.size()) codeTooltip(c, f, problems, c.heldHover, heldPos.x >= 0.0f ? &heldPos : nullptr);
    if (hoverAt == std::string::npos) ui::tip("The file's text. Tab inserts a tab, Ctrl+S saves, Ctrl+Z undoes, Ctrl+Space finishes the word.");
    if (both) {
        ImGui::SameLine();
        ImGui::BeginChild("##codePreviewPane", ImVec2(0, avail.y - below), ImGuiChildFlags_Borders);
        drawMarkdown(f.text);
        ImGui::EndChild();
    }
    if (f.edit && f.lang != code::Lang::Plain) {
        // Words that could finish what is being typed: click one (or Ctrl+Space for the first).
        size_t start = 0;
        const size_t cursor = std::min(size_t(std::max(0, f.cursor)), f.text.size());
        const auto words = code::complete(f.lang, f.text, cursor, start, 8);
        // The language server's words, asked for after each edit; they replace only the name after the last . or ::
        size_t nameStart = cursor;
        while (nameStart > 0 && (std::isalnum(static_cast<unsigned char>(f.text[nameStart - 1])) || f.text[nameStart - 1] == '_')) --nameStart;
        if (f.server >= 0) {
            lsp::Client& server = c.servers[f.server];
            if (f.askedSeq != f.editSeq && cursor > nameStart && ImGui::GetTime() - f.editedAt > 0.15) {
                f.askedSeq = f.editSeq;
                int line = 0, col = 0;
                code::lineColOf(f.text, cursor, line, col);
                if (f.checkedSeq != f.editSeq) { // the server must have this text before it is asked about it
                    server.change(f.path, f.text);
                }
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
        ImGui::TextDisabled("Complete:");
        int shown = 0;
        auto pick = [&](const std::string& w, size_t from, int i) {
            ImGui::SameLine();
            if (ImGui::SmallButton((w + "##c" + std::to_string(i)).c_str())) {
                f.text.replace(from, cursor - from, w);
                f.setCursor = int(from + w.size());
                f.refocus = true;
                f.touched();
            }
            ui::explain(w.c_str(), shown == 0 ? "Click to put this word in, or press Ctrl+Space." : "Click to put this word in place of the one being typed.");
            ++shown;
        };
        for (size_t i = 0; i < f.serverWords.size() && i < 6; ++i) pick(f.serverWords[i], nameStart, int(i));
        for (size_t i = 0; i < words.size() && shown < 10; ++i)
            if (std::find(f.serverWords.begin(), f.serverWords.end(), words[i]) == f.serverWords.end()) pick(words[i], start, 100 + int(i));
        if (shown == 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("(type two letters)");
        }
    }
    if (!problems.empty()) {
        // This file's problems, worst first: click one to go to it (the Problems panel lists every file's).
        const DiagnosticCounts n = countDiagnostics(problems);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(severityColour(n.errors ? Severity::Error : n.warnings ? Severity::Warning : Severity::Info)),
                           "%d error%s, %d warning%s%s", n.errors, n.errors == 1 ? "" : "s", n.warnings, n.warnings == 1 ? "" : "s",
                           n.infos + n.hints ? (", " + std::to_string(n.infos + n.hints) + " more").c_str() : "");
        std::vector<const Diagnostic*> order;
        for (const Diagnostic& d : problems) order.push_back(&d);
        std::stable_sort(order.begin(), order.end(), [](const Diagnostic* a, const Diagnostic* b) { return a->severity < b->severity; });
        ui::pushFont(ui::font(ui::Font::Code));
        for (int i = 0; i < problemRows; ++i) {
            const Diagnostic& d = *order[size_t(i)];
            ImGui::PushID(i);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(severityColour(d.severity)), "%s", severityWord(d.severity));
            ImGui::SameLine();
            const std::string row = std::to_string(d.range.line) + ":" + std::to_string(d.range.col) + "  " + d.message + "  [" + d.source + (d.code.empty() ? "" : " " + d.code) + "]";
            if (ImGui::Selectable(row.c_str(), false)) codeGoTo(c, f.path, d.range.line, d.range.col);
            ui::explain(d.message.c_str(), d.tip.empty() ? "Click to go to this line." : (d.tip + " Click to go to this line.").c_str());
            ImGui::PopID();
        }
        ImGui::PopFont();
    }
    int lines = 1;
    for (char ch : f.text)
        if (ch == '\n') ++lines;
    const std::string servers = codeServersStatus(c);
    ImGui::TextDisabled("%s, %d lines, %zu bytes%s%s%s", code::langName(f.lang), lines, f.text.size(), f.dirty() ? ", not saved" : "",
                        servers.empty() ? "" : ". ", servers.c_str());

    if (c.askClose >= 0) {
        ImGui::OpenPopup("Unsaved changes##code");
        c.askClose = -2 - c.askClose; // popup is open: remember which tab (as -2 - index)
    }
    if (ImGui::BeginPopupModal("Unsaved changes##code", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const int idx = -2 - c.askClose;
        const bool valid = idx >= 0 && idx < int(c.files.size());
        ImGui::TextUnformatted(valid ? (fs::path(c.files[size_t(idx)].path).filename().string() + " has edits that are not saved.").c_str() : "");
        if (ui::button(nf::CodSave, "Save and close", "Write the file, then close its tab.") && valid) {
            c.current = idx;
            saveCode();
            if (c.files[size_t(idx)].server >= 0) c.servers[c.files[size_t(idx)].server].close(c.files[size_t(idx)].path);
            c.files.erase(c.files.begin() + idx);
            c.current = std::min(c.current, int(c.files.size()) - 1);
            c.askClose = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::button(nf::CodTrash, "Discard", "Close the tab and throw the edits away.") && valid) {
            if (c.files[size_t(idx)].server >= 0) c.servers[c.files[size_t(idx)].server].close(c.files[size_t(idx)].path);
            c.files.erase(c.files.begin() + idx);
            c.current = std::min(c.current, int(c.files.size()) - 1);
            c.askClose = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::button(nf::CodClose, "Keep editing", "Leave the tab open.")) {
            c.askClose = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace kke
