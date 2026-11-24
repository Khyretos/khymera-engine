// The live link (LiveLinkModule.h).
#include "LiveLinkModule.h"
#include "kke/Parse.h"

#include "../ProjectList.h"
#include "../live/LiveServer.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorShell.h"
#include "kke/EditorUi.h"
#include "kke/InputDevices.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"
#include "kke/ScriptVM.h"
#include "kke/modules/EditorModule.h"
#include "kke/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <sstream>
#include <thread>
#include <string>
#include <utility>

namespace kke {

using json = nlohmann::json;

namespace {

const char* levelName(spdlog::level::level_enum l) {
    switch (l) {
    case spdlog::level::warn: return "warning";
    case spdlog::level::err: return "error";
    case spdlog::level::critical: return "critical";
    case spdlog::level::debug: return "debug";
    case spdlog::level::trace: return "trace";
    default: return "info";
    }
}

json entryJson(const log::Entry& e) { return { { "level", levelName(e.level) }, { "module", e.module }, { "text", e.text } }; }

std::string fail(const std::string& why) { return json{ { "ok", false }, { "error", why } }.dump(); }

} // namespace

LiveLinkModule::LiveLinkModule() = default;
LiveLinkModule::~LiveLinkModule() = default;

uint16_t LiveLinkModule::port() const { return m_server ? m_server->port() : 0; }

void LiveLinkModule::init(Application& app) {
    m_app = &app;
    const char* v = dev::env("KKE_LIVE");
    uint16_t first = live::kDefaultPort;
    const bool asked = v && kke::toInt(v) > 1;
    if (asked) first = static_cast<uint16_t>(kke::toInt(v)); // KKE_LIVE=<port>
    auto server = std::make_unique<live::LiveServer>();
    std::string error;
    if (asked) {
        // A port asked for by name is that port or nothing (a test talks to it: another port would answer for the wrong
        // window). The launcher that started this project may still hold it for a moment while it closes: wait up to 5 s.
        bool ok = server->listen(first, 1, &error);
        for (int tries = 0; !ok && tries < 50; ++tries) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            ok = server->listen(first, 1, &error);
        }
        if (!ok) {
            log::get(name())->error("live link: port {} was asked for (KKE_LIVE) but is taken: {}. Close the other editor or game "
                                    "that has it, or ask for another port.",
                                    first, error);
            return;
        }
    } else if (!server->listen(first, live::kPortsTried, &error)) {
        log::get(name())->warn("not listening: {}", error);
        return;
    }
    log::get(name())->info("live link on 127.0.0.1:{} (./kke live ping)", server->port());
    m_server = std::move(server);
}

void LiveLinkModule::shutdown() { m_server.reset(); }

void LiveLinkModule::answer(uint64_t client, const std::string& line) {
    if (m_server && m_server->reply(client, line)) return;
    m_answers.emplace_back(client, line);
}

void LiveLinkModule::frameStart(const UpdateContext& ctx) {
    ++m_frame;
    if (m_server)
        for (live::Request& r : m_server->poll()) {
            const std::string reply = handle(r.client, r.line);
            if (!reply.empty()) answer(r.client, reply);
        }
    finishPending(ctx.dt);
}

