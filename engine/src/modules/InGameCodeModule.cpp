#include "khy/modules/InGameCodeModule.h"

#include "khy/Application.h"
#include "khy/CodeCheck.h"
#include "khy/CodeSyntax.h"
#include "khy/EditorGraph.h"
#include "khy/InputEvent.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/RmlTextSafety.h"
#include "khy/Window.h"
#include "khy/ScriptVM.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/VirtualInputModule.h"
#include "khy/ui/GraphEditor.h"
#include "khy/ui/Overlay.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <typeindex>

#include <lua.h>

namespace khy {

namespace fs = std::filesystem;

namespace {
const char* kPage = R"(
<rml>
<head>
<title>Code editor</title>
<style>
    body { font-family: Noto Sans; color: #e6e9f2; pointer-events: none; width: 100%; height: 100%; }
    div, span { display: block; }
    span { display: inline; }
    #ic { position: absolute; left: 0; top: 0; width: 100%; height: 100%; background-color: #0b0f1cf2; pointer-events: auto; }
    #ictitle { position: absolute; left: 1%; top: 1%; right: 1%; height: 4%; font-size: 18dp; font-weight: bold; color: #8fc4ff; }
    #iclist { position: absolute; left: 1%; top: 7%; width: 21%; bottom: 12%; overflow: auto; background-color: #141a30; border-radius: 8dp; padding: 6dp; }
    .lf { padding: 5dp 8dp; font-size: 16dp; border-radius: 6dp; cursor: pointer; }
    .lf.sel { background-color: #2f6fd6; }
    .lf.open { color: #ffcf5c; }
    .lh { padding: 8dp 8dp 2dp 8dp; font-size: 13dp; color: #8f9ab8; }
    #ic.off { display: none; }
    #ghint { position: absolute; left: 1%; right: 1%; bottom: 1%; height: 4%; font-size: 14dp; color: #ffe9a8; background-color: #0b0f1ccc;
             padding: 4dp 8dp; border-radius: 6dp; display: none; }
    #ghint.on { display: block; }
    #iccode { position: absolute; left: 23%; top: 7%; right: 1%; bottom: 12%; overflow: hidden; background-color: #10162a; border-radius: 8dp; padding: 4dp;
              font-family: Noto Sans; font-size: 15dp; white-space: pre; }
    #iccode.focus { border-width: 2dp; border-color: #56a8ff; }
    #iclist.focus { border-width: 2dp; border-color: #56a8ff; }
    .ln { height: 20dp; line-height: 20dp; white-space: pre; cursor: text; }
    .ln.err { background-color: #5a1c2a; }
    .no { color: #5d6a90; }
    .cur { background-color: #ffffff; color: #0b0f1c; }
    .k { color: #ff9d57; } .ty { color: #6fd0c0; } .s { color: #a5e075; } .n { color: #e6b450; } .c { color: #7b86a8; } .p { color: #b8c0d8; }
    #icstatus { position: absolute; left: 1%; right: 1%; bottom: 7%; height: 4%; font-size: 15dp; color: #ffd0d8; }
    #ichint { position: absolute; left: 1%; right: 1%; bottom: 1%; height: 4%; font-size: 13dp; color: #8f9ab8; }
</style>
</head>
<body>
<div id="ic">
    <div id="ictitle"></div>
    <div id="iclist"></div>
    <div id="iccode"></div>
    <div id="icstatus"></div>
    <div id="ichint">D-pad move   A open / keyboard   B back   X save   Y undo   LB RB page   Back close</div>
</div>
<div id="ghint">Left stick point   A press / hold to drag a wire   Right stick move   LT RT zoom   Y show all   X save   B back</div>
</body>
</rml>
)";

// A node graph file (what the Node Graph tab saves): graphs/<name>.graph.json.
bool isGraphFile(const std::string& path) {
    const std::string name = fs::path(path).filename().string();
    return name.size() > 11 && name.ends_with(".graph.json");
}

const char* tokClass(code::Tok t) {
    switch (t) {
    case code::Tok::Keyword: return "k";
    case code::Tok::Type: return "ty";
    case code::Tok::String: return "s";
    case code::Tok::Number: return "n";
    case code::Tok::Comment: return "c";
    case code::Tok::Punct: return "p";
    default: return "";
    }
}

// Escaped for the page with every space kept: RmlUi drops a space at the edge of a span even under white-space: pre.
std::string keepSpaces(const std::string& text) {
    std::string out;
    for (const char c : escapeRmlText(text)) out += c == ' ' ? std::string("&nbsp;") : std::string(1, c);
    return out;
}

// One line as markup: coloured, with the cursor drawn as a block when `cursorCol` is set.
std::string lineMarkup(const std::string& line, const std::vector<code::Span>& spans, long cursorCol) {
    std::string out;
    size_t at = 0;
    auto emit = [&](size_t from, size_t to, const char* cls) {
        if (to <= from) return;
        // the cursor splits a stretch in two
        auto plain = [&](size_t a, size_t b) {
            if (b <= a) return;
            const std::string text = keepSpaces(line.substr(a, b - a));
            out += *cls ? std::string("<span class=\"") + cls + "\">" + text + "</span>" : text;
        };
        if (cursorCol >= 0 && size_t(cursorCol) >= from && size_t(cursorCol) < to) {
            plain(from, size_t(cursorCol));
            size_t e = size_t(cursorCol) + 1;
            while (e < to && (static_cast<unsigned char>(line[e]) & 0xC0) == 0x80) ++e;
            out += "<span class=\"cur\">" + keepSpaces(line.substr(size_t(cursorCol), e - size_t(cursorCol))) + "</span>";
            plain(e, to);
        } else {
            plain(from, to);
        }
    };
    for (const code::Span& s : spans) {
        emit(at, s.begin, "");
        emit(s.begin, s.end, tokClass(s.tok));
        at = s.end;
    }
    emit(at, line.size(), "");
    if (cursorCol >= 0 && size_t(cursorCol) >= line.size()) out += "<span class=\"cur\">&nbsp;</span>";
    return out;
}
} // namespace

std::vector<ModuleDependency> InGameCodeModule::dependencies() const {
    return { { std::type_index(typeid(UiModule)), true, "draws the editor" },
             { std::type_index(typeid(GameShellModule)), false, "its menus stop hearing the keys while the editor is open" },
             { std::type_index(typeid(ScriptModule)), true, "the scripts it edits" },
             { std::type_index(typeid(InputModule)), false, "switches the game's controls off while it is open" },
             { std::type_index(typeid(VirtualInputModule)), false, "the on-screen keyboard (A in the text)" } };
}

void InGameCodeModule::init(Application& app) {
    m_app = &app;
    if (auto* input = app.getModule<InputModule>()) input->addTouchHider([this] { return m_shown; });
    // The title and pause menus must not act on the keys typed into the editor (Space or Enter would press Play).
    if (auto* shell = app.getModule<GameShellModule>()) shell->blockKeys = [this] { return m_shown; };
}

void InGameCodeModule::refreshFiles() {
    m_files.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(scripts->scriptsDir(), ec))
        if (e.is_regular_file() && e.path().extension() == ".lua") m_files.push_back(e.path().generic_string());
    std::sort(m_files.begin(), m_files.end());
    // Then the game's node graphs (graphs/*.graph.json), which the game runs as scripts too.
    std::vector<std::string> graphs;
    if (!scripts->gameFolder().empty())
        for (const auto& e : fs::directory_iterator(fs::path(scripts->gameFolder()) / "graphs", ec))
            if (e.is_regular_file() && isGraphFile(e.path().string())) graphs.push_back(e.path().generic_string());
    std::sort(graphs.begin(), graphs.end());
    m_files.insert(m_files.end(), graphs.begin(), graphs.end());
    if (m_selected >= m_files.size()) m_selected = 0;
}

size_t InGameCodeModule::visibleRows() const {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    const float h = ui ? ui->size().y : 720.0f;
    return size_t(std::clamp((h * 0.81f - 16.0f) / 20.0f, 6.0f, 60.0f));
}

void InGameCodeModule::setGameInput(bool on) {
    auto* input = m_app ? m_app->getModule<InputModule>() : nullptr;
    if (!input) return;
    if (!on) {
        m_gameWasOn = input->map(0).contextEnabled("game");
        input->map(0).setContextEnabled("game", false);
    } else {
        input->map(0).setContextEnabled("game", m_gameWasOn);
    }
}

void InGameCodeModule::show(bool on) {
    if (on == m_shown) return;
    m_shown = on;
    syncTextInput();
    setGameInput(on ? false : true);
    if (on) {
        refreshFiles();
        if (!m_doc) build();
        if (m_doc) {
            m_doc.show();
            m_doc.toFront(); // over the game's HUD
        }
        if (auto* v = m_app ? m_app->getModule<VirtualInputModule>() : nullptr) v->raise(); // the keyboard stays over the editor
        if (m_open.empty()) m_listFocus = true;
        m_drawnSerial = 0;
        m_statusChanged = true;
    } else {
        if (m_doc) m_doc.hide();
        if (auto* v = m_app ? m_app->getModule<VirtualInputModule>() : nullptr) v->showKeyboard(false);
    }
}

bool InGameCodeModule::wantsTextInput() const { return m_shown && (graphOpen() || (!m_listFocus && !m_open.empty())); }

void InGameCodeModule::syncTextInput() {
    // A real keyboard gives typed letters as text events only while the window asks for text input. Asked only where
    // there is text to type (G638): with it on over the file list, a pad press opened the on-screen keyboard by itself
    // (VirtualInputModule takes text input for a text field), and the keyboard took the D-pad from the list.
    const bool want = wantsTextInput();
    if (!m_app || want == m_textInput) return;
    m_textInput = want;
    m_app->window().setTextInput(want);
}

bool InGameCodeModule::open(const std::string& file) {
    refreshFiles();
    const std::string name = fs::path(file).filename().string();
    for (size_t i = 0; i < m_files.size(); ++i) {
        if (fs::path(m_files[i]).filename() != name) continue;
        m_selected = i;
        return openPath(m_files[i]);
    }
    // Asked before the first frame (a game's main() opens a script right after show()): the scripts folder
    // is not read yet, so ask again once the game runs.
    if (!m_started) m_pendingOpen = file;
    m_status = "No script named " + name;
    m_statusChanged = true;
    return false;
}

bool InGameCodeModule::openPath(const std::string& path) {
    if (isGraphFile(path)) return openGraphPath(path);
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        m_status = "Cannot read " + fs::path(path).filename().string();
        m_statusChanged = true;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    m_open = path;
    m_buffer.setText(ss.str());
    m_top = 0;
    m_listFocus = false;
    m_runtime.clear();
    checkNow();
    m_status = "Opened " + fs::path(path).filename().string();
    m_statusChanged = true;
    return true;
}

bool InGameCodeModule::save() {
    if (m_open.empty()) {
        m_status = "Nothing is open";
        m_statusChanged = true;
        return false;
    }
    // Written next to it and moved over it, so a crash mid-save leaves the old script whole.
    const std::string temp = m_open + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << m_buffer.text();
        if (!out) {
            m_status = "Could not write " + fs::path(m_open).filename().string();
            m_statusChanged = true;
            return false;
        }
    }
    std::error_code ec;
    fs::rename(temp, m_open, ec);
    if (ec) {
        m_status = "Could not save: " + ec.message();
        m_statusChanged = true;
        return false;
    }
    m_buffer.markSaved();
    m_saveSeq = log::lastSeq();
    m_runtime.clear();
    m_watchRuntimeUntil = m_clock + 4.0; // the script reloads within half a second; its errors show on their lines
    checkNow();
    m_status = "Saved " + fs::path(m_open).filename().string() + (m_static.empty() ? "" : " (" + std::to_string(m_static.size()) + " problem(s))");
    m_statusChanged = true;
    return true;
}

void InGameCodeModule::checkNow() {
    m_static = code::check(code::Lang::Lua, m_buffer.text(), fs::path(m_open).filename().string());
}

void InGameCodeModule::collectRuntime() {
    const std::string name = fs::path(m_open).filename().string();
    for (const log::Problem& p : log::problems())
        if (p.lastSeq > m_saveSeq && p.file == name && p.line > 0 && p.level >= spdlog::level::err) {
            if (m_runtime.emplace(p.line, p.text).second) m_statusChanged = true;
        }
}

std::vector<Diagnostic> InGameCodeModule::problems() const {
    std::vector<Diagnostic> out = m_static;
    for (const auto& [line, text] : m_runtime) {
        Diagnostic d;
        d.source = "lua-runtime";
        d.file = fs::path(m_open).filename().string();
        d.range = { line, 1, line, 1 };
        d.severity = Severity::Error;
        d.message = text;
        out.push_back(std::move(d));
    }
    return out;
}

void InGameCodeModule::build() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running()) return;
    m_doc = ui->loadText(kPage, "in_game_code");
    if (!m_doc) return;
    m_doc.root().listen("click", [this](const ui::ElementEvent& e) {
        if (!e.target) return;
        for (ui::Element t = e.target(); t; t = t.parent()) {
            if (t.hasAttribute("data-f")) {
                m_selected = size_t(std::max(t.attributeInt("data-f", 0), 0));
                if (m_selected < m_files.size()) open(m_files[m_selected]);
                return;
            }
            if (t.hasAttribute("data-l")) {
                m_listFocus = false;
                m_buffer.moveTo(size_t(std::max(t.attributeInt("data-l", 0), 0)), m_buffer.cursorCol());
                m_statusChanged = true;
                return;
            }
        }
    });
    m_doc.hide();
}

void InGameCodeModule::step(Move m) {
    if (m_listFocus) {
        if (m == Move::Up && m_selected > 0) --m_selected;
        if (m == Move::Down && m_selected + 1 < m_files.size()) ++m_selected;
        if (m == Move::Right && !m_open.empty()) m_listFocus = false;
        m_statusChanged = true;
        return;
    }
    switch (m) {
    case Move::Up: m_buffer.up(); break;
    case Move::Down: m_buffer.down(); break;
    case Move::Left: m_buffer.left(); break;
    case Move::Right: m_buffer.right(); break;
    }
}

void InGameCodeModule::pressKey(Key key, uint16_t mods) {
    const bool ctrl = (mods & static_cast<uint16_t>(Mod::Ctrl)) != 0;
    if (ctrl && key == Key::S) {
        save();
        return;
    }
    if (ctrl && key == Key::Z) {
        m_buffer.undo();
        return;
    }
    if (ctrl && key == Key::Y) {
        m_buffer.redo();
        return;
    }
    switch (key) {
    case Key::Escape:
        if (!m_listFocus && !m_open.empty()) m_listFocus = true;
        else show(false);
        m_statusChanged = true;
        return;
    case Key::Up: step(Move::Up); return;
    case Key::Down: step(Move::Down); return;
    case Key::Left: step(Move::Left); return;
    case Key::Right: step(Move::Right); return;
    default: break;
    }
    if (m_listFocus) {
        if (key == Key::Return && m_selected < m_files.size()) open(m_files[m_selected]);
        return;
    }
    switch (key) {
    case Key::Return: m_buffer.newline(); break;
    case Key::Backspace: m_buffer.backspace(); break;
    case Key::Delete: m_buffer.del(); break;
    case Key::Tab: m_buffer.tab(); break;
    case Key::Home: m_buffer.home(); break;
    case Key::End: m_buffer.end(); break;
    case Key::PageUp: m_buffer.pageUp(visibleRows()); break;
    case Key::PageDown: m_buffer.pageDown(visibleRows()); break;
    default: break;
    }
}

void InGameCodeModule::pressPad(PadButton button) {
    switch (button) {
    case PadButton::DpadUp: step(Move::Up); m_held = Move::Up; m_heldValid = true; break;
    case PadButton::DpadDown: step(Move::Down); m_held = Move::Down; m_heldValid = true; break;
    case PadButton::DpadLeft: step(Move::Left); m_held = Move::Left; m_heldValid = true; break;
    case PadButton::DpadRight: step(Move::Right); m_held = Move::Right; m_heldValid = true; break;
    case PadButton::South:
        if (m_listFocus) {
            if (m_selected < m_files.size()) open(m_files[m_selected]);
        } else if (auto* v = m_app ? m_app->getModule<VirtualInputModule>() : nullptr) {
            v->showKeyboard(!v->keyboardShown());
        } else {
            m_status = "No on-screen keyboard in this game: plug in a keyboard";
            m_statusChanged = true;
        }
        break;
    case PadButton::East:
        if (!m_listFocus && !m_open.empty()) {
            if (auto* v = m_app ? m_app->getModule<VirtualInputModule>() : nullptr; v && v->keyboardShown()) v->showKeyboard(false);
            else m_listFocus = true;
        } else show(false);
        m_statusChanged = true;
        break;
    case PadButton::West: save(); break;
    case PadButton::North: m_buffer.undo(); break;
    case PadButton::LeftShoulder: if (!m_listFocus) m_buffer.pageUp(visibleRows()); break;
    case PadButton::RightShoulder: if (!m_listFocus) m_buffer.pageDown(visibleRows()); break;
    case PadButton::Back: show(false); break;
    default: break;
    }
    if (m_heldValid && (button == PadButton::DpadUp || button == PadButton::DpadDown || button == PadButton::DpadLeft || button == PadButton::DpadRight)) {
        m_heldFor = 0.0;
        m_nextRepeat = 0.4;
    }
}

bool InGameCodeModule::keyboardTakes(const InputEvent& e, bool keyboardHasPad) {
    return keyboardHasPad && (e.type == EventType::PadButtonDown || e.type == EventType::PadButtonUp);
}

void InGameCodeModule::onInput(const InputEvent& e) {
    if (!m_shown) return;
    if (graphOpen()) {
        // A graph is open: its keys and the pad's sticks and buttons (see the top of the header).
        switch (e.type) {
        case EventType::KeyDown:
            if (e.key == Key::Escape) closeGraph();
            else if (e.key == Key::S && (e.mods & static_cast<uint16_t>(Mod::Ctrl)) != 0) saveGraph();
            else if (e.key == Key::Delete && m_graphEditor) m_graphEditor->removeSelected();
            break;
        case EventType::PadButtonDown: graphPad(e.padButton, true); break;
        case EventType::PadButtonUp: graphPad(e.padButton, false); break;
        case EventType::PadAxisMove:
            m_padUsed = true;
            if (e.padAxis == PadAxis::LeftX) m_pointer.stick.x = e.value;
            else if (e.padAxis == PadAxis::LeftY) m_pointer.stick.y = e.value;
            else if (e.padAxis == PadAxis::RightX) m_rightStick.x = e.value;
            else if (e.padAxis == PadAxis::RightY) m_rightStick.y = e.value;
            else if (e.padAxis == PadAxis::LeftTrigger) m_zoomOut = e.value;
            else if (e.padAxis == PadAxis::RightTrigger) m_zoomIn = e.value;
            break;
        default: break; // typed text goes to the value being typed in the editor's page, not the script
        }
        return;
    }
    // The on-screen keyboard has the pad (VirtualInputModule::padHasKeyboard): every pad button is the keyboard's (A
    // types the key under its cursor, B is Backspace, the D-pad moves its cursor). G682: A also toggled the keyboard
    // here on the same press, so it typed the key and closed.
    {
        auto* v = m_app ? m_app->getModule<VirtualInputModule>() : nullptr;
        if (keyboardTakes(e, v && v->padHasKeyboard())) {
            m_heldValid = false;
            return;
        }
    }
    switch (e.type) {
    case EventType::KeyDown: pressKey(e.key, e.mods); break;
    case EventType::TextInput:
        if (!m_listFocus && !m_open.empty()) m_buffer.insert(e.text);
        break;
    case EventType::PadButtonDown: pressPad(e.padButton); break;
    case EventType::PadButtonUp:
        if (e.padButton == PadButton::DpadUp || e.padButton == PadButton::DpadDown || e.padButton == PadButton::DpadLeft || e.padButton == PadButton::DpadRight) m_heldValid = false;
        break;
    default: break;
    }
}

void InGameCodeModule::frameStart(const UpdateContext& ctx) {
    bindLua();
    m_clock += double(ctx.dt);
    if (!m_started) {
        m_started = true;
        // show() before the first frame (from main()) ran before init: the window and the controls are reachable only now.
        if (m_shown) {
            m_app->window().setTextInput(false); // known state: then on only where there is text to type
            m_textInput = false;
            syncTextInput();
            setGameInput(false);
        }
    }
    if (!m_shown) return;
    // Shown before the page system ran (show() in main()): build the page now.
    if (!m_doc) {
        build();
        if (m_doc) {
            m_doc.show();
            m_doc.toFront();
            if (auto* v = m_app->getModule<VirtualInputModule>()) v->raise();
            m_drawnSerial = 0;
            m_statusChanged = true;
        }
    }
    // The game's own pages (a HUD hint that shows again) must not cover the editor: keep it on top, the keyboard over it.
    if (m_doc && m_clock >= m_nextRaise && !graphOpen()) { // an open graph is raised in renderUi, after the game's own scripts ran
        m_nextRaise = m_clock + 0.25;
        if (m_graphEditor) m_graphEditor->raise(); // an open graph over the game, the hint over it
        m_doc.toFront();
        if (auto* v = m_app->getModule<VirtualInputModule>()) v->raise();
    }
    if (!m_pendingOpen.empty()) {
        const std::string file = std::move(m_pendingOpen);
        m_pendingOpen.clear();
        open(file);
    }
    if (m_heldValid) {
        m_heldFor += double(ctx.dt);
        if (m_heldFor >= m_nextRepeat) {
            m_nextRepeat = m_heldFor + 0.06;
            step(m_held);
        }
    }
    syncTextInput(); // the list was left or picked again (G638)
    if (graphOpen()) updateGraph(ctx.dt);
    if (m_clock < m_watchRuntimeUntil && !m_open.empty()) collectRuntime();
    // Typing: check again a moment after the last change.
    if (m_buffer.serial() != m_seenSerial) {
        m_seenSerial = m_buffer.serial();
        m_lastChange = m_clock;
        m_drawnSerial = 0;
    } else if (m_lastChange > 0.0 && m_clock - m_lastChange > 0.7 && !m_open.empty() && m_buffer.dirty()) {
        m_lastChange = 0.0;
        checkNow();
        m_drawnSerial = 0;
    }
    redraw();
}

void InGameCodeModule::redraw() {
    if (!m_doc) {
        build();
        if (!m_doc) return;
        m_doc.show();
    }
    const unsigned stamp = m_buffer.serial() * 31u + unsigned(m_selected) * 7u + (m_listFocus ? 1u : 0u) + unsigned(m_static.size()) * 13u + unsigned(m_runtime.size()) * 17u;
    if (m_drawnSerial == stamp && !m_statusChanged) return;
    m_drawnSerial = stamp;
    m_statusChanged = false;

    // Keep the cursor in view.
    const size_t rows = visibleRows();
    if (m_buffer.cursorLine() < m_top) m_top = m_buffer.cursorLine();
    if (m_buffer.cursorLine() >= m_top + rows) m_top = m_buffer.cursorLine() + 1 - rows;

    if (ui::Element title = m_doc.find("ictitle"))
        title.setText(m_open.empty() ? "Code: pick a script" : "Code: " + fs::path(m_open).filename().string() + (m_buffer.dirty() ? "  (not saved)" : ""));

    if (ui::Element list = m_doc.find("iclist")) {
        std::string markup;
        for (size_t i = 0; i < m_files.size(); ++i) {
            const bool graph = isGraphFile(m_files[i]);
            std::string name = fs::path(m_files[i]).filename().string();
            if (graph) name = name.substr(0, name.size() - 11); // "door" for door.graph.json
            if (graph && (i == 0 || !isGraphFile(m_files[i - 1]))) markup += "<div class=\"lh\">Node graphs</div>";
            const bool open = m_files[i] == m_open || m_files[i] == m_graphFile;
            markup += "<div class=\"lf" + std::string(i == m_selected ? " sel" : "") + (open ? " open" : "") + "\" data-f=\"" + std::to_string(i) + "\">" + escapeRmlText(name) + "</div>";
        }
        if (m_files.empty()) markup = "<div class=\"lf\">no scripts in this game</div>";
        list.setMarkup(markup);
        list.setClass("focus", m_listFocus);
    }

    if (ui::Element codeEl = m_doc.find("iccode")) {
        std::string markup;
        std::set<int> errLines;
        for (const Diagnostic& d : problems()) errLines.insert(d.range.line);
        code::State state;
        std::vector<code::Span> spans;
        char no[32];
        for (size_t i = 0; i < std::min(m_buffer.lineCount(), m_top + rows); ++i) {
            spans.clear();
            code::highlightLine(code::Lang::Lua, m_buffer.line(i), state, spans);
            if (i < m_top) continue;
            std::snprintf(no, sizeof(no), "%4zu ", i + 1);
            const bool cur = !m_listFocus && i == m_buffer.cursorLine();
            markup += "<div class=\"ln" + std::string(errLines.count(int(i) + 1) ? " err" : "") + "\" data-l=\"" + std::to_string(i) + "\"><span class=\"no\">" + keepSpaces(no) + "</span>" +
                      lineMarkup(m_buffer.line(i), spans, cur ? long(m_buffer.cursorCol()) : -1) + "</div>";
        }
        if (m_open.empty()) markup = "<div class=\"ln\"><span class=\"no\">Pick a script on the left (A).</span></div>";
        codeEl.setMarkup(markup);
        codeEl.setClass("focus", !m_listFocus);
    }

    if (ui::Element status = m_doc.find("icstatus")) {
        std::string text = m_status;
        for (const Diagnostic& d : problems())
            if (d.range.line == int(m_buffer.cursorLine()) + 1) {
                text = "Line " + std::to_string(d.range.line) + ": " + d.message;
                break;
            }
        status.setText(text);
    }
}

InGameCodeModule::InGameCodeModule() = default;
InGameCodeModule::~InGameCodeModule() = default;

// ---------------------------------------------------------------- node graphs

bool InGameCodeModule::openGraphPath(const std::string& path) {
    const std::string name = fs::path(path).filename().string();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        m_status = "Cannot read " + name;
        m_statusChanged = true;
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        m_graph = NodeGraph::fromJson(text, name);
    } catch (const std::exception& e) {
        m_status = "Cannot read " + name + ": " + e.what();
        m_statusChanged = true;
        return false;
    }
    m_graphFile = path;
    m_graphDirty = false;
    m_pointerDown = false;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    // The blocks it can use: every binding the game's Lua has, as the Node Graph tab offers them.
    if (!m_library)
        m_library = std::make_shared<NodeLibrary>(scripts && scripts->hasVm() ? editor::graphLibrary(scripts->vm().apiFunctions(), scripts->vm().apiEvents())
                                                                              : NodeLibrary::fromNodes({}));
    auto* pages = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (pages && pages->running()) {
        if (!m_graphEditor) m_graphEditor = std::make_unique<ui::GraphEditor>();
        m_graphEditor->attach(*pages);
        m_graphEditor->open(&m_graph, m_library.get(), name.substr(0, name.size() - 11));
        CompileOptions options;
        options.source = "graph:" + name.substr(0, name.size() - 11);
        const CompiledGraph compiled = compileGraph(m_graph, *m_library, options);
        m_graphEditor->setCompiled(compiled, compiled.lua);
    }
    // The on-screen keyboard would take the pad's buttons and stick: a graph is changed with the pointer and its - / + buttons.
    if (auto* keys = m_app ? m_app->getModule<VirtualInputModule>() : nullptr) keys->showKeyboard(false);
    if (m_graphEditor) m_graphEditor->raise();
    if (m_doc) {
        m_doc.toFront();
        if (ui::Element ic = m_doc.find("ic")) ic.setClass("off", true); // the list and the text wait behind the graph
        if (ui::Element hint = m_doc.find("ghint")) hint.setClass("on", true);
    }
    m_status = "Opened " + name;
    m_statusChanged = true;
    return true;
}

bool InGameCodeModule::saveGraph() {
    if (m_graphFile.empty()) {
        m_status = "No graph is open";
        m_statusChanged = true;
        return false;
    }
    const std::string name = fs::path(m_graphFile).filename().string();
    // Next to it and moved over it, as a script: a crash mid-save leaves the old graph whole.
    const std::string temp = m_graphFile + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << m_graph.toJson();
        if (!out) {
            m_status = "Could not write " + name;
            m_statusChanged = true;
            return false;
        }
    }
    std::error_code ec;
    fs::rename(temp, m_graphFile, ec);
    if (ec) {
        m_status = "Could not save: " + ec.message();
        m_statusChanged = true;
        return false;
    }
    m_graphDirty = false;
    m_status = "Saved " + name + ": the game runs it again";
    m_statusChanged = true;
    return true;
}

