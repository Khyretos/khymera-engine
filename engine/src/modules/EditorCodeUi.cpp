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
#include "kke/Steps.h"
#include "kke/Parse.h"
#include "kke/CodeCheck.h"
#include "kke/CodeSyntax.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/UiModule.h"

#include "EditorCode.h"
#include "EditorLsp.h"
#include "../ProjectList.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <nlohmann/json.hpp>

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
    int jumpLine = 0;         // scroll to this line next frame
    uint64_t completeHidden = 0; // Escape hid the completion list for this edit
    bool completeHovered = false; // the mouse was over the completion list last frame (it stays while clicked)
    size_t hoverAt = std::string::npos; // the byte the tooltip is about, and the server's answer for it
    uint64_t hoverSeq = 0;
    bool hoverEarly = false; // asked before the server had settled (its answer may be empty): asked again once it has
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
    for (const float x : kke::stepsBelow<float>(x0, x1, step)) {
        if (n >= 256) break;
        pts[n] = ImVec2(x, y + ((n & 1) ? -1.5f : 1.0f));
        ++n;
    }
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
    const std::string head(line.substr(0, col0));
    return ImGui::CalcTextSize(head.c_str(), head.c_str() + head.size()).x;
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
    if (below) ImGui::SetNextWindowPos(*below); // a held tooltip (code.hover) sits under its word, not at the mouse
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ui::colour(ui::Colour::Panel)); // solid: the code under it must not show through
    ImGui::BeginTooltip();
    ImGui::PopStyleColor();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36.0f);
    for (const Diagnostic& d : problems) {
        if (!(line >= d.range.line && line <= std::max(d.range.line, d.range.endLine) && (line != d.range.line || col >= d.range.col) &&
              (line != d.range.endLine || col <= std::max(d.range.endCol, d.range.col) + 1)))
            continue;
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(severityColour(d.severity)), "%s %s", severityWord(d.severity), d.code.c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted(d.message.c_str());
        if (!d.tip.empty()) ImGui::TextDisabled("%s", d.tip.c_str());
        if (d.fix) ImGui::TextColored(colourVec(ui::Colour::Good), "Fix: %s (the lightbulb, or Ctrl+.)", d.fix->title.c_str());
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

// The folder a language server works in: the nearest one up from the file with a compile database
// (C++, compileDbIn) or a .luarc.json / game.json (Lua); else the game's folder, else the file's own.
// C++ with no database up from the file (a file opened from the docs, a game outside the checkout) uses
// the engine checkout's (KKE_BUILD, else its newest build*/ folder), so engine files never open without one.
std::string serverRoot(const std::string& file, int server, const std::string& gameFolder, std::string& compileDir) {
    std::error_code ec;
    const fs::path dir = fs::absolute(file, ec).parent_path();
    const fs::path repo = server == 0 ? projects::findRepo(programsRoot()) : fs::path();
    if (server == 0) {
        if (const char* b = std::getenv("KKE_BUILD"); b && *b && fs::exists(fs::path(b) / "compile_commands.json", ec)) {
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
            // The engine's API as LuaLS annotation files (engine/api/lua/*.lua, ---@meta, made by lua_index.py), so
            // physics, hook, Vec ... are known with their docs instead of "undefined global".
            nlohmann::json lua = { { "runtime", { { "version", "Lua 5.4" } } }, // the engine runs Lua 5.5; LuaLS knows 5.4 as the closest
                                   { "workspace", { { "checkThirdParty", false }, { "library", nlohmann::json::array() } } },
                                   { "telemetry", { { "enable", false } } } };
            const std::filesystem::path repo = projects::findRepo(programsRoot());
            if (std::error_code ec; !repo.empty() && fs::is_directory(repo / "engine" / "api" / "lua", ec))
                lua["workspace"]["library"].push_back((repo / "engine" / "api" / "lua").string());
            s.setSettings(nlohmann::json{ { "Lua", lua } }.dump());
            s.start("lua-language-server", lsp::findProgram("lua-language-server", "KKE_LUA_LS"), {}, root);
        }
        log::get("Editor")->info("Code: {}{}", s.status(), which == 0 && !compileDir.empty() ? " (compile database " + compileDir + ")" : "");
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
        f.refocus = true;
    }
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
        if (ImGui::GetInputTextState(ImGui::GetActiveID())) ImGui::ClearActiveID(); // the text box takes the new text when it is clicked again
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
        line = kke::toInt(arg.c_str());
        const size_t colon = arg.find(':');
        col = colon == std::string::npos ? 1 : kke::toInt(arg.c_str() + colon + 1);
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
        f.text.replace(start, cursor - start, words[0]);
        f.cursor = f.setCursor = int(start + words[0].size());
        f.touched();
        return true;
    }
    if (step == "save") {
        std::ofstream out(f.path, std::ios::binary | std::ios::trunc);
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

bool EditorModule::codeDirty() const {
    if (!m_code) return false;
    for (const CodeFile& f : m_code->files)
        if (f.dirty()) return true;
    return false;
}

uint32_t codeBackground() {
    // Darker than the panels in a dark look, so the code reads as its own surface; a light look keeps its ground.
    const ImVec4 n = ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Night));
    const float light = 0.2126f * n.x + 0.7152f * n.y + 0.0722f * n.z;
    if (light > 0.5f) return ui::colour(ui::Colour::Night);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(n.x * 0.55f, n.y * 0.55f, n.z * 0.55f, 1.0f));
}