void LiveLinkModule::finishPending(double dt) {
    for (Pending& p : m_pending) {
        --p.frames;
        p.seconds -= dt;
    }
    // A pointer is ready once the editor found the control or gave up (ui::point waits five seconds).
    auto ready = [](const Pending& p) {
        if (p.what == "point") return p.frames <= 0 && (ui::pointState() != ui::PointState::Waiting || p.seconds <= -6.0);
        return p.frames <= 0 && p.seconds <= 0.0;
    };
    for (const Pending& p : m_pending) {
        if (!ready(p)) continue;
        if (p.what == "keyup") {
            m_app->window().injectKey(static_cast<Key>(p.key), false);
            answer(p.client, json{ { "ok", true }, { "key", keyName(static_cast<Key>(p.key)) }, { "game_input", p.handedOver ? "turned on (the editor had the keys)" : "already the game's" } }.dump());
            continue;
        }
        if (p.what == "point") {
            const ui::PointState st = ui::pointState();
            if (st == ui::PointState::Shown || st == ui::PointState::Done) {
                answer(p.client, json{ { "ok", true }, { "pointing_at", ui::pointedAt() } }.dump());
            } else {
                json near = json::array();
                for (const std::string& n : ui::controlsOnScreen())
                    if (near.size() < 80 && std::find(near.begin(), near.end(), n) == near.end()) near.push_back(n);
                answer(p.client, json{ { "ok", false },
                                       { "error", "nothing on screen is called that: open its panel or menu first (command view.<panel>), then point again" },
                                       { "on_screen", near } }.dump());
            }
            continue;
        }
        // What the code printed (the Scripts module's lines) and any problem logged meanwhile.
        json output = json::array(), problems = json::array();
        for (const log::Entry& e : log::entriesSince(p.afterSeq)) {
            if (e.level >= spdlog::level::warn) problems.push_back(entryJson(e));
            else if (e.module == "Scripts") output.push_back(e.text.rfind("live: ", 0) == 0 ? e.text.substr(6) : e.text);
        }
        answer(p.client, json{ { "ok", problems.empty() }, { "output", output }, { "problems", problems } }.dump());
    }
    m_pending.erase(std::remove_if(m_pending.begin(), m_pending.end(), ready), m_pending.end());
}

