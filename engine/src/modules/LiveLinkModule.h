#pragma once

// The live link (task 227, docs/AGENT_TOOLS.md "Live link"): a running game
// or editor answers requests from this computer, so a person's script or an
// AI agent (./khy live, the MCP server's `live` tool) can work with it the
// way a person at the keyboard does: run Lua, run any editor command, take a
// picture, read the problems and the log.
//
// One JSON object per line each way, on 127.0.0.1 port 7357 (the next free
// one up to 7366 when another program has it):
//   {"what":"ping"}                         -> {"ok":true,"program":"Climb Race","frame":812,...}
//   {"what":"lua","arg":"print(1+1)"}       -> {"ok":true,"output":["2"],"problems":[]}
//   {"what":"command","arg":"list"}         -> {"ok":true,"commands":[{"id":"view.problems",...}]}
//   {"what":"command","arg":"run.toggle"}   -> {"ok":true}
//   {"what":"shot","arg":"out/look.png"}    -> {"ok":true,"picture":"/abs/out/look.png"}
//   {"what":"open","arg":"climb_race"}     -> starts that project with the editor (as a double-click on the Projects page)
//   {"what":"problems"} / {"what":"log","arg":"50"} / {"what":"quit"}
//
// Developer builds only (khy/DevTools.h), and only when asked: KHY_LIVE=1
// (./khy open and the editor's Projects page set it), or KHY_LIVE=<port>.
// Application::run adds it, like the editor.

#include "khy/Module.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class EditorModule;

namespace live {
class LiveServer;
}

class LiveLinkModule : public Module {
public:
    LiveLinkModule();
    ~LiveLinkModule() override;
    const char* name() const override { return "LiveLink"; }
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void shutdown() override;

    // Starts listening now, before any module exists (Application's constructor): the first things a test sends, a ping, are
    // answered from the socket's own thread with the stage the program is in. init() takes this server over. Safe to call twice.
    static void startEarly();
    // The port it listens on (0: not listening).
    uint16_t port() const;
    // The launcher opening a project (U-FAIL 5, 2026-11-25): it lets go of its port before the project's program starts, so
    // the project takes it at once (KHY_LIVE=<port> is handed on); takePortBack() listens again when the start failed.
    void releasePort();
    void takePortBack();
    // One request line in, the reply line out, or "" when the reply comes on a later frame
    // (lua, shot): what the socket does, for tests that have no socket.
    std::string handle(uint64_t client, const std::string& line);
    // A file an AI tool names: absolute as given; relative, from the first of `bases` (the project, the game folder) that
    // has it, else from the nearest folder above them that has it (the engine folder, for "games/<game>/scripts/x.lua").
    // Unchanged when none has it.
    static std::string resolveFile(const std::string& path, const std::vector<std::filesystem::path>& bases);
    // open_at, highlight, clear_highlights, pulse, suggest, suggestions, accept, reject (khy/AiTools.h)
    std::string aiTool(const std::string& what, const std::string& arg, const std::string& argsJson, EditorModule* editor);

private:
    struct Pending {
        uint64_t client = 0;
        int frames = 0;          // frames still to wait
        double seconds = 0.0;    // and at least this long (the log fills on its own thread)
        uint64_t afterSeq = 0;   // the log messages after this one are the answer
        std::string what;
        int key = 0;             // "keyup": the key to let go of
        bool handedOver = false; // "keyup": the key turned the editor's Game input on
    };
    void answer(uint64_t client, const std::string& line);
    // UI tests (tools/editor/uitest): real input, one action a frame, answered when the list is done.
public:
    struct UiAction {
        std::string kind;  // move down up wheel key keydown keyup text wait drop pad paddown padup axis (button: the pad button or axis)
        float a = 0, b = 0;
        int button = 1;
        std::string text;
    };

private:
    struct UiRun {
        uint64_t client = 0;
        std::vector<UiAction> actions;
        size_t next = 0;
        int waitFrames = 0;
    };
    bool startUiInput(uint64_t client, const std::string& arg, std::string* error);
public:
    // The actions of a ui_input list from its JSON text; false with the reason in `error`. {"tap":"Space"} is a key down and up in
    // one frame; {"tap":"Space","frames":N} holds it down for exactly N frames (G63).
    static bool parseUiActions(const std::string& arg, std::vector<UiAction>* out, std::string* error);
private:
    void stepUiInput();
    void finishPending(double dt);

    Application* m_app = nullptr;
    std::unique_ptr<live::LiveServer> m_server;
    // A port asked for by name (KHY_LIVE=<port>) that was still taken after the first 5 s: tried again twice a second for a
    // minute, so a launcher slow to close still hands it on (0: nothing to retry).
    uint16_t m_retryPort = 0;
    uint16_t m_releasedPort = 0; // the port releasePort() let go of
    double m_retryLeft = 0.0, m_retryWait = 0.0;
    std::vector<Pending> m_pending;
    std::vector<UiRun> m_uiRuns;
    std::vector<std::pair<uint64_t, std::string>> m_answers; // for handle() callers without a socket
    uint64_t m_frame = 0;
};

} // namespace khy
