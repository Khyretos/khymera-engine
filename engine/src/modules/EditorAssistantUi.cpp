// The AI assistant (task 227c, docs/ASSISTANT.md): a chat with your own model in the right side bar, which makes the
// game with you. It reads the manual, changes the game's files, runs the game and drives this editor (opens panels,
// picks things) through the engine's own tools. The work is tools/agent/khy_assistant.py, one run per turn (the same
// for people, the editor and agents); this panel types or records what you say, runs it and shows what it does.
// The set-up is one YAML file listing your models, speech server and MCP servers, the way Continue (continue.dev,
// Apache-2.0) sets up its models; Copilot Chat's side panel in VS Code is the layout idea.
#include "khy/Parse.h"
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"

#include "../ProjectList.h"
#include "DebugUi.h"
#include "EditorWindows.h"
#include "LiveLinkModule.h"
#include "khy/Application.h"
#include "khy/AudioBackend.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/ImpactSynth.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/constants.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>
#include <future>
#include <thread>
#include <vector>

namespace khy {

bool editorImageSize(const std::string& path, int& width, int& height); // EditorTwoDTools.cpp

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
namespace fs = std::filesystem;

namespace {

using editor_windows::kAssistant;
using editor_windows::kInspector;
constexpr int kMicRate = 16000; // what speech servers want
constexpr size_t kSayOnCommandLine = 8000; // longer than this goes to the assistant in a file (--say-file)

// One line of the conversation as the panel shows it.
struct Line {
    enum class Kind { You, Heard, Reply, Progress, Tool, Result, Error, Picture } kind; // Picture: text the file, detail the question
    std::string text, detail;
    bool ok = true;
    bool streaming = false; // still growing: the model's words arrive piece by piece
};
// A point tool call keeps the control and its note in `detail`, split by this, for its Show me button.
constexpr char kPointSplit = '\x1f';

// The microphone while the button is held: mono floats from the audio thread.
struct Recording {
    std::unique_ptr<AudioInput> input;
    std::mutex lock;
    std::vector<float> samples;
};

struct AssistantState {
    bool listed = false;
    fs::path repo, project, config;
    std::vector<std::string> models;
    bool speech = false;
    int model = 0;
    std::string setupError;           // why it can't run (no Python, no config)
    std::vector<std::string> mics; // the microphones, listed when the mic's right-click menu opens (G146)
    bool dictating = false; // the running helper only writes down what you said: it goes in the box (G137)
    bool chime = false;     // a reply or a question has come: play the ping once (G138)
    std::string input; // no limit: it grows as you type or paste (G136)
    std::vector<Line> lines;
    std::unique_ptr<platform::Process> process;
    std::string pending;
    bool turnSaid = false;  // this turn has shown a reply, an error or a question (G224: a turn that ended silently says so)
    std::string rawTail;    // the end of what the helper printed that was not an event (a Python error's traceback)
    std::unique_ptr<Recording> mic;
    bool scrollDown = false;
    bool envSaid = false;
    int dockFrames = 0;
    int focusFrames = 0; // after docking: make its tab the one shown
    std::string askFile; // where the assistant waits for the answer (its own path: the editor's working folder is not the assistant's)
    int askId = 0;       // the assistant waits for a yes or no (a whole file replaced, a new game)
    std::string askText;
    bool askPicture = false; // the question is about the picture above: Yes / No with a few words
    bool askRestart = false; // the question is whether the editor may restart: Restart now / Not now
    bool restartAfter = false; // "Restart now": once this turn has ended
    bool restartNow = false;   // it has: the editor restarts this frame
    char why[512] = {};
    std::string enlarged;    // the picture shown big (a click on it)
    // The conversations New conversation kept (khy_assistant.py --chats): listed when the History button opens.
    struct KeptChat {
        std::string file, when, first;
        int messages = 0;
        std::string title; // a name given to it (a tab double-clicked), "" for none
    };
    std::vector<KeptChat> kept;
    std::string openTitle;              // the open conversation's name ("" for none)
    std::future<std::string> chatsRun;  // the tabs' list (--chats), read on a worker at set-up
    std::string renaming;               // the conversation whose tab was double-clicked ("chat.json": the open one)
    std::string pendingOpen;            // a kept tab clicked once: opened once no second click has come (a double-click names it)
    double pendingAt = 0.0;
    char renameTo[64] = {};
    bool clearAsked = false; // "Delete old conversations" was pressed once: the second press deletes
    // The open conversation as History lists it (--chats "open"; file empty before anything was said). G287 (BUILD
    // 179adf965): the list showed 1 of 2 conversations because the open one was left out.
    KeptChat openChat;
    std::string deleteAsked; // a kept conversation's bin was pressed once (its file): the second press deletes that one (G133)
    std::future<std::string> setupRun; // setUp's model list, read on a worker: the editor never waits for Python
    std::future<std::string> testRun;  // the Test connection button's answer (khy_assistant.py --test), read on a worker
    std::unique_ptr<platform::Process> popOut; // the chat in its own window (Pop out); the panel waits while it runs
    bool alone = false;                         // this program is that window (KHY_EDITOR_PAGE=assistant)
    uint16_t editorPort = 0;                    // alone: the editor's live link, which its tools and Show me work on
    bool focusInput = false;                    // assistantDraft: the box gets the keyboard next frame
    gui::Id lastDock = 0;                       // the dock it was last in: Dock back puts it there again
    // Is the model's server up (khy_assistant.py --ping, on a worker)? The status row and the setup card read it.
    std::future<std::string> pingRun;
    enum class Link { Unknown, Checking, Connected, Missing } link = Link::Unknown;
    std::string linkWhy;       // plain words, never the server's address
    int pingedModel = -1;      // the model the answer is about (picking another asks again)
    bool modelPicked = false;  // the remembered model (prefs) has been selected in the new list
    float cost = 0.0f;         // dollars the running (or last) task has cost
    int steps = 0;             // requests it has made
    int context = 0, window = 0; // tokens the last request read, and the most the model can (0: not known)
    double spentTokens = 0.0;    // every token this conversation has used, and what it cost (kept beside the chat)
    float spentUsd = 0.0f;
    // The pills under the text box: what the assistant has to work with (khy_assistant.py --tools, on a worker).
    struct Capability {
        std::string id, label, why, kind;
        int count = 0;
        bool ok = true;
        struct Item {
            std::string name, about;
        };
        std::vector<Item> items; // what is in it (each tool, skill or server tool), listed when the pill is clicked
    };
    int openPill = -1;        // the pill whose list is open
    std::string pillFilter;   // the list's search box
    std::vector<Capability> capabilities;
    std::vector<std::string> attachments; // files dropped on the panel, sent with the next message
    glm::vec2 panelMin{0.0f}, panelMax{0.0f};
    float bottomHeight = 0.0f; // everything under the chat as last drawn (question, files, box, pills): kept free
    std::future<std::string> capabilityRun;
};

// What a tool call is doing, in plain words, for the chat's step list.
std::string stepWords(const std::string& tool) {
    static const std::pair<const char*, const char*> kWords[] = {
        { "read", "Reading" }, { "write", "Writing" }, { "edit", "Editing" }, { "append", "Adding to" }, { "find", "Searching" },
        { "docs", "Looking up the manual" }, { "design", "Reading the game's design" }, { "lessons", "Looking up lessons" }, { "files", "Listing files" }, { "project", "Looking at the project" },
        { "projects", "Listing projects" }, { "run", "Running the game" }, { "shot", "Taking a picture" }, { "live", "Working in the editor" },
        { "play", "Playing the game" }, { "assets", "Searching the asset packs" }, { "import_asset", "Importing assets" }, { "skill", "Reading a skill" },
        { "show", "Showing you a picture" }, { "restart_editor", "Asking to restart the editor" }, { "delete_file", "Deleting a file" }, { "web_search", "Searching the web" }, { "web_fetch", "Reading a web page" } };
    for (const auto& [name, words] : kWords)
        if (tool == name) return words;
    return tool;
}

AssistantState& state() {
    static AssistantState s;
    return s;
}

std::string python() { return pythonProgram(); } // the download's own, else the PC's

std::string scriptIn(const fs::path& repo) { return (repo / "tools" / "agent" / "khy_assistant.py").string(); }
std::string script(const AssistantState& s) { return scriptIn(s.repo); }

// Runs the assistant script once and waits for it (the model list: quick, no network).
std::string runIn(const fs::path& repo, std::vector<std::string> args, int maxSpins = 2000) {
    platform::ProcessSpec spec;
    spec.args = { python(), "-X", "utf8", scriptIn(repo) };
    spec.args.insert(spec.args.end(), args.begin(), args.end());
    spec.workingFolder = repo.string();
    spec.captureOutput = true;
    std::string error, out;
    auto p = platform::Process::start(spec, &error);
    if (!p) return {};
    char buf[4096];
    for (int spins = 0; spins < maxSpins; ++spins) {
        for (size_t n; (n = p->readOutput(buf, sizeof buf)) > 0;) out.append(buf, n);
        if (p->finished()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    for (size_t n; (n = p->readOutput(buf, sizeof buf)) > 0;) out.append(buf, n);
    return out;
}

std::string runNow(const AssistantState& s, std::vector<std::string> args) { return runIn(s.repo, std::move(args)); }

void loadHistory(AssistantState& s) {
    s.lines.clear();
    if (std::ifstream totals(s.project / ".khy" / "assistant" / "totals.json"); totals)
        if (const nlohmann::json t = nlohmann::json::parse(totals, nullptr, false); t.is_object()) {
            s.context = t.value("context", 0);
            s.window = t.value("window", 0);
            s.spentTokens = t.value("tokens", 0.0);
            s.spentUsd = t.value("usd", 0.0f);
        }
    std::ifstream in(s.project / ".khy" / "assistant" / "chat.json");
    if (!in) return;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_array()) return;
    for (const auto& m : j) {
        if (!m.is_object()) continue;
        const std::string role = m.value("role", std::string());
        const std::string text = m.contains("content") && m["content"].is_string() ? m["content"].get<std::string>() : std::string();
        if (role == "user") {
            if (!m.value("_internal", false)) s.lines.push_back({ Line::Kind::You, text, {} }); // the helper's own reminders stay out
        }
        else if (role == "assistant" && !text.empty()) s.lines.push_back({ Line::Kind::Reply, text, {} });
        else if (role == "tool" && !m.value("_shown", std::string()).empty()) s.lines.push_back({ Line::Kind::Picture, m.value("_shown", std::string()), {} });
        else if (role == "tool") s.lines.push_back({ Line::Kind::Tool, m.value("name", std::string("tool")), {} });
    }
    s.scrollDown = true;
}

// The helper's answer about the kept conversations (--chats and the rest): the list, the open one's name; what went wrong.
std::string readKeptChats(AssistantState& s, const std::string& out) {
    const nlohmann::json j = nlohmann::json::parse(out, nullptr, false);
    if (!j.is_object()) return "The assistant's helper did not answer.";
    s.kept.clear();
    for (const auto& c : j.value("chats", nlohmann::json::array()))
        if (c.is_object())
            s.kept.push_back({ c.value("file", std::string()), c.value("when", std::string()), c.value("first", std::string()), c.value("messages", 0),
                               c.value("title", std::string()) });
    s.openTitle = j.value("open_title", std::string());
    s.openChat = {};
    if (const auto o = j.find("open"); o != j.end() && o->is_object())
        s.openChat = { o->value("file", std::string()), o->value("when", std::string()), o->value("first", std::string()), o->value("messages", 0),
                       o->value("title", std::string()) };
    return j.value("error", std::string());
}

// --chats / --open-chat / --clear-chats / --rename-chat: the kept conversations, and what went wrong in plain words ("" when nothing).
std::string keptChats(AssistantState& s, std::vector<std::string> args) {
    if (s.project.empty()) return "Open a project first: its conversations are kept in its folder.";
    args.insert(args.end(), { "--project", s.project.string() });
    return readKeptChats(s, runNow(s, args));
}

void setUp(AssistantState& s, Application* app) {
    s.listed = true;
    s.project = currentProjectFolder();
    if (s.project.empty() && app)
        if (auto* scripts = app->getModule<ScriptModule>(); scripts && !scripts->gameFolder().empty()) s.project = fs::path(scripts->gameFolder()).parent_path();
    // The assistant's tools: the source folder's, an install's or a download's own (its install/ payload), found from
    // where the editor is (Kees's PC 2026-12-01: an installed editor said they were missing and asked for KHY_REPO).
    std::vector<fs::path> looked;
    s.repo = projects::findAgentTools(programsRoot(), s.project, &looked);
    if (s.repo.empty()) {
        std::string where;
        for (size_t i = 0; i < looked.size() && i < 3; ++i) where += (i ? ", " : "") + looked[i].string();
        s.setupError = "The assistant's tools (tools/agent/khy_assistant.py) are not in this editor's folder or the ones above it (" + where +
                       "...). Install Khymera Engine again, or keep the download's install/ folder next to its editor/ folder.";
        return;
    }
    std::vector<std::string> args = { "--models" };
    if (!s.project.empty()) args.insert(args.end(), { "--project", s.project.string() });
    // Python starts in a tenth of a second to a second: on a worker, read by setUpDone once it is there.
    s.setupRun = std::async(std::launch::async, [repo = s.repo, args] { return runIn(repo, args); });
    if (!s.project.empty()) // the conversation tabs
        s.chatsRun = std::async(std::launch::async, [repo = s.repo, project = s.project.string()] { return runIn(repo, { "--chats", "--project", project }); });
    loadHistory(s);
}

// Asks, on a worker, whether the picked model's server answers (a quick look at its model list, no question to it).
void startPing(AssistantState& s) {
    if (s.repo.empty() || s.models.empty()) return;
    s.pingedModel = std::clamp(s.model, 0, int(s.models.size()) - 1);
    std::vector<std::string> args = { "--ping", "--model", s.models[size_t(s.pingedModel)] };
    if (!s.project.empty()) args.insert(args.end(), { "--project", s.project.string() });
    s.link = AssistantState::Link::Checking;
    s.pingRun = std::async(std::launch::async, [repo = s.repo, args] { return runIn(repo, args); });
}

// The ping's answer, once it is there.
void pingDone(AssistantState& s) {
    if (!s.pingRun.valid() || s.pingRun.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const std::string out = s.pingRun.get();
    s.link = AssistantState::Link::Missing;
    s.linkWhy = "the assistant's helper did not answer";
    std::istringstream lines(out);
    for (std::string line; std::getline(lines, line);) {
        const nlohmann::json j = line.empty() || line.front() != '{' ? nlohmann::json() : nlohmann::json::parse(line, nullptr, false);
        if (!j.is_object()) continue;
        if (j.value("type", "") == "status") {
            s.link = j.value("connected", false) ? AssistantState::Link::Connected : AssistantState::Link::Missing;
            s.linkWhy = j.value("why", std::string());
        } else if (j.value("type", "") == "error") {
            s.linkWhy = j.value("text", s.linkWhy);
        }
    }
    log::get("Editor")->info("assistant: model {} {}", s.pingedModel, s.link == AssistantState::Link::Connected ? "connected" : "not connected");
}

// The model list setUp asked for, once it is there: false while it is still coming.
bool setUpDone(AssistantState& s) {
    if (!s.setupRun.valid()) return true;
    if (s.setupRun.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    const std::string out = s.setupRun.get();
    const size_t brace = out.find('{');
    const nlohmann::json j = brace == std::string::npos ? nlohmann::json() : nlohmann::json::parse(out.substr(brace), nullptr, false);
    if (j.is_object() && j.contains("models")) {
        s.config = j.value("config", std::string());
        s.speech = j.value("speech", false);
        s.models.clear();
        for (const auto& m : j["models"])
            if (m.is_object()) s.models.push_back(m.value("name", std::string("model")));
        s.setupError.clear();
        s.modelPicked = false;
        std::vector<std::string> ask = { "--tools" };
        if (!s.project.empty()) ask.insert(ask.end(), { "--project", s.project.string() });
        s.capabilityRun = std::async(std::launch::async, [repo = s.repo, ask] { return runIn(repo, ask, 6000); });
    } else if (j.is_object() && j.value("type", "") == "error") {
        s.setupError = j.value("text", std::string("the assistant's config could not be read"));
    } else {
        s.setupError = std::string("Can't run ") + python() + " " + script(s) + (out.empty() ? std::string() : ": " + out.substr(0, 300));
    }
    return true;
}

// One line the helper printed: an event (JSON) or, when not, text kept for the end of the turn.
void handleLine(AssistantState& s, const std::string& line) {
    const nlohmann::json j = line.empty() || line.front() != '{' ? nlohmann::json() : nlohmann::json::parse(line, nullptr, false);
    if (!j.is_object()) { // not an event: Python's own error text, kept to show if the turn ends without a word
        if (!line.empty()) {
            s.rawTail += line + "\n";
            if (s.rawTail.size() > 1200) s.rawTail.erase(0, s.rawTail.size() - 1200);
            log::get("Editor")->info("assistant: {}", line);
        }
        return;
    }
    const std::string type = j.value("type", std::string());
    if (type == "heard" && s.dictating) { // what you said goes in the box, after what is typed there: Enter sends it
        const std::string heard = j.value("text", std::string());
        if (!s.input.empty() && !heard.empty() && !std::isspace(static_cast<unsigned char>(s.input.back()))) s.input += ' ';
        s.input += heard;
        s.focusInput = true;
    } else if (type == "heard") s.lines.push_back({ Line::Kind::Heard, j.value("text", std::string()), {} });
    else if (type == "delta" || type == "progress") { // words as they arrive: they grow the last line of their kind
        const Line::Kind kind = type == "delta" ? Line::Kind::Reply : Line::Kind::Progress;
        if (s.lines.empty() || !s.lines.back().streaming || s.lines.back().kind != kind) {
            s.lines.push_back({ kind, {}, {} });
            s.lines.back().streaming = true;
        }
        s.lines.back().text += j.value("text", std::string());
    } else if (type == "cost") {
        s.cost = j.value("usd", 0.0f);
        s.steps = j.value("steps", 0);
        s.context = j.value("context", 0);
        s.window = j.value("window", 0);
        s.spentTokens = j.value("spentTokens", s.spentTokens);
        s.spentUsd = j.value("spentUsd", s.spentUsd);
    } else if (type == "reply") {
        const std::string text = j.value("text", std::string());
        if (!s.lines.empty() && s.lines.back().streaming && s.lines.back().kind == Line::Kind::Reply) { // the same words, whole
            s.lines.back().text = text;
            s.lines.back().streaming = false;
        } else {
            s.lines.push_back({ Line::Kind::Reply, text, {} });
        }
    }
    else if (type == "error") s.lines.push_back({ Line::Kind::Error, j.value("text", std::string()), {} });
    else if (type == "unanswered") {
        if (s.askId == j.value("id", 0)) s.askId = 0;
        const char* meant = s.askPicture ? " minutes. It was not taken as a no; answer in your next message: " : " minutes, so it counted as no: ";
        s.lines.push_back({ Line::Kind::Error, "No answer in " + std::to_string(j.value("minutes", 10)) + meant + s.askText, {} });
    }
    else if (type == "ask" || type == "picture" || type == "restart") {
        s.askId = j.value("id", 0);
        s.askFile = j.value("file", std::string());
        s.askText = j.value("text", std::string());
        s.askRestart = type == "restart";
        if (s.askRestart) s.askText = "Restart the editor now? " + s.askText;
        s.askPicture = type == "picture";
        s.chime = true; // it waits for you
        if (s.askPicture) {
            s.why[0] = '\0';
            s.lines.push_back({ Line::Kind::Picture, j.value("path", std::string()), s.askText });
        }
    }
    else if (type == "tool") {
        std::string args;
        if (j.contains("args") && j["args"].is_object())
            for (const auto& [k, v] : j["args"].items()) args += (args.empty() ? "" : ", ") + k + "=" + (v.is_string() ? v.get<std::string>() : v.dump());
        if (args.size() > 160) args = args.substr(0, 157) + "...";
        const std::string tool = j.value("name", std::string());
        if (tool == "point" && j.contains("args") && j["args"].is_object())
            args = j["args"].value("control", std::string()) + kPointSplit + j["args"].value("note", std::string());
        s.lines.push_back({ Line::Kind::Tool, tool, args });
    } else if (type == "result" && j.value("name", std::string()) != "show") { // the picture and your answer say it
        s.lines.push_back({ Line::Kind::Result, j.value("name", std::string()), j.value("text", std::string()), j.value("ok", true) });
    }
    if (type == "reply" || type == "error" || type == "unanswered" || type == "ask" || type == "picture" || type == "restart" || type == "heard")
        s.turnSaid = true;
    s.scrollDown = true;
}

// The answer to the assistant's question, in the file it waits on (khy_assistant.py file_answer). Checked: a write the
// project guard refused, or that failed, left the assistant waiting out its ten minutes with your answer given (Kees
// 2026-12-04 00:44-00:54: "I responded yes that's it and he waited 10 minutes"). The assistant's own answer file is
// the editor's, so a refused one is written all the same, and the log says why.
void writeAnswer(AssistantState& s, const std::string& words) {
    const fs::path file = !s.askFile.empty() ? fs::path(s.askFile) : s.project / ".khy" / "assistant" / ("answer-" + std::to_string(s.askId));
    std::string why;
    if (!khy::isolation::checkWrite(file, &why)) {
        // The folder the assistant waits in is the editor's own: allowed by name (as a folder picked in a dialog), and said.
        khy::isolation::allowWritesIn(file.parent_path());
        log::get("Editor")->warn("assistant answer to {}: {}; its folder is allowed for the assistant", file.string(), why);
    }
    std::error_code ec;
    khy::isolation::makeFolders(file.parent_path(), ec);
    khy::isolation::ofstream out(file);
    out << words;
    out.close();
    if (out) return;
    log::get("Editor")->warn("assistant answer to {}: it can't be written: the assistant will wait out its question", file.string());
    if (!out) s.lines.push_back({ Line::Kind::Error, "Your answer could not be written to " + file.string() + ". Stop the answer and send it again.", {} });
}

// Everything printed so far, line by line; `all` takes a last line with no newline too (the helper has ended).
void readAll(AssistantState& s, bool all) {
    char buf[4096];
    for (size_t n; (n = s.process->readOutput(buf, sizeof buf)) > 0;) {
        s.pending.append(buf, n);
        for (size_t nl; (nl = s.pending.find('\n')) != std::string::npos;) {
            const std::string line = s.pending.substr(0, nl);
            s.pending.erase(0, nl + 1);
            handleLine(s, line);
        }
    }
    if (all && !s.pending.empty()) {
        const std::string line = s.pending;
        s.pending.clear();
        handleLine(s, line);
    }
}

void readEvents(AssistantState& s) {
    if (!s.process) return;
    readAll(s, false);
    int code = 0;
    if (s.process->finished(&code)) {
        // What it printed just before it ended is still in the pipe (G224, Kees's PC: the panel went green and the reply
        // never showed): read it all before letting go of the program.
        readAll(s, true);
        s.process.reset();
        if (!s.turnSaid && !s.dictating) {
            std::string why = "The assistant ended without an answer";
            why += code != 0 ? " (it stopped with error " + std::to_string(code) + ")." : ".";
            const size_t at = s.rawTail.find_last_not_of('\n');
            if (at != std::string::npos) why += " It said:\n" + s.rawTail.substr(0, at + 1);
            else why += " Try again, or press Test connection to check the model.";
            s.lines.push_back({ Line::Kind::Error, why, {} });
            s.scrollDown = true;
        }
        s.restartNow = s.restartAfter && code == 0; // the chat is saved: the helper has ended
        if (s.restartAfter && code != 0) s.lines.push_back({ Line::Kind::Error, "The editor was not restarted: the task ended with an error.", {} });
        s.restartAfter = false;
        if (code == 0 && !s.dictating) s.chime = true; // the answer is in
        s.dictating = false;
        s.askId = 0;
        s.pending.clear();
        log::get("Editor")->info("assistant turn finished ({})", code);
    }
}

// A live waveform of the last second and a half the microphone heard, as a strip the width of the panel: bars, loud
// ones orange. Voice chats and recorders show this so you know it is listening (G146).
void micWave(Recording& rec, float fs) {
    constexpr int kBars = 72;
    constexpr size_t kWindow = size_t(kMicRate) * 3 / 2;
    std::array<float, kBars> peak{};
    {
        std::lock_guard<std::mutex> g(rec.lock);
        const size_t n = rec.samples.size(), from = n > kWindow ? n - kWindow : 0;
        for (size_t i = from; i < n; ++i) {
            const size_t bar = (i - from) * kBars / kWindow;
            if (bar < peak.size()) peak[bar] = std::max(peak[bar], std::abs(rec.samples[i]));
        }
    }
    const glm::vec2 at = gui::cursorScreenPos();
    const float w = std::max(gui::contentRegionAvail().x - fs * 2.6f, fs * 6.0f), h = fs * 1.8f;
    gui::DrawList dl = gui::windowDrawList();
    dl.addRectFilled(at, at + glm::vec2(w, h), ui::colour(ui::Colour::Slate, 0.35f), fs * 0.3f);
    const float step = w / float(kBars), mid = at.y + h * 0.5f;
    for (int i = 0; i < kBars; ++i) {
        const float level = std::min(1.0f, std::sqrt(peak[size_t(i)]) * 1.4f); // the square root: quiet speech still shows
        const float half = std::max(1.0f, level * (h * 0.45f));
        const float x = at.x + step * (float(i) + 0.5f);
        dl.addLine(glm::vec2(x, mid - half), glm::vec2(x, mid + half), ui::colour(level > 0.7f ? ui::Colour::Orange : ui::Colour::Mist, 0.9f),
                   std::max(1.0f, step * 0.6f));
    }
    gui::dummy(glm::vec2(w, h));
    ui::explain("Listening", "What the microphone hears now. Press the microphone again to put what you said in the box. Right-click it to pick another microphone.");
}

bool writeWav(const fs::path& file, const std::vector<float>& mono) {
    khy::isolation::ofstream out(file, std::ios::binary);
    if (!out) return false;
    auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t bytes = uint32_t(mono.size() * 2);
    out.write("RIFF", 4);
    u32(36 + bytes);
    out.write("WAVEfmt ", 8);
    u32(16);
    u16(1); // PCM
    u16(1); // mono
    u32(kMicRate);
    u32(kMicRate * 2);
    u16(2);
    u16(16);
    out.write("data", 4);
    u32(bytes);
    for (float f : mono) u16(uint16_t(int16_t(std::clamp(f, -1.0f, 1.0f) * 32767.0f)));
    return bool(out);
}

// Conversation tabs under the model picker (Kees 2026-12-04): the open one, then the newest kept ones; a click carries one
// on (the open one is kept in its place), a double-click names it. All of them stay in History.
void assistantTabs(AssistantState& s) {
    if (s.chatsRun.valid() && s.chatsRun.wait_for(std::chrono::seconds(0)) == std::future_status::ready) readKeptChats(s, s.chatsRun.get());
    if (s.project.empty()) return;
    constexpr size_t kTabs = 6;
    const bool busy = s.process != nullptr;
    std::string open, rename;
    const auto label = [](const std::string& title, const std::string& first, const std::string& when) {
        std::string l = !title.empty() ? title : !first.empty() ? first : when;
        if (l.size() > 22) l = l.substr(0, 20) + "...";
        return l;
    };
    if (gui::beginTabBar("##chats", gui::TabBarFlags::FittingPolicyScroll | gui::TabBarFlags::NoTooltip)) {
        const std::string mine = (s.openTitle.empty() ? std::string("This conversation") : s.openTitle) + "##open";
        if (gui::beginTabItem(mine.c_str(), nullptr, gui::TabItemFlags::NoReorder)) gui::endTabItem();
        if (gui::isItemHovered() && gui::isMouseDoubleClicked(MouseButton::Left)) rename = "chat.json";
        ui::tip("The open conversation. Double-click to name it.");
        for (size_t i = 0; i < s.kept.size() && i < kTabs; ++i) {
            const AssistantState::KeptChat& c = s.kept[i];
            const std::string l = label(c.title, c.first, c.when) + "##" + c.file;
            if (gui::tabItemButton(l.c_str(), gui::TabItemFlags::NoReorder) && !busy && s.pendingOpen.empty()) {
                s.pendingOpen = c.file;
                s.pendingAt = gui::time();
            }
            if (gui::isItemHovered() && gui::isMouseDoubleClicked(MouseButton::Left)) { rename = c.file; s.pendingOpen.clear(); }
            ui::tip(busy ? "Wait for the answer (or Stop) to change conversations." : (c.when + ", " + std::to_string(c.messages) +
                                                                                        " messages. Click to carry it on; double-click to name it.").c_str());
        }
        gui::endTabBar();
    }
    // A click carries the conversation on once it is clearly not the first half of a double-click.
    if (!s.pendingOpen.empty() && gui::time() - s.pendingAt > 0.35) {
        open.swap(s.pendingOpen);
        s.pendingOpen.clear();
    }
    if (!open.empty()) {
        if (const std::string why = keptChats(s, { "--open-chat", open }); !why.empty()) s.lines.push_back({ Line::Kind::Reply, why, {} });
        else loadHistory(s);
    }
    if (!rename.empty()) {
        s.renaming = rename;
        std::string now = rename == "chat.json" ? s.openTitle : std::string();
        for (const AssistantState::KeptChat& c : s.kept)
            if (c.file == rename) now = c.title;
        std::snprintf(s.renameTo, sizeof(s.renameTo), "%s", now.c_str());
        gui::openPopup("assistantRename");
    }
    if (gui::beginPopup("assistantRename")) {
        ui::heading(tb::Pencil, "Name the conversation");
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        const bool enter = gui::inputText("##name", s.renameTo, sizeof(s.renameTo), gui::InputTextFlags::EnterReturnsTrue);
        if (enter || ui::button(tb::Check, "Name it", "Keeps the name with the conversation (empty: none).")) {
            keptChats(s, { "--rename-chat", s.renaming, "--title", s.renameTo });
            gui::closeCurrentPopup();
        }
        gui::endPopup();
    }
}

} // namespace

void EditorModule::assistantStart(const std::string& said, const std::string& audio, const std::string& shown) {
    AssistantState& s = state();
    if (s.process || s.repo.empty()) return;
    std::vector<std::string> args = { python(), "-X", "utf8", script(s) };
    if (!audio.empty()) {
        args.insert(args.end(), { "--audio", audio });
        if (s.dictating) args.emplace_back("--transcribe-only");
    }
    else if (said.size() <= kSayOnCommandLine) args.insert(args.end(), { "--say", said });
    else {
        // Long text goes in a file: a command line has a length limit (about 32 000 characters on Windows), the box has none.
        // It sits beside said.wav in the project's .khy/assistant folder and is written again for each long message.
        const fs::path file = (s.project.empty() ? s.repo : s.project) / ".khy" / "assistant" / "said.txt";
        std::error_code ec;
        khy::isolation::makeFolders(file.parent_path(), ec);
        khy::isolation::ofstream out(file, std::ios::binary);
        out << said;
        out.close();
        if (out) args.insert(args.end(), { "--say-file", file.string() });
        else args.insert(args.end(), { "--say", said.substr(0, kSayOnCommandLine) });
    }
    std::string attached;
    for (const std::string& file : s.attachments) {
        args.insert(args.end(), { "--attach", file });
        attached += (attached.empty() ? "" : ", ") + fs::path(file).filename().string();
    }
    if (!s.project.empty()) args.insert(args.end(), { "--project", s.project.string(), "--ask-panel" });
    if (!s.alone) args.emplace_back("--can-restart"); // the popped-out chat is another program: it can't restart the editor
    if (s.model >= 0 && s.model < int(s.models.size())) args.insert(args.end(), { "--model", s.models[size_t(s.model)] });
    args.insert(args.end(), { "--steps", std::to_string(m_prefs.assistantSteps) });
    if (m_prefs.assistantSpendCap > 0) args.insert(args.end(), { "--max-cost", std::to_string(m_prefs.assistantSpendCap) });
    if (!m_prefs.assistantOff.empty()) args.insert(args.end(), { "--off", m_prefs.assistantOff });
    s.cost = 0.0f;
    s.steps = 0;
    s.turnSaid = false;
    s.rawTail.clear();
    if (s.alone && s.editorPort != 0) args.insert(args.end(), { "--live", std::to_string(s.editorPort) });
    else if (auto* live = m_app ? m_app->getModule<LiveLinkModule>() : nullptr; live && live->port() != 0)
        args.insert(args.end(), { "--live", std::to_string(live->port()) });
    platform::ProcessSpec spec;
    spec.args = std::move(args);
    spec.workingFolder = s.repo.string();
    spec.captureOutput = true;
    // Its runs use this editor's own programs, not whatever build folder happens to be in the engine's source.
    spec.setEnvironment = { { "KHY_BIN", fs::path(programsRoot()).string() } };
    std::string error;
    s.process = platform::Process::start(spec, &error);
    if (!s.process) {
        s.lines.push_back({ Line::Kind::Error, "can't start " + python() + ": " + error, {} });
        return;
    }
    // The chat shows what the person asked; the model also gets the lines and how to answer (Ctrl+I: the task 236 mouse run
    // showed "Propose the change with the `suggest` tool ... (do not write the file yourself)" as if the person had typed it).
    if (audio.empty()) s.lines.push_back({ Line::Kind::You, (shown.empty() ? said : shown) + (attached.empty() ? std::string() : "\n*Attached: " + attached + "*"), {} });
    s.attachments.clear();
    s.scrollDown = true;
}

void EditorModule::popOutAssistant() {
    AssistantState& s = state();
    if (s.popOut) return;
    auto* live = m_app ? m_app->getModule<LiveLinkModule>() : nullptr;
    platform::ProcessSpec spec;
    const std::string self = platform::programFolder() + "khy_editor"
#ifdef _WIN32
                             + ".exe"
#endif
        ;
    std::error_code ec;
    // The editor program itself when it is there (khy_editor), else this program (a game run with the editor) again.
    spec.args = { fs::exists(self, ec) ? self : (fs::path(platform::programFolder()) / ".." / "editor" / "khy_editor").string() };
    spec.setEnvironment = { { "KHY_EDITOR", "1" }, { "KHY_EDITOR_PAGE", "assistant" }, { "KHY_WINDOW", "420x640" },
                            { "KHY_ASSISTANT_EDITOR", live ? std::to_string(live->port()) : std::string("0") } };
    if (!s.project.empty()) spec.setEnvironment.emplace_back("KHY_PROJECT_DIR", s.project.string());
    // Its own live link would take this editor's port: off, and none of the run-only switches of tests.
    spec.unsetEnvironment = { "KHY_LIVE", "KHY_SHOTS", "KHY_QUIT_AT_FRAME", "KHY_EDITOR_RUN", "KHY_INPUT_PLAYBACK", "KHY_INPUT_RECORD", "KHY_OPEN" };
    std::string error;
    s.popOut = platform::Process::start(spec, &error);
    if (!s.popOut) s.lines.push_back({ Line::Kind::Error, "The assistant's own window did not start: " + error, {} });
    else log::get("Editor")->info("assistant: in its own window ({})", spec.args[0]);
}

bool EditorModule::assistantAlone() {
    static const bool alone = [] {
        const char* page = std::getenv("KHY_EDITOR_PAGE");
        return page && std::string(page) == "assistant";
    }();
    return alone;
}

bool EditorModule::assistantWindow() {
    if (!assistantAlone()) return false;
    AssistantState& s = state();
    if (!s.alone) {
        s.alone = true;
        if (const char* port = std::getenv("KHY_ASSISTANT_EDITOR"); port && *port) s.editorPort = uint16_t(std::clamp(khy::toInt(port), 0, 65535));
    }
    m_prefs.showAssistant = true;
    assistantPanel();
    return true;
}

bool EditorModule::assistantDrop(const std::string& path, const glm::vec2& at) {
    AssistantState& s = state();
    if (!m_prefs.showAssistant || at.x < s.panelMin.x || at.y < s.panelMin.y || at.x >= s.panelMax.x || at.y >= s.panelMax.y) return false;
    std::error_code ec;
    if (fs::is_regular_file(path, ec)) s.attachments.push_back(path);
    return true;
}

std::string EditorModule::unsavedWork() const {
    const std::pair<bool, const char*> kinds[] = { { graphUnsaved(), "node graph" },       { uiPagesUnsaved(), "UI page" },
                                                   { clipEditsDirty(), "animation clip" }, { m_moodEdited, "mood" },
                                                   { clothEditsDirty(), "cloth" },         { hairEditsDirty(), "hair" },
                                                   { zonesDirty(), "zone" },               { wiresDirty(), "wire" },
                                                   { levelDirty(), "level" },              { thingsDirty(), "things" },
                                                   { m_interactDirty, "interaction" },     { tableDirty(), "table" } };
    std::string out;
    for (const auto& [dirty, name] : kinds)
        if (dirty) out += (out.empty() ? "" : ", ") + std::string(name);
    return out;
}

bool EditorModule::restartEditor(const std::filesystem::path& project, std::string* why) {
    if (!m_app) return false;
    // What can be saved is saved (the scene's edits and the code tabs); anything else left unsaved keeps the window open.
    if (m_undo.dirty() && !save(why)) return false;
    if (!saveAllCode(why)) return false;
    if (const std::string left = unsavedWork(); !left.empty()) {
        if (why) *why = "save your " + left + " first, then ask again.";
        return false;
    }
    return reopenEditor(project, why);
}

void EditorModule::sayStatus(const std::string& text, float seconds) {
    m_status = text;
    m_statusUntil = float(gui::time()) + seconds;
}

bool EditorModule::reopenEditor(const std::filesystem::path& project, std::string* why) {
    if (!m_app) return false;
    auto* live = m_app->getModule<LiveLinkModule>();
    const uint16_t port = live ? live->port() : 0;
    if (live) live->releasePort();
    if (!projects::reopen(project, port, why)) {
        if (live) live->takePortBack();
        return false;
    }
    log::get("Editor")->info("restarting the editor on {}", project.string());
    m_app->window().postQuit();
    return true;
}

bool EditorModule::assistantWorking() const { return state().process != nullptr && state().askId == 0; }

void EditorModule::assistantDraft(const std::string& text) {
    AssistantState& s = state();
    s.input = text;
    s.focusInput = true;
    showAssistant();
}

void EditorModule::showAssistant() {
    if (!m_prefs.showAssistant) {
        m_prefs.showAssistant = true;
        keepPrefs();
    }
    state().dockFrames = 3; // then its tab is brought to the front
    focusWindow(kAssistant);
}

void EditorModule::dockAssistantBeside(int dir) {
    // The game's middle node split once more: the chat gets a column at that side, as tall as the game, and stays in it in
    // every view (the Code view, the Animation view...), since a view only shows or hides panels, never moves this one.
    gui::dock::Node central;
    const unsigned space = m_app ? m_app->debugUi().dockSpaceId() : 0;
    if (space == 0 || !gui::dock::centralNode(space, central)) {
        m_status = "No place to dock the assistant: View > Reset Layout puts every panel back in its place";
        m_statusUntil = float(gui::time()) + 6.0f;
        return;
    }
    gui::Id rest = central.id;
    const gui::Id column = gui::dock::split(central.id, dir, 0.3f, &rest);
    gui::dock::put(kAssistant, column);
    log::get(name())->info("assistant docked in a column of its own on the {}", dir == gui::Dir::Right ? "right" : "left");
    state().dockFrames = 3;
}

void EditorModule::dockAssistantBack(unsigned lastDock) {
    // Back under the Inspector, as the layout first put it (defaultLayout). Its old dock when that is still the lower half
    // of the Inspector's column; ImGui drops an emptied dock, so usually the Inspector's dock is split again, the lower
    // part for the chat. A narrow window (panels tabbed) makes it a tab beside the Inspector, as the layout does.
    gui::dock::Window inspector;
    gui::dock::Node in, was;
    if (!gui::dock::window(gui::hash(kInspector), inspector) || inspector.dockId == 0 || !gui::dock::node(inspector.dockId, in)) {
        m_status = "No Inspector dock to put the assistant under: View > Reset Layout puts every panel back in its place";
        m_statusUntil = float(gui::time()) + 6.0f;
        return;
    }
    gui::Id to = 0;
    if (m_panelsTabbed) to = inspector.dockId;
    else if (lastDock != 0 && gui::dock::node(lastDock, was) && was.leaf && was.parent != 0 && was.parent == in.parent && was.splitAxis == 1 &&
             was.childIndex == 1)
        to = lastDock;
    else {
        gui::Id rest = inspector.dockId;
        to = gui::dock::split(inspector.dockId, gui::Dir::Down, 0.45f, &rest);
    }
    gui::dock::put(kAssistant, to);
    log::get(name())->info("assistant docked back under the Inspector");
    state().dockFrames = 3;
}

void EditorModule::assistantPanel() {
    AssistantState& s = state();
    readEvents(s); // a turn keeps going with the panel closed
    if (s.chime) { // G138: a soft ping when it answers or asks, so you can look away while it works
        s.chime = false;
        if (m_prefs.assistantPing && m_app)
            if (auto* audio = m_app->getModule<AudioModule>()) audio->playChime(Earcon::Activate, 0.5f); // its own chime when the game has no sounds
    }
    if (s.restartNow) {
        s.restartNow = false;
        std::string why;
        if (!restartEditor(s.project, &why)) s.lines.push_back({ Line::Kind::Error, "The editor was not restarted: " + why, {} });
    }
    if (!m_prefs.showAssistant) return;
    // G88: docked under the inspector, it hides with it (Ctrl+Alt+B gives the column to the main view) and is back,
    // with the conversation, when the inspector shows again. Floating, it stays.
    if (hiddenWithColumn(kAssistant, kInspector, m_showInspector)) return;
    if (!s.listed) setUp(s, m_app);
    const float fs = gui::fontSize();
    const std::string title = std::string(ui::utf8(tb::Robot).s) + "  Assistant" + kAssistant;
    // Its own place at the lower right, under the inspector (Kees 2026-11-24: "docked at the lower right, never closed by
    // other screens"): picking something shows the inspector without covering the chat. The layout puts it there; drag
    // its tab out to float it, or press Pop out for a window of its own.
    if (s.dockFrames > 0 && --s.dockFrames == 0) s.focusFrames = 2;
    if (s.focusFrames > 0 && --s.focusFrames == 0) focusWindow(kAssistant);
    if (s.popOut && s.popOut->finished()) s.popOut.reset(); // its window was closed: the chat is back here
    const bool wasShown = m_prefs.showAssistant;
    if (s.alone) { // the whole window is the chat
        const gui::Viewport* vp = gui::mainViewport();
        gui::setNextWindowPos(vp->workPos);
        gui::setNextWindowSize(vp->workSize);
    }
    const bool open = gui::begin(title.c_str(), s.alone ? nullptr : &m_prefs.showAssistant,
                                 s.alone ? gui::WindowFlags::NoDecoration | gui::WindowFlags::NoDocking | gui::WindowFlags::NoMove | gui::WindowFlags::NoSavedSettings : 0);
    if (wasShown != m_prefs.showAssistant) keepPrefs();
    if (!open) {
        s.panelMin = s.panelMax = glm::vec2(0.0f);
        gui::end();
        return;
    }
    s.panelMin = glm::vec2(gui::windowPos());
    s.panelMax = s.panelMin + glm::vec2(gui::windowWidth(), gui::windowHeight());
    if (s.popOut) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("The assistant is in its own window. Close that window to have it here again.");
        gui::popTextWrapPos();
        if (ui::button(tb::ArrowBackUp, "Bring it back here", "Close the assistant's own window and show the chat here again. The conversation is kept.")) {
            s.popOut->stop();
            s.popOut.reset();
            loadHistory(s);
        }
        gui::end();
        return;
    }
    if (!setUpDone(s)) {
        gui::textDisabled("Starting the assistant...");
        ui::explain("Starting", "The assistant's helper (tools/agent/khy_assistant.py) is reading its config and your models. The editor keeps running meanwhile.");
        gui::end();
        return;
    }
    if (!s.setupError.empty()) {
        ui::message(ui::Colour::Bad, s.setupError.c_str());
        if (ui::button(tb::Refresh, "Try again", "Read the assistant's config again (docs/ASSISTANT.md says what goes in it).")) setUp(s, m_app);
        gui::sameLine();
        if (ui::button(tb::Book, "AI setup guide", "Open the manual's page on setting up the assistant (docs/ASSISTANT.md) in the Manual tab."))
            openManualPage("docs/ASSISTANT.md");
        gui::end();
        return;
    }
    // The answer of the Test connection button: one line per model, speech server and MCP server, in plain words.
    if (s.testRun.valid() && s.testRun.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const std::string out = s.testRun.get();
        std::istringstream rows(out);
        bool any = false;
        for (std::string row; std::getline(rows, row);) {
            const nlohmann::json j = nlohmann::json::parse(row, nullptr, false);
            if (!j.is_object()) continue;
            if (j.value("type", "") == "test") {
                any = true;
                const bool ok = j.value("ok", false);
                s.lines.push_back({ ok ? Line::Kind::Reply : Line::Kind::Error,
                                    std::string(ok ? "OK: " : "Problem: ") + j.value("name", std::string("?")) + ": " + j.value("text", std::string()), {} });
            } else if (j.value("type", "") == "error") {
                any = true;
                s.lines.push_back({ Line::Kind::Error, j.value("text", std::string("the config could not be read")), {} });
            }
        }
        if (!any) s.lines.push_back({ Line::Kind::Error, "The connection test gave no answer. Is Python installed? (docs/setup/assistant-frontier.md)", {} });
        s.scrollDown = true;
    }
    // The model, a new conversation, the config.
    if (!s.modelPicked && !s.models.empty()) { // the one picked last time
        s.modelPicked = true;
        const auto at = std::find(s.models.begin(), s.models.end(), m_prefs.assistantModel);
        s.model = at == s.models.end() ? 0 : int(at - s.models.begin());
        startPing(s);
    }
    const bool running = s.process != nullptr;
    // One row (Kees 2026-11-27): the connection, the model, then the buttons. None is greyed while a task runs (Kees
    // 2026-12-04: "why are the settings greyed out when it starts working"): a new model or setting is used from the next
    // question, New conversation stops the answer first; only Undo waits, as the files are still being changed.
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(fs * 0.3f, gui::style().itemSpacing.y));
    // The model's server: yellow while asked, green when it answered, red when it did not, white with no model to ask. A
    // click tests every connection.
    {
        using L = AssistantState::Link;
        const bool none = s.models.empty(), ok = s.link == L::Connected, checking = s.link == L::Checking || s.link == L::Unknown;
        const std::string name = none ? std::string() : s.models[size_t(std::clamp(s.model, 0, int(s.models.size()) - 1))];
        const std::string said = (none ? std::string("No model is set up yet.")
                                  : ok ? "Connected to " + name + "."
                                  : checking ? "Checking whether " + name + " answers..."
                                             : "Not connected to " + name + ": the setup card below says what to do.") +
                                 "\nClick to test each model, the speech server and each MCP server (docs/setup/assistant-frontier.md).";
        // The state's colour in every icon theme: the monochrome theme draws other icons white (Kees 2026-11-27).
        ui::forceIconColour(ui::colour(none || (s.link == L::Missing && s.linkWhy.empty()) ? ui::Colour::Mist : ok ? ui::Colour::Good : checking ? ui::Colour::Warn : ui::Colour::Bad));
        const bool test = ui::iconButton(tb::PlugConnected, "testconnection", said.c_str());
        ui::forceIconColour(0);
        if (test && !s.testRun.valid()) {
            std::vector<std::string> args = { "--test" };
            if (!s.project.empty()) args.insert(args.end(), { "--project", s.project.string() });
            s.lines.push_back({ Line::Kind::Reply, "Testing the connections...", {} });
            s.scrollDown = true;
            s.testRun = std::async(std::launch::async, [repo = s.repo, args] { return runIn(repo, args, 20000); });
        }
        gui::sameLine();
    }
    // The buttons after it; in a narrow panel they go on the next line, so the model's name still shows.
    // Floating (its tab dragged out): a button puts it back at the lower right, where it was.
    gui::dock::Window self;
    const bool floating = !s.alone && gui::dock::window(gui::hash(kAssistant), self) && self.dockId == 0;
    if (!s.alone && !floating && self.dockId != 0) s.lastDock = self.dockId;
    // One row (Kees): New, Undo, History, Settings, Reload, and the Dock menu when it is in the editor (Pop out is in that
    // menu), counted so none is cut off (Pop out as a sixth button showed 18 of its 31 px at 1920x1080). Only a panel too
    // narrow for the model's name beside them puts the buttons under it. G764: History (G133) came in uncounted, so the
    // model box left room for one button too few and the Dock button (G141) sat past the panel's edge; each button after
    // New also goes to the next line if it still would not fit.
    // G935: the buttons are as wide as the icon font's frame (more than the text's at 150%), and the box keeps room for the
    // model's name (up to 14 em), not 4 em ("Qwen o" at 150% on a 1080p screen): else the buttons go under it.
    const float buttonsW = (s.alone ? 5.0f : 6.0f) * (ui::iconButtonSide(tb::Plus) + gui::style().itemSpacing.x) + 1.0f;
    const std::string shownModel = s.models.empty() ? "none" : s.models[size_t(std::clamp(s.model, 0, int(s.models.size()) - 1))];
    const float nameW = gui::calcTextSize(shownModel.c_str()).x + gui::style().framePadding.x * 2.0f + gui::frameHeight();
    const bool twoRows = gui::contentRegionAvail().x - buttonsW < std::max(fs * 4.0f, std::min(nameW, fs * 14.0f));
    gui::setNextItemWidth(twoRows ? -1.0f : gui::contentRegionAvail().x - buttonsW);
    if (gui::beginCombo("##Model", shownModel.c_str())) {
        for (int i = 0; i < int(s.models.size()); ++i)
            if (gui::selectable(s.models[size_t(i)].c_str(), i == s.model)) {
                s.model = i;
                m_prefs.assistantModel = s.models[size_t(i)];
                keepPrefs();
            }
        gui::endCombo();
    }
    if (s.model != s.pingedModel && !s.pingRun.valid()) startPing(s); // another model: is its server up?
    ui::explain("Model", "Which of your config's models answers. Add models to the config (the gear button): Ollama on this PC, or any "
                         "OpenAI-compatible server with its address and key file.");
    if (!twoRows) gui::sameLine();
    if (ui::iconButton(tb::Plus, "newchat", "New conversation: the old one is kept next to it (chat-<time>.json). An answer still coming is stopped first.")) {
        if (running) {
            s.process.reset(); // as Stop: what it said so far is in the old conversation
            s.askId = 0;
        }
        std::vector<std::string> args = { "--forget" };
        if (!s.project.empty()) args.insert(args.end(), { "--project", s.project.string() });
        runNow(s, args);
        keptChats(s, { "--chats" }); // the old one is a tab now
        s.lines.clear();
        s.context = 0;
        s.spentTokens = 0.0;
        s.spentUsd = 0.0f;
    }
    ui::sameLineIfFits(gui::frameHeight());
    gui::beginDisabled(running);
    if (ui::iconButton(tb::ArrowBackUp, "undo", "Undo the assistant's last changes: every file its last turn changed goes back as it was, "
                                               "and files it made are removed.")) {
        std::vector<std::string> args = { "--undo" };
        if (!s.project.empty()) args.insert(args.end(), { "--project", s.project.string() });
        const std::string out = runNow(s, args);
        std::string said = "Nothing to undo.";
        std::istringstream lines(out);
        for (std::string line; std::getline(lines, line);) {
            const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
            if (!j.is_object()) continue;
            if (j.value("type", "") == "undone" && j.contains("files")) {
                said = "Put back as it was:";
                for (const auto& f : j["files"]) said += " " + f.get<std::string>();
            } else if (j.value("type", "") == "error") {
                said = j.value("text", said);
            }
        }
        s.lines.push_back({ Line::Kind::Reply, said, {} });
        s.scrollDown = true;
    }
    gui::endDisabled();
    if (running) ui::tip("Undo waits for the answer to end (or Stop): it is still changing files.");
    ui::sameLineIfFits(gui::frameHeight());
    // Earlier conversations (G133): every chat is saved as it goes (.khy/assistant/chat.json); New conversation keeps
    // the old one beside it. Here they are listed, carried on, or deleted.
    if (ui::iconButton(tb::History, "history", "Earlier conversations: carry one on, or delete the old ones. The open "
                                               "conversation is saved as you go.")) {
        s.clearAsked = false;
        s.deleteAsked.clear();
        if (const std::string why = keptChats(s, { "--chats" }); !why.empty()) s.lines.push_back({ Line::Kind::Reply, why, {} });
        gui::openPopup("assistantHistory");
    }
    if (gui::beginPopup("assistantHistory")) {
        ui::heading(tb::History, "Earlier conversations");
        const bool busy = s.process != nullptr;
        gui::beginDisabled(busy);
        std::string openHere, remove;
        const auto describe = [](const AssistantState::KeptChat& c) {
            const std::string name = !c.title.empty() ? c.title : c.first.empty() ? std::string("(nothing said)") : c.first;
            return c.when + "   " + name + "   (" + std::to_string(c.messages) + (c.messages == 1 ? " message)" : " messages)");
        };
        // The open conversation first, marked and not picked (it is the one shown); it is kept here by New conversation.
        if (!s.openChat.file.empty()) {
            const std::string label = describe(s.openChat) + "   (open now)##open";
            gui::selectable(label.c_str(), true, gui::SelectableFlags::Disabled);
            ui::tip("The conversation shown now. New conversation keeps it in this list.");
        }
        for (const AssistantState::KeptChat& c : s.kept) {
            gui::pushId(c.file.c_str());
            // One conversation's bin (G133, BUILD 179adf965 had only "delete all"): asks twice, as the whole list's does.
            if (s.deleteAsked == c.file) {
                if (ui::button(tb::Trash, "Press again to delete", "Deletes this conversation for good.")) remove = c.file;
            } else if (ui::iconButton(tb::Trash, "delete", "Delete this conversation (asks twice).")) {
                s.deleteAsked = c.file;
                s.clearAsked = false;
            }
            gui::sameLine();
            if (gui::selectable((describe(c) + "##pick").c_str())) openHere = c.file;
            gui::popId();
        }
        if (s.kept.empty()) gui::textDisabled("None yet: New conversation keeps the open one here.");
        gui::separator();
        if (!s.kept.empty()) {
            const std::string clear = s.clearAsked ? "Press again to delete " + std::to_string(s.kept.size()) + " for good"
                                                   : "Delete old conversations";
            if (ui::button(tb::Trash, clear.c_str(), "Deletes every conversation listed here; the open one stays. Asks twice.")) {
                s.deleteAsked.clear();
                if (!s.clearAsked) s.clearAsked = true;
                else {
                    s.clearAsked = false;
                    if (const std::string why = keptChats(s, { "--clear-chats" }); !why.empty()) s.lines.push_back({ Line::Kind::Reply, why, {} });
                }
            }
        }
        gui::endDisabled();
        if (busy) gui::textDisabled("Wait for the answer (or Stop) before you change conversations.");
        if (!remove.empty()) {
            s.deleteAsked.clear();
            if (const std::string why = keptChats(s, { "--delete-chat", remove }); !why.empty()) s.lines.push_back({ Line::Kind::Reply, why, {} });
        }
        if (!openHere.empty()) {
            if (const std::string why = keptChats(s, { "--open-chat", openHere }); !why.empty()) s.lines.push_back({ Line::Kind::Reply, why, {} });
            else loadHistory(s);
            gui::closeCurrentPopup();
        }
        gui::endPopup();
    }
    ui::sameLineIfFits(gui::frameHeight());
    if (ui::iconButton(tb::Settings, "config", "Assistant settings: how many steps a task may take, a spending cap, and the config file."))
        gui::openPopup("assistantSettings");
    if (gui::beginPopup("assistantSettings")) {
        ui::heading(tb::Settings, "Assistant settings");
        ui::fieldLabel("Steps per task");
        gui::setNextItemWidth(fs * 8.0f);
        bool changed = gui::dragInt("##steps", &m_prefs.assistantSteps, 0.5f, 0, 1000, m_prefs.assistantSteps == 0 ? "no limit" : "%d");
        ui::explain("Steps", "How many requests one task may make to the model before it stops. 0: no limit (press Stop to end it).");
        ui::fieldLabel("Spend cap per task");
        gui::setNextItemWidth(fs * 8.0f);
        changed |= gui::dragInt("##cap", &m_prefs.assistantSpendCap, 0.2f, 0, 1000, m_prefs.assistantSpendCap == 0 ? "no cap" : "$%d");
        ui::explain("Spend cap", "Stop a task once it has cost this many dollars (paid models only). 0: no cap.");
        changed |= gui::checkbox("Ping when it answers or asks", &m_prefs.assistantPing);
        ui::explain("Ping", "A soft sound when the assistant has answered or asks you something, so you can look away while it works.");
        if (changed) keepPrefs();
        if (s.cost > 0.0f) gui::textDisabled("Last task: $%.2f in %d steps", double(s.cost), s.steps);
        gui::separator();
        if (ui::button(tb::Pencil, "Edit the config file", "Models, speech server, MCP servers and your rules, in the Code view."))
            if (!s.config.empty()) {
                openCode(s.config.string());
                gui::closeCurrentPopup();
            }
        gui::endPopup();
    }
    ui::sameLineIfFits(gui::frameHeight());
    if (ui::iconButton(tb::Refresh, "reload", "Read the config again (after you change it).")) setUp(s, m_app);
    if (!s.alone) {
        ui::sameLineIfFits(gui::frameHeight());
        // Where it docks (G141): under the Inspector (where the layout puts it), or a column of its own on the right or
        // left, as Visual Studio Code's secondary side bar; or a window of its own. Dragging the tab onto an edge works too.
        if (ui::iconButton(tb::LayoutSidebarRight, "dockmenu",
                           "Where the chat sits: under the Inspector, a column of its own on the right or left, or popped out in a "
                           "window of its own. Dragging its tab onto an edge works too."))
            gui::openPopup("assistantDock");
        if (gui::beginPopup("assistantDock")) {
            if (gui::menuItem("Under the Inspector")) dockAssistantBack(floating ? s.lastDock : 0);
            if (gui::menuItem("Own column on the right")) dockAssistantBeside(gui::Dir::Right);
            if (gui::menuItem("Own column on the left")) dockAssistantBeside(gui::Dir::Left);
            gui::separator();
            if (gui::menuItem("Pop out in its own window")) popOutAssistant();
            ui::tip("The chat in a window of its own, to put on another screen. It keeps this conversation and still works on "
                    "this editor. Close that window to have the chat back here.");
            gui::endPopup();
        }
    }
    gui::popStyleVar();
    assistantTabs(s);
    // Which model answers, and whether its server is there (rule R6: said in words, with a colour and an icon).
    pingDone(s);
    if (s.link == AssistantState::Link::Missing) {
        // The setup card: what is wrong in plain words, the three steps, the guide and Retry (Kees: the local AI as the editor's assistant).
        // Folded to one line and Retry (EP-1, the panel pass of 2026-12-06: the steps filled the whole column in every view); the
        // steps open under "How to set it up".
        gui::beginChild("##setup", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders | gui::ChildFlags::AutoResizeY);
        ui::icon(tb::PlugConnectedX, ui::colour(ui::Colour::Warn));
        gui::sameLine();
        gui::pushTextWrapPos(0.0f);
        gui::textWrapped("No AI model answers: %s.", s.linkWhy.c_str());
        gui::popTextWrapPos();
        if (ui::button(tb::Refresh, "Retry##setupTop", "Read the config again and ask the model's server whether it is there now.")) setUp(s, m_app);
        const bool howTo = gui::treeNodeEx("How to set it up##assistantSetup", 0); // a section, not a tree list
        ui::tip("The steps from nothing to an assistant that answers.");
        if (howTo) {
            gui::pushTextWrapPos(0.0f);
            gui::textWrapped("1. Start a model server. The easiest is Ollama on this PC: install it from ollama.com, then run "
                             "\"ollama pull qwen3.5:9b-q8_0\" once. A server on another computer works too.");
            gui::textWrapped("2. Tell the editor about it: copy tools/agent/assistant.example.yaml to ~/.config/khy/assistant.yaml and "
                             "put your model's name in it (and its address and key file, for a server on another computer).");
            gui::textWrapped("3. Press Retry. (Or use a hosted AI with your own key: the second guide.)");
            gui::popTextWrapPos();
            if (ui::button(tb::Book, "AI setup guide", "Open the manual's page on setting up a model on your own computer (docs/setup/assistant-local.md) in "
                                                        "the Manual tab: every step, and what each field of the config means."))
                openManualPage("docs/setup/assistant-local.md");
            gui::sameLine();
            if (ui::button(tb::Cloud, "Use a hosted AI", "Open the manual's page on using a hosted AI instead (docs/setup/assistant-frontier.md): "
                                                         "the easiest way, with your own API key."))
                openManualPage("docs/setup/assistant-frontier.md");
            gui::sameLine();
            if (ui::button(tb::Settings, "Open the config", "Open the config in use in the Code view, to put your model in it."))
                if (!s.config.empty()) openCode(s.config.string());
            gui::treePop();
        }
        gui::endChild();
    } else if (!s.config.empty() && s.config.filename() == "assistant.example.yaml") {
        ui::hint("Using the example config (Ollama on this PC). To set your own: docs/setup/assistant-frontier.md (a hosted AI, easy) or docs/setup/assistant-local.md (advanced).");
    }
    if (s.capabilityRun.valid() && s.capabilityRun.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::istringstream rows(s.capabilityRun.get());
        s.capabilities.clear();
        for (std::string row; std::getline(rows, row);) {
            const nlohmann::json j = nlohmann::json::parse(row, nullptr, false);
            if (j.is_object() && j.value("type", "") == "capability")
            {
                AssistantState::Capability c{ j.value("id", std::string()), j.value("label", std::string()), j.value("why", std::string()),
                                              j.value("group", std::string()), j.value("count", 0), j.value("ok", false), {} };
                if (const auto it = j.find("items"); it != j.end() && it->is_array())
                    for (const nlohmann::json& i : *it)
                        if (i.is_object()) c.items.push_back({ i.value("name", std::string()), i.value("about", std::string()) });
                s.capabilities.push_back(std::move(c));
            }
        }
    }
    // The conversation. Below it: the box, then the pills, exactly as high as they were drawn, so no gap is left under them.
    const float inputH = s.bottomHeight > 0.0f ? s.bottomHeight : gui::textLineHeightWithSpacing() * 3.0f + gui::frameHeightWithSpacing() * 2.0f;
    gui::beginChild("##chat", glm::vec2(0.0f, -inputH), gui::ChildFlags::Borders);
    if (s.lines.empty() && !running) {
        ui::emptyState(tb::Robot, "Make the game together",
                       "Ask anything about your game or the engine, or say what to make. It looks things up in the manual, changes the "
                       "game's scripts and data, runs the game to check, and opens the editor's panels for you.");
        static constexpr const char* kTry[] = { "What is my game missing?", "Where is the graph viewer?", "Add a jump pad near the start",
                                                "Make the player run faster" };
        for (const char* t : kTry) {
            if (ui::button(tb::Message, t, "Ask the assistant this question: its answer appears above, and nothing in your game changes until you accept it.")) assistantStart(t, {});
        }
    }
    gui::pushTextWrapPos(0.0f);
    const auto isStep = [](const Line& l) { return (l.kind == Line::Kind::Tool && l.text != "point") || (l.kind == Line::Kind::Result && l.detail != "allowed" && l.detail != "refused"); };
    bool stepsOpen = false;
    for (size_t i = 0; i < s.lines.size(); ++i) {
        const Line& l = s.lines[i];
        gui::pushId(int(i));
        // A run of tool calls folds into one row ("5 steps: Reading game.lua"), as chat apps show their work.
        if (isStep(l) && (i == 0 || !isStep(s.lines[i - 1]))) {
            int calls = 0;
            const Line* last = nullptr;
            for (size_t k = i; k < s.lines.size() && isStep(s.lines[k]); ++k)
                if (s.lines[k].kind == Line::Kind::Tool) {
                    ++calls;
                    last = &s.lines[k];
                }
            std::string what = last ? stepWords(last->text) + (last->detail.empty() ? std::string() : "  " + last->detail.substr(0, 60)) : std::string("results");
            gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(ui::Colour::Muted)));
            stepsOpen = gui::treeNodeEx("steps", gui::TreeNodeFlags::SpanAvailWidth, "%d step%s: %s", calls, calls == 1 ? "" : "s", what.c_str()); // a section, not a tree list (a fold)
            gui::popStyleColor();
            if (stepsOpen) gui::treePop();
        }
        if (isStep(l) && !stepsOpen) {
            gui::popId();
            continue;
        }
        const bool newSpeaker = i == 0 || s.lines[i - 1].kind == Line::Kind::You || s.lines[i - 1].kind == Line::Kind::Heard;
        switch (l.kind) {
        case Line::Kind::You:
        case Line::Kind::Heard: {
            // The person's words: a tinted bubble set to the right.
            gui::dummy(glm::vec2(0.0f, fs * 0.4f));
            const float inset = gui::contentRegionAvail().x * 0.14f;
            gui::indent(inset);
            gui::pushStyleColor(gui::StyleColor::ChildBg, gui::toVec4(ui::colour(ui::Colour::Violet, 0.35f)));
            gui::beginChild("##you", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders | gui::ChildFlags::AutoResizeY);
            if (l.kind == Line::Kind::Heard) ui::icon(tb::Microphone, ui::colour(ui::Colour::Lilac));
            gui::pushTextWrapPos(0.0f);
            markdownView(l.text); // the ask the editor writes (Ctrl+I, a picked line) has a code fence: drawn as code, not raw ``` marks
            gui::popTextWrapPos();
            gui::endChild();
            gui::popStyleColor();
            gui::unindent(inset);
            break;
        }
        case Line::Kind::Progress: // its notes between tool calls, quieter than the answer
            gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(ui::Colour::Mist, 0.8f)));
            markdownView(l.text);
            gui::popStyleColor();
            break;
        case Line::Kind::Reply:
            gui::dummy(glm::vec2(0.0f, fs * 0.4f));
            if (newSpeaker) {
                ui::icon(tb::Robot, ui::colour(ui::Colour::Orange));
                gui::sameLine();
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Orange)), "Assistant");
            }
            markdownView(l.text); // **bold**, lists, `code` and fences drawn as such (b60 download test: raw ** marks)
            // The manual pages it names (docs/....md): one click opens each in the Manual tab.
            {
                std::vector<std::string> pages;
                for (size_t at = l.text.find("docs/"); at != std::string::npos; at = l.text.find("docs/", at + 5)) {
                    size_t end = at;
                    while (end < l.text.size() && (std::isalnum(static_cast<unsigned char>(l.text[end])) || std::strchr("/_-.#", l.text[end]))) ++end;
                    std::string page = l.text.substr(at, end - at);
                    while (!page.empty() && (page.back() == '.' || page.back() == '#')) page.pop_back();
                    if (page.find(".md") != std::string::npos && std::find(pages.begin(), pages.end(), page) == pages.end()) pages.push_back(page);
                }
                for (size_t p = 0; p < pages.size() && !s.alone; ++p) {
                    gui::pushId(int(p));
                    const std::string name = fs::path(pages[p].substr(0, pages[p].find('#'))).stem().string();
                    if (ui::button(tb::Book, name.c_str(), ("Open " + pages[p] + " in the editor's Manual tab.").c_str()) && !openManualPage(pages[p])) {
                        m_status = "No manual page " + pages[p] + " in this program's manual";
                        m_statusUntil = float(gui::time()) + 6.0f;
                    }
                    gui::popId();
                    if (p + 1 < pages.size()) gui::sameLine();
                }
            }
            break;
        case Line::Kind::Picture: {
            // What the assistant shows as proof: as wide as the chat allows; a click shows it big.
            if (const gui::TextureId tex = gui::imageFile(l.text)) {
                int w = 16, h = 9;
                if (!editorImageSize(l.text, w, h) || w <= 0 || h <= 0) { w = 16; h = 9; }
                const float wide = std::max(fs * 8.0f, gui::contentRegionAvail().x);
                gui::image(tex, glm::vec2(wide, wide * float(h) / float(w)));
                ui::tip("Click to see it big.");
                if (gui::isItemClicked()) {
                    s.enlarged = l.text;
                    gui::openPopup("##assistantPicture");
                }
                if (s.enlarged == l.text && gui::beginPopup("##assistantPicture")) {
                    const glm::vec2 room = gui::displaySize() * 0.85f;
                    const float k = std::min(room.x / float(w), room.y / float(h));
                    gui::image(tex, glm::vec2(float(w), float(h)) * k);
                    if (gui::isItemClicked()) gui::closeCurrentPopup();
                    gui::endPopup();
                }
            } else {
                gui::textDisabled("A picture that is gone: %s", l.text.c_str());
            }
            break;
        }
        case Line::Kind::Tool:
            if (const size_t split = l.detail.find(kPointSplit); l.text == "point" && split != std::string::npos) { // pointed: show it again
                const std::string control = l.detail.substr(0, split), note = l.detail.substr(split + 1);
                if (ui::button(tb::HandFinger, ("Show me: " + control).c_str(),
                               "Points at it again in the editor: a glowing frame and an arrow with the assistant's note. Click the control (or the note) to close it."))
                {
                    if (!s.alone) ui::point(control.c_str(), note.c_str());
                    else if (s.editorPort != 0) { // the control is in the editor's window: point there, over its live link
                        platform::ProcessSpec spec;
                        spec.args = { python(), "-X", "utf8", (s.repo / "tools" / "agent" / "khy_agent.py").string(), "point", control, "--note", note, "--port",
                                      std::to_string(s.editorPort) };
                        spec.workingFolder = s.repo.string();
                        std::string err;
                        spec.detached = true;
                        platform::Process::start(spec, &err);
                    }
                }
                break;
            }
            ui::icon(tb::Tool, ui::colour(ui::Colour::Muted));
            gui::sameLine();
            gui::textDisabled("%s%s%s", l.text.c_str(), l.detail.empty() ? "" : ": ", l.detail.c_str());
            break;
        case Line::Kind::Result:
            ui::icon(l.ok ? tb::Check : tb::CircleX, ui::colour(l.ok ? ui::Colour::Good : ui::Colour::Bad));
            gui::sameLine();
            gui::textDisabled("%s %s", l.text.c_str(), l.ok ? "done" : "failed");
            if (!l.detail.empty()) ui::tip(l.detail.c_str());
            break;
        case Line::Kind::Error: ui::message(ui::Colour::Bad, l.text.c_str()); break;
        }
        gui::popId();
    }
    if (running) { // three dots that pulse one after another, so it is seen to be working
        gui::dummy(glm::vec2(0.0f, fs * 0.2f));
        const glm::vec2 at = gui::cursorScreenPos();
        const float r = fs * 0.2f, step = fs * 0.75f, t = float(gui::time()) * 4.0f;
        for (int d = 0; d < 3; ++d) {
            const float wave = 0.5f + 0.5f * std::sin(t - float(d) * 1.1f);
            gui::windowDrawList().addCircleFilled(glm::vec2(at.x + r + float(d) * step, at.y + fs * 0.6f - wave * fs * 0.18f), r * (0.75f + 0.35f * wave),
                                               ui::colour(ui::Colour::Orange, 0.35f + 0.65f * wave));
        }
        gui::dummy(glm::vec2(step * 3.0f, fs * 1.1f));
        gui::sameLine();
        gui::textDisabled(s.mic ? "Listening" : "Working");
    }
    gui::popTextWrapPos();
    if (s.scrollDown) {
        gui::setScrollHereY(1.0f);
        s.scrollDown = false;
    }
    gui::endChild();
    const float bottomTop = gui::cursorScreenPos().y;
    // The assistant asks before a big change; nothing happens until you answer.
    if (s.askId > 0 && running && s.askPicture) {
        ui::message(ui::Colour::Warn, s.askText.c_str());
        auto reply = [&](const std::string& words) {
            writeAnswer(s, words);
            const bool yes = words == "yes";
            s.lines.push_back({ Line::Kind::You, yes ? std::string("Yes, that's it.") : "No. " + std::string(s.why), {} });
            s.askId = 0;
            s.scrollDown = true;
        };
        gui::setNextItemWidth(-1.0f);
        const bool sent = gui::inputTextWithHint("##why", "If not: what is different?", s.why, sizeof s.why, gui::InputTextFlags::EnterReturnsTrue);
        if (ui::button(tb::Check, "Yes", "This is what you meant: it goes on from here.")) reply("yes");
        gui::sameLine();
        if (ui::button(tb::X, "No", "Not what you meant: it is told, with the words in the box above.") || (sent && s.why[0])) reply("no " + std::string(s.why));
    } else if (s.askId > 0 && running && s.askRestart) {
        ui::message(ui::Colour::Warn, s.askText.c_str());
        auto answer = [&](bool yes) {
            writeAnswer(s, yes ? "yes" : "no");
            s.lines.push_back({ Line::Kind::You, yes ? std::string("Restart now.") : std::string("Not now."), {} });
            s.restartAfter = yes;
            s.askId = 0;
            s.scrollDown = true;
        };
        if (ui::button(tb::Refresh, "Restart now", "The editor saves, closes and opens this project again once the assistant has finished its answer. The conversation is kept."))
            answer(true);
        gui::sameLine();
        if (ui::button(tb::X, "Not now", "Keep the editor open; it is told, and says what waits for the next start.")) answer(false);
    } else if (s.askId > 0 && running) {
        ui::message(ui::Colour::Warn, s.askText.c_str());
        auto answer = [&](const char* word) {
            writeAnswer(s, word);
            s.lines.push_back({ Line::Kind::Result, s.askText, std::strcmp(word, "yes") == 0 ? "allowed" : "refused", std::strcmp(word, "yes") == 0 });
            s.askId = 0;
        };
        if (ui::button(tb::Check, "Allow", "Let it make this change. Undo puts it back afterwards.")) answer("yes");
        gui::sameLine();
        if (ui::button(tb::X, "Refuse", "It does not make this change and is told you said no.")) answer("no");
    }
    // Files dropped on the panel wait here for the next message; click one to take it off.
    for (size_t i = 0; i < s.attachments.size(); ++i) {
        if (i > 0) gui::sameLine();
        const std::string name = fs::path(s.attachments[i]).filename().string();
        if (gui::smallButton((name + "  x##file" + std::to_string(i)).c_str())) {
            s.attachments.erase(s.attachments.begin() + std::ptrdiff_t(i));
            break;
        }
        ui::tip((s.attachments[i] + "\nSent with your next message. Click to take it off.").c_str());
    }
    // What you say: typed (Ctrl+Enter sends) or spoken (the microphone button: press, talk, press again).
    gui::beginDisabled(running);
    // Enter sends, Shift+Enter or Ctrl+Enter starts a new line (as chat boxes do).
    if (s.focusInput) { // Ctrl+L put the code in: the keyboard goes to the box, to add the question
        gui::setKeyboardFocusHere();
        s.focusInput = false;
    }
    if (s.mic) micWave(*s.mic, fs); // G146: you see it hears you
    const bool enter = gui::inputTextMultiline("##say", s.input, glm::vec2(-fs * 2.6f, gui::textLineHeightWithSpacing() * 3.0f),
                                               gui::InputTextFlags::EnterReturnsTrue | gui::InputTextFlags::CtrlEnterForNewLine | gui::InputTextFlags::WordWrap,
                                               nullptr, nullptr);
    // Only before the first message: the tooltip opens above the box, and with the mouse resting there after Enter it covered
    // the answer for the whole turn (PC n130, G454 film). The box's own hint says the same once a conversation is going.
    if (s.lines.empty()) ui::explain("Say", "What you want, in your own words. Enter sends; Shift+Enter (or Ctrl+Enter) starts a new line. As long as you like. Drop files here to attach them: pictures, PDFs, text, video.");
    gui::endDisabled();
    gui::sameLine();
    gui::beginGroup();
    if (running) {
        if (ui::iconButton(tb::PlayerStop, "stop", "Stop this answer.")) {
            s.process.reset();
            s.lines.push_back({ Line::Kind::Error, "Stopped.", {} });
        }
    } else {
        gui::beginDisabled(s.input.empty());
        if (ui::iconButton(tb::Send, "send", "Send", "Sends what you typed to the assistant (Enter does the same); its answer appears above.", "Enter") || (enter && !s.input.empty())) {
            assistantStart(s.input, {});
            s.input.clear();
        }
        gui::endDisabled();
    }
    gui::beginDisabled(running || !s.speech);
    if (!s.mic) {
        if (ui::iconButton(tb::Microphone, "mic", s.speech ? "Talk: press, say it, press again. What you said goes in the box; Enter sends it." : "Add a speech server to the config to talk (speech: in docs/ASSISTANT.md).")) {
            auto rec = std::make_unique<Recording>();
            rec->input = makeAudioInput();
            if (rec->input && !m_prefs.assistantMic.empty()) rec->input->useDevice(m_prefs.assistantMic);
            std::string why = "no microphone";
            Recording* r = rec.get();
            if (rec->input && rec->input->start(kMicRate, [r](const float* mono, int frames) {
                    std::lock_guard<std::mutex> g(r->lock);
                    r->samples.insert(r->samples.end(), mono, mono + frames);
                }, &why))
                s.mic = std::move(rec);
            else
                s.lines.push_back({ Line::Kind::Error, "The microphone did not start: " + why, {} });
        }
    } else if (ui::iconButton(tbf::Microphone, "micstop", "Listening: press again to put what you said in the box.")) {
        s.mic->input->stop();
        std::vector<float> samples;
        {
            std::lock_guard<std::mutex> g(s.mic->lock);
            samples.swap(s.mic->samples);
        }
        s.mic.reset();
        const fs::path wav = (s.project.empty() ? s.repo : s.project) / ".khy" / "assistant" / "said.wav";
        std::error_code ec;
        khy::isolation::makeFolders(wav.parent_path(), ec);
        if (samples.size() < kMicRate / 4) s.lines.push_back({ Line::Kind::Error, "Nothing was heard: hold on a little longer.", {} });
        else if (!writeWav(wav, samples)) s.lines.push_back({ Line::Kind::Error, "Can't write " + wav.string(), {} });
        else {
            s.dictating = true; // only written down: it lands in the box, to read over and send with Enter (G137)
            assistantStart({}, wav.string());
        }
    }
    gui::endDisabled();
    // Right-click the microphone: which one to listen with (G146), as a voice chat's input menu. It opens on the greyed
    // button too (no speech server yet, or an answer running): gui::beginPopupContextItem handles greyed items (G297).
    if (gui::beginPopupContextItem("micMenu")) {
        if (gui::isWindowAppearing() || s.mics.empty())
            if (auto probe = makeAudioInput()) s.mics = probe->devices();
        ui::heading(tb::Microphone, "Microphone");
        if (gui::selectable("System default", m_prefs.assistantMic.empty())) {
            m_prefs.assistantMic.clear();
            keepPrefs();
        }
        for (const std::string& name : s.mics)
            if (gui::selectable(name.c_str(), name == m_prefs.assistantMic)) {
                m_prefs.assistantMic = name;
                keepPrefs();
            }
        if (s.mics.empty()) gui::textDisabled("No other microphones found.");
        gui::separator();
        if (gui::selectable("List again")) s.mics.clear();
        if (s.mic) gui::textDisabled("Listening with: %s", s.mic->input->name().c_str());
        gui::textDisabled("The pick is used from the next time you press the mic.");
        gui::endPopup();
    }
    {
        // How full the model's context is: a circle that fills, under the microphone (Kees 2026-12-04); the numbers on hover.
        if (s.context > 0 || s.spentTokens > 0) {
            const float side = gui::frameHeight(), r = std::round(side * 0.34f), thick = std::max(3.0f, std::round(r * 0.35f));
            const glm::vec2 at = gui::cursorScreenPos();
            gui::dummy(glm::vec2(side, side));
            const float share = s.window > 0 ? std::clamp(float(s.context) / float(s.window), 0.0f, 1.0f) : 0.0f;
            const glm::vec2 c = at + glm::vec2(side * 0.5f);
            gui::DrawList dl = gui::windowDrawList();
            const uint32_t fill = ui::colour(share >= 0.8f ? ui::Colour::Bad : ui::Colour::Orange);
            // The track and what is used: one smooth stroke each, drawn the same way so they sit exactly on each other.
            auto stroke = [&](float part, uint32_t colour) {
                if (part <= 0.0f) return;
                std::array<gui::Vec2, 65> arc;
                const int points = std::max(2, int(std::ceil(part * 64.0f)) + 1);
                for (int p = 0; p < points; ++p) {
                    const float a = -glm::half_pi<float>() + glm::two_pi<float>() * part * float(p) / float(points - 1);
                    arc[size_t(p)] = c + glm::vec2(std::cos(a), std::sin(a)) * r;
                }
                dl.addPolyline(arc.data(), points, colour, thick, part >= 1.0f ? int(gui::DrawFlags::Closed) : 0);
            };
            stroke(1.0f, ui::colour(ui::Colour::Slate, 0.7f));
            stroke(share, fill);
            // A grey ring with a short orange arc reads as a busy spinner (G287/G133 check, 20 Dec): the share in its middle
            // says it is a gauge. Sized to sit inside the ring's hole; "100" gets smaller rather than spill over the ring.
            const int percent = int(std::lround(share * 100.0f));
            char number[8];
            std::snprintf(number, sizeof number, "%d", percent);
            const float hole = (r - thick * 0.5f) * 2.0f * 0.9f, wide = gui::calcTextSize(number).x / gui::fontSize();
            const float size = std::min(side * 0.42f, wide > 0.0f ? hole / wide : side);
            const glm::vec2 textSize = glm::vec2(wide * size, size);
            const glm::vec2 textAt = c - textSize * 0.5f;
            dl.addText(nullptr, size, glm::vec2(std::round(textAt.x), std::round(textAt.y)), ui::colour(share >= 0.8f ? ui::Colour::Bad : ui::Colour::Mist), number);
            char text[320];
            std::snprintf(text, sizeof text,
                          "%dk of %dk tokens (%d%%)\nSpent in this conversation: %.1fM tokens, $%.2f\n\nThe fuller the circle, the slower and dearer each "
                          "request; + starts a new conversation and keeps this one.",
                          (s.context + 500) / 1000, (s.window + 500) / 1000, percent, double(s.spentTokens) / 1e6, double(s.spentUsd));
            ui::explain("Context", text);
        }
    }
    gui::endGroup();
    // Pills: what is switched on for the next question. Click one to switch it off or on.
    {
        std::vector<std::string> off;
        std::stringstream list(m_prefs.assistantOff);
        for (std::string part; std::getline(list, part, ',');)
            if (!part.empty()) off.push_back(part);
        const float right = gui::cursorScreenPos().x + gui::contentRegionAvail().x;
        for (size_t i = 0; i < s.capabilities.size(); ++i) {
            const AssistantState::Capability& c = s.capabilities[i];
            // Lit only while at least one of its entries is on (Kees 2026-12-04).
            bool on = std::find(off.begin(), off.end(), c.id) == off.end();
            if (on && !c.items.empty())
                on = std::any_of(c.items.begin(), c.items.end(), [&](const AssistantState::Capability::Item& it) {
                    return std::find(off.begin(), off.end(), c.id + "/" + it.name) == off.end();
                });
            // An icon for what it is, a count beside it; the words are in the tooltip.
            const ui::Icon icon = c.kind == "engine" ? tb::Tool : c.kind == "manual" ? tb::Book : c.kind == "web" ? tb::World : c.kind == "skills" ? tb::Bulb : tb::Server;
            const std::string label = std::string(ui::utf8(icon).s) + (c.count > 0 ? " " + std::to_string(c.count) : std::string()) +
                                      (c.ok ? "" : " !") + "##pill" + std::to_string(i);
            if (i > 0) {
                gui::sameLine();
                if (gui::cursorScreenPos().x + gui::calcTextSize(label.c_str(), nullptr, true).x + fs * 2.2f > right) gui::newLine();
            }
            gui::pushStyleVar(gui::StyleVar::FrameRounding, gui::frameHeight() * 0.75f);
            gui::pushStyleVar(gui::StyleVar::FramePadding, glm::vec2(fs * 0.8f, fs * 0.35f)); // roomy, easy to hit
            // Orange means on (docs/editor-ui-guidelines.md "Orange means state"); the words stay white.
            const ui::Colour state = !on ? ui::Colour::Slate : c.ok ? ui::Colour::Orange : ui::Colour::Bad;
            gui::pushStyleColor(gui::StyleColor::Button, ui::colour(state, on ? 0.45f : 0.25f));
            gui::pushStyleColor(gui::StyleColor::ButtonHovered, ui::colour(state, on ? 0.60f : 0.40f));
            gui::pushStyleColor(gui::StyleColor::ButtonActive, ui::colour(state, 0.75f));
            gui::pushStyleColor(gui::StyleColor::Border, ui::colour(state, on ? 1.0f : 0.5f));
            gui::pushStyleColor(gui::StyleColor::Text, ui::colour(on ? ui::Colour::Mist : ui::Colour::Muted));
            const bool clicked = gui::button(label.c_str());
            gui::popStyleColor(5);
            gui::popStyleVar(2);
            ui::tipIcon(icon);
            ui::explain(c.label.c_str(), (c.why + (on ? "\nOn. Click to see the list and switch it off." : "\nOff. Click to see the list and switch it on.")).c_str());
            if (clicked) {
                s.openPill = int(i);
                s.pillFilter.clear();
                gui::openPopup("##pilllist");
            }
        }
        // A clicked pill's list (Kees 2026-11-30, as Claude Code and Cursor show them): what is in it, each with its name and
        // what it does, a search box, and the switch for the whole pill.
        gui::setNextWindowSize(glm::vec2(fs * 28.0f, 0.0f));
        if (gui::beginPopup("##pilllist")) {
            if (s.openPill >= 0 && size_t(s.openPill) < s.capabilities.size()) {
                const AssistantState::Capability& c = s.capabilities[size_t(s.openPill)];
                bool on = std::find(off.begin(), off.end(), c.id) == off.end();
                ui::heading(c.kind == "engine" ? tb::Tool : c.kind == "manual" ? tb::Book : c.kind == "web" ? tb::World : c.kind == "skills" ? tb::Bulb : tb::Server,
                            c.label.c_str());
                if (!c.items.empty()) {
                    gui::sameLine();
                    gui::textDisabled("%zu", c.items.size());
                }
                if (gui::checkbox("Use these in the next question", &on)) {
                    if (!on) off.push_back(c.id);
                    else off.erase(std::find(off.begin(), off.end(), c.id));
                    m_prefs.assistantOff.clear();
                    for (const std::string& o : off) m_prefs.assistantOff += (m_prefs.assistantOff.empty() ? "" : ",") + o;
                    keepPrefs();
                }
                ui::explain("Use these in the next question", "On: the assistant may use everything in this list. Off: it is left out until you switch it on again.");
                gui::pushTextWrapPos(fs * 27.0f);
                if (!c.ok || c.items.empty()) gui::textWrapped("%s", c.why.c_str());
                gui::popTextWrapPos();
                if (!c.items.empty()) {
                    if (c.items.size() > 8) {
                        gui::setNextItemWidth(-1.0f);
                        gui::inputTextWithHint("##pillfilter", "Search by name or what it does", s.pillFilter);
                        ui::explain("Search", "Shows only the entries whose name or description has these words.");
                    }
                    auto lower = [](std::string v) {
                        for (char& ch : v) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                        return v;
                    };
                    const std::string want = lower(s.pillFilter);
                    gui::beginChild("##pillitems", glm::vec2(0.0f, std::min(fs * 22.0f, fs * 2.6f * float(c.items.size()) + fs)), gui::ChildFlags::Borders);
                    gui::pushTextWrapPos(0.0f);
                    bool itemsChanged = false;
                    for (const AssistantState::Capability::Item& it : c.items) {
                        if (!want.empty() && lower(it.name).find(want) == std::string::npos && lower(it.about).find(want) == std::string::npos) continue;
                        // Each entry its own switch (Kees 2026-12-04: "click on the skills to see the list and then enable them").
                        const std::string key = c.id + "/" + it.name;
                        const auto at = std::find(off.begin(), off.end(), key);
                        bool itemOn = at == off.end();
                        gui::beginDisabled(!on);
                        if (gui::checkbox(("##item" + it.name).c_str(), &itemOn)) {
                            if (itemOn) off.erase(at);
                            else off.push_back(key);
                            itemsChanged = true;
                        }
                        gui::endDisabled();
                        gui::sameLine();
                        gui::textColored(gui::toVec4(ui::colour(on && itemOn ? ui::Colour::Mist : ui::Colour::Muted)), "%s", it.name.c_str());
                        if (!it.about.empty()) gui::textDisabled("%s", it.about.c_str());
                        gui::spacing();
                    }
                    if (itemsChanged) {
                        m_prefs.assistantOff.clear();
                        for (const std::string& o : off) m_prefs.assistantOff += (m_prefs.assistantOff.empty() ? "" : ",") + o;
                        keepPrefs();
                    }
                    gui::popTextWrapPos();
                    gui::endChild();
                }
            }
            gui::endPopup();
        }
    }
    s.bottomHeight = gui::cursorScreenPos().y - bottomTop;
    gui::end();
    // KHY_EDITOR_ASSISTANT_SAY=<words> (pictures, tests): said once, when the panel first shows.
    if (!s.envSaid) {
        s.envSaid = true;
        if (const char* say = dev::env("KHY_EDITOR_ASSISTANT_SAY"); say && *say) assistantStart(say, {});
    }
}

} // namespace khy
