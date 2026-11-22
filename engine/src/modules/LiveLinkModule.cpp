// The live link (LiveLinkModule.h).
#include "LiveLinkModule.h"

#include "../ProjectList.h"
#include "../live/LiveServer.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorShell.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"
#include "kke/ScriptVM.h"
#include "kke/modules/EditorModule.h"
#include "kke/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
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
    if (v && std::atoi(v) > 1) first = static_cast<uint16_t>(std::atoi(v)); // KKE_LIVE=<port>
    auto server = std::make_unique<live::LiveServer>();
    std::string error;
    if (!server->listen(first, live::kPortsTried, &error)) {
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
    auto ready = [](const Pending& p) { return p.frames <= 0 && p.seconds <= 0.0; };
    for (const Pending& p : m_pending) {
        if (!ready(p)) continue;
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
    if (!req.is_object() || !req.contains("what") || !req["what"].is_string()) return fail("give \"what\": ping, lua, command, shot, problems, log or quit");
    const std::string what = req["what"].get<std::string>();
    const std::string arg = req.contains("arg") && req["arg"].is_string() ? req["arg"].get<std::string>() : std::string();
    Application& app = *m_app;
    auto* editor = app.getModule<EditorModule>();

    if (what == "ping") {
        const char* project = dev::env("KKE_PROJECT_DIR");
        json r = { { "ok", true }, { "program", app.window().title() }, { "frame", m_frame }, { "port", port() },
                   { "editor", editor && editor->open() }, { "paused", app.isPaused() } };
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
            return json{ { "ok", true }, { "commands", list }, { "hint", "the editor makes its commands once it has been open; command editor.open first" } }.dump();
        }
        if (arg == "editor.open") {
            editor->setOpen(true);
            return json{ { "ok", true } }.dump();
        }
        if (arg == "editor.close") {
            editor->setOpen(false);
            return json{ { "ok", true } }.dump();
        }
        if (!editor->commands().find(arg)) return fail("no command '" + arg + "' (command list shows them; open the editor first)");
        return json{ { "ok", editor->runCommand(arg) } }.dump();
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
        const int n = arg.empty() ? 100 : std::max(1, std::atoi(arg.c_str()));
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
    if (what == "quit") {
        app.window().requestClose();
        return json{ { "ok", true } }.dump();
    }
    return fail("no request '" + what + "': ping, lua, command, shot, problems, log, open or quit");
}

} // namespace kke