void InGameCodeModule::closeGraph() {
    if (m_graphFile.empty()) return;
    if (m_pointerDown && m_app) m_app->window().injectMouseButton(MouseButton::Left, false);
    m_pointerDown = false;
    if (m_graphEditor) m_graphEditor->close();
    m_status = m_graphDirty ? "Closed " + fs::path(m_graphFile).filename().string() + " without saving (X saves next time)" : "";
    m_graphFile.clear();
    m_graph = NodeGraph();
    m_listFocus = true;
    if (m_doc) {
        if (ui::Element ic = m_doc.find("ic")) ic.setClass("off", false);
        if (ui::Element hint = m_doc.find("ghint")) hint.setClass("on", false);
    }
    m_drawnSerial = 0;
    m_statusChanged = true;
}

bool InGameCodeModule::graphPad(PadButton button, bool down) {
    m_padUsed = true;
    switch (button) {
    case PadButton::South: // A: the pointer's button, held to drag
        if (down != m_pointerDown && m_app) {
            if (m_pointer.at.x >= 0.0f) m_app->window().warpMouse(m_pointer.at.x, m_pointer.at.y);
            m_app->window().injectMouseButton(MouseButton::Left, down);
            m_pointerDown = down;
        }
        return true;
    case PadButton::East: // B: back to the list
        if (down) closeGraph();
        return true;
    case PadButton::West: // X: save
        if (down) saveGraph();
        return true;
    case PadButton::North: // Y: everything in view
        if (down && m_graphEditor) m_graphEditor->showAll();
        return true;
    case PadButton::Back: // Back: close the editor altogether
        if (down) {
            closeGraph();
            show(false);
        }
        return true;
    default: return true; // nothing else reaches the list or the game behind the graph
    }
}