void EditorModule::codeTabs() {
    CodeState& c = code();
    if (c.files.empty()) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("No file open: double-click one in Files on the left.");
        return;
    }
    if (!ImGui::BeginTabBar("##codeTabs", ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_Reorderable)) return;
    for (int i = 0; i < int(c.files.size()); ++i) {
        CodeFile& f = c.files[size_t(i)];
        bool open = true;
        // The dot on the tab marks unsaved edits; Ctrl+S saves the tab in front.
        const std::string label = fs::path(f.path).filename().string() + "###code" + f.path;
        ImGuiTabItemFlags flags = f.dirty() ? ImGuiTabItemFlags_UnsavedDocument : 0;
        if (c.pendingFocus == i) flags |= ImGuiTabItemFlags_SetSelected;
        if (ImGui::BeginTabItem(label.c_str(), &open, flags)) {
            c.current = i;
            ImGui::EndTabItem();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s%s", f.path.c_str(), f.dirty() ? "\nNot saved: Ctrl+S saves it." : "");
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
        CodeFile& f = c.files[size_t(c.current)];
        if (ImGui::TabItemButton(f.preview ? "Hide preview" : "Show preview", ImGuiTabItemFlags_Trailing)) f.preview = !f.preview;
        ui::tip("The rendered Markdown beside the text.");
    }
    ImGui::EndTabBar();
    c.pendingFocus = -1;
}

void EditorModule::codeStatus() {
    CodeState& c = code();
    if (c.current < 0 || c.current >= int(c.files.size())) return;
    const CodeFile& f = c.files[size_t(c.current)];
    const DiagnosticCounts n = countDiagnostics(fileProblems(c, f));
    const ImVec4 hue = ImGui::ColorConvertU32ToFloat4(n.errors     ? severityColour(Severity::Error)
                                                      : n.warnings ? severityColour(Severity::Warning)
                                                                   : ui::colour(ui::Colour::Muted));
    ImGui::SameLine();
    ImGui::TextColored(hue, "%s: %d error%s, %d warning%s", fs::path(f.path).filename().string().c_str(), n.errors, n.errors == 1 ? "" : "s", n.warnings,
                       n.warnings == 1 ? "" : "s");
    ui::explain("This file's problems", "Underlined in the text; the Problems panel below lists them (click a row to go there).");
    if (ImGui::IsItemClicked()) runCommand("view.problems");
    int line = 0, col = 0;
    code::lineColOf(f.text, std::min(size_t(std::max(f.cursor, 0)), f.text.size()), line, col);
    ImGui::SameLine(0.0f, ImGui::GetFontSize());
    ImGui::TextDisabled("Ln %d, Col %d   %s%s", line, col, code::langName(f.lang), f.dirty() ? "   not saved" : "");
    // The language servers, short ("clangd on", "lua-language-server off"); the tooltip says why.
    for (int i = 0; i < 2; ++i) {
        if (!c.tried[i]) continue;
        const lsp::Client& server = c.servers[i];
        ImGui::SameLine(0.0f, ImGui::GetFontSize());
        ImGui::TextColored(colourVec(server.running() ? ui::Colour::Good : ui::Colour::Muted), "%s %s", i == 0 ? "clangd" : "lua-ls",
                           server.running() ? "on" : "off");
        const std::string why = server.status() + ". clangd (C++) and lua-language-server (Lua) add their own errors and completion; KKE_LSP=0 turns them off.";
        ui::explain("Language server", why.c_str());
    }
    if (!c.status.empty()) {
        ImGui::SameLine(0.0f, ImGui::GetFontSize());
        ImGui::TextColored(colourVec(ui::Colour::Good), "%s", c.status.c_str());
    }
}

