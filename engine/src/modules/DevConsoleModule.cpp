#include "khy/modules/DevConsoleModule.h"

#include "khy/Application.h"
#include "khy/DevConsole.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/Profiler.h"
#include "khy/EditorUi.h"
#include "khy/Parse.h"
#include "khy/BenchRecorder.h"
#include "khy/UserData.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace khy {

namespace {

std::string onOff(bool on) { return on ? "on" : "off"; }

// "on"/"off"/"1"/"0"/"true"/"false"; anything else (or nothing) switches it.
bool switched(const std::vector<std::string>& args, size_t at, bool now) {
    if (args.size() <= at) return !now;
    const std::string& a = args[at];
    if (a == "on" || a == "1" || a == "true") return true;
    if (a == "off" || a == "0" || a == "false") return false;
    return !now;
}

} // namespace

void DevConsoleModule::addBuiltIns(Application* app) {
    DevConsole& c = DevConsole::get();
    c.add("help", "The commands, or one command's help: help timescale", [](const std::vector<std::string>& args) {
        const DevConsole& con = DevConsole::get();
        std::string out;
        for (const auto& [name, cmd] : con.commands())
            if (args.empty() || name == args[0]) out += (out.empty() ? "" : "\n") + name + (cmd.help.empty() ? "" : "  - " + cmd.help);
        return out.empty() ? "No command '" + args[0] + "'." : out;
    });
    c.add("clear", "Empties the console", [](const std::vector<std::string>&) {
        DevConsole::get().clear();
        return std::string();
    });
    c.add("timescale", "The game's speed: timescale 0.25 (slow motion) .. 4; no number says it", [app](const std::vector<std::string>& args) {
        if (!app) return std::string("no game running");
        if (!args.empty()) {
            const auto v = parseNumber<float>(args[0]);
            if (!v) return "timescale wants a number, not '" + args[0] + "'";
            app->setTimeScale(std::clamp(*v, 0.05f, 4.0f));
        }
        char buf[48];
        std::snprintf(buf, sizeof buf, "timescale %.2f", static_cast<double>(app->timeScale()));
        return std::string(buf);
    });
    c.add("flag", "Switches a game flag scripts read with console.flag(name): flag lives_infinite on; no name lists them",
          [](const std::vector<std::string>& args) {
              DevConsole& con = DevConsole::get();
              if (args.empty()) {
                  std::string out;
                  for (const auto& [name, on] : con.flags()) out += (out.empty() ? "" : "\n") + name + " " + onOff(on);
                  return out.empty() ? std::string("no flags set") : out;
              }
              con.setFlag(args[0], switched(args, 1, con.flag(args[0])));
              return args[0] + " " + onOff(con.flag(args[0]));
          });
    c.add("god", "Nothing hurts you (the game reads console.flag(\"god\")): god, god on, god off", [](const std::vector<std::string>& args) {
        DevConsole& con = DevConsole::get();
        con.setFlag("god", switched(args, 0, con.flag("god")));
        return "god " + onOff(con.flag("god"));
    });
}

void DevConsoleModule::init(Application& app) {
    m_app = &app;
    addBuiltIns(&app);
    DevConsole::get().add("fps", "The frame-rate box: fps (switch), fps 0 / 1 / 2", [this](const std::vector<std::string>& args) {
        int v = m_fps == 0 ? 1 : 0;
        if (!args.empty()) v = std::clamp(toInt(args[0].c_str()), 0, 2);
        m_fps = v;
        if (m_app) m_app->setFpsCounter(v);
        return "fps " + std::to_string(v);
    });
    // Hitches (G355): "hitches" switches the log on and lists the last ones; "hitches 33" sets the limit in ms.
    if (const std::string ms = platform::environment("KHY_HITCH_MS"); !ms.empty()) {
        m_hitches.on = true;
        m_hitches.limitMs = parseNumber<double>(ms).value_or(m_hitches.limitMs);
    }
    DevConsole::get().add("hitches", "Names what made a frame slow: hitches (on + the last ones), hitches 33 (limit in ms), hitches off",
                          [this](const std::vector<std::string>& args) { return hitchesCommand(args); });
    DevConsole::get().add("scenario",
                          "Sets up a test situation and measures it (frame, physics, GPU ms to a report): scenario (list), "
                          "scenario run <name> [seconds] [capped] [words...]",
                          [this](const std::vector<std::string>& args) { return scenarioCommand(args); });
    m_startScenario = platform::environment("KHY_SCENARIO");
    if (const std::string more = platform::environment("KHY_SCENARIO_ARGS"); !m_startScenario.empty() && !more.empty())
        m_startScenario += " " + more;
    m_claim = app.addEventClaim([this](const InputEvent& e) { return handle(e); });
}