std::string LiveLinkModule::handle(uint64_t client, const std::string& line) {
    json req;
    try {
        req = json::parse(line);
    } catch (const json::exception&) {
        return fail("not JSON: send {\"what\":\"ping\"}");
    }
    if (!req.is_object() || !req.contains("what") || !req["what"].is_string())
        return fail("give \"what\": ping, lua, command, objects, select, point, controls, key, shot, problems, log, open or quit");
    const std::string what = req["what"].get<std::string>();
    const std::string arg = req.contains("arg") && req["arg"].is_string() ? req["arg"].get<std::string>() : std::string();
    Application& app = *m_app;
    auto* editor = app.getModule<EditorModule>();

    // What the editor shows now: its view and what is picked (every editor answer carries it).
    auto editorState = [editor](json& r) {
        if (!editor) return;
        static constexpr const char* kViews[] = { "scene", "code", "graph", "procedural", "animation", "assets", "ui" };
        static_assert(std::size(kViews) == size_t(EditorModule::Workspace::Count), "one name per editor view");
        r["view"] = kViews[size_t(editor->workspace())];
        r["selected"] = editor->selectedTitle();
    };
    if (what == "ping") {
        const char* project = dev::env("KKE_PROJECT_DIR");
        json r = { { "ok", true }, { "program", app.window().title() }, { "frame", m_frame }, { "port", port() },
                   { "editor", editor && editor->open() }, { "paused", app.isPaused() } };
        editorState(r);
        if (project && *project) r["project"] = project;
        if (auto* scripts = app.getModule<ScriptModule>()) r["game_folder"] = scripts->gameFolder();
        return r.dump();
    }
    if (what == "lua") {
        auto* scripts = app.getModule<ScriptModule>();
        if (!scripts) return fail("this program has no Lua (no Scripts module)");
        if (arg.empty()) return fail("give the Lua to run in \"arg\"");
        const uint64_t seq = log::lastSeq();
        scripts->vm().runString(arg, "live");
        // The answer once the log thread has written what it printed (a few frames, at least 0.1 s).
        m_pending.push_back({ client, 3, 0.1, seq, what });
        return {};
    }
    if (what == "command") {
        if (!editor) return fail("no editor in this program (a shipping build?)");
        if (arg.empty() || arg == "list") {
            json list = json::array();
            for (const editor::Command& c : editor->commands().all())
                list.push_back({ { "id", c.id }, { "title", c.category.empty() ? c.title : c.category + ": " + c.title }, { "tip", c.tip },
                                 { "enabled", editor->commands().isEnabled(c) } });
            // Steps that take a value: not in the palette, but run the same way (tests and pictures use them).
            const json steps = json::array({
                json{ { "id", "workspace.scene|code|graph|procedural|animation|assets|ui" }, { "tip", "go to that view (also in the list above)" } },
                json{ { "id", "scene.click=0.5:0.5" }, { "tip", "a left click in the scene view at that share of its width and height: picks what is there" } },
                json{ { "id", "scene.frame" }, { "tip", "the camera frames the picked thing (F)" } },
                json{ { "id", "asset.forward=+x|-x|+y|-y|+z|-z" }, { "tip", "the picked model's forward axis (Assets view), saved in interactions.json" } },
                json{ { "id", "asset.up=+y" }, { "tip", "the picked model's up axis" } },
                json{ { "id", "asset.addGrip" }, { "tip", "a grip (where a hand holds it) on the picked model" } },
                json{ { "id", "code.type=TEXT" }, { "tip", "types TEXT into the open Code file at the cursor" } },
                json{ { "id", "code.complete" }, { "tip", "takes the first autocomplete choice" } },
                json{ { "id", "code.save" }, { "tip", "saves the open Code file" } },
            });
            return json{ { "ok", true }, { "commands", list }, { "steps", steps },
                         { "hint", "the editor makes its commands once it has been open; command editor.open first. select NAME picks a thing first" } }.dump();
        }
        if (arg == "editor.open") {
            editor->setOpen(true);
            return json{ { "ok", true } }.dump();
        }
        if (arg == "editor.close") {
            editor->setOpen(false);
            return json{ { "ok", true } }.dump();
        }
        const bool step = arg.find('=') != std::string::npos || arg.rfind("asset.", 0) == 0 || arg.rfind("code.", 0) == 0;
        if (!step && !editor->commands().find(arg)) return fail("no command '" + arg + "' (command list shows them; open the editor first)");
        if (!editor->runCommand(arg))
            return fail(arg.rfind("asset.", 0) == 0 ? "'" + arg + "' did not run: select a model first (select NAME)" : "'" + arg + "' did not run (is it enabled?)");
        json r = { { "ok", true } };
        editorState(r);
        return r.dump();
    }
    if (what == "objects") { // the scene tree's rows: what select can pick
        if (!editor) return fail("no editor in this program (a shipping build?)");
        static constexpr const char* kKinds[] = { "camera", "look", "light", "model", "body", "probes", "portal", "effect",
                                                  "particles", "sound", "script", "event", "mesh", "soft", "module" };
        std::string want = arg;
        std::transform(want.begin(), want.end(), want.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        json rows = json::array();
        size_t total = 0;
        for (const EditorModule::Item& it : editor->outline()) {
            std::string low = it.label;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const size_t k = size_t(it.kind);
            const char* kind = k < std::size(kKinds) ? kKinds[k] : "other";
            const bool byKind = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const char* n) { return want == n; }) != std::end(kKinds);
            if (byKind ? want != kind : low.find(want) == std::string::npos) continue; // "model": every model; "" every row
            if (++total > 300) continue; // the first 300; a filter finds the rest
            rows.push_back({ { "name", it.label }, { "kind", kind } });
        }
        json r = { { "ok", true }, { "objects", rows }, { "count", total } };
        editorState(r);
        return r.dump();
    }
    if (what == "select") { // what clicking a row of the scene tree does
        if (!editor) return fail("no editor in this program (a shipping build?)");
        if (arg.empty()) return fail("give a name (or words of it) in \"arg\": SM_Wep_Sword, \"door shop\", \"a|b\" for the first that is there");
        if (!editor->select(arg)) return fail("nothing in the scene is called '" + arg + "'");
        json r = { { "ok", true } };
        editorState(r);
        return r.dump();
    }
    if (what == "point") { // the assistant's "Show me": a glowing frame, arrow and note on one control
        if (!editor || !editor->open()) return fail("the editor is not open (command editor.open first)");
        if (arg.empty()) return fail("give the control's name in \"arg\", and after a | what to do there: \"Play|Press this to try your game\"");
        const size_t bar = arg.find('|');
        const std::string name = arg.substr(0, bar), note = bar == std::string::npos ? std::string() : arg.substr(bar + 1);
        ui::point(name.c_str(), note.c_str());
        m_pending.push_back({ client, 2, 0.0, 0, what });
        return {};
    }
    if (what == "controls") { // what can be pointed at: the names of the controls on screen now
        if (!editor || !editor->open()) return fail("the editor is not open (command editor.open first)");
        ui::watchControls();
        json names = json::array();
        for (const std::string& n : ui::controlsOnScreen())
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
        return json{ { "ok", true }, { "controls", names }, { "hint", names.empty() ? "ask again: the list starts with the next frame" : "point NAME|note shows one" } }.dump();
    }
    if (what == "shot") {
        std::error_code ec;
        const std::string path = std::filesystem::absolute(arg.empty() ? std::filesystem::path("live-shot-" + std::to_string(m_frame) + ".png") : std::filesystem::path(arg), ec).string();
        const bool asked = app.saveScreenshot(path, [this, client, path](bool ok, const std::string& error) {
            answer(client, ok ? json{ { "ok", true }, { "picture", path } }.dump() : fail(error));
        });
        return asked ? std::string() : fail("there is no renderer to take it from");
    }
    if (what == "problems") {
        json list = json::array();
        for (const log::Problem& p : log::problems()) {
            json row = { { "level", levelName(p.level) }, { "module", p.module }, { "text", p.text }, { "count", p.count } };
            if (!p.file.empty()) row["file"] = p.file, row["line"] = p.line;
            list.push_back(std::move(row));
        }
        const log::ProblemCounts c = log::problemCounts();
        return json{ { "ok", c.errors == 0 && c.warnings == 0 }, { "errors", c.errors }, { "warnings", c.warnings }, { "problems", list } }.dump();
    }
    if (what == "log") {
        const int n = arg.empty() ? 100 : std::max(1, kke::toInt(arg.c_str()));
        const std::vector<log::Entry> all = log::entriesSince(0);
        json lines = json::array();
        for (size_t i = all.size() > size_t(n) ? all.size() - size_t(n) : 0; i < all.size(); ++i) lines.push_back(entryJson(all[i]));
        return json{ { "ok", true }, { "lines", lines } }.dump();
    }
    if (what == "open") { // what double-clicking it on the Projects page does
        const auto list = projects::list(projects::findRepo(programsRoot()), programsRoot());
        for (const projects::Project& p : list) {
            if (p.name != arg && p.target != arg && p.name != arg + "_demo") continue;
            std::string error;
            if (!projects::open(p, &error)) return fail(error);
            return json{ { "ok", true }, { "opened", p.name }, { "program", p.program.string() } }.dump();
        }
        return fail("no project '" + arg + "' (./kke projects lists them)");
    }
    if (what == "key") {
        // A key pressed for the game, as a player would: "J" (held 6 frames) or "J 500" (held 500 ms). It goes through the
        // window like a real key (onInput, the game's actions, the keyboard's held state). With the editor open the game
        // gets the keys first (Game input, as Ctrl+G), else the editor's tools would take W, E, R, Q and T.
        std::istringstream in(arg);
        std::string name;
        double holdMs = 0.0;
        in >> name >> holdMs;
        const Key key = keyFromName(name);
        if (!name.empty() && key == Key::Unknown) return fail("no key called '" + name + "': try \"J\", \"Space\", \"Left\", \"1\", \"F5\"");
        if (name.empty()) return fail("give a key name in \"arg\": \"J\", \"Space\", \"Left\", \"1\" (and a hold in ms: \"J 300\")");
        bool handedOver = false;
        if (editor && editor->open() && !editor->gameInput()) {
            editor->setGameInput(true);
            handedOver = true;
        }
        app.window().injectKey(key, true);
        Pending up{ client, 6, holdMs > 0.0 ? holdMs / 1000.0 : 0.0, log::lastSeq(), "keyup" };
        up.key = static_cast<int>(key);
        up.handedOver = handedOver;
        m_pending.push_back(up);
        return {};
    }
    if (what == "quit") {
        app.window().requestClose();
        return json{ { "ok", true } }.dump();
    }
    return fail("no request '" + what + "': ping, lua, command, key, shot, problems, log, open or quit");
}

} // namespace kke