void EditorModule::codePage() {
    CodeState& c = code();
    const float fs = ImGui::GetFontSize();
    {
        auto* scripts = m_app->getModule<ScriptModule>();
        codeTick(c, scripts ? scripts->gameFolder() : std::string());
    }
    if (c.files.empty()) {
        ImGui::SetCursorPos(ImVec2(fs * 1.5f, fs * 1.2f));
        ImGui::BeginGroup();
        ui::heading(nf::CodCode, "Code");
        ImGui::PushTextWrapPos(fs * 44.0f);
        ImGui::TextUnformatted("Double-click a file in Files on the left: Lua, C++, JSON, YAML, RML and Markdown open here, in colour, ready to type in. "
                               "Markdown also shows a preview beside the text.");
        ImGui::Dummy(ImVec2(0, fs * 0.5f));
        ImGui::TextDisabled("Problems are underlined as you type (hover one to read it) and listed in Problems below. Completion pops up under the "
                            "cursor (Ctrl+Space takes the first); hovering an engine function shows its docs. Ctrl+S saves. With clangd or "
                            "lua-language-server on PATH they add their own errors and completion.");
        ImGui::PopTextWrapPos();
        if (!c.status.empty()) ImGui::TextColored(colourVec(ui::Colour::Bad), "%s", c.status.c_str());
        ImGui::EndGroup();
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
    if (c.current < 0 || c.current >= int(c.files.size())) return;
    CodeFile& f = c.files[size_t(c.current)];
    if (f.changedOnDisk) {
        ImGui::SetCursorPosX(fs * 0.5f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(colourVec(ui::Colour::Warn), "This file changed on disk.");
        ImGui::SameLine();
        if (ui::button(nf::CodRefresh, "Reload", "Read the file from disk again. Unsaved edits here are lost.")) {
            std::string why;
            if (readFile(f.path, f.text, why)) {
                f.touched();
                f.saved = f.text;
            } else {
                c.status = why;
            }
            f.changedOnDisk = false;
        }
        ImGui::SameLine();
        if (ui::button(nf::CodClose, "Keep mine", "Keep the text here; Ctrl+S writes it over the file.")) f.changedOnDisk = false;
    }

    const std::vector<Diagnostic> problems = fileProblems(c, f);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const bool both = f.markdown && f.preview;
    const float editW = both ? std::floor(avail.x * 0.5f) : avail.x;
    ensureLines(f);
    ui::pushFont(ui::font(ui::Font::Code));
    const float charW = ImGui::CalcTextSize("M").x;
    const int count = int(f.lineStart.size());
    const float gutter = charW * float(std::to_string(count).size() + 3);
    const ImVec2 top = ImGui::GetCursorScreenPos();
    // One text box that is always editable. ImGui draws its text see-through; the colours are drawn over it
    // from the highlighter, so they stay while typing. The line numbers sit in a gutter to its left.
    ImGui::SetCursorScreenPos(ImVec2(top.x + gutter, top.y));
    f.text.reserve(f.text.size() + 1);
    if (f.refocus) {
        ImGui::SetKeyboardFocusHere();
        f.refocus = false;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Mist)));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fs * 0.3f, fs * 0.3f));
    const ImGuiID textId = ImGui::GetID("##codeText");
    ImGui::InputTextMultiline("##codeText", f.text.data(), f.text.capacity() + 1, ImVec2(editW - gutter, avail.y),
                              ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_CallbackEdit |
                                  ImGuiInputTextFlags_AllowTabInput,
                              editCallback, &f);
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(3);
    const bool textHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
    const bool textActive = ImGui::IsItemActive();
    ensureLines(f); // the frame's typing changed the lines
    size_t hoverAt = std::string::npos;
    ImVec2 heldPos(-1.0f, -1.0f); // where the held tooltip's word is drawn
    ImVec2 cursorPos(-1.0f, -1.0f); // under the typing cursor: the completion list goes there
    char childName[256];
    std::snprintf(childName, sizeof childName, "%s/%s_%08X", ImGui::GetCurrentWindow()->Name, "##codeText", textId);
    if (ImGuiWindow* box = ImGui::FindWindowByName(childName)) {
        // The text box's child window holds the text, scrolled; ImGui draws its lines FontSize apart.
        const float lineH = ImGui::GetFontSize();
        if (f.jumpLine > 0) {
            ImGui::SetScrollY(box, std::max(0.0f, float(f.jumpLine - 1) * lineH - box->Size.y * 0.33f));
            f.jumpLine = 0;
        }
        const ImGuiInputTextState* st = ImGui::GetInputTextState(textId);
        const float scrollX = st ? st->Scroll.x : 0.0f;
        const ImVec2 origin(box->Pos.x + ImGui::GetStyle().FramePadding.x - scrollX, box->Pos.y + fs * 0.3f - box->Scroll.y);
        const int first = std::clamp(int(box->Scroll.y / lineH) - 1, 0, count);
        const int last = std::min(count, first + int(box->Size.y / lineH) + 3);
        std::vector<int8_t> worst(size_t(count) + 1, -1); // the worst problem per line, for the gutter
        std::vector<const DiagnosticFix*> fixOn(size_t(count) + 1, nullptr); // a line's first fix: a lightbulb instead of the dot
        const bool fresh = f.checkedSeq == f.editSeq;
        for (const Diagnostic& d : problems) {
            const size_t l = size_t(std::clamp(d.range.line, 1, count));
            if (worst[l] < 0 || int(d.severity) < worst[l]) worst[l] = int8_t(d.severity);
            if (d.fix && fresh && !fixOn[l]) fixOn[l] = &*d.fix;
        }
        int fixLine = 0; // a lightbulb clicked: its line is fixed after the drawing
        const DiagnosticFix* fixTip = nullptr;
        int cursorLine = 0, cursorCol = 0;
        const size_t cursor = std::min(size_t(std::max(f.cursor, 0)), f.text.size());
        code::lineColOf(f.text, cursor, cursorLine, cursorCol);
        ImDrawList* dl = box->DrawList;
        ImDrawList* page = ImGui::GetWindowDrawList();
        dl->PushClipRect(box->InnerClipRect.Min, box->InnerClipRect.Max, true);
        page->PushClipRect(ImVec2(top.x, box->Pos.y), ImVec2(top.x + gutter, box->Pos.y + box->Size.y), true);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const ImU32 plain = ui::colour(ui::Colour::Mist);
        std::vector<code::Span> spans;
        for (int l = first; l < last; ++l) {
            const size_t b = f.lineStart[size_t(l)];
            const size_t e = l + 1 < count ? f.lineStart[size_t(l) + 1] - 1 : f.text.size();
            const std::string_view line = std::string_view(f.text).substr(b, e - b);
            const ImVec2 at(origin.x, origin.y + float(l) * lineH);
            // Gutter: the number (brighter on the cursor's line) and a dot for the line's worst problem.
            const std::string num = std::to_string(l + 1);
            page->AddText(ImVec2(top.x + gutter - charW * 1.2f - ImGui::CalcTextSize(num.c_str()).x, at.y),
                          ui::colour(l + 1 == cursorLine ? ui::Colour::Mist : ui::Colour::Muted, l + 1 == cursorLine ? 0.9f : 0.6f), num.c_str());
            if (const DiagnosticFix* fx = fixOn[size_t(l) + 1]) {
                const ui::Icon bulb = nf::CodLightbulb;
                const ImVec2 lo(top.x, at.y), hi(top.x + charW * 1.6f, at.y + lineH);
                const bool over = ImGui::IsMouseHoveringRect(lo, hi) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
                page->AddText(ui::fontFor(bulb.set), lineH, ImVec2(top.x + charW * 0.1f, at.y), ui::colour(over ? ui::Colour::Good : ui::Colour::Warn), ui::utf8(bulb).s);
                if (over) {
                    fixTip = fx;
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) fixLine = l + 1;
                }
            } else if (worst[size_t(l) + 1] >= 0) {
                page->AddCircleFilled(ImVec2(top.x + charW * 0.7f, at.y + lineH * 0.5f), charW * 0.3f, severityColour(Severity(worst[size_t(l) + 1])));
            }
            // The text in colour, measured as the text box measures it (tabs are ImGui's tab glyph).
            code::State hs = f.lineState[size_t(l)];
            code::highlightLine(f.lang, line, hs, spans);
            float x = at.x;
            size_t pos = 0;
            auto draw = [&](size_t from, size_t to, ImU32 col) {
                if (to <= from) return;
                const char* s0 = line.data() + from;
                const char* s1 = line.data() + to;
                dl->AddText(ImVec2(x, at.y), col, s0, s1);
                x += ImGui::CalcTextSize(s0, s1).x;
            };
            for (const code::Span& sp : spans) {
                draw(pos, sp.begin, plain);
                draw(sp.begin, sp.end, ImGui::ColorConvertFloat4ToU32(tokColour(sp.tok)));
                pos = sp.end;
            }
            draw(pos, line.size(), plain);
            underline(dl, problems, l + 1, line, at, lineH + 1.0f, false);
            if (textHovered && mouse.y >= at.y && mouse.y < at.y + lineH && mouse.x >= at.x) hoverAt = b + colAt(line, mouse.x - at.x, false);
            if (c.heldHover >= b && c.heldHover <= e) heldPos = ImVec2(at.x + xOf(line, c.heldHover - b, false), at.y + lineH + 2.0f);
            if (cursor >= b && cursor <= e) cursorPos = ImVec2(at.x + xOf(line, cursor - b, false), at.y + lineH + 2.0f);
        }
        page->PopClipRect();
        dl->PopClipRect();
        if (fixTip) ImGui::SetTooltip("%s (click; Ctrl+. on its line)", fixTip->title.c_str());
        // Ctrl+. fixes the cursor's line, as in VS Code.
        if (!fixLine && textActive && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Period, false) && fixOn[size_t(std::clamp(cursorLine, 1, count))])
            fixLine = cursorLine;
        if (fixLine) {
            std::string title;
            if (applyFix(c, f, fixLine, &title)) c.status = "Fixed: " + title;
        }
    }
    ImGui::PopFont();
    if (hoverAt != std::string::npos && hoverAt <= f.text.size()) codeTooltip(c, f, problems, hoverAt);
    else if (c.heldHover <= f.text.size()) codeTooltip(c, f, problems, c.heldHover, heldPos.x >= 0.0f ? &heldPos : nullptr);
    if (both) {
        ImGui::SetCursorScreenPos(ImVec2(top.x + editW, top.y));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::colour(ui::Colour::Plum));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fs, fs * 0.6f));
        ImGui::BeginChild("##codePreviewPane", ImVec2(avail.x - editW, avail.y), ImGuiChildFlags_AlwaysUseWindowPadding);
        drawMarkdown(f.text);
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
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
            if (f.askedSeq != f.editSeq && cursor > nameStart && ImGui::GetTime() - f.editedAt > 0.15) {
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
        if (textActive && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) f.completeHidden = f.editSeq;
        const bool typing = cursor > nameStart && f.editSeq > 1 && f.completeHidden != f.editSeq;
        if (!picks.empty() && typing && cursorPos.x >= 0.0f && (textActive || f.completeHovered)) {
            ImGui::SetCursorScreenPos(cursorPos);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::colour(ui::Colour::Panel));
            ImGui::PushStyleColor(ImGuiCol_Border, ui::colour(ui::Colour::Violet, 0.8f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fs * 0.4f, fs * 0.3f));
            ImGui::BeginChild("##codeComplete", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav);
            f.completeHovered = ImGui::IsWindowHovered();
            ui::pushFont(ui::font(ui::Font::Code));
            for (size_t i = 0; i < picks.size(); ++i) {
                ImGui::PushID(int(i));
                if (ImGui::Selectable(picks[i].word.c_str(), i == 0)) {
                    f.text.replace(picks[i].from, cursor - picks[i].from, picks[i].word);
                    f.setCursor = int(picks[i].from + picks[i].word.size());
                    f.refocus = true;
                    f.touched();
                    f.completeHovered = false;
                }
                ImGui::PopID();
            }
            ImGui::PopFont();
            ImGui::TextDisabled("Ctrl+Space: the first   Esc: hide");
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
        } else {
            f.completeHovered = false;
        }
    }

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
