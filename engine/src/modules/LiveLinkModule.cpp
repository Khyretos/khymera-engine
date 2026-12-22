// The live link (LiveLinkModule.h).
#include "LiveLinkModule.h"
#include "khy/Parse.h"

#include "../ProjectList.h"
#include "../live/LiveServer.h"

#include "khy/AiTools.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorShell.h"
#include "khy/InputDevices.h"
#include "khy/EditorUi.h"
#include "khy/GameManifest.h"
#include "khy/InputDevices.h"
#include "khy/DevConsole.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/UiProbe.h"
#include "khy/Window.h"
#include "khy/RuntimeFolder.h"
#include "khy/ScriptVM.h"
#include "khy/modules/EditorModule.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>
#include <string>
#include <utility>

namespace khy {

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

namespace {
// The server started by startEarly(), until a LiveLinkModule takes it.
std::unique_ptr<live::LiveServer>& earlyServer() {
    static std::unique_ptr<live::LiveServer> s;
    return s;
}

std::unique_ptr<live::LiveServer> listenNow(const char* owner, const char* v) {
    uint16_t first = live::kDefaultPort;
    const bool asked = v && khy::toInt(v) > 1;
    if (asked) first = static_cast<uint16_t>(khy::toInt(v)); // KHY_LIVE=<port>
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
            // Not given up yet: the program that has it may be closing slowly (a launcher saving and stopping its workers);
            // the module tries again for a minute (m_retryPort).
            log::get(owner)->warn("live link: port {} was asked for (KHY_LIVE) but is still taken after 5 s: {}. Trying again for a "
                                  "minute; close the other editor or game that has it, or ask for another port.",
                                  first, error);
            return nullptr;
        }
    } else if (!server->listen(first, live::kPortsTried, &error)) {
        log::get(owner)->warn("not listening: {}", error);
        return nullptr;
    }
    // Before the module (and the editor) exist this is all a ping can say: the stage, how far, how long nothing has looked.
    const int port = server->port();
    server->setEarlyPing([port](double stalled) {
        return json{ { "ok", true }, { "early", true }, { "ready", false }, { "program", "starting" }, { "stage", live::stage() }, { "frame", live::frameNow() },
                     { "stalled", std::round(stalled * 10.0) / 10.0 }, { "port", port } }.dump();
    });
    log::get(owner)->info("live link on 127.0.0.1:{} (./khy live ping)", server->port());
    return server;
}
} // namespace

void LiveLinkModule::startEarly() {
    if (earlyServer()) return;
    earlyServer() = listenNow("LiveLink", dev::env("KHY_LIVE"));
}

void LiveLinkModule::init(Application& app) {
    m_app = &app;
    if (earlyServer()) {
        m_server = std::move(earlyServer());
        if (const char* v = dev::env("KHY_LIVE"); v && khy::toInt(v) > 1) uiprobe::start();
        return;
    }
    const char* v = dev::env("KHY_LIVE");
    m_server = listenNow(name(), v);
    if (!m_server && v && khy::toInt(v) > 1) { // the asked-for port is still held: try again for a minute (update())
        m_retryPort = static_cast<uint16_t>(khy::toInt(v));
        m_retryLeft = 60.0;
    }
    // A port asked for by name means a test or an agent drives this window: list the controls from the first frame, so its
    // first ui_items already holds the whole page (it came back empty while the probe started: launcher cards "missing").
    if (m_server && v && khy::toInt(v) > 1) uiprobe::start();
}

void LiveLinkModule::shutdown() { m_server.reset(); }

void LiveLinkModule::releasePort() {
    if (!m_server) return;
    m_releasedPort = m_server->port();
    m_server.reset();
    log::get(name())->info("live link: let go of port {} for the project being opened", m_releasedPort);
}

void LiveLinkModule::takePortBack() {
    if (m_server || !m_releasedPort) return;
    auto server = std::make_unique<live::LiveServer>();
    std::string error;
    if (server->listen(m_releasedPort, 1, &error)) {
        m_server = std::move(server);
        log::get(name())->info("live link on 127.0.0.1:{} again (the project did not start)", m_releasedPort);
    } else {
        log::get(name())->warn("live link: port {} could not be taken back: {}", m_releasedPort, error);
    }
    m_releasedPort = 0;
}

