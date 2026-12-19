// Game panels (G497, docs/EDITOR.md "Game panels"): the editor panels a project adds from its own C++ (khy::EditorPanel)
// or Lua (editor.panel), and the editor's own panels that only one kind of game uses (Weapon Styles), shown only in a
// project whose game.json lists them. The engine's panels stay general; a game's own tools need no engine rebuild.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorPanels.h"
#include "khy/EditorProps.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/GameManifest.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ScriptVM.h"
#include "khy/TuneScript.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <variant>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {
// The editor's own windows that are opt-in panels, by optInEditorPanels() name.
struct OptInWindow {
    const char* window; // editor_windows id
    const char* name;   // game.json "editorPanels" entry
};
constexpr OptInWindow kOptInWindows[] = {
    { editor_windows::kWeaponStyles, "weaponStyles" },
};

// The prefs key that keeps a game panel open or closed.
std::string gamePanelKey(const std::string& id) { return "game:" + id; }

// The tune settings under a script panel's key, as Inspector rows (the same as a script's own Settings rows, G140).
std::vector<editor::Prop> gamePanelSettings(ScriptTune& tune, const std::string& prefix) {
    using editor::Prop;
    using editor::PropKind;
    using editor::PropValue;
    std::vector<Prop> out;
    ScriptTune* t = &tune;
    for (const Tunable& s : tune.list) {
        if (!tuneKeyInPanel(s.key, prefix)) continue;
        const std::string key = s.key;
        Prop p;
        p.section = "Settings";
        p.name = s.label.empty() ? s.key : s.label;
        p.kept = "Saved in tuning.json next to game.json; the game uses it at once.";
        if (s.kind == Tunable::Kind::Text) {
            p.kind = PropKind::Text;
            p.choices = s.choices;
            p.get = [t, key] {
                const Tunable* now = t->find(key);
                return PropValue(now ? now->text : std::string());
            };
            p.set = [t, key](const PropValue& v) {
                if (std::holds_alternative<std::string>(v)) t->setText(key, std::get<std::string>(v));
            };
            p.tip = (s.hint.empty() ? std::string() : s.hint + " ") + "tune.text(\"" + key + "\").";
        } else {
            const bool flag = s.kind == Tunable::Kind::Flag;
            p.kind = flag ? PropKind::Bool : PropKind::Float;
            p.min = float(s.min);
            p.max = float(s.max);
            p.speed = float((s.max - s.min) / 200.0);
            p.get = [t, key, flag] {
                const Tunable* now = t->find(key);
                const double v = now ? now->value : 0.0;
                return flag ? PropValue(v != 0.0) : PropValue(float(v));
            };
            p.set = [t, key, flag](const PropValue& v) {
                double to = 0.0;
                if (flag) to = std::holds_alternative<bool>(v) && std::get<bool>(v) ? 1.0 : 0.0;
                else if (std::holds_alternative<float>(v)) to = double(std::get<float>(v));
                else if (std::holds_alternative<int>(v)) to = double(std::get<int>(v));
                t->set(key, to);
            };
            p.tip = (s.hint.empty() ? std::string() : s.hint + " ") + "tune." + (flag ? "flag" : "number") + "(\"" + key + "\").";
        }
        out.push_back(std::move(p));
    }
    return out;
}
} // namespace

bool EditorModule::optInPanelWanted(const char* name) {
    // The project's game.json, read again when the project changes or every few seconds (Game settings may have ticked one).
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string folder = scripts ? scripts->projectFolder() : std::string();
    if (folder != m_panelListFor || ++m_panelListAge > 180) {
        m_panelListFor = folder;
        m_panelListAge = 0;
        m_panelList = currentProjectManifest(folder).editorPanels;
    }
    return std::find(m_panelList.begin(), m_panelList.end(), name) != m_panelList.end();
}

bool EditorModule::windowWanted(const char* window) {
    for (const OptInWindow& w : kOptInWindows)
        if (std::strcmp(w.window, window) == 0) return optInPanelWanted(w.name);
    return true;
}

