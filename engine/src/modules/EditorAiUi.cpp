// The AI tools in the editor's panels (task 236, Kees 2026-11-24): what the assistant shows lands where the person is.
// The lists are filled by the live link, the kke commands and MCP (kke/AiTools.h); here they are drawn:
//   - a suggested edit (a diff) above the Code view's text, with Accept and Reject;
//   - Ctrl+I in the Code view: ask the AI to change the selected lines (it answers with a suggested edit);
//   - Ctrl+J (or Ctrl+L) in the Code view: ask about the selected lines in the chat (the lines go in as the question's context);
//   - a pulse on a control (1 to 3 s) where the AI says "here it is";
//   - code highlights are drawn by the Code view itself (EditorCodeUi.cpp), under the text.
// Learned from continue.dev's editor actions (Ctrl+I edit with an accept or reject diff, Ctrl+L add the selection to
// the chat): https://docs.continue.dev (2025). Written anew for this editor.
#include "kke/modules/EditorModule.h"

#include "kke/AiTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>

namespace kke {

namespace tb = ui::icons::tb;

namespace {

// The 1-based lines that the byte range [from, to] touches.
void linesOf(const std::string& text, int from, int to, int& first, int& last) {
    from = std::clamp(from, 0, int(text.size()));
    to = std::clamp(to, from, int(text.size()));
    first = 1 + int(std::count(text.begin(), text.begin() + from, '\n'));
    // A selection that ends at the start of a line (whole lines picked) does not take that line.
    const int end = to > from && text[size_t(to - 1)] == '\n' ? to - 1 : to;
    last = 1 + int(std::count(text.begin(), text.begin() + std::max(end, from), '\n'));
}

std::string linesText(const std::string& text, int first, int last) {
    size_t a = 0, b = 0;
    if (!aitools::sliceLines(text, first, last, &a, &b)) return {};
    return text.substr(a, b - a);
}

std::string shortPath(const std::string& path, const std::string& gameFolder) {
    std::error_code ec;
    const std::filesystem::path rel = gameFolder.empty() ? std::filesystem::path() : std::filesystem::relative(path, gameFolder, ec);
    if (!ec && !rel.empty() && rel.generic_string().rfind("..", 0) != 0) return rel.generic_string();
    return std::filesystem::path(path).filename().string();
}

} // namespace

void EditorModule::codeAiStrip(const std::string& path, const std::string& text, int cursor, int selFrom, int selTo) {
    const float fs = gui::fontSize();
    std::string folder;
    if (const char* own = std::getenv("KKE_PROJECT_DIR"); own && *own) folder = own;

    // Ctrl+I: change these lines; Ctrl+J (Kees 2026-11-25) or Ctrl+L: ask about them in the chat. The selection, else the
    // cursor's line. Ctrl+J only while typing in the text: elsewhere it shows or hides the bottom panel. The Edit menu's
    // two items (ai.changeLines, ai.askLines) set m_aiKeyAsk.
    const bool ctrlOnly = gui::keyCtrl() && !gui::keyAlt() && !gui::keyShift();
    const bool typing = gui::wantTextInput();
    const bool askEdit = (ctrlOnly && gui::isKeyPressed(Key::I, false)) || m_aiKeyAsk == 1;
    const bool askChat = (ctrlOnly && (gui::isKeyPressed(Key::L, false) || (typing && gui::isKeyPressed(Key::J, false)))) || m_aiKeyAsk == 2;
    m_aiKeyAsk = 0;
    if (askEdit || askChat) {
        int first = 1, last = 1;
        if (selTo > selFrom) linesOf(text, selFrom, selTo, first, last);
        else linesOf(text, cursor, cursor, first, last);
        if (askEdit) {
            m_aiAskOpen = true;
            m_aiAskFocus = true;
            m_aiAskPath = path;
            m_aiAskLine = first;
            m_aiAskEnd = last;
            m_aiAskBuf[0] = 0;
        } else {
            const std::string where = shortPath(path, folder);
            const std::string lines = first == last ? "line " + std::to_string(first) : "lines " + std::to_string(first) + "-" + std::to_string(last);
            assistantDraft("About " + where + " " + lines + ":\n```\n" + linesText(text, first, last) + "```\n");
        }
    }

    // The Ctrl+I bar: what to change, then Enter. The AI answers with a suggested edit below.
    if (m_aiAskOpen && m_aiAskPath == path) {
        const std::string lines = m_aiAskLine == m_aiAskEnd ? "line " + std::to_string(m_aiAskLine)
                                                             : "lines " + std::to_string(m_aiAskLine) + "-" + std::to_string(m_aiAskEnd);
        ui::icon(tb::Wand, ui::colour(ui::Colour::Neon));
        gui::sameLine();
        gui::textDisabled("Change %s:", lines.c_str());
        gui::sameLine();
        gui::setNextItemWidth(-(gui::frameHeight() + gui::style().itemSpacing.x) * 2.0f);
        if (m_aiAskFocus) {
            gui::setKeyboardFocusHere();
            m_aiAskFocus = false;
        }
        const bool enter = gui::inputTextWithHint("##aiAsk", "What should change? (Enter: the AI proposes it, Esc: never mind)", m_aiAskBuf,
                                                  sizeof m_aiAskBuf, gui::InputTextFlags::EnterReturnsTrue);
        ui::explain("Ask the AI", "Say what these lines should do instead. The assistant answers with the new lines as a suggested edit above "
                                  "the code: read the diff, then Accept or Reject it. Nothing changes before you accept.",
                    "Ctrl+I");
        // Escape ends the text box in the same frame it is pressed, so the box is no longer active by now: ask whether it
        // was active or has just let go.
        const bool esc = (gui::isItemActive() || gui::isItemDeactivated()) && gui::isKeyPressed(Key::Escape, false);
        gui::sameLine();
        const bool send = ui::iconButton(tb::Send, "aiAskSend", "Ask the assistant for this change (Enter).");
        gui::sameLine();
        if (ui::iconButton(tb::X, "aiAskClose", "Never mind (Esc).") || esc) m_aiAskOpen = false;
        if ((enter || send) && m_aiAskBuf[0]) {
            const std::string where = shortPath(path, folder);
            assistantStart("In " + where + ", " + lines + ":\n```\n" + linesText(text, m_aiAskLine, m_aiAskEnd) + "```\n" + m_aiAskBuf +
                               "\nPropose the change with the `suggest` tool on " + where + " " + std::to_string(m_aiAskLine) + " to " +
                               std::to_string(m_aiAskEnd) + " (do not write the file yourself).",
                           {}, "Ctrl+I on " + where + " " + lines + ": " + m_aiAskBuf);
            showAssistant();
            m_aiAskOpen = false;
            m_status = "Asked the assistant: its suggestion shows above the code";
            m_statusUntil = float(gui::time()) + 6.0f;
        }
    }

    // Suggested edits for this file: the diff, Accept and Reject.
    for (const aitools::Suggestion& sug : aitools::suggestions(true)) {
        std::error_code ec;
        if (sug.path != path && !std::filesystem::equivalent(sug.path, path, ec)) continue;
        gui::pushId(sug.id);
        ui::titleBand(tb::Sparkles, (sug.title.empty() ? std::string("Suggested change") : sug.title).c_str());
        const std::string where = sug.endLine < sug.line ? "insert before line " + std::to_string(sug.line)
                                  : sug.line == sug.endLine ? "line " + std::to_string(sug.line)
                                                           : "lines " + std::to_string(sug.line) + "-" + std::to_string(sug.endLine);
        gui::textDisabled("The assistant suggests this change (%s). Nothing changes until you accept.", where.c_str());
        const std::vector<aitools::DiffRow> rows = aitools::diffRows(sug.oldText, sug.newText);
        const float rowH = gui::textLineHeightWithSpacing();
        const float h = std::min(float(rows.size()) * rowH + fs * 0.6f, fs * 14.0f);
        gui::beginChild("##diff", glm::vec2(0.0f, h), gui::ChildFlags::Borders);
        ui::pushFont(ui::font(ui::Font::Code));
        for (const aitools::DiffRow& r : rows) {
            const ui::Colour c = r.mark == '+' ? ui::Colour::Good : r.mark == '-' ? ui::Colour::Bad : ui::Colour::Muted;
            if (r.mark != ' ') {
                const glm::vec2 at = gui::cursorScreenPos();
                gui::windowDrawList().addRectFilled(at, glm::vec2(at.x + gui::contentRegionAvail().x, at.y + rowH), ui::colour(c, 0.12f));
            }
            std::string line = r.text;
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
            gui::textColored(gui::toVec4(ui::colour(c)), "%c %s", r.mark, line.c_str());
        }
        gui::popFont();
        gui::endChild();
        if (ui::button(tb::Check, "Accept", "Put the suggested lines in the file (left unsaved: Ctrl+Z in the text undoes it, Ctrl+S saves).")) {
            std::string result, error;
            std::string now;
            if (!codeText(path, &now)) now = text;
            if (aitools::applySuggestion(sug.id, now, &result, &error)) {
                setCodeText(path, result);
                aitools::markSuggestion(sug.id, aitools::Suggestion::State::Accepted);
                showCodeAt(path, std::max(sug.line, 1), 1);
                m_status = "Accepted: " + (sug.title.empty() ? where : sug.title) + " (not saved yet)";
                m_statusUntil = float(gui::time()) + 6.0f;
            } else {
                m_status = "Can't accept it: " + error;
                m_statusUntil = float(gui::time()) + 6.0f;
            }
        }
        gui::sameLine();
        if (ui::button(tb::X, "Reject", "Leave the file as it is and drop this suggestion.")) {
            aitools::markSuggestion(sug.id, aitools::Suggestion::State::Rejected);
            m_status = "Rejected: " + (sug.title.empty() ? where : sug.title);
            m_statusUntil = float(gui::time()) + 6.0f;
        }
        gui::sameLine();
        if (ui::button(tb::Eye, "Show the lines", "Scroll the code to the lines this suggestion changes."))
            showCodeAt(path, std::max(sug.line, 1), 1);
        gui::separator();
        gui::popId();
    }
}

void EditorModule::aiTick() {
    // A pulse the assistant asked for: the control beats for 1 to 3 s where it is (ui::pulse finds it by its name).
    static std::set<int> done;
    for (const aitools::Pulse& p : aitools::pulses()) {
        if (!done.insert(p.id).second || p.label.empty()) continue;
        const double left = std::max(1.0, p.until - aitools::now());
        ui::pulse(p.label.c_str(), left);
        if (!p.note.empty()) {
            m_status = p.label + ": " + p.note; // the note shows in the status bar while the control beats
            m_statusUntil = float(gui::time() + left) + 3.0f;
        }
    }
}

} // namespace kke