void LiveLinkModule::answer(uint64_t client, const std::string& line) {
    if (m_server && m_server->reply(client, line)) return;
    m_answers.emplace_back(client, line);
}

void LiveLinkModule::frameStart(const UpdateContext& ctx) {
    ++m_frame;
    if (!m_server && m_retryPort) { // the asked-for port, once the program that had it lets go
        m_retryLeft -= double(ctx.dt);
        m_retryWait -= double(ctx.dt);
        if (m_retryWait <= 0.0) {
            m_retryWait = 0.5;
            auto server = std::make_unique<live::LiveServer>();
            std::string error;
            if (server->listen(m_retryPort, 1, &error)) {
                m_server = std::move(server);
                log::get(name())->info("live link on 127.0.0.1:{} (./khy live ping)", m_retryPort);
                m_retryPort = 0;
            } else if (m_retryLeft <= 0.0) {
                log::get(name())->error("live link: port {} was asked for (KHY_LIVE) but stayed taken for a minute: {}. Close the "
                                        "other editor or game that has it, or ask for another port.",
                                        m_retryPort, error);
                m_retryPort = 0;
            }
        }
    }
    if (m_server)
        for (live::Request& r : m_server->poll()) {
            std::string reply;
            try {
                reply = handle(r.client, r.line);
            } catch (const std::exception& e) { // a field of the wrong kind: the program goes on
                reply = fail(std::string("can't do that: ") + e.what());
            }
            if (!reply.empty()) answer(r.client, reply);
        }
    stepUiInput();
    finishPending(double(ctx.dt));
}

bool LiveLinkModule::parseUiActions(const std::string& arg, std::vector<UiAction>* out, std::string* error) try {
    json list;
    try {
        list = json::parse(arg);
    } catch (const json::exception&) {
        *error = "arg must be a JSON list: [{\"move\":[x,y]},{\"down\":1},{\"up\":1},{\"wheel\":[dx,dy]},{\"key\":\"Escape\"},{\"keydown\":\"LCtrl\"},{\"keyup\":\"LCtrl\"},{\"tap\":\"Space\",\"frames\":3},{\"text\":\"abc\"},{\"drop\":\"/path/file.png\"},{\"pad\":\"a\"},{\"axis\":[\"leftx\",0.8]},{\"wait\":3}]";
        return false;
    }
    if (!list.is_array()) {
        *error = "arg must be a JSON list of actions";
        return false;
    }
    UiRun run; // the actions are collected here, the tap expands into several
    for (const json& j : list) {
        UiAction a;
        if (j.contains("move") && j["move"].is_array() && j["move"].size() == 2) { a.kind = "move"; a.a = j["move"][0].get<float>(); a.b = j["move"][1].get<float>(); }
        else if (j.contains("down")) { a.kind = "down"; a.button = j["down"].get<int>(); }
        else if (j.contains("up")) { a.kind = "up"; a.button = j["up"].get<int>(); }
        else if (j.contains("wheel") && j["wheel"].is_array() && j["wheel"].size() == 2) { a.kind = "wheel"; a.a = j["wheel"][0].get<float>(); a.b = j["wheel"][1].get<float>(); }
        else if (j.contains("key")) { a.kind = "key"; a.text = j["key"].get<std::string>(); }
        else if (j.contains("keydown")) { a.kind = "keydown"; a.text = j["keydown"].get<std::string>(); }
        else if (j.contains("keyup")) { a.kind = "keyup"; a.text = j["keyup"].get<std::string>(); }
        else if (j.contains("tap")) {
            // {"tap":"Space"}: key down and up in the same frame (a one-frame press, task G63). {"tap":"Space","frames":N}: down for exactly N
            // frames, then up (N = 1 is the shortest press a frame can hold, N = 3 the mouse test's three frames).
            const std::string name = j["tap"].get<std::string>();
            const int held = j.contains("frames") ? j["frames"].get<int>() : 0;
            if (keyFromName(name) == Key::Unknown) {
                *error = "no key named '" + name + "'";
                return false;
            }
            if (held < 0 || held > 600) {
                *error = "tap: frames must be 0 (down and up in one frame) to 600";
                return false;
            }
            if (held == 0) {
                a.kind = "key"; a.text = name;
            } else {
                UiAction down, up;
                down.kind = "keydown"; down.text = name;
                up.kind = "keyup"; up.text = name;
                run.actions.push_back(down);
                if (held > 1) {
                    UiAction gap;
                    gap.kind = "wait"; gap.button = held - 2; // the down and the wait take a frame each, the up comes the frame after
                    run.actions.push_back(gap);
                }
                a = up;
            }
        }
        else if (j.contains("text")) { a.kind = "text"; a.text = j["text"].get<std::string>(); }
        else if (j.contains("wait")) { a.kind = "wait"; a.button = j["wait"].get<int>(); }
        else if (j.contains("drop")) { a.kind = "drop"; a.text = j["drop"].get<std::string>(); } // a file from the file manager
        // A controller without one (task 230): {"pad":"a"} presses and lets go, {"paddown":"a"} / {"padup":"a"} hold it,
        // {"axis":["leftx",0.8]} tilts a stick (triggers 0..1). Names as SDL's: a b x y back start leftshoulder dpup ...
        else if (j.contains("pad") || j.contains("paddown") || j.contains("padup")) {
            a.kind = j.contains("pad") ? "pad" : j.contains("paddown") ? "paddown" : "padup";
            a.text = j[a.kind].get<std::string>();
            a.button = -1;
            for (int b = 0; b <= static_cast<int>(PadButton::Misc6); ++b)
                if (padButtonName(static_cast<PadButton>(b)) == a.text) a.button = b;
            if (a.button < 0) {
                *error = "no pad button named '" + a.text + "'";
                return false;
            }
        } else if (j.contains("axis") && j["axis"].is_array() && j["axis"].size() == 2) {
            a.kind = "axis";
            a.button = padAxisFromName(j["axis"][0].get<std::string>());
            a.a = j["axis"][1].get<float>();
            if (a.button < 0) {
                *error = "no pad axis named '" + j["axis"][0].get<std::string>() + "'";
                return false;
            }
        }
        else {
            *error = "unknown action " + j.dump();
            return false;
        }
        if (a.kind == "key" || a.kind == "keydown" || a.kind == "keyup")
            if (keyFromName(a.text) == Key::Unknown) {
                *error = "no key named '" + a.text + "'";
                return false;
            }
        run.actions.push_back(std::move(a));
    }
    *out = std::move(run.actions);
    return true;
} catch (const json::exception& e) {
    *error = std::string("an action with a field of the wrong kind: ") + e.what();
    return false;
}