void EditorModule::gamePanels() {
    if (!m_app) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    const float fs = gui::fontSize();
    auto windowOf = [&](const std::string& id, const std::string& title, auto&& body) {
        const std::string key = gamePanelKey(id);
        const auto open = m_prefs.panels.find(key);
        if (open == m_prefs.panels.end() || !open->second) return;
        bool stays = true;
        const std::string label = std::string(ui::utf8(tb::Puzzle).s) + "  " + title + "###GamePanel." + id;
        gui::setNextWindowSize(glm::vec2(fs * 22.0f, fs * 18.0f), gui::Cond::FirstUseEver);
        if (gui::begin(label.c_str(), &stays)) body();
        gui::end();
        if (!stays) {
            m_prefs.panels[key] = false;
            editor::savePrefs(m_prefs);
        }
    };
    // From the game's C++.
    for (EditorPanel* p : editorPanels()) {
        const std::string id = p->id();
        windowOf(id, p->title(), [&] {
            try {
                p->draw(*m_app);
            } catch (const std::exception& e) {
                const std::string why = "This panel's code stopped: " + std::string(e.what());
                ui::message(ui::Colour::Bad, why.c_str());
            }
        });
    }
    // From the game's Lua.
    if (!scripts) return;
    for (const ScriptPanel& p : scripts->scriptPanels().list) {
        windowOf(p.id, p.title, [&] {
            gui::pushTextWrapPos(0.0f);
            for (const std::string& line : p.notes) gui::textUnformatted(line.c_str());
            gui::popTextWrapPos();
            if (!p.notes.empty()) ui::gap();
            std::vector<editor::Prop> rows;
            if (ScriptTune* tune = scripts->tuning(); tune && !p.settings.empty()) rows = gamePanelSettings(*tune, p.settings);
            if (!rows.empty()) propertyGrid(rows, p.title);
            else if (!p.settings.empty()) {
                const std::string none = "No settings under \"" + p.settings + "\" yet: tune.number(\"" + p.settings +
                                         ".speed\", ...) and the like in a script put them here.";
                gui::pushTextWrapPos(0.0f);
                gui::textDisabled("%s", none.c_str());
                gui::popTextWrapPos();
            }
            for (const std::string& b : p.buttons) {
                const std::string tip = "Runs hook \"EditorPanel\"(\"" + p.id + "\", \"" + b + "\") in the game's scripts.";
                const std::string label = b + "##" + p.id;
                if (ui::button(tb::PlayerPlay, label.c_str(), tip.c_str())) scripts->vm().callHook("EditorPanel", p.id, b);
            }
            gui::textDisabled("From %s (editor.panel)", p.source.c_str());
        });
    }
}

void EditorModule::gamePanelsMenu() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!ui::beginMenu(tb::Puzzle, "Game Panels",
                       "The panels this game adds to the editor from its own C++ (khy::EditorPanel) or Lua (editor.panel): its own "
                       "tools, without an engine rebuild. See the manual's Game panels."))
        return;
    bool any = false;
    auto row = [&](const std::string& id, const std::string& title, const std::string& tip) {
        any = true;
        const std::string key = gamePanelKey(id);
        const bool open = m_prefs.panels.count(key) && m_prefs.panels[key];
        gui::pushId(id.c_str());
        if (ui::menuItem(tb::Puzzle, title.c_str(), "", open, tip.empty() ? "One of this game's own panels." : tip.c_str())) {
            m_prefs.panels[key] = !open;
            editor::savePrefs(m_prefs);
            if (m_view != Workspace::Scene && m_view != Workspace::Assets) openView(Workspace::Scene); // they show in the scene views
        }
        gui::popId();
    };
    for (EditorPanel* p : editorPanels()) row(p->id(), p->title(), p->tip());
    if (scripts)
        for (const ScriptPanel& p : scripts->scriptPanels().list) row(p.id, p.title, p.tip.empty() ? "From " + p.source + " (editor.panel)." : p.tip);
    if (!any) gui::textDisabled("This game adds none (editor.panel{...} in a script, or a khy::EditorPanel in its C++)");
    gui::endMenu();
}

void EditorModule::editorPanelsSettings(const std::string& folder) {
    const std::vector<OptInPanel>& all = optInEditorPanels();
    size_t on = 0;
    for (const OptInPanel& p : all) on += optInPanelWanted(p.name) ? 1 : 0;
    char summary[32];
    std::snprintf(summary, sizeof summary, "%zu of %zu", on, all.size());
    if (!ui::section(tb::Puzzle, "Editor panels", false,
                     "The editor's panels for one kind of game, shown only in a project that ticks them here (game.json \"editorPanels\"). "
                     "A game's own panels come from its C++ or Lua (the manual's Game panels) and need nothing here.",
                     summary))
        return;
    for (const OptInPanel& p : all) {
        bool wanted = optInPanelWanted(p.name);
        gui::pushId(p.name);
        if (gui::checkbox(p.title, &wanted)) {
            const std::string name = p.name;
            const bool ok = setGameJsonPanel(folder, name, wanted);
            m_panelListFor.clear(); // read game.json again
            m_status = ok ? std::string(p.title) + (wanted ? " is shown in this project (game.json \"editorPanels\")." : " is hidden in this project.")
                          : "game.json is not a JSON object, so it was not changed: fix it in the Code view first.";
            m_statusUntil = float(gui::time()) + 4.0f;
        }
        ui::explain(p.title, p.what);
        gui::popId();
    }
    ui::endSection();
}

} // namespace khy