void InGameCodeModule::updateGraph(float dt) {
    if (!m_graphEditor || !m_graphEditor->isOpen() || !m_app) return;
    if (auto* keys = m_app->getModule<VirtualInputModule>(); keys && keys->keyboardShown()) keys->showKeyboard(false); // it opens itself on a pad
    Window& window = m_app->window();
    const auto& mouse = window.mouseState();
    // The pad's pointer starts where the mouse is and moves the real mouse, so the page can't tell them apart.
    if (PadPointer::push(m_pointer.stick, m_pointer.deadZone) == glm::vec2(0.0f)) m_pointer.at = glm::vec2(mouse.x, mouse.y);
    else if (m_pointer.step(dt, ui::overlay::displaySize())) window.warpMouse(m_pointer.at.x, m_pointer.at.y);
    // The right stick pushes the view the way it points (the graph slides the other way); the triggers zoom at the pointer.
    // Only with the pointer on the graph, as the sandbox does: zooming about a point off it slid the blocks out of sight.
    const glm::vec2 view = PadPointer::push(m_rightStick, m_pointer.deadZone);
    const bool onGraph = m_graphEditor->contains(glm::vec2(mouse.x, mouse.y));
    if (onGraph && view != glm::vec2(0.0f)) m_graphEditor->pan(-view * (900.0f * dt));
    if (const float zoom = m_zoomIn - m_zoomOut; onGraph && std::abs(zoom) > 0.1f)
        m_graphEditor->zoom(zoom * 2.0f * dt, glm::vec2(mouse.x, mouse.y)); // two steps a second: slow enough to stop where wanted
    const ui::GraphEditor::Result r = m_graphEditor->update(dt, glm::vec2(mouse.x, mouse.y), mouse.leftButtonDown);
    if (r == ui::GraphEditor::Result::Changed) {
        m_graphDirty = true;
        CompileOptions options;
        const std::string name = fs::path(m_graphFile).filename().string();
        options.source = "graph:" + name.substr(0, name.size() - 11);
        const CompiledGraph compiled = compileGraph(m_graph, *m_library, options);
        m_graphEditor->setCompiled(compiled, compiled.lua); // its problems show on the blocks at once
    } else if (r == ui::GraphEditor::Result::Moved) {
        m_graphDirty = true;
    } else if (r == ui::GraphEditor::Result::Closed) {
        closeGraph();
    }
}