bool LiveLinkModule::startUiInput(uint64_t client, const std::string& arg, std::string* error) {
    UiRun run;
    run.client = client;
    if (!parseUiActions(arg, &run.actions, error)) return false;
    uiprobe::start(); // a UI test owns the pointer from now on
    m_uiRuns.push_back(std::move(run));
    return true;
}

void LiveLinkModule::stepUiInput() {
    if (m_uiRuns.empty()) return;
    UiRun& r = m_uiRuns.front();
    if (r.waitFrames > 0) {
        --r.waitFrames;
        return;
    }
    Window& w = m_app->window();
    // Several quick actions share a frame; a move, press, release or key takes its own.
    while (r.next < r.actions.size()) {
        const UiAction& a = r.actions[r.next++];
        if (a.kind == "wait") {
            r.waitFrames = a.button;
            return;
        }
        const MouseButton mb = a.button == 3 ? MouseButton::Right : a.button == 2 ? MouseButton::Middle : MouseButton::Left;
        if (a.kind == "move") w.injectMouseMove(a.a, a.b);
        else if (a.kind == "down") w.injectMouseButton(mb, true);
        else if (a.kind == "up") w.injectMouseButton(mb, false);
        else if (a.kind == "wheel") w.injectMouseWheel(a.a, a.b);
        else if (a.kind == "key") w.injectKey(keyFromName(a.text), true), w.injectKey(keyFromName(a.text), false);
        else if (a.kind == "keydown") w.injectKey(keyFromName(a.text), true);
        else if (a.kind == "keyup") w.injectKey(keyFromName(a.text), false);
        else if (a.kind == "text") w.injectText(a.text);
        else if (a.kind == "drop") w.injectFileDrop(a.text);
        else if (a.kind == "pad") w.injectPadButton(PadButton(a.button), true), w.injectPadButton(PadButton(a.button), false);
        else if (a.kind == "paddown") w.injectPadButton(PadButton(a.button), true);
        else if (a.kind == "padup") w.injectPadButton(PadButton(a.button), false);
        else if (a.kind == "axis") w.injectPadAxis(PadAxis(a.button), a.a);
        return; // one action a frame
    }
    answer(r.client, json{ { "ok", true } }.dump());
    m_uiRuns.erase(m_uiRuns.begin());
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

namespace {
// "path:line[:col]" or "path:line-endLine": the path may hold colons (C:\), so the numbers are read from the right.
struct Where {
    std::string path;
    int line = 1, col = 1, endLine = 0;
};
Where parseWhere(std::string s) {
    Where w;
    auto tail = [&](int* out) {
        const size_t c = s.rfind(':');
        if (c == std::string::npos || c + 1 >= s.size() || !std::all_of(s.begin() + long(c) + 1, s.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) || ch == '-'; })) return false;
        *out = khy::toInt(s.c_str() + c + 1);
        s.resize(c);
        return true;
    };
    int a = 0, b = 0;
    const size_t last = s.rfind(':');
    const bool range = last != std::string::npos && s.find('-', last) != std::string::npos && std::isdigit(static_cast<unsigned char>(s[last + 1 < s.size() ? last + 1 : last])) &&
                       std::all_of(s.begin() + long(last) + 1, s.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) || ch == '-'; });
    if (range) {
        const std::string r = s.substr(last + 1);
        const size_t d = r.find('-');
        w.line = std::max(khy::toInt(r.substr(0, d).c_str()), 1);
        w.endLine = khy::toInt(r.c_str() + d + 1);
        s.resize(last);
    } else if (tail(&a)) {
        if (tail(&b)) { w.line = b; w.col = a; } // path:line:col
        else w.line = a;
    }
    w.path = s;
    return w;
}
std::string resolvePath(const std::string& p, Application& app) {
    std::vector<std::filesystem::path> bases;
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) bases.emplace_back(project);
    if (auto* scripts = app.getModule<ScriptModule>()) bases.emplace_back(scripts->gameFolder());
    return LiveLinkModule::resolveFile(p, bases);
}
} // namespace

