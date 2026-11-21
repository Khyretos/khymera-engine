// The Code tab (task 158-19): open the game's text files, edit them, save them. Lua, C++, JSON,
// YAML, RML/RCSS and Markdown. Markdown files also show a rendered preview beside the text,
// because each project keeps its design and idea notes as .md files (Kees, 2026-11-21).
//
// What it is not yet: no syntax colours, no autocomplete, no Lua checker underlines (docs/EDITOR.md
// "Phases" lists them: they need the API index first). It is a real editor for the text itself:
// tabs, unsaved marks, Ctrl+S, revert, reload when the file changed on disk.
#include "kke/modules/EditorModule.h"
#include "kke/CodeSyntax.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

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
    bool dirty() const { return text != saved; }
};

struct CodeState {
    std::vector<CodeFile> files;
    int current = -1;
    int pendingFocus = -1; // tab to select next frame
    int askClose = -1;     // a dirty tab waiting for "discard?"
    std::string status;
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
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
        if (f->setCursor >= 0) {
            data->CursorPos = data->SelectionStart = data->SelectionEnd = std::min(f->setCursor, data->BufTextLen);
            f->setCursor = -1;
        }
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            size_t start = 0;
            const auto words = code::complete(f->lang, std::string_view(data->Buf, size_t(data->BufTextLen)), size_t(data->CursorPos), start, 1);
            if (!words.empty()) {
                data->DeleteChars(int(start), data->CursorPos - int(start));
                data->InsertChars(int(start), words[0].c_str());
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

// The file as coloured text with line numbers: only the visible lines are drawn.
void drawCodeView(CodeFile& f, ImVec2 size) {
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
    ImGuiListClipper clip;
    clip.Begin(count, lineH);
    std::vector<code::Span> spans;
    float widest = 0.0f;
    while (clip.Step()) {
        for (int l = clip.DisplayStart; l < clip.DisplayEnd; ++l) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const std::string num = std::to_string(l + 1);
            dl->AddText(ImVec2(at.x + gutter - charW * 1.5f - ImGui::CalcTextSize(num.c_str()).x, at.y), ui::colour(ui::Colour::Muted, 0.7f), num.c_str());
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
    if (c.files.empty()) {
        ui::heading(nf::CodCode, "Code editor");
        ImGui::PushTextWrapPos(fs * 44.0f);
        ImGui::TextUnformatted("Open a file from the Files view (the folder icon on the left): double-click it. Lua, C++, JSON, YAML, RML and Markdown open here; "
                               "Markdown files also show a preview beside the text.");
        ImGui::Dummy(ImVec2(0, fs * 0.5f));
        ImGui::TextDisabled("Not here yet: syntax colours, autocomplete and the Lua checker's underlines. They need the engine's API index first.");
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
    if (ui::iconButton(nf::CodDiscard, "##codeRevert", "Revert", "Throw away the edits and show the file as last saved.")) { f.text = f.saved; f.viewValid = false; }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::iconButton(nf::CodRefresh, "##codeReload", "Reload", "Read the file from disk again (after VS Code or git changed it). Unsaved edits are lost.")) {
        std::string why;
        if (readFile(f.path, f.text, why)) {
            f.viewValid = false;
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

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const bool both = f.markdown && f.preview;
    const float editW = both ? avail.x * 0.5f - 4.0f : avail.x;
    if (f.edit) {
        f.viewValid = false; // the text may change under the cursor
        ui::pushFont(ui::font(ui::Font::Code));
        f.text.reserve(f.text.size() + 1);
        if (f.refocus) {
            ImGui::SetKeyboardFocusHere();
            f.refocus = false;
        }
        ImGui::InputTextMultiline("##codeText", f.text.data(), f.text.capacity() + 1, ImVec2(editW, avail.y - fs * 2.8f),
                                  ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_AllowTabInput,
                                  editCallback, &f);
        ImGui::PopFont();
    } else {
        drawCodeView(f, ImVec2(editW, avail.y - fs * 1.4f));
    }
    ui::tip("The file's text. Tab inserts a tab, Ctrl+S saves, Ctrl+Z undoes, Ctrl+Space finishes the word.");
    if (both) {
        ImGui::SameLine();
        ImGui::BeginChild("##codePreviewPane", ImVec2(0, avail.y - fs * 1.4f), ImGuiChildFlags_Borders);
        drawMarkdown(f.text);
        ImGui::EndChild();
    }
    if (f.edit && f.lang != code::Lang::Plain) {
        // Words that could finish what is being typed: click one (or Ctrl+Space for the first).
        size_t start = 0;
        const auto words = code::complete(f.lang, f.text, size_t(std::max(0, f.cursor)), start, 8);
        ImGui::TextDisabled("Complete:");
        for (size_t i = 0; i < words.size(); ++i) {
            ImGui::SameLine();
            if (ImGui::SmallButton((words[i] + "##c" + std::to_string(i)).c_str())) {
                f.text.replace(start, size_t(std::max(0, f.cursor)) - start, words[i]);
                f.setCursor = int(start + words[i].size());
                f.refocus = true;
            }
        }
        if (words.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(type two letters)");
        }
    }
    int lines = 1;
    for (char ch : f.text)
        if (ch == '\n') ++lines;
    ImGui::TextDisabled("%s, %d lines, %zu bytes%s", code::langName(f.lang), lines, f.text.size(), f.dirty() ? ", not saved" : "");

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
            c.files.erase(c.files.begin() + idx);
            c.current = std::min(c.current, int(c.files.size()) - 1);
            c.askClose = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::button(nf::CodTrash, "Discard", "Close the tab and throw the edits away.") && valid) {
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