void InGameCodeModule::renderUi() {
    if (!m_shown || !graphOpen()) return;
    // The graph over the game, the hint over it, every frame and after the game's scripts ran: a game hint that comes to
    // the front in its own update (the starter game's pad prompt) covered the graph when it was raised earlier in the frame.
    if (m_graphEditor) m_graphEditor->raise();
    if (m_doc) m_doc.toFront();
    if (auto* v = m_app ? m_app->getModule<VirtualInputModule>() : nullptr) v->raise();
    if (!m_padUsed) return;
    // A ring where the pad points: phones and TVs draw no mouse pointer (filled while A is held).
    namespace ov = ui::overlay;
    constexpr auto rgba = [](uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return (a << 24) | (b << 16) | (g << 8) | r; };
    const float k = ov::scale();
    const glm::vec2 c = ov::mousePos();
    ov::circle(c, 15.0f * k, 6.0f * k, rgba(20, 20, 30, 220));
    ov::circle(c, 15.0f * k, 3.0f * k, rgba(255, 230, 120, 255));
    if (m_pointerDown) ov::circleFilled(c, 8.0f * k, rgba(255, 230, 120, 255));
}

void InGameCodeModule::shutdown() {
    closeGraph();
    if (m_graphEditor) m_graphEditor->detach();
    if (m_shown) setGameInput(true);
    m_shown = false;
    if (m_doc) m_doc.close();
}

void InGameCodeModule::bindLua() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (m_luaBound || !scripts || !scripts->hasVm()) return;
    m_luaBound = true;
    ScriptVM& vm = scripts->vm();
    vm.registerFunction("codeedit", "show", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) show(lua_toboolean(L, 1));
        lua_pushboolean(L, m_shown);
        return 1;
    });
    vm.registerFunction("codeedit", "toggle", [this](lua_State* L) {
        show(!m_shown);
        lua_pushboolean(L, m_shown);
        return 1;
    });
    vm.registerFunction("codeedit", "shown", [this](lua_State* L) {
        lua_pushboolean(L, m_shown);
        return 1;
    });
    vm.registerFunction("codeedit", "open", [this](lua_State* L) {
        const bool ok = open(luaL_checkstring(L, 1));
        if (ok) show(true);
        lua_pushboolean(L, ok);
        return 1;
    });
    vm.registerFunction("codeedit", "save", [this](lua_State* L) {
        lua_pushboolean(L, save());
        return 1;
    });
}

} // namespace khy