std::string LiveLinkModule::resolveFile(const std::string& p, const std::vector<std::filesystem::path>& bases) {
    std::filesystem::path path(p);
    if (!path.is_relative()) return path.string();
    std::error_code ec;
    for (const auto& b : bases)
        if (std::filesystem::exists(b / path, ec)) return (b / path).string();
    // The assistant names a file of a project inside the engine folder from the engine folder
    // (games/<game>/scripts/x.lua, tools/agent/khy_assistant.py own_paths): try the folders above the project too,
    // nearest first. The program's own working folder is the build's, so a bare relative path read there failed
    // ("can't read games/uitest_lua/scripts/player_jump.lua", task 236 click proof, 2026-12-06).
    for (const auto& b : bases) {
        const std::filesystem::path start = std::filesystem::absolute(b, ec).lexically_normal();
        for (std::filesystem::path d = start.parent_path(); !d.empty() && d != d.root_path(); d = d.parent_path())
            if (std::filesystem::exists(d / path, ec)) return (d / path).string();
    }
    return path.string();
}

std::string LiveLinkModule::aiTool(const std::string& what, const std::string& arg, const std::string& argsJson, EditorModule* editor) {
    Application& app = *m_app;
    if (!editor || !editor->open()) return fail("the editor is not open (command editor.open first)");
    // Every tool takes the same words as plain text or as a JSON object in "args".
    json a = json::parse(argsJson, nullptr, false);
    if (!a.is_object()) a = json::object();
    auto text = [&](const char* k, const char* def = "") { return a.contains(k) && a[k].is_string() ? a[k].get<std::string>() : std::string(def); };
    auto num = [&](const char* k, double def) { return a.contains(k) && a[k].is_number() ? a[k].get<double>() : def; };
    if (what == "open_at") { // arg: path:line[:col]
        Where w = a.contains("path") ? Where{ text("path"), int(num("line", 1)), int(num("col", 1)), 0 } : parseWhere(arg);
        if (w.path.empty()) return fail("give the file in \"arg\": src/main.lua:12 or src/main.lua:12:5");
        w.path = resolvePath(w.path, app);
        std::string error;
        if (!editor->showCodeAt(w.path, w.line, w.col, &error)) return fail(error);
        return json{ { "ok", true }, { "file", w.path }, { "line", w.line }, { "col", w.col } }.dump();
    }
    if (what == "open_manual") { // arg: docs/EDITOR.md (or EDITOR.md, an anchor is left off): the editor's Manual tab on that page
        std::string page = a.contains("page") ? text("page") : arg;
        if (page.empty()) return fail("give the page in \"arg\": docs/EDITOR.md");
        if (!editor->openManualPage(page)) return fail("no manual page " + page + " in this program's manual (the pages are docs/NAME.md)");
        return json{ { "ok", true }, { "page", page } }.dump();
    }
    if (what == "highlight") { // arg: path:line[-endLine]|note ; or args {path,line,col,end_line,end_col,note,seconds}
        std::string note;
        Where w;
        double seconds = 0;
        int endCol = 0;
        if (a.contains("path")) {
            w = { text("path"), int(num("line", 1)), int(num("col", 1)), int(num("end_line", num("line", 1))) };
            endCol = int(num("end_col", 0));
            note = text("note");
            seconds = num("seconds", 0);
        } else {
            const size_t bar = arg.find('|');
            w = parseWhere(arg.substr(0, bar));
            note = bar == std::string::npos ? std::string() : arg.substr(bar + 1);
        }
        if (w.path.empty()) return fail("give the range in \"arg\": src/main.lua:12-15|look at this (a number of seconds in args.seconds; 0 stays until clear_highlights)");
        w.path = resolvePath(w.path, app);
        std::string error;
        if (!editor->showCodeAt(w.path, w.line, w.col, &error)) return fail(error);
        const int endLine = w.endLine > 0 ? w.endLine : w.line;
        const int id = aitools::highlightCode(w.path, w.line, w.col, endLine, endCol, note, seconds);
        return json{ { "ok", true }, { "id", id }, { "file", w.path }, { "line", w.line }, { "end_line", endLine } }.dump();
    }
    if (what == "clear_highlights") {
        aitools::clearHighlights(arg.empty() ? std::string() : resolvePath(arg, app));
        return json{ { "ok", true } }.dump();
    }
    if (what == "pulse") { // arg: ID-or-name[|seconds[|note]] : a number is a ui_items id, else the control's name
        std::vector<std::string> part;
        for (size_t p = 0;;) {
            const size_t bar = arg.find('|', p);
            part.push_back(arg.substr(p, bar == std::string::npos ? std::string::npos : bar - p));
            if (bar == std::string::npos) break;
            p = bar + 1;
        }
        if (arg.empty() || part[0].empty()) return fail("give the control in \"arg\": its id from ui_items or its name, then |seconds (1-3) and |a note: Play|2|Press this");
        const bool numeric = std::all_of(part[0].begin(), part[0].end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
        const double seconds = part.size() > 1 && !part[1].empty() ? khy::toDouble(part[1].c_str()) : 2.0;
        const std::string note = part.size() > 2 ? part[2] : std::string();
        ui::watchControls();
        if (!numeric) {
            const auto& names = ui::controlsOnScreen();
            if (!names.empty() && std::find(names.begin(), names.end(), part[0]) == names.end())
                return fail("no control named '" + part[0] + "' on screen now (live controls lists them; ui_items gives ids)");
        }
        const int id = aitools::pulse(numeric ? unsigned(std::strtoul(part[0].c_str(), nullptr, 10)) : 0u, numeric ? std::string() : part[0], note, seconds);
        return json{ { "ok", true }, { "id", id }, { "seconds", std::clamp(seconds, 1.0, 3.0) } }.dump();
    }
    if (what == "suggest") { // args {path,line,end_line,text,title}: the lines become `text`; end_line = line-1 inserts
        if (!a.contains("path") || !a.contains("text"))
            return fail("send args {\"path\":\"src/main.lua\",\"line\":12,\"end_line\":14,\"text\":\"new lines\\n\",\"title\":\"what it fixes\"}");
        const std::string path = resolvePath(text("path"), app);
        const int line = std::max(int(num("line", 1)), 1);
        const int endLine = int(num("end_line", line));
        std::string error, open;
        if (!editor->showCodeAt(path, line, 1, &error)) return fail(error);
        editor->codeText(path, &open);
        const int id = aitools::suggest(path, line, endLine, text("text"), text("title"), &open, &error);
        if (!id) return fail(error);
        json rows = json::array();
        for (const auto& r : aitools::diffRows(aitools::findSuggestion(id)->oldText, aitools::findSuggestion(id)->newText))
            rows.push_back(std::string(1, r.mark) + r.text);
        return json{ { "ok", true }, { "id", id }, { "diff", rows } }.dump();
    }
    if (what == "suggestions") {
        json list = json::array();
        for (const auto& s : aitools::suggestions(arg != "all")) {
            json rows = json::array();
            for (const auto& r : aitools::diffRows(s.oldText, s.newText)) rows.push_back(std::string(1, r.mark) + r.text);
            list.push_back({ { "id", s.id }, { "file", s.path }, { "title", s.title }, { "line", s.line }, { "end_line", s.endLine }, { "diff", rows },
                             { "state", s.state == aitools::Suggestion::State::Pending ? "pending" : s.state == aitools::Suggestion::State::Accepted ? "accepted" : "rejected" } });
        }
        return json{ { "ok", true }, { "suggestions", list } }.dump();
    }
    // accept / reject: the person's click calls aitools the same way (applySuggestion + codeSetFileText)
    const int id = khy::toInt(arg.c_str());
    const aitools::Suggestion* s = id > 0 ? aitools::findSuggestion(id) : nullptr;
    if (!s) return fail("give the suggestion's id in \"arg\" (suggestions lists them)");
    if (what == "reject") {
        aitools::markSuggestion(id, aitools::Suggestion::State::Rejected);
        return json{ { "ok", true }, { "id", id }, { "state", "rejected" } }.dump();
    }
    const std::string path = s->path;
    std::string current, result, error;
    const bool held = editor->codeText(path, &current);
    if (!held) {
        std::ifstream in(path, std::ios::binary);
        current.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    if (!aitools::applySuggestion(id, current, &result, &error)) return fail(error);
    if (held) editor->setCodeText(path, result);
    else {
        if (!isolation::saveWhole(path, result, &error)) return fail("cannot write " + path + ": " + error);
    }
    aitools::markSuggestion(id, aitools::Suggestion::State::Accepted);
    return json{ { "ok", true }, { "id", id }, { "state", "accepted" }, { "file", path }, { "saved", !held } }.dump();
}

std::string LiveLinkModule::handle(uint64_t client, const std::string& line) {
    json req;
    try {
        req = json::parse(line);
    } catch (const json::exception&) {
        return fail("not JSON: send {\"what\":\"ping\"}");
    }
    if (!req.is_object() || !req.contains("what") || !req["what"].is_string())
        return fail("give \"what\": ping, lua, command, objects, select, add, component, point, controls, key, shot, problems, log, open or quit");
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
        // The words the editor last said (the status line, the red note), so a test can check them.
        const EditorModule::Note status = editor->lastStatus(), toast = editor->lastToast();
        r["status"] = { { "text", status.text }, { "serial", status.serial }, { "showing", status.showing } };
        r["toast"] = { { "text", toast.text }, { "serial", toast.serial }, { "showing", toast.showing } };
        r["notes"] = editor->recentNotes();
        // What Ctrl+Z and Ctrl+Y would do now, so an undo test can name the step it is on (U-FAIL 4).
        r["undo"] = editor->undoStack().undoLabel();
        r["redo"] = editor->undoStack().redoLabel();
    };
    if (what == "ping") {
        const char* project = dev::env("KHY_PROJECT_DIR");
        json r = { { "ok", true }, { "program", app.window().title() }, { "frame", m_frame }, { "port", port() },
                   { "editor", editor && editor->open() }, { "paused", app.isPaused() },
                   { "mouseCaptured", app.window().mouseCaptured() } }; // G123: who has the mouse
        editorState(r);
        if (project && *project) r["project"] = project;
        std::string folder = project && *project ? std::string(project) : std::string();
        if (auto* scripts = app.getModule<ScriptModule>()) {
            r["game_folder"] = scripts->gameFolder();
            if (folder.empty()) folder = scripts->gameFolder();
        }
        // Tells a project apart from the launcher (both carry the same window title until the project sets its own):
        // which game.json this program runs, and whether it shows the start screen.
        const GameManifest manifest = currentProjectManifest(folder);
        r["project_name"] = manifest.title;
        r["project_id"] = manifest.id;
        std::error_code ec;
        const auto absolute = folder.empty() ? std::filesystem::path() : std::filesystem::absolute(folder, ec);
        r["project_folder"] = ec ? folder : absolute.lexically_normal().string();
        r["launcher"] = editor && !(project && *project) && editor->startScreenActive();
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
    if (what == "console") { // G358: a line typed into the developer console (khy/DevConsole.h) as ~ would; "help" lists them
        DevConsole& con = DevConsole::get();
        if (arg.empty() || arg == "list") {
            json list = json::array();
            for (const auto& [name, c] : con.commands()) list.push_back({ { "name", name }, { "help", c.help }, { "owner", c.owner } });
            json flags = json::object();
            for (const auto& [name, on] : con.flags()) flags[name] = on;
            return json{ { "ok", true }, { "commands", list }, { "flags", flags } }.dump();
        }
        const uint64_t before = con.printed();
        const std::string said = con.run(arg);
        json lines = json::array();
        const auto& log = con.log();
        const size_t fresh = static_cast<size_t>(std::min<uint64_t>(con.printed() - before, log.size()));
        for (size_t i = log.size() - fresh; i < log.size(); ++i) lines.push_back(log[i]);
        const bool unknown = said.rfind("No command '", 0) == 0;
        json r = { { "ok", !unknown }, { "said", said }, { "lines", lines } };
        if (unknown) r["error"] = said;
        return r.dump();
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
                json{ { "id", "group.put=Car/Headlamp" }, { "tip", "the picked model or script lamp into that group (empty: out of its group); one undo step" } },
                json{ { "id", "group=Car/Headlamp" }, { "tip", "picks a group: scene.hide/show/lock/unlock and edit.delete then act on all of it" } },
                json{ { "id", "terrain.set=size:300" }, { "tip", "a setting of the land a script made (pos takes x,y,z), as on its Terrain row; made again a moment later" } },
                json{ { "id", "terrain.clear=size|all" }, { "tip", "back to the script's own number for that setting (all: every one)" } },
                json{ { "id", "terrain.remake" }, { "tip", "the land made again now with its settings (the Terrain row's Make again)" } },
                json{ { "id", "terrain.brush=cuthole:x:z:radius[:strength[:layer]]" },
                      { "tip", "one Terrain panel stroke (raise, lower, smooth, flatten, paint, cuthole, fillhole) at x, z, two seconds held" } },
                json{ { "id", "terrain.save" }, { "tip", "keeps the brush work (terrain_editor.kkterrain), as Save does" } },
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
        // Steps runCommand knows that are not in the command list: scene.hide/show/lock/unlock answered "no command" (the
        // real KD check, 19 Dec), so they go through too.
        const bool step = arg.find('=') != std::string::npos || arg.rfind("asset.", 0) == 0 || arg.rfind("code.", 0) == 0 || arg.rfind("scene.", 0) == 0 ||
                          arg.rfind("terrain.", 0) == 0;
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
    if (what == "add") { // what + Add does: a thing at the middle of the view, picked, one undo step
        if (!editor) return fail("no editor in this program (a shipping build?)");
        if (arg.empty()) return fail("give what to add in \"arg\": cube, sphere, cylinder, cone, plane, triangle, light, camera, empty");
        if (!editor->addFromLink(arg)) {
            const EditorModule::Note st = editor->lastStatus();
            return fail("'" + arg + "' was not added" + (st.text.empty() ? std::string(" (is the scene view open?)") : ": " + st.text));
        }
        json r = { { "ok", true }, { "undo", "Ctrl+Z takes it away again" } };
        editorState(r);
        return r.dump();
    }
    if (what == "component") { // what + Add component does, on the picked thing: one undo step
        if (!editor) return fail("no editor in this program (a shipping build?)");
        const EditorModule::Item* picked = editor->selectedItem();
        if (!picked) return fail("nothing is picked: add or select a thing first");
        std::string why;
        if (!editor->addComponent(*picked, arg, &why)) return fail(why);
        json r = { { "ok", true }, { "undo", "Ctrl+Z takes the component off again" } };
        editorState(r);
        return r.dump();
    }
    if (what == "ui_items") { // every control the editor drew last frame, with its rectangle (khy/UiProbe.h)
        const bool fresh = !uiprobe::active(); // just started: nothing drawn has been seen yet, ask again next frame
        if (fresh) uiprobe::start();
        const auto items = uiprobe::items();
        json list = json::array();
        for (const uiprobe::Item& it : items) {
            list.push_back({ { "id", it.id }, { "window", it.window }, { "label", it.label }, { "kind", it.kind }, { "rect", { it.x0, it.y0, it.x1, it.y1 } },
                             { "visible", it.visible }, { "popup", it.popup }, { "enabled", it.enabled }, { "tip", it.tip }, { "shown", it.shown } });
            if (it.kind == "combo") { // a drop-down: what it shows and its choices (empty when the editor fills it as it opens)
                list.back()["value"] = it.value;
                list.back()["options"] = it.options;
            }
        }
        const uiprobe::Hover h = uiprobe::hover();
        json popups = json::array();
        for (const std::string& n : uiprobe::openPopups()) popups.push_back(n);
        json r = { { "ok", true }, { "frame", m_frame }, { "tabsSettled", uiprobe::tabsSettled() }, { "items", list }, { "popups", popups },
                   { "hover", { { "window", h.window }, { "item", h.itemLabel }, { "itemWindow", h.itemWindow }, { "wantMouse", h.wantMouse }, { "wantKeyboard", h.wantKeyboard },
                                { "textActive", h.textActive }, { "mouse", { h.mouseX, h.mouseY } } } },
                   { "display", { h.displayW, h.displayH } } };
        if (fresh) r["fresh"] = "the control list started with this question: ask again next frame for the whole page";
        editorState(r);
        if (!arg.empty()) { // a file for a long list
            std::string why;
            if (!live::mayWrite(arg, ".json", &why) || !isolation::saveWhole(arg, r.dump(), &why)) return fail("cannot write " + arg + ": " + why);
            return json{ { "ok", true }, { "file", arg }, { "count", list.size() } }.dump();
        }
        return r.dump();
    }
    if (what == "ui_texts") { // every run of text drawn last frame: size, colour, background, indent (khy/UiProbe.h)
        if (!uiprobe::active()) uiprobe::start();
        json list = json::array();
        for (const uiprobe::TextRun& t : uiprobe::textRuns())
            list.push_back({ { "window", t.window }, { "rect", { t.x0, t.y0, t.x1, t.y1 } }, { "height", t.height }, { "colour", t.colour },
                             { "background", t.background }, { "indent", t.indent }, { "visible", t.visible } });
        json r = { { "ok", true }, { "texts", list } };
        editorState(r);
        return r.dump();
    }
    if (what == "ui_input") { // real mouse and keyboard events, one action a frame; the answer comes when the list is done
        std::string error;
        if (!startUiInput(client, arg, &error)) return fail(error);
        return {};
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
    // ---- The assistant's tools (khy/AiTools.h): the lists below are what the editor's panels draw.
    if (what == "open_at" || what == "open_manual" || what == "highlight" || what == "clear_highlights" || what == "pulse" || what == "suggest" ||
        what == "suggestions" || what == "accept" || what == "reject")
        return aiTool(what, arg, req.contains("args") && req["args"].is_object() ? req["args"].dump() : std::string("{}"), editor);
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
        std::string why;
        if (!live::mayWrite(path, ".png", &why)) return fail("cannot write " + path + ": " + why);
        const bool asked = app.saveScreenshot(path, [this, client, path](bool ok, const std::string& error) {
            answer(client, ok ? json{ { "ok", true }, { "picture", path } }.dump() : fail(error));
        });
        return asked ? std::string() : fail("there is no renderer to take it from");
    }
    if (what == "problems") {
        json list = json::array();
        for (const log::Problem& p : log::problems()) {
            json row = { { "level", levelName(p.level) }, { "module", p.module }, { "text", p.text }, { "count", p.count } };
            if (!p.file.empty()) { row["file"] = p.file; row["line"] = p.line; }
            list.push_back(std::move(row));
        }
        const log::ProblemCounts c = log::problemCounts();
        return json{ { "ok", c.errors == 0 && c.warnings == 0 }, { "errors", c.errors }, { "warnings", c.warnings }, { "problems", list } }.dump();
    }
    if (what == "log") {
        const int n = arg.empty() ? 100 : std::max(1, khy::toInt(arg.c_str()));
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
        return fail("no project '" + arg + "' (./khy projects lists them)");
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
    return fail("no request '" + what + "': ping, lua, command, key, shot, problems, log, open, open_at, highlight, clear_highlights, pulse, suggest, suggestions, accept, reject or quit");
}

} // namespace khy
