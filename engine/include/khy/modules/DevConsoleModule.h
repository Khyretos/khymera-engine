#pragma once

// The developer console over any game (khy/DevConsole.h): ~ (Shift + the key left of 1) opens it, the game hears
// no keys while it is open, Enter runs the line, Up/Down the lines before, Tab finishes a name, Esc closes it.
// Application adds it to every developer build (not an exported or shipping game). Built-in commands: help, clear,
// timescale, fps, flag, god; ScriptModule adds lua, scene, reset_progress and the games' own (console.command).

#include "khy/HitchLog.h"
#include "khy/InputEvent.h"
#include "khy/Module.h"

#include <string>
#include <vector>

namespace khy {

// Draws and runs the developer console (Shift+` in developer builds).
class DevConsoleModule : public Module {
public:
    // The module's name.
    const char* name() const override { return "DevConsole"; }
    bool drawsOnGlTier() const override { return true; }
    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    void renderUi() override;
    void shutdown() override;

    // Opens or closes it (as ~ does).
    void setOpen(bool open);
    // True while the console is open.
    bool open() const;
    // The line being typed (tests, pictures).
    const std::string& line() const { return m_line; }
    // A key or typed text as if from the keyboard; true when the console took it (the game does not hear it).
    bool handle(const InputEvent& e);
    // The built-in commands (help, clear, timescale, fps, flag, god), on `app` (may be null: the ones it needs say so).
    static void addBuiltIns(Application* app);
    // The hitch log (G355, khy/HitchLog.h): fed every frame from the profiler's module times.
    HitchLog& hitches() { return m_hitches; }
    // The hitches command: the last slow frames and what took the time.
    std::string hitchesCommand(const std::vector<std::string>& args);
    // The scenario command: list, or run one (DevConsole::parseScenarioRun) and measure it (Application::startMeasure).
    std::string scenarioCommand(const std::vector<std::string>& args);

private:
    Application* m_app = nullptr;
    int m_claim = 0;
    std::string m_line;
    bool m_skipText = false; // the ~ that opened it also arrives as typed text
    int m_fps = 0;
    HitchLog m_hitches;
    // KHY_SCENARIO=<name>[:seconds] (KHY_SCENARIO_ARGS: more words): run it once the game has played 2 s and
    // the scenario is there, quit when it is measured (30 s without it: quit with an error). Only where the console
    // runs (khy/RuntimeFolder.h devConsoleAllowed): a development build always; an exported proof APK only with
    // KHY_DEV_CONSOLE=1 too (--esa env KHY_DEV_CONSOLE=1,KHY_SCENARIO=<name>; docs/EXPORT.md); a store or shipping build never.
    std::string m_startScenario;
    bool m_startScenarioQuit = false;
    float m_playedSeconds = 0.0f;
};

} // namespace khy