std::string DevConsoleModule::scenarioCommand(const std::vector<std::string>& args) {
    DevConsole& c = DevConsole::get();
    if (args.empty() || args[0] == "list") {
        if (c.scenarios().empty()) return "no scenarios: a game adds them with console.scenario(name, help, fn)";
        std::string out;
        for (const auto& [name, s] : c.scenarios()) out += (out.empty() ? "" : "\n") + name + (s.help.empty() ? "" : "  " + s.help);
        return out;
    }
    if (args[0] != "run" || args.size() < 2) return "scenario (list) or scenario run <name> [seconds] [capped] [words...]";
    const DevConsole::ScenarioRun run = DevConsole::parseScenarioRun({ args.begin() + 1, args.end() });
    const auto it = c.scenarios().find(run.name);
    if (it == c.scenarios().end()) return "no scenario " + run.name + " (scenario lists them)";
    if (!m_app) return "scenario: no game to measure";
    if (m_app->measuring()) return "scenario: a measured run is already going";
    const std::string said = it->second.start(run.words); // sets it up; a Lua scenario prints what it returns
    BenchOptions o;
    o.seconds = run.seconds;
    o.warmup = 1.0; // the set-up's first frames (spawns, first-use uploads)
    o.uncapped = !run.capped;
    o.screenshots = false;
    o.dir = BenchRecorder::reportDir(platform::environment("KHY_BENCH_DIR"), userDataFolder("benchmark")); // G946: KHY_BENCH_DIR wins, as for KHY_BENCHMARK runs
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr); // determinism: ok (a report's file name)
    if (const std::tm* t = std::localtime(&now)) std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", t);
    o.name = "scenario_" + run.name + "_" + stamp;
    const bool quit = m_startScenarioQuit;
    const std::string name = run.name;
    m_app->startMeasure(o, quit, [name](const std::string& path, const std::string& summary) {
        const std::string line = "scenario " + name + ": " + summary + (path.empty() ? " (report not written)" : "\nreport: " + path);
        log::get("Scenario")->info("{}", line);
        DevConsole::get().print(line);
    });
    log::get("Scenario")->info("scenario {}: measuring {:.0f} s after a 1 s warm-up{}", name, run.seconds, run.capped ? " (capped)" : "");
    return (said.empty() ? "" : said + "\n") + "scenario " + name + ": measuring " + std::to_string(int(run.seconds)) + " s after 1 s";
}

std::string DevConsoleModule::hitchesCommand(const std::vector<std::string>& args) {
    if (!args.empty() && (args[0] == "off" || args[0] == "0")) {
        m_hitches.on = false;
        return "hitches off";
    }
    if (!args.empty()) {
        const auto ms = parseNumber<double>(args[0]);
        if (!ms || *ms <= 0.0) return "hitches wants a limit in ms (hitches 33), or off";
        m_hitches.limitMs = *ms;
    }
    const bool was = m_hitches.on;
    m_hitches.on = true;
    char head[96];
    std::snprintf(head, sizeof(head), "hitches on: frames over %.1f ms get a line (%d so far)", m_hitches.limitMs, m_hitches.count());
    std::string out = head;
    if (was)
        for (const HitchLog::Hitch& h : m_hitches.recent()) out += "\n" + h.text;
    return out;
}

void DevConsoleModule::update(const UpdateContext& ctx) {
    if (!m_startScenario.empty()) {
        m_playedSeconds += ctx.dt;
        const std::vector<std::string> words = DevConsole::split(m_startScenario);
        const std::string name = DevConsole::parseScenarioRun(words).name;
        if (m_playedSeconds >= 2.0f && DevConsole::get().scenarios().count(name)) {
            std::vector<std::string> args = { "run" };
            args.insert(args.end(), words.begin(), words.end());
            m_startScenarioQuit = true;
            const std::string said = scenarioCommand(args);
            log::get("Scenario")->info("KHY_SCENARIO: {}", said);
            m_startScenarioQuit = false;
            m_startScenario.clear();
        } else if (m_playedSeconds >= 30.0f) {
            log::get("Scenario")->error("KHY_SCENARIO: no scenario {} after 30 s of play; quitting", name);
            m_startScenario.clear();
            if (m_app) m_app->window().postQuit();
        }
    }
    const Profiler& p = Profiler::get();
    if (const HitchLog::Hitch* h = m_hitches.frame(p.lastFrameMs(), p.moduleStats(256))) {
        log::get("Hitch")->warn("{}", h->text);
        DevConsole::get().print(h->text);
    }
}

void DevConsoleModule::shutdown() {
    if (m_app && m_claim) m_app->removeEventClaim(m_claim);
    m_claim = 0;
    DevConsole::get().remove("fps"); // these know this module
    DevConsole::get().remove("hitches");
    DevConsole::get().remove("scenario");
    DevConsole::get().setOpen(false);
}

bool DevConsoleModule::open() const { return DevConsole::get().open(); }

void DevConsoleModule::setOpen(bool on) {
    DevConsole& c = DevConsole::get();
    if (c.open() == on) return;
    c.setOpen(on);
    if (on && c.log().empty()) c.print("Developer console. help lists the commands; Tab finishes a name; Esc or ~ closes it.");
    if (m_app) m_app->window().setTextInput(on);
}

bool DevConsoleModule::handle(const InputEvent& e) {
    DevConsole& c = DevConsole::get();
    const bool toggle = e.type == EventType::KeyDown && e.key == Key::Grave && (e.mods & Mod::Shift);
    if (toggle) {
        if (!e.repeat) setOpen(!c.open());
        m_skipText = true;
        return true;
    }
    if (!c.open()) return false;
    switch (e.type) {
    case EventType::TextInput:
        if (m_skipText && (e.text == "~" || e.text == "`")) {
            m_skipText = false;
            return true;
        }
        m_skipText = false;
        m_line += e.text;
        return true;
    case EventType::KeyDown:
        switch (e.key) {
        case Key::Return:
        case Key::KeypadEnter:
            if (!e.repeat) {
                const std::string line = m_line;
                m_line.clear();
                c.run(line);
            }
            break;
        case Key::Backspace:
            if (!m_line.empty()) {
                // One UTF-8 character back.
                size_t n = m_line.size() - 1;
                while (n > 0 && (static_cast<unsigned char>(m_line[n]) & 0xC0) == 0x80) --n;
                m_line.erase(n);
            }
            break;
        case Key::Up: m_line = c.historyStep(-1); break;
        case Key::Down: m_line = c.historyStep(1); break;
        case Key::Tab: {
            const std::string done = c.completeLine(m_line);
            if (done == m_line && m_line.find(' ') == std::string::npos) {
                std::string all;
                for (const std::string& s : c.complete(m_line)) all += (all.empty() ? "" : "  ") + s;
                if (!all.empty()) c.print(all);
            }
            m_line = done;
            break;
        }
        case Key::Escape:
            if (!e.repeat) setOpen(false);
            break;
        default: break;
        }
        return true;
    case EventType::KeyUp: return false; // a key held when it opened is let go in the game too
    case EventType::MouseDown:
    case EventType::MouseUp:
    case EventType::MouseWheel:
    case EventType::PadButtonDown:
    case EventType::PadButtonUp: return true;
    default: return false;
    }
}

// A dark band over the top third of the screen: the last lines, then the line being typed with a cursor.
void DevConsoleModule::renderUi() {
    const DevConsole& c = DevConsole::get();
    if (!c.open()) return;
    const gui::Vec2 screen = gui::displaySize();
    if (screen.x < 1.0f || screen.y < 1.0f) return;
    gui::DrawList dl = gui::foregroundDrawList();
    const float size = std::clamp(screen.y / 40.0f, 14.0f, 26.0f), line = size * 1.25f, pad = size * 0.6f;
    const float height = std::max(screen.y * 0.36f, line * 6.0f);
    dl.addRectFilled(gui::Vec2(0.0f, 0.0f), gui::Vec2(screen.x, height), ui::srgb(0.03f, 0.03f, 0.04f, 0.96f));
    dl.addLineH(0.0f, screen.x, height, ui::srgb(0.95f, 0.55f, 0.15f, 1.0f), 2.0f);
    const int rows = std::max(1, static_cast<int>((height - pad * 2.0f - line) / line));
    const auto& log = c.log();
    const size_t first = log.size() > static_cast<size_t>(rows) ? log.size() - static_cast<size_t>(rows) : 0;
    float y = pad;
    for (size_t i = first; i < log.size(); ++i, y += line) {
        const bool typed = log[i].rfind("> ", 0) == 0;
        dl.addText(nullptr, size, gui::Vec2(pad, y), typed ? ui::srgb(0.95f, 0.75f, 0.45f, 1.0f) : ui::srgb(0.85f, 0.87f, 0.9f, 1.0f), log[i].c_str());
    }
    const float inputY = height - pad - line;
    const bool blink = static_cast<int>(gui::time() * 2.0) % 2 == 0;
    const std::string shown = "] " + m_line + (blink ? "_" : " ");
    dl.addText(nullptr, size, gui::Vec2(pad, inputY), ui::srgb(1.0f, 1.0f, 1.0f, 1.0f), shown.c_str());
}

} // namespace khy
